// See touch_key.h
#include <os/os.h>
#include <driver/gpio.h>
#include <gpio_map.h>
#include "gpio_driver.h"
#include <components/log.h>
#include "common.h"
#include "app_key.h"
#include "battery.h"
#include "muyu.h"
#include "touch_key.h"

#define TAG "tkey"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define POLL_MS         5
#define RELEASE_POLLS   4               // it counts at once, but must be off this long before the next touch
#define HOLD_MS         3000
#define SETTLE_MS       1500            // the TTP223 calibrates itself after power on

// On battery and on a phone charger it is quiet; with a computer it goes on and off several times a second
// (2026-12-27: 63 times in 14 s). So with USB power it is believed only after it has been off for QUIET_MS, no longer
// after MANY touches in MANY_MS (not while the wooden fish is shown, there this is wanted), and a tap waits for
// CONFIRM_MS whether another one follows.
#define QUIET_MS        3000
#define CONFIRM_MS      500
#define MANY            4
#define MANY_MS         5000

static volatile bool s_test;

static bool _usb(void)                  // at once; battery_get() alone needs some seconds
{
    return battery_get().usb || !bk_gpio_get_input(CHG_STAT_GPIO) || !bk_gpio_get_input(CHG_DONE_GPIO);
}

static void _task(void *arg)
{
    bool down = false, used = true, trust = false, usb = true, tap = false;
    int same = 0, count = 0;
    uint32_t down_t0 = 0, up_t0 = 0, last_on = rtos_get_time(), at[MANY] = {0};

    rtos_delay_milliseconds(SETTLE_MS);
    while (1) {
        rtos_delay_milliseconds(POLL_MS);
        uint32_t now = rtos_get_time();
        bool in = bk_gpio_get_input(TOUCH_KEY_GPIO), was = trust;

        bool u = !s_test && _usb();
        if (u != usb) {
            usb = u;
            trust = !u;
            tap = false;
            last_on = now;
        }
        if (in) {
            last_on = now;
        }
        if (!trust && now - last_on > QUIET_MS) {
            trust = true;
        }

        same = in != down ? same + 1 : 0;
        if (same >= (in ? 1 : RELEASE_POLLS)) {
            down = in;
            same = 0;
            if (down) {
                down_t0 = now;
                tap = false;
                used = !trust;
                bool game = muyu_is_visible();
                at[count++ % MANY] = now;
                if (usb && !game && count >= MANY && now - at[count % MANY] < MANY_MS) {
                    trust = false;
                    used = true;
                }
                if (game && !used) {
                    used = true;
                    muyu_strike(true);
                }
            } else if (!used) {
                tap = true;
                up_t0 = now;
            }
        }
        if (down && !used && now - down_t0 > HOLD_MS) {
            used = true;
            LOGI("hold\n");
            app_key_event(APP_EVENT_SKIN);
        }
        if (tap && (!usb || now - up_t0 > CONFIRM_MS)) {
            tap = false;
            LOGI("tap\n");
            app_key_event(APP_EVENT_DIALOG);
        }
        if (trust != was) {
            LOGI("%s, usb %d\n", trust ? "on" : "ignored until it is quiet", usb);
        }
    }
}

void touch_key_init(void)
{
    gpio_dev_unmap(TOUCH_KEY_GPIO);
    bk_gpio_disable_output(TOUCH_KEY_GPIO);
    bk_gpio_enable_input(TOUCH_KEY_GPIO);
    bk_gpio_enable_pull(TOUCH_KEY_GPIO);
    bk_gpio_pull_down(TOUCH_KEY_GPIO);
    rtos_create_thread(NULL, 5, "tkey", _task, 3 * 1024, NULL);
}

void touch_key_test(bool on)
{
    s_test = on;
}
