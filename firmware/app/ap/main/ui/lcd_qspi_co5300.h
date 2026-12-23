#pragma once

#include <driver/lcd_types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CO5300_WIDTH    460
#define CO5300_HEIGHT   460

extern const lcd_device_t lcd_device_co5300;

// Call after bk_display_open(): a frame then takes 24 ms on the wire instead of 35 ms.
void lcd_co5300_fast_write(void);

// Start listening to TE. From then on every frame (LVGL or dream) starts at a moment where the panel
// cannot scan a half-written picture. Also call it again after anything that reconfigures the TE pin.
void lcd_co5300_sync_start(void);

// Takes effect with the next frame that is sent, because the panel cannot take a command during a frame.
void lcd_co5300_brightness(int percent);

typedef struct {
    uint32_t frames;        // frames sent
    uint32_t waited;        // of these, had to wait for the next TE
    uint32_t timeouts;      // no TE at all: sent without sync
    uint32_t max_phase;     // latest start after a TE, us (at most 2000)
} lcd_co5300_sync_stat_t;

// Returns the counters since the last call and clears them.
void lcd_co5300_sync_stat(lcd_co5300_sync_stat_t *stat);

#ifdef __cplusplus
}
#endif
