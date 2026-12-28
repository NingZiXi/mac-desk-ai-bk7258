// The faces of the "big face" skin, part of mac_draw.c. The screen is the face of the machine: two eyes and a mouth
// that are never quite still. Every value of them hangs on a spring, so one mood flows into the next, and in most
// moods they turn into things: reels of a tape while it listens, a plug and a socket that miss each other without
// Wi-Fi. Idle it plays little acts, other ones each time.

#define BEX     49                  // eyes: distance from the middle, height
#define BEY     92
#define BMY     158                 // mouth
#define BCX     115                 // the face turns and grows around this
#define BCY     118

enum { B_EX, B_EY, B_WL, B_HL, B_WR, B_HR, B_LT, B_LB, B_TILT, B_MW, B_MO, B_MC, B_MX, B_MY, B_BLUSH, B_ROT, B_ZOOM, B_OX, B_OY,
       B_LX, B_LY, B_RX, B_RY, B_VALUES };

// ex, ey: where it looks; wl .. hr: half sizes of the left and right eye; lt, lb: upper and lower lid, 0..1;
// tilt: > 0 angry, < 0 sad; mw, mo, mc: mouth, half width, opening, how much its corners are up;
// lx .. ry: the left and right eye somewhere else
static float s_b[B_VALUES], s_bv[B_VALUES], s_bt[B_VALUES];     // now, speed, where it wants to be
static int s_bid;
static float s_bn;
static uint32_t s_bvisit;           // a new number each time a face appears: other acts
static float s_brot_s, s_brot_c;

#define P(i)    s_bt[B_##i]

static void _rest(void)
{
    static const float r[B_VALUES] = {[B_WL] = 18, [B_HL] = 27, [B_WR] = 18, [B_HR] = 27, [B_MW] = 25, [B_MC] = 11, [B_ZOOM] = 1};
    memcpy(s_bt, r, sizeof(r));
}

static void _eyes_wh(float w, float h)
{
    P(WL) = P(WR) = w;
    P(HL) = P(HR) = h;
}

static void _springs(float dt, bool jump)
{
    for (int i = 0; i < B_VALUES; i++) {
        if (jump) {
            s_b[i] = s_bt[i];
            s_bv[i] = 0;
        }
        const float w = i == B_ZOOM || i == B_BLUSH ? 1.1f : 2.1f, z = i == B_LT || i == B_BLUSH ? .9f : .44f;
        for (float t = dt; t > 0; t -= .15f) {
            float h = MIN(t, .15f);
            s_bv[i] += ((s_bt[i] - s_b[i]) * w * w - 2 * z * w * s_bv[i]) * h;
            s_b[i] += s_bv[i] * h;
        }
    }
    s_brot_s = sinf(s_b[B_ROT]);
    s_brot_c = cosf(s_b[B_ROT]);
}

static void _at(float x, float y, float *px, float *py)     // from the face to the screen
{
    x = (x - BCX) * s_b[B_ZOOM];
    y = (y - BCY) * s_b[B_ZOOM];
    *px = BCX + s_b[B_OX] + x * s_brot_c - y * s_brot_s;
    *py = BCY + s_b[B_OY] + x * s_brot_s + y * s_brot_c;
}

static void _eye_pos(int side, float *x, float *y)          // side -1 left, 1 right
{
    _at(BCX + side * BEX + s_b[B_EX] + s_b[side < 0 ? B_LX : B_RX], BEY + s_b[B_EY] + s_b[side < 0 ? B_LY : B_RY], x, y);
}

static inline void _soft(int x, int y, float d, uint8_t c)  // d: cells inside the edge
{
    x += s_dx;
    y += s_dy;
    if (d <= -.5f || (unsigned)x >= S || (unsigned)y >= S) {
        return;
    }
    uint8_t *p = s_c + y * S + x;
    if (d >= .5f || *p >= CELL_COLORS) {
        *p = c;
    } else {
        *p = _mixed(*p, c, (int)((d + .5f) * 8));
    }
}

static void _eyeball(int side, uint8_t c)
{
    float cx, cy, z = s_b[B_ZOOM], w = s_b[side < 0 ? B_WL : B_WR], h = s_b[side < 0 ? B_HL : B_HR];
    float v = MIN(fabsf(s_bv[B_EY] + s_bv[B_OY] + s_bv[side < 0 ? B_LY : B_RY]) * .012f, .3f);
    const float lt = s_b[B_LT], lb = s_b[B_LB], tilt = s_b[B_TILT];

    w = MAX(w * (1 - v * .6f), 3);          // fast up or down: long and thin
    h = MAX(h * (1 + v), 2.2f);
    _eye_pos(side, &cx, &cy);
    int r = (int)((MAX(w, h) + 2) * z * (s_brot_s * s_brot_s > .01f ? 1.3f : 1)) + 2;
    float m = MIN(w, h) / 3, bw = 1 / (w * 1.3f), bh = lb > .03f ? 1 / (h * 1.75f * lb) : 0, iw = 1 / w, ih = 1 / h, iz = 1 / z;
    const float hx = w * .34f, hy = -h * .42f, hw = w * .24f, hh = h * .2f;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            float X = (x * s_brot_c + y * s_brot_s) * iz, Y = (y * s_brot_c - x * s_brot_s) * iz;
            float p = fabsf(X) * iw, q = fabsf(Y) * ih;
            if (p > 1.1f || q > 1.3f) {
                continue;
            }
            float d = (1 - p * p * p - q * q * q) * m;
            if (lt > .01f || tilt != 0) {
                d = MIN(d, Y + h - 2 * h * lt + tilt * side * X * iw * h * .45f - fabsf(tilt) * h * .3f);
            }
            if (bh > 0) {
                float a = X * bw, b = (Y - h * 1.05f) * bh;
                d = MIN(d, (sqrtf(a * a + b * b) - 1) * h * lb * 1.2f);
            }
            if (lb < .3f && lt < .45f && fabsf(tilt) < .5f && h > 10 && fabsf(X - hx) < hw && fabsf(Y - hy) < hh) {
                d = -1;                     // the light in it
            }
            _soft((int)cx + x, (int)cy + y, d * z, c);
        }
    }
}

static void _bmouth(uint8_t c)
{
    float cx, cy, z = s_b[B_ZOOM], w = MAX(s_b[B_MW], 2), o = MAX(s_b[B_MO], 0), k = s_b[B_MC];
    _at(BCX + s_b[B_EX] * .6f + s_b[B_MX], BMY + s_b[B_EY] * .6f + s_b[B_MY], &cx, &cy);
    int rx = (int)((w + 3) * z) + 1, ry = (int)((fabsf(k) + o + 6) * z) + 1;
    if (fabsf(s_brot_s) > .05f) {
        rx = ry = MAX(rx, ry);
    }
    for (int y = -ry; y <= ry; y++) {
        for (int x = -rx; x <= rx; x++) {
            float X = (x * s_brot_c + y * s_brot_s) / z, Y = (y * s_brot_c - x * s_brot_s) / z, t = X / w;
            if (t * t >= 1) {
                continue;
            }
            float e = sqrtf(1 - t * t), mid = k * (.5f - t * t);
            float d = MIN(Y - mid + 2.2f + o * .3f * e, mid + 2.2f + o * e - Y);
            d = MIN(d, (1 - fabsf(t)) * w);
            if (d > 2.5f && o > 9) {        // the tongue
                float a = X / (w * .62f), b = (Y - mid - o * e * .95f) / (o * .5f);
                if (a * a + b * b < 1) {
                    _soft((int)cx + x, (int)cy + y, d * z, RED);
                    continue;
                }
            }
            _soft((int)cx + x, (int)cy + y, d * z, c);
        }
    }
}

static void _blush(void)
{
    int l = (int)(s_b[B_BLUSH] * 40);
    for (int s = -1; s <= 1 && l > 2; s += 2) {
        float x, y;
        _at(BCX + s * 78 + s_b[B_EX] * .8f, 138 + s_b[B_EY] * .8f, &x, &y);
        _disc(x, y, 17, 9, l, RED);
    }
}

static void _bface(void)
{
    _blush();
    _eyeball(-1, INK);
    _eyeball(1, INK);
    _bmouth(INK);
}

static bool _bblink(float n)        // two quick ones now and then
{
    int k = (int)n % 41, l = (int)n % 97;
    return k == 27 || l == 60 || l == 62;
}

