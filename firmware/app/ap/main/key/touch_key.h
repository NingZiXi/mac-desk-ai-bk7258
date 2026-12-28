#pragma once
#include <stdbool.h>

// The touch key on the top (TTP223 on TOUCH_KEY_GPIO). Tap: talk / interrupt, hold 3 s: next skin; while the wooden
// fish is on the screen every touch is a strike. On the USB of a computer it presses itself without end, see touch_key.c.
void touch_key_init(void);
void touch_key_test(bool on);           // believe it always, as on battery: to try it with the serial port connected
