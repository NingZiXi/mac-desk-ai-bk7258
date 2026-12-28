// The picture MAC_CHARGE, part of mac_draw.c: the screen is the inside of the battery, a sea whose level is the
// charge. The little Mac floats on it in a swim ring. The surface is a real (one-dimensional) wave: tilting,
// knocking, loud sounds, a finger and the drops of current from the plug push it.

#define SEA_COLS    116             // two cells each
#define SEA_EMPTY   150             // surface at 0 % and at 100 %
#define SEA_FULL    72
#define SEA_DRY     244
#define SEA_SUB     8               // simulation steps per animation step
#define PLUG_X      184
#define PLUG_Y      44              // its tips
#define EVENT_EACH  560             // a visitor comes this often (62 s) ..
#define EVENT_AT    300
#define EVENT_LONG  150             // .. and stays this long

static struct {
    bool on;
    float h[SEA_COLS], v[SEA_COLS]; // the wave, up = negative
    float n;                        // time it has reached
    float level;                    // surface without waves
    float drop, drop_v;             // the falling bolt, 0 = none
    float drop_at, ring_at;         // when the next one falls, when the last one hit the water
    float jump_at, food_at, star_at, party_at;      // the last time of each, -999 = never
    float food_x, food_y, star_x, star_y;
    float burst;
    float storm;                    // 0..1, how much it is shaken
    int decade;                     // tens of percent reached
    bool full;
} s_sea;

static float _sea_y(float x)        // surface with waves
{
    float c = x / 2, n = s_sea.n;
    int i = (int)c;
    i = i < 0 ? 0 : i > SEA_COLS - 2 ? SEA_COLS - 2 : i;
    float h = s_sea.h[i] + (s_sea.h[i + 1] - s_sea.h[i]) * MIN(MAX(c - i, 0), 1);
    return s_sea.level + h + 1.6f * sinf(x * .05f + n * .30f) + .9f * sinf(x * .117f - n * .43f);
}

static void _sea_push(float x, float force, int half)       // force > 0 down
{
    for (int i = -half; i <= half; i++) {
        int c = (int)(x / 2) + i;
        if (c >= 0 && c < SEA_COLS) {
            s_sea.v[c] += force * (1 + cosf(i * 3.1416f / (half + 1))) / 2;
        }
    }
}

static void _sea_step(const mac_sea_t *in, float want, float n)      // 1 / SEA_SUB of an animation step
{
    float *h = s_sea.h, *v = s_sea.v, sum = 0;

    s_sea.level += (want - s_sea.level) * (want > 200 ? .014f : n < 60 ? .010f : .004f);
    for (int i = 0; i < SEA_COLS; i++) {
        float l = h[i ? i - 1 : 0], r = h[i < SEA_COLS - 1 ? i + 1 : i], flat = in->tilt * (i - SEA_COLS / 2) * 1.1f;
        v[i] = (v[i] + .16f * (l + r - 2 * h[i]) - .003f * (h[i] - flat)) * .988f;
    }
    for (int i = 0; i < SEA_COLS; i++) {
        h[i] += v[i];
        sum += h[i];
    }
    for (int i = 0; i < SEA_COLS; i++) {        // the water does not get more
        h[i] -= sum / SEA_COLS;
        h[i] = h[i] < -26 ? -26 : h[i] > 26 ? 26 : h[i];
    }
    uint32_t r = _rnd((uint32_t)(n * SEA_SUB));
    if (in->loud > .12f) {                      // it dances to what it hears
        _sea_push(r % S, -.30f * in->loud, 4);
    }
    s_sea.storm = MAX(s_sea.storm * .992f, MIN(in->push, 1));
    if (s_sea.storm > .1f) {
        _sea_push(r / S % S, (r & 1 ? .8f : -.8f) * s_sea.storm, 6);
    }
    if (s_sea.drop) {
        s_sea.drop_v += .035f;
        s_sea.drop += s_sea.drop_v;
        if (s_sea.drop > _sea_y(PLUG_X)) {
            _sea_push(PLUG_X, .9f, 3);
            s_sea.drop = 0;
            s_sea.ring_at = n;
        }
    } else if (n > s_sea.drop_at) {
        s_sea.drop_at = n + (in->quiet > .5f ? 44 : 13);
        if (!in->full && !in->stopped && in->leave < 0 && n > 20) {
            s_sea.drop = PLUG_Y;
            s_sea.drop_v = 0;
        }
    }
}

