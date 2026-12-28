// Battery voltage (P25, VBAT / 2), USB power (P28, VBUS * 56 / 156) and charger state (P24, low while the
// TP4056 charges). The ADC belongs to the CP core, reading it takes some ms, so this has its own task.
// On battery it asks once to charge, and switches the device off before the protection of the cell would cut it
// (the slide switch is still the way to switch it off for good: in deep sleep the 3.3 V stay on).
// CHG_DONE_N (P21, also SWDIO) is low when the battery is full. Both high with USB: the charger is stopped.
#include <os/os.h>
#include <components/log.h>
#include <driver/gpio.h>
#include <driver/adc.h>
#include <components/system.h>
#include <modules/wifi.h>
#include <os/mem.h>
#include <stdio.h>
#include "bk_posix.h"
#include "gpio_driver.h"

#include "app_ui_face.h"
#include "battery.h"
#include "dialog_module.h"
#include "system_manager.h"

#define TAG "bat"
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define BAT_CHAN        ADC_1       // P25
#define USB_CHAN        ADC_4       // P28
#define PERIOD_MS       5000
#define PLUG_CHECK_MS   1000        // the cable is noticed this fast
#define FAKE_FULL       1
#define SAMPLES         10
#define SKIP            4           // the first ones are not settled
#define SAME_MV         40          // at the pin
#define USB_MV          3500
#define CHARGE_RISE_MV  70          // the charging current lifts the voltage by about this
#define PLUG_MV         500         // a battery was connected or taken off
#define NO_BAT_MV       2500        // nothing connected
#define LOW_PERCENT     15
#define LOW_AGAIN       25          // charged up to here it may ask again
#define LOW_SHOW_MS     8000
#define EMPTY_MV        3400        // the panel needs 3.3 V, the 3.3 V converter about the same
#define EMPTY_READS     6           // that often in a row (30 s): a loud word is not enough
#define OFF_S           8           // time to read the page, or to plug in
#define LOG_FILE        "/if0/discharge.bin"
#define LOG_MAX         4320        // minutes
#define LOG_SAVE        10          // that often in minutes
#define LOG_MARK        100         // values up to here are no voltage: it started again, 1 + reason of CP, 1 + reason of AP

extern uint32_t bk_misc_get_ap_reset_reason(void);
extern uint32_t bk_misc_get_cp_reset_reason(void);

static battery_t s_bat = {.percent = -1};
static volatile int s_fake_mv;
static uint16_t *s_log;             // mV
static int s_log_n;

static int _read(adc_chan_t chan)   // mV at the pin, < 0: failed
{
    static uint16_t raw[SAMPLES];
    adc_config_t cfg = {
        .chan = chan, .adc_mode = ADC_CONTINUOUS_MODE, .src_clk = ADC_SCLK_XTAL_26M, .clk = 203125,
        .saturate_mode = ADC_SATURATE_MODE_3, .steady_ctrl = 7, .vol_div = ADC_VOL_DIV_NONE,
    };
    uint32_t sum = 0;
    int mv = -1;

    if (bk_adc_acquire() != BK_OK) {
        return -1;
    }
    if (bk_adc_init(chan) == BK_OK) {
        if (bk_adc_set_config(&cfg) == BK_OK && bk_adc_enable_bypass_clalibration() == BK_OK &&
            bk_adc_start() == BK_OK) {
            if (bk_adc_read_raw(raw, SAMPLES, 1000) == BK_OK) {
                for (int i = SKIP; i < SAMPLES; i++) {
                    sum += raw[i];
                }
                mv = bk_adc_data_calculate(sum / (SAMPLES - SKIP), chan);
            }
            bk_adc_stop();
        }
        bk_adc_deinit(chan);
    }
    bk_adc_release();
    return mv;
}

static int _read_sure(adc_chan_t chan)          // the first value after the other channel still leans towards that one
{
    _read(chan);
    int last = _read(chan);

    for (int i = 0; i < 5; i++) {
        int mv = _read(chan);
        if (mv >= 0 && last >= 0 && mv - last < SAME_MV && last - mv < SAME_MV) {
            return (mv + last) / 2;
        }
        last = mv;
    }
    return -1;
}

static int _percent(int mv)         // lithium cell under a light load
{
    static const struct { short mv, percent; } t[] = {
        {EMPTY_MV, 0}, {3500, 5}, {3600, 10}, {3680, 20}, {3740, 30}, {3780, 40}, {3820, 50},
        {3880, 60}, {3950, 70}, {4020, 80}, {4090, 90}, {4160, 100},
    };
    const int n = sizeof(t) / sizeof(t[0]);

    if (mv <= t[0].mv) {
        return 0;
    }
    for (int i = 1; i < n; i++) {
        if (mv < t[i].mv) {
            return t[i - 1].percent + (mv - t[i - 1].mv) * (t[i].percent - t[i - 1].percent) / (t[i].mv - t[i - 1].mv);
        }
    }
    return 100;
}

static void _log_save(void)
{
    int fd = s_log_n ? open(LOG_FILE, O_WRONLY | O_CREAT | O_TRUNC) : -1;

    if (fd >= 0) {
        write(fd, s_log, s_log_n * sizeof(*s_log));
        close(fd);
    }
}

