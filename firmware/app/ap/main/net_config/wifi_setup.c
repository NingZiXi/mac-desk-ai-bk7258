// See wifi_setup.h.
#include "wifi_setup.h"
#include <string.h>
#include <os/os.h>
#include <os/mem.h>
#include <components/system.h>
#include <components/event.h>
#include <components/netif.h>
#include <components/log.h>
#include <modules/wifi.h>
#include "lwip/sockets.h"
#include "system_manager.h"
#include "app_ipc.h"

#define TAG "wifi_setup"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define CLIENTS     4           // phones open spare connections and send nothing on them
#define REQ_MAX     2047
#define IDLE_MS     10000
#define SCAN_MS     6000
#define NAMES       32
#define JSON_MAX    4096
#define PAGE_ONLY_MS (10 * 60 * 1000)

extern const char setup_page[];
extern const int setup_page_len;

typedef struct {
    int fd;                     // -1: free
    int len;
    uint32_t since;
    char buf[REQ_MAX + 1];
} client_t;

typedef struct {
    client_t c[CLIENTS];
    char json[JSON_MAX];
} server_t;

static beken_thread_t s_thread;
static volatile bool s_running, s_stop;
static bool s_page_only;
static beken_semaphore_t s_scanned;
static beken_mutex_t s_lock;
static char s_names[NAMES][SETUP_SSID_MAX + 1];
static int s_count;
static net_info_t s_info;       // the system manager reads it after the event

static bk_err_t _scan_done(void *arg, event_module_t module, int id, void *data)
{
    wifi_scan_result_t r = {0};
    if (bk_wifi_scan_get_result(&r) != BK_OK) return BK_OK;
    rtos_lock_mutex(&s_lock);
    s_count = 0;
    for (int i = 0; i < r.ap_num && s_count < NAMES; i++) {
        char *to = s_names[s_count];
        int k = 0;
        strncpy(to, r.aps[i].ssid, SETUP_SSID_MAX);
        to[SETUP_SSID_MAX] = 0;
        while (k < s_count && strcmp(s_names[k], to) != 0) k++;
        if (to[0] && k == s_count) s_count++;
    }
    rtos_unlock_mutex(&s_lock);
    LOGI("scan: %d found, %d names\n", r.ap_num, s_count);
    bk_wifi_scan_free_result(&r);
    rtos_set_semaphore(&s_scanned);
    return BK_OK;
}

static bool _send(int fd, const char *data, int len)
{
    while (len > 0) {
        int n = send(fd, data, len, 0);
        if (n <= 0) return false;
        data += n;
        len -= n;
    }
    return true;
}

