#include <os/mem.h>
#include <os/str.h>
#include <os/os.h>
#include <string.h>
#include <components/bk_display.h>
#include <components/log.h>
#include "avi_player.h"
#include "lvgl.h"

#include "common.h"
#include "app_ui.h"
#include "display_module.h"

#define TAG "ui"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGV(format, ...) BK_LOGV(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

#define UI_BG_COLOR       0x2C2C2E
#define UI_TEXT_COLOR     0xFFFFFF

typedef struct {
    lv_obj_t *avi_img;
    lv_obj_t *root;
    lv_obj_t *container1;       // LCD1
    lv_obj_t *text_label1;
    lv_obj_t *container2;       // LCD2
    lv_obj_t *text_label2;
} app_ui_t;

typedef struct {
    app_ui_t ui;
    bool avi_enable;
    uint8_t avi_err_cnt;
    lv_img_dsc_t avi_desc;
    bk_avi_player_t *avi_player;
    beken_thread_t avi_player_thread;
} app_ui_ctx_t;

static app_ui_ctx_t s_ui_ctx = {0};

static bk_avi_player_config_t s_avi_player_cfg = {
    .file_path = EYE_AVI_FILE,
    .output_format = AVI_PLAYER_OUTPUT_FORMAT_RGB565,
    .segment_flag = true,
    .rgb565_byte_swap_flag = true,
};

static int _avi_player_reopen(void)
{
    bk_err_t ret = BK_OK;

    bk_avi_player_close();

    ret = bk_avi_player_open(&s_avi_player_cfg);
    if (ret != BK_OK) {
        LOGE("avi player open fail, ret: %d\r\n", ret);
        return ret;
    }

    s_ui_ctx.avi_player = bk_avi_player_get_handle();

    if (s_ui_ctx.avi_player->segment_flag == true) {
        s_ui_ctx.avi_desc.data = (const uint8_t *)s_ui_ctx.avi_player->segmentbuffer;
    } else {
        s_ui_ctx.avi_desc.data = (const uint8_t *)s_ui_ctx.avi_player->framebuffer;
    }

    return BK_OK;
}

static void avi_player_task_main(beken_thread_arg_t arg)
{
    bk_err_t ret = BK_OK;
    uint32_t delay_time = 0;
    uint32_t start_time, end_time;
    app_ui_ctx_t *ctx = (app_ui_ctx_t *)arg;
    bk_avi_player_t *handle = ctx->avi_player;

    handle->pos = 0;
    delay_time = 1000 / (uint32_t)handle->avi->fps;

    ctx->avi_enable = true;

    while (1) {
        if (!ctx->avi_enable) {
            rtos_delay_milliseconds(delay_time);
            continue;
        }

        if (handle->pos == handle->video_num) {
            handle->pos = 0;
        }

        // 为了解决 SD Card 异常重启导致 AVI 读取失败的问题
        if (ctx->avi_err_cnt >= 5) {
            ctx->avi_err_cnt = 0;
            LOGI("avi parse err exceed 5 times, reopen avi player\r\n");
            ret = _avi_player_reopen();
            if (ret != BK_OK) {
                LOGE("open avi player fail, ret: %d\r\n", ret);
                break;
            }
        }

        start_time = rtos_get_time();
        ret = bk_avi_player_video_parse();
        if (ret != BK_OK) {
            LOGE("bk_avi_video_prase_to_rgb565 fail, ret: %d\r\n", ret);
            handle->pos++;
            ctx->avi_err_cnt++;
            rtos_delay_milliseconds(delay_time);
            continue;
        } else {
            ctx->avi_err_cnt = 0;
        }
        end_time = rtos_get_time();
        LOGV("bk_avi_player_video_parse time: %d ms\n", end_time - start_time);

        handle->pos++;

        lv_img_set_src(ctx->ui.avi_img, &ctx->avi_desc);

        if (end_time - start_time > delay_time) {
            LOGV("bk_avi_player_video_parse time is too long, time: %d ms\n", end_time - start_time);
            rtos_delay_milliseconds(2);
        } else {
            rtos_delay_milliseconds(delay_time);
        }
    }

    ctx->avi_player_thread = NULL;
    rtos_delete_thread(NULL);
}