static void _blinks(float n)
{
    if (_bblink(n)) {
        P(HL) = P(HR) = 2.5f;
        P(WL) = P(WR) = 21;
    }
}

static float _pop(float t)          // 0..1 with a swing beyond
{
    return t <= 0 ? 0 : 1 - expf(-t * .9f) * cosf(t * 1.7f);
}

static void _heart(float cx, float cy, float r, uint8_t c)
{
    int R = (int)(r * 1.3f) + 1;
    for (int y = -R; y <= R; y++) {
        for (int x = -R; x <= R; x++) {
            float X = fabsf(x / r), Y = -y / r + .15f, a = X * X + Y * Y - 1;
            Y -= X * .75f;                  // two leaning ovals
            a = X * X * 1.15f + Y * Y - 1;
            _soft((int)cx + x, (int)cy + y, -a * r * .5f, c);
        }
    }
}

static void _cone(float x0, float y0, float x1, float y1, float w0, float w1, uint8_t c)    // thick line, round
{
    int n = (int)(MAX(fabsf(x1 - x0), fabsf(y1 - y0)) / 2) + 1;
    n = MIN(n, 160);
    for (int i = 0; i <= n; i++) {
        float t = i / (float)n, w = w0 + (w1 - w0) * t;
        _disc(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w, w, 64, c);
    }
}

static void _twinkle(float x, float y, float t, int kind)     // t 0..1: grows, turns, goes out
{
    if (t <= 0 || t >= 1) {
        return;
    }
    float r = 13 * sinf(t * 3.1416f), a = t * 1.6f + kind;
    for (int i = 0; i < 4; i++) {
        float w = a + i * 1.5708f;
        _cone(x, y, x + cosf(w) * r, y + sinf(w) * r, r * .28f, 0, kind % 3 ? INK : RED);
    }
}

// ---- while nothing happens: acts of 44 steps each ----

#define ACT         44
#define ACTS        9

static void _act_fly(float t)       // a fly, and what a tongue is good for
{
    float a = t * .5f, x = 115 + 84 * _wave(t, 19) + 8 * sinf(a * 5), y = 72 + 38 * _wave(t + 4, 13) + 6 * cosf(a * 7);
    const float hit = 27;
    if (t > hit - 3) {
        float k = _ease((t - hit + 3) / 3);     // it rests, big mistake
        x += (176 - x) * k;
        y += (48 - y) * k;
    }
    float reach = t < hit ? 0 : t < hit + 1.5f ? _ease((t - hit) / 1.5f) : 1 - _ease((t - hit - 2.2f) / 1.6f);
    if (t < 33) {
        P(EX) = (x - 115) * .17f;
        P(EY) = (y - 100) * .15f;
    }
    P(LT) = t > 19 && t < hit ? .3f : 0;        // takes aim
    P(MW) = t > 19 && t < 32 ? 11 : 25;
    P(MO) = t > hit - .5f && t < 31.5f ? 12 : t > 32 && t < 37 && (int)t % 2 ? 8 : 0;
    P(LB) = t > 32 && t < 41 ? .8f : 0;
    _bface();
    if (reach > 0) {
        float mx, my, ex, ey;
        _at(BCX + s_b[B_EX] * .6f, BMY + s_b[B_EY] * .6f + 4, &mx, &my);
        ex = mx + (176 - mx) * reach;
        ey = my + (48 - my) * reach;
        _cone(mx, my, ex, ey, 5, 4, RED);
        _disc(ex, ey, 7, 7, 64, RED);
        if (t > hit + 1.5f) {
            x = ex;
            y = ey;
        }
    }
    if (t < hit + 3.6f) {
        _disc(x, y - 2, 9, 8, 64, BG);
        _disc(x, y, 4, 3, 64, INK);
        int w = (int)(t * 4) % 2 && t < hit ? 5 : 1;
        _line2(x - 1, y - 2, x - 6, y - 3 - w, 2, INK);
        _line2(x + 1, y - 2, x + 6, y - 3 - w, 2, INK);
    }
}

static void _act_sneeze(float t)    // the eyes do not stay where they are
{
    float in = t < 18 ? .5f + .5f * _wave(t, 9) : 0;
    P(LT) = in * .5f;
    P(TILT) = -in * .7f;
    P(MO) = in * 12;
    P(MW) = 12;
    P(OY) = -in * 8;
    if (t >= 18 && t < 20) {
        P(OY) = 12;
        P(MO) = 22;
        P(MW) = 34;
        P(HL) = P(HR) = 6;
    } else if (t >= 20 && t < 33) {             // off they go, bounce, roll about
        float k = t - 20, r = expf(-k * .12f);
        P(LX) = -(18 + 26 * fabsf(cosf(k * .8f)) * r);
        P(RX) = 18 + 26 * fabsf(cosf(k * .7f)) * r;
        P(LY) = MIN(96, k * k * 7);
        P(RY) = MIN(92, k * k * 5);
        P(MO) = 8;
        P(MW) = 9;
        P(MC) = 0;
        _eyes_wh(18, k < 4 ? 30 : 18);
    } else if (t >= 33) {                       // back, first the wrong way round
        P(LX) = t < 37 ? 2 * BEX : 0;
        P(RX) = t < 37 ? -2 * BEX : 0;
        P(LY) = t >= 36.6f && t < 38 ? -30 : 0;
        P(RY) = t >= 36.6f && t < 38 ? 26 : 0;
        P(MC) = t > 38 ? 11 : 0;
    }
    if (t >= 18 && t < 25) {
        for (int i = 0; i < 26; i++) {
            float a = .35f + (_rnd(i) % 100) * .0245f, v = 14 + _rnd(i + 90) % 16, k = t - 18;
            _disc(115 + cosf(a) * v * k, 160 + sinf(a) * v * k * .6f + k * k, 3 - k * .3f, 3 - k * .3f, 64, INK);
        }
    }
    _bface();
}

static void _act_glass(float t)     // comes close, breathes on the glass; somebody draws in the mist
{
    float in = _ease(t / 6) - _ease((t - 38) / 5), fog = _ease((t - 7) / 5) - _ease((t - 34) / 6);
    P(ZOOM) = 1 + .42f * in;
    P(OY) = -18 * in;
    P(MO) = t > 7 && t < 14 ? 15 : 0;
    P(MW) = t > 6 && t < 14 ? 11 : 25;
    P(EY) = t > 14 && t < 34 ? 9 : 0;
    P(EX) = t > 14 && t < 34 ? 7 * _wave(t - 14, 20) : 0;
    P(LB) = t > 30 ? .8f : 0;
    _bface();
    if (fog > 0) {
        _disc(115, 172, 88 * fog, 44 * fog, (int)(46 * fog), CELL_DIM);
        for (int i = 0; i < 64; i++) {          // a heart, line by line
            float a = i * 6.2832f / 64, s = sinf(a);
            if (i / 64.0f < (t - 15) / 15) {
                float x = 115 + 28 * s * s * s, y = 170 - 1.75f * (13 * cosf(a) - 5 * cosf(2 * a) - 2 * cosf(3 * a) - cosf(4 * a));
                _disc(x, y, 3.5f, 3.5f, 64, t > 31 ? RED : BG);
            }
        }
    }
}

static void _act_juggle(float t)    // throws its eyes from side to side
{
    float k = t < 6 ? 0 : MIN((t - 6) / 7, 4);
    int i = (int)k;
    float u = k - i, x = _ease(u) * 2 * BEX, up = sinf(u * 3.1416f);
    bool odd = i % 2;
    P(LX) = s_b[B_LX] = odd ? 2 * BEX - x : x;
    P(RX) = s_b[B_RX] = odd ? x - 2 * BEX : -x;
    P(LY) = s_b[B_LY] = (odd ? 22 : -52) * up;
    P(RY) = s_b[B_RY] = (odd ? -52 : 22) * up;
    s_bv[B_LX] = s_bv[B_RX] = s_bv[B_LY] = s_bv[B_RY] = 0;
    P(MW) = t > 5 && t < 34 ? 9 : 25;
    P(MO) = t > 5 && t < 34 ? 6 : 0;
    P(MC) = t > 5 && t < 34 ? 0 : 14;
    P(MX) = t > 5 && t < 34 ? (odd ? -12 : 12) * up : 0;
    P(LB) = t > 35 ? .8f : 0;
    _bface();
    if (t > 34 && t < 42) {
        _twinkle(30, 40, (t - 34) / 8, 1);
        _twinkle(200, 40, (t - 35) / 8, 2);
    }
}

