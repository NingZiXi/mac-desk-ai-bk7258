// See face_draw.h. Names and numbers follow the reference code in ui-design/pix.src.html (bigFace, DREAM).
#include <math.h>
#include <string.h>
#include "face_draw.h"

#define S       FACE_S
#define PI_F    3.14159265f
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

const uint8_t face_bayer[8][8] = {
    { 0, 32,  8, 40,  2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44,  4, 36, 14, 46,  6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    { 3, 35, 11, 43,  1, 33,  9, 41}, {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47,  7, 39, 13, 45,  5, 37}, {63, 31, 55, 23, 61, 29, 53, 21},
};

static const char *const s_name[FACE_COUNT] = {
    "none",
#define X(id, name) name,
    FACE_LIST(X)
#undef X
};

static uint8_t *s_g;                // dreams: brightness of every cell, 0..64
static uint8_t *s_c;                // faces: the cells being drawn
static const face_in_t *s_in;

// ---- maths: good to about 0.001, much faster than the library ----

static inline int _floor(float v)
{
    int i = (int)v;
    return i - (v < i);
}

static inline int _round(float v)
{
    return _floor(v + .5f);
}

static inline float _sin(float x)
{
    x *= 1 / (2 * PI_F);
    x -= _round(x);
    float y = 8 * x - 16 * x * fabsf(x);
    return .225f * (y * fabsf(y) - y) + y;
}

static inline float _cos(float x)
{
    return _sin(x + PI_F / 2);
}

static inline float _atan2(float y, float x)
{
    float ax = fabsf(x), ay = fabsf(y), hi = MAX(ax, ay);
    if (hi == 0) {
        return 0;
    }
    float a = MIN(ax, ay) / hi, s = a * a;
    float r = ((-.0464964749f * s + .15931422f) * s - .327622764f) * s * a + a;
    r = ay > ax ? PI_F / 2 - r : r;
    r = x < 0 ? PI_F - r : r;
    return y < 0 ? -r : r;
}

static inline float _mod(float a, float m)      // always 0..m
{
    return a - m * _floor(a / m);
}

static inline float _hyp(float a, float b)
{
    return sqrtf(a * a + b * b);
}

static inline float _clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static inline float _smooth(float v)
{
    v = _clampf(v, 0, 1);
    return v * v * (3 - 2 * v);
}

static inline float _hash(int32_t a, int32_t b)
{
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)(h ^ (h >> 16)) * (1 / 4294967296.0f);
}

static inline uint8_t _level(float v)
{
    return v <= 0 ? 0 : v >= 1 ? 64 : (uint8_t)(v * 64 + .5f);
}

// ---- drawing for dreams ----

static inline void _put(float fx, float fy, uint8_t v)
{
    int x = _round(fx), y = _round(fy);
    if ((unsigned)x < S && (unsigned)y < S) {
        s_g[y * S + x] = v;
    }
}

static void _rect(float x, float y, float w, float h, uint8_t v)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            _put(x + i, y + j, v);
        }
    }
}

static void _oval(float x, float y, float a, float b, uint8_t v)
{
    int ca = (int)ceilf(a), cb = (int)ceilf(b);
    if (a <= 0 || b <= 0) {
        return;
    }
    for (int j = -cb; j <= b; j++) {
        for (int i = -ca; i <= a; i++) {
            if (i * i / (a * a) + j * j / (b * b) <= 1) {
                _put(x + i, y + j, v);
            }
        }
    }
}

// 1 = ink, 0 = highlight, -1 = outside; a, b relative to the eye centre
static inline int _eye_at(float a, float b, float w, float h)
{
    float p = fabsf(a), q = fabsf(b);
    if (p >= w || q >= h || p + q >= w + h - 3) {
        return -1;
    }
    return !(h > 7 && a > 1 && a < 4.5f && b > -h * .62f && b < -h * .2f);
}

static inline bool _mouth_at(float u, float v)
{
    float x = fabsf(u - 57);
    return x < 19 && fabsf(v - 78 + (x > 12 ? (x - 12) * .85f : 0)) < 1.7f;
}

static bool _face_eye(float u, float v, float dx, float h)
{
    int r = _eye_at(u - 33 - dx, v - 46, 6.6f, h);
    if (r < 0) {
        r = _eye_at(u - 82 - dx, v - 46, 6.6f, h);
    }
    return r < 0 ? _mouth_at(u, v) : r;
}

static inline bool _face_at(float u, float v)
{
    if (v < 36 || v > 80 || u < 26 || u > 89) {     // nothing of the face there
        return false;
    }
    return _face_eye(u, v, 0, 10);
}

static void _draw_eye(float x, float y, float w, float h)
{
    for (int j = -(int)ceilf(h); j <= h; j++) {
        for (int i = -(int)ceilf(w); i <= w; i++) {
            int r = _eye_at(i, j, w, h);
            if (r >= 0) {
                _put(x + i, y + j, r ? 64 : 0);
            }
        }
    }
}

static void _draw_smile(void)
{
    for (int y = 60; y < 84; y++) {
        for (int x = 36; x < 80; x++) {
            if (_mouth_at(x, y)) {
                s_g[y * S + x] = 64;
            }
        }
    }
}

static void _digit(int d, int x, int y, int k, uint8_t v)
{
    static const uint16_t font[10] = {      // 3 x 5 cells, top left first
        075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
    };
    for (int i = 0; i < 15; i++) {
        if (font[d] >> (14 - i) & 1) {
            _rect(x + i % 3 * k, y + i / 3 * k, k, k, v);
        }
    }
}

// ---- planet: the face printed on a turning sphere, with precomputed geometry ----

#define PL_CX       57
#define PL_CY       58
#define PL_R        34
#define TEX_K       42.0f               // texture cells per radian of longitude
#define TEX_W       264                 // 2 * pi * TEX_K
#define TEX_H       146
#define TEX_V0      72                  // texture row of latitude 0
#define NO_SPHERE   0xFFFF

typedef struct {
    uint8_t shade[S * S];               // brightness of the sphere, 0..64
    uint8_t back[S * S];                // ring behind the sphere, brightness + 1, 0 = none
    uint8_t front[S * S];               // ring in front of it
    uint16_t u[S * S];                  // texture column, NO_SPHERE outside
    uint8_t v[S * S];
    uint8_t tex[TEX_H][TEX_W];          // 0 plain, 1 face, 2 crater
} planet_t;

static planet_t *s_pl;

static uint8_t _ring(int x, int y, bool front)
{
    const float ct = cosf(.32f), st = sinf(.32f);
    float a = (x - PL_CX) * ct + (y - PL_CY) * st;
    float b = -(x - PL_CX) * st + (y - PL_CY) * ct;
    if (front != (b > 0)) {
        return 0;
    }
    float d = sqrtf(a * a + b * b * 4.6f * 4.6f);
    if (d <= 43 || d >= 56 || (d > 49 && d < 50.5f)) {
        return 0;
    }
    return _level(.55f + .45f * sinf(d * 1.1f)) + 1;
}

static void _planet_init(void)
{
    for (int v = 0; v < TEX_H; v++) {
        float lat = (v - TEX_V0) / 46.0f;
        for (int u = 0; u < TEX_W; u++) {
            float lon = (u - TEX_W / 2) / TEX_K;
            uint8_t t = 0;
            if (_face_at(57 + u - TEX_W / 2, 70 + v - TEX_V0)) {
                t = 1;
            } else if (fabsf(lon) > 1.5f && sinf(lon * 9 + lat * 4) + sinf(lat * 11 - lon * 3) > 1) {
                t = 2;
            }
            s_pl->tex[v][u] = t;
        }
    }
    for (int y = 0, i = 0; y < S; y++) {
        for (int x = 0; x < S; x++, i++) {
            float X = (x - PL_CX) / (float)PL_R, Y = (y - PL_CY) / (float)PL_R, q = X * X + Y * Y;
            s_pl->back[i] = _ring(x, y, false);
            s_pl->front[i] = _ring(x, y, true);
            s_pl->u[i] = NO_SPHERE;
            if (q < 1) {
                float Z = sqrtf(1 - q);
                int v = _round(asinf(Y) * 46) + TEX_V0;
                s_pl->shade[i] = _level(.1f + 1.05f * (X * -.3f + Y * -.3f + Z * .9f));
                s_pl->u[i] = _round(atan2f(X, Z) * TEX_K) + TEX_W / 2;
                s_pl->v[i] = v < 0 ? 0 : v >= TEX_H ? TEX_H - 1 : v;
            }
        }
    }
}

