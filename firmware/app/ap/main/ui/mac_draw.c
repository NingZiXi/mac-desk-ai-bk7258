// See mac_draw.h
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "mac_draw.h"
#include "qr.h"

#define S       MAC_S
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define INK     CELL_INK
#define BG      CELL_BG
#define RED     CELL_RED

#define MAC_X           66          // the Mac at rest, two cells per pixel of the drawing
#define MAC_Y           42
#define CAPTION_Y       193
#define CAPTION_W       204
#define SPEECH_X        34
#define SPEECH_Y        51
#define SPEECH_W        164
#define SPEECH_LINES    3
#define SPEECH_STEP     21

static uint8_t *s_c;
static int s_dx, s_dy;

static void _r(int x, int y, int w, int h, uint8_t c)
{
    int x0 = MAX(x + s_dx, 0), y0 = MAX(y + s_dy, 0), x1 = MIN(x + s_dx + w, S), y1 = MIN(y + s_dy + h, S);
    for (; y0 < y1 && x0 < x1; y0++) {
        memset(s_c + y0 * S + x0, c, x1 - x0);
    }
}

static void _cham(int x, int y, int w, int h, uint8_t c)    // rectangle with cut corners
{
    _r(x + 2, y, w - 4, h, c);
    _r(x + 1, y + 1, w - 2, h - 2, c);
    _r(x, y + 2, w, h - 4, c);
}

static void _icon(const char *const *m, int x, int y, uint8_t c, int k)
{
    for (int j = 0; m[j]; j++) {
        for (int i = 0; m[j][i]; i++) {
            if (m[j][i] == '#') {
                _r(x + i * k, y + j * k, k, k, c);
            }
        }
    }
}

static const char *const s_heart[] = {".##.##.", "#######", "#######", ".#####.", "..###..", "...#...", NULL};
static const char *const s_wifi[] = {"..#######..", ".#.......#.", "#..#####..#", "..#.....#..", "....###....",
                                     "...#...#...", ".....#.....", ".....#.....", NULL};
static const char *const s_wifix[] = {"..#######..", ".#.......#.", "#..#.#.#..#", "..#.#.#.#..", "....###....",
                                      "...#.#.#...", "..#.....#..", "...........", NULL};
static const char *const s_moon[] = {"...###..", "..##....", ".##.....", ".##.....", ".##....#", ".###..##", "..#####.",
                                     "...###..", NULL};
static const char *const s_star[] = {"..#..", "..#..", "#####", "..#..", "..#..", NULL};
static const char *const s_z[] = {"#####", "...#.", "..#..", ".#...", "#####", NULL};
static const char *const s_rings[] = {"..ccccccc..", ".c.......c.", "c..bbbbb..c", "..b.....b..", "....aaa....",
                                      "...a...a...", ".....a.....", ".....a.....", NULL};   // Wi-Fi, from the inside a, b, c

// ---- text ----

static uint32_t _next(const char **s)       // next UTF-8 character, 0 at the end
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;

    if (!c) {
        return 0;
    }
    p++;
    c &= more == 3 ? 7 : more == 2 ? 15 : more ? 31 : 0xFF;
    while (more-- && (*p & 0xC0) == 0x80) {
        c = c << 6 | (*p++ & 0x3F);
    }
    *s = (const char *)p;
    return c;
}

static int _glyph(uint32_t c)               // index in the font, -1 = not there (emoji, rare characters)
{
    int lo = 0, hi = font_pix16_count - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (font_pix16_code[m] == c) {
            return m;
        }
        if (font_pix16_code[m] < c) {
            lo = m + 1;
        } else {
            hi = m - 1;
        }
    }
    return -1;
}

static bool _closing(uint32_t c)            // must not start a line
{
    static const uint16_t p[] = {0xFF0C, 0x3002, 0x3001, 0xFF01, 0xFF1F, 0xFF1B, 0xFF1A, 0x201D, ',', '.', '!', '?'};
    for (size_t i = 0; i < sizeof(p) / sizeof(p[0]); i++) {
        if (p[i] == c) {
            return true;
        }
    }
    return false;
}

// Finds the end of a line: returns its width, *s moves behind it, *len counts letters
static int _line(const char **s, int max_w, int *len)
{
    int w = 0;

    *len = 0;
    for (;;) {
        const char *p = *s;
        uint32_t c = _next(&p);
        if (!c) {
            return w;
        }
        int g = _glyph(c), a = g < 0 ? 0 : font_pix16_adv[g];
        if (w + a > max_w + (_closing(c) ? 14 : 0)) {
            return w;
        }
        *s = p;
        ++*len;
        if (c == '\n') {
            return w;
        }
        w += a;
    }
}

static void _text(const char *s, const char *end, int x, int y, int show, uint8_t c)
{
    while (s < end && show-- > 0) {
        int g = _glyph(_next(&s));
        if (g < 0) {
            continue;
        }
        for (int j = 0; j < FONT_PIX_ROWS; j++) {
            int b = font_pix16_bits[g][j], py = y + s_dy + j;
            for (int i = 0; b && py >= 0 && py < S; i++, b = b << 1 & 0xFFFF) {
                int px = x + s_dx + i;
                if (b & 0x8000 && px >= 0 && px < S) {
                    s_c[py * S + px] = c;
                }
            }
        }
        x += font_pix16_adv[g];
    }
}

static void _center(const char *s, int y, uint8_t c)
{
    const char *end = s;
    int len, w = _line(&end, CAPTION_W, &len);

    if (*end) {                             // too long: "..." at the end
        end = s;
        w = _line(&end, CAPTION_W - 12, &len);
        for (int i = 0; i < 3; i++) {
            _r(115 + w / 2 - 4 + i * 4, y + 12, 2, 2, c);
        }
        w += 12;
    }
    _text(s, end, 115 - w / 2, y, len, c);
}

static void _speech(const char *s, int show)
{
    const char *line[SPEECH_LINES + 1];     // the last lines that have begun to appear
    int len[SPEECH_LINES], n = 0, left = show;

    while (*s && left > 0) {
        while (*s == ' ') {
            s++;
            left--;
        }
        if (n == SPEECH_LINES) {
            memmove(line, line + 1, sizeof(line[0]) * (SPEECH_LINES - 1));
            memmove(len, len + 1, sizeof(len[0]) * (SPEECH_LINES - 1));
            n--;
        }
        line[n] = s;
        int l;
        _line(&s, SPEECH_W, &l);
        if (!l) {
            break;
        }
        len[n++] = MAX(0, MIN(l, left));
        left -= l;
    }
    for (int i = 0; i < n; i++) {
        _text(line[i], line[i] + strlen(line[i]), SPEECH_X, SPEECH_Y + i * SPEECH_STEP, len[i], INK);
    }
}

// ---- around it ----

static void _status(int n, face_e st, const mac_in_t *in)
{
    const int y = 17;

    if ((int)st != MAC_SETUP && (int)st != MAC_JOIN) {
        _icon(st == FACE_OFF && n % 8 < 4 ? s_wifix : s_wifi, 26, y + 2, st == FACE_OFF ? RED : INK, 1);
    }
    if (st != FACE_BOOT && (int)st < MAC_PAGE_FIRST && in->hour >= 0) {
        char t[6] = {'0' + in->hour / 10, '0' + in->hour % 10, ':', '0' + in->min / 10, '0' + in->min % 10, 0};
        _center(t, y - 2, CELL_DIM);
    }
    if (in->battery >= 0) {
        _r(178, y + 1, 25, 10, INK);
        _r(179, y + 2, 23, 8, BG);
        _r(203, y + 4, 2, 4, INK);
        int bars = in->battery;
        if (in->charging) {
            bars += n / 5 % (5 - bars);
        }
        for (int i = 0; i < bars; i++) {
            _r(181 + i * 5, y + 4, 4, 4, in->battery <= 1 && !in->charging ? RED : INK);
        }
    }
}

static void _bubble(int x, int y, int w, int h, int tx)
{
    _cham(x, y, w, h, INK);
    _cham(x + 2, y + 2, w - 4, h - 4, BG);
    for (int i = 0; i < 9; i++) {
        _r(tx, y + h - 2 + i, 11 - i, 1, INK);
        _r(tx + 2, y + h - 2 + i, 7 - i, 1, BG);
    }
}

static void _watch(int x, int y, int n)
{
    static const int8_t dir[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    const int8_t *h = dir[(n >> 1) % 8];

    _r(x + 5, y, 10, 6, INK);
    _r(x + 5, y + 24, 10, 6, INK);
    _cham(x, y + 5, 20, 20, INK);
    _cham(x + 2, y + 7, 16, 16, BG);
    _r(x + 20, y + 13, 2, 4, INK);
    for (int i = 0; i < 5; i++) {
        _r(x + 9 + h[0] * i, y + 14 + h[1] * i, 2, 2, INK);
    }
    _r(x + 6, y + 14, 4, 2, INK);
}

// ---- drawing ----

static void _dots(int x, int y, int w, int h, int level, uint8_t c)     // shade 0..64
{
    for (int j = MAX(y, 0); j < MIN(y + h, S); j++) {
        for (int i = MAX(x, 0); i < MIN(x + w, S); i++) {
            if (face_bayer[j & 7][i & 7] < level) {
                s_c[j * S + i] = c;
            }
        }
    }
}

static void _disc(float cx, float cy, float rx, float ry, int level, uint8_t c)
{
    for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++) {
        float d = (y + .5f - cy) / ry;
        if (d * d < 1) {
            int w = (int)(rx * sqrtf(1 - d * d) + .5f);
            if (level >= 64) {
                _r((int)cx - w, y, 2 * w, 1, c);
            } else {
                _dots((int)cx - w, y, 2 * w, 1, level, c);
            }
        }
    }
}

static void _ring(float cx, float cy, float r, int w, uint8_t c)
{
    int n = (int)(r * 6.3f) + 1;
    for (int i = 0; i < n; i++) {
        float a = i * 6.2832f / n;
        _r((int)(cx + cosf(a) * r), (int)(cy + sinf(a) * r), w, w, c);
    }
}

static void _line2(float x0, float y0, float x1, float y1, int w, uint8_t c)
{
    float dx = x1 - x0, dy = y1 - y0;
    int n = (int)MAX(fabsf(dx), fabsf(dy)) + 1;
    if (n > 600) {
        return;
    }
    for (int i = 0; i <= n; i++) {
        _r((int)(x0 + dx * i / n), (int)(y0 + dy * i / n), w, w, c);
    }
}

static void _rope(float x0, float y0, float x1, float y1, float sag, int w, uint8_t c)
{
    float px = x0, py = y0;
    for (int i = 1; i <= 10; i++) {
        float t = i / 10.0f, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t + sag * 4 * t * (1 - t);
        _line2(px, py, x, y, w, c);
        px = x;
        py = y;
    }
}

static float _wave(float n, float period)           // sine, period in steps
{
    return sinf(n * 6.2832f / period);
}

static float _ease(float t)                         // 0..1 smooth
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

static uint32_t _rnd(uint32_t i)
{
    i = (i ^ 61) ^ (i >> 16);
    i *= 9;
    i ^= i >> 4;
    i *= 0x27d4eb2d;
    return i ^ (i >> 15);
}

// ---- the actor: drawn small once, then put on the stage at any size and angle ----

enum { EYE_OPEN, EYE_ROUND, EYE_SHUT, EYE_ARCH, EYE_SLEEP, EYE_CROSS, EYE_WIDE, EYE_HALF, EYE_SPIRAL, EYE_HEART, EYE_ANGRY,
       EYE_SAD, EYE_POKED_L, EYE_POKED_R, EYE_WINK, EYE_NONE };
enum { MOUTH_SMILE, MOUTH_TALK, MOUTH_BIG, MOUTH_O, MOUTH_FLAT, MOUTH_FROWN, MOUTH_WAVY, MOUTH_SMIRK, MOUTH_TINY,
       MOUTH_CAT, MOUTH_NONE };

#define PW      64                  // the small picture, the case starts at PX, PY
#define PH      96
#define PX      9
#define PY      24
#define LEGS    8

typedef struct {
    float x, y;                     // where the feet are
    float sx, sy, rot;              // cells per pixel, angle
    int eye, mouth;
    int gx, gy;                     // eyes move
    bool blush, legs, cap, shades;
    bool halo;                      // dark edge, to stand out from others behind it
    float step;                     // of the legs
    int talk;                       // opening of MOUTH_TALK
    int floppy;                     // how far a disk sticks out
    int water;                      // tears behind the glass, 0..27
    int logo;                       // the heart grows
    int shades_y;
} actor_t;

static uint8_t s_p[PH][PW];         // 0 = nothing, else colour + 1
static int s_px0, s_px1, s_py0, s_py1;  // the part of it that is used

static void _p(int x, int y, int w, int h, uint8_t c)
{
    int x0 = MAX(x + PX, 0), y0 = MAX(y + PY, 0), x1 = MIN(x + PX + w, PW), y1 = MIN(y + PY + h, PH);
    if (x0 < x1 && y0 < y1) {
        s_px0 = MIN(s_px0, x0);
        s_px1 = MAX(s_px1, x1);
        s_py0 = MIN(s_py0, y0);
        s_py1 = MAX(s_py1, y1);
    }
    for (; y0 < y1 && x0 < x1; y0++) {
        memset(&s_p[y0][x0], c + 1, x1 - x0);
    }
}

