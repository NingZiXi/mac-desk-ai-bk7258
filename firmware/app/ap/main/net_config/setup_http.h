#pragma once
// Reads the few HTTP requests of the Wi-Fi setup page. Plain C, no board code; tested on a PC: tests/setup_test.py
#include <stdbool.h>

typedef struct {
    bool post;
    const char *path;       // without "?..."
    char *body;             // "" when there is none
} setup_req_t;

#define SETUP_SSID_MAX  32
#define SETUP_PWD_MAX   64

// buf holds len received bytes and a 0 after them. Returns 0: more to come, 200: req is filled in (points into buf),
// else the HTTP status to answer with. cap: longest request that fits.
int setup_http_parse(char *buf, int len, int cap, setup_req_t *req);

// One field of a form body. Returns its length, -1 when it is missing, -2 when it is broken or does not fit.
int setup_form_get(const char *body, const char *name, char *out, int size);

// ["name","name"...]; leaves out names that are not UTF-8 and those that no longer fit. Returns the length.
int setup_json_names(const char (*names)[SETUP_SSID_MAX + 1], int n, char *out, int size);
