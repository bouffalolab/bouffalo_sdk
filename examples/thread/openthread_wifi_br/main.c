
#include <assert.h>

#include <FreeRTOS.h>
#include <task.h>

#include <bl_sys.h>
#include <log.h>
#include <mm.h>

#if defined(BL616)
#include <rfparam_adapter.h>
#include "bl616.h"
#elif defined(BL616CL)
#include <rfparam_adapter.h>
#include "bl616cl_glb.h"
#elif defined(BL618DG)
#include <rfparam_adapter.h>
#include "bl618dg_glb.h"
#elif defined(BL702L)
#include "bl702l.h"
#endif

#include <bflb_wdg.h>

#ifndef CONFIG_OT_HOST
#include <lmac154.h>
#endif

#include <wifi_mgmr_ext.h>
#if !defined(CONFIG_OT_HOST) && defined(CONFIG_LMAC154)
#include <wifi_mgmr_coex.h>
#endif
#include <wifi_mgmr.h>
#if defined(CONFIG_WL80211)
#include <wl80211.h>
#endif

#include <lwip/tcpip.h>
#include <lwip/dhcp6.h>
#include <lwip/igmp.h>
#include <lwip/nd6.h>

#include OPENTHREAD_PROJECT_CORE_CONFIG_FILE
#include <openthread/thread.h>
#include <openthread/dataset_ftd.h>
#include <openthread/platform/settings.h>
#include <openthread/cli.h>
#include <openthread_port.h>
#include <openthread_br.h>
#include <otbr_rtos_lwip.h>
#include <openthread_rest.h>

#include "board.h"
#include "shell.h"
#include "async_event.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/
#define OT_APP_NOTIFY_WIFI_INIT_EVENT       0x01000000
#define OT_APP_NOTIFY_WIFI_CONNECTED_EVENT  0x02000000
#define OT_APP_NOTIFY_WIFI_IP_EVENT         0x04000000
#define OT_APP_NOTIFY_WIFI_DISCONNECT_EVENT 0x08000000

/****************************************************************************
 * Private Data
 ****************************************************************************/
static struct bflb_device_s *uart0;

static char otbr_wifi_ssid[33];
static char otbr_wifi_pass[65];

/****************************************************************************
 * Functions
 ****************************************************************************/
extern void shell_init_with_task(struct bflb_device_s *shell);

otbr_lwip_netif_type_t otbr_getInfraNetif(void)
{
#if defined(CONFIG_WL80211)
    extern struct netif vif2netif[];
    return (otbr_lwip_netif_type_t)&vif2netif[WL80211_VIF_STA];
#else
    return (otbr_lwip_netif_type_t)wifi_mgmr_netif_get(MGMR_VIF_STA);
#endif
}

static void wifi_netif_init_callback(void *arg)
{
    struct netif *staNetif = (struct netif *)arg;

    if (staNetif) {
        if (!(staNetif->flags & NETIF_FLAG_IGMP))
        {
            staNetif->flags |= NETIF_FLAG_IGMP;
            const err_t error = igmp_start(staNetif);
            if (error != ERR_OK)
            {
                staNetif->flags &= ~NETIF_FLAG_IGMP;
                LOG_E("Failed to start IGMP: %d", error);
            }
        }

        bool restartNd6 = false;
        if (ip6_addr_isany(netif_ip6_addr(staNetif, 0)))
        {
            netif_create_ip6_linklocal_address(staNetif, 1);
            restartNd6 = true;
        }

        if (!staNetif->ip6_autoconfig_enabled)
        {
            netif_set_ip6_autoconfig_enabled(staNetif, 1);
            restartNd6 = true;
        }

        if (restartNd6)
        {
            const err_t error = dhcp6_enable_stateless(staNetif);
            if (error != ERR_OK)
            {
                LOG_E("Failed to enable stateless DHCPv6: %d", error);
            }
            nd6_restart_netif(staNetif);
        }
    }
}

