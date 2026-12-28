// Single-screen status page (460x460 AMOLED, black background = pixels off).
//   top     state dot + state text
//   middle  five bars that move while listening / speaking
//   bottom  what the user said (grey) and the answer (white)
// This page is only shown with the "text" skin. Otherwise the big face or the little Mac (app_ui_face.h)
// takes the whole screen; setting up a new device has pages of its own (MAC_SETUP ..) in every skin.
// The state is polled from system_manager in an LVGL timer, so no hooks are needed there.
#include <stdio.h>
#include <string.h>
#include <os/os.h>
#include <os/str.h>
#include <components/log.h>
#include "lvgl.h"
#include "lv_vendor.h"

#include "common.h"
#include "app_ui.h"
#include "app_ui_face.h"
#include "display_module.h"
#include "system_manager.h"
#include "env_module.h"
#include "mic_level.h"
#include "imu_qmi8658.h"
#include "battery.h"
#include "countdown.h"
#include "muyu.h"
#include "speech.h"
#include "mac_draw.h"
#include "lcd_qspi_co5300.h"
#include "wifi_setup.h"
#include "update.h"

LV_FONT_DECLARE(font_cn_28);

#define TAG "ui"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define UI_PERIOD_MS    40
#define IDLE_CLEAR_MS   15000       // clear the last dialog this long after it ended
#define DREAM_AFTER_MS  20000       // nothing happened for this long: start dreaming
#define SLEEP_AFTER_MS  600000      // then fall asleep (nearly black)
#define EMOTION_MS      2500
#define DIZZY_MS        3500
#define PLAY_MS         9000        // a scene on demand
#define PLAY_FACE_MS    4000        // a face on demand
#define NIGHT_FROM      23          // hours
#define NIGHT_TO        7
#define NIGHT_PERCENT   40          // of the brightness that is set, at night while nobody uses it
#define SLEEP_PERCENT   25          // the same while it sleeps
#define CHARGE_PERCENT  30          // the same on the charging page when nobody is there
#define CALM_MS         300000      // nobody is there: not touched for this long, by day ..
#define CALM_NIGHT_MS   60000       // .. and at night
#define LEAVE_MS        4500        // the water runs off after the cable was pulled out
#define STOPPED_MS      15000       // plugged in, but the charger does nothing for this long: say so
#define GREET_MS        15000       // at power-on it greets first
#define DIM_LOWEST      3
#define DIM_MS          3000        // it gets dark slowly
#define LIGHT_MS        300         // and bright quickly
#define OFFER_MS        20000       // asks this long whether to install the new version
#define BAR_NUM         5
#define BAR_W           16
#define BAR_GAP         16
#define BAR_MIN         16
#define BAR_CENTER_Y    160
#define TEXT_W          380
#define TEXT_MAX        384

typedef enum { MOOD_IDLE, MOOD_BUSY, MOOD_LISTEN, MOOD_SPEAK, MOOD_WARN } mood_t;

typedef struct {
    const char *text;
    const char *hint;       // shown in the text area while there is no dialog
    mood_t mood;
} state_view_t;

static const uint32_t s_color[] = {
    [MOOD_IDLE]   = 0x6B7280,
    [MOOD_BUSY]   = 0xE0A030,
    [MOOD_LISTEN] = 0x35B8FF,
    [MOOD_SPEAK]  = 0x3DDC84,
    [MOOD_WARN]   = 0xFF5A4F,
};

static lv_obj_t *s_dot, *s_state, *s_bar[BAR_NUM], *s_user, *s_reply, *s_touch;
static uint32_t s_idle_since;
static bool s_has_text;
static int s_skin;                              // app_ui_skin_e
static int s_bright = 80;                       // percent, as in the init sequence of the panel
static volatile int s_bright_want = -1;
static volatile int s_skin_want = -1;           // set from other tasks, taken over in _tick
static const char *volatile s_setup_why;
static char s_code[12];
static char s_user_txt[TEXT_MAX];               // the label follows when the page is shown