static void _picon(const char *const *m, int x, int y, uint8_t c)
{
    for (int j = 0; m[j]; j++) {
        for (int i = 0; m[j][i]; i++) {
            if (m[j][i] == '#') {
                _p(x + i, y + j, 1, 1, c);
            }
        }
    }
}

static const char *const s_logo[] = {"##.##", "#####", ".###.", "..#..", NULL};
static const char *const s_logo2[] = {".##.##.", "#######", "#######", ".#####.", "..###..", "...#...", NULL};

static void _eye(int eye, bool right, int lx, int ly)
{
    int x = right ? 28 : 12;
#define E(a, b, w, h) _p((a) + lx, (b) + ly, w, h, INK)
    switch (eye) {
        case EYE_ARCH:
            E(x, 15, 1, 2); E(x + 1, 14, 1, 1); E(x + 2, 13, 2, 1); E(x + 4, 14, 1, 1); E(x + 5, 15, 1, 2);
            break;
        case EYE_SLEEP:
            E(x, 14, 1, 1); E(x + 1, 15, 4, 1); E(x + 5, 14, 1, 1);
            break;
        case EYE_CROSS:
            for (int k = 0; k < 5; k++) {
                E(x + right + k, 12 + k, 1, 1); E(x + right + 4 - k, 12 + k, 1, 1);
            }
            break;
        case EYE_SHUT:
            E(right ? 30 : 13, 15, 3, 1);
            break;
        case EYE_ROUND:
            x = right ? 29 : 13;
            E(x + 1, 11, 2, 6); E(x, 12, 4, 4);
            break;
        case EYE_WIDE:
            E(x + 1, 10, 4, 8); E(x, 11, 6, 6);
            _p(x + 2 + lx, 13 + ly, 2, 2, BG);
            break;
        case EYE_HALF:
            E(right ? 30 : 13, 14, 3, 3); E(right ? 29 : 12, 13, 5, 1);
            break;
        case EYE_HEART:
            _picon(s_logo, x + lx, 12 + ly, RED);
            break;
        case EYE_SPIRAL: {
            static const char *const m[7] = {".#####.", "#.....#", "#.###.#", "#.#.#.#", "#.#...#", "#..###.", ".#....."};
            for (int b = 0; b < 7; b++) {
                for (int a = 0; a < 7; a++) {
                    int t = lx & 3;         // turns with lx
                    char c = t == 0 ? m[b][a] : t == 1 ? m[6 - a][b] : t == 2 ? m[6 - b][6 - a] : m[a][6 - b];
                    if (c == '#') {
                        _p(x - (right ? 0 : 1) + a, 11 + b, 1, 1, INK);
                    }
                }
            }
            break;
        }
        case EYE_ANGRY:
        case EYE_SAD:
            E(right ? 30 : 13, 13, 3, 4);
            for (int i = 0; i < 6; i++) {
                bool in = eye == EYE_ANGRY;
                E((right ? 28 : 12) + i, 9 + (right == in ? 5 - i : i) / 2, 1, 1);
            }
            break;
        case EYE_NONE:
            break;
        default:
            E(right ? 30 : 13, 12, 3, 5);
            break;
    }
#undef E
}

static void _poked(bool right)              // > or <
{
    int x = right ? 28 : 13;
    for (int i = 0; i < 3; i++) {
        _p(right ? x + 3 - i : x + i, 12 + i, 2, 1, INK);
        _p(right ? x + 3 - i : x + i, 16 - i, 2, 1, INK);
    }
}

static void _mouth(int mouth, int lx, int ly, const actor_t *a, int n)
{
#define E(x, y, w, h) _p((x) + lx, (y) + ly, w, h, INK)
    switch (mouth) {
        case MOUTH_TALK: {
            int o = a->talk;
            E(20, 22, 6, 1);
            if (o > 1) {
                E(19, 23, 1, o - 1); E(26, 23, 1, o - 1); E(20, 22 + o, 6, 1);
            }
            break;
        }
        case MOUTH_BIG:
            E(17, 21, 12, 1); E(17, 22, 1, 2); E(28, 22, 1, 2); E(18, 24, 1, 1); E(27, 24, 1, 1);
            E(19, 25, 8, 1); E(20, 24, 6, 1);
            break;
        case MOUTH_O:
            E(21, 22, 4, 1); E(20, 23, 1, 2); E(25, 23, 1, 2); E(21, 25, 4, 1);
            break;
        case MOUTH_FLAT:
            E(21, 24, 5, 1);
            break;
        case MOUTH_TINY:
            E(22, 22, 2, 2);
            break;
        case MOUTH_FROWN:
            E(18, 25, 1, 1); E(19, 24, 2, 1); E(21, 23, 4, 1); E(25, 24, 2, 1); E(27, 25, 1, 1);
            break;
        case MOUTH_WAVY:
            for (int i = 0; i < 12; i++) {
                E(17 + i, 23 + (i + n) / 2 % 2, 1, 1);
            }
            break;
        case MOUTH_SMIRK:
            E(18, 24, 8, 1); E(26, 23, 2, 1); E(28, 21, 1, 2);
            break;
        case MOUTH_CAT:
            E(17, 21, 1, 2); E(18, 23, 2, 1); E(20, 22, 1, 1); E(21, 21, 1, 1); E(22, 22, 1, 1); E(23, 23, 2, 1);
            E(25, 21, 1, 2);
            break;
        case MOUTH_NONE:
            break;
        default:
            E(16, 21, 1, 1); E(17, 22, 1, 1); E(18, 23, 2, 1); E(20, 24, 6, 1); E(26, 23, 2, 1);
            E(28, 22, 1, 1); E(29, 21, 1, 1);
            break;
    }
#undef E
}

static void _paint(const actor_t *a, int n) // into the small picture
{
    memset(s_p, 0, sizeof(s_p));
    s_px0 = PW;
    s_py0 = PH;
    s_px1 = s_py1 = 0;
    if (a->halo) {
        _p(-2, 0, 50, 53, BG);
        _p(0, -2, 46, 58, BG);
        _p(2, 53, 42, 8, BG);
    }
    if (a->legs) {
        for (int i = 0; i < 2; i++) {
            int up = (int)(2.5f * MAX(0, _wave(a->step + i * 4, 8))), x = 13 + i * 15 + (int)(2 * _wave(a->step + i * 4 + 2, 8));
            _p(x, 58, 3, LEGS - 1 - up, INK);
            _p(x, 57 + LEGS - up, 6, 2, INK);
        }
    }
    _p(4, 54, 38, 5, INK);                  // foot
    _p(4, 55, 38, 1, BG);
    _p(2, 0, 42, 55, INK);                  // case
    _p(1, 1, 44, 53, INK);
    _p(0, 2, 46, 51, INK);
    for (int i = 3; i < 52; i += 2) {
        _p(44, i, 1, 1, BG);
    }
    _p(7, 5, 32, 29, BG);                   // screen
    _p(6, 6, 34, 27, BG);
    _p(5, 7, 36, 25, BG);
    _p(0, 47, 46, 1, BG);
    _p(25, 40, 15, 2, BG);                  // floppy drive
    _p(30, 39, 5, 1, BG);
    _p(30, 42, 5, 1, BG);
    if (a->floppy > 0) {                    // like a tongue
        _p(26, 41, 13, a->floppy, BG);
        _p(27, 41, 11, a->floppy - 1, INK);
        _p(30, 41 + a->floppy / 2, 5, MAX(1, a->floppy / 2 - 1), RED);
    }
    if (a->logo) {
        _picon(s_logo2, 5, 38, RED);
    } else {
        _picon(s_logo, 6, 39, RED);
    }

    int eye = a->eye, right = a->eye;
    if (eye == EYE_WINK) {
        eye = EYE_OPEN;
        right = EYE_ARCH;
    }
    if (eye == EYE_POKED_L || eye == EYE_POKED_R) {
        bool l = eye == EYE_POKED_L;
        _poked(!l);
        _eye(EYE_OPEN, l, a->gx, a->gy);
    } else {
        _eye(eye, false, a->gx, a->gy);
        _eye(right, true, a->gx, a->gy);
    }
    if (a->blush) {
        for (int i = 0; i < 2; i++) {
            int x = i ? 33 : 8;
            _p(x, 20, 1, 1, INK); _p(x + 2, 20, 1, 1, INK); _p(x + 1, 21, 1, 1, INK); _p(x + 3, 21, 1, 1, INK);
        }
    }
    _mouth(a->mouth, a->eye == EYE_SPIRAL ? 0 : a->gx, a->gy, a, n);
    for (int y = 33 - a->water; y < 33; y++) {
        for (int x = 6; x < 40; x++) {
            int top = 33 - a->water + (int)(1.5f + 1.5f * _wave(x + n, 11));
            if (y >= top && (y == top || (x + y) % 2)) {
                _p(x, y, 1, 1, INK);
            }
        }
    }
    if (a->shades) {
        int y = 11 + a->shades_y;
        _p(4, y, 38, 2, y < 5 ? INK : BG);
        for (int i = 0; i < 2; i++) {
            int x = i ? 25 : 9;
            _p(x, y, 13, 6, INK);
            _p(x + 1, y + 6, 11, 1, INK);
            for (int j = 0; j < 4 && n % 16 < 9; j++) {     // glint
                _p(x + n % 16 + 3 - j, y + 1 + j, 2, 1, BG);
            }
        }
        _p(9, y, 29, 1, INK);
    }
    if (a->cap) {                           // nightcap
        for (int i = 0; i < 12; i++) {
            _p(12 + i + (i > 8 ? (i - 8) * 2 : 0), -i - 1, 26 - i * 2, 1, i / 2 % 2 ? BG : INK);
            if (i / 2 % 2) {
                _p(12 + i + (i > 8 ? (i - 8) * 2 : 0), -i - 1, 1, 1, INK);
                _p(37 - i + (i > 8 ? (i - 8) * 2 : 0), -i - 1, 1, 1, INK);
            }
        }
        _p(32, -12, 9, 2, INK);
        _p(39, -11, 4, 4, RED);
        _p(9, -2, 30, 3, INK);
    }
}

// ---- mixed cells ----

static const uint8_t s_pair[6][2] = {{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}};

static int _mixed(int a, int b, int w)      // w eighths of b, the rest a
{
    static const uint8_t index[4][4] = {{0, 0, 1, 2}, {0, 0, 3, 4}, {1, 3, 0, 5}, {2, 4, 5, 0}};

    if (a == b || w <= 0) {
        return a;
    }
    if (w >= 8) {
        return b;
    }
    return CELL_COLORS + index[a][b] * 7 + (a < b ? w : 8 - w) - 1;
}

static int _plain(int cell)                 // the stronger colour of a mixed cell
{
    if (cell < CELL_COLORS) {
        return cell;
    }
    cell -= CELL_COLORS;
    return s_pair[cell / 7][cell % 7 >= 3];
}

int mac_dim(int cell)
{
    if (cell < CELL_COLORS) {
        return cell == CELL_INK ? CELL_DIM : cell;
    }
    int k = cell - CELL_COLORS, a = s_pair[k / 7][0], b = s_pair[k / 7][1];
    return _mixed(a == CELL_INK ? CELL_DIM : a, b == CELL_INK ? CELL_DIM : b, k % 7 + 1);
}

void mac_rgb(int cell, uint8_t rgb[3])
{
    static const uint8_t color[CELL_COLORS][3] = {
        [CELL_BG] = {0, 0, 0}, [CELL_INK] = {0xF3, 0xEC, 0xDB}, [CELL_DIM] = {0x8D, 0x87, 0x78}, [CELL_RED] = {0xFF, 0x6B, 0x5E},
    };
    int k = cell - CELL_COLORS, a = k < 0 ? cell : s_pair[k / 7][0], b = k < 0 ? cell : s_pair[k / 7][1], w = k < 0 ? 0 : k % 7 + 1;

    for (int i = 0; i < 3; i++) {           // mix the light, not the numbers: gamma is about 2
        int p = color[a][i], q = color[b][i];
        rgb[i] = (uint8_t)(sqrtf((p * p * (8 - w) + q * q * w) / 8.f) + .5f);
    }
}

// Put the small picture on the stage: the point (px, py) of the case comes to (x, y). Edges are smooth:
// with hard cells the rows of a slowly leaning Mac jump one after the other, which looks like tearing.
static void _clip(int u, int du, int lo, int hi, int *k0, int *k1)      // the k with lo <= u + k * du < hi
{
    if (du < 0) {
        int t = lo;
        u = -u;
        du = -du;
        lo = -hi + 1;
        hi = -t + 1;
    }
    if (du == 0) {
        if (u < lo || u >= hi) {
            *k1 = 0;
        }
        return;
    }
    if (u < lo) {
        *k0 = MAX(*k0, (lo - u + du - 1) / du);
    }
    *k1 = u >= hi ? 0 : MIN(*k1, (hi - u + du - 1) / du);
}

