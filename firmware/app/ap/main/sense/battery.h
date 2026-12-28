#pragma once
#include <stdbool.h>

typedef enum {
    BATTERY_OK,
    BATTERY_LOW,        // for some seconds, once per discharge: ask to charge
    BATTERY_EMPTY,      // the device is about to switch itself off
} battery_notice_e;

typedef struct {
    int percent;        // < 0: not known yet or no battery
    int mv;
    bool usb;           // USB power is there
    bool charging;
    bool full;          // the charger says so. USB, but neither charging nor full: the charger does not work
    battery_notice_e notice;
} battery_t;

void battery_init(void);
battery_t battery_get(void);

void battery_fake(int mv);      // for tests: as if on battery with this voltage; 0 = the real one again, 1 = as if full on USB
void battery_log_print(void);   // voltage of the last discharge, one value a minute
