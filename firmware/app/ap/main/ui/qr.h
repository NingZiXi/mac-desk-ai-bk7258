#pragma once
#include <stdint.h>
#include <stdbool.h>

// A QR code of 25x25 (version 2, error correction L) for up to 32 bytes. Plain C; checked by tests/setup_test.py.
#define QR_N    25
#define QR_MAX  32
bool qr_make(const char *text, uint8_t cell[QR_N][QR_N]);      // 1 = dark; false: too long
