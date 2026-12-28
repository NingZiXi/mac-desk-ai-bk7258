// Tools of this device for the xiaozhi server (MCP): what the user can ask for by voice besides the volume.
// Try them without the server: ap_cmd mcp <tool> [name=value ...]
#include "iot_devices.h"
#include "mcp_property.h"
#include "mcp_server.h"
#include "dialog_module.h"
#include "app_ui.h"
#include "battery.h"
#include "countdown.h"
#include "muyu.h"
#include "system_manager.h"
#include "common.h"
#include "update.h"
#include <stdio.h>
#include <string.h>

#define MAX_MINUTES     600

static void _reply(mcp_cf_t *msg, bool ok, const char *text)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *content = cJSON_AddArrayToObject(root, "content");
    cJSON *item = cJSON_CreateObject();

    cJSON_AddStringToObject(item, "type", "text");
    cJSON_AddStringToObject(item, "text", text);
    cJSON_AddItemToArray(content, item);
    cJSON_AddBoolToObject(root, "isError", !ok);
    char *s = cJSON_PrintUnformatted(root);
    if (s) {
        mcp_server_instance()->reply_result(msg->id, s);
        cJSON_free(s);
    }
    cJSON_Delete(root);
}

static int _int(const cJSON *args, const char *name, int def)
{
    const cJSON *v = cJSON_GetObjectItem(args, name);
    return cJSON_IsNumber(v) ? v->valueint : def;
}

static const char *_str(const cJSON *args, const char *name)
{
    const cJSON *v = cJSON_GetObjectItem(args, name);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static const char *_skin_name(void)
{
    app_ui_skin_e s = app_ui_get_skin();
    return s == APP_UI_SKIN_MAC ? "mac" : s == APP_UI_SKIN_FACE ? "face" : "text";
}

static void _status(mcp_cf_t *msg)
{
    battery_t b = battery_get();
    countdown_t c;
    cJSON *root = cJSON_CreateObject();

    if (b.percent >= 0) {
        cJSON_AddNumberToObject(root, "battery_percent", b.percent);
        cJSON_AddBoolToObject(root, "charging", b.charging);
    } else {
        cJSON_AddStringToObject(root, "battery", "no battery connected");
    }
    cJSON_AddBoolToObject(root, "usb_power", b.usb);
    cJSON_AddStringToObject(root, "firmware", USER_AGENT_VER);
    cJSON_AddStringToObject(root, "new_firmware", update_get().version);
    cJSON_AddNumberToObject(root, "volume", dialog_module_instance()->m_spk_volume);
    cJSON_AddNumberToObject(root, "brightness", app_ui_get_brightness());
    cJSON_AddStringToObject(root, "skin", _skin_name());
    cJSON_AddNumberToObject(root, "merits", muyu_total());
    countdown_get(&c);
    if (c.state == COUNTDOWN_OFF) {
        cJSON_AddStringToObject(root, "timer", "none");
    } else {
        cJSON *t = cJSON_AddObjectToObject(root, "timer");
        cJSON_AddStringToObject(t, "kind", c.rounds ? (c.rest ? "pomodoro break" : "pomodoro work") : "countdown");
        cJSON_AddNumberToObject(t, "seconds_left", c.left);
        if (c.rounds) {
            cJSON_AddNumberToObject(t, "round", c.round);
            cJSON_AddNumberToObject(t, "rounds", c.rounds);
        } else {
            cJSON_AddStringToObject(t, "label", c.label);
        }
    }
    char *s = cJSON_PrintUnformatted(root);
    _reply(msg, s != NULL, s ? s : "out of memory");
    cJSON_free(s);
    cJSON_Delete(root);
}

static void _brightness(mcp_cf_t *msg)
{
    cJSON *args = cJSON_Parse(msg->arg_json);
    int v = _int(args, "brightness", -1);

    if (v < 0 || v > 100) {
        _reply(msg, false, "brightness must be a number from 5 to 100");
    } else {
        app_ui_set_brightness(v);
        _reply(msg, true, "true");
    }
    cJSON_Delete(args);
}

static void _skin(mcp_cf_t *msg)
{
    cJSON *args = cJSON_Parse(msg->arg_json);
    const char *s = _str(args, "skin");

    if (strcmp(s, "mac") == 0 || strcmp(s, "face") == 0) {
        app_ui_set_skin(s[0] == 'm' ? APP_UI_SKIN_MAC : APP_UI_SKIN_FACE);
        _reply(msg, true, "true");
    } else {
        _reply(msg, false, "skin must be mac or face");
    }
    cJSON_Delete(args);
}

static void _play(mcp_cf_t *msg)
{
    cJSON *args = cJSON_Parse(msg->arg_json);
    const char *s = _str(args, "name");
    char err[96];

    if (app_ui_play(s[0] ? s : "random")) {
        _reply(msg, true, "true");
    } else {
        snprintf(err, sizeof(err), "the skin in use (%s) does not have this scene", _skin_name());
        _reply(msg, false, err);
    }
    cJSON_Delete(args);
}

static void _timer(mcp_cf_t *msg)
{
    cJSON *args = cJSON_Parse(msg->arg_json);
    int m = _int(args, "minutes", 0), s = _int(args, "seconds", 0);

    if (m < 0 || m > MAX_MINUTES || s < 0 || s > MAX_MINUTES * 60 || m * 60 + s == 0) {
        _reply(msg, false, "give a time between 1 second and 600 minutes");
    } else {
        bool ok = countdown_start(m * 60 + s, _str(args, "label"));
        _reply(msg, ok, ok ? "true" : "out of memory");
    }
    cJSON_Delete(args);
}

static void _pomodoro(mcp_cf_t *msg)
{
    cJSON *args = cJSON_Parse(msg->arg_json);
    int w = _int(args, "work_minutes", 25), r = _int(args, "break_minutes", 5), n = _int(args, "rounds", 4);

    if (w < 1 || w > 180 || r < 1 || r > 60 || n < 1 || n > 12) {
        _reply(msg, false, "work 1 to 180 minutes, break 1 to 60 minutes, 1 to 12 rounds");
    } else {
        bool ok = countdown_pomodoro(w * 60, r * 60, n);
        _reply(msg, ok, ok ? "true" : "out of memory");
    }
    cJSON_Delete(args);
}

static void _timer_stop(mcp_cf_t *msg)
{
    _reply(msg, true, countdown_stop() ? "stopped" : "no timer was running");
}

static void _muyu_start(mcp_cf_t *msg)
{
    char text[128];

    muyu_open();
    system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_LAST_SENTENCE);      // or it listens on and hides the game
    snprintf(text, sizeof(text), "It opens as soon as you have finished speaking. Merits so far: %d. Say one short sentence, no question.", muyu_total());
    _reply(msg, true, text);
}