static void _answer(int fd, const char *status, const char *type, const char *data, int len)
{
    char head[200];
    int n = snprintf(head, sizeof(head), "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %d\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, type, len);
    if (_send(fd, head, n)) _send(fd, data, len);
}

static void _text(int fd, const char *status, const char *text) { _answer(fd, status, "text/plain", text, strlen(text)); }

static void _scan(int fd, char *json)
{
    wifi_scan_config_t config = {0};
    while (rtos_get_semaphore(&s_scanned, 0) == BK_OK) {}       // an old one
    rtos_lock_mutex(&s_lock);
    s_count = 0;
    rtos_unlock_mutex(&s_lock);
    if (bk_wifi_scan_start(&config) != BK_OK || rtos_get_semaphore(&s_scanned, SCAN_MS) != BK_OK) {
        LOGE("no scan result\n");
        bk_wifi_scan_stop();
    }
    rtos_lock_mutex(&s_lock);
    int n = setup_json_names((const char (*)[SETUP_SSID_MAX + 1])s_names, s_count, json, JSON_MAX);
    rtos_unlock_mutex(&s_lock);
    _answer(fd, "200 OK", "application/json", json, n);
}

static void _join(int fd, const char *body)
{
    net_info_t in = {0};
    int s = setup_form_get(body, "ssid", in.ssid, sizeof(in.ssid)), p = setup_form_get(body, "password", in.pwd, sizeof(in.pwd));
    if (s <= 0 || p == -2 || (p > 0 && p < 8)) {
        _text(fd, "400 Bad Request", s <= 0 ? "Wi-Fi 名称不对，请重新填写。" : "密码不对：应该是 8 到 64 个字符。");
        return;
    }
    _text(fd, "200 OK", "ok");
    LOGI("got a network name (%d bytes) and a password (%d)\n", s, p < 0 ? 0 : p);
    if (s_page_only) return;
    s_info = in;
    sysMsg_t msg = {0};
    msg.event = SYSTEM_EVENT_NET_CONFIGING;
    msg.param = &s_info;
    system_manager_instance()->send_msg(&msg);
}

static void _handle(int fd, int status, const setup_req_t *req, char *json)
{
    if (status != 200) {
        char s[24];
        snprintf(s, sizeof(s), "%d Error", status);
        _text(fd, s, "bad request");
    } else if (req->post) {
        if (strcmp(req->path, "/") == 0) _join(fd, req->body);
        else _text(fd, "404 Not Found", "not found");
    } else if (strcmp(req->path, "/") == 0) {
        _answer(fd, "200 OK", "text/html", setup_page, setup_page_len);
        LOGI("page sent\n");
    } else if (strcmp(req->path, "/scan") == 0) {
        _scan(fd, json);
    } else if (strcmp(req->path, "/favicon.ico") == 0) {
        _text(fd, "404 Not Found", "not found");
    } else {
        // Phones ask for a page of their own to see if there is internet; sent here, they open the setup page by themselves.
        char go[160];
        struct sockaddr_in me = {0};
        socklen_t size = sizeof(me);
        getsockname(fd, (struct sockaddr *)&me, &size);
        int n = snprintf(go, sizeof(go), "HTTP/1.1 302 Found\r\nLocation: http://%s/\r\nContent-Length: 0\r\n"
                         "Cache-Control: no-store\r\nConnection: close\r\n\r\n", inet_ntoa(me.sin_addr));
        _send(fd, go, n);
        LOGI("%s: sent on to the page\n", req->path);
    }
}

static void _drop(client_t *c)
{
    closesocket(c->fd);
    c->fd = -1;
}

static void _accept(server_t *sv, int lfd)
{
    int fd = accept(lfd, NULL, NULL);
    if (fd < 0) return;
    client_t *c = &sv->c[0];
    for (int i = 0; i < CLIENTS; i++) {
        if (sv->c[i].fd < 0) { c = &sv->c[i]; break; }
        if ((int32_t)(sv->c[i].since - c->since) < 0) c = &sv->c[i];
    }
    if (c->fd >= 0) _drop(c);                   // all taken: the oldest goes
    struct timeval tv = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    c->fd = fd;
    c->len = 0;
    c->since = rtos_get_time();
}

static void _read(server_t *sv, client_t *c)
{
    setup_req_t req = {0};
    int n = recv(c->fd, c->buf + c->len, REQ_MAX - c->len, 0);
    if (n > 0) {
        c->len += n;
        c->buf[c->len] = 0;
        int status = setup_http_parse(c->buf, c->len, REQ_MAX, &req);
        if (status == 0) return;
        _handle(c->fd, status, &req, sv->json);
        shutdown(c->fd, SHUT_WR);
    }
    _drop(c);
}

static int _listen(void)
{
    struct sockaddr_in a = {0};
    int on = 1, fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(fd, CLIENTS) == 0) return fd;
    closesocket(fd);
    return -1;
}

