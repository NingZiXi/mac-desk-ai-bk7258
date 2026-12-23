#pragma once
// Wi-Fi setup with a phone: an open hot spot and one web page (ui-design/wifi-setup.html).
#include <stdbool.h>
#include "setup_http.h"

#define WIFI_SETUP_AP_NAME  "MacDesk"            // "-" and the end of the MAC address follow
#define WIFI_SETUP_AP_IP    "192.168.188.1"      // also in mac_draw.c and captive_dns.c

typedef struct {
    char ssid[SETUP_SSID_MAX + 1];
    char pwd[SETUP_PWD_MAX + 1];
} net_info_t;                                    // stored in easyflash as it is

// Runs until wifi_setup_finish(). The name and password go out as SYSTEM_EVENT_NET_CONFIGING.
// page_only: only serve the page on the network we are on, for 10 minutes; what is sent is checked but not used.
int wifi_setup_start(bool page_only);
void wifi_setup_finish(void);

const char *wifi_setup_ap_name(void);            // "MacDesk-B512"
