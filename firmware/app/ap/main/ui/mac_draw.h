#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "face_draw.h"

// The pictures of the "little Mac" skin on a grid of 230x230 cells: the machine itself is an actor that
// leans, jumps, stretches and walks. States and emotions have the same names as in the big face; idle it
// plays little acts, later whole scenes. Plain C like face_draw.h; look at them on a PC with
// tests/mac_sheet.py.

#define MAC_S           230
#define FONT_PIX_ROWS   18

#define MAC_SCENES(X) \
    X(WALK, "walk") X(FISHING, "fishing") X(SPACE, "space") X(RAIN, "rain") X(DROSTE, "droste") \
    X(BALLOON, "balloon") X(XRAY, "xray") X(PRINT, "print") X(CASCADE, "cascade") X(UFO, "ufo") \
    X(PIANO, "piano") X(GLOBE, "globe") X(SURF, "surf") X(PARADE, "parade") \
    X(TYPE, "type") X(MOUSE, "mouse")       /* reactions to a touch */ \
    X(CHARGE, "charge")                     /* while it charges, in every skin with pictures */ \
    X(MUYU, "muyu")                         /* the wooden fish, a game in every skin */ \
    X(SETUP, "setup") X(JOIN, "join") X(ACTIVE, "active")   /* pages for a new device, in every skin */ \
    X(LOW, "low") X(EMPTY, "empty")         /* pages about the battery */ \
    X(OFFER, "offer") X(UPDATE, "update") X(UPDATED, "updated") X(UPFAIL, "upfail")     /* a new firmware */

enum {
    MAC_FIRST = FACE_COUNT + 1,             // FACE_COUNT is FACE_AUTO of the player
    MAC_BEFORE_ = MAC_FIRST - 1,
#define X(id, name) MAC_##id,
    MAC_SCENES(X)
#undef X
    MAC_COUNT,
    MAC_SCENE_LAST = MAC_PARADE,
    MAC_PAGE_FIRST = MAC_SETUP,
};

typedef struct {                // for MAC_CHARGE
    int percent;
    bool full;
    bool stopped;               // USB is there, but the charger does nothing
    float leave;                // the cable was pulled out: 0..1 while the water runs off, < 0: no
    float quiet;                // 0..1: nobody is there, only the sleeping Mac, the time and the surface
    float tilt;                 // -1..1, > 0: the right side is lower
    float push;                 // 0..1, how much it is being knocked or shaken
    float loud;                 // 0..1, sounds around it
} mac_sea_t;

#define MUYU_AGES   8
typedef struct {                // for MAC_MUYU
    int total;                  // merits
    int sitting;                // strikes since it was opened
    float combo;                // strikes of the last seconds
    float age[MUYU_AGES];       // steps since the last strikes, the newest first; < 0: none
} mac_muyu_t;

typedef struct {
    int hour, min;              // hour < 0: not known, not shown
    int battery;                // 0..4 bars, < 0: not known, not shown
    bool charging;              // the bars fill up again and again
    const float *level;         // loudness of the voice, see face_in_t
    const char *caption;        // one line below the Mac, NULL = the picture's own
    const char *speech;         // for FACE_TALK, appears letter by letter in the bubble
    int speech_len;             // letters to show
    const char *hot_spot;       // for MAC_SETUP: its name
    const char *code;           // for MAC_ACTIVE: digits
    int mood;                   // while it talks: the emotion to do it with, 0 = none
    bool gaze;                  // a finger is on the screen: look at it
    float gx, gy;               // where, -1..1
    float burst;                // 0..1: sparks fly from the place that was tapped, < 0: none
    float bx, by;               // that place, in cells
    const mac_sea_t *sea;       // for MAC_CHARGE
    const mac_muyu_t *muyu;     // for MAC_MUYU
    const char *version, *notes;    // for MAC_OFFER .. MAC_UPDATED
    int progress;               // for MAC_UPDATE, percent; > 100: about to restart
    int dx, dy;                 // moves the whole picture (against burn-in)
} mac_in_t;

// id: any face up to FACE_OUCH_R or a scene; n: animation time in steps of FACE_STEP_MS
void mac_draw(int id, float n, const mac_in_t *in, uint8_t *cells);

// The "big face" skin on the same grid: only a face, see big_face.inc. It remembers the picture before.
void big_draw(int id, float n, const mac_in_t *in, uint8_t *cells);
void big_visit(uint32_t v);                 // for tests: which acts come next

// Where the machine leans or stretches, its edges are cells that mix two colours. Such a cell is
// CELL_COLORS + ..; mac_rgb() tells the colour of any cell.
#define MAC_COLORS      (CELL_COLORS + 6 * 7)
void mac_rgb(int cell, uint8_t rgb[3]);
int mac_dim(int cell);                      // the same cell with CELL_DIM in place of CELL_INK

const char *mac_name(int id);
int mac_by_name(const char *name);          // 0 if unknown

// Which part of the Mac (at rest) is at this place
typedef enum { MAC_PART_NONE, MAC_PART_SCREEN, MAC_PART_SLOT, MAC_PART_LOGO, MAC_PART_CASE, MAC_PART_KEYS, MAC_PART_MOUSE } mac_part_e;
mac_part_e mac_part(float x, float y);

// font_pix16.c
extern const int font_pix16_count;
extern const uint16_t font_pix16_code[];
extern const uint8_t font_pix16_adv[];
extern const uint16_t font_pix16_bits[][FONT_PIX_ROWS];