static void wifi_event_handler(async_input_event_t ev, void *priv)
{
    uint32_t code = ev->code;

     switch (code) {
        case CODE_WIFI_ON_INIT_DONE: {
        } break;
        case CODE_WIFI_ON_MGMR_DONE: {
        } break;
        case CODE_WIFI_ON_SCAN_DONE: {
        } break;
        case CODE_WIFI_ON_CONNECTED: {
            LOG_I("Wi-Fi connected\r\n");
            OT_APP_NOTIFY(OT_APP_NOTIFY_WIFI_CONNECTED_EVENT);
        } break;
        #ifdef CODE_WIFI_ON_GOT_IP_ABORT
        case CODE_WIFI_ON_GOT_IP_ABORT: {
            LOG_W("Wi-Fi IP acquisition aborted\r\n");
        } break;
        #endif
        #ifdef CODE_WIFI_ON_GOT_IP_TIMEOUT
        case CODE_WIFI_ON_GOT_IP_TIMEOUT: {
            LOG_W("Wi-Fi IP acquisition timed out\r\n");
        } break;
        #endif
        case CODE_WIFI_ON_GOT_IP: {
            LOG_I("Wi-Fi IP acquired; free heap=%u bytes\r\n", (unsigned)kfree_size(0));
            OT_APP_NOTIFY(OT_APP_NOTIFY_WIFI_IP_EVENT);
        } break;
        case CODE_WIFI_ON_DISCONNECT: {
            LOG_W("Wi-Fi disconnected\r\n");
            OT_APP_NOTIFY(OT_APP_NOTIFY_WIFI_DISCONNECT_EVENT);
        } break;
        default: {
        }
    }
}

static void prvInitTask(void *pvParameters)
{
    uint16_t valueLength;

    LOG_I("Starting wifi ...\r\n");

    otPlatSettingsInit(NULL, NULL, 0);

    memset(otbr_wifi_ssid, 0, sizeof(otbr_wifi_ssid));
    memset(otbr_wifi_pass, 0, sizeof(otbr_wifi_pass));

    valueLength = sizeof(otbr_wifi_ssid);
    otPlatSettingsGet(NULL, 0xff01, 0, (uint8_t *)otbr_wifi_ssid, &valueLength);
    valueLength = sizeof(otbr_wifi_pass);
    otPlatSettingsGet(NULL, 0xff02, 0, (uint8_t *)otbr_wifi_pass, &valueLength);
    LOG_I("Loaded Wi-Fi credentials (SSID length %u)\r\n",
          (unsigned)strlen(otbr_wifi_ssid));

    async_register_event_filter(EV_WIFI, wifi_event_handler, NULL);

    memset(otbr_getThreadNetif(), 0, sizeof(struct netif));
    LOG_I("Starting OpenThread task ...\r\n");
    otrStart();

    vTaskDelete(NULL);
}

