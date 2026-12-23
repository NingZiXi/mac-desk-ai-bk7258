// See setup_http.h.
#include "setup_http.h"
#include <stdio.h>
#include <string.h>

static int _lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static bool _starts(const char *s, const char *head)        // head in lower case
{
    while (*head) if (_lower((unsigned char)*s++) != *head++) return false;
    return true;
}

int setup_http_parse(char *buf, int len, int cap, setup_req_t *req)
{
    if ((int)strlen(buf) != len) return 400;                // a 0 inside
    char *end = strstr(buf, "\r\n\r\n");
    if (!end) return len >= cap ? 431 : 0;

    bool post = strncmp(buf, "POST ", 5) == 0;
    if (!post && strncmp(buf, "GET ", 4) != 0) return 405;

    char *path = buf + (post ? 5 : 4), *line = strstr(buf, "\r\n"), *stop = path + strcspn(path, " ?\r");
    if (*path != '/' || *stop == '\r') return 400;

    int body = end + 4 - buf, want = 0;
    if (post) {
        want = -1;
        for (char *l = line; l < end; l = strstr(l + 2, "\r\n")) {
            if (!_starts(l + 2, "content-length:")) continue;
            const char *p = l + 2 + 15;
            while (*p == ' ') p++;
            if (want >= 0 || *p < '0' || *p > '9') return 400;
            for (want = 0; *p >= '0' && *p <= '9'; p++) {
                want = want * 10 + (*p - '0');
                if (want > cap) return 413;
            }
            if (*p != '\r' && *p != ' ') return 400;
        }
        if (want < 0) return 411;
        if (body + want > cap) return 413;
        if (len < body + want) return 0;
    }
    *stop = 0;
    buf[body + want] = 0;
    *req = (setup_req_t){post, path, buf + body};
    return 200;
}

static int _hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = _lower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

int setup_form_get(const char *body, const char *name, char *out, int size)
{
    int n = strlen(name), k = 0;
    const char *p = body;
    out[0] = 0;
    while (strncmp(p, name, n) != 0 || p[n] != '=') {
        p = strchr(p, '&');
        if (!p) return -1;
        p++;
    }
    for (p += n + 1; *p && *p != '&'; p++) {
        int c = (unsigned char)*p;
        if (c == '+') c = ' ';
        if (c == '%') {
            int h = _hex(p[1]), l = h < 0 ? -1 : _hex(p[2]);
            if (l < 0) goto bad;
            c = h * 16 + l;
            p += 2;
        }
        if (c < 32 || c == 127 || k + 1 >= size) goto bad;
        out[k++] = c;
    }
    out[k] = 0;
    return k;
bad:
    out[0] = 0;
    return -2;
}

static bool _utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int more = *p < 0x80 ? 0 : *p >= 0xc2 && *p < 0xe0 ? 1 : (*p & 0xf0) == 0xe0 ? 2 : *p >= 0xf0 && *p < 0xf5 ? 3 : -1;
        if (more < 0) return false;
        if ((*p == 0xe0 && p[1] < 0xa0) || (*p == 0xed && p[1] > 0x9f) || (*p == 0xf0 && p[1] < 0x90) || (*p == 0xf4 && p[1] > 0x8f)) return false;
        for (p++; more; more--) if ((*p++ & 0xc0) != 0x80) return false;
    }
    return true;
}

int setup_json_names(const char (*names)[SETUP_SSID_MAX + 1], int n, char *out, int size)
{
    int k = 0;
    out[k++] = '[';
    for (int i = 0; i < n; i++) {
        char one[SETUP_SSID_MAX * 6 + 4];
        int m = 0;
        if (!names[i][0] || !_utf8(names[i])) continue;
        one[m++] = '"';
        for (const char *p = names[i]; *p; p++) {
            unsigned char c = *p;
            if (c < 32 || c == '"' || c == '\\') m += sprintf(one + m, "\\u%04x", c);
            else one[m++] = c;
        }
        one[m++] = '"';
        if (k + 1 + m + 2 > size) break;
        if (k > 1) out[k++] = ',';
        memcpy(out + k, one, m);
        k += m;
    }
    out[k++] = ']';
    out[k] = 0;
    return k;
}