static state_view_t _view(system_status_e st)
{
    switch (st) {
        case SYSTEM_STATUS_NULL:
        case SYSTEM_STATUS_INIT:            return (state_view_t){"启动中", "", MOOD_BUSY};
        case SYSTEM_STATUS_NET_NULL:        return (state_view_t){"等待配网", "请用手机连接设备热点", MOOD_WARN};
        case SYSTEM_STATUS_NET_CONFIGING:   return (state_view_t){"配网中", "", MOOD_BUSY};
        case SYSTEM_STATUS_NET_DISCONNECT:  return (state_view_t){"网络已断开", "", MOOD_WARN};
        case SYSTEM_STATUS_NET_CONNECTING:
        case SYSTEM_STATUS_NET_CONFIG_DONE: return (state_view_t){"连接网络", "", MOOD_BUSY};
        case SYSTEM_STATUS_NET_CONNECTED:   return (state_view_t){"连接服务器", "", MOOD_BUSY};
        case SYSTEM_STATUS_DEV_ACTIVING:    return (state_view_t){"等待激活", "", MOOD_WARN};
        case SYSTEM_STATUS_SERV_CONNECT_START:
        case SYSTEM_STATUS_SERV_CONNECTING: return (state_view_t){"连接中", "", MOOD_BUSY};
        case SYSTEM_STATUS_SERV_CONNECT_OK:
        case SYSTEM_STATUS_RECORDING:       return (state_view_t){"聆听中", "请说话", MOOD_LISTEN};
        case SYSTEM_STATUS_RECORDING_DONE:  return (state_view_t){"思考中", "", MOOD_BUSY};
        case SYSTEM_STATUS_PLAYING:         return (state_view_t){"说话中", "", MOOD_SPEAK};
        default:                            return (state_view_t){"待机", "按一下按键开始对话", MOOD_IDLE};
    }
}

static int _face(system_status_e st)
{
    switch (st) {
        case SYSTEM_STATUS_NULL:
        case SYSTEM_STATUS_INIT:
        case SYSTEM_STATUS_NET_CONFIG_DONE:
        case SYSTEM_STATUS_NET_CONNECTING:
        case SYSTEM_STATUS_NET_CONNECTED:   return FACE_BOOT;
        case SYSTEM_STATUS_NET_NULL:        return MAC_SETUP;   // pages, the same in every skin
        case SYSTEM_STATUS_NET_CONFIGING:   return MAC_JOIN;
        case SYSTEM_STATUS_DEV_ACTIVING:    return MAC_ACTIVE;
        case SYSTEM_STATUS_NET_DISCONNECT:  return FACE_OFF;
        case SYSTEM_STATUS_SERV_CONNECT_START:
        case SYSTEM_STATUS_SERV_CONNECTING:
        case SYSTEM_STATUS_RECORDING_DONE:  return FACE_THINK;
        case SYSTEM_STATUS_SERV_CONNECT_OK:
        case SYSTEM_STATUS_RECORDING:       return FACE_LISTEN;
        case SYSTEM_STATUS_PLAYING:         return FACE_TALK;
        default:                            return FACE_IDLE;
    }
}

// Copy text, dropping characters the font does not have (emoji, rare characters).
static void _set_text(lv_obj_t *label, const char *text)
{
    static char buf[TEXT_MAX];
    size_t n = 0;

    for (uint32_t i = 0; text[i];) {
        uint32_t start = i;
        uint32_t cp = _lv_txt_encoded_next(text, &i);
        lv_font_glyph_dsc_t g;
        if (i == start) {
            break;
        }
        if (cp != '\n' && !lv_font_get_glyph_dsc_fmt_txt(&font_cn_28, &g, cp, 0)) {
            continue;
        }
        if (n + (i - start) >= sizeof(buf)) {
            break;
        }
        memcpy(buf + n, text + start, i - start);
        n += i - start;
    }
    buf[n] = 0;
    if (strcmp(buf, lv_label_get_text(label)) != 0) {
        lv_label_set_text(label, buf);
    }
}