void otrAppProcess(ot_system_event_t sevent) 
{
    if (OT_APP_NOTIFY_WIFI_INIT_EVENT & sevent) {
#if !defined (CONFIG_OT_HOST) && defined (CONFIG_LMAC154)
        int iret = wifi_mgmr_coex_duty_set(30);
        if (iret != 0) {
            LOG_E("Failed to set coexistence duty cycle with error code: %d\r\n", iret);
            return;
        }

        iret = wifi_mgmr_coex_protection_set(true);
        if (iret != WIFI_MGMR_COEX_OK) {
            LOG_E("Failed to enable Wi-Fi coexistence protection: %d\r\n", iret);
        } 

#endif

        if (strlen(otbr_wifi_ssid) > 0) {
#if defined(CONFIG_WL80211)
            wifi_mgmr_sta_connect_params_t conn_param = { 0 };
            snprintf(conn_param.ssid, sizeof(conn_param.ssid), "%s", otbr_wifi_ssid);
            snprintf(conn_param.key, sizeof(conn_param.key), "%s", otbr_wifi_pass);
            conn_param.use_dhcp = 1;
            conn_param.quick_connect = 1;
            int iret = wifi_mgmr_sta_connect(&conn_param);
#else
            int iret = wifi_mgmr_sta_quickconnect(otbr_wifi_ssid, otbr_wifi_pass, 0, 0);
#endif
            if (iret != 0) {
                LOG_E("Wi-Fi connection request failed: %d\r\n", iret);
            }
        }

    }

    if (OT_APP_NOTIFY_WIFI_DISCONNECT_EVENT & sevent) {
#if !defined (CONFIG_OT_HOST) && defined (CONFIG_LMAC154)
        /* Runs in the OT task: blocking coex control is safe here. */
        int iret = wifi_mgmr_coex_stop();
        if (iret != WIFI_MGMR_COEX_OK) {
            LOG_W("Coexistence stop on disconnect: %d\r\n", iret);
        }
#endif
    }

    if (OT_APP_NOTIFY_WIFI_CONNECTED_EVENT & sevent) {
        struct netif *sta = (struct netif *)otbr_getInfraNetif();
        if (sta) {
            err_t err = tcpip_callback(wifi_netif_init_callback, sta);
            if (err != ERR_OK) {
                LOG_E("Failed to schedule Wi-Fi netif initialization: %d\r\n", err);
            }
        }
    }

    if (OT_APP_NOTIFY_WIFI_IP_EVENT & sevent) {
#if !defined (CONFIG_OT_HOST) && defined (CONFIG_LMAC154)
        struct wifi_mgmr_coex_board_config board;
        uint8_t channel;
        int iret = wifi_mgmr_coex_board_config_get(&board);

        if (iret != WIFI_MGMR_COEX_BOARD_CONFIG_OK) {
            LOG_E("Coexistence board config is not available: %d\r\n", iret);
        } else if (wifi_mgmr_sta_channel_get(&channel) != 0) {
            LOG_E("Cannot read the connected Wi-Fi channel for coexistence\r\n");
        } else if (board.topology ==
                   WIFI_MGMR_COEX_BOARD_STANDALONE_DUAL_ANT) {
            /* The SDK applies the dual-antenna hardware profile automatically. */
        } else if (channel >= 1 && channel <= 14) {
            /* Start PS-PTA only after DHCP reports a bound IP address. */
            iret = wifi_mgmr_sta_ps_exit();
            if (iret != 0) {
                LOG_E("Failed to disable STA power save before PS-PTA: %d\r\n", iret);
            } else {
                iret = wifi_mgmr_coex_start();
                if (iret != WIFI_MGMR_COEX_OK) {
                    LOG_E("Failed to start 2.4 GHz PS-PTA: %d\r\n", iret);
                }
            }
        } else if (channel >= 36 &&
                   board.topology == WIFI_MGMR_COEX_BOARD_COMBO_SHARED_PATH) {
            LOG_W("BL618DG combo coexistence currently supports 2.4 GHz only\r\n");
        } else if (channel >= 36) {
            LOG_I("5 GHz coexistence uses the automatic hardware profile\r\n");
        } else {
            LOG_E("Unsupported Wi-Fi channel %u for coexistence\r\n", channel);
        }
#endif

        wifi_mgmr_sta_autoconnect_enable();

        if (strlen(otbr_wifi_ssid) == 0) {
            wifi_mgmr_connect_ind_stat_info_t ind;
            memset(&ind, 0, sizeof(wifi_mgmr_connect_ind_stat_info_t));

            if (0 == wifi_mgmr_sta_connect_ind_stat_get(&ind)) {
                memcpy(otbr_wifi_ssid, ind.ssid, sizeof(otbr_wifi_ssid));
                memcpy(otbr_wifi_pass, ind.passphr, sizeof(otbr_wifi_pass));

                otPlatSettingsSet(NULL, 0xff01, (uint8_t *)otbr_wifi_ssid, sizeof(otbr_wifi_ssid));
                otPlatSettingsSet(NULL, 0xff02, (uint8_t *)otbr_wifi_pass, sizeof(otbr_wifi_pass));
            }
        }
    }
}

void otrInitUser(otInstance * instance)
{
    otOperationalDataset ds;

    otAppCliInit((otInstance * )instance);

    if (!otDatasetIsCommissioned(otrGetInstance())) {

        if (OT_ERROR_NONE != otDatasetCreateNewNetwork(otrGetInstance(), &ds)) {
            printf("Failed to create dataset for Thread Network\r\n");
        }

        if (OT_ERROR_NONE != otDatasetSetActive(otrGetInstance(), &ds)) {
            printf("Failed to set active dataset\r\n");
            return;
        }
    }

    otError error = otIp6SetEnabled(otrGetInstance(), true);
    if (error != OT_ERROR_NONE && error != OT_ERROR_ALREADY) {
        LOG_E("Failed to enable Thread IPv6: %d\r\n", error);
        return;
    }
    error = otThreadSetEnabled(otrGetInstance(), true);
    if (error != OT_ERROR_NONE && error != OT_ERROR_ALREADY) {
        LOG_E("Failed to start Thread: %d\r\n", error);
    } else {
        LOG_I("Thread auto-started\r\n");
    }

    otbr_netif_init();
    otbr_nat64_init(OPENTHREAD_OTBR_CONFIG_NAT64_CIDR);

#if LWIP_NETIF_HOSTNAME
    netif_set_hostname((struct netif *)otbr_getInfraNetif(), otbr_hostname());
#endif

    OT_APP_NOTIFY(OT_APP_NOTIFY_WIFI_INIT_EVENT);
}

#if defined(BL616) && defined(CONFIG_LMAC154)
void vApplicationTickHook( void )
{
    lmac154_monitor(10000);
}
#endif

int main(void)
{
#if defined(BL616)
    bl_sys_rstinfo_init();
#endif

    uart0 = bflb_device_get_by_name("uart0");
    shell_init_with_task(uart0);

    /* Wi-Fi and lwIP are initialized by SYSINIT. */

    openthread_httpd_init(8081);

    xTaskCreate(prvInitTask, "init", 1024, NULL, 15, NULL);
    return 0;
}
