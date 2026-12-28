#ifndef __APP_UI_H__
#define __APP_UI_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the UI module
 * 
 * This function initializes the UI module, including display, LVGL,
 * and other UI related components.
 * 
 * @return int Returns BK_OK on success, error code otherwise
 */
int app_ui_init(void);

/**
 * @brief Display WiFi connection status
 * 
 * This function displays the current WiFi connection status on the screen.
 * 
 * @param status WiFi connection status, true for connected, false for disconnected
 */
void app_ui_display_wifi_status(bool status);

/**
 * @brief Display chat message on screen
 * 
 * This function displays a text message on the chat interface.
 * 
 * @param text Pointer to the message text to be displayed
 */
void app_ui_display_chat_message(char *text);

/**
 * @brief Display what the user said (speech recognition result)
 * @param text Pointer to the text to be displayed
 */
void app_ui_display_user_message(char *text);

// Setting up a new device. why: shown until the next try, a constant; NULL = no problem
void app_ui_setup_failed(const char *why);
void app_ui_setup_code(const char *code);       // copied

/**
 * @brief Display chat emotion on screen
 * 
 * This function displays an emotion/emoji on the chat interface.
 * 
 * @param emo Pointer to the emotion identifier to be displayed
 */
void app_ui_display_chat_emotion(char *emo);

typedef enum {
    APP_UI_SKIN_FACE,           // the whole screen is one face, dreams when idle (default)
    APP_UI_SKIN_MAC,            // a little Mac with status bar, captions and dialog text
    APP_UI_SKIN_TEXT,           // state, bars and dialog text; only by command
} app_ui_skin_e;

/**
 * @brief Choose what the screen shows; kept over power-off. From any task, takes effect within 40 ms.
 */
void app_ui_set_skin(app_ui_skin_e skin);

/**
 * @brief Change between the big face and the little Mac. From any task or timer.
 */
void app_ui_next_skin(void);
app_ui_skin_e app_ui_get_skin(void);

#define APP_UI_BRIGHTNESS_MIN   5
void app_ui_set_brightness(int percent);    // remembered
int app_ui_get_brightness(void);

// Shows a scene or a face of the current skin once, name as in `ap_cmd lcd face`, or "random".
// false: this skin does not have it
bool app_ui_play(const char *name);

/**
 * @brief Set the local time, for the clock of the big face
 * @param epoch_ms Unix time in ms
 * @param tz_min offset of the local time in minutes
 */
void app_ui_set_time_zone(int min);         // minutes east of UTC
bool app_ui_set_time(int64_t epoch_ms);     // UTC; false: too early, there is no display yet

#ifdef __cplusplus
}
#endif
#endif