static void _bars(mood_t mood, uint32_t now)
{
    // per-bar speed keeps the bars from moving in lockstep
    static const uint16_t speed[BAR_NUM] = {31, 43, 37, 47, 29};
    static const uint8_t height[BAR_NUM] = {60, 90, 120, 90, 60};

    for (int i = 0; i < BAR_NUM; i++) {
        lv_coord_t h = BAR_MIN;
        if (mood == MOOD_LISTEN || mood == MOOD_SPEAK) {
            int32_t s = lv_trigo_sin((now * speed[i] / (mood == MOOD_SPEAK ? 60 : 160) + i * 70) % 360);
            h += (height[i] >> (mood == MOOD_LISTEN)) * (s + LV_TRIGO_SIN_MAX) / (2 * LV_TRIGO_SIN_MAX);
        }
        h &= ~1;
        if (h != lv_obj_get_height(s_bar[i])) {
            lv_obj_set_height(s_bar[i], h);
            lv_obj_set_y(s_bar[i], BAR_CENTER_Y - h / 2);
        }
    }
}

static void _touch_dot(void)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    if (indev && indev->proc.state == LV_INDEV_STATE_PRESSED) {
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        lv_obj_set_pos(s_touch, p.x - 20, p.y - 20);
        lv_obj_clear_flag(s_touch, LV_OBJ_FLAG_HIDDEN);
    } else if (!lv_obj_has_flag(s_touch, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(s_touch, LV_OBJ_FLAG_HIDDEN);
    }
}

static bool _is_night(void)
{
    int hour = app_ui_face_hour();
    return hour >= 0 && (hour >= NIGHT_FROM || hour < NIGHT_TO);
}

// The charging page takes the place of dreams and sleep as long as the cable is plugged in, also when the battery
// is full, and says goodbye when it is pulled out. rest: the device has nothing to do. Returns whether to show it;
// s_sea is what it shows.
static mac_sea_t s_sea = {.leave = -1};

static bool _charging(const battery_t *b, bool rest, uint32_t now)
{
    static bool was_on, was_full, showing;
    static uint32_t left_at, last, stopped_at;
    bool on = b->usb && b->percent >= 0;
    bool full = on && (b->full || (was_full && b->percent >= 90));     // now and then it tops up
    float dt = LV_MIN(now - last, 200);

    last = now;
    if (on && !was_on) {
        LOGI("charging page: plugged in\n");
        if (rest && now > GREET_MS) {
            s_idle_since = now - DREAM_AFTER_MS;    // at once
        }
    }
    if (full && !was_full) {
        LOGI("charging page: full\n");
    }
    if (was_on && !on) {
        left_at = now;
        if (!showing || b->usb) {
            left_at -= LEAVE_MS;                    // nothing to say goodbye to
        }
    }
    was_on = on;
    was_full = full;
    if (!on || b->charging || full) {
        stopped_at = now;
    }

    uint32_t quiet = now - s_idle_since;
    s_sea.leave = on || now - left_at >= LEAVE_MS || !showing ? -1 : (now - left_at) / (float)LEAVE_MS;
    bool show = rest && (s_sea.leave >= 0 || (on && (int32_t)quiet >= DREAM_AFTER_MS));
    if (showing && !show && !on) {
        s_idle_since = now;                         // awake for a moment
    }
    bool calm = show && on && quiet - DREAM_AFTER_MS > (_is_night() ? CALM_NIGHT_MS : CALM_MS);
    s_sea.quiet = !show ? 0 : calm ? LV_MIN(1, s_sea.quiet + dt / 4000) : LV_MAX(0, s_sea.quiet - dt / 600);
    s_sea.percent = b->percent;
    s_sea.full = full;
    s_sea.stopped = now - stopped_at > STOPPED_MS;
    s_sea.tilt = imu_tilt();
    s_sea.push = imu_push();
    showing = show;
    return show;
}

