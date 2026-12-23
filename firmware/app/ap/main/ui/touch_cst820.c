// CST820 capacitive touch, I2C1 (P0 SCL / P1 SDA), polled by the LVGL input device.
// The SDK touch framework (CONFIG_TP) is not used: it runs on a simulated I2C whose
// default pins (P5/P8) belong to the LCD here, and it only accepts the CST816D chip id.
#include <os/os.h>
#include <components/log.h>
#include <driver/gpio.h>
#include <driver/i2c.h>
#include "gpio_driver.h"
#include "driver/drv_tp.h"

#include "common.h"
#include "touch_cst820.h"

#define TAG "touch"
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define CST820_ADDR         0x15
#define REG_FINGER_NUM      0x02    // then XH, XL, YH, YL
#define REG_CHIP_ID         0xA7    // then project id, firmware version
#define REG_DIS_AUTO_SLEEP  0xFE

static bool s_ready;
static bool s_pressed;

static bk_err_t _reg(uint8_t reg, uint8_t *data, uint32_t len, bool write)
{
    i2c_mem_param_t p = {
        .dev_addr = CST820_ADDR,
        .mem_addr = reg,
        .mem_addr_size = I2C_MEM_ADDR_SIZE_8BIT,
        .data = data,
        .data_size = len,
        .timeout_ms = 20,
    };
    return write ? bk_i2c_memory_write(TOUCH_I2C_ID, &p) : bk_i2c_memory_read(TOUCH_I2C_ID, &p);
}

int touch_cst820_init(void)
{
    i2c_config_t cfg = {
        .baud_rate = 400000,
        .addr_mode = I2C_ADDR_MODE_7BIT,
    };
    uint8_t id[3] = {0};
    uint8_t on = 1;

    gpio_dev_unmap(TOUCH_INT_GPIO);
    bk_gpio_enable_input(TOUCH_INT_GPIO);
    bk_gpio_pull_up(TOUCH_INT_GPIO);

    gpio_dev_unmap(TOUCH_RST_GPIO);
    bk_gpio_enable_output(TOUCH_RST_GPIO);
    bk_gpio_set_output_low(TOUCH_RST_GPIO);
    rtos_delay_milliseconds(20);
    bk_gpio_set_output_high(TOUCH_RST_GPIO);
    rtos_delay_milliseconds(100);

    bk_i2c_driver_init();
    bk_i2c_init(TOUCH_I2C_ID, &cfg);

    bk_err_t ret = _reg(REG_CHIP_ID, id, sizeof(id), false);
    if (ret != BK_OK) {
        LOGE("CST820 no answer: %d\n", ret);
        return ret;
    }
    _reg(REG_DIS_AUTO_SLEEP, &on, 1, true);     // asleep it does not answer I2C
    LOGI("CST820 ok, id %02x %02x %02x\n", id[0], id[1], id[2]);
    s_ready = true;
    return BK_OK;
}

static struct { int x, y, dx; uint32_t t0, until; } s_fake;

void touch_cst820_fake(int x, int y, int dx, int ms)
{
    s_fake.x = x;
    s_fake.y = y;
    s_fake.dx = dx;
    s_fake.t0 = rtos_get_time();
    s_fake.until = s_fake.t0 + ms;
}

// overrides the weak stub in lv_port_indev.c, called from the LVGL task every 30 ms
int drv_tp_read(tp_point_infor_t *point)
{
    uint8_t b[5];

    if (!s_ready || !point || _reg(REG_FINGER_NUM, b, sizeof(b), false) != BK_OK) {
        return kGeneralErr;     // the indev releases the point by itself after a few errors
    }

    uint16_t x = (b[1] & 0x0f) << 8 | b[2];
    uint16_t y = (b[3] & 0x0f) << 8 | b[4];
    bool pressed = (b[0] & 0x0f) && (b[0] & 0x0f) <= 2 && x < LCD_WIDTH && y < LCD_HEIGHT;

    uint32_t now = rtos_get_time();
    if (now < s_fake.until) {
        int t = (now - s_fake.t0) / 5 % 100;                // 0.5 s back and forth
        x = s_fake.x + s_fake.dx * (t < 50 ? t : 100 - t) / 50;
        y = s_fake.y;
        pressed = true;
    }

    if (!pressed && !s_pressed) {
        return kGeneralErr;
    }
    static uint16_t last_x, last_y;
    if (pressed) {
        last_x = x;
        last_y = y;
    }
    if (pressed != s_pressed) {
        LOGI("%s %d,%d\n", pressed ? "down" : "up", last_x, last_y);
    }
    s_pressed = pressed;
    point->m_x = last_x;
    point->m_y = last_y;
    point->m_state = pressed;
    point->m_need_continue = 0;
    return kNoErr;
}
