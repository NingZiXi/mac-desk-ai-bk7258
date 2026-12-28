// See app_ui_face.h.
//
// Frames do not go through LVGL: in direct mode the SDK port copies the whole 423 KB frame between the
// two PSRAM buffers after every flush, which costs more than drawing and sending together. While a face
// is shown LVGL has nothing to draw, so its two frame buffers are used here in turn: one is on the wire
// while the next one is drawn. A frame is only sent if it differs from the one on the screen.
#include <math.h>
#include <string.h>
#include <os/os.h>
#include <os/mem.h>
#include <components/log.h>
#include <driver/aon_rtc.h>
#include "lvgl.h"
#include "lv_vendor.h"
#include "components/bk_display.h"

#include "common.h"
#include "app_ui.h"
#include "app_ui_face.h"
#include "mac_draw.h"
#include "mic_level.h"
#include "muyu.h"
#include "lcd_qspi_co5300.h"

#define TAG "face"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define S               FACE_S
#define CELL            4                   // screen pixels per cell of the dreams, and of touches
#define MAC_CELL        2                   // and of the little Mac and the big face
#define TICK_MS         5
#define DREAM_STEPS     82                  // each dream in FACE_AUTO, 9 s
#define CUT_MS          420                 // one picture dissolves into the next
#define RIPPLE_MS       1500
#define TAP_CELLS       12                  // a touch that moves further is no tap
#define STROKE_CELLS    50
#define HOLD_MS         3000                // finger held still: next skin
#define LOW_PERCENT     15
#define SHIFT_MS        60000               // the Mac moves a little this often, against burn-in
#define IDLE_STEPS      44                  // the Mac is at home this long between two scenes
#define HOME_STEPS      56                  // the same for the big face: one act
#define HOME_FROM       34                  // it starts shortly before the act
#define BURST_MS        450                 // sparks where the Mac was tapped
#define STAT_MS         5000
#define FRAME_TX_MS     45                  // longer than one frame takes: up to 17 ms for TE + 24 ms on the wire
#define DAY_S           86400

extern lv_vnd_config_t vendor_config;

static beken_semaphore_t s_free;            // the frame before the last one has left the wire
static int s_fb;                            // frame buffer to draw next
static bool s_first;
static lv_timer_t *s_timer;
static int s_side = S;                      // cells per side of the picture on the screen
static uint8_t *s_cells;                    // the new picture
static uint8_t *s_small, *s_large;          // s_cells for the dreams (fast memory) and the rest
static uint8_t *s_last;                     // the one on the screen
static uint8_t *s_in_fb[2];                 // the pictures the two frame buffers hold
static int s_in_side[2];                    // their cells per side, 0 = something else
static uint8_t *s_prev;                     // the one that dissolves

static int s_base, s_act, s_show, s_test, s_shown;  // face_e, FACE_AUTO or MAC_..
static uint32_t s_base_t0, s_act_t0, s_act_until, s_show_t0, s_show_until, s_test_t0, s_cut_t0;
static int s_test_n;
static int s_repeat;                         // send the same picture again: into both frame buffers, for dumps

static bool s_mac, s_shown_mac;             // s_mac: the little Mac, by choice of the skin or for a page; else the big face
static bool s_mac_skin;
static const char *s_caption, *s_speech, *s_hot_spot, *s_code;
static int s_speech_len;
static const char *s_version, *s_notes;
static int s_progress;
static int s_percent = -1;
static bool s_charging;
static int s_count = -1;
static mac_sea_t s_sea = {.leave = -1};
static float s_level[FACE_LEVELS];
static int s_mood;                          // the last emotion of the answer, for the talking Mac
static uint32_t s_first_scene;
static uint32_t s_skip;                     // steps left out in FACE_AUTO by tapping on scenes
static uint32_t s_burst_t0;
static bool s_burst;

static bool s_down, s_redraw, s_held;
static uint32_t s_down_t0;
static lv_point_t s_p;                      // in pixels
static float s_px, s_py, s_stroke;          // in cells
static uint32_t s_touched_at;
static uint32_t s_tap[6];
static struct { float x, y; uint32_t t0; } s_ripple[FACE_RIPPLES];
static int s_ripples;

static bool s_clock_ok;
static int64_t s_clock_base;                // us of the RTC at midnight