static void _log_mark(uint32_t reason)
{
    if (s_log_n < LOG_MAX) {
        s_log[s_log_n++] = reason + 1 < LOG_MARK ? reason + 1 : LOG_MARK;
    }
}

static void _log_go_on(void)                    // it started again while on battery: the record goes on
{
    int fd = open(LOG_FILE, O_RDONLY), n = fd >= 0 ? read(fd, s_log, LOG_MAX * sizeof(*s_log)) : 0;

    if (fd >= 0) {
        close(fd);
    }
    s_log_n = n > 0 ? n / (int)sizeof(*s_log) : 0;
    _log_mark(bk_misc_get_cp_reset_reason());
    _log_mark(bk_misc_get_ap_reset_reason());
    LOGI("record goes on after %d values\n", s_log_n);
}

static void _log(const battery_t *b)            // every minute while it runs on battery
{
    static uint32_t at;
    static bool on, had_usb;
    uint32_t now = rtos_get_time();

    if (b->usb || b->percent < 0) {
        on = false;
        had_usb |= b->usb;
        return;
    }
    if (!s_log && !(s_log = psram_malloc(LOG_MAX * sizeof(*s_log)))) {
        return;
    }
    if (!on) {
        on = true;
        s_log_n = 0;
        if (!had_usb) {
            _log_go_on();
        }
        at = now - 60000;
    }
    if (now - at >= 60000 && s_log_n < LOG_MAX) {
        at += 60000;
        s_log[s_log_n++] = b->mv;
        if (s_log_n % LOG_SAVE == 0) {
            _log_save();                        // in case it does not get to the end
        }
    }
}

void battery_log_print(void)
{
    uint16_t mv[10];
    int fd = -1, n, i = 0;

    if (!s_log_n) {                             // since the start there was none
        fd = open(LOG_FILE, O_RDONLY);
    }
    for (;; i += n) {
        char line[80];
        int k = 0;
        if (s_log_n) {
            n = s_log_n - i > 10 ? 10 : s_log_n - i;
            os_memcpy(mv, s_log + i, n * sizeof(mv[0]));
        } else {
            n = fd >= 0 ? read(fd, mv, sizeof(mv)) / (int)sizeof(mv[0]) : 0;
        }
        if (n <= 0) {
            break;
        }
        for (int j = 0; j < n; j++) {
            k += snprintf(line + k, sizeof(line) - k, " %d", mv[j]);
        }
        LOGI("DISCHARGE %d:%s\n", i, line);
        rtos_delay_milliseconds(5);
    }
    if (fd >= 0) {
        close(fd);
    }
    LOGI("DISCHARGE end, %d min\n", i);
}

void battery_fake(int mv)
{
    s_fake_mv = mv;
}

static bool _measure(int *bat, int *vbus)       // mV
{
    int b = _read_sure(BAT_CHAN), v = _read_sure(USB_CHAN);

    *bat = s_fake_mv == FAKE_FULL ? 4190 : s_fake_mv ? s_fake_mv : b * 2;
    *vbus = s_fake_mv == FAKE_FULL ? 5000 : s_fake_mv ? 0 : v * 156 / 56;
    return b >= 0 && v >= 0;
}

static bool _is_quiet(void)                     // nobody talks, and it is not starting
{
    switch (system_manager_instance()->m_system_status) {
        case SYSTEM_STATUS_NULL:
        case SYSTEM_STATUS_INIT:
        case SYSTEM_STATUS_SERV_CONNECT_START:
        case SYSTEM_STATUS_SERV_CONNECTING:
        case SYSTEM_STATUS_SERV_CONNECT_OK:
        case SYSTEM_STATUS_RECORDING:
        case SYSTEM_STATUS_RECORDING_DONE:
        case SYSTEM_STATUS_PLAYING:     return false;
        default:                        return true;
    }
}

static void _off(void)                          // comes back only if USB is plugged in at the last moment
{
    int bat, vbus;

    LOGI("empty: %d mV\n", s_bat.mv);
    s_bat.notice = BATTERY_EMPTY;
    dialog_module_instance()->speaker_play_prompt_tone(PROMPT_SHUTDOWN);
    for (int i = 0; i < OFF_S; i++) {
        rtos_delay_milliseconds(1000);
        if (_measure(&bat, &vbus) && vbus > USB_MV) {
            LOGI("USB, stays on\n");
            return;
        }
    }
    _log_save();
    LOGI("off\n");
    rtos_delay_milliseconds(50);
    bk_reboot_ex(RESET_SOURCE_FORCE_DEEPSLEEP); // main() goes on from there
}