static void _act_yawn(float t)
{
    float k = _ease((t - 6) / 7) - _ease((t - 22) / 5);
    P(MO) = 46 * k;
    P(MW) = 25 - 5 * k;
    P(MY) = -8 * k;
    P(MC) = 11 * (1 - k);
    P(LT) = t < 6 ? .35f : .5f * k + (t > 27 ? .3f : 0);
    P(LB) = .45f * k;
    P(OY) = -6 * k;
    P(ROT) = .05f * k;
    _bface();
    if (k > .8f || (t > 22 && t < 30)) {
        float y = 118 + MAX(0, t - 20) * 6;
        _disc(202, y, 4, 6, 64, INK);
    }
}

static void _act_whistle(float t)
{
    P(MW) = 7;
    P(MO) = 5 + 2 * _wave(t, 5);
    P(MC) = 0;
    P(MX) = 14 * _wave(t, 22);
    P(EX) = 8 * _wave(t, 22);
    P(EY) = -5;
    P(ROT) = .09f * _wave(t, 22);
    P(LT) = .18f;
    _bface();
    for (int i = 0; i < 4; i++) {
        float k = fmodf(t + i * 11, 44);
        if (k < t) {
            int x = (int)(135 + k * 2 + 6 * _wave(k, 9)), y = (int)(146 - k * 2.9f), z = k < 6 ? 2 : 3;
            for (int e = 0; e < 4; e++) {
                _icon(s_note, x + (e % 2 ? 2 : -2), y + (e / 2 ? 2 : -2), BG, z);
            }
            _icon(s_note, x, y, i % 2 ? RED : INK, z);
        }
    }
}

static void _act_gum(float t)       // chews, blows, and ..
{
    float r = t < 9 ? 0 : t < 28 ? 4 + 66 * _ease((t - 9) / 19) * (1 + .03f * _wave(t, 3)) : 0;
    if (t < 9) {
        P(MW) = (int)t % 2 ? 14 : 20;
        P(MC) = (int)t % 2 ? 0 : 6;
    } else if (t < 28) {
        P(MW) = 6;
        P(MC) = 0;
        _eyes_wh(18 + r * .05f, 27 + r * .06f);
        P(EY) = 6;
        P(LX) = r * .22f;
        P(RX) = -r * .22f;                      // squints at it
    } else if (t < 38) {
        _eyes_wh(18, (int)t % 3 ? 27 : 3);
        P(MW) = 10;
        P(MC) = -4;
    } else {
        P(LB) = .8f;
        P(MC) = 14;
    }
    _bface();
    if (r > 0) {
        _disc(115, 158, r, r, 64, RED);
        _disc(115 - r * .4f, 158 - r * .45f, r * .16f, r * .12f, 64, INK);
    } else if (t >= 28) {
        float k = t - 28, melt = MAX(0, k - 2) * 5;
        for (int i = 0; i < 12 && k < 3; i++) {
            float a = i * .5236f, R = 60 + k * 16;
            _line2(115 + cosf(a) * R, 140 + sinf(a) * R, 115 + cosf(a) * (R + 12), 140 + sinf(a) * (R + 12), 3, RED);
        }
        for (int i = 0; i < 9 && k < 11; i++) { // hangs in its face
            float x = 38 + _rnd(i + 3) % 154, y = 62 + _rnd(i + 40) % 100, s = (6 + _rnd(i + 7) % 9) * MIN(1, (11 - k) / 5);
            _disc(x, y, s, s * .8f, 64, RED);
            _r((int)(x - s * .3f), (int)y, (int)(s * .6f) + 1, (int)(melt * s / 14), RED);
        }
    }
}

static void _act_pointer(float t)   // the mouse pointer sits down on its nose
{
    float k = _ease(t / 12), out = _ease((t - 32) / 6);
    float x = 205 - 90 * k + 30 * sinf(k * 6) * (1 - k) + 130 * out, y = 20 + 92 * k - 100 * out + 2 * _wave(t, 8);
    float look = t < 12 ? 1 - k * .5f : 0;
    P(EX) = (x - 115) * .12f * look;
    P(EY) = t < 32 ? (y - 92) * .14f : -8;
    if (t > 12 && t < 32) {
        P(LX) = 13;
        P(RX) = -13;
        P(MW) = 9;
        P(MC) = 0;
        P(EY) = 7;
        P(ROT) = .07f * _wave(t, 10);
    }
    if (t >= 32) {
        P(MO) = 7;
        P(MW) = 9;
        P(MC) = 0;
        _eyes_wh(19, 30);
        P(EX) = 9;
    }
    _bface();
    _icon(s_ptr, (int)x - 4, (int)y, BG, 4);
    _icon(s_ptr, (int)x - 2, (int)y + 2, t < 12 || t > 32 ? INK : RED, 3);
}

static void _act_look(float t)      // around, then straight at you
{
    static const int8_t p[6][2] = {{-14, 0}, {-14, -8}, {14, -6}, {14, 5}, {0, 7}, {0, 0}};
    const int8_t *q = p[MIN((int)(t / 7), 5)];
    P(EX) = q[0];
    P(EY) = q[1];
    P(HL) = q[0] < 0 ? 29 : 25;                 // the near one is bigger
    P(HR) = q[0] > 0 ? 29 : 25;
    P(ROT) = q[0] * .004f;
    P(LB) = t > 36 ? .8f : 0;
    P(MC) = t > 36 ? 15 : 9;
    if (t > 34.5f && t < 36) {
        _eyes_wh(21, 3);
    }
    _bface();
}

static void _bidle(float n, const mac_in_t *in)
{
    static void (*const act[ACTS])(float) = {_act_look, _act_fly, _act_sneeze, _act_pointer, _act_gum, _act_juggle, _act_glass, _act_yawn, _act_whistle};
    int slot = (int)(n / ACT);
    float t = n - slot * ACT;

    P(OY) = 1.5f * _wave(n, 24);                // breathes
    if (in->gaze) {
        P(EX) = in->gx * 17;
        P(EY) = in->gy * 13;
        P(ROT) = in->gx * .05f;
        P(HL) = 27 - in->gx * 3;
        P(HR) = 27 + in->gx * 3;
        _blinks(n);
        _bface();
        return;
    }
    _blinks(n);
    act[slot % 2 ? 1 + (s_bvisit * 3 + slot / 2) % (ACTS - 1) : 0](t);   // an act, a pause, an act ..
}

// ---- states ----

static void _bboot(float n)         // a tube lights up, two drops swing up and hatch
{
    if (n < 7) {
        float w = n < 2 ? 3 : 3 + 100 * _ease((n - 2) / 4);
        _r((int)(115 - w), 117, (int)(2 * w), 3, INK);
        _disc(115, 118, 5 - n * .3f, 5 - n * .3f, 64, INK);
        _eyes_wh(3, 3);
        P(LX) = BEX;
        P(RX) = -BEX;
        P(MW) = 2;
        P(LY) = P(RY) = 26;
        return;
    }
    if (n < 13) {
        _eyes_wh(9, 9);
        P(MW) = 2;
    } else if (n < 22) {
        _eyes_wh(20, 3);
        P(MW) = 8;
        P(MC) = 0;
    } else if (n < 26) {                        // one eye first
        P(HR) = 3;
        P(MW) = 8;
        P(MC) = 0;
        P(EX) = -6;
    } else if (n < 31) {
        _eyes_wh(18, 27);
        P(EX) = n < 28 ? 10 : -10;
        P(MW) = 10;
        P(MC) = 0;
    } else {
        P(LB) = .8f;
        P(MC) = 16;
        P(MO) = 10;
        P(OY) = -6 * fabsf(_wave(n, 8));
    }
    _bface();
    for (int i = 0; i < 4 && n > 31; i++) {
        _twinkle(28 + i * 58, 34 + i % 2 * 160, fmodf(n + i * 5, 16) / 12, i);
    }
}

static void _reel(float cx, float cy, float roll, float turn, float open)
{
    _disc(cx, cy, 34, 34 * open, 64, INK);
    if (open < .5f) {
        return;
    }
    _disc(cx, cy, 31, 31, 64, BG);
    _disc(cx, cy, roll, roll, 64, INK);         // the tape on it
    _ring(cx, cy, roll - 3, 1, CELL_DIM);
    _disc(cx, cy, 11, 11, 64, BG);
    for (int i = 0; i < 3; i++) {
        float a = turn + i * 2.0944f;
        _line2(cx + cosf(a) * 10, cy + sinf(a) * 10, cx + cosf(a) * 4, cy + sinf(a) * 4, 4, INK);
    }
}

