#pragma once
#include <stdbool.h>

typedef struct {
    int percent;        // < 0: not known yet or no battery
    int mv;
    bool usb;           // USB power is there
    bool charging;
} battery_t;

void battery_init(void);
battery_t battery_get(void);
