// See face_draw.h. Names and numbers follow the reference code in ui-design/pix.src.html (DREAM).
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
        return;                     // big_face.inc draws the faces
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