// Which face, once nothing happens: it dreams, later it sleeps. Touching it while it dreams only
// stirs the picture and keeps it from falling asleep.
static int _resting(int f, system_status_e st, const battery_t *bat, uint32_t now)
{
    static uint32_t seen;
    static int last;
    uint32_t touched = app_ui_face_touched_at();

    if (touched != seen) {
        seen = touched;
        s_idle_since = last == FACE_AUTO || last == MAC_CHARGE ? touched - DREAM_AFTER_MS : touched;
    }
    // also while the server cannot be reached: nothing else to show then
    bool rest = f == FACE_IDLE || st == SYSTEM_STATUS_NET_CONNECTED;
    if (_charging(bat, rest, now)) {
        f = MAC_CHARGE;
    } else if (rest) {
        uint32_t quiet = now - s_idle_since;
        f = (int32_t)quiet < DREAM_AFTER_MS ? f : quiet >= SLEEP_AFTER_MS ? FACE_SLEEP : FACE_AUTO;
    }
    last = f;
    return f;
}

static void _take_brightness(void)
{
    int want = s_bright_want;

    if (want < 0) {
        return;
    }
    s_bright_want = -1;
    if (want != s_bright) {
        s_bright = want;
        LOGI("brightness %d\n", want);
        env_module_instance()->setBrightness(&want);
    }
}

// What the panel gets: less while it sleeps, and at night while it only dreams. f: the face shown.
static void _dim(int f, uint32_t now)
{
    static float level = -1;
    static uint32_t last;
    static int sent = -1;
    int part = f == FACE_SLEEP ? SLEEP_PERCENT : f == FACE_AUTO && _is_night() ? NIGHT_PERCENT :
               f == MAC_CHARGE && s_sea.quiet > .5f ? CHARGE_PERCENT : 100;
    int want = LV_MAX(s_bright * part / 100, LV_MIN(s_bright, DIM_LOWEST));
    float ms = LV_MIN(now - last, 200);

    last = now;
    if (level < 0) {
        level = want;
    } else if (level > want) {
        level = LV_MAX(level - 100 * ms / DIM_MS, want);
    } else {
        level = LV_MIN(level + 100 * ms / LIGHT_MS, want);
    }
    if ((int)level != sent) {
        sent = (int)level;
        lcd_co5300_brightness(sent);
        app_ui_face_refresh();          // it goes out together with a frame
        lv_obj_invalidate(s_state);
        if (sent == want) {
            LOGI("panel at %d %%\n", sent);
        }
    }
}

// The countdown in words; NULL = none. A touch or a new dialog silences it.
static const char *_countdown(system_status_e st, bool *ring)
{
    static char text[64];
    static bool rang;
    static uint32_t touched;
    countdown_t c;

    countdown_get(&c);
    *ring = c.state == COUNTDOWN_RING;
    if (*ring && !rang) {
        touched = app_ui_face_touched_at();
    } else if (*ring && (touched != app_ui_face_touched_at() || st == SYSTEM_STATUS_SERV_CONNECT_START ||
                         st == SYSTEM_STATUS_SERV_CONNECTING)) {
        countdown_stop();
        c.state = COUNTDOWN_OFF;
        *ring = false;
    }
    rang = *ring;
    app_ui_face_count(c.state == COUNTDOWN_RUN ? c.left : -1);
    if (c.state == COUNTDOWN_OFF) {
        return NULL;
    }
    if (*ring) {
        if (c.rounds) {
            snprintf(text, sizeof(text), "番茄钟完成，辛苦啦");
        } else {
            snprintf(text, sizeof(text), "%s时间到！", c.label);
        }
    } else if (c.rounds) {
        snprintf(text, sizeof(text), "%s %d/%d  %02d:%02d", c.rest ? "休息" : "专注", c.round, c.rounds, c.left / 60, c.left % 60);
    } else {
        snprintf(text, sizeof(text), "%s  %02d:%02d", c.label[0] ? c.label : "倒计时", c.left / 60, c.left % 60);
    }
    return text;
}

static void _take_skin(uint32_t now)
{
    int want = s_skin_want;

    if (want < 0) {
        return;
    }
    s_skin_want = -1;
    if (want != s_skin) {
        s_skin = want;
        s_idle_since = now;             // awake, so that the new skin is seen at once
        LOGI("skin %d\n", want);
        env_module_instance()->setSkin(&want);
    }
    app_ui_face_mac(s_skin == APP_UI_SKIN_MAC);
}

