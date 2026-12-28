#pragma once
#include <stdbool.h>
#include "mac_draw.h"

// The wooden fish (电子木鱼): every strike on the touch key at the top or on the screen is one merit. The picture is
// MAC_MUYU (mac_muyu.inc). The merits are kept over power-off. All functions may be called from any task.

void muyu_open(void);
void muyu_close(void);
bool muyu_is_open(void);                // it closes itself when nobody strikes for some minutes

void muyu_visible(bool on);             // strikes count only while the picture is on the screen, e.g. not in a dialog
bool muyu_is_visible(void);

void muyu_strike(bool key);             // a finger on the screen, or on the touch key
void muyu_get(mac_muyu_t *m);           // for the picture
int muyu_total(void);
void muyu_clear(void);
