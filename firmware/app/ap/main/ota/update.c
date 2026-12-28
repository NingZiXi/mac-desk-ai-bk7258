// See update.h
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <os/os.h>
#include <os/mem.h>
#include <components/log.h>
#include <components/system.h>
#include <components/webclient.h>
#include <driver/flash.h>
#include <driver/flash_partition.h>
#include <modules/wifi.h>
#include "bk_ef.h"
#include "cJSON.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"

#include "common.h"
#include "system_manager.h"
#if CONFIG_LCD
#include "battery.h"
#endif
#include "update.h"
#include "update_key.h"

#define TAG "update"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define DEVICE          "mac-desk-ai-bk7258"
#define LAYOUT          1           // of the partitions: another one can only be flashed by USB
#define ENV_TO          "update_to" // the version that is being installed
#define FIRST_MS        60000
#define DAY_MS          86400000
#define RETRY_MS        3600000
#define SHOW_MS         8000        // success and failure
#define SHOW_BOOT_MS    26000       // the same after a start, when the greeting comes first
#define TALK_MS         120000      // waits this long for the end of a dialog
#define BATTERY_MIN     30          // percent, without USB
#define SECTOR          4096
#define INFO_MAX        2048
#define SIGN_LEN        128         // hex digits

static struct {
    char version[16], file[64], notes[96];
    uint32_t size;
    uint8_t sha[32];
} s_new;

static beken_semaphore_t s_wake;
static volatile bool s_want_check, s_want_install, s_offer, s_on_screen;
static volatile update_state_e s_state;
static volatile int s_percent;
static volatile uint32_t s_until;
static const char *volatile s_why;
static const char *const s_place[] = {UPDATE_URLS};
#define PLACES          ((int)(sizeof(s_place) / sizeof(s_place[0])))
static int s_at;                    // the place that answered last
static char s_test[160];            // instead of all of them, by command

static void _state(update_state_e st, const char *why, uint32_t ms)   // ms: how long success or failure is shown
{
    s_why = why;
    s_until = rtos_get_time() + ms;
    s_state = st;
    if (why) {
        LOGE("%s\n", why);
    }
}

update_t update_get(void)
{
    update_state_e st = s_state;

    if ((st == UPDATE_FAILED || st == UPDATE_DONE) && (int32_t)(rtos_get_time() - s_until) > 0) {
        s_state = st = UPDATE_NONE;
    }
    return (update_t){st, s_percent, s_offer, st == UPDATE_DONE ? USER_AGENT_VER : s_new.version, s_new.notes, s_why};
}

bool update_busy(void)
{
    return s_state == UPDATE_LOADING || s_state == UPDATE_READY;
}

static bool _newer(const char *v)           // than this firmware
{
    const char *o = USER_AGENT_VER;

    for (int i = 0; i < 4; i++) {
        long a = strtol(v, (char **)&v, 10), b = strtol(o, (char **)&o, 10);
        if (a != b) {
            return a > b;
        }
        v += *v == '.';
        o += *o == '.';
    }
    return false;
}

static bool _unhex(const char *s, uint8_t *out, int n)
{
    for (int i = 0; i < n * 2; i++) {
        char c = s[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) {
            return false;
        }
        out[i / 2] = out[i / 2] << 4 | v;
    }
    return true;
}

static bool _signed(const char *sign, const char *text, size_t len)
{
    uint8_t b[64], hash[32];
    mbedtls_ecp_group g;
    mbedtls_ecp_point q;
    mbedtls_mpi r, s;

    if (!_unhex(sign, b, 64) || mbedtls_sha256((const uint8_t *)text, len, hash, 0) != 0) {
        return false;
    }
    mbedtls_ecp_group_init(&g);
    mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    bool ok = mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
              mbedtls_ecp_point_read_binary(&g, &q, update_pub, sizeof(update_pub)) == 0 &&
              mbedtls_ecp_check_pubkey(&g, &q) == 0 &&
              mbedtls_mpi_read_binary(&r, b, 32) == 0 && mbedtls_mpi_read_binary(&s, b + 32, 32) == 0 &&
              mbedtls_ecdsa_verify(&g, hash, sizeof(hash), &q, &r, &s) == 0;
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);
    mbedtls_ecp_point_free(&q);
    mbedtls_ecp_group_free(&g);
    return ok;
}

static struct webclient_session *_open_url(const char *url)
{
    struct webclient_session *web = webclient_session_create(4096);     // redirections can be long
    int st = web ? webclient_get(web, url) : -1;

    if (st != 200) {
        LOGE("answer %d\n", st);
        if (web) {
            webclient_close(web);
        }
        return NULL;
    }
    return web;
}