static void _blisten(float n, const mac_in_t *in)   // records every word
{
    static float turn;                          // keeps turning when the voice changes its speed
    static float last;
    float loud = in->level ? MAX(in->level[0], in->level[1]) : .35f + .35f * fabsf(_wave(n, 11));
    float dt = n - last, k = _pop(n * .8f), t = fmodf(n, 160) / 160;
    turn = dt > 0 && dt < 3 ? turn + dt * (.18f + loud * .9f) : n * .4f;
    last = n;

    float open = _bblink(n) ? .1f : 1, y = 86 - loud * 5;
    float l = 27 - 9 * t, r = 18 + 9 * t;
    _rope(66 - 24, y + 24, 104, 151, 3, 2, CELL_DIM);       // the tape runs past the mouth
    _rope(126, 151, 164 + 24, y + 24, 3, 2, CELL_DIM);
    _reel(66 + (1 - k) * 30, y, l, turn, open);
    _reel(164 - (1 - k) * 30, y, r, turn * l / r, open);
    int o = 4 + (int)(loud * 12);
    _cham(103, 147, 25, 6 + o, INK);
    _cham(107, 150, 17, o, loud > .15f ? RED : BG);
    for (int i = 0; i < 95; i++) {              // what it hears, from the middle outwards
        int d = abs(i - 47);
        float a = in->level ? in->level[MIN(d * FACE_LEVELS / 48, FACE_LEVELS - 1)] : loud * (1 - d / 60.0f);
        int h = 1 + (int)(15 * a * fabsf(sinf(i * .9f + n * 1.1f) * sinf(i * .31f - n * .5f)));
        _r(20 + i * 2, 198 - h, 1, 2 * h, INK);
    }
    if ((int)(n / 4) % 2) {
        _disc(115, 34, 5, 5, 64, RED);
    }
}

static void _gear(float cx, float cy, float r, int teeth, float a, uint8_t c)
{
    for (int i = 0; i < teeth; i++) {
        float w = a + i * 6.2832f / teeth;
        _cone(cx + cosf(w) * r * .8f, cy + sinf(w) * r * .8f, cx + cosf(w) * (r + 4), cy + sinf(w) * (r + 4), 5, 3, c);
    }
    _disc(cx, cy, r, r, 64, c);
}

static void _bthink(float n)        // the works behind the face; now and then something is stuck
{
    float c = fmodf(n, 44), stuck = c > 30 && c < 38 ? 1 : 0, u = floorf(n / 44) * 36 + (c < 30 ? c : c < 38 ? 30 : c - 8);
    float a = u * .16f, sh = stuck ? 2 * ((int)(n * 3) % 2) - 1 : 0, k = _pop(n * .8f);

    for (int i = 0; i < 5; i++) {               // steam
        float t = fmodf(n * .8f + i * 4, 20) / 20;
        _disc(115 + (i - 2) * 9 + 8 * _wave(n + i * 5, 17), 62 - t * 46, 3 + 9 * t, 3 + 8 * t, (int)((1 - t) * (stuck ? 60 : 34)), stuck ? RED : INK);
    }
    _gear(62 + sh, 92, 30 * k, 11, a, INK);
    _gear(168 + sh, 92, 30 * k, 11, -a + .285f, INK);
    _gear(115, 92 + sh, 13 * k, 6, -a * 11 / 6 + .1f, CELL_DIM);
    _disc(115, 92 + sh, 4, 4, 64, BG);
    for (int s = -1; s <= 1; s += 2) {          // pupils look at each other when it is stuck
        float x = 115 + s * 53 + sh, dx = stuck ? -s * 7 : 6 * _wave(n, 40), h = _bblink(n) ? 2 : 13;
        _disc(x + dx, 92, 9, h, 64, BG);
        if (h > 5) {
            _r((int)(x + dx) + 1, 83, 4, 5, INK);
        }
    }
    if (stuck) {
        for (int i = 0; i < 11; i++) {
            _r(93 + i * 4, 158 + ((i + (int)(n * 2)) % 2) * 4, 5, 4, INK);
        }
    } else {                                    // bites its lip; the works drive a bar
        _cham(80, 156, 70, 12, INK);
        _cham(82, 158, 66, 8, BG);
        for (int i = 0; i < 8; i++) {
            int x = (int)(i * 9 + u * 1.5f) % 72;
            _r(83 + x, 160, MIN(5, MAX(0, 64 - x)), 4, INK);
        }
    }
}

static void _btalk(float n, const mac_in_t *in)
{
    static const uint8_t open[10] = {4, 15, 7, 20, 3, 13, 23, 6, 17, 9}, width[10] = {24, 19, 25, 17, 21, 26, 18, 13, 22, 25};
    int i = (int)(n * 1.15f), k = (i + (i >> 3) + (i >> 4)) % 10;
    bool pause = i % 23 > 20;                   // takes a breath

    P(MO) = pause ? 0 : open[k];
    P(MW) = width[k];
    P(MC) = 7;
    P(OY) = pause ? 0 : -open[k] * .18f;
    P(EX) = 8 * _wave(n, 47) + in->gx * 10;
    P(EY) = 3 * _wave(n, 31) + in->gy * 8;
    P(ROT) = .045f * _wave(n, 37);
    P(HL) = 27 + (open[k] - 10) * .2f;
    P(HR) = 27 + (open[(k + 3) % 10] - 10) * .2f;
    P(BLUSH) = .35f;
    switch (in->mood) {
        case FACE_HAPPY: case FACE_LAUGH: case FACE_PET:    P(LB) = .8f; P(BLUSH) = .8f; break;
        case FACE_LOVE: case FACE_SHY:                      P(LB) = .3f; P(BLUSH) = 1.2f; break;
        case FACE_SAD: case FACE_CRY:                       P(TILT) = -.9f; P(MC) = -5; break;
        case FACE_ANGRY:                                    P(TILT) = .9f; P(MC) = -4; P(BLUSH) = 0; break;
        case FACE_SHOCK:                                    _eyes_wh(20, 31); break;
        case FACE_COOL:                                     P(LT) = .4f; break;
        case FACE_WINK:                                     if ((int)n % 30 < 9) P(HR) = 3; break;
        default: break;
    }
    if (_bblink(n) && P(LB) < .4f) {
        _eyes_wh(21, 3);
    }
    _bface();
    if (!pause && open[k] > 12) {               // the voice leaves the mouth
        for (int s = -1; s <= 1; s += 2) {
            for (int j = -1; j <= 1; j++) {
                float a = j * .5f, r = 38 + open[k] * .5f, x, y, X, Y;
                _at(BCX + s * cosf(a) * r, BMY + 5 + sinf(a) * r, &x, &y);
                _at(BCX + s * cosf(a) * (r + 9), BMY + 5 + sinf(a) * (r + 9), &X, &Y);
                _line2(x, y, X, Y, 3, j ? CELL_DIM : INK);
            }
        }
    }
}

static void _confetti(float n, int count)
{
    for (int i = 0; i < count; i++) {
        uint32_t r = _rnd(i + 11);
        float y = fmodf(n * (3.2f + r % 7 * .5f) + r % 260, 260) - 15, x = r / 260 % 230 + 9 * _wave(n + i * 3, 17);
        int f = (int)(n + i) % 4;               // turns over
        _r((int)x, (int)y, f % 2 ? 3 : 6, f == 3 ? 2 : 6, i % 3 ? INK : RED);
    }
}

static void _bhappy(float n)        // on a trampoline, one eye after the other
{
    float a = fabsf(_wave(n, 14)), b = fabsf(_wave(n + 2, 14));
    _confetti(n, 22);
    P(LB) = .8f;
    P(LY) = 10 - 26 * a;
    P(RY) = 10 - 26 * b;
    P(HL) = 21 + 9 * a;
    P(HR) = 21 + 9 * b;
    P(WL) = 23 - 5 * a;
    P(WR) = 23 - 5 * b;
    P(MO) = 12 + 9 * a;
    P(MC) = 14;
    P(MW) = 30;
    P(MY) = 6 - 8 * a;
    P(BLUSH) = 1;
    P(ROT) = .05f * _wave(n, 28);
    _bface();
}

