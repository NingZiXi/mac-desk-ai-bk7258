// Test commands, all of them while the UI runs.
//   ap_cmd lcd face <name> [n]   show one picture of the skin (names: face_draw.h, auto = all dreams),
//                                stopped at step n if given; logs the frame rate. "none" = back to normal
//   ap_cmd lcd emo <emotion>     as if the server had sent this emotion
//   ap_cmd lcd say <text>        as if the server had sent this answer (no spaces)
//   ap_cmd lcd talk [hold]       an answer of three sentences; hold = keep it on for 3 s more
//   ap_cmd lcd touch x y [dx ms] a finger on the screen
//   ap_cmd lcd shake             as if the device were shaken for 1.5 s
//   ap_cmd lcd hour <h>          pretend it is that hour, until the time is fetched again
//   ap_cmd lcd sense             battery and acceleration
//   ap_cmd lcd bat [mV]          as if on battery, 1 = as if full on USB, 0 = real again; without: the last discharge
//   ap_cmd lcd mic [s]           loudness of the microphone, once a second
//   ap_cmd lcd micdump           record 3 s, for scripts/mic_dump.py
//   ap_cmd lcd wifips 0|1        Wi-Fi power saving
//   ap_cmd lcd pad [s]           log the touch key on the top ; pad on|off: believe it on USB too
//   ap_cmd lcd muyu on|off|hit|clear    the wooden fish; clear: no merits
//   ap_cmd lcd ask <text>                 while it listens: as if the user had said this
//   ap_cmd lcd click [ms]                 presses the front button (pulls its line down), with ms: twice, ms between
//   ap_cmd lcd cells             print the frame buffer on the grid of the face skin
//   ap_cmd lcd dump              print the frame buffer, for scripts/fb_dump.py
//   ap_cmd lcd skin face|mac|text        kept over power-off
//   ap_cmd mcp list|<tool> [name=value ...]
// The commands that found the open joints of the first board (lcdnet, lcdctl, lcdbb, lcdpin, lcdgram,
// lcd bars ...) are in git: git show 5f6ac77:firmware/app/ap/main/cli/cli_app_lcd.c
#include <os/os.h>
#include <os/mem.h>
#include <os/str.h>
#include <components/log.h>
#include "cli.h"

#include "common.h"
#include "cli_app_global.h"
#if CONFIG_LCD
#include "display_module.h"
#include "system_manager.h"
#include "app_ui_face.h"
#include "mac_draw.h"
#include "imu_qmi8658.h"
#include "mic_level.h"
#include "muyu.h"
#include "touch_key.h"
#include "protocol.h"
#include <modules/wifi.h>
#include <driver/gpio.h>
#if CONFIG_PROTOCOL_IOT_MCP
#include "mcp_server.h"
#include <stdlib.h>
#include <string.h>
#endif
#include "battery.h"
#include "update.h"
#include "touch_cst820.h"
#include "app_ui.h"
#include "lvgl.h"
#include "lv_vendor.h"
#endif

#define TAG "lcd_cli"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define LCD_OPS "face|emo|say|talk|touch|shake|hour|sense|bat|press|cells|dump|skin|mic|micdump|wifips|pad|muyu|ask|click"