static void _serve(beken_thread_arg_t arg)
{
    server_t *sv = psram_malloc(sizeof(server_t));
    int lfd = sv ? _listen() : -1;
    uint32_t begin = rtos_get_time();
    if (sv) for (int i = 0; i < CLIENTS; i++) sv->c[i].fd = -1;
    if (lfd < 0) LOGE("cannot serve the page\n");
    else LOGI("page is up\n");

    while (lfd >= 0 && !s_stop && !(s_page_only && rtos_get_time() - begin > PAGE_ONLY_MS)) {
        fd_set rd;
        int top = lfd;
        struct timeval tv = {0, 300 * 1000};
        FD_ZERO(&rd);
        FD_SET(lfd, &rd);
        for (int i = 0; i < CLIENTS; i++) if (sv->c[i].fd >= 0) {
            FD_SET(sv->c[i].fd, &rd);
            if (sv->c[i].fd > top) top = sv->c[i].fd;
        }
        int n = select(top + 1, &rd, NULL, NULL, &tv);
        if (n < 0) { rtos_delay_milliseconds(300); continue; }
        for (int i = 0; i < CLIENTS; i++) {
            client_t *c = &sv->c[i];
            if (c->fd < 0) continue;
            if (n > 0 && FD_ISSET(c->fd, &rd)) _read(sv, c);
            else if (rtos_get_time() - c->since > IDLE_MS) _drop(c);
        }
        if (n > 0 && FD_ISSET(lfd, &rd)) _accept(sv, lfd);
    }

    if (sv) for (int i = 0; i < CLIENTS; i++) if (sv->c[i].fd >= 0) _drop(&sv->c[i]);
    if (lfd >= 0) closesocket(lfd);
    // without a page the hot spot is of no use, but it stays: the screen says what to do and a restart tries again
    if (!s_page_only && s_stop) bk_wifi_ap_stop();
    if (s_page_only || s_stop) app_ipc_send_sync(IPC_CMD_CAPTIVE_DNS_STOP, NULL, 0, NULL);
    bk_event_unregister_cb(EVENT_MOD_WIFI, EVENT_WIFI_SCAN_DONE, _scan_done);
    psram_free(sv);
    LOGI("page is down\n");
    s_running = false;
    rtos_delete_thread(NULL);
}

const char *wifi_setup_ap_name(void)
{
    static char name[sizeof(WIFI_SETUP_AP_NAME) + 5];
    if (!name[0]) {
        uint8_t mac[6] = {0};
        bk_get_mac(mac, MAC_TYPE_AP);
        snprintf(name, sizeof(name), WIFI_SETUP_AP_NAME "-%02X%02X", mac[4], mac[5]);
    }
    return name;
}

static void _hot_spot(void)
{
    wifi_ap_config_t ap = WIFI_DEFAULT_AP_CONFIG();
    bk_wifi_sta_stop();
    strncpy(ap.ssid, wifi_setup_ap_name(), WIFI_SSID_STR_LEN - 1);
    ap.security = WIFI_SECURITY_NONE;
    BK_LOG_ON_ERR(bk_wifi_ap_set_config(&ap));
    // The SDK gives the hot spot the address of the last network joined (its bk_netif_set_ip4_config() mixes them up on
    // the other core); then no question of a phone is answered and the page does not open by itself.
    netif_ip4_config_t ip = {.ip = WIFI_SETUP_AP_IP, .mask = "255.255.255.0", .gateway = WIFI_SETUP_AP_IP, .dns = WIFI_SETUP_AP_IP};
    BK_LOG_ON_ERR(bk_netif_set_ip4_config(NETIF_IF_AP, &ip));
    BK_LOG_ON_ERR(bk_wifi_ap_start());
}

int wifi_setup_start(bool page_only)
{
    if (s_running) return BK_FAIL;
    if (!s_lock && rtos_init_mutex(&s_lock) != BK_OK) return BK_FAIL;
    if (!s_scanned && rtos_init_semaphore(&s_scanned, 1) != BK_OK) return BK_FAIL;
    s_running = true;
    s_stop = false;
    s_page_only = page_only;
    if (!page_only) _hot_spot();
    if (app_ipc_send_sync(IPC_CMD_CAPTIVE_DNS_START, NULL, 0, NULL) != BK_OK) LOGE("no name server\n");
    bk_event_register_cb(EVENT_MOD_WIFI, EVENT_WIFI_SCAN_DONE, _scan_done, NULL);
    if (rtos_create_thread(&s_thread, 5, "wifi_setup", (beken_thread_function_t)_serve, 4096, NULL) != BK_OK) {
        LOGE("no thread\n");
        s_running = false;
        return BK_FAIL;
    }
    return BK_OK;
}

void wifi_setup_finish(void) { s_stop = true; }