// What the little Mac says below its picture; NULL = the picture's own words
static const char *_caption(system_status_e st, const char *count)
{
    switch (st) {
        case SYSTEM_STATUS_NET_CONNECTING:
        case SYSTEM_STATUS_NET_CONFIG_DONE:     return "正在连接网络";
        case SYSTEM_STATUS_NET_CONNECTED:       return "正在连接服务器";
        case SYSTEM_STATUS_SERV_CONNECT_START:
        case SYSTEM_STATUS_SERV_CONNECTING:     return "连接中";
        case SYSTEM_STATUS_RECORDING_DONE:      return s_user_txt[0] ? s_user_txt : "让我想想";
        default:                                return count;
    }
}

// The page about a new firmware, FACE_NONE = none. rest: nobody talks and nothing else is going on.
static int _update_page(bool rest, uint32_t now, const char **caption)
{
    static bool asking;
    static uint32_t asked_at, touched;
    update_t u = update_get();

    app_ui_face_update(u.version, u.notes, u.state == UPDATE_READY ? 101 : u.percent);
    *caption = u.why;
    bool ask = rest && u.offer && u.state == UPDATE_NONE && !_is_night();
    if (ask && !asking) {
        asked_at = now;
        touched = app_ui_face_touched_at();
        update_asked(true);
    } else if (asking && (!ask || now - asked_at > OFFER_MS || touched != app_ui_face_touched_at())) {
        ask = false;
        update_asked(false);
    }
    asking = ask;
    return u.state == UPDATE_LOADING || u.state == UPDATE_READY ? MAC_UPDATE :
           u.state == UPDATE_FAILED ? MAC_UPFAIL : u.state == UPDATE_DONE && rest ? MAC_UPDATED : ask ? MAC_OFFER : FACE_NONE;
}

static void _tick(lv_timer_t *t)
{
    static int last = -1, drawn = -1, last_f;
    system_status_e st = system_manager_instance()->m_system_status;
    state_view_t v = _view(st);
    uint32_t now = lv_tick_get();

    _take_skin(now);
    _take_brightness();
    bool ring;
    const char *count = _countdown(st, &ring);
    if (count && last_f != MAC_CHARGE) {
        s_idle_since = now;             // no dreams: it shows the time
    }
    if (imu_shaken(now)) {
        LOGI("shaken\n");
        if (last_f == MAC_CHARGE) {
            s_idle_since = now - DREAM_AFTER_MS;    // a storm at sea
        } else {
            s_idle_since = now;         // it wakes up
            app_ui_face_act(FACE_DIZZY, DIZZY_MS);
        }
    }
    battery_t bat = battery_get();
    app_ui_face_battery(bat.percent, bat.charging);
    if ((int)st != last) {
        if (last == SYSTEM_STATUS_PLAYING) {
            speech_stop(now);
        }
        last = st;
        s_idle_since = now;
    }
    if (s_has_text && v.mood == MOOD_IDLE && now - s_idle_since > IDLE_CLEAR_MS) {
        s_has_text = false;
        s_user_txt[0] = 0;
        speech_clear();
    }
    int f = _face(st);
    bool page = f >= MAC_PAGE_FIRST;
    if (!page) {
        f = s_skin != APP_UI_SKIN_TEXT ? _resting(f, st, &bat, now) : FACE_NONE;
    }
    if (ring && f != FACE_NONE && !page) {
        f = FACE_SHOCK;
    }
    bool game = muyu_is_open() && !page && !ring && (v.mood == MOOD_IDLE || st == SYSTEM_STATUS_NET_DISCONNECT ||
                st == SYSTEM_STATUS_NET_CONNECTING || st == SYSTEM_STATUS_NET_CONNECTED);
    if (game) {                         // comes back after a dialog
        f = MAC_MUYU;
        s_idle_since = now;
    }
    const char *why = NULL;
    int up = _update_page(v.mood == MOOD_IDLE && !page && !ring && !game && now > GREET_MS, now, &why);
    if (up != FACE_NONE) {
        f = up;
        page = true;
        s_idle_since = now;
    }
    if (bat.notice == BATTERY_EMPTY || (bat.notice == BATTERY_LOW && v.mood == MOOD_IDLE)) {
        f = bat.notice == BATTERY_EMPTY ? MAC_EMPTY : MAC_LOW;
        page = true;
        s_idle_since = now;
    }
    if (count && v.mood == MOOD_IDLE) {
        v.hint = count;
    }
    app_ui_face_text(page ? (f == MAC_SETUP ? s_setup_why : f == MAC_UPFAIL ? why : NULL) : ring ? count : f == FACE_SLEEP ? NULL : _caption(st, count), speech_text(), speech_shown(now));
    app_ui_face_sea(&s_sea);
    muyu_visible(f == MAC_MUYU);
    app_ui_face_base(f);
    last_f = f;
    _dim(f, now);
    if (f != FACE_NONE) {
        return;                         // the labels must not change now, see app_ui_face.h
    }
    if ((int)st != drawn) {
        drawn = st;
        lv_color_t c = lv_color_hex(s_color[v.mood]);
        lv_label_set_text(s_state, v.text);
        lv_obj_set_style_bg_color(s_dot, c, 0);
        for (int i = 0; i < BAR_NUM; i++) {
            lv_obj_set_style_bg_color(s_bar[i], c, 0);
        }
    }
    _set_text(s_user, s_user_txt);
    _set_text(s_reply, s_has_text ? speech_sentence() : v.hint);
    _bars(v.mood, now);
    _touch_dot();
}

