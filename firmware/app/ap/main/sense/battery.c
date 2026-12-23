// Battery voltage (P25, VBAT / 2), USB power (P28, VBUS * 56 / 156) and charger state (P24, low while the
// TP4056 charges). The ADC belongs to the CP core, reading it takes some ms, so this has its own task.
// CHG_DONE_N (P21) is not used: the pin is also SWDIO, and "USB but not charging" says the same.
#include <os/os.h>
#include <components/log.h>
#include <driver/gpio.h>
#include <driver/adc.h>
#include "gpio_driver.h"

#include "battery.h"

#define TAG "bat"
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define BAT_CHAN        ADC_1       // P25
#define USB_CHAN        ADC_4       // P28
#define CHG_GPIO        GPIO_24
#define PERIOD_MS       5000
#define SAMPLES         10
#define SKIP            4           // the first ones are not settled
#define USB_MV          3500
#define CHARGE_RISE_MV  70          // the charging current lifts the voltage by about this
#define FULL_MV         4080
#define NO_BAT_MV       2500        // nothing connected

static battery_t s_bat = {.percent = -1};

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

static int _percent(int mv)         // lithium cell under a light load
{
    static const struct { short mv, percent; } t[] = {
        {3300, 0}, {3500, 5}, {3600, 10}, {3680, 20}, {3740, 30}, {3780, 40}, {3820, 50},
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

static void _task(beken_thread_arg_t arg)
{
    float mv = 0;
    int logged = -100;

    for (;;) {
        int bat = _read(BAT_CHAN), vbus = _read(USB_CHAN);
        if (bat < 0 || vbus < 0) {
            LOGE("ADC failed\n");
        } else {
            battery_t b;
            b.usb = vbus * 156 / 56 > USB_MV;
            b.charging = b.usb && bk_gpio_get_input(CHG_GPIO) == 0;
            if (b.usb != s_bat.usb || b.charging != s_bat.charging) {
                mv = 0;                             // the voltage jumps, do not average over it
            }
            mv = mv ? mv + (bat * 2 - mv) * .2f : bat * 2;
            b.mv = (int)mv;
            b.percent = _percent(b.mv - (b.charging ? CHARGE_RISE_MV : 0));
            if (b.mv < NO_BAT_MV) {
                b.percent = -1;
                b.charging = false;
            } else if (b.charging && b.percent > 99) {
                b.percent = 99;
            } else if (b.usb && !b.charging && b.mv > FULL_MV) {
                b.percent = 100;
            }
            if (b.usb != s_bat.usb || b.charging != s_bat.charging || b.percent - logged >= 5 || logged - b.percent >= 5) {
                LOGI("BAT %d %%, %d mV, VBUS %d mV%s\n", b.percent, b.mv, vbus * 156 / 56, b.charging ? ", charging" : "");
                logged = b.percent;
            }
            s_bat = b;
        }
        rtos_delay_milliseconds(PERIOD_MS);
    }
}

void battery_init(void)
{
    bk_adc_chan_init_gpio(BAT_CHAN);
    bk_adc_chan_init_gpio(USB_CHAN);
    if (rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "battery", _task, 2048, NULL) != BK_OK) {
        LOGE("no task\n");
    }
}

battery_t battery_get(void)
{
    return s_bat;
}