static void _stamp(float px, float py, float x, float y, float sx, float sy, float rot)
{
    float c = cosf(rot), s = sinf(rot);
    float fx0 = S, fx1 = 0, fy0 = S, fy1 = 0;
    for (int i = 0; i < 4; i++) {           // where the corners of the used part come
        float dx = ((i & 1 ? s_px1 : s_px0) - px - PX) * sx, dy = ((i & 2 ? s_py1 : s_py0) - py - PY) * sy;
        float cx = x + dx * c - dy * s, cy = y + dx * s + dy * c;
        fx0 = MIN(fx0, cx);
        fx1 = MAX(fx1, cx);
        fy0 = MIN(fy0, cy);
        fy1 = MAX(fy1, cy);
    }
    const int x0 = MAX((int)fx0 - 2, 0), x1 = MIN((int)fx1 + 2, S), y0 = MAX((int)fy0 - 2, 0), y1 = MIN((int)fy1 + 2, S);
    const int u0 = MAX(s_px0 - 1, 0) << 16, u1 = MIN(s_px1, PW - 1) << 16, v0 = MAX(s_py0 - 1, 0) << 16, v1 = MIN(s_py1, PH - 1) << 16;
    const bool hard = rot == 0 && sx < 1;   // small ones, in the cascade up to 200: no edges to smooth
    int du = (int)(c / sx * 65536), dv = (int)(-s / sy * 65536);

    // how fast one colour changes to the next: within one cell
    const int ku = (int)(MAX(sx, 1) * 256), kv = (int)(MAX(sy, 1) * 256);
    for (int j = y0; j < y1; j++) {
        float ex = x0 + .5f - x, ey = j + .5f - y;
        int u = (int)(((ex * c + ey * s) / sx + px + PX - .5f) * 65536), v = (int)(((-ex * s + ey * c) / sy + py + PY - .5f) * 65536);
        int k0 = 0, k1 = x1 - x0;
        _clip(u, du, u0, u1, &k0, &k1);
        _clip(v, dv, v0, v1, &k0, &k1);
        uint8_t *d = s_c + j * S + x0 + k0;
        u += k0 * du;
        v += k0 * dv;
        for (int i = k0; i < k1; i++, u += du, v += dv, d++) {
            if (hard) {
                uint8_t h = s_p[(v + 32768) >> 16][(u + 32768) >> 16];
                if (h) {
                    *d = h - 1;
                }
                continue;
            }
            const uint8_t *q = &s_p[v >> 16][u >> 16];
            if (q[0] == q[1] && q[0] == q[PW] && q[0] == q[PW + 1]) {
                if (q[0]) {
                    *d = q[0] - 1;
                }
                continue;
            }
            int wu = (((u >> 8 & 255) - 128) * ku >> 8) + 128, wv = (((v >> 8 & 255) - 128) * kv >> 8) + 128;
            wu = wu < 0 ? 0 : wu > 256 ? 256 : wu;
            wv = wv < 0 ? 0 : wv > 256 ? 256 : wv;
            int under = _plain(*d), sum[CELL_COLORS] = {0};
            int w3 = wu * wv, w2 = (256 - wu) * wv, w1 = wu * (256 - wv), w0 = 65536 - w1 - w2 - w3;
            sum[q[0] ? q[0] - 1 : under] += w0;
            sum[q[1] ? q[1] - 1 : under] += w1;
            sum[q[PW] ? q[PW] - 1 : under] += w2;
            sum[q[PW + 1] ? q[PW + 1] - 1 : under] += w3;
            int a = 0, b = -1;              // the two strongest colours
            for (int k = 1; k < CELL_COLORS; k++) {
                if (sum[k] > sum[a]) {
                    b = a;
                    a = k;
                } else if (b < 0 || sum[k] > sum[b]) {
                    b = k;
                }
            }
            if (sum[b]) {
                int all = sum[a] + sum[b];
                *d = _mixed(a, b, (sum[b] * 8 + all / 2) / all);
            } else {
                *d = a;
            }
        }
    }
}

static void _actor(const actor_t *a, int n)
{
    _paint(a, n);
    _stamp(23, a->legs ? 59 + LEGS : 59, a->x + s_dx, a->y + s_dy, a->sx, a->sy, a->rot);
}

static void _place(const actor_t *a, float ux, float uy, float *x, float *y)    // a point of the case on the stage
{
    float dx = (ux - 23) * a->sx, dy = (uy - (a->legs ? 59 + LEGS : 59)) * a->sy;
    *x = a->x + dx * cosf(a->rot) - dy * sinf(a->rot);
    *y = a->y + dx * sinf(a->rot) + dy * cosf(a->rot);
}

#define HOME_X  112
#define HOME_Y  160

static actor_t _new(float scale)
{
    return (actor_t){.x = HOME_X, .y = HOME_Y, .sx = scale, .sy = scale, .blush = true};
}

static void _squash(actor_t *a, float k)    // k > 0 flat and wide, k < 0 tall and thin
{
    a->sy *= 1 - k;
    a->sx *= 1 + k * .7f;
}

static void _keyboard(int x, int y, int n, int rate)    // rate: one key in so many is down, 0 = none
{
    _r(x, y, 80, 14, INK);
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 12; i++) {
            if (!rate || _rnd(i * 7 + r * 31 + n * 97) % rate) {
                _r(x + 4 + i * 6 + r * 2, y + 2 + r * 4, 4, 2, BG);
            }
        }
    }
    _r(x + 20, y + 10, 40, 2, BG);
}

static void _mouse(int x, int y)            // top left; the cord starts at x + 6, y
{
    _r(x + 2, y, 10, 2, INK);
    _r(x, y + 2, 14, 12, INK);
    _r(x + 6, y + 2, 2, 4, BG);
    _r(x, y + 6, 14, 2, BG);
}

#define KEYS_X  62
#define KEYS_Y  166
#define MOUSE_X 156
#define MOUSE_Y 166

static void _desk(const actor_t *a, int n, int rate, float mx, float my)    // keyboard, mouse and its cord
{
    float x, y;
    _place(a, 42, 56, &x, &y);
    _rope(x, y, mx + 6, my, 5, 2, INK);
    _keyboard(KEYS_X, KEYS_Y, n, rate);
    _mouse(mx, my);
}

static void _hearts(int n, int count, float x, float y, float spread)
{
    for (int i = 0; i < count; i++) {
        int k = n + i * 5, a = k % 14;
        float px = (_rnd(i * 13 + k / 14) % 100) / 100.0f;
        px = x + (i % 2 ? 1 : -1) * (46 + px * (spread - 46)) - 5;     // beside the Mac, not behind it
        _icon(s_heart, px + 3 * _wave(k, 7), y - a * 5, RED, a < 2 || a > 11 ? 1 : 2);
    }
}

static const char *const s_note[] = {"..###", "..#.#", "..#..", "###..", "###..", NULL};
static const char *const s_ha[] = {"#.#..#.", "#.#.#.#", "###.###", "#.#.#.#", "#.#.#.#", NULL};
static const char *const s_bang[] = {"##", "##", "##", "##", "..", "##", NULL};
static const char *const s_ptr[] = {"#......", "##.....", "###....", "####...", "#####..", "######.", "####...", "#.##...", "..##...", NULL};

// ---- states and emotions ----

static bool _blink(int n)
{
    return n % 31 == 0 || n % 87 == 40;
}

static void _look(actor_t *a, const mac_in_t *in)   // at the finger
{
    if (in->gaze) {
        a->gx = (int)(in->gx * 4);
        a->gy = (int)(in->gy * 3);
        a->rot += in->gx * .07f;
    }
}

// Idle: a calm moment, then one of eight little acts
static void _idle(float fn, const mac_in_t *in)
{
    static const int8_t glance[7] = {0, 0, 2, 0, 0, -2, 0};
    int n = (int)fn, act = n / 44 % 8;
    float t = fn - n / 44 * 44 - 14;                // < 0: calm
    float mx = MOUSE_X, my = MOUSE_Y;
    actor_t a = _new(2);
    int rate = 0;

    a.gx = glance[n / 10 % 7];
    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.sy += .018f * _wave(fn, 24);                  // breathing
    if (in->gaze) {
        t = -1;
    }
    if (t >= 0) {
        float u = t / 30;
        a.gx = 0;
        switch (act) {
            case 0:                                 // the mouse takes a run around the Mac
                mx = u < .5f ? MOUSE_X + 40 * _ease(u * 5) - 170 * _ease(u * 2.6f - .3f) : -14 + 170 * _ease(u * 2 - 1);
                my = MOUSE_Y + 14 * sinf(u * 3.14f) - 3 * fabsf(_wave(t, 4));
                a.gx = (int)((mx - 112) / 22);
                a.gx = MAX(-4, MIN(4, a.gx));
                a.gy = 2;
                break;
            case 1: {                               // two hops
                float h = fabsf(sinf(u * 6.2832f));
                a.y -= h * 18;
                _squash(&a, h < .25f ? .1f * (1 - h * 4) : -.05f);
                a.eye = EYE_ARCH;
                break;
            }
            case 2:                                 // a yawn
                _squash(&a, -.1f * sinf(u * 3.14f));
                a.eye = u > .2f && u < .85f ? EYE_SLEEP : EYE_HALF;
                a.mouth = u > .2f && u < .8f ? MOUTH_O : MOUTH_FLAT;
                break;
            case 3:                                 // sticks its tongue out
                a.floppy = (int)(11 * _ease(sinf(u * 3.14f) * 1.6f));
                a.eye = u > .3f && u < .8f ? EYE_WINK : EYE_OPEN;
                a.rot = -.08f * sinf(u * 3.14f);
                break;
            case 4:                                 // nods off, starts up
                if (u < .72f) {
                    a.rot = .3f * _ease(u * 1.5f);
                    a.eye = u < .25f ? EYE_HALF : EYE_SLEEP;
                    a.mouth = MOUTH_TINY;
                } else {
                    a.rot = .1f * _wave(t, 3) * (1 - u);
                    a.y -= 8 * (1 - u) * 3;
                    a.eye = EYE_WIDE;
                    a.mouth = MOUTH_O;
                    _icon(s_bang, 170, 48, RED, 2);
                }
                break;
            case 5:                                 // hums a tune
                a.rot = .09f * _wave(t, 8);
                a.eye = EYE_ARCH;
                a.mouth = (int)t / 2 % 2 ? MOUTH_O : MOUTH_CAT;
                for (int i = 0; i < 3; i++) {
                    float k = t - i * 7;
                    if (k > 0 && k < 18) {
                        _icon(s_note, 168 + k * 1.6f + 3 * _wave(k, 6), 92 - k * 3, INK, 2);
                    }
                }
                break;
            case 6:                                 // a butterfly pointer lands on its head
                {
                    float px = 210 - 98 * _ease(u * 2), py = 60 - 32 * _ease(u * 2) + 8 * _wave(t, 9) * (u < .5f);
                    if (u > .85f) {
                        px += (u - .85f) * 700;
                        py -= (u - .85f) * 200;
                    }
                    _icon(s_ptr, px, py, INK, (int)t % 2 && u < .5f ? 1 : 2);
                    a.gx = (int)((px - 112) / 24);
                    a.gy = -2;
                    a.mouth = u > .5f && u < .85f ? MOUTH_O : MOUTH_SMILE;
                }
                break;
            default:                                // types by itself, letters pop out of the keys
                rate = 3;
                a.gy = 2;
                a.gx = (int)t / 3 % 3 - 1;
                for (int i = 0; i < 5; i++) {
                    float k = t - i * 5;
                    if (k > 0 && k < 10) {
                        static const char *const w[5] = {"h", "e", "l", "l", "o"};
                        _text(w[i], w[i] + 1, KEYS_X + 6 + i * 15, KEYS_Y - 8 - k * 3 + k * k * .25f, 1, INK);
                    }
                }
                break;
        }
    }
    _look(&a, in);
    _actor(&a, n);
    _desk(&a, n, rate, mx, my);
}

static void _boot(float fn)                 // falls from above, bounces, the screen lights up
{
    int n = (int)fn;
    actor_t a = _new(2);
    float t = fn / 7;

    a.eye = EYE_NONE;
    a.mouth = MOUTH_NONE;
    a.blush = false;
    if (t < 1) {
        a.y = HOME_Y - 180 * (1 - t * t);
    } else if (t < 2) {
        float h = 4 * (t - 1) * (2 - t);
        a.y = HOME_Y - 24 * h;
        a.rot = .06f * h;
        _squash(&a, h < .3f ? .16f * (1 - h / .3f) : 0);
    } else if (t < 2.6f) {
        float h = 4 * (t - 2) * (2.6f - t) / .36f;
        a.y = HOME_Y - 6 * h;
    } else if (fn > 24) {
        a.eye = _blink(n) ? EYE_SHUT : n < 30 ? EYE_WIDE : EYE_OPEN;
        a.mouth = MOUTH_SMILE;
        a.blush = n > 30;
        a.gx = n < 30 ? 0 : (int)(3 * _wave(fn, 30));
        a.sy += .02f * _wave(fn, 12);
    }
    _actor(&a, n);
    if (fn > 18 && fn <= 24) {              // the beam opens
        float x, y;
        int h = (int)(fn - 18) * 9;
        _place(&a, 23, 19, &x, &y);
        _r(x - 32, y - h / 2, 64, MAX(2, h), INK);
    }
    if (t > 1) {
        _desk(&a, n, 0, MOUSE_X, MOUSE_Y - (t < 2 ? 6 * sinf((t - 1) * 3.14f) : 0));
    }
}