static void _stars(float n)
{
    for (int i = 0; i < 26; i++) {
        float x = _hash(i, 1) * S, y = _hash(i, 2) * S;
        if ((int)(n * .5f + i * 3) % 19 < 16) {
            _put(x, y, 64);
        }
        if (i % 7 == 0 && (int)(n * .5f + i) % 19 > 9) {
            _put(x - 1, y, 51);
            _put(x + 1, y, 51);
            _put(x, y - 1, 51);
            _put(x, y + 1, 51);
        }
    }
}

static void _planet(float n)
{
    float rot = s_in->gaze ? s_in->gx * 1.1f
                           : _smooth((_mod(n, 82) - 34) / 34) * 2 * PI_F + _sin(n * .09f) * .35f;
    int du = _round(rot * TEX_K) % TEX_W;

    memset(s_g, 0, S * S);
    _stars(n);
    for (int i = 0; i < S * S; i++) {
        if (s_pl->front[i]) {
            s_g[i] = s_pl->front[i] - 1;
        } else if (s_pl->u[i] != NO_SPHERE) {
            int u = s_pl->u[i] - du;
            u += u < 0 ? TEX_W : 0;
            u -= u >= TEX_W ? TEX_W : 0;
            uint8_t t = s_pl->tex[s_pl->v[i]][u];
            s_g[i] = t == 1 ? 0 : t == 2 ? s_pl->shade[i] * 29 / 64 : s_pl->shade[i];
        } else if (s_pl->back[i]) {
            s_g[i] = s_pl->back[i] - 1;
        }
    }
    float a = n * .07f, mx = PL_CX + _cos(a) * 52, my = PL_CY - 18 + _sin(a) * 14;
    if (_sin(a) > 0 || _hyp(mx - PL_CX, my - PL_CY) > PL_R + 5) {
        for (int j = -5; j <= 5; j++) {
            for (int i = -5; i <= 5; i++) {
                if (i * i + j * j < 26) {
                    _put(mx + i, my + j, _level(.75f - (i + j) * .09f));
                }
            }
        }
    }
}

// ---- fall: in the highlight of its eye is the same face, without end ----

static bool _fall_at(float x, float y)
{
    const float k = 115 / 14.0f;
    for (int d = 3; ; d--) {
        bool in_l = false, in_r = false;
        float q = fabsf(y - 46);
        if (q < 26) {
            float p = fabsf(x - 27);
            in_l = p < 15 && p + q < 35;
            p = fabsf(x - 88);
            in_r = p < 15 && p + q < 35;
        }
        if (in_l) {
            return !(x >= 26 && x < 38 && y >= 30 && y < 44);
        }
        if (!in_r) {
            return _mouth_at(57 + (x - 57) * .8f, 78 + (y - 90) * .8f);
        }
        if (d == 0 || x < 86 || x >= 100 || y < 30 || y >= 44) {
            return true;
        }
        x = (x - 86) * k;
        y = (y - 30) * k;
    }
}

static void _fall(float n)
{
    const float k = 115 / 14.0f, fx = 86 * k / (k - 1), fy = 30 * k / (k - 1);
    float iz = powf(k, -_mod(n, 46) / 46);
    for (int y = 0, i = 0; y < S; y++) {
        for (int x = 0; x < S; x++, i++) {
            s_g[i] = _fall_at(fx + (x - fx) * iz, fy + (y - fy) * iz) ? 64 : 0;
        }
    }
}

// ---- giant: one eye fills the screen, the face is mirrored in its pupil ----

static void _giant(float n)
{
    int c = (int)(n / 16);
    float px = s_in->gaze ? s_in->gx * 20 : (_hash(c, 5) - .5f) * 42;
    float py = s_in->gaze ? s_in->gy * 14 : (_hash(c, 6) - .5f) * 22;
    float b = _mod(n, 70), op = b < 3 ? 1 - b / 3 : b < 6 ? (b - 3) / 3 : 1;
    float ix = 57 + px, iy = 57 + py;

    for (int x = 0; x < S; x++) {
        float u = (x - 57) / 62.0f, lid = MAX(0, 1 - u * u) * 44 * op, t = 57 - lid, m = 57 + lid * .86f;
        float edge = 1 - .55f * powf(fabsf(u), 2.2f), dx = x - ix;
        for (int y = 0; y < S; y++) {
            float v, dy = y - iy, r2 = dx * dx + dy * dy;
            if (y < t || y > m) {
                float d = y < t ? t - y : y - m;
                v = d < 3 ? 1 : d > 9 && d < 11 && y < t ? .7f : 0;
            } else if (r2 < 13 * 13) {
                v = _face_at(57 + dx * 5.2f, 57 + dy * 5.2f);
            } else if ((dx - 13) * (dx - 13) + (dy + 14) * (dy + 14) < 25) {
                v = 1;
            } else if (r2 < 31 * 31) {
                float r = sqrtf(r2);
                v = r > 29 ? 0 : .22f + .5f * ((r - 13) / 18) * (.6f + .4f * _sin(_atan2(dy, dx) * 22 + _sin(r * .5f)));
            } else if (fabsf(u) > .62f && fabsf(_sin(x * .35f + _sin(y * .4f) * 1.8f + y * .5f)) < .12f) {
                v = .3f;
            } else {
                v = edge - MAX(0, 1 - (y - t) / 11) * .55f;
            }
            s_g[y * S + x] = _level(v);
        }
    }
}

// ---- hole: a black hole pulls the face in and gives it back ----

static void _hole(float n)
{
    float p = _mod(n, 120) / 120;
    float k = p < .15f ? 0 : p < .6f ? _smooth((p - .15f) / .45f) : p < .8f ? 1 : 1 - _smooth((p - .8f) / .2f);
    float cx = 57 + (s_in->gaze ? s_in->gx * 25 : 0), cy = 57 + (s_in->gaze ? s_in->gy * 20 : 0), h = 13 * k;

    for (int y = 0, i = 0; y < S; y++) {
        for (int x = 0; x < S; x++, i++) {
            float X = x - cx, Y = y - cy, r = _hyp(X, Y);
            if (r < h) {
                s_g[i] = 0;
                continue;
            }
            if (k > .05f && r < h + 1.6f) {
                s_g[i] = 64;
                continue;
            }
            float e = _hyp(X, Y * 3.4f);
            if (k > .2f && e > 20 * k && e < 52 * k) {
                float a = _atan2(Y * 3.4f, X);
                s_g[i] = _level((1 - (e - 20 * k) / (32 * k)) * (.75f + .35f * _sin(a * 3 - n * .35f + e * .12f)) + .08f);
                continue;
            }
            // turn (X, Y) by the swirl angle and scale it, no need for its own angle
            float w = k * k * 70 / (r + 9), s = 1 + k * 2.2f * (30 / (r + 20)), cw = _cos(w), sw = _sin(w);
            float u = cx + (X * cw - Y * sw) * s, v = cy + (X * sw + Y * cw) * s;
            bool on = _face_at(u - (cx - 57) * (1 - k), v - (cy - 57) * (1 - k)) ||
                      (k > .1f && _hash((int)u, (int)v) > .994f);
            s_g[i] = on ? 64 : 0;
        }
    }
}

// ---- train: the night city passes a window that mirrors the face ----

