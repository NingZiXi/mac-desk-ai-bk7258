// See muyu.h
#include <math.h>
#include <string.h>
#include <os/os.h>
#include <os/mem.h>
#include <components/log.h>
#include "common.h"
#include "bk_app_audio.h"
#include "dialog_module.h"
#include "env_module.h"
#include "muyu.h"

#define TAG "muyu"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define POLL_MS         5
#define CLOSE_MS        180000
#define SAVE_MS         5000            // after the last strike, not after each one: this is flash
#define COMBO_MS        6000.0f
#define ROUND           108
#define BELL_MS         350             // the last knock of a round first

#define RATE            16000
#define KNOCK_LEN       (RATE * 24 / 100)       // 12 frames of the speaker
#define KNOCKS          3               // slightly different ones in turn

static beken_thread_t s_task;
static volatile bool s_open, s_visible;
static volatile int s_taps, s_keys;     // strikes on the screen and the touch key the task has not seen yet
static int s_total = -1;                // -1: not read yet
static int s_sitting;
static uint32_t s_at[MUYU_AGES];        // times of the last strikes, the newest first
static float s_combo;
static int16_t *s_knock;

// A hollow piece of wood: two tones that die away at once and the click of the mallet
static void _make_knocks(int16_t *out)
{
    uint32_t r = 1;

    for (int k = 0; k < KNOCKS; k++) {
        float f = 640 + 22 * k, p1 = 0, p2 = 0;
        for (int i = 0; i < KNOCK_LEN; i++) {
            float t = i / (float)RATE, drop = 1 + .10f * expf(-t * 90);
            p1 += 6.2832f * f * drop / RATE;
            p2 += 6.2832f * f * 2.32f * drop / RATE;
            r = r * 1664525 + 1013904223;
            float noise = (int32_t)r / 2147483648.0f;
            float v = .74f * expf(-t * 24) * sinf(p1) + .30f * expf(-t * 52) * sinf(p2) + .22f * expf(-t * 260) * noise;
            v *= i < 12 ? i / 12.0f : i > KNOCK_LEN - 160 ? (KNOCK_LEN - i) / 160.0f : 1;
            out[k * KNOCK_LEN + i] = (int16_t)(v * 26000);
        }
    }
}

static void _strike(bool key, uint32_t now)
{
    if (!s_visible) {
        return;
    }
    dialog_module_instance()->speaker_pa_control(true);     // off after a dialog
    if (s_knock) {
        bk_app_audio_play_pcm(s_knock + s_sitting % KNOCKS * KNOCK_LEN, KNOCK_LEN);
    }
    s_combo = s_combo * expf(-(float)(now - s_at[0]) / COMBO_MS) + 1;
    memmove(s_at + 1, s_at, sizeof(s_at) - sizeof(s_at[0]));
    s_at[0] = now;
    s_total++;
    s_sitting++;
    LOGI("strike %d by %s\n", s_total, key ? "key" : "screen");
}

int muyu_total(void)
{
    if (s_total < 0) {
        int v = 0;
        env_module_instance()->getMerit(&v);        // keeps 0 if it was never set
        s_total = v < 0 ? 0 : v;
    }
    return s_total;
}

static void _task(void *arg)
{
    if (!s_knock) {                     // here, the caller may have a small stack
        int16_t *p = psram_malloc(KNOCKS * KNOCK_LEN * sizeof(int16_t));
        if (p) {
            _make_knocks(p);
        }
        s_knock = p;
    }

    uint32_t busy = rtos_get_time();
    int saved = muyu_total();
    bool bell = false;

    LOGI("open, %d merits\n", s_total);
    while (s_open) {
        uint32_t now = rtos_get_time();
        int before = s_sitting;

        if (s_taps) {
            s_taps--;
            _strike(false, now);
            busy = now;
        }
        if (s_keys) {
            s_keys--;
            _strike(true, now);
            busy = now;
        }
        if (s_sitting != before) {
            bell = s_total % ROUND == 0;
        } else if (bell && now - s_at[0] > BELL_MS) {
            bell = false;
            dialog_module_instance()->speaker_play_chime();
        }
        if (saved != s_total && now - s_at[0] > SAVE_MS) {
            saved = s_total;
            env_module_instance()->setMerit(&saved);
        }
        if (now - busy > CLOSE_MS) {
            s_open = false;
        }
        rtos_delay_milliseconds(POLL_MS);
    }
    if (saved != s_total) {
        saved = s_total;
        env_module_instance()->setMerit(&saved);
    }
    LOGI("close, %d merits, %d of them now\n", s_total, s_sitting);
    s_visible = false;
    s_task = NULL;
    rtos_delete_thread(NULL);
}

void muyu_open(void)
{
    if (s_open || s_task) {
        return;
    }
    s_sitting = s_taps = s_keys = 0;
    s_combo = 0;
    s_open = true;
    if (rtos_create_thread(&s_task, 5, "muyu", _task, 4 * 1024, NULL) != BK_OK) {
        s_task = NULL;
        s_open = false;
        LOGE("no task\n");
    }
}

void muyu_close(void)
{
    s_open = false;
}

bool muyu_is_open(void)
{
    return s_open;
}

void muyu_visible(bool on)
{
    s_visible = on;
}

bool muyu_is_visible(void)
{
    return s_open && s_visible;
}

void muyu_strike(bool key)
{
    volatile int *n = key ? &s_keys : &s_taps;

    if (muyu_is_visible() && *n < 8) {
        (*n)++;
    }
}

void muyu_get(mac_muyu_t *m)
{
    uint32_t now = rtos_get_time();

    m->total = s_total < 0 ? 0 : s_total;
    m->sitting = s_sitting;
    for (int i = 0; i < MUYU_AGES; i++) {
        m->age[i] = i < s_sitting ? (int32_t)(now - s_at[i]) / (float)FACE_STEP_MS : -1;
    }
    m->combo = s_sitting ? s_combo * expf(-(float)(now - s_at[0]) / COMBO_MS) : 0;
}

void muyu_clear(void)
{
    int v = 0;

    s_total = 0;
    s_sitting = 0;
    env_module_instance()->setMerit(&v);
}