static void _listen(float fn, const mac_in_t *in)
{
    int n = (int)fn, waves = (n >> 1) % 4;
    float v = .4f + .4f * _wave(fn, 9);
    actor_t a = _new(2);

    if (in->level) {
        v = in->level[0];
        waves = v > .66f ? 3 : v > .36f ? 2 : v > .12f;
    }
    a.eye = _blink(n) ? EYE_SHUT : EYE_ROUND;
    a.mouth = MOUTH_O;
    a.blush = false;
    a.rot = .05f * _wave(fn, 26);
    _squash(&a, -.05f * v);                 // pricks up its ears
    a.gy = v > .5f ? -1 : 0;
    _look(&a, in);
    _actor(&a, n);
    _desk(&a, n, 0, MOUSE_X, MOUSE_Y);
    for (int s = -1; s <= 1; s += 2) {      // the voice arrives from both sides
        for (int i = 0; i < waves; i++) {
            int h = 8 + i * 8, x = 114 + s * (60 + i * 8) - (s < 0 ? 2 : 0);
            _r(x, 78 - h / 2, 2, h, INK);
            _r(x - s * 2, 78 - h / 2 - 2, 2, 2, INK);
            _r(x - s * 2, 78 + h / 2, 2, 2, INK);
        }
    }
}

static void _think(float fn)
{
    int n = (int)fn, look = n / 12 % 3;
    actor_t a = _new(2);

    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.gx = look == 0 ? 3 : look == 1 ? 0 : -3;
    a.gy = -3;
    a.mouth = MOUTH_FLAT;
    a.blush = false;
    a.rot = .1f * _ease(_wave(fn, 36) * .5f + .5f) - .05f;
    _actor(&a, n);
    _desk(&a, n, 5, MOUSE_X, MOUSE_Y);
    _watch(182, 60 + (n % 8 >= 4), n);
    for (int i = 0; i < n / 3 % 4; i++) {   // the thought grows out of its head
        int r = 2 + i * 2;
        _disc(58 - i * 11, 50 - i * 6 + 14, r, r, 64, INK);
        if (i > 0) {
            _disc(58 - i * 11, 50 - i * 6 + 14, r - 1.5f, r - 1.5f, 64, BG);
        }
    }
}

static void _talk(float fn, const mac_in_t *in)
{
    static const uint8_t open[6] = {1, 4, 2, 5, 1, 3};
    int n = (int)fn;
    actor_t a = _new(2);

    _bubble(18, 40, 194, 82, 64);
    if (in->speech) {
        _speech(in->speech, in->speech_len);
    }
    a.y = 256 - 3 * fabsf(_wave(fn, 8));
    a.rot = .06f * _wave(fn, 16);
    a.blush = false;
    a.mouth = MOUTH_TALK;
    a.talk = open[n % 6];
    a.eye = _blink(n) ? EYE_SHUT : n / 24 % 4 == 3 ? EYE_ARCH : EYE_OPEN;
    a.gx = (int)(2.4f * _wave(fn, 40));
    a.gy = -1;
    switch (in->mood) {
        case FACE_LOVE:     a.eye = EYE_HEART; a.logo = n % 6 < 3; a.blush = true; break;
        case FACE_HAPPY:
        case FACE_PET:
        case FACE_EAT:      a.eye = EYE_ARCH; a.blush = true; break;
        case FACE_LAUGH:    a.eye = EYE_ARCH; a.rot *= 2; a.y -= 3 * fabsf(_wave(fn, 5)); break;
        case FACE_WINK:     a.eye = n % 16 < 8 ? EYE_WINK : EYE_OPEN; a.blush = true; break;
        case FACE_SHOCK:    a.eye = EYE_WIDE; break;
        case FACE_SHY:      a.gx = 3; a.gy = 1; a.blush = true; a.rot = .1f; break;
        case FACE_COOL:     a.shades = true; a.eye = EYE_NONE; break;
        case FACE_SAD:      a.eye = EYE_SAD; a.gy = 1; a.rot *= .4f; break;
        case FACE_CRY:      a.eye = EYE_SLEEP; a.water = 6; a.gy = 0; break;
        case FACE_ANGRY:    a.eye = EYE_ANGRY; a.x += n % 2 ? 1 : -1; break;
        case FACE_DIZZY:    a.eye = EYE_SPIRAL; a.gx = n / 2 % 4; a.rot *= 2; break;
        default:            break;
    }
    _look(&a, in);
    _actor(&a, n);
}

static void _happy(float fn)
{
    int n = (int)fn;
    float h = fabsf(_wave(fn, 12));
    actor_t a = _new(2);

    a.y -= h * 16;
    a.rot = .1f * _wave(fn, 24);
    _squash(&a, h < .3f ? .12f * (1 - h / .3f) : -.04f);
    a.eye = EYE_ARCH;
    a.mouth = MOUTH_BIG;
    a.logo = n % 6 < 3;
    _hearts(n, 5, 112, 120, 90);
    _actor(&a, n);
    _desk(&a, n, 0, MOUSE_X, MOUSE_Y - 8 * fabsf(_wave(fn + 3, 12)));
}

static void _asleep(float fn)
{
    static const uint8_t p[4][3] = {{56, 44, 0}, {24, 84, 3}, {196, 120, 6}, {34, 130, 9}};
    int n = (int)fn;
    float b = _wave(fn, 40);
    actor_t a = _new(1.7f);

    a.eye = EYE_SLEEP;
    a.mouth = MOUTH_TINY;
    a.blush = false;
    a.cap = true;
    a.rot = .1f + .03f * b;
    _squash(&a, .04f * b);
    _icon(s_moon, 28, 48, INK, 2);
    for (int i = 0; i < 4; i++) {
        if ((n + p[i][2]) % 14 > 3) {
            _icon(s_star, p[i][0], p[i][1], INK, 1);
        }
    }
    _actor(&a, n);
    _desk(&a, n, 0, MOUSE_X, MOUSE_Y);
    for (int i = 0; i < 3; i++) {
        float k = fmodf(fn + i * 14, 42);
        _icon(s_z, 176 + k * .8f + 4 * _wave(k, 18), 86 - k * 1.3f, INK, 1 + (int)k / 15);
    }
}

static void _signal(int x, int y, int k, int lit)   // Wi-Fi rings, lit from the inside
{
    for (int j = 0; s_rings[j]; j++) {
        for (int i = 0; s_rings[j][i]; i++) {
            if (s_rings[j][i] != '.') {
                _r(x + i * k, y + j * k, k, k, s_rings[j][i] - 'a' <= lit ? INK : CELL_DIM);
            }
        }
    }
}

static void _off(float fn)                  // no network: it looks for a signal, ring by ring, and finds none
{
    int n = (int)fn, k = n % 40, lit = k < 24 ? k / 8 : 2;
    float t = fmodf(fn, 40), reach = t < 26 ? _ease(t / 10) : 1 - _ease((t - 26) / 6);
    actor_t a = _new(2);

    a.eye = k < 24 ? (_blink(n) ? EYE_SHUT : EYE_OPEN) : EYE_CROSS;
    a.mouth = k < 24 ? MOUTH_FLAT : MOUTH_FROWN;
    a.blush = false;
    a.gx = 3 * reach;
    a.gy = 1 - 3 * reach;
    a.rot = .08f * reach;
    _squash(&a, .06f * (1 - reach));
    _actor(&a, n);
    _desk(&a, n, 0, MOUSE_X, MOUSE_Y);
    _signal(176, 38, 4, lit);
    for (int i = 0; i < 5 && k >= 24; i++) {
        _r(206 + i * 3, 60 + i * 3, 3, 3, RED);
        _r(218 - i * 3, 60 + i * 3, 3, 3, RED);
    }
}

// ---- pages for a new device ----

static void _setup(float fn, const mac_in_t *in)    // the Mac shows a card to scan
{
    static uint8_t qr[QR_N][QR_N];
    static char made[QR_MAX + 1];
    char want[80] = "WIFI:T:nopass;S:";
    const char *name = in->hot_spot ? in->hot_spot : "MacDesk";
    const int x0 = 98, y0 = 37, k = 4, edge = 12;
    int n = (int)fn, part = n % 144;
    actor_t a = _new(1.55f);

    strncat(want, name, 32);
    strcat(want, ";;");
    if (strcmp(want, made) != 0 && qr_make(want, qr)) {
        strcpy(made, want);
    }
    _cham(x0, y0, QR_N * k + 2 * edge, QR_N * k + 2 * edge, INK);
    for (int y = 0; y < QR_N; y++) {
        for (int x = 0; x < QR_N; x++) {
            if (qr[y][x]) {
                _r(x0 + edge + x * k, y0 + edge + y * k, k, k, BG);
            }
        }
    }

    float hop = n % 48 < 12 ? fabsf(_wave(fn, 12)) : 0;
    a.x = 50;
    a.y = y0 + QR_N * k + 2 * edge - 1 - 7 * hop;
    a.rot = .05f * _wave(fn, 24);
    a.eye = _blink(n) ? EYE_SHUT : hop > 0 ? EYE_ARCH : EYE_OPEN;
    a.mouth = in->caption ? MOUTH_O : hop > 0 ? MOUTH_BIG : MOUTH_SMILE;
    a.gx = n % 48 < 30 ? 3 : 0;
    _squash(&a, .03f * _wave(fn, 16));
    _actor(&a, n);
    _signal(33, 38, 3, n / 6 % 4 - 1);

    _center("连接 Wi-Fi", 14, INK);
    if (part >= 96) {
        _center("没弹出页面？手动打开网址", 168, CELL_DIM);
        _center("192.168.188.1", 190, INK);
    } else {
        _center(in->caption ? in->caption : "手机扫码，或连接这个热点", 168, in->caption ? RED : CELL_DIM);
        _center(name, 190, INK);
    }
}

static void _join(float fn)                         // the phone has sent the password
{
    int n = (int)fn;
    actor_t a = _new(2);

    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.mouth = MOUTH_CAT;
    a.gx = n % 40 < 28 ? 3 : -2;
    a.gy = n % 40 < 28 ? -2 : 1;
    a.rot = .06f * _wave(fn, 20);
    _squash(&a, .04f * _wave(fn, 10));
    _actor(&a, n);
    _desk(&a, n, 2, MOUSE_X, MOUSE_Y);
    _signal(176, 38, 4, n / 5 % 4 - 1);
}

static void _battery(float fn, bool empty)          // low: it is tired; empty: it falls asleep before it is switched off
{
    int n = (int)fn, x = 172, y = 42;
    float b = _wave(fn, empty ? 40 : 24);
    actor_t a = _new(2);

    a.eye = empty ? EYE_SLEEP : _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.mouth = empty ? MOUTH_TINY : MOUTH_FROWN;
    a.blush = false;
    a.gx = 3;
    a.gy = -2;
    a.rot = empty ? .1f : .04f * b;
    _squash(&a, .04f + .03f * b);
    _actor(&a, n);
    _desk(&a, n, 0, MOUSE_X, MOUSE_Y);
    _r(x + 6, y - 4, 10, 4, INK);
    _r(x, y, 22, 36, INK);
    _r(x + 3, y + 3, 16, 30, BG);
    if (!empty && n % 10 < 7) {
        _r(x + 5, y + 25, 12, 6, RED);
    }
    for (int i = 0; i < 12 && empty; i++) {         // a cross
        _r(x + 5 + i, y + 12 + i, 2, 2, RED);
        _r(x + 16 - i, y + 12 + i, 2, 2, RED);
    }
}

static void _digits(const char *s, int y)           // each on a card
{
    int len = strlen(s), k = len > 6 ? 2 : 3, w = k * 11, x = 115 - len * w / 2;

    for (; *s; s++, x += w) {
        int g = _glyph(*s);
        _cham(x + 1, y, w - 2, k * 20, INK);
        for (int j = 0; j < FONT_PIX_ROWS && g >= 0; j++) {
            for (int i = 0; i < 16; i++) {
                if (font_pix16_bits[g][j] >> (15 - i) & 1) {
                    _r(x + (w - font_pix16_adv[g] * k) / 2 + i * k, y + (j + 1) * k, k, k, BG);
                }
            }
        }
    }
}

static void _active(float fn, const mac_in_t *in)   // the code for the web page of the server
{
    int n = (int)fn;
    float hop = n % 40 < 12 ? fabsf(_wave(fn, 12)) : 0;
    actor_t a = _new(1);

    a.y = 97 - 5 * hop;
    a.eye = _blink(n) ? EYE_SHUT : hop > 0 ? EYE_ARCH : EYE_OPEN;
    a.mouth = hop > 0 ? MOUTH_BIG : MOUTH_SMILE;
    a.gy = hop > 0 ? 0 : 2;
    a.rot = .07f * _wave(fn, 20);
    _actor(&a, n);
    _center("激活设备", 14, INK);
    if (in->code && in->code[0]) {
        _digits(in->code, 102);
        _center("电脑或手机打开 xiaozhi.me", 168, CELL_DIM);
        _center("添加设备，填这个验证码", 190, INK);
    } else {
        _center("正在取验证码", 190, INK);
    }
}