static void _train(float n)
{
    float m = n * 1.1f, fx = _sin(n * .9f) * .6f, fh = _mod(n, 40) < 2 ? 1.5f : 10;
    int fy = 4 + _round(_sin(n * 1.3f) * .6f);

    for (int x = 0; x < S; x++) {
        float far_h = 24 + _hash(_floor((x + m * .6f) / 13), 3) * 22;
        int ci = _floor((x + m * 2) / 17);
        float ch = 8 + _hash(ci, 7) * 34, cl = x + m * 2 - ci * 17, cx = cl - 3 * _floor(cl / 3);
        int ca = (int)(cl / 3);
        bool dash = _floor((x + m * 7) / 14) % 2, pole = _mod(x + m * 9, 190) < 4;
        for (int y = 0; y < S; y++) {
            float v = 0;
            if ((x - 88) * (x - 88) + (y - 22) * (y - 22) < 64) {
                v = .95f;
            }
            if ((x - 84) * (x - 84) + (y - 20) * (y - 20) < 49) {
                v = 0;
            }
            if (y > 92 - far_h) {
                v = .16f;
            }
            if (y > 94 - ch && cl < 15) {
                float t = y - 94 + ch;
                int b = (int)(t / 4);
                v = cx >= 1 && t - 4 * b >= 2 && _hash(ci * 31 + ca, b) > .52f;
            }
            if (y > 93) {
                v = y < 95 || (dash && y > 99 && y < 101);
            }
            if (pole) {
                v = 1;
            }
            if (v < .62f && _face_eye(x + fx, y + fy, 4, fh)) {
                v = .62f;
            }
            if (y > 104) {
                v = y < 106 ? 1 : .3f;
            }
            if (x < 3 || x > 111 || y < 3) {
                v = 1;
            }
            s_g[y * S + x] = _level(v);
        }
    }
}

// ---- fish: the eyes are fish in a tank ----

static void _fish(float n)
{
    static const uint8_t weed[4][2] = {{10, 34}, {17, 22}, {100, 40}, {107, 26}};
    float row1[S];

    for (int y = 0; y < S; y++) {
        row1[y] = _sin(y * .1f);
    }
    for (int x = 0; x < S; x++) {
        float s = 11 + _sin(x * .13f + n * .25f) * 1.6f + _sin(x * .31f - n * .17f);
        float sand = 106 + _sin(x * .2f) * 1.5f;
        for (int y = 0; y < S; y++) {
            float v = .06f;
            if (y < s) {
                v = 0;
            } else if (y < s + 1.6f) {
                v = 1;
            } else if (y > sand) {
                v = .5f + _hash(x, y) * .4f;
            } else if (y < 58 && fabsf(_sin(x * .12f + n * .08f + row1[y]) + _sin(x * .09f - y * .13f + n * .06f)) < .1f) {
                v = .4f;
            }
            s_g[y * S + x] = _level(v);
        }
    }
    for (int w = 0; w < 4; w++) {
        for (int i = 0; i < weed[w][1]; i++) {
            float X = weed[w][0] + _sin(i * .2f + n * .14f) * (i * .12f);
            _rect(X, 107 - i, 2, 1, 64);
            if (i % 5 == 2) {
                _rect(X + (i % 10 < 5 ? 2 : -2), 106 - i, 2, 2, 64);
            }
        }
    }
    float w = _smooth((_sin(n * .045f - 1.2f) + .35f) * 1.4f);
    for (int f = 0; f < 2; f++) {
        float hx = f ? 82 : 33, o = f ? 2.4f : 0, a = n * .09f + o;
        float x = hx + (57 + _cos(a) * 36 - hx) * w, y = 46 + (54 + _sin(a * 1.7f) * 20 - 46) * w;
        float d = _sin(a) > 0 ? -1 : 1, W = 6.6f + w * 4.5f, H = 10 - w * 3.5f;
        for (int i = 0; i < 9 * w; i++) {
            float t = _sin(n * .9f + o) * 2 * (i / 9.0f);
            _rect(x - d * (W + i - 1), y - i * .7f + t, 1, i * 1.4f + 1, 64);
        }
        if (w < .15f) {
            _draw_eye(x, y, 6.6f, 10);
        } else {
            _oval(x, y, W, H, 64);
            _rect(x + d * (W * .45f), y - 3, 2, 3, 0);
            for (int i = 0; i < 4; i++) {
                _put(x - d * 2, y - 1 + i, 0);
            }
        }
    }
    if (w < .5f) {
        _draw_smile();
    } else {
        _oval(57, 84, 6, 3, 64);
        _rect(53, 84, 9, 1, 0);
    }
    for (int i = 0; i < 5; i++) {
        float t = _mod(n * .7f + i * 17, 72), X = 57 + _sin(t * .2f + i) * 5 + i * 2 - 4, Y = 80 - t;
        int r = 1 + i % 3;
        if (Y > 15) {
            for (int a = 0; a < 12; a++) {
                _put(X + _cos(a * .524f) * r, Y + _sin(a * .524f) * r, 64);
            }
        }
    }
}

// ---- garden: the eyes open as flowers ----

static void _garden(float n)
{
    static const uint8_t tulip[3][2] = {{14, 34}, {57, 46}, {101, 30}};
    float t = _mod(n, 170), g = _smooth(t / 40), o = _smooth((t - 32) / 26);

    memset(s_g, 0, S * S);
    for (int x = 0; x < S; x++) {
        float h = (4 + _hash(x, 9) * 13) * g, sway = _sin(n * .12f + x * .1f) * .16f;
        for (int i = 0; i < h; i++) {
            _put(x + sway * i, 114 - i, x % 3 ? _level(.9f) : _level(.45f));
        }
    }
    for (int k = 0; k < 2; k++) {
        int x = k ? 82 : 33;
        for (int i = 0; i < 68 * g; i++) {
            float X = x + _sin(i * .09f + k * 3) * 4 * (1 - i / 68.0f);
            _rect(X, 114 - i, 2, 1, 64);
            if (i == 26 || i == 42) {
                int d = i == 26 ? 1 : -1;
                for (int j = 0; j < 11; j++) {
                    float q = _sin(j / 11.0f * 3.1f);
                    _rect(X + d * j, 114 - i - q * 4, 1, q * 5 + 1, _level(.6f));
                }
            }
        }
        if (o > 0) {
            for (int p = 0; p < 8; p++) {
                float a = p * .785f + _sin(n * .05f) * .12f + k * .3f, R = (14 + (p % 2) * 1.5f) * o;
                _oval(x + _cos(a) * R, 46 + _sin(a) * R, 6.5f * o, 6.5f * o, p % 2 ? _level(.42f) : _level(.72f));
            }
        }
        if (g <= .98f) {
            _rect(x - 7, 46, 14, 3, 64);
        } else {
            _oval(x, 46, 9.5f, 11.5f, 0);
            _draw_eye(x, 46, 6.6f, _mod(n, 40) < 2 ? 1.5f : 10);
        }
    }
    for (int k = 0; k < 3; k++) {
        int x = tulip[k][0], h = tulip[k][1], y = 114 - h;
        float q = _smooth((t - 20 - k * 8) / 30);
        for (int i = 0; i < h * q; i++) {
            _put(x + _sin(i * .2f + n * .08f) * 1.2f, 114 - i, 64);
        }
        if (q > .9f) {
            _oval(x, y, 4, 3, _level(.8f));
            _rect(x - 4, y - 4, 2, 3, 64);
            _rect(x - 1, y - 5, 2, 3, 64);
            _rect(x + 3, y - 4, 2, 3, 64);
        }
    }
    _draw_smile();
    if (t > 45) {                                       // a butterfly
        float bx = 57 + _sin(n * .06f) * 40, by = 20 + _sin(n * .13f) * 9, w = fabsf(_sin(n * .9f)) * 6 + 1;
        _oval(bx - w * .6f - 1, by - 2, w * .6f, 4, _level(.7f));
        _oval(bx + w * .6f + 1, by - 2, w * .6f, 4, _level(.7f));
        _oval(bx - w * .5f - 1, by + 3, w * .45f, 2.6f, 64);
        _oval(bx + w * .5f + 1, by + 3, w * .45f, 2.6f, 64);
        _rect(bx, by - 4, 1, 9, 64);
    }
    if (t > 150) {
        int fade = (1 - (t - 150) / 20) * 256;
        for (int i = 0; i < S * S; i++) {
            s_g[i] = (s_g[i] * fade + 128) >> 8;
        }
    }
}

// ---- melt: the face runs down and collects at the bottom ----

