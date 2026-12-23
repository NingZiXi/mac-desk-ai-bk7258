// See countdown.h
#include <string.h>
#include <os/os.h>
#include <components/log.h>
#include "common.h"
#include "countdown.h"
#include "dialog_module.h"
#include "system_manager.h"

#define TAG "count"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define POLL_MS         100
#define CHIME_MS        1900            // the sound (1.6 s) and what is still in the buffers
#define CHIME_EVERY_MS  3000
#define RING_MS         30000

static beken_thread_t s_task;
static beken_mutex_t s_mutex;
static countdown_t s_c;
static uint32_t s_end;                  // rtos time when the countdown or the ringing ends
static int s_work_s, s_rest_s;
static int s_chimes;                    // still to be played

static bool _listening(void)
{
    system_status_e st = system_manager_instance()->m_system_status;
    return st == SYSTEM_STATUS_SERV_CONNECT_OK || st == SYSTEM_STATUS_RECORDING;
}

static void _next(uint32_t now)         // the time of this part is up
{
    if (s_c.rounds && !(s_c.rest && s_c.round == s_c.rounds)) {
        s_c.round += s_c.rest;
        s_c.rest = !s_c.rest;
        s_end += (s_c.rest ? s_rest_s : s_work_s) * 1000;
        s_chimes = 1;
    } else {
        s_c.state = COUNTDOWN_RING;
        s_end = now + RING_MS;
        s_chimes = RING_MS / CHIME_EVERY_MS;
    }
    LOGI("%s, round %d/%d, rest %d\n", s_c.state == COUNTDOWN_RING ? "ring" : "next", s_c.round, s_c.rounds, s_c.rest);
}

static void _task(void *arg)
{
    uint32_t chime_at = 0;
    bool playing = false;

    while (1) {
        uint32_t now = rtos_get_time();
        bool play = false;

        rtos_lock_mutex(&s_mutex);
        if (s_c.state != COUNTDOWN_OFF && (int32_t)(now - s_end) >= 0) {
            if (s_c.state == COUNTDOWN_RUN) {
                _next(now);
            } else {
                s_c.state = COUNTDOWN_OFF;
                s_chimes = 0;
            }
        }
        if (s_chimes && (int32_t)(now - chime_at) >= 0) {
            s_chimes--;
            play = true;
            chime_at = now + CHIME_EVERY_MS;
        }
        rtos_unlock_mutex(&s_mutex);

        if (play) {                     // the amplifier is off after a dialog and while listening
            dialog_module_instance()->speaker_pa_control(true);
            dialog_module_instance()->speaker_play_chime();
            playing = true;
        } else if (playing && (int32_t)(now - (chime_at - CHIME_EVERY_MS + CHIME_MS)) >= 0) {
            playing = false;
            if (_listening()) {         // its noise gets into the microphone
                dialog_module_instance()->speaker_pa_control(false);
            }
        }
        rtos_delay_milliseconds(POLL_MS);
    }
}

static bool _begin(void)                // leaves the mutex locked if it succeeds
{
    if (!s_mutex && rtos_init_mutex(&s_mutex) != BK_OK) {
        s_mutex = NULL;
        return false;
    }
    if (!s_task && rtos_create_thread(&s_task, 5, "countdown", _task, 4 * 1024, NULL) != BK_OK) {
        s_task = NULL;
        LOGE("no task\n");
        return false;
    }
    rtos_lock_mutex(&s_mutex);
    memset(&s_c, 0, sizeof(s_c));
    s_chimes = 0;
    return true;
}

bool countdown_start(int seconds, const char *label)
{
    if (seconds <= 0 || !_begin()) {
        return false;
    }
    size_t n = label ? strlen(label) : 0;
    if (n >= sizeof(s_c.label)) {       // cut between two letters
        n = sizeof(s_c.label) - 1;
        while (n && (label[n] & 0xC0) == 0x80) {
            n--;
        }
    }
    memcpy(s_c.label, label ? label : "", n);
    s_c.state = COUNTDOWN_RUN;
    s_end = rtos_get_time() + seconds * 1000;
    rtos_unlock_mutex(&s_mutex);
    LOGI("start %d s\n", seconds);
    return true;
}

bool countdown_pomodoro(int work_s, int rest_s, int rounds)
{
    if (work_s <= 0 || rest_s <= 0 || rounds <= 0 || !_begin()) {
        return false;
    }
    s_work_s = work_s;
    s_rest_s = rest_s;
    s_c.round = 1;
    s_c.rounds = rounds;
    s_c.state = COUNTDOWN_RUN;
    s_end = rtos_get_time() + work_s * 1000;
    rtos_unlock_mutex(&s_mutex);
    LOGI("pomodoro %d + %d s, %d rounds\n", work_s, rest_s, rounds);
    return true;
}

bool countdown_stop(void)
{
    bool was = false;

    if (s_mutex) {
        rtos_lock_mutex(&s_mutex);
        was = s_c.state != COUNTDOWN_OFF;
        s_c.state = COUNTDOWN_OFF;
        s_chimes = 0;
        rtos_unlock_mutex(&s_mutex);
    }
    if (was) {
        LOGI("stop\n");
    }
    return was;
}

void countdown_get(countdown_t *c)
{
    if (!s_mutex) {
        memset(c, 0, sizeof(*c));
        return;
    }
    rtos_lock_mutex(&s_mutex);
    *c = s_c;
    int32_t ms = s_end - rtos_get_time();
    c->left = c->state == COUNTDOWN_RUN && ms > 0 ? (ms + 999) / 1000 : 0;
    rtos_unlock_mutex(&s_mutex);
}
