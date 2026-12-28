// The picture MAC_MUYU, part of mac_draw.c: the wooden fish (电子木鱼). The little Mac strikes it with its mouse,
// every strike is one merit. It only shows what muyu.c counts, so it has no memory of its own.

#define MUYU_ROUND  108             // a string of beads
#define BEADS       18
#define FISH_X      154
#define FISH_Y      166             // where it sits
#define SEAT_X      70
#define DOZE_AT     130             // steps without a strike until it nods off (14 s)

static const char *_muyu_word(int hit)      // what floats up from this strike
{
    static const char *const odd[] = {"烦恼 -1", "Bug -1", "运气 +1", "内存 +1", "脱发 -1", "加班 -1", "睡眠 +1", "快乐 +1", "体重 -1", "内耗 -1"};
    uint32_t r = _rnd((uint32_t)hit * 7 + 3);
    return r % 5 ? "功德 +1" : odd[r / 5 % (sizeof(odd) / sizeof(odd[0]))];
}

static void _word(const char *s, int cx, int y, uint8_t c)
{
    const char *end = s;
    int len, w = _line(&end, CAPTION_W, &len);
    _text(s, end, cx - w / 2, y, len, c);
}

static void _fish_wood(float k)             // k: how far it is pressed down, 0..1
{
    const float w = 38 + 6 * k, h = 27 - 6 * k, y = FISH_Y - h;

    _cham(FISH_X - 47, FISH_Y - 4, 95, 15, INK);            // cushion
    _cham(FISH_X - 45, FISH_Y - 2, 91, 11, RED);
    for (int i = 0; i < 7; i++) {
        _r(FISH_X - 38 + i * 12, FISH_Y + 6, 5, 1, INK);
    }
    _disc(FISH_X, y, w, h, 64, INK);
    _disc(FISH_X + w - 5, y - h * .62f, 9, 8, 64, INK);     // the tail is the handle
    _disc(FISH_X + w - 4, y - h * .62f, 4, 3, 64, BG);
    for (int i = 0; i < 46; i++) {                          // the slit
        float t = i / 45.0f, x = FISH_X - w + 3 + t * (w * 1.45f);
        _r((int)x, (int)(y + 5 + 5 * sinf(t * 3.1416f) - 3 * t), 2, t < .75f ? 4 : 2, BG);
    }
    _disc(FISH_X - w * .52f, y - 9, 5, 5, 64, BG);          // eye
    _disc(FISH_X - w * .52f, y - 9, 2, 2, 64, INK);
    for (int j = 0; j < 3; j++) {                           // scales
        for (int i = 0; i < 3 - j % 2; i++) {
            int x = (int)(FISH_X - 2 + i * 10 + j % 2 * 5), yy = (int)(y - 15 + j * 5);
            _r(x, yy, 1, 2, BG);
            _r(x + 1, yy + 2, 4, 1, BG);
            _r(x + 5, yy, 1, 2, BG);
        }
    }
}

static void _mallet(float x0, float y0, float up)           // a mouse on its cord; up 0: on the fish
{
    float x = FISH_X - 10 - 26 * up, y = FISH_Y - 66 - 25 * up;

    _rope(x0, y0, x - 9, y + 5, 7 + 5 * up, 2, INK);
    _cham((int)x - 11, (int)y - 1, 25, 17, BG);
    _cham((int)x - 10, (int)y, 23, 15, INK);
    _r((int)x - 3, (int)y + 1, 1, 13, BG);
    _r((int)x - 9, (int)y + 7, 6, 1, BG);
}