static const char *const s_sheep[] = {
    "...####.......", ".########.##..", "#############.", "##############", "############.#", "###########...", ".#########....",
    "..#.#..#.#....", "..#.#..#.#....", NULL};

static void _bsleep(float n)        // counts sheep, with a bubble at its nose
{
    float br = _wave(n, 34), b = 9 + 8 * br, c = fmodf(n, 52);
    for (int s = -1; s <= 1; s += 2) {
        for (int i = -20; i <= 20; i++) {
            float y = 100 + br * 2 + 7 * (1 - i * i / 400.0f);
            _r(115 + s * BEX + i, (int)y, 1, 4, INK);
        }
        for (int i = -1; i <= 1; i++) {         // lashes
            _line2(115 + s * BEX + i * 11, 107 + br * 2, 115 + s * BEX + i * 14, 113 + br * 2, 2, INK);
        }
    }
    P(MW) = 7;
    P(MO) = 3 + 3 * br;
    P(MC) = 0;
    P(MY) = br * 2;
    _bmouth(INK);
    if ((int)n % 136 > 130) {                   // pop
        for (int i = 0; i < 8; i++) {
            float a = i * .785f;
            _line2(132 + cosf(a) * 12, 138 + sinf(a) * 12, 132 + cosf(a) * 18, 138 + sinf(a) * 18, 2, INK);
        }
    } else {
        _ring(128 + b * .7f, 140 - b * .5f, b, 2, INK);
        _r((int)(128 + b * .3f), (int)(140 - b), 3, 4, INK);
    }
    for (int i = 0; i < 2; i++) {               // over one eye, over the other
        float t = c - i * 3 * 4.3f, x = -34 + t * 7.4f, y;
        float h = fmodf(MAX(x + 34, 0), 98) / 98;
        y = 74 - 34 * 4 * h * (1 - h);
        if (t > 0 && x < 240) {
            _icon(s_sheep, (int)x, (int)y, INK, 2);
            _r((int)x + 23, (int)y + 4, 2, 2, BG);
        }
    }
    for (int i = 0; i < 3; i++) {
        float k = fmodf(n + i * 16, 48);
        _icon(s_z, 176 + (int)(k * .6f + 3 * _wave(k, 18)), 66 - (int)k, INK, 1 + (int)k / 18);
    }
}

static void _boff(float n)          // a plug and a socket look for each other
{
    float c = fmodf(n, 46), go = _ease(c / 8) - _ease((c - 21) / 5);
    float miss = c < 14 ? 16 * _wave(c, 14) : 16 * _ease((c - 13) / 2);
    bool bump = c > 17 && c < 23;
    float jolt = bump ? 3 * ((int)(n * 3) % 2) : 0, sad = _ease((c - 26) / 4);
    float px = 62 + 27 * go - jolt, py = 92 - miss * go + 6 * sad, sx = 172 - 22 * go + jolt, sy = 92 + miss * .6f * go + 6 * sad;

    _rope(px - 20, py + 4, 62, 178, 24, 4, CELL_DIM);       // both cords end in the mouth
    _rope(sx + 25, sy + 4, 168, 178, 24, 4, CELL_DIM);
    P(MC) = -12;
    P(MW) = 52;
    P(MY) = 20;
    s_b[B_MW] = MAX(s_b[B_MW], 30);
    _bmouth(CELL_DIM);
    // the plug
    _cham((int)px - 24, (int)py - 20, 38, 40, INK);
    _cham((int)px - 32, (int)py - 8, 12, 17, INK);
    _r((int)px + 14, (int)py - 13, 15, 6, INK);
    _r((int)px + 14, (int)py + 7, 15, 6, INK);
    // the socket
    _disc(sx, sy, 26, 28, 64, INK);
    _r((int)sx - 20, (int)sy - 13, 13, 6, BG);
    _r((int)sx - 20, (int)sy + 7, 13, 6, BG);
    // each has an eye for the other
    int h = _bblink(n) || (sad > .5f && c < 34) ? 2 : 13;
    float ly = MAX(-8, MIN(8, miss * go * .5f));
    _r((int)px - 5, (int)(py - h / 2 - ly), 7, h, BG);
    _r((int)sx + 3, (int)(sy - h / 2 + ly), 7, h, BG);
    if (bump) {
        for (int i = 0; i < 7; i++) {
            float a = i * .9f + n, r = 10 + (int)(n * 4 + i * 3) % 12;
            _line2(119 + cosf(a) * 6, 92 + sinf(a) * 6, 119 + cosf(a) * r, 92 + sinf(a) * r, 3, RED);
        }
    }
    if (sad > 0 && c < 44) {
        _icon(s_wifix, 104, 32 - (int)(2 * _wave(n, 8)), RED, 2);
    } else {
        static const char *const ring[] = {"..#######..", ".#.......#.", "#..#####..#", "..#.....#..", "....###....", "...#...#...", ".....#.....", ".....#.....", NULL};
        _icon(ring, 104, 32, (int)(n / 3) % 2 ? INK : CELL_DIM, 2);
    }
}

// ---- emotions ----

static void _bwink(float n)
{
    float c = fmodf(n, 26);
    bool shut = c > 5 && c < 15;
    P(ROT) = shut ? .16f : -.04f;
    P(HR) = shut ? 3.5f : 27;
    P(WR) = shut ? 24 : 18;
    P(HL) = shut ? 31 : 27;
    P(MX) = shut ? 8 : 0;
    P(MC) = 15;
    P(MO) = shut ? 9 : 0;
    P(BLUSH) = shut ? 1 : .4f;
    _bface();
    if (c > 5.5f && c < 20) {                   // a star jumps out
        float k = (c - 5.5f) / 14.5f, x = 166 + 40 * k, y = 80 - 130 * k + 170 * k * k;
        for (int i = 1; i < 5; i++) {
            float q = MAX(0, k - i * .035f);
            _disc(166 + 40 * q, 80 - 130 * q + 170 * q * q, 4 - i * .7f, 4 - i * .7f, 64, CELL_DIM);
        }
        _icon(s_star, (int)x - 10, (int)y - 10, RED, 4);
    }
}

static void _blove(float n)         // lub-dub
{
    float c = fmodf(n, 9), beat = expf(-c * .9f) + .7f * expf(-fabsf(c - 2.4f) * 1.3f), k = _pop(n * .7f);
    for (int i = 0; i < 9; i++) {
        float t = fmodf(n * .55f + i * 5.3f, 46) / 46;
        _heart(20 + _rnd(i + 5) % 190 + 8 * _wave(n + i * 7, 19), 240 - 260 * t, 4 + i % 3 * 2, i % 3 ? RED : CELL_DIM);
    }
    P(BLUSH) = 1.3f;
    P(MC) = 14;
    P(ROT) = .06f * _wave(n, 36);
    P(OY) = -4 * beat;
    float kiss = fmodf(n, 36);
    if (kiss > 20 && kiss < 27) {
        P(MW) = 7;
        P(MO) = 7;
        P(MC) = 0;
    }
    _blush();
    _bmouth(INK);
    for (int s = -1; s <= 1; s += 2) {
        float x, y, r = (25 + 7 * beat) * k;
        _eye_pos(s, &x, &y);
        _heart(x, y, r, RED);
        _disc(x + r * .42f, y - r * .42f, r * .16f, r * .2f, 64, INK);
    }
    if (kiss > 24) {
        float t = (kiss - 24) / 12;
        _heart(115 + 22 * _wave(kiss, 14), 158 + 10 * t, 5 + 40 * t * t, RED);
    }
}

static void _chevron(int side, float open)      // > <
{
    float x, y, X, Y, u, v;
    _eye_pos(side, &x, &y);
    float cx = BCX + side * BEX + s_b[B_EX], cy = BEY + s_b[B_EY];
    _at(cx - side * 15, cy, &x, &y);
    _at(cx + side * 15, cy - 15 * open, &X, &Y);
    _at(cx + side * 15, cy + 15 * open, &u, &v);
    _cone(x, y, X, Y, 4, 4, INK);
    _cone(x, y, u, v, 4, 4, INK);
}