static void _muyu_stop(mcp_cf_t *msg)
{
    muyu_close();
    _reply(msg, true, "true");
}

static void _install(mcp_cf_t *msg)
{
    const char *why = update_install();
    _reply(msg, !why, why ? why : "It starts when this dialog is over, takes about 2 minutes and restarts the device. Say goodbye now.");
}

static property_list_t *_tool(char *name, char *description, void (*cb)(mcp_cf_t *))
{
    property_list_t *t = mcp_property_list_init();

    if (t) {
        t->name = name;
        t->description = description;
        t->func_cb = cb;
        mcp_server_instance()->add_tool(t);
    }
    return t;
}

static void _arg_int(property_list_t *t, char *name, int min, int max, int def)     // def < min: none
{
    property_t p = {.name = name, .type = PROPERTY_TYPE_INT, .has_min_val = true, .min_val = min,
                    .has_max_val = true, .max_val = max, .has_default_val = def >= min};
    p.value.int_value = def;
    if (t) {
        mcp_property_list_add_node(t, &p);
    }
}

static void _arg_str(property_list_t *t, char *name)
{
    property_t p = {.name = name, .type = PROPERTY_TYPE_STR};
    if (t) {
        mcp_property_list_add_node(t, &p);
    }
}

int iot_desk_tool_init(void)
{
    property_list_t *t;

    _tool("self.get_device_status",
          "Current state of this device: battery, USB power, volume, screen brightness, skin, merits of the wooden fish (功德), firmware version, a "
          "newer firmware if there is one, and the running timer with the seconds left. Use it to answer questions about them, and before relative changes "
          "such as 'a bit brighter'.", _status);

    t = _tool("self.screen.set_brightness", "Set the brightness of the screen in percent.", _brightness);
    _arg_int(t, "brightness", APP_UI_BRIGHTNESS_MIN, 100, -1);

    t = _tool("self.screen.set_skin",
              "Change how the screen looks. skin: 'mac' = little Macintosh computer (小 Mac), "
              "'face' = big face (大表情).", _skin);
    _arg_str(t, "skin");

    t = _tool("self.screen.play",
              "Show a scene or a face on the screen, for example when the user asks you to perform or to show "
              "something. name: 'random', or in both skins the faces happy sleep wink love laugh shock shy cool "
              "sad cry angry dizzy pet eat; skin 'mac' has the scenes walk fishing space rain droste balloon xray "
              "print cascade ufo piano globe surf parade; skin 'face' has the scenes planet fall giant hole train "
              "fish garden melt blocks snake pong clock kaleido ghost.", _play);
    _arg_str(t, "name");

    t = _tool("self.timer.start",
              "Start a countdown on the screen; the device chimes when it is over. It replaces a running one. "
              "label: what it is for, at most 6 Chinese characters, may be empty.", _timer);
    _arg_int(t, "minutes", 0, MAX_MINUTES, 0);
    _arg_int(t, "seconds", 0, MAX_MINUTES * 60, 0);
    _arg_str(t, "label");

    t = _tool("self.timer.start_pomodoro",
              "Start a pomodoro (番茄钟): work and break in turn, with a chime at every change.", _pomodoro);
    _arg_int(t, "work_minutes", 1, 180, 25);
    _arg_int(t, "break_minutes", 1, 60, 5);
    _arg_int(t, "rounds", 1, 12, 4);

    _tool("self.game.wooden_fish",
          "Open the wooden fish game (敲木鱼, 电子木鱼, 积功德): the user strikes the top of the device or the screen, "
          "every strike is one merit (功德).", _muyu_start);
    _tool("self.game.wooden_fish_stop", "Close the wooden fish game (不敲木鱼了).", _muyu_stop);

    _tool("self.firmware.update", "Install the newer firmware (系统升级). Only when the user asks for it.", _install);
    _tool("self.timer.stop", "Cancel the countdown or pomodoro, or silence its chime.", _timer_stop);
    return 0;
}
