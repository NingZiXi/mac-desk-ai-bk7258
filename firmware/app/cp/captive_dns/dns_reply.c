// See dns_reply.h.
#include "dns_reply.h"
#include <string.h>

int dns_reply(const uint8_t *q, int len, const uint8_t ip[4], uint8_t *out, int cap)
{
    static const uint8_t record[] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4};     // name as asked, A, IN, 10 s, 4 bytes
    int p = 12;

    if (len < 12 || (q[2] & 0xf8) || q[4] || q[5] != 1) return 0;       // a reply, not a plain question, not just one
    while (p < len && q[p]) {
        if (q[p] > 63) return 0;
        p += q[p] + 1;
    }
    p += 5;                                                             // the final 0, type, class
    if (p > len || p > 12 + 255 + 4 || p + (int)sizeof(record) + 4 > cap) return 0;

    int type = q[p - 4] << 8 | q[p - 3], class = q[p - 2] << 8 | q[p - 1];
    int hit = (type == 1 || type == 255) && class == 1;
    memcpy(out, q, p);
    out[2] = 0x84 | (q[2] & 1);         // reply, sure of it
    out[3] = 0x80;                      // no error
    memset(out + 6, 0, 6);
    out[7] = hit;
    if (hit) {
        memcpy(out + p, record, sizeof(record));
        memcpy(out + p + sizeof(record), ip, 4);
        p += sizeof(record) + 4;
    }
    return p;
}