static uint32_t s_stat_at, s_frames, s_calc_us, s_blit_us, s_wait_us, s_calc_max;

// ---- output ----

static bk_err_t _frame_done(void *frame)
{
    rtos_set_semaphore(&s_free);
    return BK_OK;
}

static void _blit(uint8_t *frame)
{
    static lv_color_t line[S * CELL];
    static lv_color_t color[MAC_COLORS];
    static bool ready;
    const int cell = S * CELL / s_side;
    uint8_t *had = s_in_fb[s_fb];

    if (!ready) {
        for (int i = 0; i < MAC_COLORS; i++) {
            uint8_t c[3];
            mac_rgb(i, c);
            color[i] = lv_color_make(c[0], c[1], c[2]);
        }
        ready = true;
    }
    bool all = s_in_side[s_fb] != s_side;
    s_in_side[s_fb] = s_side;
    for (int cy = 0; cy < s_side; cy++, had += s_side) {
        const uint8_t *c = s_cells + cy * s_side;
        if (!all && memcmp(c, had, s_side) == 0) {      // writing PSRAM is what takes long
            frame += sizeof(line) * cell;
            continue;
        }
        memcpy(had, c, s_side);
        lv_color_t *p = line;
        for (int x = 0; x < s_side; x++, p += cell) {
            p[0] = p[1] = color[c[x]];
            if (cell == CELL) {
                p[2] = p[3] = p[0];
            }
        }
        for (int y = 0; y < cell; y++, frame += sizeof(line)) {
            memcpy(frame, line, sizeof(line));
        }
    }
}

static void _send(void)
{
    frame_buffer_t *fb = vendor_config.frame_buffer[s_fb];

    uint64_t t0 = bk_aon_rtc_get_us();
    _blit(fb->frame);
    uint64_t t1 = bk_aon_rtc_get_us();
    bk_display_flush(vendor_config.handle, fb, _frame_done);
    if (s_first) {
        rtos_delay_milliseconds(FRAME_TX_MS);       // the frame before was LVGL's and reports to LVGL
        rtos_get_semaphore(&s_free, BEKEN_NO_WAIT); // left over from the last time
        s_first = false;
    } else if (rtos_get_semaphore(&s_free, 1000) != BK_OK) {
        LOGE("frame timeout\n");
    }
    s_fb ^= 1;
    s_blit_us += (uint32_t)(t1 - t0);
    s_wait_us += (uint32_t)(bk_aon_rtc_get_us() - t1);
}

// ---- touch ----

static float _unit(float v)
{
    return v < -1 ? -1 : v > 1 ? 1 : v;
}

static bool _is_page(int id)                // for a new device: touching it does nothing
{
    return id >= MAC_PAGE_FIRST && id < MAC_COUNT;
}

static bool _draws_mac(int id)             // in every skin with pictures
{
    return _is_page(id) || id == MAC_CHARGE || id == MAC_MUYU;
}

static bool _is_scene(int id)
{
    return id >= MAC_FIRST && id <= MAC_SCENE_LAST;
}

static void _tap_mac(float x, float y, uint32_t now)    // each part reacts in its own way
{
    static const uint8_t mad[4] = {FACE_LAUGH, FACE_SHY, FACE_WINK, FACE_COOL};
    static uint8_t next;

    x *= CELL / MAC_CELL;
    y *= CELL / MAC_CELL;
    switch (mac_part(x, y)) {
        case MAC_PART_SCREEN:
            if (y > 58 && y < 86) {
                app_ui_face_act(x < 112 ? FACE_OUCH_L : FACE_OUCH_R, 1200);
            } else {
                app_ui_face_act(mad[next++ % 4], 3000);
            }
            break;
        case MAC_PART_SLOT:     app_ui_face_act(FACE_EAT, 3300); break;
        case MAC_PART_LOGO:     app_ui_face_act(FACE_LOVE, 3300); break;
        case MAC_PART_CASE:     app_ui_face_act(FACE_HAPPY, 2000); break;
        case MAC_PART_KEYS:     app_ui_face_act(MAC_TYPE, 2400); break;
        case MAC_PART_MOUSE:    app_ui_face_act(MAC_MOUSE, 2860); break;
        default:                break;
    }
}

