// the dreams; usage: host out.bin name:n ...   (n in steps; gaze "name:n:gx:gy")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "face_draw.h"
int main(int c, char **v)
{
    static uint8_t cells[FACE_S * FACE_S];
    if (!face_draw_init(malloc, malloc)) return 1;
    FILE *f = fopen(v[1], "wb");
    for (int i = 2; i < c; i++) {
        char id[32]; float n; face_in_t in = {.hour = 14, .min = 32, .sec = 20};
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