static void _melt(float n)
{
    float t = _mod(n, 130), p = t < 14 ? 0 : t < 78 ? (t - 14) / 64 : t < 92 ? 1 : 1 - _smooth((t - 92) / 30);
    float lvl = 22 * _smooth(p * 1.1f - .1f);

    memset(s_g, 0, S * S);
    for (int x = 0; x < S; x++) {
        float dl = .45f * (.5f + .25f * _sin(x * .55f) + .25f * _sin(x * .23f + 2));
        float q = MAX(0, p - dl * .6f) / (1 - dl * .6f), D = q * q * 96;
        float L = 1 + MIN(D * .32f, 20) * (_hash(x, 3) > .35f ? 1 : .4f);
        for (int y = 0; y < S; y++) {
            if (_face_at(x, y)) {
                for (int j = 0; j < L; j++) {
                    _put(x, y + D + j - L * .3f, j > L - 4 ? 64 : _level(.85f));
                }
            }
        }
        if (lvl > 1) {
            float w = 114 - lvl + _sin(x * .16f + n * .2f) * 1.6f + _sin(x * .4f - n * .3f) * .7f;
            for (int y = MAX(0, _round(w)); y < S; y++) {
                s_g[y * S + x] = y < w + 2 ? 64 : _level(.7f - .45f * (y - w) / lvl);
            }
        }
    }
    if (p > .7f) {
        _rect(40 - 4, 112 - lvl + 8, 8, 3, 0);
        _rect(74 - 4, 112 - lvl + 8, 8, 3, 0);
    }
}

// ---- blocks: the face is stacked out of falling bricks ----

static void _blocks(float n)
{
    static const uint8_t probe[5][2] = {{1, 1}, {3, 1}, {1, 3}, {3, 3}, {2, 2}};
    float t = _mod(n, 125);

    memset(s_g, 0, S * S);
    for (int r = 0; r < 23; r++) {
        for (int k = 0; k < 23; k++) {
            int on = 0;
            for (int i = 0; i < 5; i++) {
                on += _face_at((k > 11 ? 22 - k : k) * 5 + probe[i][0], r * 5 + probe[i][1]);
            }
            if (on < 2 && !(r == 14 && (k == 7 || k == 15))) {
                continue;
            }
            float dl = (17 - r) * 2.6f + _hash(k, r) * 9;
            float y = r * 5 - MAX(0, dl + 9 - t) * 6, x = k * 5;
            float a = t - 95 - _hash(r, k) * 7;
            if (t > 95 && a > 0) {
                y += a * a * .55f - a * 3;
                x += (_hash(k, r + 9) - .5f) * a * 5;
            }
            if (y > -6) {
                _rect(x, y, 4, 4, t > 62 && t < 68 && _mod(t, 2) < 1 ? _level(.4f) : 64);
            }
        }
    }
    for (int y = 0; y < S; y += 5) {
        for (int x = 0; x < S; x += 5) {
            if (s_g[y * S + x] == 0) {
                s_g[(y + 2) * S + x + 2] = _level(.35f);
            }
        }
    }
}

// ---- snake: the mouth crawls off, eats a floppy and comes back ----

static const uint8_t s_path[][2] = {
    {41, 78}, {107, 78}, {107, 11}, {8, 11}, {8, 103}, {57, 103}, {57, 90}, {26, 90}, {26, 78}, {41, 78},
};
#define SEGS    ((int)(sizeof(s_path) / sizeof(s_path[0])) - 1)

static int _seg_len(int i)
{
    int dx = s_path[i + 1][0] - s_path[i][0], dy = s_path[i + 1][1] - s_path[i][1];
    return MAX(dx, -dx) + MAX(dy, -dy);
}

static void _path_at(float s, int total, float *x, float *y)
{
    int i = 0;
    s = _mod(s, total);
    while (i < SEGS - 1 && s > _seg_len(i)) {
        s -= _seg_len(i++);
    }
    float u = s / _seg_len(i);
    *x = s_path[i][0] + (s_path[i + 1][0] - s_path[i][0]) * u;
    *y = s_path[i][1] + (s_path[i + 1][1] - s_path[i][1]) * u;
}

static void _snake(float n)
{
    float t = _mod(n, 150), hx, hy, x, y;
    int total = 0;
    for (int i = 0; i < SEGS; i++) {
        total += _seg_len(i);
    }
    float s = 33 + (t < 12 ? 0 : (t - 12) / 138 * total);
    bool ate = s > 206;
    float len = 33 + (ate ? 14 * (1 - _smooth((t - 125) / 20)) : 0);

    memset(s_g, 0, S * S);
    for (int i = 0; i < len; i++) {
        _path_at(s - i, total, &x, &y);
        _rect(_round(x) - 1, _round(y) - 1, 4, 4, 64);
    }
    _path_at(s, total, &hx, &hy);
    if (t >= 12) {
        _rect(hx - 2, hy - 2, 6, 6, 64);
        _put(hx, hy, 0);
        _put(hx + 2, hy, 0);
    } else {
        _rect(38, 74, 3, 4, 64);
        _rect(74, 74, 3, 4, 64);
    }
    if (!ate) {
        _rect(52, 6, 11, 11, 64);
        _rect(55, 6, 5, 4, 0);
        _rect(54, 12, 7, 5, 0);
    }
    float dx = _clampf((hx - 57) / 50, -1, 1) * 6, dy = _clampf((hy - 50) / 50, -1, 1) * 5;
    _draw_eye(33 + dx, 46 + dy, 6.6f, 10);
    _draw_eye(82 + dx, 46 + dy, 6.6f, 10);
}

// ---- pong: the eyes play each other ----

static float _tri(float v, float p)
{
    return fabsf(_mod(v, p) / p * 2 - 1);
}

static void _pong(float n)
{
    float t = _mod(n, 170), m = _smooth(t / 14) * (1 - _smooth((t - 156) / 14));
    float bx = 12 + _tri(t * 2.4f + 45, 90) * 90, by = 12 + _tri(t * 1.7f + 20, 97) * 84;

    memset(s_g, 0, S * S);
    if (m > .6f) {
        for (int y = 4; y < S; y += 8) {
            _rect(57, y, 1, 4, _level(.7f));
        }
    }
    for (int i = 0; i < 2; i++) {
        float e = i ? 82 : 33, x = i ? 104 : 10;
        float py = (i ? bx > 50 : bx < 65) ? by : 46 + _sin(n * .1f + i) * 10;
        _draw_eye(e + (x - e) * m, 46 + (_clampf(py, 16, 98) - 46) * m, 6.6f - m * 3.2f, 10 + m * 4);
    }
    if (m > .9f) {
        _oval(bx, by, 3, 3, 64);
        _oval(12 + _tri((t - 2) * 2.4f + 45, 90) * 90, 12 + _tri((t - 2) * 1.7f + 20, 97) * 84, 2, 2, _level(.4f));
    }
    if (m < .5f) {
        _draw_smile();
    } else if (bx < 18 || bx > 96) {
        _oval(57, 78, 5, 5, 64);
        _oval(57, 78, 2.5f, 2.5f, 0);
    } else {
        _rect(48, 77, 19, 3, 64);
    }
    _digit((int)(t / 45) % 10, 38, 8, 2, _level(.8f));
    _digit((int)((t + 20) / 50) % 10, 68, 8, 2, _level(.8f));
}

// ---- clock: the eyes blink into the time, the mouth is the second hand ----

static void _clock(float n)
{
    float t = _mod(n, 90), o = _smooth(t / 8) * (1 - _smooth((t - 76) / 8));

    memset(s_g, 0, S * S);
    if (o < .5f) {
        float h = MAX(1.5f, 10 * (1 - o * 2));
        _draw_eye(33, 46, 6.6f, h);
        _draw_eye(82, 46, 6.6f, h);
        _draw_smile();
        return;
    }
    float k = (o - .5f) * 2;
    _digit(s_in->hour / 10, 14, 33, 5, 64);
    _digit(s_in->hour % 10, 33, 33, 5, 64);
    _digit(s_in->min / 10, 67, 33, 5, 64);
    _digit(s_in->min % 10, 86, 33, 5, 64);
    for (int y = 0; y < S; y++) {
        if (fabsf(y - 46) > 15 * k) {
            memset(s_g + y * S, 0, S);
        }
    }
    if (s_in->sec % 2 == 0) {
        _rect(56, 41, 4, 4, 64);
        _rect(56, 51, 4, 4, 64);
    }
    for (int y = 60; y < 90; y++) {
        for (int x = 20; x < 95; x++) {
            float q = fabsf(x - 57);
            if (q < 34 && fabsf(y - 84 + MAX(0, q - 20) * .8f) < 1.7f) {
                s_g[y * S + x] = (x - 23) / 68.0f < s_in->sec / 60.0f ? 64 : _level(.3f);
            }
        }
    }
}