static void _disk(int x, int y)
{
    _cham(x, y, 28, 28, INK);
    _r(x + 7, y, 14, 9, BG);
    _r(x + 15, y + 2, 4, 5, INK);
    _r(x + 5, y + 14, 18, 11, RED);
}

static void _update(int id, float fn, const mac_in_t *in)       // a new firmware comes on a floppy disk
{
    int n = (int)fn, p = in->progress;
    char t[48];
    actor_t a = _new(2);

    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    snprintf(t, sizeof(t), "%s %s", id == MAC_OFFER ? "有新版本" : id == MAC_UPDATED ? "现在是" : "新版本", in->version ? in->version : "");
    if (id == MAC_OFFER) {
        float hop = n % 32 < 12 ? fabsf(_wave(fn, 12)) : 0;
        a.x -= 24;
        a.y -= 4 + 5 * hop;
        a.eye = hop > 0 ? EYE_ARCH : a.eye;
        a.mouth = hop > 0 ? MOUTH_BIG : MOUTH_SMILE;
        a.gx = 3;
        _actor(&a, n);
        _disk(166, 92 + (int)(5 * _wave(fn, 20)));
        _center(in->notes && in->notes[0] ? in->notes : "软盘已经送到了", 168, CELL_DIM);
        _center("按键升级，点屏幕以后再说", 190, INK);
    } else if (id == MAC_UPDATE) {
        float u = fmodf(fn, 36) / 36;
        a.y -= 4;
        a.mouth = n % 6 < 3 ? MOUTH_FLAT : MOUTH_CAT;
        a.gy = 2;
        a.floppy = p > 100 ? 0 : (int)(11 * _ease(sinf(u * 3.14f) * 1.6f));
        _squash(&a, .05f * _wave(fn, 6));
        _actor(&a, n);
        _r(45, 172, 140, 12, INK);
        _r(47, 174, 136, 8, BG);
        _r(47, 174, 136 * MIN(p, 100) / 100, 8, RED);
        if (p > 100) {
            _center("马上重启，约一分钟，别断电", 190, INK);
        } else {
            char s[40];
            snprintf(s, sizeof(s), "正在下载 %d%%，别断电", p);
            _center(s, 190, INK);
        }
    } else {
        bool ok = id == MAC_UPDATED;
        a.eye = ok ? (n % 24 < 14 ? EYE_ARCH : a.eye) : a.eye;
        a.mouth = ok ? MOUTH_BIG : MOUTH_FROWN;
        a.blush = ok;
        a.y -= ok ? 6 * fabsf(_wave(fn, 16)) : 0;
        a.rot = ok ? .06f * _wave(fn, 16) : 0;
        _actor(&a, n);
        _desk(&a, n, 0, MOUSE_X, MOUSE_Y);
        if (!ok) {
            _center("没升级成", 14, INK);
            return;
        }
        for (int i = 0; i < 6; i++) {
            _icon(s_star, 22 + i % 2 * 164 + _rnd(i) % 14, 46 + i / 2 * 34 + (int)(4 * _wave(fn + i * 5, 18)), i % 3 ? INK : RED, 1);
        }
    }
    _center(t, 14, INK);
}

static void _emotion(face_e id, float fn, const mac_in_t *in)
{
    int n = (int)fn, rate = 0;
    float mx = MOUSE_X, my = MOUSE_Y, x, y;
    actor_t a = _new(2);
    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;

    switch (id) {
        case FACE_WINK:
            a.eye = n % 12 > 2 ? EYE_WINK : EYE_OPEN;
            a.mouth = MOUTH_SMIRK;
            a.rot = .13f * _ease(fn / 4);
            if (n % 12 > 2 && n % 12 < 9) {
                int k = n % 12 - 2;
                _icon(s_star, 172 + k * 3, 64 - k * 2, INK, k < 4 ? 2 : 1);
            }
            break;
        case FACE_LOVE:
            a.eye = EYE_HEART;
            a.logo = n % 4 < 2;
            a.rot = .08f * _wave(fn, 14);
            _squash(&a, .05f * _wave(fn, 7));
            _hearts(n, 9, 112, 130, 98);
            break;
        case FACE_LAUGH:                    // rolls about
            a.eye = EYE_ARCH;
            a.mouth = MOUTH_BIG;
            a.rot = .22f * _wave(fn, 8);
            a.x += 14 * _wave(fn, 8);
            a.y -= 5 * fabsf(_wave(fn, 4));
            for (int i = 0; i < 4; i++) {
                int k = (n + i * 4) % 16;
                _icon(s_ha, (i % 2 ? 176 : 18) + k / 2, 104 - k * 4, INK, k < 4 ? 1 : 2);
            }
            break;
        case FACE_SHOCK: {                  // jumps out of its keys
            float t = MIN(fn, 14) / 14;
            a.eye = EYE_WIDE;
            a.mouth = MOUTH_O;
            a.blush = false;
            a.y -= 60 * t * (1 - t);
            _squash(&a, -.14f * (1 - t * .6f));
            a.x += n % 2 ? 1 : -1;
            for (int i = 0; i < 14; i++) {
                float vx = (float)(_rnd(i) % 100 - 50) / 7, vy = 11 + _rnd(i + 50) % 6;
                _r(KEYS_X + 6 + i * 5 + vx * fn, KEYS_Y - vy * fn + .8f * fn * fn, 5, 4, INK);
            }
            _icon(s_bang, 176, 48 + n % 2, RED, 4);
            rate = 2;
            break;
        }
        case FACE_SHY:                      // hides behind the keyboard, peeps out
            a.y += 62 - 22 * _ease(_wave(fn - 6, 26) * 1.5f);
            a.gx = (int)(3 * _wave(fn, 13));
            a.mouth = MOUTH_TINY;
            _actor(&a, n);
            _r(0, KEYS_Y - 6, S, S, BG);
            for (int i = 0; i < 2; i++) {   // a big keyboard as a wall
                _cham(30, KEYS_Y - 10, 166, 30, INK);
            }
            for (int r = 0; r < 3; r++) {
                for (int i = 0; i < 13; i++) {
                    _r(38 + i * 12 + r * 3 - (r == 2 ? 6 : 0), KEYS_Y - 5 + r * 8, 9, 5, BG);
                }
            }
            for (int i = 0; i < 3; i++) {   // steam of embarrassment
                int k = (n + i * 5) % 15;
                _icon(s_heart, 60 + i * 50, 96 - k * 3, RED, 1);
            }
            return;
        case FACE_COOL:
            a.shades = true;
            a.shades_y = fn < 8 ? -(int)(30 * (1 - _ease(fn / 8))) : 0;
            a.mouth = MOUTH_SMIRK;
            a.eye = fn < 8 ? EYE_OPEN : EYE_NONE;
            a.blush = false;
            a.rot = fn < 10 ? 0 : -.12f * _ease((fn - 10) / 5);
            for (int i = 0; i < 9; i++) {   // light rays
                float w = i * .7f + fn * .05f;
                _line2(112 + cosf(w) * 86, 100 + sinf(w) * 76, 112 + cosf(w) * 104, 100 + sinf(w) * 92, 2, CELL_DIM);
            }
            break;
        case FACE_SAD:
        case FACE_CRY: {
            bool cry = id == FACE_CRY;
            a.eye = cry ? EYE_SLEEP : EYE_SAD;
            a.mouth = cry && n % 8 < 5 ? MOUTH_BIG : MOUTH_FROWN;
            a.blush = false;
            a.gy = 1;
            a.water = cry ? MIN(17, (int)(fn * .7f)) : 0;
            a.x += cry ? (n % 2) * 2 - 1 : 0;
            _squash(&a, cry ? .05f * _wave(fn, 5) : .07f);
            if (!cry) {                     // its own little rain cloud
                float cx = 112 + 6 * _wave(fn, 30);
                for (int i = 0; i < 16; i++) {
                    int k = (n * 5 + _rnd(i) % 60) % 60;
                    _r(cx - 44 + i * 6, 40 + k, 2, 5, INK);
                }
                a.y += 4;
                _disc(cx - 24, 36, 18, 9, 64, INK);
                _disc(cx, 31, 22, 13, 64, INK);
                _disc(cx + 24, 36, 18, 9, 64, INK);
            }
            break;
        }
        case FACE_ANGRY: {
            float heat = _ease(fn / 12);
            a.eye = EYE_ANGRY;
            a.mouth = MOUTH_FLAT;
            a.blush = false;
            a.x += n % 2 ? 2 * heat : -2 * heat;
            _squash(&a, .08f * heat * (.6f + .4f * _wave(fn, 3)));
            rate = 2;
            for (int i = 0; i < 10; i++) {  // steam from the vents
                float k = fmodf(fn * 1.4f + i * 1.6f, 16);
                int s = i % 2 ? 1 : -1;
                if (heat > .4f) {
                    _disc(112 + s * (50 + k * 4), 60 - k * 1.6f + 3 * _wave(k + i, 5), 2 + k * .5f, 2 + k * .5f, 64 - (int)k * 3, INK);
                }
            }
            for (int i = 0; i < 4; i++) {   // the comic book sign, red
                int s = i % 2 ? 1 : -1, t = i / 2 ? 1 : -1;
                _r(178 + s * 5 - 1, 66 + t * 5 - 1 + t * 2, 3, 6, RED);
                _r(178 + s * 5 - 1 + s * 2, 66 + t * 5 - 1, 6, 3, RED);
            }
            break;
        }
        case FACE_DIZZY:
            a.eye = EYE_SPIRAL;
            a.gx = n / 2 % 4;
            a.mouth = MOUTH_WAVY;
            a.blush = false;
            a.rot = .26f * _wave(fn, 11);
            a.x += 16 * _wave(fn + 2, 11);
            _actor(&a, n);
            _place(&a, 23, -5, &x, &y);
            for (int i = 0; i < 4; i++) {
                float w = fn * .6f + i * 1.57f;
                _icon(s_star, x + cosf(w) * 42 - 5, y + sinf(w) * 9 - 4, INK, sinf(w) > 0 ? 2 : 1);
            }
            _desk(&a, n, 0, MOUSE_X + 8 * _wave(fn, 7), MOUSE_Y);
            return;
        case FACE_PET:
            a.eye = EYE_ARCH;
            a.mouth = MOUTH_CAT;
            a.rot = in->gaze ? in->gx * .16f : .1f * _wave(fn, 10);
            _squash(&a, .05f + .04f * _wave(fn, 6));
            mx += 10 * _wave(fn, 4);        // wags its tail
            _hearts(n, 3, 112, 70, 60);
            break;
        case FACE_EAT: {                    // a disk flies in, is chewed, burps
            float t = fn;
            if (t < 7) {
                float u = _ease(t / 7);
                float fx = 220 - 104 * u, fy = 60 + 64 * u - 40 * u * (1 - u);
                a.eye = EYE_ROUND;
                a.gx = 3;
                a.mouth = MOUTH_O;
                _actor(&a, n);
                _r(fx, fy, 26, 24, INK);
                _r(fx + 6, fy, 12, 8, BG);
                _r(fx + 5, fy + 13, 16, 9, RED);
                _desk(&a, n, 0, mx, my);
                return;
            }
            a.eye = t < 24 ? EYE_ARCH : EYE_WIDE;
            a.mouth = t < 24 ? (n % 4 < 2 ? MOUTH_FLAT : MOUTH_CAT) : MOUTH_O;
            _squash(&a, t < 24 ? .07f * _wave(fn, 4) : -.08f);
            if (t < 24) {
                for (int i = 0; i < 6; i++) {
                    int k = (n + i * 3) % 9;
                    _r(126 + i * 6, 126 + k * 4, 2, 2, INK);
                }
            } else {
                _icon(s_heart, 172 + (t - 24) * 2, 90 - (t - 24) * 3, RED, 2);
            }
            break;
        }
        case FACE_OUCH_L:
        case FACE_OUCH_R: {
            int s = id == FACE_OUCH_L ? 1 : -1;
            float k = MAX(0, 1 - fn / 9);
            a.eye = s > 0 ? EYE_POKED_L : EYE_POKED_R;
            a.gx = s * 2;
            a.mouth = MOUTH_WAVY;
            a.rot = s * .22f * k * cosf(fn * .9f);
            a.x += s * 12 * k;
            for (int i = 0; i < 4; i++) {
                float w = 2.2f + i * .6f;
                float r = 60 + fn * 4;
                _line2(112 - s * cosf(w - 1.57f) * r, 84 - sinf(w) * r * .8f, 112 - s * cosf(w - 1.57f) * (r + 9), 84 - sinf(w) * (r + 9) * .8f, 2, INK);
            }
            break;
        }
        default:
            break;
    }
    _actor(&a, n);
    _desk(&a, n, rate, mx, my);
    if (id == FACE_CRY && fn > 24) {        // it runs over: out of the disk slot
        for (int i = 0; i < 7; i++) {
            _r(120 + i * 4, 126 + (n * 4 + i * 11) % 40, 2, 6, INK);
        }
        _disc(130, 184, MIN(80, (fn - 24) * 5), 4, 40, INK);
    }
    if (id == FACE_COOL && fn > 10 && n % 14 < 4) {
        _place(&a, 13, 12, &x, &y);
        _icon(s_star, x - 5, y - 5, INK, 2);
    }
}