static int _avi_init(void)
{
    bk_err_t ret = BK_OK;

    s_ui_ctx.avi_player = bk_avi_player_get_handle();
    if (s_ui_ctx.avi_player == NULL) {
        ret = bk_avi_player_open(&s_avi_player_cfg);
        if (ret != BK_OK) {
            LOGE("open avi player fail, ret: %d\r\n", ret);
            return ret;
        }

        s_ui_ctx.avi_player = bk_avi_player_get_handle();
        if (s_ui_ctx.avi_player == NULL) {
            LOGE("get avi player handle fail\r\n");
            return BK_FAIL;
        }
    }

    s_ui_ctx.avi_desc.header.cf = LV_IMG_CF_TRUE_COLOR;
    s_ui_ctx.avi_desc.header.w = s_ui_ctx.avi_player->avi->height;
    s_ui_ctx.avi_desc.header.h = s_ui_ctx.avi_player->avi->width;
    s_ui_ctx.avi_desc.data_size = s_ui_ctx.avi_desc.header.w * s_ui_ctx.avi_desc.header.h * 2;

    if (s_ui_ctx.avi_player->segment_flag == true) {
        s_ui_ctx.avi_desc.data = (const uint8_t *)s_ui_ctx.avi_player->segmentbuffer;
    } else {
        s_ui_ctx.avi_desc.data = (const uint8_t *)s_ui_ctx.avi_player->framebuffer;
    }

    ret = rtos_create_thread(&s_ui_ctx.avi_player_thread,
                             6,
                             "avi_player_thread",
                             (beken_thread_function_t)avi_player_task_main,
                             1024 * 4,
                             (void *)&s_ui_ctx);
    if (ret != BK_OK) {
        LOGE("create avi player thread fail, ret: %d\r\n", ret);
        return BK_FAIL;
    }

    return BK_OK;
}

static int _find_active_code(char *text, char *code, int code_len)
{
    int i = 0;
    bool found = false;
    char *p = text;

    if (text == NULL || code == NULL || code_len <= 0) {
        return BK_ERR_PARAM;
    }

    code[0] = '\0';

    while (*p) {
        if (*p >= '0' && *p <= '9') {
            if (i >= code_len - 1) {
                break;
            }
            code[i++] = *p;
            found = true;
        } else {
            if (found) {
                break;
            }
        }
        p++;
    }

    code[i] = '\0';

    return BK_OK;
}

static void _disp_active_code(char *text)
{
    static bool act_code_flag = false;
    char code[8] = {0};
    char code1[4] = {0};
    char code2[4] = {0};

    LOGI("ui disp active code\r\n");

    if (act_code_flag) {
        return;
    }

    _find_active_code(text, code, sizeof(code));
    if (os_strlen(code) != 6) {
        LOGE("active code len error\r\n");
        return;
    }

    s_ui_ctx.avi_enable = false;

    os_strncpy(code1, code, 3);
    os_strncpy(code2, code + 3, 3);
    lv_label_set_text(s_ui_ctx.ui.text_label1, code1);
    lv_label_set_text(s_ui_ctx.ui.text_label2, code2);
    lv_obj_clear_flag(s_ui_ctx.ui.root, LV_OBJ_FLAG_HIDDEN);

    act_code_flag = true;

    return;
}

static void _disp_upgrade(void)
{
    LOGI("ui disp upgrade\r\n");

    s_ui_ctx.avi_enable = false;

    lv_label_set_text(s_ui_ctx.ui.text_label1, "Upgrade");
    lv_label_set_text(s_ui_ctx.ui.text_label2, "......");
    lv_obj_clear_flag(s_ui_ctx.ui.root, LV_OBJ_FLAG_HIDDEN);
}

static void _disp_avi(void)
{
    LOGI("ui disp avi\r\n");
    lv_obj_add_flag(s_ui_ctx.ui.root, LV_OBJ_FLAG_HIDDEN);
    s_ui_ctx.avi_enable = true;
}