// ---- kaleido: the face in eight mirrors ----

static void _kaleido(float n)
{
    const float w = PI_F / 4;
    float ox = 57 - 14 + _sin(n * .04f) * 22, oy = 56 + _cos(n * .031f) * 20;

    for (int y = 0, i = 0; y < S; y++) {
        for (int x = 0; x < S; x++, i++) {
            float X = x - 57, Y = y - 57, r2 = X * X + Y * Y;
            if (r2 > 56 * 56) {
                s_g[i] = 0;
                continue;
            }
            float r = sqrtf(r2), a = _mod(_atan2(Y, X) + n * .018f, 2 * w);
            a = (a > w ? 2 * w - a : a) + n * .011f;
            float u = ox + _cos(a) * r * 1.7f, v = oy + _sin(a) * r * 1.7f;
            if (_face_at(_mod(u - 20, 74) + 20, _mod(v - 31, 56) + 31) || r > 54) {
                s_g[i] = 64;
            } else {
                bool lit = (_sin(u * .16f + n * .05f) > 0) == (_sin(v * .16f) > 0);
                s_g[i] = _level(.13f + (lit ? .24f * (1 - r / 70) : 0));
            }
        }
    }
}

// ---- ghost: noise that only shows the face while it moves ----

static void _ghost(float n)
{
    int k = _floor(n * 1.4f);
    float dx = _sin(n * .05f) * 7, dy = _sin(n * .07f) * 4;

    for (int y = 0, i = 0; y < S; y++) {
        float q = fabsf(y - 44 - dy);
        for (int x = 0; x < S; x++, i++) {
            bool in = false;
            if (q < 18) {
                float p1 = fabsf(x - 33 - dx), p2 = fabsf(x - 82 - dx), p = MIN(p1, p2);
                in = p < 13 && p + q < 25;
            } else {
                float x2 = fabsf(x - 57 - dx);
                in = x2 < 30 && fabsf(y - 86 - dy + MAX(0, x2 - 17) * .9f) < 5;
            }
            s_g[i] = _hash(x >> 1, (y >> 1) + (in ? k : -k)) > .5f ? 64 : 0;
        }
    }
}

// ---- faces: rectangles on the cell grid, integer animation steps ----

#define LX  33
#define RX  82
#define EY  46
#define MY  78

static float s_ox, s_oy;            // offset of everything drawn
static uint8_t s_ink;               // CELL_INK, dimmed while asleep
static float s_gx, s_gy;

static const char *const s_arrow[] = {
    "#..........", "##.........", "#o#........", "#oo#.......", "#ooo#......", "#oooo#.....", "#ooooo#....",
    "#oooooo#...", "#ooooooo#..", "#oooooooo#.", "#ooooo#####", "#oo#oo#....", "#o#.#oo#...", "##..#oo#...",
    "#....#oo#..", ".....###...", NULL};
static const char *const s_hand[] = {
    "....##.......", "...#oo#......", "...#oo#......", "...#oo#......", "...#oo###....", "...#oo#oo##..",
    ".###oo#oo#o#.", "#oo#oooooo#o#", "#ooooooooooo#", ".#oooooooooo#", "..#ooooooooo#", "..#oooooooo#.",
    "...#ooooooo#.", "...########..", NULL};
static const char *const s_bang[] = {"###", "###", "###", "###", "###", ".#.", "...", "###", "###", NULL};
static const char *const s_h[] = {"#..#", "#..#", "####", "#..#", "#..#", NULL};
static const char *const s_a[] = {".##.", "#..#", "####", "#..#", "#..#", NULL};
static const char *const s_star[] = {"...#...", "...#...", "..###..", "#######", "..###..", "...#...", "...#...", NULL};
static const char *const s_dot[] = {".#.", "###", ".#.", NULL};
static const char *const s_heart[] = {".##.##.", "#######", "#######", ".#####.", "..###..", "...#...", NULL};

static void _q(float x, float y, int w, int h, uint8_t c)
{
    int x0 = _round(x + s_ox), y0 = _round(y + s_oy), x1 = MIN(x0 + w, S), y1 = MIN(y0 + h, S);
    x0 = MAX(x0, 0);
    if (x0 >= x1) {
        return;
    }
    for (y0 = MAX(y0, 0); y0 < y1; y0++) {
        memset(s_c + y0 * S + x0, c, x1 - x0);
    }
}

static void _cut(float x, float y, int w, int h, int k, uint8_t c)      // rectangle with stepped corners
{
    for (int i = 0; i < k; i++) {
        int d = k - i;
        _q(x + d, y + i, w - 2 * d, 1, c);
        _q(x + d, y + h - 1 - i, w - 2 * d, 1, c);
    }
    _q(x, y + k, w, h - 2 * k, c);
}

static void _box(float x, float y, int w, int h, int k, int t)
{
    _cut(x, y, w, h, k, s_ink);
    _cut(x + t, y + t, w - 2 * t, h - 2 * t, MAX(0, k - 1), CELL_BG);
}

static void _spr(const char *const *m, float x, float y, int k, uint8_t c)
{
    for (int j = 0; m[j]; j++) {
        for (int i = 0; m[j][i]; i++) {
            if (m[j][i] != '.') {
                _q(x + i * k, y + j * k, k, k, m[j][i] == '#' ? c : CELL_BG);
            }
        }
    }
}

static void _cursor(const char *const *m, float x, float y)     // white body, black edge
{
    for (int j = 0; m[j]; j++) {
        for (int i = 0; m[j][i]; i++) {
            if (m[j][i] != '.') {
                _q(x + i, y + j, 1, 1, m[j][i] == '#' ? CELL_BG : s_ink);
            }
        }
    }
}

static void _eye(int x, int w, int h, float dx, float dy)
{
    int X = _round(x - (w >> 1) + dx), Y = _round(EY - (h >> 1) + dy);
    _cut(X, Y, w, h, 3, s_ink);
    _q(X + w - 6, Y + 4, 3, 4, CELL_BG);
}

static void _eyes(int w, int h, float dx, float dy)
{
    _eye(LX, w, h, dx, dy);
    _eye(RX, w, h, dx, dy);
}

static void _lid(int x)
{
    _q(x - 7, EY + 1, 14, 3, s_ink);
}

static void _lids(void)
{
    _lid(LX);
    _lid(RX);
}

static void _arch(int x)
{
    _q(x - 8, EY, 3, 5, s_ink);
    _q(x - 6, EY - 3, 3, 5, s_ink);
    _q(x - 4, EY - 5, 8, 3, s_ink);
    _q(x + 3, EY - 3, 3, 5, s_ink);
    _q(x + 5, EY, 3, 5, s_ink);
}

static void _arches(void)
{
    _arch(LX);
    _arch(RX);
}

static void _slot(int w, int y)             // the mouth at rest is a disk slot
{
    _q(57 - w / 2, y, w, 3, s_ink);
}

static void _smile(int w, int y, int k)     // k = 1 up, -1 down
{
    _slot(w, y);
    _q(57 - w / 2 - 3, y - 2 * k, 3, 3, s_ink);
    _q(57 + w / 2, y - 2 * k, 3, 3, s_ink);
    _q(57 - w / 2 - 5, y - 5 * k, 3, 4, s_ink);
    _q(57 + w / 2 + 2, y - 5 * k, 3, 4, s_ink);
}

static void _floppy(float x, float y, int clip)
{
    static const uint8_t part[6][5] = {
        {0, 0, 22, 22, 1}, {5, 0, 12, 8, 0}, {12, 1, 3, 6, 1}, {4, 12, 14, 10, 0}, {6, 14, 10, 1, 1}, {6, 17, 7, 1, 1}};
    for (int i = 0; i < 6; i++) {
        const uint8_t *p = part[i];
        int h = MIN(p[3], clip - _round(y + p[1]));
        if (h > 0) {
            _q(x + p[0], y + p[1], p[2], h, p[4] ? s_ink : CELL_BG);
        }
    }
}