static void _touch_act(int id, float fn)
{
    int n = (int)fn;
    actor_t a = _new(2);

    if (id == MAC_TYPE) {                   // the letters you type fly up into its screen
        static const char *const w[8] = {"A", "7", "&", "K", "?", "R", "3", "Z"};
        a.eye = EYE_ROUND;
        a.gy = 1;
        a.mouth = n % 4 < 2 ? MOUTH_O : MOUTH_SMILE;
        _squash(&a, .04f * _wave(fn, 4));
        _actor(&a, n);
        _desk(&a, n, 2, MOUSE_X, MOUSE_Y);
        for (int i = 0; i < 8; i++) {
            float k = fn - i * 1.4f;
            if (k > 0 && k < 11) {
                _text(w[i], w[i] + 1, KEYS_X + i * 9 + (74 - i * 4 - KEYS_X + 26 - i * 9 + i * 4) * k / 11 + 6 * _wave(k, 8),
                      KEYS_Y - 12 - k * 7, 1, RED);
            }
        }
        return;
    }
    // the mouse panics and runs three times across the desk
    float u = fn / 26, mx = MOUSE_X + 50 * sinf(u * 18.85f) * (1 - u) - 60 * sinf(u * 3.14f);
    a.eye = EYE_WIDE;
    a.mouth = MOUTH_O;
    a.gx = MAX(-4, MIN(4, (int)((mx - 112) / 18)));
    a.gy = 3;
    a.rot = a.gx * .025f;
    _actor(&a, n);
    _keyboard(KEYS_X, KEYS_Y, n, 0);
    float x, y;
    _place(&a, 42, 56, &x, &y);
    _rope(x, y, mx + 6, MOUSE_Y + 6, 8, 2, INK);
    _mouse(mx, MOUSE_Y + 6 - 6 * fabsf(_wave(fn, 3)));
}

// ---- scenes: what it dreams of when nobody talks to it ----

static void _cloud(float x, float y, float k, int level)
{
    _disc(x, y, 14 * k, 6 * k, level, INK);
    _disc(x + 12 * k, y - 5 * k, 12 * k, 9 * k, level, INK);
    _disc(x + 27 * k, y, 14 * k, 6 * k, level, INK);
}

static float _loop(float v, float span)     // v into 0..span
{
    v = fmodf(v, span);
    return v < 0 ? v + span : v;
}

static void _walk(float fn)                 // walks its mouse on the cord
{
    int n = (int)fn;
    actor_t a = _new(1.4f);
    float x, y, mx;

    _disc(190, 62, 16, 16, 64, INK);
    _disc(183, 57, 15, 15, 64, BG);         // moon
    _cloud(_loop(260 - fn * .8f, 300) - 50, 70, 1, 28);
    _cloud(_loop(120 - fn * .5f, 300) - 50, 52, .7f, 20);
    for (int i = 0; i < S; i++) {           // hills, far and near
        int h = (int)(118 + 9 * sinf((i + fn * 1.2f) * .035f) + 5 * sinf((i + fn * 1.2f) * .09f));
        _dots(i, h, 1, 160 - h, 12, INK);
        h = (int)(138 + 7 * sinf((i + fn * 3) * .05f));
        _dots(i, h, 1, 160 - h, 26, INK);
    }
    for (int i = 0; i < 3; i++) {           // lamps go by
        int lx = (int)_loop(i * 110 - fn * 6, 330) - 40;
        _r(lx, 92, 3, 70, INK);
        _r(lx, 92, 16, 3, INK);
        _r(lx + 12, 95, 8, 5, INK);
        for (int j = 0; j < 30; j++) {
            _dots(lx + 14 - j / 2, 100 + j, 4 + j, 1, 14 - j / 3, INK);
        }
    }
    _r(0, 160, S, 2, INK);
    for (int i = 0; i < 14; i++) {
        _r((int)_loop(i * 20 - fn * 6, 280) - 20, 168 + i * 7 % 12, 5 + i % 3 * 3, 1, INK);
    }
    a.x = 84;
    a.y = 161 - 3 * fabsf(_wave(fn, 8));
    a.legs = true;
    a.step = fn * 1.1f;
    a.rot = .05f * _wave(fn, 8);
    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.gx = 3;
    a.mouth = n / 20 % 2 ? MOUTH_CAT : MOUTH_SMILE;
    mx = 176 + 8 * _wave(fn, 23);
    _actor(&a, n);
    _place(&a, 38, 41, &x, &y);
    _rope(x, y, mx, 154, 8 - 6 * _wave(fn, 23), 1, INK);
    _mouse(mx, 147 - (int)(4 * fabsf(_wave(fn, 5))));
    _r(mx + 14, 153, 2, 2, RED);            // its nose
}

static void _fishing(float fn)              // sits on a window and fishes for pointers
{
    int n = (int)fn;
    bool bite = n > 46, up = n > 56;
    float pull = _ease((fn - 56) / 8), x, y;
    actor_t a = _new(1.08f);

    for (int i = 0; i < 3; i++) {
        _r(18, 108 + i * 3, 194, 1, INK);   // title bar of the window
    }
    _r(16, 104, 198, 2, INK);
    _r(16, 104, 2, 86, INK);
    _r(212, 104, 2, 86, INK);
    _r(16, 188, 198, 2, INK);
    _r(16, 118, 198, 2, INK);
    _r(24, 106, 12, 12, BG);
    _r(26, 107, 9, 9, INK);
    _r(27, 108, 7, 7, BG);
    for (int i = 18; i < 212; i++) {        // the water in it
        int h = (int)(128 + 2 * _wave(i + fn * 3, 34) + 1.5f * _wave(i - fn * 2, 19));
        _dots(i, h, 1, 188 - h, 14 + (i / 8 + n / 4) % 2 * 2, INK);
        _r(i, h, 1, 2, INK);
    }
    for (int i = 0; i < 4; i++) {           // pointers swim like fish
        float px = _loop((i % 2 ? 1 : -1) * fn * (1.2f + i * .4f) + i * 70, 176) + 20, py = 146 + i * 9 + 3 * _wave(fn + i * 5, 13);
        if (!(bite && i == 1)) {
            _icon(s_ptr, px, py, INK, i == 2 ? 2 : 1);
        }
    }
    a.x = 74;
    a.y = 105;
    a.eye = up ? EYE_ARCH : bite ? EYE_WIDE : _blink(n) ? EYE_SHUT : n / 16 % 2 ? EYE_HALF : EYE_OPEN;
    a.mouth = up ? MOUTH_BIG : bite ? MOUTH_O : MOUTH_FLAT;
    a.gx = 2;
    a.gy = up ? -2 : 2;
    a.rot = bite && !up ? .1f + .03f * (n % 2) : -.12f * pull;
    _actor(&a, n);
    _place(&a, 40, 41, &x, &y);
    float tx = 158, ty = 58 + (bite && !up ? 14 + n % 2 * 3 : 0) - 14 * pull;
    _rope(x, y, tx, ty, -8, 2, INK);        // the rod sticks in the disk slot
    float hy = 140 - 62 * pull + (bite && !up ? 4 : 2 * _wave(fn, 12)), hx = tx + (up ? 6 * _wave(fn, 9) : 0);
    _line2(tx, ty, hx, hy, 1, INK);
    if (bite) {
        _icon(s_ptr, hx - 4, hy, RED, up ? 3 : 2);
    } else {
        _r(hx - 2, 126, 5, 5, RED);         // float
    }
}

static void _space(float fn)                // an astronaut on a mouse cord
{
    int n = (int)fn;
    actor_t a = _new(1.35f);
    float x, y;

    for (int i = 0; i < 46; i++) {
        uint32_t r = _rnd(i);
        if ((n + i * 7) % 23 > 2) {
            _r((int)_loop((float)(r % S) - fn * (i % 3) * .25f, S), r / S % 190, i % 9 == 0 ? 2 : 1, i % 9 == 0 ? 2 : 1, INK);
        }
    }
    for (int j = 130; j < 192; j++) {       // the earth rises
        for (int i = 0; i < S; i++) {
            float ex = (i - 60) / 118.0f, ey = (j - 246) / 118.0f, d = ex * ex + ey * ey;
            if (d < 1) {
                float land = sinf((i + fn * .7f) * .06f) + sinf(j * .11f + 2) + sinf((i + fn * .7f + j) * .045f);
                int l = (int)((land > .5f ? 50 : 14) * (1.2f - .8f * d) + (d > .96f ? 30 : 0));
                if (face_bayer[j & 7][i & 7] < l) {
                    s_c[j * S + i] = INK;
                } else {
                    s_c[j * S + i] = BG;
                }
            }
        }
    }
    a.x = 126 + 14 * _wave(fn, 70);
    a.y = 132 + 10 * _wave(fn, 46);
    a.rot = fn * .045f - .6f;
    a.eye = _blink(n) ? EYE_SHUT : n > 40 && n < 58 ? EYE_ROUND : EYE_OPEN;
    a.mouth = n > 40 && n < 58 ? MOUTH_O : MOUTH_SMILE;
    // turn about the middle, not about the feet
    float cx = a.x, cy = 92 + 10 * _wave(fn, 46);
    a.x = cx - sinf(a.rot) * 29 * 1.35f;
    a.y = cy + cosf(a.rot) * 29 * 1.35f;
    _place(&a, 42, 56, &x, &y);
    _rope(x, y, 232, 40, 30 * _wave(fn, 40), 2, INK);
    _actor(&a, n);
    _ring(cx, cy, 55, 1, INK);              // helmet
    for (int i = 0; i < 9; i++) {
        float w = 3.6f + i * .09f;
        _r(cx + cosf(w) * 49, cy + sinf(w) * 49, 3, 3, INK);
    }
}

static void _rain(float fn)                 // umbrella, and everything again in the puddle
{
    int n = (int)fn;
    const int water = 140;
    actor_t a = _new(1.4f);
    float x, y;

    for (int i = 0; i < 40; i++) {
        uint32_t r = _rnd(i * 3 + 1);
        int py = (int)_loop(r / 256 % 200 + fn * (13 + i % 4), 160), px = (int)_loop((float)(r % S) - py * .25f, S);
        bool dry = px > 58 && px < 166 && py > 50;
        if (!dry && py < water) {
            _line2(px, py, px - 2, py + 7, 1, INK);
        }
    }
    a.x = 112;
    a.y = water;
    a.sy *= 1 + .015f * _wave(fn, 20);
    a.gy = -2;
    a.gx = (int)(3 * _wave(fn, 50));
    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.mouth = n / 22 % 3 == 1 ? MOUTH_O : MOUTH_SMILE;
    a.sx = a.sy = 1.15f;
    _actor(&a, n);
    x = 112;
    y = 44 + _wave(fn, 24);
    _r(x - 1, y, 3, 30, INK);
    for (int i = -52; i <= 52; i++) {
        int h = (int)(26 * sqrtf(1 - i * i / 2705.0f));
        int hem = (int)(4 * fabsf(sinf((i + 52) * .1208f)));
        _r(x + i, y + 26 - h, 1, MAX(1, h - hem), INK);
        if (abs(i) % 26 == 0 && i) {
            _r(x + i, y + 28 - h, 1, h - 2, BG);
        }
    }
    _r(x - 1, y - 5, 3, 6, RED);
    for (int j = 0; j < 48; j++) {          // mirror
        int src = water - 1 - j * 2, shift = (int)((1 + j * .09f) * _wave(j * 2.2f - fn * 2.5f, 17));
        if (src < 0) {
            break;
        }
        for (int i = 0; i < S; i++) {
            int u = i + shift;
            uint8_t c = u >= 0 && u < S ? s_c[src * S + u] : BG;
            s_c[(water + 2 + j) * S + i] = c != BG && face_bayer[j & 7][i & 7] < 40 - j / 2 ? c : BG;
        }
    }
    _r(0, water, S, 1, INK);
    for (int i = 0; i < 5; i++) {           // drops make rings
        float k = fmodf(fn + i * 3.1f, 15);
        uint32_t r = _rnd(i + (int)((fn + i * 3.1f) / 15) * 11);
        int rx = (int)(k * 2);
        _ring(20 + r % 190, water + 10 + r / 256 % 30, 0, 1, INK);
        for (int s = -1; s <= 1; s += 2) {
            _r(20 + r % 190 + s * rx - 2, water + 10 + r / 256 % 30, 5, 1, INK);
        }
    }
}

static void _droste(float fn)               // in its screen sits a Mac, in its screen ..
{
    const float r = .42f, fy = (32.5f - 59 * r) / (1 - r);
    int n = (int)fn, turn = (int)(fn / 26);
    float z = 2.2f * powf(1 / r, fn / 26 - turn), x = 115, y = 100;
    actor_t a = _new(1);

    a.eye = a.mouth = MOUTH_NONE;
    a.eye = EYE_NONE;
    a.blush = false;
    for (int k = 0; k < 6 && z > .1f; k++, z *= r) {
        bool last = z * r < .28f;
        if (last) {
            a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
            a.mouth = MOUTH_SMILE;
        }
        if (z < 12) {
            _paint(&a, n);
            _stamp(23, fy, x, y, z, z, 0);
        }
        if (last) {
            break;
        }
    }
}