int app_ui_init(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);

    _avi_init();

    s_ui_ctx.ui.avi_img = lv_img_create(screen);
    lv_img_set_src(s_ui_ctx.ui.avi_img, &s_ui_ctx.avi_desc);
    lv_obj_align(s_ui_ctx.ui.avi_img, LV_ALIGN_CENTER, 0, 0);

    s_ui_ctx.ui.root = lv_obj_create(screen);
    lv_obj_set_size(s_ui_ctx.ui.root, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_style_bg_color(s_ui_ctx.ui.root, lv_color_hex(UI_BG_COLOR), 0);
    lv_obj_set_style_border_width(s_ui_ctx.ui.root, 0, 0);
    lv_obj_set_style_pad_all(s_ui_ctx.ui.root, 0, 0);
    // 默认隐藏
    lv_obj_add_flag(s_ui_ctx.ui.root, LV_OBJ_FLAG_HIDDEN);
    
    // 创建content1对象 - LCD1
    s_ui_ctx.ui.container1 = lv_obj_create(s_ui_ctx.ui.root);
    lv_obj_set_size(s_ui_ctx.ui.container1, LCD_WIDTH, LCD_HEIGHT / 2);
    lv_obj_set_pos(s_ui_ctx.ui.container1, 0, 0);
    lv_obj_set_style_bg_color(s_ui_ctx.ui.container1, lv_color_hex(UI_BG_COLOR), 0);
    lv_obj_set_style_border_width(s_ui_ctx.ui.container1, 0, 0);
    lv_obj_set_style_pad_all(s_ui_ctx.ui.container1, 0, 0);
    
    // 创建content2对象 - LCD2
    s_ui_ctx.ui.container2 = lv_obj_create(s_ui_ctx.ui.root);
    lv_obj_set_size(s_ui_ctx.ui.container2, LCD_WIDTH, LCD_HEIGHT / 2);
    lv_obj_set_pos(s_ui_ctx.ui.container2, 0, LCD_HEIGHT / 2);
    lv_obj_set_style_bg_color(s_ui_ctx.ui.container2, lv_color_hex(UI_BG_COLOR), 0);
    lv_obj_set_style_border_width(s_ui_ctx.ui.container2, 0, 0);
    lv_obj_set_style_pad_all(s_ui_ctx.ui.container2, 0, 0);

    s_ui_ctx.ui.text_label1 = lv_label_create(s_ui_ctx.ui.container1);
    lv_obj_set_style_text_color(s_ui_ctx.ui.text_label1, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_ui_ctx.ui.text_label1, &lv_font_montserrat_32, 0);
    lv_obj_align(s_ui_ctx.ui.text_label1, LV_ALIGN_CENTER, 0, 0);
    
    s_ui_ctx.ui.text_label2 = lv_label_create(s_ui_ctx.ui.container2);
    lv_obj_set_style_text_color(s_ui_ctx.ui.text_label2, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_ui_ctx.ui.text_label2, &lv_font_montserrat_32, 0);
    lv_obj_align(s_ui_ctx.ui.text_label2, LV_ALIGN_CENTER, 0, 0);
    
    lv_scr_load(screen);

    return BK_OK;
}

void app_ui_display_wifi_status(bool status)
{
    return;
}

void app_ui_display_chat_message(char *text)
{
    if (text == NULL) {
        return;
    }

    if (os_strncmp(text, DISP_ACTIVED_TEXT, os_strlen(DISP_ACTIVED_TEXT)) == 0) {
        _disp_avi();
        return;
    } else if (os_strncmp(text, DISP_ACTIVE_CODE_TEXT, os_strlen(DISP_ACTIVE_CODE_TEXT)) == 0) {
        _disp_active_code(text);
        return;
    } else if (os_strncmp(text, DISP_UPGRADE_TEXT, os_strlen(DISP_UPGRADE_TEXT)) == 0) {
        _disp_upgrade();
        return;
    }

    return;
}

void app_ui_display_chat_emotion(char *emo)
{
    return;
}