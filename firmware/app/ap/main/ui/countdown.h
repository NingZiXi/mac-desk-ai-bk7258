#pragma once
#include <stdbool.h>
#include <stdint.h>

// One countdown, or a pomodoro (work and rest in turn). It runs in its own task, which also plays the
// chime; the UI only looks at countdown_get(). All functions may be called from any task.

#define COUNTDOWN_LABEL     28          // bytes incl. 0: about 9 Chinese characters

typedef enum {
    COUNTDOWN_OFF,
    COUNTDOWN_RUN,                      // counting
    COUNTDOWN_RING,                     // time is up; stops by itself after half a minute
} countdown_state_e;

typedef struct {
    countdown_state_e state;
    int left;                           // seconds
    char label[COUNTDOWN_LABEL];        // what for, may be empty
    int round, rounds;                  // pomodoro: 1.., 0 = plain countdown
    bool rest;                          // pomodoro: this is a break
} countdown_t;

bool countdown_start(int seconds, const char *label);
bool countdown_pomodoro(int work_s, int rest_s, int rounds);
bool countdown_stop(void);              // also silences the chime. false: there was nothing to stop
void countdown_get(countdown_t *c);

extern const uint8_t chime_mp3[];
extern const uint32_t chime_mp3_len;