static void _tap(float x, float y, uint32_t now)
{
    int n = 0;

    if (_is_page(s_base) || s_shown == MAC_MUYU) {
        return;
    }
    s_burst = s_mac;
    s_burst_t0 = now;
    if (s_show != FACE_NONE && !face_is_dream(s_shown)) {
        s_show = FACE_NONE;
        return;
    }
    if (s_mac && _is_scene(s_shown)) {
        uint32_t cycle = DREAM_STEPS + IDLE_STEPS;      // on to the next scene
        s_skip += cycle - ((now - s_base_t0) / FACE_STEP_MS + s_skip) % cycle;
        return;
    }
    if (s_shown == MAC_CHARGE) {
        return;                             // the sea answers itself, it sees the burst
    }
    if (face_is_dream(s_shown)) {
        if (s_ripples == FACE_RIPPLES) {
            memmove(s_ripple, s_ripple + 1, sizeof(s_ripple) - sizeof(s_ripple[0]));
            s_ripples--;
        }
        s_ripple[s_ripples].x = x;
        s_ripple[s_ripples].y = y;
        s_ripple[s_ripples++].t0 = now;
        return;
    }
    memmove(s_tap, s_tap + 1, sizeof(s_tap) - sizeof(s_tap[0]));
    s_tap[5] = now;
    for (int i = 0; i < 6; i++) {
        n += s_tap[i] && now - s_tap[i] < 2500;
    }
    if (n >= 6) {
        memset(s_tap, 0, sizeof(s_tap));
        app_ui_face_act(FACE_ANGRY, 3900);
    } else if (s_shown == FACE_ANGRY || s_shown == FACE_SLEEP) {
        // too angry for anything else; asleep, a touch only wakes it (app_ui_status.c)
    } else if (s_mac) {
        _tap_mac(x, y, now);
    } else if (y > 66 && fabsf(x - 57) < 26) {
        app_ui_face_act(FACE_EAT, 3500);
    } else if (fabsf(y - 46) < 17 && fabsf(x - 33) < 14) {
        app_ui_face_act(FACE_OUCH_L, 900);
    } else if (fabsf(y - 46) < 17 && fabsf(x - 82) < 14) {
        app_ui_face_act(FACE_OUCH_R, 900);
    } else {
        app_ui_face_act(FACE_HAPPY, 1500);
    }
}

static void _touch(uint32_t now, face_in_t *in)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    bool down = indev && indev->proc.state == LV_INDEV_STATE_PRESSED;

    if (down) {
        lv_indev_get_point(indev, &s_p);
        float x = s_p.x / (float)CELL, y = s_p.y / (float)CELL;
        if (!s_down) {
            s_stroke = 0;
            s_held = false;
            s_down_t0 = now;
            if (s_shown == MAC_MUYU) {
                muyu_strike(false);           // at once, not when the finger leaves
            }
        } else {
            s_stroke += fabsf(x - s_px) + fabsf(y - s_py);
        }
        s_px = x;
        s_py = y;
        s_touched_at = now ? now : 1;
        if (!s_held && now - s_down_t0 > HOLD_MS && s_stroke <= TAP_CELLS) {
            s_held = true;
            if (s_base == MAC_MUYU) {
                muyu_close();
            } else if (!_is_page(s_base)) {
                app_ui_next_skin();
            }
        }
        if (s_stroke > STROKE_CELLS && !face_is_dream(s_shown) && !_is_scene(s_shown) && s_shown != FACE_SLEEP && s_shown != MAC_CHARGE) {
            app_ui_face_act(FACE_PET, 900);
        }
        in->gx = _unit((x - 57) / 45);
        in->gy = _unit((y - 50) / 45);
    } else if (s_down && s_stroke <= TAP_CELLS && !s_held) {
        _tap(s_px, s_py, now);
    }
    s_down = down;
    in->gaze = down;
}

// ---- what to show ----

static face_e _dream_at(uint32_t i)
{
    int n = FACE_DREAM_LAST - FACE_DREAM_FIRST + 1;
    if (s_clock_ok) {
        return FACE_DREAM_FIRST + i % n;
    }
    face_e id = FACE_DREAM_FIRST + i % (n - 1);
    return id >= FACE_CLOCK ? id + 1 : id;
}