static lv_obj_t *_box(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *_text(lv_obj_t *parent, lv_coord_t y, lv_coord_t h, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_label_set_text(l, "");
    lv_obj_set_size(l, TEXT_W, h);
    lv_obj_set_pos(l, (LCD_WIDTH - TEXT_W) / 2, y);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(l, 5, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

int app_ui_init(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(scr, &font_cn_28, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *head = lv_obj_create(scr);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 12, 0);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 36);
    s_dot = _box(head, 14, 14, s_color[MOOD_BUSY]);
    s_state = lv_label_create(head);
    lv_label_set_text(s_state, "");
    lv_obj_set_style_text_color(s_state, lv_color_hex(0xD0D4DA), 0);

    lv_coord_t x = (LCD_WIDTH - BAR_NUM * BAR_W - (BAR_NUM - 1) * BAR_GAP) / 2;
    for (int i = 0; i < BAR_NUM; i++) {
        s_bar[i] = _box(scr, BAR_W, BAR_MIN, s_color[MOOD_BUSY]);
        lv_obj_set_pos(s_bar[i], x + i * (BAR_W + BAR_GAP), BAR_CENTER_Y - BAR_MIN / 2);
    }

    s_user = _text(scr, 240, 33, 0x9AA3AF);             // one line
    s_reply = _text(scr, 286, 33 * 3 + 5 * 2, 0xFFFFFF); // three lines

    s_touch = _box(lv_layer_top(), 40, 40, 0xFFFFFF);
    lv_obj_set_style_bg_opa(s_touch, LV_OPA_60, 0);
    lv_obj_add_flag(s_touch, LV_OBJ_FLAG_HIDDEN);

    if (env_module_instance()->getSkin(&s_skin) != BK_OK || s_skin < 0 || s_skin > APP_UI_SKIN_TEXT) {
        s_skin = APP_UI_SKIN_FACE;
    }
    app_ui_face_mac(s_skin == APP_UI_SKIN_MAC);
    env_module_instance()->getBrightness(&s_bright);        // keeps the default if it was never set
    app_ui_face_setup(wifi_setup_ap_name(), s_code);
    mic_level_init();
    imu_init();
    battery_init();
    lv_timer_create(_tick, UI_PERIOD_MS, NULL);
    return BK_OK;
}

static void _show(bool user, const char *text)
{
    static bool answering;              // the next sentence belongs to the same answer

    if (!text || !display_module_instance()->isDispReady()) {
        return;
    }
    lv_vendor_disp_lock();
    bool playing = system_manager_instance()->m_system_status == SYSTEM_STATUS_PLAYING;
    if (user) {
        strncpy(s_user_txt, text, TEXT_MAX - 1);
        speech_clear();                 // a new question starts a new exchange
        answering = false;
    } else {
        speech_add(text, !answering || !playing || !speech_going(), lv_tick_get());
        answering = playing;
    }
    s_has_text = true;
    s_idle_since = lv_tick_get();
    lv_vendor_disp_unlock();
}

void app_ui_display_user_message(char *text)
{
    _show(true, text);
}

void app_ui_display_chat_message(char *text)
{
    _show(false, text);
}

void app_ui_setup_failed(const char *why)
{
    s_setup_why = why;
}

void app_ui_setup_code(const char *code)
{
    snprintf(s_code, sizeof(s_code), "%s", code);
}

// The emotions the xiaozhi server sends. The others (neutral ...) keep the talking face.
void app_ui_display_chat_emotion(char *emo)
{
    static const struct { const char *name; face_e face; } map[] = {
        {"happy", FACE_HAPPY}, {"laughing", FACE_LAUGH}, {"funny", FACE_LAUGH}, {"silly", FACE_LAUGH},
        {"sad", FACE_SAD}, {"crying", FACE_CRY}, {"angry", FACE_ANGRY},
        {"loving", FACE_LOVE}, {"kissy", FACE_LOVE}, {"embarrassed", FACE_SHY},
        {"surprised", FACE_SHOCK}, {"shocked", FACE_SHOCK}, {"thinking", FACE_THINK},
        {"winking", FACE_WINK}, {"cool", FACE_COOL}, {"confident", FACE_COOL},
        {"relaxed", FACE_PET}, {"delicious", FACE_EAT}, {"sleepy", FACE_SLEEP}, {"confused", FACE_DIZZY},
    };

    if (!emo || !display_module_instance()->isDispReady()) {
        return;
    }
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strcmp(emo, map[i].name) == 0) {
            lv_vendor_disp_lock();
            app_ui_face_act(map[i].face, EMOTION_MS);
            lv_vendor_disp_unlock();
            return;
        }
    }
}