// file: next to update.txt, NULL = update.txt itself. Begins with the place that answered last.
static struct webclient_session *_open(const char *file)
{
    char url[sizeof(s_test) + sizeof(s_new.file)];
    struct webclient_session *web = NULL;

    for (int i = 0; i < (s_test[0] ? 1 : PLACES) && !web; i++) {
        const char *base = s_test[0] ? s_test : s_place[s_at];
        const char *slash = strrchr(base, '/');
        snprintf(url, sizeof(url), "%.*s%s", file && slash ? (int)(slash - base + 1) : (int)strlen(base), base, file ? file : "");
        LOGI("%s\n", url);
        web = _open_url(url);
        if (!web && !s_test[0]) {
            s_at = (s_at + 1) % PLACES;
        }
    }
    return web;
}

static const char *_str(const cJSON *o, const char *name, size_t max)
{
    const cJSON *v = cJSON_GetObjectItem(o, name);
    return cJSON_IsString(v) && strlen(v->valuestring) < max ? v->valuestring : NULL;
}

static bool _take_info(const char *json)    // the signature is right
{
    cJSON *o = cJSON_Parse(json);
    const char *dev = _str(o, "device", 64), *ver = _str(o, "version", sizeof(s_new.version));
    const char *file = _str(o, "file", sizeof(s_new.file)), *sha = _str(o, "sha256", 65), *notes = _str(o, "notes", sizeof(s_new.notes));
    const cJSON *layout = cJSON_GetObjectItem(o, "layout"), *size = cJSON_GetObjectItem(o, "size");
    bool ok = dev && ver && file && sha && strlen(sha) == 64 && cJSON_IsNumber(layout) && cJSON_IsNumber(size);

    if (!ok || strcmp(dev, DEVICE) != 0 || layout->valueint != LAYOUT) {
        LOGE("not for this device\n");
        ok = false;
    } else if (!_newer(ver)) {
        LOGI("%s is there, this is %s: nothing new\n", ver, USER_AGENT_VER);
        s_new.version[0] = 0;
        s_offer = false;
    } else {
        ok = _unhex(sha, s_new.sha, 32) && size->valuedouble > SECTOR && size->valuedouble < 0x1000000;
        s_new.size = size->valueint;
        strcpy(s_new.file, file);
        strcpy(s_new.notes, notes ? notes : "");
        strcpy(s_new.version, ok ? ver : "");
        s_offer = ok;
        LOGI("new: %s, %u bytes\n", ver, s_new.size);
    }
    cJSON_Delete(o);
    return ok;
}

static bool _look(void)
{
    char *text = os_zalloc(INFO_MAX + 1);
    struct webclient_session *web = text ? _open(NULL) : NULL;
    int n = 0, k;
    bool ok = false;

    if (web) {
        while (n < INFO_MAX && (k = webclient_read(web, text + n, INFO_MAX - n)) > 0) {
            n += k;
        }
        webclient_close(web);
        if (n > SIGN_LEN + 1 && text[SIGN_LEN] == '\n' && _signed(text, text + SIGN_LEN + 1, n - SIGN_LEN - 1)) {
            ok = _take_info(text + SIGN_LEN + 1);
        } else {
            LOGE("wrong signature, ignored\n");
        }
    }
    os_free(text);
    return ok;
}

static bool _write(uint32_t addr, const uint8_t *data, uint8_t *check)     // one sector
{
    return bk_flash_erase_sector(addr) == BK_OK && bk_flash_write_bytes(addr, data, SECTOR) == BK_OK &&
           bk_flash_read_bytes(addr, check, SECTOR) == BK_OK && memcmp(data, check, SECTOR) == 0;
}

// Returns why it failed, NULL = the package is complete and the boot loader will install it.
static const char *_load(bool *touched)
{
    const bk_logic_partition_t *p = bk_flash_partition_get_info(BK_PARTITION_OTA);
    uint8_t *head = os_malloc(SECTOR), *buf = os_malloc(SECTOR), *check = os_malloc(SECTOR), hash[32];
    struct webclient_session *web = NULL;
    mbedtls_sha256_context sha;
    const char *why = NULL;
    uint32_t done = 0;

    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    if (!head || !buf || !check || !p || s_new.size > p->partition_length) {
        why = "升级包放不下";
    } else if (!(web = _open(s_new.file))) {
        why = "连不上升级服务器";
    }
    if (!why) {
        *touched = true;
        bk_flash_set_protect_type(FLASH_PROTECT_NONE);
        if (bk_flash_erase_sector(p->partition_start_addr) != BK_OK) {  // from here on there is no old package either
            why = "写入失败";
        }
    }
    while (!why && done < s_new.size) {
        uint8_t *to = done ? buf : head;
        uint32_t want = s_new.size - done < SECTOR ? s_new.size - done : SECTOR, n = 0;
        memset(to, 0xFF, SECTOR);
        while (n < want) {
            int k = webclient_read(web, to + n, want - n);
            if (k <= 0) {
                why = "下载中断了";
                break;
            }
            n += k;
        }
        mbedtls_sha256_update(&sha, to, n);
        if (!why && done && !_write(p->partition_start_addr + done, to, check)) {
            why = "写入失败";
        }
        done += n;
        s_percent = (int)((uint64_t)done * 100 / s_new.size);
    }
    mbedtls_sha256_finish(&sha, hash);
    if (!why && memcmp(hash, s_new.sha, 32) != 0) {
        why = "升级包不对，没有安装";
    }
    if (!why) {
        bk_set_env_enhance(ENV_TO, s_new.version, strlen(s_new.version) + 1);
        if (!_write(p->partition_start_addr, head, check)) {
            bk_flash_erase_sector(p->partition_start_addr);
            why = "写入失败";
        }
    }
    LOGI("%u of %u bytes\n", done, s_new.size);
    mbedtls_sha256_free(&sha);
    if (web) {
        webclient_close(web);
    }
    os_free(head);
    os_free(buf);
    os_free(check);
    return why;
}

