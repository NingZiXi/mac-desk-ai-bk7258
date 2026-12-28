#pragma once
#include <stdbool.h>
#include <stdint.h>

// QMI8658A accelerometer on I2C1. That bus is shared with the touch chip, which is read in the LVGL
// task, so call these only from there.
int imu_init(void);

// Call every 40 ms or so. True once when the device has been shaken.
bool imu_shaken(uint32_t now_ms);

// The detector itself, acceleration in g
bool imu_detect_shake(const float a[3], uint32_t now_ms);

extern volatile uint32_t imu_fake_until;    // for tests: pretend to be shaken until then
extern bool imu_log;

// Both follow imu_shaken(), which has to be called all the time.
float imu_tilt(void);       // -1..1 to the side, against the position it has been in; > 0: right side lower
float imu_push(void);       // 0..1, how strongly it is being moved
