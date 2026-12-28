#ifndef __COMMON_H__
#define __COMMON_H__

#include <common/bk_include.h>

typedef enum {
    APP_EVENT_NONE = 0,
    APP_EVENT_VOLUME_UP,
    APP_EVENT_VOLUME_DOWN,
    APP_EVENT_SHUTDOWN,
    APP_EVENT_DIALOG,
    APP_EVENT_FACTORY_RESET,
    APP_EVENT_SKIN,
    APP_EVENT_MAX,
} app_event_t;

/*
 * Board: mac-desk-ai-bk7258 main board (see hardware/main-board/main-board_schematic.pdf).
 *   P0/P1   I2C (SCL/SDA): CST820 touch 0x15 + QMI8658A IMU 0x6A
 *   P2..P7  QSPI LCD (SCK, CS, IO0..IO3), CO5300 460x460 AMOLED
 *   P8 LCD_RST  P9 LCD_TE  P16 LCD_PWR_EN (1 = panel power on)
 *   P14 TP_RST  P15 TP_INT
 *   P41 PA_EN   (HT6872 CTRL, 1 = on, R48 pull-down on board)  -- module pin 38
 *   P43 KEY1    (SW3, active low, 10k pull-up + RC on board)   -- module pin 34
 *   P22 IMU_INT1  P23 TOUCH_OUT (TTP223, active high)
 *   P24 CHG_STAT_N  P21 CHG_DONE_N (TP4056, open drain, pulled up)
 *   P25 BAT_ADC (VBAT/2)  P28 VBUS_DET (VBUS*56/156)
 *   P10/P11 UART0 (download/log via CH340N)
 * The board has no switchable LDO (HW_LDO_GPIO of the Beken toy board is not defined).
 */
#define SPEAKER_PA_GPIO         GPIO_41
#define KEY1_GPIO               GPIO_43
#define CHG_STAT_GPIO           GPIO_24         // low while it charges
#define CHG_DONE_GPIO           GPIO_21         // low when the battery is full
#define TOUCH_KEY_GPIO          GPIO_23
#define LCD_PWR_EN_GPIO         GPIO_16

#define EYE_AVI_FILE            "/sd0/genie_eye.avi"

// LCD: driver in ui/lcd_qspi_co5300.c. Touch: ui/touch_cst820.c
#define LCD_BACKLIGHT_GPIO      LCD_PWR_EN_GPIO
#define LCD_WIDTH               460
#define LCD_HEIGHT              460
#define TOUCH_I2C_ID            I2C_ID_1        // P0 SCL, P1 SDA, shared with the IMU
#define TOUCH_RST_GPIO          GPIO_14
#define TOUCH_INT_GPIO          GPIO_15
/**
 * @brief Define the configuration of the LCD display.
 * @note see `disp_lcd_config_t`
 */
#define APP_LCD_CONFIG()                            \
{                                                   \
    .name = "co5300",                               \
    .is_dual = false,                               \
    .config = {                                     \
        .qspi = {                                   \
            .qspi_id = 1,                           \
            .rst_pin = GPIO_8,                      \
            .te_pin = GPIO_9,                       \
        }                                           \
    }                                               \
}

/**
 * @brief Define the key table.
 * @note see `app_key_config_t`
 */
/*
 * KEY1 (front button):   short = talk / interrupt, long = forget Wi-Fi and re-provision.
 * TOUCH (top copper pad): short = talk / interrupt, long (3 s) = next skin of the screen.
 * Power is a hardware slide switch, so no key maps to APP_EVENT_SHUTDOWN. With an empty battery the device
 * switches itself off (sense/battery.c); KEY1 or the charger start it again.
 */
#define TOUCH_KEY_ENABLE        0       // off: the pad presses itself (hardware, not solved yet)
#if TOUCH_KEY_ENABLE
#define TOUCH_KEY_ENTRY                             \
    {                                               \
        .gpio_id = TOUCH_KEY_GPIO,                  \
        .active_level = HIGH_LEVEL_TRIGGER,         \
        .short_event = APP_EVENT_DIALOG,            \
        .long_event = APP_EVENT_SKIN,               \
    },
#else
#define TOUCH_KEY_ENTRY
#endif

#define APP_KEY_CONFIG_TABLE                        \
{                                                   \
    {                                               \
        .gpio_id = KEY1_GPIO,                       \
        .active_level = LOW_LEVEL_TRIGGER,          \
        .short_event = APP_EVENT_DIALOG,            \
        .long_event = APP_EVENT_FACTORY_RESET,      \
    },                                              \
    TOUCH_KEY_ENTRY                                 \
}

#define USER_AGENT_NAME         "mac-desk-ai"
#define USER_AGENT_VER          "1.1.0"
// Where update.txt and the package of scripts/release.py are, tried in this order. The files are in a GitHub
// repository; GitHub itself cannot be reached from most networks in China, jsDelivr shows the same files.
// 2026-12-27 on the board: the first two answered every time within 2 s, the others now and then.
#define UPDATE_URLS \
    "https://gcore.jsdelivr.net/gh/NingZiXi/mac-desk-ai-releases@main/update.txt", \
    "https://testingcf.jsdelivr.net/gh/NingZiXi/mac-desk-ai-releases@main/update.txt", \
    "https://fastly.jsdelivr.net/gh/NingZiXi/mac-desk-ai-releases@main/update.txt", \
    "https://cdn.jsdelivr.net/gh/NingZiXi/mac-desk-ai-releases@main/update.txt"

#define DEV_WAKE_NAME            "小智"
#define DEV_WAKE_WORD            "hello"

#define SPEAKER_GAIN             0x24

#if CONFIG_IOT_DEV_CAMERA
#define CAMERA_I2C_ID           1         // I2C_ID_1
#define CAMERA_PWR_GPIO         GPIO_49
#define CAMERA_RST_GPIO         GPIO_28
#endif

#define DEFAULT_SPK_VOL         45
#define MIC_SAMPLE_RATE         16000
#define SPK_SAMPLE_RATE         16000
#define SPK_FRAME_DURATION      60

typedef struct{
    s32 (*init)(void);
    s32 (*start)(void);
    s32 (*stop)(void);
    s32 (*deinit)(void);
} super_module_t;

typedef enum{
    TASK_STATE_INIT,
    TASK_STATE_RUNNING,
    TASK_STATE_STOP
} task_state_e;

#endif