// ---- who lives there ----

static const char *const s_bolt[] = {"...##", "..##.", ".##..", "#####", "..##.", ".##..", ".#...", NULL};

static void _fish(float fx, float fy, int dir, int n)       // a floppy disk
{
    int x = (int)fx, y = (int)fy, wag = n % 4 < 2 ? 1 : -1;

    for (int i = 0; i < 7; i++) {                           // tail
        _r(dir > 0 ? x - 8 - i : x + 8 + i, y - 1 - i / 2 * 2 / 2 + (i > 2 ? wag : 0), 1, 3 + i, INK);
    }
    _cham(x - 9, y - 8, 19, 17, BG);
    _cham(x - 8, y - 7, 17, 15, INK);
    _r(x - 4, y - 7, 9, 4, BG);
    _r(x + (dir > 0 ? 1 : -3), y - 6, 3, 3, INK);
    _r(x - 6, y + 1, 13, 7, BG);
    _r(x - 4, y + 3, 9, 1, RED);
    _r(x - 4, y + 5, 6, 1, CELL_DIM);
    _r(dir > 0 ? x + 5 : x - 6, y - 3, 2, 3, BG);           // eye
}

static void _ray(float x, float y, int dir, float n)        // a mouse, its cord is the tail
{
    float px = x + (dir > 0 ? 0 : 14), py = y + 7;
    for (int i = 1; i <= 12; i++) {
        float qx = x + (dir > 0 ? 0 : 14) - dir * i * 3, qy = y + 7 + i * .5f * _wave(n - i * .9f, 9);
        _line2(px, py, qx, qy, 1, INK);
        px = qx;
        py = qy;
    }
    _cham((int)x - 1, (int)y, 18, 14, INK);
    _r((int)x + (dir > 0 ? 10 : 5), (int)y + 1, 1, 12, BG);
    _r((int)x + (dir > 0 ? 11 : 0), (int)y + 6, 5, 1, BG);
}

static void _jelly(float x, float y, float n)
{
    float k = 1 + .14f * _wave(n, 14);
    for (int i = 0; i < 4; i++) {
        float px = x - 7 + i * 5, py = y;
        for (int j = 1; j < 7; j++) {
            float qx = x - 7 + i * 5 + 2.2f * _wave(n - j * 1.5f + i, 14), qy = y + j * 3 / k;
            _line2(px, py, qx, qy, 1, CELL_DIM);
            px = qx;
            py = qy;
        }
    }
    for (int j = 0; j < 9; j++) {
        int w = (int)(11 * k * sqrtf(1 - (8 - j) * (8 - j) / 81.0f));
        _r((int)x - w, (int)(y - 8 / k + j / k), 2 * w, 2, INK);
    }
    _r((int)x - 5, (int)y - 3, 2, 2, BG);
    _r((int)x + 3, (int)y - 3, 2, 2, BG);
}

static void _whale(float x, float y, float n)               // drawn before the water: below the surface it is dim
{
    _disc(x, y, 42, 21, 64, INK);
    _disc(x + 4, y + 7, 33, 13, 64, BG);
    _disc(x - 2, y - 2, 36, 15, 64, INK);
    for (int i = 0; i < 16; i++) {                          // tail
        _r((int)x + 36 + i, (int)(y - 2 - i * .9f + 3 * _wave(n, 16) * i / 16), 3, 9 - i / 3, INK);
    }
    _r((int)x + 44, (int)(y - 21 + 3 * _wave(n, 16)), 9, 4, INK);
    _r((int)x + 52, (int)(y - 18 + 3 * _wave(n, 16)), 10, 4, INK);
    _r((int)x - 27, (int)y - 7, 3, 3, BG);
    for (int i = 0; i < 6; i++) {                           // it blows hearts
        float t = fmodf(n + i * 4, 24) / 24;
        _icon(s_heart, (int)(x - 14 + (i % 2 ? 1 : -1) * t * (8 + i * 2)), (int)(y - 26 - 30 * t * (1.6f - t)), RED, 1);
    }
}

