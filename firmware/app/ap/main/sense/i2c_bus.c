// See i2c_bus.h
#include <string.h>
#include <os/os.h>
#include <components/log.h>
#include <driver/i2c.h>

#include "common.h"
#include "i2c_bus.h"

#define TAG "i2c_bus"
#define LOGW(...) BK_LOGW(TAG, ##__VA_ARGS__)

#define TIMEOUT_MS  1000        // a missing chip does not take that long, it is an error at once
#define SLOW_MS     200         // up to 50 is normal while an upgrade is being written

static beken_mutex_t s_lock;
static uint8_t s_buf[I2C_BUS_MAX];      // stays valid whenever the interrupt writes to it

static int _open(void)
{
    i2c_config_t cfg = {
        .baud_rate = 400000,
        .addr_mode = I2C_ADDR_MODE_7BIT,
    };
    return bk_i2c_init(TOUCH_I2C_ID, &cfg);
}

int i2c_bus_init(void)
{
    if (!s_lock && rtos_init_mutex(&s_lock) != BK_OK) {
        return BK_FAIL;
    }
    bk_i2c_driver_init();
    return _open();
}

int i2c_bus_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint32_t len, bool write)
{
    i2c_mem_param_t p = {
        .dev_addr = addr,
        .mem_addr = reg,
        .mem_addr_size = I2C_MEM_ADDR_SIZE_8BIT,
        .data = s_buf,
        .data_size = len,
        .timeout_ms = TIMEOUT_MS,
    };

    if (!s_lock || len > sizeof(s_buf)) {
        return BK_FAIL;
    }
    rtos_lock_mutex(&s_lock);
    if (write) {
        memcpy(s_buf, data, len);
    }
    uint32_t t = rtos_get_time();
    int ret = write ? bk_i2c_memory_write(TOUCH_I2C_ID, &p) : bk_i2c_memory_read(TOUCH_I2C_ID, &p);
    t = rtos_get_time() - t;
    if (t >= TIMEOUT_MS) {      // reported as BK_OK; start again, or its late end would count for the next one
        LOGW("0x%02x no end after %d ms, reset\n", addr, (int)t);
        bk_i2c_deinit(TOUCH_I2C_ID);
        _open();
        ret = BK_FAIL;
    } else if (t > SLOW_MS) {
        LOGW("0x%02x took %d ms\n", addr, (int)t);
    }
    if (ret == BK_OK && !write) {
        memcpy(data, s_buf, len);
    }
    rtos_unlock_mutex(&s_lock);
    return ret;
}