static void _balloon(float fn)
{
    static const int8_t b[5][3] = {{-34, 14, 13}, {-14, 2, 15}, {10, 0, 16}, {31, 12, 13}, {-2, 22, 13}};
    int n = (int)fn;
    float rise = _ease(fn / 60), x, y, cx = 112 + 16 * _wave(fn, 55);
    actor_t a = _new(1);

    for (int i = 0; i < 16; i++) {          // the town gets smaller below
        int h = 14 + _rnd(i) % 34, w = 15, bx = i * 15 - 4, by = 150 + (int)(44 * rise);
        _dots(bx, by - h, w - 1, 192 - by + h, 20, INK);
        _r(bx, by - h, w - 1, 1, INK);
        for (int k = 0; k < 4; k++) {
            if (_rnd(i * 5 + k + n / 30) % 3) {
                _r(bx + 3 + k % 2 * 6, by - h + 5 + k / 2 * 7, 3, 3, INK);
            }
        }
    }
    _r(0, 192, S, 40, BG);
    for (int i = 0; i < 4; i++) {
        _cloud(_loop(i * 80 - fn * (.5f + i % 2 * .4f), 300) - 50, _loop(i * 57 + fn * 1.6f, 190) - 10, .6f + i % 3 * .25f, 22 + i % 2 * 14);
    }
    a.x = cx;
    a.y = 180 - 8 * rise;
    a.rot = .12f * _wave(fn - 5, 55);
    a.eye = _blink(n) ? EYE_SHUT : EYE_ROUND;
    a.gy = n / 30 % 2 ? 2 : -2;
    a.mouth = n / 30 % 2 ? MOUTH_O : MOUTH_SMILE;
    _place(&a, 23, 0, &x, &y);
    for (int i = 0; i < 5; i++) {
        float px = cx + b[i][0] + 2 * _wave(fn + i * 7, 19), py = 56 + b[i][1] - 6 * rise + 2 * _wave(fn + i * 5, 23);
        _line2(px, py + b[i][2], x, y, 1, INK);
        _disc(px, py, b[i][2] + 1, b[i][2] + 3, 64, BG);
        _disc(px, py, b[i][2], b[i][2] + 2, i == 2 ? 64 : 22 + i * 9, i == 2 ? RED : INK);
        if (i != 2) {
            _ring(px, py, b[i][2], 1, INK);
        }
        _r(px - 5, py - 7, 4, 4, INK);
    }
    _actor(&a, n);
}

static void _xray(float fn)                 // what really drives it: a smaller one in a wheel
{
    int n = (int)fn;
    const float wx = 78, wy = 134, wr = 34;
    float w = fn * .5f;
    actor_t a = _new(.62f);
    bool rest = n % 60 > 46;                // it needs a break, the picture fails

    _cham(28, 34, 172, 152, INK);
    _cham(31, 37, 166, 146, BG);
    _cham(48, 42, 134, 50, INK);            // picture tube
    _cham(50, 44, 130, 46, BG);
    if (!rest || n % 2) {
        int c = rest ? CELL_DIM : INK, ly = _blink(n) ? 5 : 16;
        _r(88, 52 + (16 - ly), 8, ly, c);
        _r(134, 52 + (16 - ly), 8, ly, c);
        for (int i = 0; i < 40; i++) {
            float k = (i - 20) / 20.0f;
            _r(95 + i, 82 - (int)(rest ? -5 * (k * k - 1) - 5 : 6 * k * k), 1, 3, c);
        }
        for (int y = 45; y < 89; y += 4) {
            _dots(50, y + n % 4, 130, 1, 10, INK);
        }
    }
    w = rest ? floorf(w) : w;
    _ring(wx, wy, wr, 2, INK);
    _ring(wx, wy, wr - 3, 1, INK);
    for (int i = 0; i < 12; i++) {
        float k = w + i * .5236f;
        _line2(wx + cosf(k) * (wr - 5), wy + sinf(k) * (wr - 5), wx + cosf(k) * wr, wy + sinf(k) * wr, 1, INK);
    }
    a.x = wx;
    a.y = wy + wr - 4 - (rest ? 0 : fabsf(_wave(fn, 4)));
    a.legs = true;
    a.step = rest ? 0 : fn * 2;
    a.rot = rest ? .3f : -.08f;
    a.gx = 2;
    a.eye = rest ? EYE_CROSS : EYE_OPEN;
    a.mouth = rest ? MOUTH_O : MOUTH_SMILE;
    _actor(&a, n);
    if (rest) {
        _r(wx + 26, wy - 8 + n % 6, 2, 3, INK);
        _r(wx - 26, wy - 4 + n % 5, 2, 3, INK);
    }
    static const uint8_t gear[3][3] = {{136, 118, 14}, {162, 134, 18}, {134, 152, 17}};
    for (int g = 0; g < 3; g++) {           // gears
        float gx = gear[g][0], gy = gear[g][1], gr = gear[g][2], s = (g == 1 ? -1 : 1) * w * 14 / gr;
        for (int i = 0; i < 8; i++) {
            float k = s + i * .7854f;
            _disc(gx + cosf(k) * gr, gy + sinf(k) * gr, 2.5f, 2.5f, 64, INK);
        }
        _ring(gx, gy, gr - 2, 2, INK);
        _disc(gx, gy, 3, 3, 64, INK);
        _line2(gx - cosf(s) * gr * .7f, gy - sinf(s) * gr * .7f, gx + cosf(s) * gr * .7f, gy + sinf(s) * gr * .7f, 1, INK);
    }
    for (int i = 0; i < 16; i++) {          // belt
        float k = fmodf(i / 16.0f + w * .06f, 1);
        _r(wx + 2 + (134 - wx) * k, wy - wr + 1 + (102 - wy + wr) * k, 3, 1, INK);
        _r(wx + 2 + (134 - wx) * (1 - k), wy + wr + (170 - wy - wr) * (1 - k), 3, 1, INK);
    }
}

static void _print(float fn)                // endless paper out of the disk slot
{
    int n = (int)fn, len = (int)(fn * 3.2f);
    actor_t a = _new(1.7f);
    float x, y;

    a.x = 104;
    a.y = 142 + n % 2;
    a.x += n / 3 % 2;
    a.eye = _blink(n) ? EYE_SHUT : n > 55 ? EYE_WIDE : EYE_OPEN;
    a.gx = 2;
    a.gy = 3;
    a.mouth = n > 55 ? MOUTH_WAVY : MOUTH_FLAT;
    _actor(&a, n);
    _place(&a, 26, 41, &x, &y);
    x = 111;
    y = 111;
    int fall = MIN(len, 72);
    for (int j = 0; j < fall; j++) {        // down
        int w = 24, px = x + (int)(3 * sinf(j * .09f + fn * .15f) * j / 72), row = len - j;
        _r(px, y + j, w, 1, INK);
        if (row % 7 < 2 && row % 49 < 28) {
            _r(px + 4, y + j, 6 + _rnd(row / 7) % 11, 1, BG);
        } else if (row % 49 >= 32 && row % 49 < 44) {   // little hearts in between
            const char *m = s_heart[MIN(5, (43 - row % 49) / 2)];
            for (int i = 0; i < 7; i++) {
                if (m[i] == '#') {
                    _r(px + 5 + i * 2, y + j, 2, 1, RED);
                }
            }
        }
    }
    int pile = MAX(0, len - 72);            // and folds up on the floor
    for (int k = 0; k < pile / 14 + 1 && pile; k++) {
        int yy = 186 - k * 4, w = k == pile / 14 ? pile % 14 * 7 : 98, s = k % 2;
        if (yy < 112) {
            break;
        }
        _r(s ? 172 - w : 74, yy, w, 3, INK);
        _r(s ? 172 - w : 74, yy + 3, w, 1, BG);
        _r(s ? 74 : 170, yy - 2, 2, 5, INK);
    }
    _r(20, 190, 190, 1, INK);
}

static void _cascade(float fn)              // the game is won
{
    static const int8_t vx[6] = {-5, 4, -3, 6, -7, 5};
    int n = (int)fn, stamps = 0;
    actor_t a = _new(.62f);

    a.eye = EYE_ARCH;
    a.mouth = MOUTH_BIG;
    a.blush = false;
    a.halo = true;
    for (int i = 0; i < 7; i++) {           // the baize table
        _cham(8 + i * 31, 36, 27, 36, INK);
        _cham(9 + i * 31, 37, 25, 34, BG);
        _dots(11 + i * 31, 39, 21, 30, 16, INK);
    }
    _paint(&a, n);
    for (int k = 0; k < 6; k++) {
        float t0 = k * 13, x = 22 + (k * 2 + 1) % 7 * 31, y = 72, v = 0;
        int steps = (int)((fn - t0) * 2);
        for (int i = 0; i < steps && x > -20 && x < 250 && stamps < 600; i++, stamps++) {
            if (i % 3 == 0 || i == steps - 1) {
                _stamp(23, 59, x, y, .62f, .62f, 0);
            }
            x += vx[k] * .5f;
            v += .9f;
            y += v * .5f * 1.4f;
            if (y > 190) {
                y = 190;
                v *= -.82f;
            }
        }
    }
}

static void _ufo(float fn)
{
    int n = (int)fn;
    bool away = fn > 40 && fn < 54;
    float in = _ease(fn / 12), ux = fn < 12 ? -50 + 162 * in : fn < 40 ? 112 : fn < 54 ? 112 + 200 * _ease((fn - 40) / 5) - 200 * _ease((fn - 49) / 5) : fn < 70 ? 112 : 112 - 200 * _ease((fn - 70) / 8);
    float uy = 58 + 3 * _wave(fn, 11), up = fn < 40 ? _ease((fn - 16) / 20) : 1 - _ease((fn - 55) / 12);
    actor_t a = _new(1.25f);
    bool beam = (fn > 13 && fn < 40) || (fn > 54 && fn < 69);

    for (int i = 0; i < 30; i++) {
        uint32_t r = _rnd(i + 9);
        if ((n + i * 5) % 19 > 1) {
            _r(r % S, 34 + r / 256 % 110, 1, 1, INK);
        }
    }
    for (int i = 0; i < S; i++) {
        _r(i, 178 + (int)(2 * sinf(i * .08f)), 1, 1, INK);
        _dots(i, 180 + (int)(2 * sinf(i * .08f)), 1, 10, 14, INK);
    }
    if (beam) {
        for (int j = 0; j < 112; j++) {
            int w = 14 + j / 2;
            _dots(ux - w, 68 + j, 2 * w, 1, 14 + ((j - n * 6) & 15) / 2, INK);
        }
    }
    _keyboard(72, 172, n, 0);
    if (!away) {
        float k = 1 - .75f * up;
        a.x = 112 + 3 * _wave(fn, 5) * (up > 0 && up < 1);
        a.y = 172 - 98 * up;
        a.sx *= k;
        a.sy *= k;
        a.rot = up > 0 && up < 1 ? up * 6.2832f : 0;
        a.eye = up > 0 && up < 1 ? EYE_WIDE : fn > 54 ? EYE_ROUND : _blink(n) ? EYE_SHUT : EYE_OPEN;
        a.mouth = up > 0 && up < 1 ? MOUTH_O : fn > 68 ? MOUTH_CAT : MOUTH_SMILE;
        a.gy = fn < 16 ? -3 : 0;
        a.blush = fn > 54;
        if (up < 1) {
            _actor(&a, n);
            if (fn > 54) {                  // it brought something back: antennae
                for (int s = -1; s <= 1; s += 2) {
                    float x, y, x1, y1;
                    _place(&a, 23 + s * 9, 0, &x, &y);
                    _place(&a, 23 + s * 15, -13, &x1, &y1);
                    _line2(x, y, x1, y1, 2, INK);
                    _disc(x1 + 1, y1, 3, 3, 64, n % 4 < 2 ? RED : INK);
                }
            }
        }
    }
    _disc(ux, uy - 9, 20, 17, 64, INK);     // the saucer in front
    _disc(ux, uy - 9, 18, 15, 64, BG);
    _disc(ux + 2, uy - 6, 7, 8, 64, INK);   // its pilot is a pointer's thumb: big eyes
    _r(ux - 2, uy - 9, 3, 4, BG);
    _r(ux + 4, uy - 9, 3, 4, BG);
    _disc(ux, uy + 3, 46, 10, 64, INK);
    for (int i = 0; i < 6; i++) {
        _r(ux - 35 + i * 13, uy + 2, 5, 4, (n + i) % 3 ? BG : RED);
    }
}