static void _boat(float x, float y, float rot)              // folded from printer paper
{
    for (int i = -13; i <= 13; i++) {
        int d = i < 0 ? -i : i, up = d < 9 ? 11 - d * 11 / 9 : 0, yy = (int)(y + i * rot);
        _r((int)x + i, yy - 4 - up, 1, up, INK);
        _r((int)x + i, yy - 4 - (d > 9 ? (d - 9) : 0), 1, MAX(1, 9 - MAX(0, d - 6) + (d > 9 ? d - 9 : 0)), INK);
        _r((int)x + i, yy - 4, 1, 1, BG);
    }
}

static void _bottle(float x, float y, float n)
{
    int bx = (int)x, by = (int)(y + 2 * _wave(n, 18));
    _cham(bx - 8, by - 12, 17, 20, INK);
    _cham(bx - 6, by - 10, 13, 16, BG);
    _r(bx - 3, by - 19, 7, 8, INK);
    _r(bx - 1, by - 17, 3, 7, BG);
    _r(bx - 2, by - 22, 5, 4, RED);
    _r(bx - 3, by - 7, 7, 10, INK);
    _icon(s_heart, bx - 3, by - 5, RED, 1);
}

static void _plug(float swing, float up, int n, bool live)
{
    int x = PLUG_X + (int)(swing * 16), y = PLUG_Y - (int)up;
    _rope(PLUG_X + 10, -6, x, y - 27, 0, 2, INK);
    _r(x - 2, y - 28, 5, 6, INK);
    _cham(x - 9, y - 22, 19, 14, INK);
    _r(x - 6, y - 19, 13, 1, BG);
    _icon(s_bolt, x - 2, y - 17, live && n % 12 < 8 ? RED : BG, 1);
    _r(x - 6, y - 8, 3, 8, INK);
    _r(x + 4, y - 8, 3, 8, INK);
}

static void _spark(float x, float y, float t, int seed)     // fireworks
{
    for (int i = 0; i < 12 && t > 0 && t < 1; i++) {
        float w = i * .5236f + seed, r = 24 * sqrtf(t), l = 7 * (1 - t);
        _line2(x + cosf(w) * r, y + sinf(w) * r + 9 * t * t, x + cosf(w) * (r + l), y + sinf(w) * (r + l) + 9 * t * t, 1 + (t < .5f),
               (i + seed) % 3 ? INK : RED);
    }
}

static void _big(const char *s, int cx, int y, uint8_t c)   // three cells per pixel, with a dark edge
{
    int w = 0;
    for (const char *p = s; *p; p++) {
        int g = _glyph(*p);
        w += g < 0 ? 0 : font_pix16_adv[g] * 3;
    }
    for (int edge = 1; edge >= 0; edge--) {
        int x = cx - w / 2;
        for (const char *p = s; *p; p++) {
            int g = _glyph(*p);
            for (int j = 0; j < FONT_PIX_ROWS && g >= 0; j++) {
                for (int i = 0; i < 16; i++) {
                    if (font_pix16_bits[g][j] >> (15 - i) & 1) {
                        _r(x + i * 3 - 2 * edge, y + j * 3 - 2 * edge, 3 + 4 * edge, 3 + 4 * edge, edge ? BG : c);
                    }
                }
            }
            x += g < 0 ? 0 : font_pix16_adv[g] * 3;
        }
    }
}

// ---- the picture ----

