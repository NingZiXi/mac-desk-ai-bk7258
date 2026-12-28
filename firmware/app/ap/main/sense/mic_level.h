#pragma once
#include <stdint.h>

// Loudness of the microphone, for the listening picture.
void mic_level_init(void);

// Copies the last n values, newest first (0 = background noise .. 1 = loud voice, one per 40 ms).
// Returns a counter that goes up with every new value.
uint32_t mic_level_get(float *level, int n);

// Seconds for which the loudness is still written to the serial port.
extern volatile int mic_log_s;

void mic_level_dump(void);