static int _pick(uint32_t now, float *n)
{
    int id = s_base;
    uint32_t t0 = s_base_t0;

    if (s_test != FACE_NONE) {
        id = s_test;
        t0 = s_test_t0;
    } else if (_is_page(s_base) || s_base == MAC_MUYU) {
        // nothing goes on top of it
    } else if (s_show != FACE_NONE && (int32_t)(now - s_show_until) < 0) {
        id = s_show;
        t0 = s_show_t0;
    } else if (s_act != FACE_NONE && (int32_t)(now - s_act_until) < 0) {
        id = s_act;
        t0 = s_act_t0;
        if (s_mac && (s_base == FACE_TALK || s_base == FACE_LISTEN)) {
            id = s_base;                    // must not cover the text; it talks with that face instead
            t0 = s_base_t0;
        }
    } else {
        s_act = FACE_NONE;
    }
    if (id != s_show || t0 != s_show_t0) {
        s_show = FACE_NONE;                 // over
    }
    uint32_t ms = now - t0;
    if (s_mac) {
        if (id == FACE_AUTO) {              // scene, a moment at home, next scene ..
            uint32_t each = (DREAM_STEPS + IDLE_STEPS) * FACE_STEP_MS;
            ms += s_skip * FACE_STEP_MS;
            uint32_t i = ms / each;
            ms %= each;
            if (ms < DREAM_STEPS * FACE_STEP_MS) {
                id = MAC_FIRST + (i * 3 + s_first_scene) % (MAC_SCENE_LAST - MAC_FIRST + 1);
            } else {                        // each time another little act
                id = FACE_IDLE;
                ms += (i * IDLE_STEPS - DREAM_STEPS) * FACE_STEP_MS;
            }
        } else if (_is_scene(id)) {         // in tests: over and over
            ms %= DREAM_STEPS * FACE_STEP_MS;
        } else if (face_is_dream(id)) {
            id = FACE_IDLE;
        }
    } else if (id > FACE_AUTO) {
        id = FACE_IDLE;
    } else if (id == FACE_AUTO) {
        uint32_t each = (DREAM_STEPS + HOME_STEPS) * FACE_STEP_MS, i = ms / each;
        ms %= each;
        if (ms < DREAM_STEPS * FACE_STEP_MS) {
            id = _dream_at(i);
        } else {
            id = FACE_IDLE;
            ms -= (DREAM_STEPS - HOME_FROM) * FACE_STEP_MS;
        }
    }
    *n = s_test != FACE_NONE && s_test_n >= 0 ? s_test_n : ms / (float)FACE_STEP_MS;
    return id;
}

static void _stat(uint32_t now)
{
    uint32_t el = now - s_stat_at;

    if (el < STAT_MS) {
        return;
    }
    if (s_test != FACE_NONE && s_frames) {
        lcd_co5300_sync_stat_t te;
        lcd_co5300_sync_stat(&te);
        LOGI("FACE %s: %d.%d fps, calc %d us (max %d), blit %d us, wait %d us, latest start %d us after TE, %d without\n",
             mac_name(s_shown), s_frames * 1000 / el, s_frames * 10000 / el % 10, s_calc_us / s_frames, s_calc_max,
             s_blit_us / s_frames, s_wait_us / s_frames, te.max_phase, te.timeouts);
    }
    s_stat_at = now;
    s_frames = s_calc_us = s_blit_us = s_wait_us = s_calc_max = 0;
}

