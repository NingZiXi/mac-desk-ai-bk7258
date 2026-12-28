#pragma once
#include <stdbool.h>

// Online updates: looks for a signed update.txt (scripts/release.py) at UPDATE_URLS once a day and installs only when
// the user says so. The package goes to the OTA partition, but its first sector, without which the boot loader ignores
// it, is written last, after size, hash and signature were found right.

typedef enum {
    UPDATE_NONE,
    UPDATE_LOADING,
    UPDATE_READY,           // about to restart
    UPDATE_FAILED,          // why; for some seconds
    UPDATE_DONE,            // the first start with the new version, for some seconds
} update_state_e;

typedef struct {
    update_state_e state;
    int percent;            // while loading
    bool offer;             // there is a new version the user was not asked about yet
    const char *version;    // the new version, "" = none known
    const char *notes;
    const char *why;
} update_t;

void update_init(void);             // at power-on, after the settings
void update_online(void);           // the server can be reached: looks a minute later, then once a day
update_t update_get(void);

void update_check(const char *url); // now; NULL = the usual place. Any place will do, the signature counts
const char *update_install(void);   // as soon as nobody talks; NULL = it will, else why not
bool update_busy(void);             // no dialogs, please

void update_asked(bool on_screen);  // the question appears / is gone
bool update_key(void);              // the key was pressed; true = it was the answer to the question
