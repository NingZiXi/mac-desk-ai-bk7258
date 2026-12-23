#pragma once

/**
 * @brief Reset the CST820 and set up I2C1. After this LVGL gets touch points
 *        through drv_tp_read(), which this driver implements.
 * @return BK_OK when the controller answers
 */
int touch_cst820_init(void);

/** @brief For tests: a finger at x, y (pixels) for ms, swinging dx pixels to the right and back */
void touch_cst820_fake(int x, int y, int dx, int ms);