static void _draw_fine(int id, float n, const face_in_t *t, uint32_t now)
{
    static const int8_t shift[8][2] = {{0, 0}, {2, 1}, {3, 3}, {1, 4}, {-1, 3}, {-3, 1}, {-3, -2}, {-1, -1}};
    static mac_muyu_t fish;
    const int8_t *d = shift[now / SHIFT_MS % 8];
    uint32_t s = (uint32_t)((bk_aon_rtc_get_us() - s_clock_base) / 1000000 % DAY_S);
    mac_in_t in = {
        .hour = s_clock_ok ? (int)(s / 3600) : -1, .min = s / 60 % 60,
        .battery = s_percent < 0 ? -1 : (s_percent + 12) / 25, .charging = s_charging,
        .level = s_test == FACE_NONE ? s_level : NULL,
        .caption = id == s_base ? s_caption : NULL,
        .speech = s_speech, .speech_len = s_speech_len,
        .sea = &s_sea, .hot_spot = s_hot_spot, .code = s_code,
        .version = s_version, .notes = s_notes, .progress = s_progress,
        .mood = s_mood, .gaze = t->gaze, .gx = t->gx, .gy = t->gy,
        .burst = s_burst ? (now - s_burst_t0) / (float)BURST_MS : -1,
        .bx = s_px * CELL / MAC_CELL, .by = s_py * CELL / MAC_CELL,
    };

    if (id == MAC_MUYU) {
        muyu_get(&fish);
        in.muyu = &fish;
    }
    if (s_test == FACE_NONE) {
        in.dx = d[0];
        in.dy = d[1];
    }
    (s_mac ? mac_draw : big_draw)(id, n, &in, s_cells);
    if (id == FACE_SLEEP) {                 // all night: dark
        for (int i = 0; i < MAC_S * MAC_S; i++) {
            s_cells[i] = mac_dim(s_cells[i]);
        }
    }
}

static void _box(int x, int y, int w, int h, uint8_t c)     // on the grid of the dreams, whatever the picture has
{
    const int k = s_side / S;
    for (int i = y * k; i < (y + h) * k; i++) {
        memset(s_cells + i * s_side + x * k, c, w * k);
    }
}

static void _low_battery(int n)             // small red sign on the big face
{
    if (s_percent < 0 || s_percent > LOW_PERCENT || s_charging || n % 10 >= 7) {
        return;
    }
    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 13; x++) {
            bool on = x == 12 ? y > 1 && y < 4 : y == 0 || y == 5 || x == 0 || x == 11 || (x < 4 && x > 1 && y > 1 && y < 4);
            _box(12 + x, 9 + y, 1, 1, on ? CELL_RED : CELL_BG);
        }
    }
}

static void _count(int left)                // minutes and seconds
{
    static const uint16_t font[11] = {      // 3 x 5 cells, top left first; the last one is ":"
        075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 002020,
    };
    const int k = 3;
    int d[6], n = 0, m = LV_MIN(left / 60, 999);

    if (m >= 100) {
        d[n++] = m / 100;
    }
    d[n++] = m / 10 % 10;
    d[n++] = m % 10;
    d[n++] = 10;
    d[n++] = left % 60 / 10;
    d[n++] = left % 10;
    int x0 = (S - n * 4 * k + k) / 2, y0 = 95;
    for (int c = 0; c < n; c++) {
        for (int i = 0; i < 15 * k * k; i++) {
            int x = i % (3 * k), y = i / (3 * k);
            if (font[d[c]] >> (14 - y / k * 3 - x / k) & 1) {
                _box(x0 + c * 4 * k + x, y0 + y, 1, 1, CELL_DIM);
            }
        }
    }
}

static void _keep_old(bool fine)                 // the picture on the screen becomes the one that dissolves
{
    int side = fine ? MAC_S : S;

    for (int y = 0, i = 0; y < side; y++) {
        const uint8_t *row = s_last + y * s_side / side * s_side;
        for (int x = 0; x < side; x++) {
            s_prev[i++] = row[x * s_side / side];
        }
    }
    s_side = side;
    s_cells = fine ? s_large : s_small;
    memcpy(s_last, s_prev, side * side);
}