static void _blink_eyes(int n, int w, int h, float dx, float dy)
{
    if (n % 34 == 20 || n % 102 == 52) {
        _lids();
    } else {
        _eyes(w, h, dx, dy);
    }
}

static void _boot(int n)                    // eats the system disk, wakes up
{
    int k = n % 46;
    if (k < 16) {
        _lids();
        _slot(26, MY);
        _floppy(46, 115 - MIN(k, 8) * 4, 999);
    } else if (k < 24) {
        _eyes(13, 20, 0, 3);
        _floppy(46, 83 - (k - 16) / 8.0f * 26 + (k % 2 ? 0 : 1), 83);
        _q(45, 55, 24, MY - 55, CELL_BG);   // slides up behind the slot
        _slot(30, MY);
    } else if (k < 32) {
        _eyes(13, k % 4 < 2 ? 16 : 20, 0, 0);
        _slot(k % 4 < 2 ? 26 : 20, MY + (k % 4 < 2 ? 0 : 1));
    } else {
        static const uint8_t p[4][2] = {{12, 22}, {96, 18}, {100, 80}, {10, 86}};
        _eyes(13, 20, 0, 0);
        _smile(26, MY, 1);
        for (int i = 0; i < 4 && k < 42; i++) {
            int o = k % 4 < 2 ? 0 : 2;
            _spr(o ? s_dot : s_star, p[i][0] + o, p[i][1] + o, 1, s_ink);
        }
    }
}

static void _idle(float fn)                 // a mouse pointer drifts by, the eyes follow it
{
    static const uint8_t p[7][2] = {{104, 100}, {88, 92}, {54, 12}, {14, 20}, {8, 84}, {56, 98}, {104, 100}};
    float u = _mod(fn, 150) / 150 * 6;
    int i = MIN((int)u, 5);
    float s = _smooth(u - i);
    float cx = p[i][0] + (p[i + 1][0] - p[i][0]) * s, cy = p[i][1] + (p[i + 1][1] - p[i][1]) * s;
    float dx = s_in->gaze ? s_gx * 6 : _clampf((cx - 57) / 45, -1, 1) * 6;
    float dy = s_in->gaze ? s_gy * 4 : _clampf((cy - 50) / 45, -1, 1) * 4;

    _blink_eyes((int)fn, 13, 20, dx, dy);
    s_ox = dx / 6;
    _smile(26, MY, 1);
    s_ox = 0;
    if (!s_in->gaze) {
        _cursor(s_arrow, cx, cy);
    }
}

static void _listen(int n)                  // the voice as a scope trace
{
    float amp = 9 * (.5f + .5f * fabsf(_sin(n * .4f)));
    _blink_eyes(n, 15, 25, 0, -2);
    _slot(12, MY - 4);
    for (int i = 0; i < 87; i++) {
        if (s_in->level) {                  // it starts in the middle and runs outwards
            int d = i < 43 ? 43 - i : i - 43;
            amp = .4f + 15 * s_in->level[d * FACE_LEVELS / 44];
        }
        float env = _sin(i / 87.0f * 3.14f) * amp;
        int y0 = _round(_sin(i * .55f + n * 1.3f) * _sin(i * .17f - n * .6f) * env);
        int y1 = _round(_sin((i + 1) * .55f + n * 1.3f) * _sin((i + 1) * .17f - n * .6f) * env);
        _q(14 + i, 97 + MIN(y0, y1), 1, MAX(y1 - y0, y0 - y1) + 2, s_ink);
    }
}

static void _think(int n)                   // the wristwatch pointer, at last at full size
{
    static const float dir[8][2] = {{0, -1}, {.7f, -.7f}, {1, 0}, {.7f, .7f}, {0, 1}, {-.7f, .7f}, {-1, 0}, {-.7f, -.7f}};
    const float *h = dir[(n >> 1) % 8];
    const int x = 47, y = 2;

    _eyes(13, 18, (n >> 4) % 2 ? 3 : -3, -3);
    _slot(12, MY);
    _q(x + 5, y, 11, 5, s_ink);
    _q(x + 5, y + 22, 11, 5, s_ink);
    _cut(x, y + 3, 21, 21, 4, s_ink);
    _cut(x + 2, y + 5, 17, 17, 3, CELL_BG);
    _q(x + 21, y + 11, 2, 5, s_ink);
    for (int i = 0; i < 7; i++) {
        _q(x + 10 + h[0] * i, y + 13 + h[1] * i, 1, 1, s_ink);
    }
    _q(x + 7, y + 13, 4, 1, s_ink);
    for (int i = 0; i < 3; i++) {
        _q(48 + i * 8, 92, 4, 4, (n >> 2) % 4 > i ? s_ink : CELL_BG);
    }
}

static void _talk(int n)
{
    static const uint8_t open[8] = {3, 8, 5, 11, 3, 9, 6, 12}, width[8] = {26, 22, 24, 20, 24, 20, 24, 18};
    static const uint8_t line[3] = {20, 20, 13};
    int o = open[(n + (n >> 3)) % 8], w = width[(n + (n >> 3)) % 8], k = n % 24;

    _blink_eyes(n, 13, 20, s_gx * 6, s_gy * 4);
    _cut(57 - w / 2, MY - 3, w, o, MIN(2, o >> 1), s_ink);
    if (o > 7) {
        _q(57 - w / 2 + 4, MY, w - 8, o - 6, CELL_BG);
    }
    _box(77, 6, 30, 20, 3, 2);
    _q(83, 24, 8, 2, CELL_BG);
    for (int i = 0; i < 5; i++) {
        _q(83 + i, 24 + i, 1 + (i < 4), 2, s_ink);
    }
    for (int i = 0; i < 5; i++) {
        _q(91 - i, 24 + i, 2, 1, s_ink);
    }
    for (int r = 0; r < 3; r++) {
        int m = MIN(line[r], (k - r * 6) * 4);
        if (m > 0) {
            _q(82, 11 + r * 4, m, 2, s_ink);
        }
    }
}

static void _happy(int n)
{
    static const uint8_t p[5][3] = {{10, 16, 0}, {96, 14, 3}, {53, 10, 5}, {6, 78, 2}, {101, 76, 6}};
    s_oy = n % 8 < 2 ? -1 : 0;
    _arches();
    _smile(30, MY, 1);
    s_oy = 0;
    for (int i = 0; i < 5; i++) {
        int k = (n + p[i][2]) % 8;
        if (k < 2) {
            _spr(s_dot, p[i][0] + 2, p[i][1] + 2, 1, s_ink);
        } else if (k < 5) {
            _spr(s_star, p[i][0], p[i][1], 1, s_ink);
        }
    }
}

static void _sleep(int n)                   // quiet screen saver
{
    static const uint8_t p[7][3] = {{12, 20, 0}, {50, 12, 7}, {28, 98, 12}, {64, 104, 4}, {100, 92, 9}, {8, 62, 15}, {74, 24, 18}};
    s_oy = (n >> 4) % 2;
    _lids();
    s_oy = 0;
    _slot(8, MY);
    for (int i = 0; i < 7; i++) {
        int k = (n + p[i][2]) % 26;
        if (k < 4 || (k > 16 && k < 20)) {
            _q(p[i][0] + 1, p[i][1] + 1, 1, 1, s_ink);
        } else if (k < 20) {
            _spr(s_dot, p[i][0], p[i][1], 1, s_ink);
        }
    }
    _cut(90, 10, 17, 17, 5, s_ink);
    _cut(85, 7, 16, 16, 5, CELL_BG);
}

