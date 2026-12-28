#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "face_draw.h"
#include "mac_draw.h"

// Plays the skins "big face" (pictures: big_face.inc, dreams: face_draw.h) and "little Mac" (mac_draw.h) over the whole
// screen: what to show, touch reactions, transitions. Call everything with the LVGL lock held.
// While a face is shown nothing may change the LVGL screen: LVGL would draw over it.

#define FACE_AUTO   FACE_COUNT      // all dreams (or scenes of the Mac) one after the other

void app_ui_face_mac(bool on);       // choose the skin
// id: face_e, FACE_AUTO or a scene MAC_.. (mac_draw.h)
void app_ui_face_base(int id);   // shown until changed; FACE_NONE gives the screen back to LVGL
void app_ui_face_act(int id, uint32_t ms);   // shown on top of the base for a while
bool app_ui_face_show(int id, uint32_t ms);      // on top of everything, until a tap ends it; false: not in this skin
uint32_t app_ui_face_touched_at(void);          // lv_tick of the last touch, 0 = never

// Texts for the little Mac; they are not copied. caption NULL: the picture's own.
void app_ui_face_text(const char *caption, const char *speech, int letters);    // letters of the speech to show

// For the pages MAC_SETUP and MAC_ACTIVE, which both skins share; not copied.
void app_ui_face_setup(const char *hot_spot, const char *code);

// Battery in percent, < 0: not known. The little Mac always shows it, the big face only when it is low.
void app_ui_face_battery(int percent, bool charging);

// For the pages MAC_OFFER .. MAC_UPDATED; not copied. progress: see mac_draw.h
void app_ui_face_update(const char *version, const char *notes, int progress);

// For MAC_CHARGE, copied; the loudness is added here.
void app_ui_face_sea(const mac_sea_t *sea);

// Seconds left of a countdown, below the idle big face; < 0: none. (The little Mac shows it as caption.)
void app_ui_face_count(int seconds);

void app_ui_face_refresh(void);     // send a frame even if the picture stays the same

// The clock dream is left out until the time is known. ms: local time of day.
void app_ui_face_set_clock(uint32_t ms);
int app_ui_face_hour(void);         // 0..23, < 0: not known

// For tests: show id (FACE_NONE = back to normal) and log the frame rate; n >= 0 stops the animation there.
void app_ui_face_test(int id, int n);