static void _tick(lv_timer_t *timer)
{
    static face_in_t last_in;
    static int last_n;
    uint32_t now = lv_tick_get();
    face_in_t in = {0};
    float n;

    _touch(now, &in);
    int id = _pick(now, &n);
    bool fine = s_mac || !face_is_dream(id);            // the dreams have larger cells
    if (id != s_shown || s_mac != s_shown_mac) {
        _keep_old(fine);
        s_shown_mac = s_mac;
        s_cut_t0 = now;
        s_shown = id;
        LOGI("show %s%s\n", s_mac ? "mac " : "", mac_name(id));
        s_ripples = 0;
        s_redraw = true;
    }
    if (id == FACE_LISTEN && s_test == FACE_NONE) {     // follows the voice, not only the animation steps
        static uint32_t heard;
        uint32_t h = mic_level_get(s_level, FACE_LEVELS);
        s_redraw |= h != heard;
        heard = h;
        in.level = s_level;
    }
    if (id == MAC_CHARGE) {                             // moves to what it hears
        float l[3];
        mic_level_get(l, 3);
        s_sea.loud = LV_MAX(LV_MAX(l[0], l[1]), l[2]);
    }
    float cut = (now - s_cut_t0) / (float)CUT_MS;
    if (cut < 1) {
        s_redraw = true;
    }
    // It moves smoothly (16: a new position in every frame), but leaves time for the audio while it listens and talks
    int part = id == FACE_SLEEP ? (s_mac ? 1 : 2) : id == FACE_LISTEN || id == FACE_TALK ? 2 : id == MAC_CHARGE && s_sea.quiet > .9f ? 1 : 16;
    int step = (int)(n * part);
    if (s_burst) {
        s_burst = now - s_burst_t0 < BURST_MS;
        s_redraw = true;
    }
    if (face_is_dream(id)) {
        while (s_ripples && now - s_ripple[0].t0 >= RIPPLE_MS) {
            memmove(s_ripple, s_ripple + 1, sizeof(s_ripple) - sizeof(s_ripple[0]));
            s_ripples--;
        }
        in.ripples = s_ripples;
        for (int i = 0; i < s_ripples; i++) {
            in.ripple[i].x = s_ripple[i].x;
            in.ripple[i].y = s_ripple[i].y;
            in.ripple[i].age = (now - s_ripple[i].t0) / (float)RIPPLE_MS;
        }
        uint32_t s = (uint32_t)((bk_aon_rtc_get_us() - s_clock_base) / 1000000 % DAY_S);
        in.hour = s / 3600;
        in.min = s / 60 % 60;
        in.sec = s % 60;
    } else if (!s_redraw && step == last_n && in.gaze == last_in.gaze &&
               in.gx == last_in.gx && in.gy == last_in.gy) {
        return;
    }
    last_in = in;
    last_n = step;

    uint64_t t = bk_aon_rtc_get_us();
    if (fine) {
        _draw_fine(id, step / (float)part, &in, now);
    } else {
        face_draw(id, n, &in, s_cells);
    }
    if (!s_mac) {
        if (s_test == FACE_NONE) {
            _low_battery((int)n);
            if (s_count >= 0 && id == FACE_IDLE) {
                _count(s_count);
            }
        }
    }
    if (cut < 1) {
        int level = (int)(cut * 64);
        for (int y = 0, i = 0; y < s_side; y++) {
            for (int x = 0; x < s_side; x++, i++) {
                if (face_bayer[y & 7][x & 7] >= level) {
                    s_cells[i] = s_prev[i];
                }
            }
        }
    } else {
        s_redraw = s_repeat > 0;
    }
    if (!s_first && memcmp(s_cells, s_last, s_side * s_side) == 0 && (cut < 1 || s_repeat-- <= 0)) {
        s_repeat = LV_MAX(s_repeat, 0);
        return;
    }
    memcpy(s_last, s_cells, s_side * s_side);
    uint32_t us = (uint32_t)(bk_aon_rtc_get_us() - t);
    s_calc_us += us;
    s_calc_max = LV_MAX(s_calc_max, us);
    s_frames++;
    _send();
    _stat(now);
}

// ---- interface ----

static void *_fast(size_t n)
{
    return os_malloc(n);
}

static void *_big(size_t n)
{
    return psram_malloc(n);
}

static bool _init(void)
{
    if (!s_free) {
        rtos_init_semaphore_ex(&s_free, 1, 0);
    }
    s_small = s_small ? s_small : os_malloc(S * S);
    s_large = s_large ? s_large : psram_malloc(MAC_S * MAC_S);
    s_last = s_last ? s_last : psram_malloc(MAC_S * MAC_S);
    s_prev = s_prev ? s_prev : psram_malloc(MAC_S * MAC_S);
    for (int i = 0; i < 2; i++) {
        s_in_fb[i] = s_in_fb[i] ? s_in_fb[i] : psram_malloc(MAC_S * MAC_S);
    }
    return s_free && s_small && s_large && s_last && s_prev && s_in_fb[0] && s_in_fb[1] && face_draw_init(_fast, _big);
}