static void _muyu(float fn, const mac_in_t *in)
{
    static const mac_muyu_t none = {.age = {-1, -1, -1, -1, -1, -1, -1, -1}};
    static char text[48];
    const mac_muyu_t *m = in->muyu ? in->muyu : &none;
    const int n = (int)fn;
    const float age = m->age[0] < 0 ? 999 : m->age[0];
    const bool doze = MIN(age, fn) > DOZE_AT;
    const float hit = age < 6 ? expf(-age * 1.3f) : 0;                  // the push of the last strike
    const float glow = MIN(m->combo, 24) / 24.0f;
    const bool full = m->total && m->total % MUYU_ROUND == 0 && age < 45;
    const float fly = m->sitting >= 54 && !doze ? 9 + 3 * _wave(fn, 26) : 0;   // lost in it: it floats

    // light behind the Mac
    float hx = SEAT_X, hy = 124 - fly;
    int rays = (int)(glow * 24);
    for (int i = 0; i < rays; i++) {
        float w = -1.5708f + (i + 1) / 2 * (i % 2 ? .2618f : -.2618f), r = 42 + 2 * hit + _wave(fn + i * 5, 20),
              l = 3 + 7 * glow * (i / 2 % 2 ? 1 : .5f) + 3 * hit;
        _line2(hx + cosf(w) * r, hy + sinf(w) * r, hx + cosf(w) * (r + l), hy + sinf(w) * (r + l), 2, i % 4 ? INK : RED);
    }
    if (rays >= 12) {
        _ring(hx, hy, 39, 1, INK);
    }

    // sound
    for (int i = 0; i < MUYU_AGES; i++) {
        float t = m->age[i];
        if (t >= 0 && t < 5) {
            float r = 42 + t * 9;
            for (int k = 0; k < 14; k++) {
                float w = 3.4f + k * .19f;
                _line2(FISH_X + cosf(w) * r, 146 + sinf(w) * r * .8f, FISH_X + cosf(w + .1f) * r, 146 + sinf(w + .1f) * r * .8f,
                       t < 2 ? 2 : 1, t < 3 ? INK : CELL_DIM);
            }
        }
    }

    // the seat and the Mac on it
    for (int i = 0; i < 5; i++) {                                       // lotus
        float w = (i - 2) * .42f;
        _disc(SEAT_X + sinf(w) * 36, 177 - cosf(w) * 5, 10, 8, 64, INK);
        _disc(SEAT_X + sinf(w) * 36, 178 - cosf(w) * 5, 7, 5, 64, i % 2 ? RED : BG);
    }
    if (fly > 0) {
        _disc(SEAT_X, 172, 20 - fly * .5f, 3, 24, INK);
    }
    actor_t a = _new(1.15f);
    a.x = SEAT_X;
    a.y = 171 - fly;
    a.eye = doze ? EYE_SLEEP : age < 5 ? EYE_ARCH : EYE_SHUT;
    a.mouth = doze ? MOUTH_TINY : age < 2 ? MOUTH_O : age < 8 ? MOUTH_CAT : n % 16 < 8 ? MOUTH_FLAT : MOUTH_TINY;     // it hums
    a.rot = doze ? .10f + .04f * _wave(fn, 40) : .07f * hit + .015f * _wave(fn, 30);
    _squash(&a, .07f * hit + (doze ? .02f * _wave(fn, 40) : 0));
    a.logo = age < 3;
    _actor(&a, n);

    // the fish
    _fish_wood(hit);
    float ax, ay, up = age > 5 ? 1 + .05f * _wave(fn, 22) : _ease(age / 4);
    _place(&a, 46, 40, &ax, &ay);
    _mallet(ax, ay, doze ? .12f : up);
    if (age < 1.5f) {
        for (int i = 0; i < 5; i++) {
            float w = -2.6f + i * .5f;
            _line2(FISH_X - 6 + cosf(w) * 20, 114 + sinf(w) * 12, FISH_X - 6 + cosf(w) * 30, 114 + sinf(w) * 20, 2, i % 2 ? RED : INK);
        }
    }
    for (int i = 0; i < 3 && doze; i++) {
        float k = fmodf(fn + i * 14, 42);
        _icon(s_z, 104 + k * .4f + 3 * _wave(k, 18), 98 - k * .6f, INK, 1 + (int)k / 21);
    }

    // merits
    _word("功德", 115, 10, CELL_DIM);
    snprintf(text, sizeof(text), "%d", m->total);
    _big(text, 115, 25 - (int)(5 * hit), full && n % 4 < 2 ? RED : INK);

    // words; an older one goes when a newer one needs its place
    int above = 999;
    for (int i = 0; i < MUYU_AGES; i++) {
        float t = m->age[i] / 13;
        if (t >= 0 && t < 1) {
            int y = (int)(91 - 26 * t * (2 - t));
            if (y > above - 16) {
                break;
            }
            above = y;
            _word(_muyu_word(m->total - i), 184, y, t > .7f ? CELL_DIM : i ? INK : RED);
        }
    }
    if (full) {
        for (int i = 0; i < 5; i++) {
            _spark(36 + i * 43 % 170, 44 + i * 23 % 40, (age - i * 5) / 14, i);
        }
    }

    // beads: one for six merits, the string starts again after 108
    float beads = (full ? MUYU_ROUND : m->total % MUYU_ROUND) * BEADS / (float)MUYU_ROUND;
    for (int i = 0; i < BEADS; i++) {
        float x = 115 + (i - (BEADS - 1) / 2.0f) * 11, y = 190 + 5 * sinf((i + .5f) * 3.1416f / BEADS), k = MIN(MAX(beads - i, 0), 1);
        if (i) {
            _r((int)x - 7, (int)y, 4, 1, CELL_DIM);
        }
        _disc(x, y, 4, 4, 64, k > 0 ? INK : CELL_DIM);
        _disc(x, y, 3, 3, 64, k >= 1 ? RED : BG);
        if (k > 0 && k < 1) {
            _r((int)x - 1, (int)y - 1, 3, 3, RED);
        }
    }

    _word(full ? "圆满！108 颗念珠串好了" : doze ? "你不敲，它就睡着了" : m->sitting >= 54 ? "入定了，别叫它" :
          m->sitting ? "心诚则灵" : "敲一敲，功德 +1", 115, 203, full ? RED : CELL_DIM);
}
