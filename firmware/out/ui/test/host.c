// usage: host out.bin name:n ...   (n in steps; gaze "name:n:gx:gy")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mac_draw.h"
int main(int c, char **v)
{
    static uint8_t cells[MAC_S * MAC_S];
    if (!face_draw_init(malloc, malloc)) return 1;
    FILE *f = fopen(v[1], "wb");
    for (int i = 2; i < c; i++) {
        char id[32]; float n; face_in_t in = {.hour = 14, .min = 32, .sec = 20};
        if (strncmp(v[i], "voice", 5) == 0) {
            static const float l[2][FACE_LEVELS] = {{0}, {.9f, .8f, .6f, .7f, .5f, .3f, .4f, .2f, .1f, .1f, .05f, 0}};
            face_in_t fi = {.level = l[v[i][5] - '0']};
            static uint8_t small[FACE_S * FACE_S];
            face_draw(FACE_LISTEN, 7, &fi, small);
            for (int y = 0; y < MAC_S; y++) for (int x = 0; x < MAC_S; x++) cells[y * MAC_S + x] = small[y / 2 * FACE_S + x / 2];
            fwrite(cells, 1, sizeof(cells), f);
            continue;
        }
        int k = sscanf(v[i], "%31[^:]:%f:%f:%f", id, &n, &in.gx, &in.gy);
        in.gaze = k == 4;
        face_e e = face_by_name(id);
        if (!e) { printf("unknown %s\n", id); return 2; }
        face_draw(e, n, &in, cells);
        fwrite(cells, 1, FACE_S * FACE_S, f);
    }
    fclose(f);
    return 0;
}