static void _piano(float fn)
{
    int n = (int)fn, hit = _rnd(n / 3) % 14;
    actor_t a = _new(1.7f);

    a.y = 146 - 4 * fabsf(_wave(fn, 6));
    a.rot = .12f * _wave(fn, 12);
    a.shades = true;
    a.eye = EYE_NONE;
    a.mouth = n / 12 % 2 ? MOUTH_SMIRK : MOUTH_O;
    a.blush = false;
    for (int s = -1; s <= 1; s += 2) {      // spot lights
        for (int j = 34; j < 150; j++) {
            int c = 112 + s * 80 - (int)(s * (j - 34) * (.55f + .2f * _wave(fn + s * 5, 25)));
            _dots(c - (j - 30) / 7, j, (j - 30) / 3, 1, 10, INK);
        }
    }
    _actor(&a, n);
    _cham(8, 146, 214, 44, INK);
    for (int i = 0; i < 14; i++) {
        bool d = i == hit || i == (hit + 5) % 14;
        _r(11 + i * 15, 149, 14, d ? 38 : 36, INK);
        _r(24 + i * 15, 149, 1, 38, BG);
        if (d) {
            _dots(11 + i * 15, 172, 13, 16, 26, BG);
        }
        if (i % 7 != 2 && i % 7 != 6) {
            _r(20 + i * 15, 147, 9, 23, BG);
        }
    }
    for (int i = 0; i < 7; i++) {
        int at = (n / 3 - i) * 3;
        float k = fn - at;
        if (at >= 0) {
            int from = _rnd(at / 3) % 14;
            _icon(s_note, 12 + from * 15 + 5 * _wave(k, 9), 140 - k * 5, i % 4 == 1 ? RED : INK, 2);
        }
    }
}

static void _globe(float fn)                // a snow globe on somebody's desk
{
    int n = (int)fn;
    const float cx = 115 + (fn < 16 ? 7 * _wave(fn, 4) * (1 - fn / 16) : 0), cy = 108, r = 74;
    actor_t a = _new(.95f);

    for (int j = 0; j < 40; j++) {          // snow on the ground, a fir on each side
        float y = cy + 34 + j, d = (y - cy) / r;
        if (d < 1) {
            int w = (int)(r * sqrtf(1 - d * d));
            _r(cx - w, y, 2 * w, 1, INK);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        for (int j = 0; j < 40; j++) {
            int w = 1 + (j % 14) + j / 14 * 3;
            _dots(cx + s * 46 - w, cy + j - 4, 2 * w, 1, 44, INK);
        }
    }
    a.x = cx;
    a.y = cy + 38;
    a.eye = fn < 16 ? EYE_SPIRAL : _blink(n) ? EYE_SHUT : EYE_OPEN;
    a.gx = fn < 16 ? n / 2 % 4 : (int)(2.5f * _wave(fn, 30));
    a.gy = fn < 16 ? 0 : -2;
    a.mouth = fn < 16 ? MOUTH_WAVY : n / 25 % 2 ? MOUTH_O : MOUTH_SMILE;
    _disc(cx, cy + 5, 26, 34, 64, BG);
    _actor(&a, n);
    _r(cx - 24, cy + 38, 48, 4, INK);
    for (int i = 0; i < 90; i++) {
        uint32_t q = _rnd(i * 5);
        float sp = fn < 16 ? 5 : 1.1f + i % 3 * .4f;
        float x = cx - r + _loop(q % 148 + 9 * _wave(fn + i * 3, 25 + i % 9) + (fn < 16 ? fn * 6 : 0), 148);
        float y = cy - r + _loop(q / 512 % 130 + fn * sp, 116);
        float d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
        if (d < (r - 5) * (r - 5)) {
            _r(x, y, i % 4 ? 2 : 3, i % 4 ? 2 : 3, INK);
        }
    }
    _ring(cx, cy, r, 2, INK);
    for (int i = 0; i < 12; i++) {
        float w = 3.5f + i * .07f;
        _r(cx + cosf(w) * (r - 9), cy + sinf(w) * (r - 9), 3, 3, INK);
    }
    _cham(cx - 58, 166, 116, 24, INK);
    _r(cx - 54, 172, 108, 2, BG);
    _icon(s_logo2, cx - 7, 176, RED, 2);
}

static void _surf(float fn)                 // the keyboard is a surfboard
{
    int n = (int)fn;
    float ax = 104 + 12 * _wave(fn, 44);
    actor_t a = _new(1.15f);

    _disc(176, 62, 20, 20, 64, INK);        // sun, cut into stripes
    for (int i = 0; i < 5; i++) {
        _r(150, 62 + i * 5, 54, 1 + i / 2, BG);
    }
#define SEA(x) (138 + 17 * sinf(((x) + fn * 6) * .031f) + 5 * sinf(((x) + fn * 9) * .083f))
    for (int i = 0; i < S; i++) {
        int back = (int)(118 + 6 * sinf((i + fn * 2.5f) * .05f)), h = (int)SEA(i);
        _dots(i, back, 1, 192 - back, 10, INK);
        _r(i, h, 1, 192 - h, BG);
        _r(i, h, 1, 3, INK);
        for (int j = h + 6; j < 192; j++) {
            float band = sinf((j - h) * .32f + (i + fn * 6) * .02f);
            if (face_bayer[j & 7][i & 7] < (int)(20 + 16 * band)) {
                s_c[j * S + i] = INK;
            }
        }
    }
    float y0 = SEA(ax - 26), y1 = SEA(ax + 26), rot = atan2f(y1 - y0, 52), y = (y0 + y1) / 2;
    float c = cosf(rot), s = sinf(rot);
    for (int i = -44; i <= 44; i++) {       // board with keys
        for (int j = -7; j < 1; j++) {
            bool key = j > -6 && j < -1 && (i + 44) % 8 > 1 && j != -4 && abs(i) < 38;
            if (abs(i) < 43 || (j > -6 && j < 0)) {
                _r(ax + i * c - j * s, y + i * s + j * c, 2, 1, key ? BG : INK);
            }
        }
    }
#undef SEA
    a.x = ax + 7 * s;
    a.y = y - 7 * c;
    a.legs = true;
    a.step = 2;
    a.rot = rot * .8f + .05f * _wave(fn, 9);
    a.eye = _blink(n) ? EYE_SHUT : EYE_ARCH;
    a.mouth = rot > .1f ? MOUTH_BIG : MOUTH_CAT;
    _actor(&a, n);
    for (int i = 0; i < 16; i++) {          // spray
        float k = fmodf(fn * 1.3f + i * .9f, 11);
        _r(ax - 46 - k * (3 + i % 4), y - 4 - k * (3 + i % 5 * .8f) + k * k * .55f, 2, 2, INK);
    }
}

static void _parade(float fn)               // all in step, except one
{
    int n = (int)fn, odd = 6;
    for (int r = 0; r < 3; r++) {
        for (int i = 0; i < 4; i++) {
            int id = r * 4 + i;
            float t = fn + (id == odd ? 6 : 0) + (n / 40 % 2 ? (i + r) * 1.2f : 0), h = fabsf(_wave(t, 12));
            actor_t a = _new(.7f);
            a.x = 31 + i * 56;
            a.y = 89 + r * 51 - h * 6;
            a.rot = (id == odd ? -.2f : .2f) * _wave(t, 24);
            _squash(&a, h < .3f ? .14f * (1 - h * 3) : 0);
            a.eye = id == odd ? (n % 40 > 28 ? EYE_WIDE : EYE_OPEN) : EYE_ARCH;
            a.mouth = id == odd ? MOUTH_O : n / 12 % 2 ? MOUTH_BIG : MOUTH_CAT;
            a.legs = true;
            a.step = t * .67f;
            a.blush = false;
            _actor(&a, n + id);
        }
    }
}

#include "mac_sea.inc"
#include "mac_muyu.inc"

// ---- interface ----

#include "big_face.inc"

static const char *const s_names[] = {
#define X(id, name) name,
    MAC_SCENES(X)
#undef X
};

const char *mac_name(int id)
{
    return id >= MAC_FIRST && id < MAC_COUNT ? s_names[id - MAC_FIRST] : face_name(id);
}

int mac_by_name(const char *name)
{
    for (int i = MAC_FIRST; i < MAC_COUNT; i++) {
        if (strcmp(name, s_names[i - MAC_FIRST]) == 0) {
            return i;
        }
    }
    return face_by_name(name);
}

mac_part_e mac_part(float x, float y)
{
    x = (x - MAC_X) / 2;
    y = (y - MAC_Y) / 2;
    if (y > 60 && y < 75) {
        return x > -8 && x < 41 ? MAC_PART_KEYS : x >= 41 && x < 58 ? MAC_PART_MOUSE : MAC_PART_NONE;
    }
    if (x < 0 || x > 46 || y < 0 || y > 59) {
        return MAC_PART_NONE;
    }
    if (y < 35) {
        return MAC_PART_SCREEN;
    }
    return y > 46 ? MAC_PART_CASE : x > 21 ? MAC_PART_SLOT : x < 15 ? MAC_PART_LOGO : MAC_PART_CASE;
}

void mac_draw(int id, float fn, const mac_in_t *in, uint8_t *cells)
{
    static const char *const scene_text[] = {
        "遛鼠标，它走得比我快", "嘘，有东西在咬钩", "地球看起来好小", "雨天，倒影也在看我", "我的屏幕里有一个我",
        "去高一点的地方看看", "请勿拆机，里面有人在跑", "停不下来了", "又赢了一局", "他们说只借用一会儿",
        "这首送给你", "谁在摇我的世界", "今天浪不错", "有一个人跳错了",
    };
    const char *caption = NULL;
    uint8_t color = INK;

    s_c = cells;
    s_dx = in->dx;
    s_dy = in->dy;
    memset(cells, BG, S * S);
    if (id >= MAC_FIRST && id <= MAC_SCENE_LAST) {
        static void (*const scene[])(float) = {_walk, _fishing, _space, _rain, _droste, _balloon, _xray, _print, _cascade,
                                               _ufo, _piano, _globe, _surf, _parade};
        mac_in_t bare = *in;
        s_dx = s_dy = 0;
        scene[id - MAC_FIRST](fn);
        _r(0, 192, S, S - 192, BG);
        _r(0, 0, S, 34, BG);
        bare.caption = NULL;
        _status((int)fn, FACE_IDLE, &bare);
        _center(scene_text[id - MAC_FIRST], CAPTION_Y, CELL_DIM);
    } else if (id == MAC_CHARGE) {
        s_dx = s_dy = 0;                    // everything in it moves anyway
        _charge(fn, in);
    } else if (id == MAC_MUYU) {
        _muyu(fn, in);
        return;                             // the strike shows itself
    } else {
        _status((int)fn, id, in);
        switch (id) {
            case FACE_BOOT:     _boot(fn); caption = "欢迎回来"; break;
            case FACE_LISTEN:   _listen(fn, in); caption = "我在听，你说"; break;
            case FACE_THINK:    _think(fn); break;
            case FACE_TALK:     _talk(fn, in); break;
            case FACE_HAPPY:    _happy(fn); caption = "嘿嘿"; break;
            case FACE_SLEEP:    _asleep(fn); caption = "晚安"; break;
            case FACE_OFF:      _off(fn); caption = "网络断开了，正在重连"; color = RED; break;
            case MAC_SETUP:     _setup(fn, in); return;
            case MAC_ACTIVE:    _active(fn, in); return;
            case MAC_JOIN:      _join(fn); caption = "收到，正在连接 Wi-Fi"; break;
            case MAC_LOW:       _battery(fn, false); caption = "电量低，请充电"; color = RED; break;
            case MAC_EMPTY:     _battery(fn, true); caption = "没电了，充电后再见"; color = RED; break;
            case MAC_OFFER:
            case MAC_UPDATE:    _update(id, fn, in); return;
            case MAC_UPDATED:   _update(id, fn, in); caption = "升级好了"; break;
            case MAC_UPFAIL:    _update(id, fn, in); caption = "请稍后再试"; color = RED; break;
            case MAC_TYPE:
            case MAC_MOUSE:     _touch_act(id, fn); caption = id == MAC_TYPE ? "哒哒哒哒" : "别抓它，它怕痒"; break;
            case FACE_IDLE:     _idle(fn, in); caption = "按一下按键，开始聊天"; break;
            default: {
                static const char *const t[] = {"懂的都懂", "最喜欢你了", "哈哈哈哈，笑到散架", "什么！", "不要一直看我啦", "请叫我大人物",
                                                "心里下雨了", "眼泪要从软驱流出来了", "哼，机箱要冒烟了", "别晃啦，头好晕",
                                                "再摸一会儿", "这张软盘是草莓味的", "哎哟", "哎哟"};
                _emotion(id, fn, in);
                if (id >= FACE_WINK && id <= FACE_OUCH_R) {
                    caption = t[id - FACE_WINK];
                }
                break;
            }
        }
        caption = in->caption ? in->caption : caption;
        if (caption && id != FACE_TALK) {
            _center(caption, CAPTION_Y, color);
        }
    }
    if (in->burst >= 0 && in->burst < 1) {  // sparks where the finger was
        for (int i = 0; i < 8; i++) {
            float w = i * .7854f + .4f, r = 6 + 26 * sqrtf(in->burst), l = 9 * (1 - in->burst);
            _line2(in->bx + cosf(w) * r, in->by + sinf(w) * r, in->bx + cosf(w) * (r + l), in->by + sinf(w) * (r + l), 2, i % 4 ? INK : RED);
        }
    }
}
