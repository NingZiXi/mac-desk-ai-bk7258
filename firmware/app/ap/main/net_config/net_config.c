#include "net_config.h"
#include "system_manager.h"
#include "env_module.h"

#define TAG "STA"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

static uint8 g_wifi_error_send_once_flag = 0;
static int app_wifi_event_cb(void *arg, event_module_t event_module, int event_id, void *event_data)
{
    wifi_event_sta_disconnected_t *sta_disconnected;
    wifi_event_sta_connected_t *sta_connected;

    switch (event_id) {
        case EVENT_WIFI_STA_CONNECTED:
            sta_connected = (wifi_event_sta_connected_t *)event_data;
            LOGI("STA connected to %s\n", sta_connected->ssid);
            break;

        case EVENT_WIFI_STA_DISCONNECTED:
            sta_disconnected = (wifi_event_sta_disconnected_t *)event_data;
            LOGI("STA disconnected, reason(%d)\n", sta_disconnected->disconnect_reason);
            if(WIFI_REASON_WRONG_PASSWORD == sta_disconnected->disconnect_reason)
            {
                if(g_wifi_error_send_once_flag)
                {
                    g_wifi_error_send_once_flag=0;
                    system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_PASSWORD_ERR);
                }
            }
            else if(WIFI_REASON_NO_AP_FOUND == sta_disconnected->disconnect_reason)
            {
                if(g_wifi_error_send_once_flag)
                {
                    g_wifi_error_send_once_flag=0;
                    system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_NO_AP);
                }
            }
            else
            {
                if(g_wifi_error_send_once_flag)
                {
                    g_wifi_error_send_once_flag=0;
                    system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_CONNECT_FAIL);
                }
            }
            // m_is_config stays: the SDK goes on trying, and the network is only stored if it still counts as set up here
            break;

        default:
            LOGI("rx event <%d %d>\n", event_module, event_id);
            break;
    }

    return BK_OK;
}


static int app_netif_event_cb(void *arg, event_module_t event_module, int event_id, void *event_data)
{
    netif_event_got_ip4_t *got_ip;

    switch (event_id) {
        case EVENT_NETIF_GOT_IP4:
            got_ip = (netif_event_got_ip4_t *)event_data;
            LOGI("%s got ip\n", got_ip->netif_if == NETIF_IF_STA ? "STA" : "unknown netif");
            if(net_config_instance()->m_is_config)
            {
                //通知ap配网模块完成，并退出
                wifi_setup_finish();
                
                system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_CONFIG_DONE);
            }
            else
            {
                g_wifi_error_send_once_flag=1;
                system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_CONNECTED);
            }
            net_config_instance()->m_is_config = false;
            break;

        default:
            LOGI("rx event <%d %d>\n", event_module, event_id);
            break;
    }

    return BK_OK;
}

static void wifi_event_handler_init(void)
{
	BK_LOG_ON_ERR(bk_event_register_cb(EVENT_MOD_WIFI, EVENT_ID_ALL, app_wifi_event_cb, NULL));
	BK_LOG_ON_ERR(bk_event_register_cb(EVENT_MOD_NETIF, EVENT_ID_ALL, app_netif_event_cb, NULL));
}
static void wifi_event_handler_deinit(void)
{
	BK_LOG_ON_ERR(bk_event_unregister_cb(EVENT_MOD_WIFI, EVENT_ID_ALL, app_wifi_event_cb));
	BK_LOG_ON_ERR(bk_event_unregister_cb(EVENT_MOD_NETIF, EVENT_ID_ALL, app_netif_event_cb));
}

static int net_config_set_info(net_info_t* info)
{
    if(info == NULL)
    {
        LOGI("set info NULL\n");
        return -1;
    }
    else
    {
        strncpy(net_config_instance()->m_net_info.ssid, info->ssid, WIFI_SSID_STR_LEN);
        strncpy(net_config_instance()->m_net_info.pwd, info->pwd, WIFI_PASSWORD_LEN);
    }

    return 0;
}

static int net_config_init(void)
{
    return 0;
}

static int net_config_start(void)
{
    net_config_t *net_module = net_config_instance();

    if(BK_OK == env_module_instance()->getNetInfo(&net_config_instance()->m_net_info))  //有配网信息
    {
        NET_LOGI("[%s][%d] ready connect wifi\r\n", __FUNCTION__, __LINE__);
        net_module->connect_ap(net_config_instance()->m_net_info.ssid, net_config_instance()->m_net_info.pwd, false);
    }
    else
    {
        NET_LOGI("[%s][%d] wifi info is NULL, start ap\r\n", __FUNCTION__, __LINE__);
        wifi_event_handler_deinit();
        system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_NULL);
        wifi_setup_start(false);
    }

    return 0;
}

static int net_config_stop(void)
{
    return 0;
}

static int net_config_deinit(void)
{
    return 0;
}

static int net_connect_ap(char *ssid, char *password, bool is_config)
{
    net_config_t *net_module = net_config_instance();
    wifi_sta_config_t sta_config = WIFI_DEFAULT_STA_CONFIG();

    g_wifi_error_send_once_flag = 1;
    wifi_event_handler_deinit();
    wifi_event_handler_init();
    os_snprintf(sta_config.ssid, WIFI_SSID_STR_LEN, "%s", ssid);
    os_snprintf(sta_config.password, WIFI_PASSWORD_LEN, "%s", password);
    bk_disable_mod_printf("WDRV", 1);       // it would print the password
    BK_LOG_ON_ERR(bk_wifi_sta_set_config(&sta_config));
    bk_disable_mod_printf("WDRV", 0);
    BK_LOG_ON_ERR(bk_wifi_sta_start());

    NET_LOGI("[%s][%d] connect %s, is_config:%d\r\n", __FUNCTION__, __LINE__, ssid, is_config);
    if(!is_config)
    {
        net_module->m_is_config = false;
        system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_NET_CONNECTING);
    }
    else
    {
        net_module->m_is_config = true;
    }

    return 0;
}


static net_config_t g_net_cfg = 
{
    .super.init = net_config_init,
    .super.start = net_config_start,
    .super.stop = net_config_stop,
    .super.deinit = net_config_deinit,
    .setNetInfo = net_config_set_info,
    .connect_ap = net_connect_ap,
};

net_config_t* net_config_instance(void)
{
    return &g_net_cfg;
}