#if CONFIG_LCD
// Watches the output of the touch key (TTP223) without using it: every change with its time, a sum every 10 s.
// All sums are printed again at the end: USB (the serial port) can be unplugged in between.
#define PAD_SUMS    60
static volatile int s_pad_s;
static void _pad_task(void *arg)
{
    uint32_t t0 = rtos_get_time(), rise = t0, sum = t0, n = 0, high = 0;
    int last = bk_gpio_get_input(TOUCH_KEY_GPIO), sums = 0;
    static struct { uint16_t n, high; bool usb; } log[PAD_SUMS];

    LOGI("PAD start, level %d\n", last);
    while (rtos_get_time() - t0 < s_pad_s * 1000u) {
        int v = bk_gpio_get_input(TOUCH_KEY_GPIO);
        uint32_t now = rtos_get_time();
        if (v && !last) {
            rise = now;
            n++;
            LOGI("PAD on  at %d ms\n", now - t0);
        } else if (!v && last) {
            LOGI("PAD off at %d ms, %d ms long\n", now - t0, now - rise);
        }
        last = v;
        high += v;
        if (now - sum >= 10000) {
            LOGI("PAD %d s: %d presses, high %d of 1000\n", (now - t0) / 1000, n, high * 5 * 1000 / (now - sum));
            if (sums < PAD_SUMS) {
                log[sums].n = n;
                log[sums].high = high * 5 * 1000 / (now - sum);
                log[sums++].usb = battery_get().usb;
            }
            sum = now;
            n = high = 0;
        }
        rtos_delay_milliseconds(5);
    }
    for (int i = 0; i < sums; i++) {
        LOGI("PADSUM %d s: usb %d, %d presses, high %d of 1000\n", i * 10 + 10, log[i].usb, log[i].n, log[i].high);
    }
    LOGI("PAD end, level %d\n", last);
    s_pad_s = 0;
    rtos_delete_thread(NULL);
}

// The frame buffer on the grid of the face skin, one digit per cell (scripts/face_check.py)
static void _lcd_cells(void)
{
    extern lv_vnd_config_t vendor_config;
    static char line[FACE_S + 1];

    for (int y = 0; y < FACE_S; y++) {
        const uint8_t *row = vendor_config.frame_buffer[0]->frame + (y * 4 + 1) * LCD_WIDTH * 2;
        for (int x = 0; x < FACE_S; x++) {
            uint16_t c = row[x * 8 + 2] << 8 | row[x * 8 + 3];
            line[x] = c == 0 ? '0' : c == 0xF77B ? '1' : c == 0x8C2F ? '2' : c == 0xFB4B ? '3' : '?';
        }
        LOGI("CELL %d %s\n", y, line);
        rtos_delay_milliseconds(12);
    }
}

// Print the UI frame buffer as runs: "FB y x:len:rgb565 ...", black left out.
// scripts/fb_dump.py turns the log into a PNG.
static void _lcd_dump(void)
{
    extern lv_vnd_config_t vendor_config;
    static char line[160];

    const uint8_t *fb = vendor_config.frame_buffer[0]->frame;
    for (int y = 0; y < LCD_HEIGHT; y++) {
        const uint8_t *row = fb + y * LCD_WIDTH * 2;
        int n = 0;
        for (int x = 0; x < LCD_WIDTH;) {
            uint16_t c = row[x * 2] << 8 | row[x * 2 + 1];
            int e = x + 1;
            while (e < LCD_WIDTH && (row[e * 2] << 8 | row[e * 2 + 1]) == c) e++;
            if (c) {
                n += snprintf(line + n, sizeof(line) - n, " %d:%d:%04x", x, e - x, c);
                if (n > 120) {
                    LOGI("FB %d%s\n", y, line);
                    n = 0;
                    rtos_delay_milliseconds(5);
                }
            }
            x = e;
        }
        if (n) {
            LOGI("FB %d%s\n", y, line);
            rtos_delay_milliseconds(5);
        }
    }
    LOGI("FB end\n");
}