void app_ui_set_skin(app_ui_skin_e skin)
{
    s_skin_want = skin;
}

void app_ui_next_skin(void)
{
    s_skin_want = s_skin == APP_UI_SKIN_FACE ? APP_UI_SKIN_MAC : APP_UI_SKIN_FACE;
}

app_ui_skin_e app_ui_get_skin(void)
{
    int want = s_skin_want;
    return want >= 0 ? want : s_skin;
}

void app_ui_set_brightness(int percent)
{
    s_bright_want = LV_CLAMP(APP_UI_BRIGHTNESS_MIN, percent, 100);
}

int app_ui_get_brightness(void)
{
    int want = s_bright_want;
    return want >= 0 ? want : s_bright;
}

bool app_ui_play(const char *name)
{
    if (!display_module_instance()->isDispReady() || s_skin == APP_UI_SKIN_TEXT) {
        return false;
    }
    int id = mac_by_name(name);
    lv_vendor_disp_lock();
    if (strcmp(name, "random") == 0) {
        uint32_t r = lv_rand(0, 0x7FFF);
        id = s_skin == APP_UI_SKIN_MAC ? (int)(MAC_FIRST + r % (MAC_SCENE_LAST - MAC_FIRST + 1))
                                       : (int)(FACE_DREAM_FIRST + r % (FACE_CLOCK - FACE_DREAM_FIRST));
    }
    bool ok = id > 0 && app_ui_face_show(id, face_is_dream(id) || id >= MAC_FIRST ? PLAY_MS : PLAY_FACE_MS);
    if (ok) {
        s_idle_since = lv_tick_get();
    }
    lv_vendor_disp_unlock();
    return ok;
}

static int s_tz_min = 480;          // China, until the server says otherwise

void app_ui_set_time_zone(int min)
{
    s_tz_min = min;
}

bool app_ui_set_time(int64_t epoch_ms)
{
    if (epoch_ms < 1600000000000LL || !display_module_instance()->isDispReady()) {
        return false;
    }
    lv_vendor_disp_lock();
    app_ui_face_set_clock((uint32_t)((epoch_ms + s_tz_min * 60000LL) % 86400000));
    lv_vendor_disp_unlock();
    return true;
}

void app_ui_display_wifi_status(bool status)
{
}