static void _blaugh(float n)        // until it falls over
{
    float c = fmodf(n, 52), j = fabsf(_wave(n, 4));
    P(MO) = 34 + 12 * j;
    P(MW) = 40;
    P(MC) = 8;
    P(MY) = -14;
    P(EY) = -8 * j;
    P(BLUSH) = 1;
    P(ROT) = .12f * _wave(n, 11);
    if (c > 30 && c < 46) {                     // rolls once around
        s_b[B_ROT] = P(ROT) = 6.2832f * _ease((c - 30) / 16);
        s_bv[B_ROT] = 0;
        P(OX) = 26 * sinf((c - 30) / 16 * 6.2832f);
        s_brot_s = sinf(s_b[B_ROT]);
        s_brot_c = cosf(s_b[B_ROT]);
    } else if (c >= 46 && c < 47) {
        s_b[B_ROT] = 0;
    }
    _blush();
    _chevron(-1, .9f - .3f * j);
    _chevron(1, .9f - .3f * j);
    _bmouth(INK);
    for (int s = -1; s <= 1 && c < 30; s += 2) {
        for (int i = 0; i < 3; i++) {
            float t = fmodf(n + i * 3, 9);
            _disc(115 + s * (72 + t * 6), 84 - t * 9 + t * t * 1.8f, 4, 5, 64, INK);
        }
    }
}

static void _bshock(float n)        // the eyes jump out on springs, the jaw falls to the floor
{
    float k = _pop(n * .9f), out = 1 + .5f * k + .05f * _wave(n, 5);
    if (n > 24) {
        out = 1.1f + .4f * expf(-(n - 24) * .15f);
    }
    for (int s = -1; s <= 1; s += 2) {
        float x = 115 + s * (BEX + 6 * k), y = 84 - 12 * k + (s > 0 ? 3 : -3) * _wave(n, 6);
        for (int i = 0; i < 6; i++) {           // coils
            float t = i / 5.0f;
            _ring(115 + s * (BEX - 14) + (x - 115 - s * (BEX - 14)) * t, 122 + (y - 122) * t, 9 + 5 * t, 2, CELL_DIM);
        }
        _disc(x, y, 24 * out, 25 * out, 64, INK);
        _disc(x + _wave(n * 3, 5), y, 7, 8, 64, BG);
        _disc(x + 3, y - 3, 2.5f, 2.5f, 64, INK);
    }
    float jaw = 44 * _pop(n * .7f - 1);
    P(MW) = 17;
    _disc(115, 160 + jaw * .5f, 16, MAX(5, 8 + jaw * .6f), 64, INK);
    _disc(115, 160 + jaw * .5f, 11, MAX(1, 3 + jaw * .6f), 64, BG);
    _disc(115, 163 + jaw * .95f, 9, 6, 64, RED);
    for (int i = 0; i < 3 && n > 1; i++) {
        _icon(s_bang, 106 + (i - 1) * 24, 14 + abs(i - 1) * 6 - (int)(3 * fabsf(_wave(n + i, 6))), RED, i == 1 ? 5 : 4);
    }
}

static void _fingers(float x, float y, int side, float part)    // a glove from below; part: how far the fingers are open
{
    for (int e = 0; e < 2; e++) {               // first the dark edge
        float g = e ? 0 : 3;
        uint8_t c = e ? INK : BG;
        for (int i = 0; i < 3; i++) {
            float a = (i - 1) * (.1f + .42f * part), X = x + (i - 1) * 17;
            for (int k = 0; k < 2; k++) {       // each finger with its own edge
                _cone(X, y, X + sinf(a) * 36, y - cosf(a) * 36, 10 - k * 3 + g, 10 - k * 3 + g, k ? c : BG);
            }
        }
        _cone(x - side * 22, y + 18, x - side * 40, y - 2 - 6 * part, 8 + g, 7 + g, c);
        _disc(x, y + 14, 29 + g, 23 + g, 64, c);
    }
    _r((int)x - 23, (int)y + 40, 46, 9, INK);   // the cuff
    _r((int)x - 17, (int)y + 52, 34, 200, CELL_DIM);
    for (int i = -1; i <= 1; i++) {
        _r((int)x + i * 11 - 1, (int)y + 14, 2, 10, BG);
    }
}

static void _bshy(float n)          // hides behind its hands, but looks
{
    float c = fmodf(n, 56), up = _ease(c / 6) - _ease((c - 46) / 6), peek = c > 18 && c < 30 ? _ease((c - 18) / 3) : c >= 30 && c < 33 ? 1 - (c - 30) / 3 : 0;
    P(BLUSH) = 1.5f;
    P(MW) = 13;
    P(MC) = 8;
    P(MX) = 5 * _wave(n, 16);
    P(EX) = peek > .1f ? 0 : c < 6 ? -10 : 6;
    P(EY) = peek > .1f ? 0 : 6;
    P(LT) = peek > .1f ? 0 : .3f;
    P(ROT) = .05f * _wave(n, 22);
    _bface();
    if (up > 0) {
        for (int s = -1; s <= 1; s += 2) {
            _fingers(115 + s * (BEX + 2), 112 + 170 * (1 - up), s, s < 0 ? peek * .6f : peek);
        }
    }
    for (int i = 0; i < 3; i++) {               // it steams
        float t = fmodf(n + i * 7, 21) / 21;
        _disc(115 + (i - 1) * 40 + 6 * _wave(n + i * 9, 13), 40 - 34 * t, 4 + 5 * t, 3 + 5 * t, (int)(44 * (1 - t)), RED);
    }
}

static void _bcool(float n)         // the glasses come down, of course in steps
{
    float c = MIN(n, 400);
    int y = c < 14 ? -40 + (int)(c / 2) * 18 : 74;
    float k = c < 14 ? 0 : _pop((c - 14) * .9f);
    P(LT) = c < 14 ? .1f : .3f;
    P(EY) = c < 14 ? -8 : 0;
    P(MC) = 3;
    P(MW) = 23;
    P(MX) = 7;
    P(OY) = c >= 14 && c < 15 ? 8 : 0;
    P(ROT) = c > 15 ? -.05f + .05f * _wave(n, 24) : 0;
    _bface();
    float mx, my;
    _at(BCX + s_b[B_MX] + 22, BMY - 5, &mx, &my);
    _cone(mx - 4, my + 4, mx + 5, my - 6, 2, 2, INK);       // one corner up
    y += (int)(6 * (1 - k)) + (int)s_b[B_OY];
    _r(20, y, 190, 8, INK);
    for (int s = -1; s <= 1; s += 2) {
        for (int j = 0; j < 9; j++) {           // steps
            int w = 74 - (j > 4 ? (j - 4) * 9 : 0);
            _r(115 + s * BEX - w / 2, y + 4 + j * 5, w, 5, INK);
        }
        float g = fmodf(n + 26, 40) * 9 - 60;        // a gleam runs over them
        for (int j = 0; j < 38; j++) {
            for (int q = 0; q < 2; q++) {
                int x = (int)(g + q * 15 - j * .7f), lim = 32 - MAX(0, j - 21);
                if (abs(x - (s < 0 ? 0 : 98) - 20) < lim && c > 14) {
                    _r(115 - BEX - 20 + x, y + 7 + j, q ? 4 : 9, 1, BG);
                }
            }
        }
    }
    if (c > 16) {
        for (int i = 0; i < 3; i++) {
            _twinkle(24 + i * 88, 46 + i % 2 * 150, fmodf(n + i * 9, 30) / 12, i);
        }
    }
}

static void _bsad(float n)          // puppy eyes, a tear takes its time
{
    float c = fmodf(n, 40);
    P(TILT) = -1;
    _eyes_wh(22, 29);
    P(EY) = 5 + _wave(n, 30);
    P(MC) = -9 + (int)(n * 1.5f) % 2;
    P(MW) = 15;
    P(ROT) = -.06f;
    P(OY) = 4;
    _bface();
    for (int s = -1; s <= 1; s += 2) {          // water stands in them
        float x, y;
        _eye_pos(s, &x, &y);
        _disc(x + 6 + _wave(n, 7), y - 1, 7, 8, 64, BG);
        _disc(x - 8 - _wave(n, 7), y + 14, 4, 4, 64, BG);
    }
    float x, y, g = MIN(c / 16, 1);
    _eye_pos(1, &x, &y);
    y += 32;
    if (c > 16) {
        y += (c - 16) * (c - 16) * 1.1f;
    }
    if (y < 214) {
        _disc(x + 6, y, 7 * g, 8 * g, 64, INK);
        _cone(x + 6, y - 11 * g, x + 6, y, 1, 5 * g, INK);
        _r((int)x + 8, (int)y - 2, 2, 4, BG);
    } else if (c < 34) {
        float r = (c - 28) * 5;
        for (int i = 0; i < 5; i++) {
            float a = 3.6f + i * .5f;
            _line2(x + 6 + cosf(a) * r, 218 + sinf(a) * r, x + 6 + cosf(a) * (r + 6), 218 + sinf(a) * (r + 6), 3, INK);
        }
    }
}

