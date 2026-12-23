#pragma once
#include <stdbool.h>
#include <stdint.h>

// I2C1: touch chip and accelerometer. Use this, not bk_i2c_memory_read(): when that one times out it
// says BK_OK, and its interrupt still writes the late bytes to the caller's buffer. The buffer was on
// the stack of the LVGL task, and the first flash erase of an upgrade (which holds everything up for
// longer than the 20 ms allowed) crashed the device.
#define I2C_BUS_MAX     16      // bytes per transfer

int i2c_bus_init(void);

/** @return BK_OK, or an error when the chip does not answer; data is then unchanged */
int i2c_bus_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint32_t len, bool write);