static void cli_lcd_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    const char *msg = CLI_CMD_RSP_SUCCEED;
    const char *op = argc > 1 ? argv[1] : "";

    if (!display_module_instance()->isDispReady()) {
        LOGE("display not ready\n");
        msg = CLI_CMD_RSP_ERROR;
        goto out;
    }
    if (os_strcmp(op, "touch") == 0 && argc > 3) {
        touch_cst820_fake(os_strtoul(argv[2], NULL, 10), os_strtoul(argv[3], NULL, 10),
                          argc > 4 ? os_strtoul(argv[4], NULL, 10) : 0, argc > 5 ? os_strtoul(argv[5], NULL, 10) : 80);
        goto out;
    }
    if (os_strcmp(op, "shake") == 0) {
        imu_fake_until = rtos_get_time() + 1500;
        goto out;
    }
    if (os_strcmp(op, "hour") == 0 && argc > 2) {        // pretend it is that hour, until the time is fetched again
        lv_vendor_disp_lock();
        app_ui_face_set_clock(os_strtoul(argv[2], NULL, 10) * 3600000);
        lv_vendor_disp_unlock();
        goto out;
    }
    if (os_strcmp(op, "talk") == 0) {       // an answer of three sentences, as from the server
        static const char *const t[] = {"嗨，", "我在呢！", "有什么我可以帮你的吗？"};
        static const uint16_t ms[] = {660, 1080, 1800};
        volatile system_status_e *st = (volatile system_status_e *)&system_manager_instance()->m_system_status;
        system_status_e was = *st;
        *st = SYSTEM_STATUS_PLAYING;
        for (int i = 0; i < 3; i++) {
            app_ui_display_chat_message((char *)t[i]);
            rtos_delay_milliseconds(ms[i]);
        }
        rtos_delay_milliseconds(argc > 2 ? 3000 : 0);
        *st = was;
        goto out;
    }
    if (os_strcmp(op, "micdump") == 0) {    // 3 s of the microphone as hex, see scripts/mic_dump.py
        mic_level_dump();
        goto out;
    }
    if (os_strcmp(op, "wifips") == 0 && argc > 2) {     // Wi-Fi power saving, to see what it does to the microphone
        int on = os_strtoul(argv[2], NULL, 10), r = on ? bk_wifi_sta_pm_enable() : bk_wifi_sta_pm_disable();
        LOGI("WIFIPS %d ret %d\n", on, r);
        goto out;
    }
    if (os_strcmp(op, "muyu") == 0) {
        const char *how = argc > 2 ? argv[2] : "on";
        if (os_strcmp(how, "off") == 0) {
            muyu_close();
        } else if (os_strcmp(how, "hit") == 0) {
            muyu_strike(false);
        } else if (os_strcmp(how, "clear") == 0) {
            muyu_clear();
        } else {
            muyu_open();
        }
        LOGI("MUYU %d merits\n", muyu_total());
        goto out;
    }
    if (os_strcmp(op, "pad") == 0 && argc > 2 && argv[2][0] == 'o') {
        touch_key_test(os_strcmp(argv[2], "on") == 0);
        goto out;
    }
    if (os_strcmp(op, "pad") == 0) {        // pad [seconds]: what the touch key on the top does
        int run = s_pad_s;
        s_pad_s = argc > 2 ? os_strtoul(argv[2], NULL, 10) : 30;
        if (!run) {
            rtos_create_thread(NULL, 4, "pad", _pad_task, 2048, NULL);
        }
        goto out;
    }
    if (os_strcmp(op, "mic") == 0) {        // mic [seconds]: loudness of the microphone, once a second
        mic_log_s = argc > 2 ? os_strtoul(argv[2], NULL, 10) : 10;
        goto out;
    }
    if (os_strcmp(op, "sense") == 0) {
        battery_t b = battery_get();
        LOGI("BAT %d %%, %d mV, usb %d, charging %d, full %d\n", b.percent, b.mv, b.usb, b.charging, b.full);
        imu_log = true;
        goto out;
    }
    if (os_strcmp(op, "bat") == 0) {        // bat <mV>: as if on battery, 1 = as if full, 0 = real again; bat: the last discharge
        if (argc > 2) {
            battery_fake(os_strtoul(argv[2], NULL, 10));
        } else {
            battery_log_print();
        }
        goto out;
    }
    if (os_strcmp(op, "press") == 0) {      // like the button: talk, or yes to an update
        if (!update_key()) {
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_DIALOG_START);
        }
        goto out;
    }
    if (os_strcmp(op, "ask") == 0 && argc > 2) {
        protocol_instance()->sendWakeJson((uint8_t *)argv[2]);
        goto out;
    }
    if (os_strcmp(op, "click") == 0) {
        for (int i = 0; i < (argc > 2 ? 2 : 1); i++) {
            if (i) {
                rtos_delay_milliseconds(os_strtoul(argv[2], NULL, 10));
            }
            bk_gpio_enable_output(KEY1_GPIO);
            bk_gpio_set_output_low(KEY1_GPIO);
            bk_gpio_enable_input(KEY1_GPIO);        // both, so that it reads what it drives
            rtos_delay_milliseconds(100);
            bk_gpio_disable_output(KEY1_GPIO);
            bk_gpio_enable_input(KEY1_GPIO);
            bk_gpio_enable_pull(KEY1_GPIO);
            bk_gpio_pull_up(KEY1_GPIO);
        }
        goto out;
    }
    if (os_strcmp(op, "cells") == 0) {
        _lcd_cells();
        goto out;
    }
    if (os_strcmp(op, "dump") == 0) {
        _lcd_dump();
        goto out;
    }
    if (os_strcmp(op, "face") == 0 || os_strcmp(op, "emo") == 0 || os_strcmp(op, "skin") == 0 ||
        os_strcmp(op, "say") == 0) {
        char *name = argc > 2 ? argv[2] : "auto";
        if (os_strcmp(op, "say") == 0) {
            app_ui_display_chat_message(name);
            goto out;
        }
        if (os_strcmp(op, "emo") == 0) {
            app_ui_display_chat_emotion(name);
            goto out;
        }
        lv_vendor_disp_lock();
        if (os_strcmp(op, "skin") == 0) {
            app_ui_set_skin(os_strcmp(name, "text") == 0 ? APP_UI_SKIN_TEXT :
                            os_strcmp(name, "mac") == 0 ? APP_UI_SKIN_MAC : APP_UI_SKIN_FACE);
        } else {
            app_ui_face_test(os_strcmp(name, "auto") == 0 ? FACE_AUTO : mac_by_name(name),
                             argc > 3 ? os_strtoul(argv[3], NULL, 10) : -1);
        }
        lv_vendor_disp_unlock();
        goto out;
    }
    LOGE("usage: lcd " LCD_OPS "\n");
    msg = CLI_CMD_RSP_ERROR;

