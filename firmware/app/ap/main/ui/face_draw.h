#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// The names of all faces, and the 14 dreams of the "big face" skin on a grid of 115x115 cells.
// (Its faces are drawn by big_face.inc on a finer grid.)
// Plain C without any board or LVGL dependency, so it can be compared with the design on a PC
// (tests/face_test.py; the design is ui-design/mac.html).

#define FACE_S          115         // cells per side
#define FACE_STEP_MS    110         // one animation step of the design
#define FACE_RIPPLES    4
#define FACE_LEVELS     12

// colours of a cell
enum { CELL_BG, CELL_INK, CELL_DIM, CELL_RED, CELL_COLORS };

#define FACE_LIST(X) \
    X(BOOT, "boot") X(IDLE, "idle") X(LISTEN, "listen") X(THINK, "think") X(TALK, "talk") \
    X(HAPPY, "happy") X(SLEEP, "sleep") X(OFF, "off") \
    X(WINK, "wink") X(LOVE, "love") X(LAUGH, "laugh") X(SHOCK, "shock") X(SHY, "shy") X(COOL, "cool") \
    X(SAD, "sad") X(CRY, "cry") X(ANGRY, "angry") X(DIZZY, "dizzy") \
    X(PET, "pet") X(EAT, "eat") X(OUCH_L, "ouchL") X(OUCH_R, "ouchR") \
    X(PLANET, "planet") X(FALL, "fall") X(GIANT, "giant") X(HOLE, "hole") X(TRAIN, "train") X(FISH, "fish") \
    X(GARDEN, "garden") X(MELT, "melt") X(BLOCKS, "blocks") X(SNAKE, "snake") X(PONG, "pong") \
    X(CLOCK, "clock") X(KALEIDO, "kaleido") X(GHOST, "ghost")

typedef enum {
    FACE_NONE,
#define X(id, name) FACE_##id,
    FACE_LIST(X)
#undef X
    FACE_COUNT,
    FACE_DREAM_FIRST = FACE_PLANET,
    FACE_DREAM_LAST = FACE_GHOST,
} face_e;

typedef struct {
    bool gaze;                      // a finger is on the screen: look at it (for mac_in_t)
    float gx, gy;                   // where, -1..1
    const float *level;             // loudness of the voice, 0..1, the last FACE_LEVELS values, newest
                                    // first; NULL = made up (for mac_in_t)
    int hour, min, sec;             // for the clock dream
    int ripples;                    // rings spreading over a dream
    struct {
        float x, y;                 // centre in cells
        float age;                  // 0..1
    } ripple[FACE_RIPPLES];
} face_in_t;

// Allocates the work buffers with the given functions (fast: 13 KB, big: 118 KB).
bool face_draw_init(void *(*fast)(size_t), void *(*big)(size_t));

// Draws the dream `id` at animation time n (in steps) into cells[FACE_S * FACE_S].
void face_draw(face_e id, float n, const face_in_t *in, uint8_t *cells);

const char *face_name(face_e id);
face_e face_by_name(const char *name);      // FACE_NONE if unknown

static inline bool face_is_dream(face_e id)
{
    return id >= FACE_DREAM_FIRST && id <= FACE_DREAM_LAST;
}

// Threshold of a cell, 0..63: a cell of brightness 0..64 is lit if it is above this.
extern const uint8_t face_bayer[8][8];
