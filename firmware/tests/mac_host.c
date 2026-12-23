// Draws pictures of the little Mac on a PC: mac_host out.bin [+]name:n ...   ("+": with clock and texts)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mac_draw.h"
int main(int c, char **v)
{
    static uint8_t cells[MAC_S * MAC_S];
    static const float level[FACE_LEVELS] = {.8f};
    FILE *f = fopen(v[1], "wb");
    if (c == 2) {                           // no pictures: the colours
        for (int i = 0; i < MAC_COLORS; i++) {
            uint8_t rgb[3];
            mac_rgb(i, rgb);
            fwrite(rgb, 1, 3, f);
        }
    }
    for (int i = 2; i < c; i++) {
        bool text = v[i][0] == '+';
        char *name = v[i] + text, *p = strchr(name, ':');
        *p = 0;
        float n = atof(p + 1);
        mac_in_t in = {.hour = text ? 14 : -1, .min = 32, .battery = text ? 3 : -1, .burst = -1, .level = getenv("MAC_LEVEL") ? level : NULL,
                       .speech = "今天晴，最高十二度，早晚有点凉，出门记得加件外套。", .speech_len = text ? n : 0,
                       .hot_spot = "MacDesk-B512", .code = "482913", .caption = getenv("MAC_CAPTION")};
        mac_draw(mac_by_name(name), n, &in, cells);
        fwrite(cells, 1, sizeof(cells), f);
    }
    fclose(f);
    return 0;
}
