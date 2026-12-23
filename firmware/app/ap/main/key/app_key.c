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
#include "common.h"

#if CONFIG_LCD
#include "display_module.h"
#include "app_ui.h"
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

static void _trigger_key_event(app_event_t app_event)
{
    if (app_event == APP_EVENT_NONE) {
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
#endif
        default:
            LOGW("unknown app event: %d\r\n", app_event);
            break;
    }
}

// The touch pad on the top (TTP223) sometimes presses itself every 0.6 to 3 s for minutes. Nobody taps that
// often: after CHATTER_NUM events in CHATTER_MS it is ignored until it has been quiet for CHATTER_MS.
#define CHATTER_NUM     3
#define CHATTER_MS      10000

static bool _is_chatter(uint32_t gpio_id)
{
    static uint32_t at[CHATTER_NUM];
    static uint32_t count;
    static bool chatter;
    uint32_t now = rtos_get_time();

    if (gpio_id != TOUCH_KEY_GPIO) {
        return false;
    }
    uint32_t last = count ? at[(count - 1) % CHATTER_NUM] : now - CHATTER_MS;
    at[count++ % CHATTER_NUM] = now;
    if (chatter) {
        chatter = now - last < CHATTER_MS;
    } else if (count >= CHATTER_NUM && now - at[count % CHATTER_NUM] < CHATTER_MS) {
        chatter = true;
        LOGW("touch pad presses itself, ignored until it is quiet\r\n");
    }
    return chatter;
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
    if (config && !_is_chatter(gpio_id)) {
        _trigger_key_event(config->short_event);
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
    if (config && !_is_chatter(gpio_id)) {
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
    if (config && !_is_chatter(gpio_id)) {
        _trigger_key_event(config->double_event);
    }
}

int key_app_get_power_gpio(void)
{
    for (uint32_t i = 0; i < key_config_size; i++) {
        if (key_config[i].gpio_id >= GPIO_NUM) {
            continue;
        }

        if ((key_config[i].short_event == APP_EVENT_SHUTDOWN) || 
            (key_config[i].double_event == APP_EVENT_SHUTDOWN) || 
            (key_config[i].long_event == APP_EVENT_SHUTDOWN)) {
            return key_config[i].gpio_id;
        }
    }

    return -1;
}

void key_app_register_wakeup_source(void)
{
    for (uint32_t i = 0; i < key_config_size; i++) {
        if (key_config[i].gpio_id >= GPIO_NUM) {
            LOGE("invalid GPIO: %d\r\n", key_config[i].gpio_id);
            continue;
        }

        if ((key_config[i].short_event == APP_EVENT_SHUTDOWN) || 
            (key_config[i].double_event == APP_EVENT_SHUTDOWN) || 
            (key_config[i].long_event == APP_EVENT_SHUTDOWN)) {
            if (key_config[i].active_level == LOW_LEVEL_TRIGGER) {
                bk_gpio_register_wakeup_source(key_config[i].gpio_id, GPIO_INT_TYPE_FALLING_EDGE);
                LOGI("register wakeup source %d falling edge\r\n", key_config[i].gpio_id);
            } else {
                bk_gpio_register_wakeup_source(key_config[i].gpio_id, GPIO_INT_TYPE_RISING_EDGE);
                LOGI("register wakeup source %d rising edge\r\n", key_config[i].gpio_id);
            }
        }
    }
}

void key_app_init(void)
{
    int ret = BK_OK;

    key_initialization();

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