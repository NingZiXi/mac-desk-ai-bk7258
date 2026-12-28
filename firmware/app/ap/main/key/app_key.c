#include <os/os.h>
#include <driver/gpio.h>
#include <driver/gpio_types.h>
#include <components/log.h>
#include <gpio_map.h>
#include "gpio_driver.h"
#include "key_main.h"
#include "multi_button.h"
#include "system_manager.h"
#include "dialog_module.h"
#include "app_key.h"
#include "update.h"
#include "common.h"

#if CONFIG_LCD
#include "display_module.h"
#include "app_ui.h"
#include "muyu.h"
#include "touch_key.h"
#endif

#define TAG "key"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

static app_key_config_t key_config[] = APP_KEY_CONFIG_TABLE;
static uint32_t key_config_size = sizeof(key_config) / sizeof(app_key_config_t);

static app_key_config_t* _find_key_config_by_gpio(uint32_t gpio_id)
{
    for (uint32_t i = 0; i < key_config_size; i++) {
        if (key_config[i].gpio_id == gpio_id) {
            return &key_config[i];
        }
    }
    return NULL;
}

static bool s_down_at_start;       // the press that woke the device up: neither talk nor forget the Wi-Fi

static void _trigger_key_event(app_event_t app_event)
{
    if (s_down_at_start) {
        s_down_at_start = false;
        return;
    }
    if (app_event == APP_EVENT_NONE) {
        return;
    }
    if (app_event == APP_EVENT_DIALOG ? update_key() : update_busy()) {
        return;
    }
    
    switch (app_event) {
        case APP_EVENT_VOLUME_UP:
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_SPK_UP);
            break;
        case APP_EVENT_VOLUME_DOWN:
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_SPK_DOWN);
            break;
        case APP_EVENT_SHUTDOWN:
            dialog_module_instance()->speaker_play_prompt_tone(PROMPT_SHUTDOWN);
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_DEV_DEEP_SLEEP);
            break;
        case APP_EVENT_DIALOG:
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_DIALOG_START);
            break;
        case APP_EVENT_FACTORY_RESET:
            dialog_module_instance()->speaker_play_prompt_tone(PROMPT_FACTORY_RESET);
            system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_FACTORY_RESET);
            break;
#if CONFIG_LCD
        case APP_EVENT_SKIN:
            app_ui_next_skin();
            break;
        case APP_EVENT_MUYU:
            if (muyu_is_visible()) {
                muyu_close();
            } else {
                int st = system_manager_instance()->m_system_status;
                muyu_open();
                if (st >= SYSTEM_STATUS_SERV_CONNECT_START && st <= SYSTEM_STATUS_PLAYING) {
                    system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_DIALOG_END);     // it is shown after a dialog
                }
            }
            break;
#endif
        default:
            LOGW("unknown app event: %d\r\n", app_event);
            break;
    }
}

void app_key_event(app_event_t event)
{
    _trigger_key_event(event);
}

// The button library takes two presses for a double one only when less than 0.1 s is between them, nobody is that
// quick. So a short press of a key that also has a double one waits for a second press. All of this runs in the timer task.
#define LOOK_MS         20
#define DOUBLE_LOOKS    16              // until the second press begins; the library reports the first 0.1 s after its end
#define REPORT_LOOKS    10              // from the end of the second press until the library reports it

static beken2_timer_t s_double_timer;
static app_key_config_t *s_first;       // pressed once until now
static int s_looks;

static void _double_over(void *a, void *b)
{
    app_key_config_t *config = s_first;

    if (!config) {
        return;
    }
    if (bk_gpio_get_input(config->gpio_id) == (config->active_level == HIGH_LEVEL_TRIGGER)) {
        s_looks = MAX(s_looks, REPORT_LOOKS);           // the second press has begun, see what it becomes
    }
    if (--s_looks > 0) {
        rtos_start_oneshot_timer(&s_double_timer);
        return;
    }
    s_first = NULL;
    _trigger_key_event(config->short_event);
}

static void _short_press(app_key_config_t *config)
{
    if (config->double_event == APP_EVENT_NONE || !rtos_is_oneshot_timer_init(&s_double_timer)) {
        _trigger_key_event(config->short_event);
    } else if (s_first == config) {
        s_first = NULL;
        rtos_stop_oneshot_timer(&s_double_timer);
        _trigger_key_event(config->double_event);
    } else {
        s_first = config;
        s_looks = DOUBLE_LOOKS;
        rtos_start_oneshot_timer(&s_double_timer);
    }
}

static void _key_short_press_cb(void *arg)
{
    BUTTON_S *handle = (BUTTON_S *)arg;
    uint32_t gpio_id = 0;
    app_key_config_t *config = NULL;

    if (handle == NULL) {
        LOGE("handle is NULL\r\n");
        return;
    }

    gpio_id = (uint32_t)(handle->user_data);
    LOGI("GPIO %d short press\r\n", gpio_id);
    
    config = _find_key_config_by_gpio(gpio_id);
    if (config) {
        _short_press(config);
    }
}

static void _key_long_press_cb(void *arg)
{
    BUTTON_S *handle = (BUTTON_S *)arg;
    uint32_t gpio_id = 0;
    app_key_config_t *config = NULL;

    if (handle == NULL) {
        LOGE("handle is NULL\r\n");
        return;
    }

    gpio_id = (uint32_t)(handle->user_data);
    LOGI("GPIO %d long press\r\n", gpio_id);
    
    config = _find_key_config_by_gpio(gpio_id);
    if (config) {
        s_first = NULL;
        _trigger_key_event(config->long_event);
    }
}

static void _key_double_press_cb(void *arg)
{
    BUTTON_S *handle = (BUTTON_S *)arg;
    uint32_t gpio_id = 0;
    app_key_config_t *config = NULL;

    if (handle == NULL) {
        LOGE("handle is NULL\r\n");
        return;
    }

    gpio_id = (uint32_t)(handle->user_data);
    LOGI("GPIO %d double press\r\n", gpio_id);
    
    config = _find_key_config_by_gpio(gpio_id);
    if (config) {
        s_first = NULL;
        _trigger_key_event(config->double_event);
    }
}

void key_app_register_wakeup_source(void)     // switched off because the battery is empty
{
    bk_gpio_register_wakeup_source(KEY1_GPIO, GPIO_INT_TYPE_FALLING_EDGE);
    bk_gpio_register_wakeup_source(CHG_STAT_GPIO, GPIO_INT_TYPE_FALLING_EDGE);     // charging begins
}

void key_app_init(void)
{
    int ret = BK_OK;

    key_initialization();
#if CONFIG_LCD
    touch_key_init();
#endif
    rtos_init_oneshot_timer(&s_double_timer, LOOK_MS, _double_over, NULL, NULL);
    s_down_at_start = bk_gpio_get_input(KEY1_GPIO) == 0;

    for (uint32_t i = 0; i < key_config_size; i++) {
        if (key_config[i].gpio_id >= GPIO_NUM) {
            LOGE("invalid GPIO: %d\r\n", key_config[i].gpio_id);
            continue;
        }

        ret = key_item_configure(
            key_config[i].gpio_id, 
            key_config[i].active_level, 
            _key_short_press_cb, 
            _key_double_press_cb, 
            _key_long_press_cb, 
            NULL, 
            NULL
        );
        
        if (ret != BK_OK) {
            LOGE("configure key error, gpio: %d, ret: %d\r\n", key_config[i].gpio_id, ret);
            continue;
        }
        
        LOGI("configure key success, gpio: %d\r\n", key_config[i].gpio_id);
    }
}