static const char *const s_duck[] = {
    "....####....", "...######...", "...##.#####.", "...######...", "#...####....", "##########..", "###########.", ".#########..", "..#######...", NULL};

static void _bcry(float n)          // like a fountain; it needs a wiper
{
    float c = fmodf(n, 64), lvl = 96 * _ease(c / 40) * (1 - _ease((c - 54) / 8)), top = 230 - lvl;
    P(MO) = 26 + 5 * _wave(n, 5);
    P(MW) = 30;
    P(MC) = -8;
    P(MY) = -6;
    P(OX) = 1.5f * ((int)(n * 2) % 2);
    P(BLUSH) = .8f;
    _blush();
    _chevron(-1, .7f);
    _chevron(1, .7f);
    _bmouth(INK);
    for (int s = -1; s <= 1; s += 2) {
        for (int j = 0; j < 2; j++) {
            for (int i = 0; i < 15; i++) {
                float t = i + fmodf(n * 2, 1), x = 115 + s * (BEX + 12) + (j ? s : -s * .55f) * t * 5.2f, y = 84 - t * 9 + t * t * (.95f + j * .2f);
                if (y < top) {
                    _disc(x, y, 3.6f, 4.4f, 64, INK);
                }
            }
        }
    }
    for (int x = 0; x < S && lvl > 1; x++) {
        int y = (int)(top + 3 * sinf(x * .07f + n * .5f) + 2 * sinf(x * .13f - n * .8f));
        _r(x, y, 1, 3, INK);
        for (int Y = y + 3; Y < S; Y++) {       // the face behind it
            if (face_bayer[Y & 7][x & 7] < 14) {
                s_c[Y * S + x] = INK;
            } else if ((Y + (int)(3 * sinf(Y * .3f + n))) % 7 == 0) {
                s_c[Y * S + x] = BG;
            }
        }
    }
    if (lvl > 24) {
        float x = -40 + (c - 12) * 6;
        _icon(s_duck, (int)x, (int)(top - 22 + 3 * sinf(x * .07f + n * .5f)), RED, 3);
        _r((int)x + 15, (int)(top - 16 + 3 * sinf(x * .07f + n * .5f)), 3, 3, BG);
    }
    if (c > 42 && c < 62) {                     // there it is
        float a = -1.45f * cosf((c - 42) / 20 * 6.2832f * 1.5f), w, x, y;
        for (int i = 0; i < 26; i++) {
            w = a - (i * .035f) * (sinf((c - 42) / 20 * 9.42f) > 0 ? 1 : -1);
            _line2(115 + sinf(w) * 60, 236 - cosf(w) * 60, 115 + sinf(w) * 215, 236 - cosf(w) * 215, 5, BG);
        }
        x = 115 + sinf(a) * 215;
        y = 236 - cosf(a) * 215;
        _cone(115, 236, x, y, 4, 2, INK);
        _cone(115 + sinf(a) * 60 + cosf(a) * 4, 236 - cosf(a) * 60 + sinf(a) * 4, x + cosf(a) * 4, y + sinf(a) * 4, 3, 3, CELL_DIM);
    }
}

static void _bangry(float n)        // about to boil over
{
    float heat = _ease(n / 14), sh = heat * ((int)(n * 3) % 2 ? 2 : -2);
    for (int x = 0; x < S && heat > .1f; x += 2) {          // fire
        float h = heat * (26 + 14 * sinf(x * .11f + n * .7f) + 10 * sinf(x * .27f - n * 1.3f) + 6 * sinf(x * .6f + n * 2.1f));
        for (int y = 0; y < h; y += 2) {
            if (face_bayer[(y / 2 + (int)(n * 4)) & 7][x / 2 & 7] < 64 * (1 - y / h) + 6) {
                _r(x, 228 - y, 2, 2, y < h * .35f ? INK : RED);
            }
        }
    }
    P(TILT) = 1;
    P(LT) = .12f;
    P(OX) = sh;
    _eyes_wh(21, 25);
    P(EY) = 4;
    P(MW) = 28;
    P(MO) = 0;
    P(MY) = 2;
    _springs(0, false);
    _eyeball(-1, heat > .6f ? RED : INK);
    _eyeball(1, heat > .6f ? RED : INK);
    for (int s = -1; s <= 1; s += 2) {
        float x, y, X, Y;
        _at(BCX + s * 18, 72, &x, &y);
        _at(BCX + s * 78, 50, &X, &Y);
        _cone(x, y, X, Y, 5, 4, INK);
    }
    int mx = (int)(83 + s_b[B_OX]);
    _cham(mx, 150, 64, 22, INK);                // teeth
    _r(mx + 3, 160, 58, 2, BG);
    for (int i = 1; i < 6; i++) {
        _r(mx + i * 10 + 2, 153, 2, 16, BG);
    }
    for (int s = -1; s <= 1 && heat > .5f; s += 2) {        // steam from the ears
        for (int i = 0; i < 5; i++) {
            float t = fmodf(n * 1.6f + i * 3, 15) / 15;
            _disc(115 + s * (92 + 24 * t), 104 - 50 * t * t, 3 + 9 * t, 3 + 8 * t, (int)(60 * (1 - t)), INK);
        }
    }
    if (n > 6 && (int)(n / 5) % 2) {            // the vein
        for (int i = 0; i < 4; i++) {
            int x = i % 2 ? 7 : -9, y = i / 2 ? 5 : -11;
            _r(182 + x, 26 + y + (i / 2 ? 0 : 6), 9, 3, RED);
            _r(182 + x + (i % 2 ? 0 : 6), 26 + y, 3, 9, RED);
        }
    }
}

static void _bdizzy(float n)
{
    P(ROT) = .14f * _wave(n, 17);
    P(OX) = 9 * _wave(n + 4, 17);
    P(MW) = 24;
    _springs(0, false);
    for (int s = -1; s <= 1; s += 2) {
        float cx, cy, k = _pop(n * .7f);
        _eye_pos(s, &cx, &cy);
        for (int i = 0; i < 130; i++) {         // spirals, one each way
            float r = i * .235f * k, a = s * (i * .145f - n * .7f);
            _r((int)(cx + cosf(a) * r) - 2, (int)(cy + sinf(a) * r) - 2, 4, 4, INK);
        }
    }
    for (int i = -26; i <= 26; i++) {
        float x, y;
        _at(BCX + i, BMY + 4 * sinf(i * .3f + n * .9f), &x, &y);
        _r((int)x - 2, (int)y - 2, 4, 4, INK);
    }
    float tx, ty, l = 14 + 4 * _wave(n, 9);
    _at(BCX + 14, BMY + 4, &tx, &ty);
    _cone(tx, ty, tx - s_brot_s * l, ty + l, 7, 7, RED);
    for (int i = 0; i < 5; i++) {               // stars and a pointer around the head
        float a = n * .32f + i * 1.2566f, x = 115 + 84 * cosf(a), y = 36 + 15 * sinf(a);
        int k = sinf(a) > 0 ? 3 : 2;
        _icon(i ? s_star : s_ptr, (int)x - 5, (int)y - 6, sinf(a) > 0 ? (i ? INK : RED) : CELL_DIM, k);
    }
}

