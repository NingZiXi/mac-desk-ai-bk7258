#pragma once
// The answers of the name server of the setup hot spot. Plain C, no board code; tested on a PC: tests/setup_test.py
#include <stdint.h>

// Answers one request: every name has the address ip, and no other kind of record (IPv6, HTTPS ...).
// Returns the length of the reply in out, 0 when there is nothing to answer. 300 bytes are enough for any reply.
int dns_reply(const uint8_t *q, int len, const uint8_t ip[4], uint8_t *out, int cap);