static void _charge(float fn, const mac_in_t *in)
{
    static const mac_sea_t none = {.percent = 60, .leave = -1};
    static char line[48];
    const mac_sea_t *sea = in->sea ? in->sea : &none;
    const int n = (int)fn, percent = sea->percent < 0 ? 0 : sea->percent > 100 ? 100 : sea->percent;
    const bool out = sea->leave >= 0, calm = sea->quiet > .5f, night = in->hour >= 0 && (in->hour < 6 || in->hour >= 18);
    const float want = out ? SEA_DRY : SEA_EMPTY - (SEA_EMPTY - SEA_FULL) * percent / 100.0f;
    const int event = fn < EVENT_AT || calm || out ? -1 : (n - EVENT_AT) % EVENT_EACH < EVENT_LONG ? (n - EVENT_AT) / EVENT_EACH % 4 : -1;
    const float et = event < 0 ? 0 : fmodf(fn - EVENT_AT, EVENT_EACH) / EVENT_LONG;     // 0..1
    const char *say = NULL;

    // time goes on
    if (!s_sea.on || fn < s_sea.n || fn > s_sea.n + 60) {            // begins, or a single picture for a test
        memset(&s_sea, 0, sizeof(s_sea));
        s_sea.jump_at = s_sea.food_at = s_sea.star_at = s_sea.party_at = s_sea.ring_at = -999;
        s_sea.on = true;
        s_sea.burst = -1;
        s_sea.decade = percent / 10;
        s_sea.full = sea->full;
        s_sea.level = fn > 60 ? want : SEA_DRY;
        s_sea.n = fn > 60 ? fn - 40 : 0;
    }
    if (in->burst >= 0 && (s_sea.burst < 0 || in->burst < s_sea.burst) && !out) {       // a tap
        float y = _sea_y(in->bx), mx = 78;
        if (fabsf(in->bx - mx) < 34 && in->by > y - 52 && in->by < y + 22) {
            if (fn - s_sea.jump_at > 14) {
                s_sea.jump_at = fn;
                _sea_push(mx, 1.6f, 9);
            }
        } else if (in->by > y - 6) {
            s_sea.food_at = fn;
            s_sea.food_x = MIN(MAX(in->bx, 30), 200);
            s_sea.food_y = MIN(MAX(in->by, y + 14), 150);
            _sea_push(in->bx, 1.8f, 4);
        } else {
            s_sea.star_at = fn;
            s_sea.star_x = in->bx;
            s_sea.star_y = in->by;
        }
    }
    s_sea.burst = in->burst;
    if (in->gaze) {                                     // the finger drags the water
        _sea_push((in->gx + 1) * 100 + 15, .25f, 5);
    }
    if (fn - s_sea.jump_at < 13 && fn - s_sea.jump_at >= 12 && s_sea.n - s_sea.jump_at < 12) {
        _sea_push(78, 2.6f, 9);                         // splash
    }
    if ((sea->full && !s_sea.full) || percent / 10 > s_sea.decade) {
        s_sea.party_at = fn;
        s_sea.decade = percent / 10;
    }
    s_sea.full = sea->full;
    for (; s_sea.n + 1.0f / SEA_SUB <= fn; s_sea.n += 1.0f / SEA_SUB) {
        _sea_step(sea, want, s_sea.n);
    }

    // sky
    float hour = in->hour < 0 ? 12 : in->hour + in->min / 60.0f;
    float arc = night ? fmodf(hour + 6, 24) / 12 : (hour - 6) / 12, up = sinf(arc * 3.1416f);
    float sx = 22 + 150 * arc, sy = MAX(16, MIN(s_sea.level, SEA_EMPTY) + 12 - 58 * up);
    if (night) {
        for (int i = 0; i < 26; i++) {
            uint32_t r = _rnd(i + 5);
            if ((n / 2 + i * 7) % 23 > 2) {
                _r(r % S, 6 + r / S % 130, 1 + (i % 9 == 0), 1 + (i % 9 == 0), calm && i % 2 ? CELL_DIM : INK);
            }
        }
        _icon(s_moon, (int)sx - 8, (int)sy - 8, INK, 2);
    } else {
        _disc(sx, sy, 9, 9, 64, INK);
        for (int i = 0; i < 8; i++) {
            float w = i * .7854f + fn * .02f, r = 13 + (i % 2) * 1.5f * _wave(fn, 20);
            _line2(sx + cosf(w) * r, sy + sinf(w) * r, sx + cosf(w) * (r + 4), sy + sinf(w) * (r + 4), 1, INK);
        }
        _cloud(_loop(fn * .22f, 300) - 40, 24, .7f, 22);
        _cloud(_loop(fn * .13f + 160, 300) - 40, 44, .5f, 16);
    }
    float st = (fn - s_sea.star_at) / 9;
    if (st < 1) {                                       // a wish
        float x = s_sea.star_x - 70 * st, y = s_sea.star_y + 36 * st;
        _line2(x, y, x + 26 * (1 - st), y - 13 * (1 - st), 1, INK);
        _icon(s_star, (int)x - 2, (int)y - 2, INK, 1);
    }
    float party = fn - s_sea.party_at;
    if (party < 60) {
        for (int i = 0; i < 5; i++) {
            _spark(40 + i * 41 % 150, 26 + i * 17 % 30, (party - i * 7) / 16, i);
        }
    }

    // visitors behind the Mac
    if (event == 0) {
        float x = 290 - 360 * et;
        _whale(x, _sea_y(x) + 6 - 8 * sinf(et * 3.1416f), fn);
        say = "鲸鱼路过，它也没带充电器";
    } else if (event == 1) {
        float x = 78 + 96 * cosf(et * 18.85f), y = _sea_y(x), dive = MIN(1, MIN(et, 1 - et) * 8);
        _icon(s_ptr, (int)x - 6, (int)(y + 4 - 17 * dive), INK, 2);
        say = "有个指针，老围着我转";
    } else if (event == 2) {
        float x = 262 - 300 * et;
        _bottle(x, _sea_y(x), fn);
        say = night ? "漂来一封信：早点睡" : "漂来一封信：记得喝水";
    } else if (event == 3) {
        for (int i = 0; i < 3; i++) {
            float x = -30 + 330 * et - i * 34;
            _boat(x, _sea_y(x), (_sea_y(x + 8) - _sea_y(x - 8)) / 16);
        }
        say = "打印错的纸，都折成船了";
    }
    float away = out ? 60 * _ease(sea->leave * 3) : sea->full ? 60 * _ease((fn - s_sea.party_at) / 12) : 60 - 60 * _ease(fn / 12);
    _plug(-sea->tilt + .15f * _wave(fn, 46), away, n, !sea->full && !sea->stopped);
    if (s_sea.drop) {
        _icon(s_bolt, PLUG_X - 5, (int)s_sea.drop - 10, RED, 2);
    }

    // the Mac
    actor_t a = _new(1.2f);
    float mx = 78 + 7 * _wave(fn, 310), my = _sea_y(mx), slope = (_sea_y(mx + 24) - _sea_y(mx - 24)) / 48;
    const float floor = 178;
    float jump = (fn - s_sea.jump_at) / 12, lift = 0;
    bool afloat = my < floor;
    my = MIN(my, floor);
    a.rot = afloat ? atanf(slope) * .8f + .04f * _wave(fn, 26) : 0;
    a.halo = true;
    a.gx = s_sea.drop ? 3 : n / 20 % 3 - 1;
    a.gy = s_sea.drop ? -2 : 0;
    a.eye = _blink(n) ? EYE_SHUT : EYE_OPEN;
    if (sea->full) {
        a.shades = true;
        a.mouth = MOUTH_SMIRK;
        a.gx = a.gy = 0;
    }
    if (out) {
        a.shades = false;
        a.eye = afloat ? EYE_WIDE : EYE_ARCH;
        a.mouth = afloat ? MOUTH_O : MOUTH_BIG;
        lift = afloat ? 0 : 6 * fabsf(_wave(fn, 10));
    } else if (calm) {
        a.shades = false;
        a.cap = true;
        a.eye = sea->loud > .35f ? EYE_HALF : EYE_SLEEP;
        a.mouth = MOUTH_TINY;
        a.gx = a.gy = 0;
    } else if (s_sea.storm > .35f) {
        a.shades = false;
        a.eye = EYE_SPIRAL;
        a.gx = n;
        a.mouth = MOUTH_WAVY;
        say = "风浪好大，抓紧了";
    } else if (jump < 1) {
        a.eye = EYE_ARCH;
        a.mouth = MOUTH_BIG;
        lift = MIN(40, MAX(4, my - 60)) * sinf(jump * 3.1416f);      // not out of the picture
        say = "看我翻跟头";
        a.rot += 6.2832f * _ease(jump);
    } else if (fn < 22) {
        a.eye = EYE_WIDE;
        a.mouth = MOUTH_O;
    } else if (party < 60) {
        a.eye = EYE_ARCH;
        a.mouth = MOUTH_BIG;
    } else if (event == 1 && et > .1f) {
        a.eye = EYE_ROUND;
        a.mouth = MOUTH_WAVY;
        a.gx = (int)(3 * cosf(et * 18.85f));
    } else if (sea->loud > .45f) {
        a.eye = EYE_ROUND;
        a.mouth = MOUTH_O;
    } else if (in->gaze) {
        _look(&a, in);
    }
    // turn about its middle; the water reaches up to line 45 of the case
    float cy = my - (45 - 30) * a.sy - lift;
    a.x = mx - sinf(a.rot) * 29 * a.sx;
    a.y = cy + cosf(a.rot) * 29 * a.sy;
    _actor(&a, n);
    float rx, ry, c = cosf(a.rot), s = sinf(a.rot);
    _place(&a, 23, 46, &rx, &ry);
    for (int i = -38; i <= 38; i++) {                   // front of the swim ring
        float dy = 7 * sqrtf(1 - i * i / 1444.0f), th = 5 + 5 * sqrtf(1 - i * i / 1444.0f);
        uint8_t col = (i + 95) / 19 % 2 ? RED : INK;
        for (int k = -1; k <= (int)th + 1; k++) {
            float u = i, w = dy - 6 + k;
            _r((int)(rx + u * c - w * s), (int)(ry + u * s + w * c), 2, 2, k < 0 || k > (int)th ? BG : col);
        }
    }
    if (calm) {
        for (int i = 0; i < 3; i++) {
            float k = fmodf(fn + i * 14, 42);
            _icon(s_z, 112 + k * .7f + 3 * _wave(k, 18), my - 44 - k * .6f, INK, 1 + (int)k / 24);
        }
    }

    // water
    static uint8_t glint[S];
    int from = S;
    static int16_t top[S];
    for (int x = 0; x < S; x++) {
        float y = _sea_y(x);
        top[x] = (int16_t)(y < 0 ? 0 : y > S ? S : y);
        from = MIN(from, top[x]);
        glint[x] = (uint8_t)(3 + 3 * sinf(x * .1f + fn * .16f));
    }
    for (int y = from; y < S; y++) {
        uint8_t *d = s_c + y * S;
        int bend = (int)(5 * sinf(y * .09f + fn * .1f)) + y / 3;
        for (int x = 0; x < S; x++, d++) {
            int deep = y - top[x];
            if (deep < 0) {
                continue;
            }
            if (deep < 2) {
                *d = INK;
                continue;
            }
            int light = calm ? (deep < 14 ? 7 - deep / 2 : 0) : deep < 60 ? 22 - deep / 4 + glint[(x + bend + S) % S] : 7 + glint[(x + bend + S) % S];
            *d = *d != BG ? mac_dim(*d) : face_bayer[y & 7][x & 7] < light ? CELL_DIM : BG;
        }
    }
    float ring = fn - s_sea.ring_at;                    // the current spreads in the water
    if (ring < 9) {
        float y = _sea_y(PLUG_X);
        for (int i = 0; i < 6; i++) {
            float w = .4f + i * .47f, r = 5 + ring * 3;
            _r((int)(PLUG_X + cosf(w) * r), (int)(y + 3 + sinf(w) * r), 2, 2, ring < 5 ? RED : INK);
        }
    }

    // those below: the fuller, the more there are
    float gone = 270 * _ease(sea->quiet) + (out ? 400 * sea->leave : 0), low = s_sea.level;
    float eat = fn - s_sea.food_at, near = eat < 40 ? _ease(eat / 10) * (1 - _ease((eat - 28) / 12)) : 0;
    int fishes = percent < 20 ? 0 : percent < 50 ? 1 : percent < 80 ? 2 : 3;
    for (int i = 0; i < 12; i++) {                      // bubbles
        uint32_t r = _rnd(i + 40);
        float y = S - _loop(fn * (1 + r % 5 * .25f) + r % 200, 170);
        if (y > low + 8 && !calm && !out) {
            _r((int)(r / 7 % S + 3 * _wave(fn + i * 5, 20)), (int)y, 1 + i % 2, 1 + i % 2, INK);
        }
    }
    if (low < 170) {
        for (int i = 0; i < fishes; i++) {
            float speed = .9f + i * .35f, span = 300, p = _loop(fn * speed + i * 120, span * 2);
            int dir = p < span ? 1 : -1;
            float x = (dir > 0 ? p : span * 2 - p) - 35, y = low + 30 + i * 21 + 4 * _wave(fn + i * 9, 34);
            float leap = (party - 4 - i * 5) / 14;
            if (near > 0) {
                float tx = s_sea.food_x + (i - 1) * 22, was = x;
                x += (tx - x) * near;
                y += (s_sea.food_y + (i % 2) * 8 - y) * near;
                dir = eat < 28 && fabsf(tx - was) > 4 ? (tx > was ? 1 : -1) : dir;
            }
            y = MIN(y, 144);
            if (leap > 0 && leap < 1 && !calm) {
                x = 120 + i * 24 + 40 * leap;
                y = low + 12 - 52 * sinf(leap * 3.1416f);
                dir = 1;
            }
            _fish(x + gone, y, dir, n + i);
        }
        if (percent >= 40) {
            float p = _loop(fn * 1.3f + 200, 640);
            _ray((p < 320 ? p : 640 - p) - 45 - gone, MIN(low + 52 + 9 * _wave(fn, 60), 140), p < 320 ? 1 : -1, fn);
        }
        if (percent >= 60) {
            _jelly(204 + gone * .2f, low + 56 + 14 * _wave(fn, 90), fn);
        }
    }
    if (eat < 28) {                                     // what the finger dropped
        for (int i = 0; i < 3; i++) {
            _r((int)s_sea.food_x + i * 5 - 5, (int)(s_sea.food_y - 5 + MIN(eat, 12) * .6f + i % 2 * 3), 2, 2, RED);
        }
    } else if (eat < 44 && fishes) {
        _icon(s_heart, (int)s_sea.food_x - 3, (int)(s_sea.food_y - 14 - (eat - 28)), RED, 1);
    }

    // figures
    bool clock = in->hour >= 0 && !out && (calm ? n % 180 < 126 : n % 180 >= 126);
    int cx = 115 + (percent < 50 && !out ? MIN(40, (50 - percent) * 2) : 0);
    char t[8];
    if (clock) {
        t[0] = '0' + in->hour / 10; t[1] = '0' + in->hour % 10; t[2] = ':'; t[3] = '0' + in->min / 10; t[4] = '0' + in->min % 10; t[5] = 0;
    } else {                                            // counts up while the water comes in
        int p = fn < 26 && !out ? (int)(percent * _ease(fn / 24)) : percent, k = 0;
        if (p >= 100) {
            t[k++] = '1';
        }
        if (p >= 10) {
            t[k++] = '0' + p / 10 % 10;
        }
        t[k++] = '0' + p % 10;
        t[k++] = '%';
        t[k] = 0;
    }
    _big(t, cx, (out ? 146 - (int)(86 * _ease(sea->leave * 5)) : 146) + (int)(1.6f * _wave(fn, 40)), INK);

    if (out) {
        say = percent > 20 ? "拔线了，出发！" : "就吃这么点吗？";
    } else if (sea->stopped && !sea->full) {
        say = "插着线，但没在充电";
    } else if (fn < 40) {
        say = sea->full ? "已经吃饱啦" : "开饭啦，涨潮了";
    } else if (party < 60) {
        say = sea->full ? "吃饱啦，满满一海" : "又涨了一截";
    } else if (st < 3) {
        say = "快许个愿";
    } else if (eat < 40) {
        say = fishes ? "软盘鱼开饭了" : "水再深一点，鱼就来了";
    } else if (!say) {
        if (clock) {
            say = sea->full ? "充满了，可以拔线" : "正在充电";
            if (calm) {
                say = sea->full ? "充满了，晚安" : "边睡边充";
            }
        } else if (in->hour >= 0) {
            static const char *const word[2] = {"正在充电  ", "充满了，可以拔线  "};
            strcpy(line, word[sea->full]);
            int k = strlen(line);
            line[k++] = '0' + in->hour / 10; line[k++] = '0' + in->hour % 10; line[k++] = ':';
            line[k++] = '0' + in->min / 10; line[k++] = '0' + in->min % 10; line[k] = 0;
            say = line;
        } else {
            say = sea->full ? "充满了，可以拔线" : "正在充电";
        }
    }
    say = in->caption ? in->caption : say;
    const char *end = say;                              // the water must not disturb the words
    int len, w = _line(&end, CAPTION_W, &len);
    _r(112 - w / 2, 199, w + 6, 20, BG);
    _center(say, 200, INK);
    if (calm) {
        for (int i = 0; i < S * S; i++) {
            s_c[i] = mac_dim(s_c[i]);
        }
    }
}