static void _update(void)                   // take the screen or give it back
{
    bool on = s_base != FACE_NONE || s_test != FACE_NONE;

    s_mac = s_mac_skin || _draws_mac(s_test != FACE_NONE ? s_test : s_base);

    if (on && !s_timer) {
        if (!_init()) {
            LOGE("no memory\n");
            return;
        }
        lv_refr_now(NULL);                  // or LVGL would still draw what is pending
        lv_disp_draw_buf_t *db = lv_disp_get_draw_buf(lv_disp_get_default());
        s_fb = db->buf_act == (void *)vendor_config.frame_buffer[1]->frame;     // the one not on the wire
        s_first = true;
        s_in_side[0] = s_in_side[1] = 0;    // LVGL's picture
        s_down = false;
        s_shown = FACE_NONE;
        memset(s_last, CELL_BG, MAC_S * MAC_S);
        s_timer = lv_timer_create(_tick, TICK_MS, NULL);
    } else if (!on && s_timer) {
        lv_timer_del(s_timer);
        s_timer = NULL;
        rtos_delay_milliseconds(FRAME_TX_MS);       // LVGL does not wait for the last frame
        lv_obj_invalidate(lv_scr_act());
    }
}

void app_ui_face_mac(bool on)
{
    s_mac_skin = on;
    _update();
}

void app_ui_face_setup(const char *hot_spot, const char *code)
{
    s_hot_spot = hot_spot;
    s_code = code;
}

void app_ui_face_update(const char *version, const char *notes, int progress)
{
    s_version = version;
    s_notes = notes;
    s_progress = progress;
}

void app_ui_face_text(const char *caption, const char *speech, int letters)
{
    s_speech_len = letters;
    s_caption = caption;
    s_speech = speech;
}

void app_ui_face_battery(int percent, bool charging)
{
    s_percent = percent;
    s_charging = charging;
}

void app_ui_face_sea(const mac_sea_t *sea)
{
    float loud = s_sea.loud;
    s_sea = *sea;
    s_sea.loud = loud;
}

void app_ui_face_count(int seconds)
{
    s_count = seconds;
}

void app_ui_face_refresh(void)
{
    s_repeat = LV_MAX(s_repeat, 1);
    s_redraw = true;
}

void app_ui_face_base(int id)
{
    if (id != s_base) {
        s_base = id;
        s_base_t0 = lv_tick_get();
        if (id == FACE_LISTEN) {
            s_act = FACE_NONE;              // show at once that it listens
        }
        if (id == FACE_LISTEN || id == FACE_IDLE) {
            s_mood = FACE_NONE;
        }
        if (id == FACE_AUTO) {              // not always the same one first
            s_first_scene = s_base_t0 / 7;
            s_skip = 0;
        }
        _update();
    }
}

void app_ui_face_act(int id, uint32_t ms)
{
    uint32_t now = lv_tick_get();

    if (id != s_act) {
        s_act = id;
        s_act_t0 = now;
    }
    s_act_until = now + ms;
    if (id <= FACE_OUCH_R) {
        s_mood = id;
    }
}

bool app_ui_face_show(int id, uint32_t ms)
{
    bool ok = id == FACE_HAPPY || id == FACE_SLEEP || (id >= FACE_WINK && id <= FACE_EAT) ||
              (s_mac ? _is_scene(id) : face_is_dream(id) && (id != FACE_CLOCK || s_clock_ok));

    if (ok) {
        s_show = id;
        s_show_t0 = lv_tick_get();
        s_show_until = s_show_t0 + ms;
    }
    return ok;
}

uint32_t app_ui_face_touched_at(void)
{
    return s_touched_at;
}

void app_ui_face_set_clock(uint32_t ms)
{
    s_clock_base = (int64_t)bk_aon_rtc_get_us() - (int64_t)(ms % (DAY_S * 1000)) * 1000;
    s_clock_ok = true;
}

int app_ui_face_hour(void)
{
    return s_clock_ok ? (int)((bk_aon_rtc_get_us() - s_clock_base) / 1000000 % DAY_S / 3600) : -1;
}

void app_ui_face_test(int id, int n)
{
    s_test = id;
    s_test_n = n;
    s_repeat = n >= 0 ? 2 : 0;
    s_test_t0 = s_stat_at = lv_tick_get();
    s_frames = s_calc_us = s_blit_us = s_wait_us = s_calc_max = 0;
    s_redraw = true;
    _update();
}
