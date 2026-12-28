#include <os/os.h>
#include <os/mem.h>
#include <os/str.h>
#include "easyflash.h"
#include "env_module.h"
#include "wifi_setup.h"
#if (CONFIG_EASY_FLASH && CONFIG_EASY_FLASH_V4)
#include "bk_ef.h"
#endif

#define TAG "env"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

static net_info_t g_net_info = {0};

static int _env_get_net_config(net_info_t* net_cfg)
{
    bk_err_t ret = BK_FAIL;

    do{
        if((!net_cfg)){
            LOGE("param is NULL\r\n");
        }

        if(0 == os_strlen(g_net_info.ssid)){
            if(bk_get_env_enhance(SYS_DATA_WIFI_INFO, &g_net_info, sizeof(net_info_t)) <= 0)
            {
                LOGE("get wifi_info fail\r\n");
                ret = BK_FAIL;
            }
            else{
                ret = BK_OK;
            }

        }
        else{
            ret = BK_OK;
        }

        if(BK_OK == ret){
            os_memcpy(net_cfg, &g_net_info, sizeof(net_info_t));
            LOGI("ssid: %s\n", net_cfg->ssid);
        }
    }while(0);

    return ret;
}

static int _env_set_net_config(net_info_t *net_info)
{
    bk_err_t ret = BK_OK;

    if(!net_info)
    {
        LOGE("param is NULL\r\n");
        return BK_FAIL;
    }
    
    if(0 != os_memcmp(net_info, &g_net_info, sizeof(net_info)))
    {
        ret = bk_set_env_enhance(SYS_DATA_WIFI_INFO, net_info, sizeof(net_info_t));
        if(BK_OK == ret)
        {
            os_memcpy(&g_net_info, net_info, sizeof(net_info_t));
            LOGI("set wifi_info success\r\n");
        }
        else
        {
            LOGE("set wifi_info fail, ret: %d\r\n", ret);
        }
    }

    return ret;
}

static void _env_del_net_info(void)
{
    bk_set_env_enhance(SYS_DATA_WIFI_INFO, NULL, 0);
}

static int _env_get_spk_config(int* val)
{
    bk_err_t ret = BK_FAIL;

    do{
        if(bk_get_env_enhance(SYS_DATA_SPK_INFO, val, sizeof(int)) <= 0)
        {
            LOGE("get spk_info fail\r\n");
            ret = BK_FAIL;
        }
        else{
            LOGI("get spk_info success, val: %d\r\n", *val);
            ret = BK_OK;
        }
    }while(0);

    return ret;
}

static int _env_set_spk_config(int* val)
{
    bk_err_t ret = BK_OK;

    ret = bk_set_env_enhance(SYS_DATA_SPK_INFO, val, sizeof(int));
    if(BK_OK == ret)
    {
        LOGI("set spk_info success, val: %d\r\n", *val);
    }
    else
    {
        LOGE("set spk_info fail, ret: %d\r\n", ret);
    }

    return ret;
}

static void _env_del_spk_info(void)
{
    bk_set_env_enhance(SYS_DATA_SPK_INFO, NULL, 0);
}


static int _env_get_int(const char* key, int* val)
{
    int v = 0;

    if(bk_get_env_enhance(key, &v, sizeof(v)) != sizeof(v))
    {
        return BK_FAIL;         // never set
    }
    *val = v;
    return BK_OK;
}

static int _env_set_int(const char* key, int* val)
{
    bk_err_t ret = bk_set_env_enhance(key, val, sizeof(int));
    if(BK_OK != ret)
    {
        LOGE("set %s fail, ret: %d\r\n", key, ret);
    }
    return ret;
}

static int _env_get_skin(int* val)
{
    return _env_get_int(SYS_DATA_SKIN, val);
}

static int _env_set_skin(int* val)
{
    return _env_set_int(SYS_DATA_SKIN, val);
}

static int _env_get_brightness(int* val)
{
    return _env_get_int(SYS_DATA_BRIGHTNESS, val);
}

static int _env_set_brightness(int* val)
{
    return _env_set_int(SYS_DATA_BRIGHTNESS, val);
}

static int _env_get_merit(int* val)
{
    return _env_get_int(SYS_DATA_MERIT, val);
}

static int _env_set_merit(int* val)
{
    return _env_set_int(SYS_DATA_MERIT, val);
}

static int _env_module_init(void)
{
    easyflash_init(); 
    return 0;
}


static int _env_module_deinit(void)
{
    return 0;
}

static env_module_t g_env_module = 
{
    .super.init = _env_module_init,
    .super.deinit = _env_module_deinit,
    .setNetInfo = _env_set_net_config,
    .getNetInfo = _env_get_net_config,
    .delNetInfo = _env_del_net_info,
    .setSpkInfo = _env_set_spk_config,
    .getSpkInfo = _env_get_spk_config,
    .delSpkInfo = _env_del_net_info,
    .getSkin = _env_get_skin,
    .setSkin = _env_set_skin,
    .getBrightness = _env_get_brightness,
    .setBrightness = _env_set_brightness,
    .getMerit = _env_get_merit,
    .setMerit = _env_set_merit,
};

env_module_t* env_module_instance(void)
{
    return &g_env_module;
}

