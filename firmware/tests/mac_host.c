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
                       .hot_spot = "MacDesk-B512", .code = "482913", .caption = getenv("MAC_CAPTION"),
                       .version = "1.1.0", .notes = getenv("MAC_NOTES"), .progress = getenv("MAC_PROGRESS") ? atoi(getenv("MAC_PROGRESS")) : 42};
        // MAC_SEA="percent full leave quiet tilt push loud hour tap tap_x tap_y": the charging sea, played up to step n
        mac_sea_t sea = {.percent = 85, .leave = -1};
        float tap = -1, tx = 0, ty = 0;
        int full = 0, hour = in.hour;
        if (getenv("MAC_SEA")) {
            sscanf(getenv("MAC_SEA"), "%d %d %f %f %f %f %f %d %f %f %f", &sea.percent, &full, &sea.leave, &sea.quiet, &sea.tilt, &sea.push,
                   &sea.loud, &hour, &tap, &tx, &ty);
        }
        // MAC_MUYU="total sitting combo age gap": the last strike was age steps ago, the others gap steps apart
        mac_muyu_t fish = {.total = 0, .age = {-1, -1, -1, -1, -1, -1, -1, -1}};
        if (mac_by_name(name) == MAC_MUYU) {
            float age = -1, gap = 3;
            if (getenv("MAC_MUYU")) {
                sscanf(getenv("MAC_MUYU"), "%d %d %f %f %f", &fish.total, &fish.sitting, &fish.combo, &age, &gap);
            }
            if (n < 0) {                    // as the time goes on: n = -age
                age = -n;
                n = 200 + age;
            }
            for (int k = 0; k < MUYU_AGES && k < fish.sitting && age >= 0; k++) {
                fish.age[k] = age + k * gap;
            }
            in.muyu = &fish;
        }
        if (mac_by_name(name) == MAC_CHARGE) {
            float leave = sea.leave;
            in.sea = &sea;
            in.hour = hour;
            for (float k = 0; k < n; k += .25f) {
                float left = n - k, age = tap < 0 ? -1 : (tap - left) / 4;      // the tap was that many steps ago
                in.burst = age >= 0 && age < 1 ? age : -1;
                in.bx = tx;
                in.by = ty;
                sea.full = full && (full > 1 || left < 30);
                sea.leave = leave < 0 ? -1 : left < leave * 36 ? leave - left / 36 : -1;
                mac_draw(MAC_CHARGE, k, &in, cells);
            }
            sea.leave = leave;
        }
        if (*name == '*') {                 // the big face, played up to step n
            static int before = -1;
            static float at;
            int id = mac_by_name(name + 1);
            in.speech_len = 0;
            in.mood = getenv("MAC_MOOD") ? mac_by_name(getenv("MAC_MOOD")) : 0;
            for (float k = id == before && n > at && n - at < 6 ? at + .25f : n > 20 ? n - 20 : 0; k < n; k += .25f) {
                big_draw(id, k, &in, cells);
                big_visit(0);
            }
            big_draw(id, n, &in, cells);
            big_visit(0);
            before = id;
            at = n;
        } else {
            mac_draw(mac_by_name(name), n, &in, cells);
        }
        fwrite(cells, 1, sizeof(cells), f);
    }
    fclose(f);
    return 0;
}