static void _off(int n)                     // no network: it looks for a signal, ring by ring, and finds none
{
    static const char *const wifi[8] = {"..ccccccc..", ".c.......c.", "c..bbbbb..c", "..b.....b..", "....aaa....",
                                        "...a...a...", ".....a.....", ".....a....."};
    int k = n % 40, lit = k < 24 ? k / 8 : 2;
    _eyes(13, 16, k < 24 ? (k / 8 - 1) * 3 : 0, 5);
    _smile(18, MY, -1);
    for (int j = 0; j < 8; j++) {
        for (int i = 0; i < 11; i++) {
            if (wifi[j][i] != '.' && wifi[j][i] - 'a' <= lit) {
                _q(46 + i * 2, 93 + j * 2, 2, 2, s_ink);
            }
        }
    }
    for (int i = 0; i < 5 && k >= 24; i++) {
        _q(71 + i * 2, 101 + i * 2, 2, 2, CELL_RED);
        _q(79 - i * 2, 101 + i * 2, 2, 2, CELL_RED);
    }
}

static void _wink(int n)
{
    int k = n % 20;
    _eye(LX, 13, 20, 2, 0);
    if (k < 13) {
        _lid(RX);
    } else {
        _eye(RX, 13, 20, 2, 0);
    }
    _smile(26, MY, 1);
    _cursor(s_arrow, 93, k < 13 ? 50 : 54);
    if (k < 5) {
        _q(88, 36, 2, 4, s_ink);
        _q(94, 38, 4, 2, s_ink);
        _q(98, 42, 4, 2, s_ink);
    }
}

static void _love(int n)
{
    int k = n % 30;
    float y = 84 - k * 2.4f, sway = _sin(k * .35f);
    _eyes(13, 20, sway * 2, _clampf((y - 46) / 8, -5, 4));
    _smile(26, MY, 1);
    if (k < 27) {
        _spr(s_heart, 54 + sway * 5 - 4, y - 16 + (k < 4 ? 6 : 0), k < 4 ? 1 : 2, CELL_RED);
    }
    _cursor(s_hand, 51, 97 + (k < 3 ? 3 : 0));
}

static void _laugh(int n)
{
    int k = (n >> 2) % 4, j = n % 2;
    s_oy = (n >> 1) % 2;
    _arches();
    _cut(41, 68, 33, 18, 5, s_ink);
    _q(46, 80, 23, 3, CELL_BG);
    s_oy = 0;
    if (k != 3) {
        _spr(s_h, 8, 10 + j, 2, s_ink);
        _spr(s_a, 18, 10 + j, 2, s_ink);
    }
    if (k > 0) {
        _spr(s_h, 88, 14 - j, 2, s_ink);
        _spr(s_a, 98, 14 - j, 2, s_ink);
    }
    if (k > 1) {
        _spr(s_h, 48, 96 + j, 2, s_ink);
        _spr(s_a, 58, 96 + j, 2, s_ink);
    }
}

static void _shock(int n)
{
    int k = n % 26;
    s_oy = k < 3 ? -2 : 0;
    _eyes(9, 9, 0, 0);
    for (int i = 0; i < 2; i++) {
        int x = i ? RX : LX;
        _box(x - 11, EY - 13, 22, 26, 6, 2);
        _cut(x - 3, EY - 4, 7, 8, 2, s_ink);
    }
    _box(49, 72, 16, 18, 4, 3);
    s_oy = 0;
    if (k > 1 && k % 6 < 4) {
        _spr(s_bang, 54, 8, 2, CELL_RED);
    }
}

static void _shy(int n)                     // hides behind a window
{
    int k = n % 50, up = k < 8 ? k * 4 : k < 38 ? 32 : MAX(0, 32 - (k - 38) * 4);
    int Y = _round(115 - up - 26 * (up / 32.0f));

    _eyes(13, k > 10 && k < 36 ? 14 : 18, k % 20 < 10 ? -4 : 4, up > 20 ? 4 : 0);
    _smile(16, MY, 1);
    _q(6, Y, 103, 60, s_ink);
    _q(8, Y + 2, 99, 60, CELL_BG);
    _q(8, Y + 13, 99, 2, s_ink);
    for (int i = 0; i < 5; i++) {
        _q(10, Y + 3 + i * 2, 95, 1, s_ink);
    }
    _q(13, Y + 2, 13, 11, CELL_BG);
    _q(15, Y + 3, 9, 9, s_ink);
    _q(16, Y + 4, 7, 7, CELL_BG);
    for (int i = 0; i < 2 && up > 8; i++) {
        int x = i ? 93 : 11;
        _cut(x, Y - 4, 11, 10, 3, s_ink);
        _q(x + 3, Y, 1, 5, CELL_BG);
        _q(x + 7, Y, 1, 5, CELL_BG);
    }
}

static void _cool(int n)
{
    int k = n % 40;
    for (int i = 0; i < 2; i++) {
        _cut((i ? RX : LX) - 7 + (k < 20 ? 0 : 3), EY - 2, 15, 8, 2, s_ink);
    }
    _q(LX - 8, EY - 10, 16, 3, s_ink);
    _q(RX - 8, EY - (k < 20 ? 10 : 15), 16, 3, s_ink);
    _q(45, MY, 22, 3, s_ink);
    _q(67, MY - 2, 3, 3, s_ink);
    _q(69, MY - 6, 3, 5, s_ink);
    for (int i = 0; i < 13; i++) {
        int h = 18 - i;
        _q(41 + i, 101 - h / 2.0f, 1, h, s_ink);
        _q(73 - i, 101 - h / 2.0f, 1, h, s_ink);
    }
    _cut(53, 96, 9, 11, 2, s_ink);
    _q(54, 101, 7, 1, CELL_BG);
}

static void _sad(int n)
{
    static const uint8_t drop[4][2] = {{4, 0}, {11, 4}, {18, 2}, {24, 6}};
    _eyes(13, 16, 0, 5);
    for (int i = 0; i < 14; i++) {
        _q(LX - 8 + i, 34 - (i >> 1), 2, 3, s_ink);
        _q(RX + 7 - i, 34 - (i >> 1), 2, 3, s_ink);
    }
    _smile(18, MY + 3, -1);
    _cut(44, 8, 28, 10, 4, s_ink);
    _cut(50, 3, 14, 10, 4, s_ink);
    for (int i = 0; i < 4; i++) {
        _q(44 + drop[i][0], 20 + (n + drop[i][1]) % 8 * 2, 1, 3, s_ink);
    }
}

static void _cry(int n)                     // cries until the screen fills up
{
    int k = n % 60;
    float L = MIN(k, 46) * .62f * (k > 52 ? (60 - k) / 8.0f : 1);
    int y = _round(115 - L);

    _lids();
    _cut(47, MY - 4, 21, 10, 3, s_ink);
    _q(51, MY + 2, 13, 2, CELL_BG);
    for (int e = 0; e < 2; e++) {
        for (int i = 0; i < 3; i++) {
            int Y = EY + 6 + (n * 4 + i * 18) % 54;
            if (Y < y) {
                _cut((e ? RX : LX) - 2, Y, 5, 7, 2, s_ink);
            }
        }
    }
    for (int i = 0; i < S && L > 2; i++) {
        int w = _round(_sin(i * .22f + n * .7f) * 1.5f);
        _q(i, y + w, 1, 2, s_ink);
        for (int Y = y + w + 3; Y < S; Y++) {
            if ((i + Y) % 2 == 0) {
                _q(i, Y, 1, 1, s_ink);
            }
        }
    }
}

static void _angry(int n)                   // a bomb with a burning fuse
{
    int k = n % 36;
    const int x = 78, y = 88;

    s_ox = n % 2 && k > 20 ? 1 : 0;
    _eyes(13, 16, 0, 3);
    for (int i = 0; i < 18; i++) {
        int b = 28 + (i >> 1);
        _q(LX - 9 + i, b - 2, 1, 7, CELL_BG);
        _q(RX + 9 - i, b - 2, 1, 7, CELL_BG);
        _q(LX - 9 + i, b, 1, 4, s_ink);
        _q(RX + 9 - i, b, 1, 4, s_ink);
    }
    _slot(20, MY);
    s_ox = 0;
    if (k <= 30) {
        int L = MAX(0, 10 - k / 3), X = x + 9 + L, Y = y - 4 - MIN(L, 3);
        _cut(x, y, 18, 18, 6, s_ink);
        _q(x + 4, y + 4, 3, 4, CELL_BG);
        _q(x + 7, y - 3, 5, 4, s_ink);
        for (int i = 0; i < L; i++) {
            _q(x + 9 + i, y - 4 - MIN(i, 3), 1, 2, s_ink);
        }
        _q(X - 1, Y - 1, 3, 3, CELL_RED);
        if (n % 2) {
            _q(X + 2, Y - 3, 1, 1, CELL_RED);
            _q(X - 2, Y - 3, 1, 1, CELL_RED);
            _q(X + 3, Y + 1, 1, 1, CELL_RED);
        }
    } else {
        int r = 4 + (k - 30) * 3;
        for (int i = 0; i < 12; i++) {
            _q(x + 9 + _cos(i * .524f) * r, y + 9 + _sin(i * .524f) * r, 3, 3, i % 2 ? CELL_RED : s_ink);
        }
    }
}