out:
    os_memcpy(pcWriteBuffer, msg, os_strlen(msg));
}

#if CONFIG_PROTOCOL_IOT_MCP
// Calls a tool as the server would; the answer goes to the log. "mcp list" asks for the tool list.
static void cli_mcp_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *params = cJSON_AddObjectToObject(root, "params");
    const char *tool = argc > 1 ? argv[1] : "list";
    bool list = os_strcmp(tool, "list") == 0;

    cJSON_AddStringToObject(root, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(root, "id", -1);
    cJSON_AddStringToObject(root, "method", list ? "tools/list" : "tools/call");
    if (!list) {
        cJSON_AddStringToObject(params, "name", tool);
        cJSON *args = cJSON_AddObjectToObject(params, "arguments");
        for (int i = 2; i < argc; i++) {
            char *v = strchr(argv[i], '=');
            if (!v) {
                continue;
            }
            *v++ = 0;
            if ((*v >= '0' && *v <= '9') || *v == '-') {
                cJSON_AddNumberToObject(args, argv[i], atoi(v));
            } else {
                cJSON_AddStringToObject(args, argv[i], v);
            }
        }
    }
    mcp_server_instance()->recv_msg_cb(root);
    cJSON_Delete(root);
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}
#endif

static const struct cli_command s_lcd_cmds[] = {
#if CONFIG_PROTOCOL_IOT_MCP
    {"mcp", "mcp list | mcp <tool> [name=value ...]: try a voice tool", cli_mcp_cmd},
#endif
    {"lcd", "lcd " LCD_OPS, cli_lcd_cmd},
};

#endif  // CONFIG_LCD

int cli_app_lcd_init(void)
{
#if CONFIG_LCD
    return cli_register_commands(s_lcd_cmds, sizeof(s_lcd_cmds) / sizeof(struct cli_command));
#else
    return 0;
#endif
}