static void _guard(battery_t *b)
{
    static bool asked;
    static int empty;
    static uint32_t shown_at;
    uint32_t now = rtos_get_time();
    int hour = app_ui_face_hour();

    b->notice = s_bat.notice == BATTERY_LOW && now - shown_at < LOW_SHOW_MS ? BATTERY_LOW : BATTERY_OK;
    if (b->usb || b->percent < 0) {
        asked = false;
        empty = 0;
        b->notice = BATTERY_OK;
        return;
    }
    empty = b->mv < EMPTY_MV ? empty + 1 : 0;
    if (empty >= EMPTY_READS) {
        empty = 0;
        s_bat = *b;
        _off();
        b->notice = BATTERY_OK;
        return;
    }
    if (b->percent >= LOW_AGAIN) {
        asked = false;
    } else if (b->percent <= LOW_PERCENT && !asked && _is_quiet()) {
        asked = true;
        shown_at = now;
        b->notice = BATTERY_LOW;
        LOGI("low: %d %%\n", b->percent);
        if (hour < 0 || (hour >= 7 && hour < 22)) {     // at night only the picture
            dialog_module_instance()->speaker_play_prompt_tone(PROMPT_LOW_BATTERY);
        }
    }
}

// Saving power, the Wi-Fi wakes up for the beacons of the router (every 102 ms), and each time the microphone gets a
// 10 ms pulse as loud as speech. The charging sea makes waves of it, so with USB there is no saving. While somebody
// talks there is none anyway (system_manager.c).
static void _wifi_saving(bool usb)
{
    static int was = -1;
    bool online = system_manager_instance()->m_system_status >= SYSTEM_STATUS_DEV_ACTIVED;
    int now = online ? usb : -1;        // set again after every connection

    if (now == was || !_is_quiet()) {
        return;
    }
    was = now;
    if (online) {
        bk_err_t ret = usb ? bk_wifi_sta_pm_disable() : bk_wifi_sta_pm_enable();
        LOGI("Wi-Fi saving %d, ret %d\n", !usb, ret);
    }
}

static void _task(beken_thread_arg_t arg)
{
    float mv = 0;
    int logged = -100, fake = 0, count = 0;

    for (;;) {
        int bat, vbus;
        if (!_measure(&bat, &vbus)) {
            LOGE("ADC failed\n");
        } else {
            battery_t b;
            b.usb = vbus > USB_MV;
            b.charging = b.usb && s_fake_mv != FAKE_FULL && bk_gpio_get_input(CHG_STAT_GPIO) == 0;
            b.full = b.usb && !b.charging && (s_fake_mv == FAKE_FULL || bk_gpio_get_input(CHG_DONE_GPIO) == 0);
            bool jump = b.usb != s_bat.usb || b.charging != s_bat.charging;
            if (jump || fake != s_fake_mv || bat - mv > PLUG_MV || mv - bat > PLUG_MV) {
                count = 0;                          // the voltage jumps, do not average over it
            }
            fake = s_fake_mv;
            float part = b.charging ? .04f : .2f;   // charging takes hours, and it is noisy
            count++;
            mv = count == 1 ? bat : mv + (bat - mv) * (part * count > 1 ? part : 1.0f / count);
            b.mv = (int)mv;
            b.percent = _percent(b.mv - (b.charging ? CHARGE_RISE_MV : 0));
            if (b.mv < NO_BAT_MV) {
                b.percent = -1;
                b.charging = b.full = false;
            } else if (b.charging && b.percent > 99) {
                b.percent = 99;
            } else if (b.full) {
                b.percent = 100;
            } else if (!b.usb && !jump && s_bat.percent >= 0 && b.percent > s_bat.percent && b.percent < s_bat.percent + 8) {
                b.percent = s_bat.percent;          // it recovers a little after a load: do not count up
            } else if (b.charging && count > 25 && b.percent < s_bat.percent && b.percent > s_bat.percent - 5) {
                b.percent = s_bat.percent;          // nor down while it charges
            }
            if (b.usb != s_bat.usb || b.charging != s_bat.charging || b.full != s_bat.full || b.percent - logged >= 5 || logged - b.percent >= 5) {
                LOGI("BAT %d %%, %d mV, VBUS %d mV%s\n", b.percent, b.mv, vbus, b.charging ? ", charging" : b.full ? ", full" : "");
                logged = b.percent;
            }
            _log(&b);
            _wifi_saving(b.usb);
            _guard(&b);
            s_bat = b;
        }
        for (int i = 0; i < PERIOD_MS / PLUG_CHECK_MS; i++) {
            rtos_delay_milliseconds(PLUG_CHECK_MS);
            _read(USB_CHAN);
            int v = _read(USB_CHAN) * 156 / 56;
            if (s_fake_mv != fake || (!fake && v >= 0 && (v > USB_MV) != s_bat.usb)) {
                break;
            }
        }
    }
}

void battery_init(void)
{
    bk_adc_chan_init_gpio(BAT_CHAN);
    bk_adc_chan_init_gpio(USB_CHAN);
    gpio_dev_unmap(CHG_DONE_GPIO);
    bk_gpio_disable_output(CHG_DONE_GPIO);
    bk_gpio_enable_input(CHG_DONE_GPIO);
    bk_gpio_enable_pull(CHG_DONE_GPIO);
    bk_gpio_pull_up(CHG_DONE_GPIO);
    if (rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "battery", _task, 4096, NULL) != BK_OK) {
        LOGE("no task\n");
    }
}

battery_t battery_get(void)
{
    return s_bat;
}