static void _dizzy(int n)
{
    _eyes(13, 20, _cos(n * .8f) * 6, _sin(n * .8f) * 4);
    for (int i = 0; i < 30; i++) {
        _q(42 + i, MY + _round(2 * _sin(i * .7f + n)), 1, 3, s_ink);
    }
    for (int i = 0; i < 3; i++) {
        float a = n * .45f + i * 2.09f;
        _spr(s_star, 54 + _cos(a) * 34, 14 + _sin(a) * 7, 1, s_ink);
    }
    for (int y = 0; y < S; y++) {           // the picture loses sync: bands of rows slip sideways
        int d = _round(_sin(y / 5 * 10 * .06f + n * .9f) * 4);
        uint8_t *p = s_c + y * S;
        if (d > 0) {
            memmove(p + d, p, S - d);
        } else if (d < 0) {
            memmove(p, p - d, S + d);
        }
    }
}

static void _pet(int n)
{
    s_oy = n % 6 < 3 ? 0 : 1;
    _arches();
    _smile(20, MY, 1);
    s_oy = 0;
    for (int i = 0; i < 2; i++) {
        int k = (n + i * 7) % 14;
        _spr(s_heart, i ? 94 : 14, 34 - k * 1.6f, k < 4 ? 1 : 2, CELL_RED);
    }
}

static void _eat(int n)
{
    int k = MIN(n, 30);
    if (k < 8) {
        _eyes(13, 20, 0, 5);
        _cut(43, MY - 2, 29, 6, 2, s_ink);
        _floppy(46, MY + 2 + (8 - k) * 3, 999);
    } else if (k < 16) {
        _eyes(13, 20, 0, 4);
        _floppy(46, MY + 2 - (k - 8) * 3, 999);
        _q(45, 55, 24, MY - 55, CELL_BG);
        _slot(30, MY);
    } else if (k < 25) {
        _arches();
        if (k % 2) {
            _cut(45, MY - 3, 25, 7, 2, s_ink);
        } else {
            _slot(22, MY);
        }
    } else {
        _eyes(13, 20, 0, 0);
        _smile(30, MY, 1);
        _spr(s_star, 96, 16, 1, s_ink);
        _spr(s_star, 10, 84, 1, s_ink);
    }
}

static void _ouch(bool left)
{
    int x = left ? LX : RX;
    for (int i = 0; i < 9; i++) {
        int X = x + (left ? -7 + i : 6 - i);
        _q(X, EY - 8 + i, 3, 2, s_ink);
        _q(X, EY + 8 - i, 3, 2, s_ink);
    }
    _eye(left ? RX : LX, 13, 20, left ? -3 : 3, 0);
    _cut(51, MY - 3, 13, 8, 3, s_ink);
    _cut(54, MY - 1, 7, 4, 1, CELL_BG);
}

static void _face(face_e id, float fn)
{
    int n = (int)fn;

    memset(s_c, CELL_BG, S * S);
    s_ox = s_oy = 0;
    s_ink = id == FACE_SLEEP ? CELL_DIM : CELL_INK;
    s_gx = s_in->gaze ? s_in->gx : 0;
    s_gy = s_in->gaze ? s_in->gy : 0;
    switch (id) {
        case FACE_BOOT:     _boot(n); break;
        case FACE_IDLE:     _idle(fn); break;
        case FACE_LISTEN:   _listen(n); break;
        case FACE_THINK:    _think(n); break;
        case FACE_TALK:     _talk(n); break;
        case FACE_HAPPY:    _happy(n); break;
        case FACE_SLEEP:    _sleep(n); break;
        case FACE_OFF:      _off(n); break;
        case FACE_WINK:     _wink(n); break;
        case FACE_LOVE:     _love(n); break;
        case FACE_LAUGH:    _laugh(n); break;
        case FACE_SHOCK:    _shock(n); break;
        case FACE_SHY:      _shy(n); break;
        case FACE_COOL:     _cool(n); break;
        case FACE_SAD:      _sad(n); break;
        case FACE_CRY:      _cry(n); break;
        case FACE_ANGRY:    _angry(n); break;
        case FACE_DIZZY:    _dizzy(n); break;
        case FACE_PET:      _pet(n); break;
        case FACE_EAT:      _eat(n); break;
        case FACE_OUCH_L:   _ouch(true); break;
        case FACE_OUCH_R:   _ouch(false); break;
        default: break;
    }
}

// ---- output ----

static void _dream(face_e id, float n)
{
    switch (id) {
        case FACE_PLANET:   _planet(n); break;
        case FACE_FALL:     _fall(n); break;
        case FACE_GIANT:    _giant(n); break;
        case FACE_HOLE:     _hole(n); break;
        case FACE_TRAIN:    _train(n); break;
        case FACE_FISH:     _fish(n); break;
        case FACE_GARDEN:   _garden(n); break;
        case FACE_MELT:     _melt(n); break;
        case FACE_BLOCKS:   _blocks(n); break;
        case FACE_SNAKE:    _snake(n); break;
        case FACE_PONG:     _pong(n); break;
        case FACE_CLOCK:    _clock(n); break;
        case FACE_KALEIDO:  _kaleido(n); break;
        case FACE_GHOST:    _ghost(n); break;
        default: break;
    }
}

static void _dither(uint8_t *cells)
{
    for (int y = 0, i = 0; y < S; y++) {
        const uint8_t *by = face_bayer[y & 7];
        for (int x = 0; x < S; x++, i++) {
            cells[i] = s_g[i] > by[x & 7];
        }
    }
}

// The dream seen through rings of water
static void _dither_ripples(uint8_t *cells)
{
    for (int y = 0, i = 0; y < S; y++) {
        const uint8_t *by = face_bayer[y & 7];
        for (int x = 0; x < S; x++, i++) {
            float X = x, Y = y;
            for (int r = 0; r < s_in->ripples; r++) {
                float a = s_in->ripple[r].age, dx = x - s_in->ripple[r].x, dy = y - s_in->ripple[r].y;
                float d2 = dx * dx + dy * dy, R = a * 90, in = MAX(0, R - 11);
                if (d2 < (R + 11) * (R + 11) && d2 > in * in) {
                    float d = sqrtf(d2);
                    d = d > 0 ? d : 1;
                    float o = _sin((d - R) * .57f) * 6 * (1 - a) / d;
                    X += dx * o;
                    Y += dy * o;
                }
            }
            int sx = _round(_clampf(X, 0, S - 1)), sy = _round(_clampf(Y, 0, S - 1));
            cells[i] = s_g[sy * S + sx] > by[x & 7];
        }
    }
}

bool face_draw_init(void *(*fast)(size_t), void *(*big)(size_t))
{
    if (!s_g) {
        s_g = fast(S * S);
    }
    if (!s_pl && (s_pl = big(sizeof(*s_pl))) != NULL) {
        _planet_init();
    }
    return s_g && s_pl;
}

void face_draw(face_e id, float n, const face_in_t *in, uint8_t *cells)
{
    s_in = in;
    if (!face_is_dream(id)) {
        s_c = cells;
        _face(id, n);
        return;
    }
    _dream(id, n);
    if (in->ripples) {
        _dither_ripples(cells);
    } else {
        _dither(cells);
    }
}

const char *face_name(face_e id)
{
    return (unsigned)id < FACE_COUNT ? s_name[id] : "?";
}

face_e face_by_name(const char *name)
{
    for (int i = 1; i < FACE_COUNT; i++) {
        if (strcmp(name, s_name[i]) == 0) {
            return i;
        }
    }
    return FACE_NONE;
}