static bool _idle(void)
{
    system_status_e st = system_manager_instance()->get_system_status();
    return st >= SYSTEM_STATUS_DEV_ACTIVED && st < SYSTEM_STATUS_SERV_CONNECT_START;
}

static void _install(void)
{
    uint32_t t0 = rtos_get_time();
    bool touched = false;

    while (!_idle()) {
        if (rtos_get_time() - t0 > TALK_MS) {
            LOGE("still talking, not now\n");
            return;
        }
        rtos_delay_milliseconds(200);
    }
    s_offer = false;
    s_percent = 0;
    _state(UPDATE_LOADING, NULL, 0);
    bk_wifi_sta_pm_disable();
    t0 = rtos_get_time();
    const char *why = _load(&touched);
    LOGI("%u s\n", (rtos_get_time() - t0) / 1000);
    bk_wifi_sta_pm_enable();
    _state(why ? UPDATE_FAILED : UPDATE_READY, why, SHOW_MS);
    if (touched) {      // also after a failure: writing the flash stops the microphone, it does not come back
        rtos_delay_milliseconds(why ? SHOW_MS - 1000 : 4000);
        bk_reboot();
    }
}

static void _task(beken_thread_arg_t arg)
{
    uint32_t wait = BEKEN_WAIT_FOREVER;

    for (;;) {
        bool woken = rtos_get_semaphore(&s_wake, wait) == BK_OK;
        if (s_want_install) {
            s_want_install = false;
            _install();
        } else if (s_want_check || !woken) {
            s_want_check = false;
            wait = _look() ? DAY_MS : RETRY_MS;
        } else if (wait == BEKEN_WAIT_FOREVER) {
            wait = FIRST_MS;
        }
    }
}

void update_init(void)
{
    char to[16] = "";

    if (bk_get_env_enhance(ENV_TO, to, sizeof(to) - 1) > 0 && to[0]) {
        bk_set_env_enhance(ENV_TO, NULL, 0);
        bool ok = strcmp(to, USER_AGENT_VER) == 0;
        LOGI("update to %s: %s\n", to, ok ? "done" : "not installed");
        _state(ok ? UPDATE_DONE : UPDATE_FAILED, ok ? NULL : "没装上，还是原来的版本", ok ? SHOW_BOOT_MS : SHOW_MS);
    }
    if (rtos_init_semaphore(&s_wake, 4) != BK_OK ||
        rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "update", _task, 8192, NULL) != BK_OK) {
        LOGE("no task\n");
    }
}

void update_online(void)
{
    rtos_set_semaphore(&s_wake);
}

void update_check(const char *url)
{
    if (url) {
        snprintf(s_test, sizeof(s_test), "%s", url);
    }
    s_want_check = true;
    rtos_set_semaphore(&s_wake);
}

const char *update_install(void)
{
    if (!s_new.version[0]) {
        return "没有新版本";
    }
    if (update_busy()) {
        return NULL;
    }
#if CONFIG_LCD
    battery_t b = battery_get();
    if (!b.usb && b.percent >= 0 && b.percent < BATTERY_MIN) {
        _state(UPDATE_FAILED, "电量不够，请先插上电源", SHOW_MS);
        return s_why;
    }
#endif
    s_want_install = true;
    rtos_set_semaphore(&s_wake);
    return NULL;
}

void update_asked(bool on_screen)
{
    s_on_screen = on_screen;
    if (!on_screen) {
        s_offer = false;            // again after the next look, a day later
    }
}

bool update_key(void)
{
    if (s_on_screen) {
        update_install();
        return true;
    }
    return update_busy();
}
