// See qr.h. Layout and numbers as in ISO/IEC 18004; mask 0 is always used, readers accept any.
#include "qr.h"
#include <string.h>

#define DATA    34
#define CHECK   10

static uint8_t _mul(uint8_t a, uint8_t b)               // in GF(256)
{
    uint8_t r = 0;
    for (; b; b >>= 1) {
        if (b & 1) r ^= a;
        a = (uint8_t)(a << 1) ^ (a & 0x80 ? 0x1D : 0);
    }
    return r;
}

static void _checksum(uint8_t *d)                       // Reed-Solomon, appended to the data
{
    uint8_t g[CHECK + 1] = {1}, root = 1;
    for (int i = 0; i < CHECK; i++) {
        for (int j = i + 1; j > 0; j--) g[j] ^= _mul(g[j - 1], root);
        root = _mul(root, 2);
    }
    uint8_t r[DATA + CHECK] = {0};
    memcpy(r, d, DATA);
    for (int i = 0; i < DATA; i++) {
        uint8_t f = r[i];
        for (int j = 0; j <= CHECK; j++) r[i + j] ^= _mul(g[j], f);
    }
    memcpy(d + DATA, r + DATA, CHECK);
}

static void _square(uint8_t c[QR_N][QR_N], uint8_t used[QR_N][QR_N], int cx, int cy, int r)
{
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            int d = x * x > y * y ? (x < 0 ? -x : x) : (y < 0 ? -y : y), i = cx + x, j = cy + y;
            if (i < 0 || j < 0 || i >= QR_N || j >= QR_N) continue;
            c[j][i] = r == 2 ? d != 1 : d != 2 && d != 4;
            used[j][i] = 1;
        }
    }
}

bool qr_make(const char *text, uint8_t c[QR_N][QR_N])
{
    uint8_t d[DATA + CHECK] = {0}, used[QR_N][QR_N] = {0};
    int len = strlen(text);
    if (len > QR_MAX) return false;

    d[0] = 0x40 | len >> 4;                             // bytes, length, text, end; the rest is filled up
    d[1] = len << 4;
    for (int i = 0; i < len; i++) {
        d[1 + i] |= (uint8_t)text[i] >> 4;
        d[2 + i] = (uint8_t)text[i] << 4;
    }
    for (int i = len + 2; i < DATA; i++) d[i] = (i - len) % 2 ? 0x11 : 0xEC;
    _checksum(d);

    memset(c, 0, QR_N * QR_N);
    for (int i = 0; i < QR_N; i++) {
        c[6][i] = c[i][6] = i % 2 == 0;
        used[6][i] = used[i][6] = 1;
    }
    _square(c, used, 3, 3, 4);
    _square(c, used, QR_N - 4, 3, 4);
    _square(c, used, 3, QR_N - 4, 4);
    _square(c, used, QR_N - 7, QR_N - 7, 2);

    const int f = 0x77C4;                               // "L, mask 0" with its own check bits
    for (int i = 0; i < 15; i++) {
        int bit = f >> i & 1;
        int y = i < 6 ? i : i < 8 ? i + 1 : 8, x = i < 8 ? 8 : i == 8 ? 7 : 14 - i;
        c[y][x] = bit;
        used[y][x] = 1;
        y = i < 8 ? 8 : QR_N - 15 + i;
        x = i < 8 ? QR_N - 1 - i : 8;
        c[y][x] = bit;
        used[y][x] = 1;
    }
    c[QR_N - 8][8] = used[QR_N - 8][8] = 1;

    int bit = 0;
    for (int right = QR_N - 1; right > 0; right -= 2) { // pairs of columns, up and down in turn
        if (right == 6) right--;
        for (int k = 0; k < QR_N; k++) {
            int y = (right + 1) & 2 ? k : QR_N - 1 - k;
            for (int x = right; x > right - 2; x--) {
                if (used[y][x]) continue;
                int on = bit < (DATA + CHECK) * 8 && d[bit / 8] >> (7 - bit % 8) & 1;
                bit++;
                c[y][x] = on ^ ((x + y) % 2 == 0);
            }
        }
    }
    return true;
}