static void _bpet(float n)          // it was a cat all along
{
    float k = _pop(n * .75f), pur = (int)(n * 4) % 2 ? .8f : -.8f, tw = (int)n % 23 < 2 ? 6 : 0;
    P(LB) = .85f;
    P(EY) = 4;
    P(ROT) = .07f * _wave(n, 20);
    P(BLUSH) = 1;
    P(OX) = pur;
    P(MW) = 3;
    _eyes_wh(22, 24);
    _blush();
    _eyeball(-1, INK);
    _eyeball(1, INK);
    for (int s = -1; s <= 1; s += 2) {
        for (int e = 0; e < 2; e++) {           // ears, and the pink in them
            float x0, y0, x1, y1, x2, y2, in = e * 9;
            _at(BCX + s * (88 - in), 62 - e * 2, &x0, &y0);
            _at(BCX + s * (78 + (s > 0 ? tw : 0)), 62 - (48 - in * 1.6f) * k, &x1, &y1);
            _at(BCX + s * (34 + in), 46 - e, &x2, &y2);
            if (e) {
                for (int i = 0; i <= 12; i++) {
                    _line2(x1, y1, x0 + (x2 - x0) * i / 12, y0 + (y2 - y0) * i / 12, 3, RED);
                }
            } else {
                _cone(x0, y0, x1, y1, 3, 3, INK);
                _cone(x1, y1, x2, y2, 3, 3, INK);
            }
        }
        for (int i = -1; i <= 1; i++) {         // whiskers
            float x0, y0, x1, y1;
            _at(BCX + s * 62, 146 + i * 9, &x0, &y0);
            _at(BCX + s * (62 + 42 * k), 146 + i * 17 + 3 * _wave(n + i, 7), &x1, &y1);
            _line2(x0, y0, x1, y1, 3, INK);
        }
        for (int i = 0; i <= 14; i++) {         // the mouth of a cat
            float x, y, a = i / 14.0f * 3.1416f;
            _at(BCX + s * (12 - 12 * cosf(a)), 152 + 11 * sinf(a), &x, &y);
            _disc(x, y, 2.6f, 2.6f, 64, INK);
        }
    }
    float x, y;
    _at(BCX, 146, &x, &y);
    _disc(x, y, 8, 5, 64, RED);
    for (int i = 0; i < 3; i++) {
        float t = fmodf(n + i * 8, 24) / 24;
        _heart(115 + (i - 1) * 30 + 8 * _wave(n + i * 5, 12), 60 - 50 * t, 3 + 6 * t, RED);
    }
}

static void _bdisk(float x, float y, int bites)
{
    int X = (int)x, Y = (int)y;
    _cham(X, Y, 62, 62, RED);
    _r(X + 14, Y, 32, 21, INK);
    _r(X + 32, Y + 3, 8, 15, RED);
    _r(X + 10, Y + 32, 42, 30, INK);
    _r(X + 16, Y + 38, 30, 3, BG);
    _r(X + 16, Y + 45, 22, 3, BG);
    _icon(s_heart, X + 25, Y + 51, RED, 1);
    for (int i = 0; i < bites; i++) {           // round bites from the left
        for (int j = 0; j < 3; j++) {
            _disc(X + i * 21 + 4, Y + 10 + j * 21, 15, 13, 64, BG);
        }
    }
}

static void _beat(float n)          // three bites and a burp
{
    float c = MIN(n, 32);
    int bites = c < 8 ? 0 : MIN(3, (int)((c - 8) / 4) + 1);
    float ph = fmodf(MAX(c - 8, 0), 4);
    if (c < 20) {
        bool open = c < 8 ? c > 4 : ph > 2;
        P(MO) = open ? 34 : 3;
        P(MW) = open ? 24 : 27;
        P(MC) = open ? 0 : 5;
        P(MY) = -6;
        P(EY) = 7;
        P(EX) = c < 8 ? 9 : 2;
        P(LB) = c > 8 && !open ? .8f : 0;
        P(BLUSH) = .8f;
    } else if (c < 26) {                        // full cheeks
        P(LB) = .8f;
        P(MW) = 9 + ((int)c % 2) * 5;
        P(MC) = 0;
        P(MX) = ((int)c % 2) * 8 - 4;
        P(BLUSH) = 1.6f;
    } else {
        P(MO) = c < 28 ? 16 : 0;
        P(MW) = c < 28 ? 12 : 28;
        P(MC) = c < 28 ? 0 : 14;
        P(LB) = c < 28 ? 0 : .8f;
        P(BLUSH) = .8f;
    }
    if (bites < 3) {
        _bdisk(c < 8 ? 240 - 112 * _ease(c / 7) : 128 - bites * 14, 130 + 2 * _wave(n, 5), bites);
    }
    _bface();
    for (int i = 0; i < 9 && c > 8 && c < 21; i++) {
        float a = _rnd(i + bites * 9) % 628 / 100.0f, t = ph;
        _r((int)(124 + cosf(a) * t * 13), (int)(156 + sinf(a) * t * 11 + t * t * 3), 4, 4, i % 4 ? INK : RED);
    }
    if (c >= 26) {
        for (int i = 0; i < 3; i++) {
            float t = (c - 26) * 1.6f + i * 2;
            _ring(128 + t * 6, 144 - t * 9, 3 + t * .8f, 2, INK);
        }
    }
}

static void _bouch(float n, int side)   // somebody has poked it in the eye
{
    float hurt = n < 1.5f ? 1 : expf(-(n - 1.5f) * .22f);
    int l = side < 0;
    P(EX) = -side * 12 * hurt;
    P(ROT) = -side * .12f * hurt;
    s_bt[l ? B_HR : B_HL] = 31;                 // the other one stares at the finger
    s_bt[l ? B_WR : B_WL] = 20;
    P(MO) = 15 * hurt;
    P(MW) = 13;
    P(MC) = -5;
    P(MX) = -side * 8;
    _blush();
    _eyeball(-side, INK);
    _bmouth(INK);
    float x, y, a = n * .5f;
    _eye_pos(side, &x, &y);
    if (n < 5) {
        _chevron(side, .6f + .3f * hurt);
        for (int i = 0; i < 7; i++) {
            float w = i * .9f + a, r = 30 + n * 5;
            _line2(x + cosf(w) * r, y + sinf(w) * r, x + cosf(w) * (r + 10), y + sinf(w) * (r + 10), 3, i % 2 ? RED : INK);
        }
    } else {                                    // a plaster
        float k = _pop((n - 5) * .9f);
        for (int i = -1; i <= 1; i += 2) {
            _cone(x - 24 * k, y - i * 15 * k, x + 24 * k, y + i * 15 * k, 11, 11, BG);
            _cone(x - 24 * k, y - i * 15 * k, x + 24 * k, y + i * 15 * k, 8, 8, INK);
        }
        for (int i = 0; i < 4; i++) {
            _r((int)x - 4 + i % 2 * 5, (int)y - 4 + i / 2 * 5, 3, 3, RED);
        }
    }
}

// id: a face up to FACE_OUCH_R. The springs run on when n goes on, a jump of n puts everything where it belongs.
void big_draw(int id, float n, const mac_in_t *in, uint8_t *cells)
{
    float dt = n - s_bn;
    bool jump = dt < 0 ? id == s_bid : dt > 6;

    s_c = cells;
    s_dx = in->dx;
    s_dy = in->dy;
    memset(cells, BG, S * S);
    if (id != s_bid) {
        s_bvisit += id == FACE_IDLE;
        s_bid = id;
        dt = .3f;                               // from the face before
        jump = false;
        if (s_b[B_ZOOM] == 0) {                 // the very first one
            _rest();
            jump = true;
        }
    }
    s_bn = n;
    if (jump) {
        _springs(0, true);
        dt = 0;
    }
    _springs(MIN(dt, 3), false);                // towards the targets of the last picture
    _rest();
    switch (id) {
        case FACE_BOOT:     _bboot(n); break;
        case FACE_LISTEN:   _blisten(n, in); break;
        case FACE_THINK:    _bthink(n); break;
        case FACE_TALK:     _btalk(n, in); break;
        case FACE_HAPPY:    _bhappy(n); break;
        case FACE_SLEEP:    _bsleep(n); break;
        case FACE_OFF:      _boff(n); break;
        case FACE_WINK:     _bwink(n); break;
        case FACE_LOVE:     _blove(n); break;
        case FACE_LAUGH:    _blaugh(n); break;
        case FACE_SHOCK:    _bshock(n); break;
        case FACE_SHY:      _bshy(n); break;
        case FACE_COOL:     _bcool(n); break;
        case FACE_SAD:      _bsad(n); break;
        case FACE_CRY:      _bcry(n); break;
        case FACE_ANGRY:    _bangry(n); break;
        case FACE_DIZZY:    _bdizzy(n); break;
        case FACE_PET:      _bpet(n); break;
        case FACE_EAT:      _beat(n); break;
        case FACE_OUCH_L:   _bouch(n, -1); break;
        case FACE_OUCH_R:   _bouch(n, 1); break;
        default:            _bidle(n, in); break;
    }
}

void big_visit(uint32_t v)          // for tests: which acts are next
{
    s_bvisit = v;
}
