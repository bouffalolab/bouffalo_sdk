/**
  ******************************************************************************
  * @file    at_wifi_main.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <timers.h>
#include <event_groups.h>

#include <lwip/tcpip.h>
#include <lwip/netdb.h>
#include <lwip/tcp.h>
#include <lwip/udp.h>
#include <lwip/altcp.h>
#include <lwip/altcp_tcp.h>
#include <lwip/altcp_tls.h>
#include <lwip/err.h>
#include <lwip/netif.h>
#include <lwip/netifapi.h>
#include <lwip/dns.h>

#include "at_main.h"
#include "at_core.h"
#include "at_port.h"
#include "at_pal.h"
#include "at_base_config.h"
#include "at_wifi_config.h"
#include "at_wifi_main.h"
#if defined(CONFIG_ATMODULE_BLUFI)
#include "at_ble_blufi.h"
#endif
#include "at_eth.h"
#include "at_net_main.h"
#include "at_wifi_mgmr.h"
#include "wifi_mgmr_ext.h"
#include "dhcp_server.h"

/* dns_getserver declared in lwip/dns.h */
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
#include "at_net_config.h"
#endif
#ifdef CONFIG_ATMODULE_NETHUB_WIFICHANNELAUTO
#include <nethub.h>
#endif
#include "at_utils_crypto.h"
#define DBG_TAG "MAIN"
#include "log.h"

#define AT_WIFI_MAIN_PRINTF AT_CMD_PRINTF

#define AT_WIFI_SUPPORT_STORE_CHANNEL
#define AT_WIFI_CONNECT_GOT_IP BIT(0)
#define AT_WIFI_CONNECT_FAILED BIT(1)
#define AT_WIFI_CONNECT_PENDING BIT(2)
#ifndef AT_RECONNECT_STACK
/* Allow for the nested Wi-Fi manager calls and logging during reconnect. */
#define AT_RECONNECT_STACK 512
#endif
#ifdef CONFIG_ATMODULE_WIFI_AP
static int wifi_ap_get_sta_ip(uint8_t mac[6], uint32_t *ip);
#endif

//static wifi_interface_t g_wifi_sta_interface = NULL;
//static wifi_interface_t g_wifi_ap_interface = NULL;
static int g_wifi_sta_is_connected = 0;
static int __attribute__((unused)) g_wifi_sta_use_dhcp = 0;
static int g_wifi_sta_disconnect_reason = 0;
static int __attribute__((unused)) g_wifi_sniffer_is_start = 0;
static int g_wifi_ap_is_start = 0;
static int g_wifi_reconnect_disable = 0;
static bool g_wifi_sta_got_ip;
static bool g_wifi_sta_wps_active;
#ifdef CONFIG_ATMODULE_WIFI_STA
static TaskHandle_t g_wifi_reconnect_task;
static bool g_wifi_reconnect_now;
#endif
static EventGroupHandle_t g_wifi_connect_events;

#if defined(CONFIG_ATMODULE_BLUFI)
static enum {
    STA_PROVISION_IDLE,
    STA_PROVISION_STARTING,
    STA_PROVISION_CONNECTING,
    STA_PROVISION_CANCELLED,
    STA_PROVISION_SAVING,
} sta_provision_state;
static wifi_sta_info sta_provision_profile;
static bool sta_join_starting;
#endif

#if 0
static bool g_wifi_driver_initialized = true;
#endif

#if LWIP_IPV6 && LWIP_NETIF_EXT_STATUS_CALLBACK
static netif_ext_callback_t g_wifi_ip6_callback;

static void wifi_ip6_event_dispatch(void *arg, uint32_t code)
{
    (void)arg;
    at_wifi_event_notify(NULL, code);
}

static void wifi_ip6_status_callback(struct netif *netif, netif_nsc_reason_t reason,
                                    const netif_ext_callback_args_t *args)
{
    int index;

    if (!(reason & LWIP_NSC_IPV6_ADDR_STATE_CHANGED) || !args ||
        netif != at_wifi_netif_get(AT_WIFI_VIF_STA)) {
        return;
    }

    index = args->ipv6_addr_state_changed.addr_index;
    if (ip6_addr_isvalid(args->ipv6_addr_state_changed.old_state) ||
        !ip6_addr_isvalid(netif_ip6_addr_state(netif, index)) ||
        !ip6_addr_islinklocal(netif_ip6_addr(netif, index))) {
        return;
    }

    /* GL notifications already arrive through the Wi-Fi manager events. */
    if (xTimerPendFunctionCall(wifi_ip6_event_dispatch, NULL, AT_WIFI_EVENT_GOTIP6_LL, 0) != pdPASS) {
        LOG_E("Failed to queue IPv6 LL event\r\n");
    }
}
#endif

/** Mac address length  */
#define DHCP_MAX_HLEN               6
struct dhcp_client_node
{
    struct dhcp_client_node *next;
    uint8_t chaddr[DHCP_MAX_HLEN];
    ip4_addr_t ipaddr;
    uint32_t lease_end;
};

struct wifi_ap_sta_info
{
    long long valid_time;
    uint8_t mac[6];
    uint32_t ip;
    uint8_t sta_index;
};

struct wifi_ap_sta_info g_wifi_ap_sta_info[AT_WIFI_MAX_STA_NUM];

static void wifiopt_sta_disconnect(int force)
{
    g_wifi_reconnect_disable = force;
    at_wifi_mgmr_sta_autoconnect_disable();
    at_wifi_mgmr_sta_disconnect();
    vTaskDelay(500);
}

int at_wifi_sta_ip4_addr_get(uint32_t *addr, uint32_t *mask, uint32_t *gw, uint32_t *dns)
{
    struct netif *netif = at_wifi_netif_get(0);
    if (!at_wifi_mgmr_sta_state_get()) {
      return -1;
    }

    if (addr) {
        *addr = ip4_addr_get_u32(ip_2_ip4(&netif->ip_addr));
    }
    if (mask) {
        *mask = ip4_addr_get_u32(ip_2_ip4(&netif->netmask));
    }
    if (gw) {
        *gw   = ip4_addr_get_u32(ip_2_ip4(&netif->gw));
    }
    if (dns) {
        const ip_addr_t *dns_addr = dns_getserver(0);
        *dns  = ip4_addr_get_u32(ip_2_ip4(dns_addr));
    }

    return 0;
}

static int wifiopt_sta_connect_profile(const wifi_sta_info *info, int timeout_ms)
{
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
    if (!at_net_config || at_net_config->dns.dns_isset == 0) {
        dns_setserver(0, NULL);
        dns_setserver(1, NULL);
        dns_setserver(2, NULL);
    }
#endif
    if (!at_wifi_config) {
        AT_WIFI_MAIN_PRINTF("[WIFI_MAIN] Error: at_wifi_config is NULL\r\n");
        return -1;
    }
    char pwd_plain[65] = {0};
    const char *psk = info->psk;
    int ret;

    char *hostname = at_wifi_config->hostname;
    int dhcp_en = (int)at_wifi_config->dhcp_state.bit.sta_dhcp;
    uint32_t ip = at_wifi_config->sta_ip.ip;
    uint32_t mask = at_wifi_config->sta_ip.netmask;
    uint32_t gateway = at_wifi_config->sta_ip.gateway;
    if (!info->ssid[0]) {
        AT_WIFI_MAIN_PRINTF("[WIFI_MAIN] Error: ssid is NULL or empty\r\n");
        return -1;
    }

    if (memcmp(info->iv, (const uint8_t[16]){0}, sizeof(info->iv)) != 0) {
        at_utils_crypto_aes_cbc_decrypt(info->iv,
                                        64,
                                        info->pwd_encrypted,
                                        (uint8_t *)pwd_plain);
        psk = pwd_plain;
    }

    if (!dhcp_en) {
        at_wifi_mgmr_sta_ip_set(ip, mask, gateway, 0);
    }

#if defined(CONFIG_IPV6) && (CONFIG_IPV6) && defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
    if (at_net_config->ipv6_enable) {
        wifi_sta_ipv6_enable(1);
    }
#endif
    if (AT_WIFI_STA_LISTEN_INTERVAL_MAX &&
        at_wifi_mgmr_sta_listen_interval_set(info->listen_interval) != 0) {
        AT_WIFI_MAIN_PRINTF("[WIFI_MAIN] Error: set listen interval failed\r\n");
        memset(pwd_plain, 0, sizeof(pwd_plain));
        return -1;
    }
    at_wifi_hostname_set(hostname);
    at_wifi_config->connecting_state = 1;

    g_wifi_sta_wps_active = false;
    ret = at_wifi_mgmr_sta_connect(info, psk, dhcp_en, timeout_ms);
    if (ret != 0) {
        at_wifi_config->connecting_state = 0;
    }
    memset(pwd_plain, 0, sizeof(pwd_plain));
    return ret;
}

static int wifiopt_sta_connect(int timeout_ms)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    taskENTER_CRITICAL();
    if (sta_provision_state != STA_PROVISION_IDLE || sta_join_starting) {
        taskEXIT_CRITICAL();
        return -1;
    }
    sta_join_starting = true;
    taskEXIT_CRITICAL();
#endif

    int ret = wifiopt_sta_connect_profile(at_wifi_config ? &at_wifi_config->sta_info : NULL, timeout_ms);

#if defined(CONFIG_ATMODULE_BLUFI)
    taskENTER_CRITICAL();
    sta_join_starting = false;
    taskEXIT_CRITICAL();
#endif
    return ret;
}

static int wifiopt_ap_stop(int force)
{
#ifdef CONFIG_ATMODULE_WIFI_AP
    g_wifi_ap_is_start = 0;
    dhcpd_stop_with_netif(at_wifi_netif_get(AT_WIFI_VIF_AP));
    at_wifi_mgmr_ap_stop();
#endif
    return 0;
}

#ifdef CONFIG_ATMODULE_WIFI_AP
static void wifi_ap_dhcp_start(struct netif *netif, const wifi_dhcp_server *config)
{
    /* The SDK DHCP API cannot apply config->lease_time yet. */
    dhcpd_start(netif, config->start, config->end - config->start + 1);
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_STA
int at_wifi_dhcp_set(uint8_t enable, uint8_t mode)
{
    if (mode & 0x04) {
#ifdef CONFIG_ATMODULE_NETWORK
        if (at_eth_dhcp_set(enable) != 0) return -1;
#else
        return -1;
#endif
        at_wifi_config->dhcp_state.bit.eth_dhcp = enable;
    }

    if ((mode & 0x01) && at_wifi_config->dhcp_state.bit.sta_dhcp != enable) {
        if (at_wifi_mgmr_sta_dhcp_set(enable) != 0) {
            return -1;
        }
        at_wifi_config->dhcp_state.bit.sta_dhcp = enable;
    }

    if (!(mode & 0x02) || at_wifi_config->dhcp_state.bit.ap_dhcp == enable) {
        return 0;
    }

#ifdef CONFIG_ATMODULE_WIFI_AP
    if (g_wifi_ap_is_start) {
        struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_AP);

        if (!netif) {
            return -1;
        }
        if (enable) {
            wifi_ap_dhcp_start(netif, &at_wifi_config->dhcp_server);
        } else {
            dhcpd_stop_with_netif(netif);
        }
    }
#endif
    at_wifi_config->dhcp_state.bit.ap_dhcp = enable;
    return 0;
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_AP
int at_wifi_ap_ip_get(wifi_ip *config)
{
    struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_AP);

    LOCK_TCPIP_CORE();
    if (!netif || !netif_is_up(netif)) {
        UNLOCK_TCPIP_CORE();
        return -1;
    }

    config->ip = netif_ip4_addr(netif)->addr;
    config->gateway = netif_ip4_gw(netif)->addr;
    config->netmask = netif_ip4_netmask(netif)->addr;
    UNLOCK_TCPIP_CORE();
    return 0;
}

int at_wifi_ap_ip_set(const wifi_ip *config)
{
    struct netif *netif;
    wifi_dhcp_server dhcp_config = at_wifi_config->dhcp_server;
    uint32_t network = config->ip & config->netmask;
    uint8_t host = config->ip >> 24;
    ip4_addr_t ipaddr, maskaddr, gwaddr;
    sys_sem_t done;
    err_t ret;

    /* Reuse the pool only while it belongs to the new subnet and excludes the AP. */
    if (config->netmask == IP_SET_ADDR(255, 255, 255, 0) &&
        ((at_wifi_config->ap_ip.ip & at_wifi_config->ap_ip.netmask) != network ||
         (host >= dhcp_config.start && host <= dhcp_config.end))) {
        at_wifi_dhcp_server_default(&dhcp_config, config->ip);
        dhcp_config.lease_time = at_wifi_config->dhcp_server.lease_time;
    }

    /* An inactive AP uses the cached addresses on its next start. */
    if (!g_wifi_ap_is_start) {
        at_wifi_config->dhcp_server = dhcp_config;
        return 0;
    }

    netif = at_wifi_netif_get(AT_WIFI_VIF_AP);
    if (!netif) {
        return -1;
    }
    if (sys_sem_new(&done, 0) != ERR_OK) {
        return -1;
    }

    ipaddr.addr = config->ip;
    maskaddr.addr = config->netmask;
    gwaddr.addr = config->gateway;
    /* Wait for the queued DHCP stop before changing the addresses. */
    dhcpd_stop_with_netif(netif);
    ret = tcpip_callback((tcpip_callback_fn)sys_sem_signal, &done);
    if (ret == ERR_OK) {
        sys_sem_wait(&done);
        ret = netifapi_netif_set_addr(netif, &ipaddr, &maskaddr, &gwaddr);
    }
    sys_sem_free(&done);
    if (ret == ERR_OK) {
        at_wifi_config->dhcp_server = dhcp_config;
    }
    if (at_wifi_config->dhcp_state.bit.ap_dhcp) {
        wifi_ap_dhcp_start(netif, &at_wifi_config->dhcp_server);
    }
    if (ret != ERR_OK) {
        return -1;
    }
    return 0;
}

int at_wifi_ap_set_dhcp_config(const wifi_dhcp_server *config)
{
    struct netif *netif;

    if (!g_wifi_ap_is_start || !at_wifi_config->dhcp_state.bit.ap_dhcp) {
        return 0;
    }

    netif = at_wifi_netif_get(AT_WIFI_VIF_AP);
    if (!netif) {
        return -1;
    }

    dhcpd_stop_with_netif(netif);
    wifi_ap_dhcp_start(netif, config);
    return 0;
}

void at_wifi_ap_password_get(char password[65])
{
    password[0] = '\0';
    password[64] = '\0';
    if (at_wifi_config->ap_info.ecn != AT_WIFI_ENC_OPEN) {
        at_utils_crypto_aes_cbc_decrypt(at_wifi_config->ap_credential_cache.iv, 64,
                                        at_wifi_config->ap_credential_cache.pwd_encrypted, (uint8_t *)password);
    }
}

static int wifi_ap_start(void)
{
    at_wifi_mgmr_ap_params_t config = { 0 };
    char pwd_plain[65];

    config.channel = at_wifi_config->ap_info.channel;
    if (at_wifi_config->wifi_mode == WIFI_AP_STA_MODE && at_wifi_mgmr_sta_state_get()) {
        uint8_t sta_channel;
        if (at_wifi_mgmr_sta_channel_get(&sta_channel) == 0 && sta_channel > 0) {
            config.channel = sta_channel;
            AT_WIFI_MAIN_PRINTF("Set AP channel to %d\r\n", sta_channel);
        }
    }

    at_wifi_ap_password_get(pwd_plain);
    config.ssid = at_wifi_config->ap_info.ssid;
    config.key = at_wifi_config->ap_info.ecn == AT_WIFI_ENC_OPEN ? NULL : pwd_plain;
    config.hidden_ssid = at_wifi_config->ap_info.ssid_hidden;
    config.bandwidth = at_wifi_config->ap_bandwidth[config.channel > 14 ? AT_WIFI_BAND_5G : AT_WIFI_BAND_2G4];
    config.ap_inactive_time = at_wifi_config->ap_inactive_time;
    config.use_dhcpd = at_wifi_config->dhcp_state.bit.ap_dhcp;
    config.start = at_wifi_config->dhcp_server.start;
    config.limit = at_wifi_config->dhcp_server.end - at_wifi_config->dhcp_server.start + 1;
    config.ap_ipaddr = at_wifi_config->ap_ip.ip;
    config.ap_mask = at_wifi_config->ap_ip.netmask;
    if (at_wifi_config->ap_info.ecn == AT_WIFI_ENC_WPA_PSK) {
        config.akm = "WPA";
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_ENC_WPA2_PSK) {
        config.akm = "WPA2";
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_ENC_WPA_WPA2_PSK) {
        config.akm = "WPA,WPA2";
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_ENC_WPA3_PSK) {
        config.akm = "WPA3";
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_ENC_WPA2_WPA3_PSK) {
        config.akm = "WPA2,WPA3";
    }

    int ret = at_wifi_mgmr_ap_start(&config);
    memset(pwd_plain, 0, sizeof(pwd_plain));
    if (ret != 0) {
        return ret;
    }
    at_wifi_mgmr_conf_max_sta(at_wifi_config->ap_info.max_conn);
    g_wifi_ap_is_start = 1;
    vTaskDelay(100);
    if (at_wifi_ap_ip_set(&at_wifi_config->ap_ip) != 0) {
        wifiopt_ap_stop(0);
        return -1;
    }
    /* Set STA netif as default netif */
    netifapi_netif_set_default((struct netif *)at_wifi_netif_get(AT_WIFI_VIF_STA));

    return 0;
}

static int wifi_ap_update_sta_index()
{
    int idx = -1;
    at_wifi_mgmr_sta_basic_info_t sta_info = {0};

    for(int i = 0; i < AT_WIFI_MAX_STA_NUM && i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_ap_sta_info_get(&sta_info, i);
        if(!sta_info.is_used || (sta_info.sta_idx == 0xef)) {
            continue;
        }
        if (memcmp(g_wifi_ap_sta_info[i].mac, sta_info.sta_mac, 6) != 0) {
            idx = i;
            g_wifi_ap_sta_info[i].valid_time = at_current_ms_get();
            memcpy(g_wifi_ap_sta_info[i].mac, sta_info.sta_mac, 6);
            g_wifi_ap_sta_info[i].sta_index = sta_info.sta_idx;
            AT_WIFI_MAIN_PRINTF("update sta add idx:%d\r\n", idx);
            break;
        }
    }
    return idx;
}

static void wifi_ap_delete_sta_info(uint8_t mac[6])
{
    at_wifi_mgmr_sta_basic_info_t sta_info = {0};

    for(int i = 0; i < AT_WIFI_MAX_STA_NUM && i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_ap_sta_info_get(&sta_info, i);
        if(!sta_info.is_used || (sta_info.sta_idx == 0xef)) {
            if (g_wifi_ap_sta_info[i].valid_time) {
                memcpy(mac, g_wifi_ap_sta_info[i].mac, 6);
                memset(&g_wifi_ap_sta_info[i], 0, sizeof(g_wifi_ap_sta_info[i]));
                AT_WIFI_MAIN_PRINTF("delete sta idx:%d\r\n", i);
                break;
            }
        }
    }
}

static int wifi_ap_get_sta_ip(uint8_t mac[6], uint32_t *ip)
{
    int i;

    for (i = 0; i < AT_WIFI_MAX_STA_NUM; i++) {
        if (g_wifi_ap_sta_info[i].valid_time != 0 && memcmp(g_wifi_ap_sta_info[i].mac, mac, 6) == 0) {
            *ip = g_wifi_ap_sta_info[i].ip;
            return 0;
        }
    }
    return -1;
}

#endif

#ifdef CONFIG_ATMODULE_WIFI_STA
static void reconnect_event(void *arg)
{
    (void)arg;
    const wifi_sta_reconnect *config = &at_wifi_config->reconn_cfg;
    unsigned int retries = 0;

    for (;;) {
        uint32_t updated = ulTaskNotifyTake(pdTRUE, config->interval_second * configTICK_RATE_HZ);
        int state = at_wifi_mgmr_state_get();

        vTaskSuspendAll();
        /* Consume updates posted while reading the STA state. */
        updated |= ulTaskNotifyTake(pdTRUE, 0);
        if (updated) {
            retries = 0;
        }
        if (g_wifi_reconnect_disable || !config->interval_second ||
            (config->repeat_count && retries >= config->repeat_count) ||
            (at_wifi_config->wifi_mode != WIFI_STATION_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) ||
            g_wifi_sta_got_ip || state == AT_WIFI_STATE_STA_CONNECTED) {
            at_wifi_config->reconnect_state = 0;
            g_wifi_reconnect_now = false;
            g_wifi_reconnect_task = NULL;
            xTaskResumeAll();
            break;
        }
        bool connect =
            !updated && state == AT_WIFI_STATE_STA_DISCONNECTED &&
            (!g_wifi_connect_events || !(xEventGroupGetBits(g_wifi_connect_events) & AT_WIFI_CONNECT_PENDING));
#if defined(CONFIG_ATMODULE_BLUFI)
        connect = connect && !at_wifi_sta_provision_busy();
#endif
        if (connect) {
            /* An explicit request gets an initial attempt before retries. */
            if (!g_wifi_reconnect_now) {
                retries++;
            }
            g_wifi_reconnect_now = false;
            at_wifi_config->reconnect_state = 1;
        }
        xTaskResumeAll();
        if (connect) {
            wifiopt_sta_connect(0);
        }
    }
    vTaskDelete(NULL);
}

/* The caller holds the scheduler while publishing the task and its request. */
static int reconnect_start(bool reconnect_now)
{
    if (!at_wifi_config->reconn_cfg.interval_second || !at_wifi_config->sta_info.ssid[0]) {
        return 0;
    }
    if (!g_wifi_reconnect_task &&
        xTaskCreate(reconnect_event, "reconnect", AT_RECONNECT_STACK, NULL, 15, &g_wifi_reconnect_task) != pdPASS) {
        return -1;
    }
    g_wifi_reconnect_disable = 0;
    if (reconnect_now) {
        g_wifi_reconnect_now = true;
    }
    return 0;
}

#endif

#ifdef CONFIG_ATMODULE_FULL_FEAT
static void wifi_sniffer_data_recv(void *env, uint8_t *pkt, int pkt_len) __attribute__((unused));
static void wifi_sniffer_data_recv(void *env, uint8_t *pkt, int pkt_len)
{
}

int at_wifi_mode_set(uint8_t ap_or_sta, wifi_proto proto)
{
    int mode = 0;

    if (proto.bit.b_mode) {
        mode |= AT_WIFI_MODE_802_11B;
    }

    if (proto.bit.g_mode) {
        mode |= AT_WIFI_MODE_802_11B;
        mode |= AT_WIFI_MODE_802_11G;
    }

    if (proto.bit.n_mode) {
        mode |= AT_WIFI_MODE_802_11B;
        mode |= AT_WIFI_MODE_802_11G;
        mode |= AT_WIFI_MODE_802_11N_2_4;
    }

    if (proto.bit.ax_mode) {
        mode |= AT_WIFI_MODE_802_11B;
        mode |= AT_WIFI_MODE_802_11G;
        mode |= AT_WIFI_MODE_802_11N_2_4;
        mode |= AT_WIFI_MODE_802_11AX_2_4;
    }

    int ret = at_wifi_mgmr_set_mode(ap_or_sta, mode);
    if (ret != 0) {
        AT_WIFI_MAIN_PRINTF("set mode error\r\n");
    }
    return ret;
}

wifi_proto at_wifi_mode_get(uint8_t ap_or_sta)
{
    wifi_proto proto = {0};
    int mode;
    mode = at_wifi_mgmr_get_mode(ap_or_sta);

    if (AT_WIFI_MODE_802_11B & mode) {
        proto.bit.b_mode = 1;
    }

    if (AT_WIFI_MODE_802_11G & mode) {
        proto.bit.g_mode = 1;
    }

    if (AT_WIFI_MODE_802_11N_2_4 & mode) {
        proto.bit.n_mode = 1;
    }

    if (AT_WIFI_MODE_802_11AX_2_4 & mode) {
        proto.bit.ax_mode = 1;
    }
    return proto;
}

int at_wifi_sniffer_start(void)
{
    if (g_wifi_sniffer_is_start) {
        return -1;
    }

    wifiopt_ap_stop(0);
    wifiopt_sta_disconnect(1);

    g_wifi_sniffer_is_start = 1;
    return 0;
}

int at_wifi_sniffer_set_channel(int channel, void *cb, void *arg)
{
    at_wifi_mgmr_sniffer_item_t sniffer_item;

    if (!g_wifi_sniffer_is_start) {
        return -1;
    }
    memset(&sniffer_item, 0, sizeof(sniffer_item));

    sniffer_item.itf = "wl1";
    sniffer_item.channel = channel;
    sniffer_item.cb = cb;
    sniffer_item.cb_arg = arg;

    AT_WIFI_MAIN_PRINTF("set channel %d\r\n", channel);
    at_wifi_mgmr_sniffer_enable(&sniffer_item);
    return 0;
}

int at_wifi_sniffer_stop(void)
{
    at_wifi_mgmr_sniffer_item_t sniffer_item;

    if (!g_wifi_sniffer_is_start) {
        return -1;
    }
    memset(&sniffer_item, 0, sizeof(sniffer_item));
    sniffer_item.itf = "wl1";

    at_wifi_mgmr_sniffer_disable(&sniffer_item);

    g_wifi_sniffer_is_start = 0;
    return 0;
}
#endif

static int __attribute__((unused)) reason_code_get(int code)
{
    return code;
}

#if defined(CONFIG_ATMODULE_BLUFI)
bool at_wifi_sta_provision_busy(void)
{
    taskENTER_CRITICAL();
    bool busy = sta_provision_state != STA_PROVISION_IDLE;
    taskEXIT_CRITICAL();
    return busy;
}

void at_wifi_sta_provision_cancel(void)
{
    taskENTER_CRITICAL();
    if (sta_provision_state == STA_PROVISION_STARTING || sta_provision_state == STA_PROVISION_CONNECTING) {
        sta_provision_state = STA_PROVISION_CANCELLED;
    }
    taskEXIT_CRITICAL();
}

static void wifiopt_provision_reset(void)
{
    memset(&sta_provision_profile, 0, sizeof(sta_provision_profile));
    sta_provision_state = STA_PROVISION_IDLE;
}

static bool wifiopt_provision_connected(void)
{
    taskENTER_CRITICAL();
    if (sta_provision_state != STA_PROVISION_CONNECTING) {
        bool handled = sta_provision_state != STA_PROVISION_IDLE;
        if (sta_provision_state == STA_PROVISION_CANCELLED) {
            wifiopt_provision_reset();
        }
        taskEXIT_CRITICAL();
        return handled;
    }

    sta_provision_state = STA_PROVISION_SAVING;
    taskEXIT_CRITICAL();

    at_wifi_mgmr_connect_ind_stat_info_t info = { 0 };
    const uint8_t any_bssid[6] = { 0 };
    if (at_wifi_mgmr_sta_connect_ind_stat_get(&info) == 0 && strcmp(info.ssid, sta_provision_profile.ssid) == 0 &&
        (memcmp(sta_provision_profile.bssid, any_bssid, sizeof(any_bssid)) == 0 ||
         memcmp(info.bssid, sta_provision_profile.bssid, sizeof(info.bssid)) == 0)) {
        at_wifi_config->sta_info = sta_provision_profile;
        at_wifi_config->sta_info.store = AT_WIFI_STA_STORE_DONE;
        if (at_wifi_config->wifi_mode == WIFI_DISABLE) {
            at_wifi_config->wifi_mode = WIFI_STATION_MODE;
        } else if (at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE) {
            at_wifi_config->wifi_mode = WIFI_AP_STA_MODE;
        }
        g_wifi_reconnect_disable = 0;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
        if (at->store) {
            if (at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_INFO) != 1) {
                LOG_E("Failed to save STA configuration\r\n");
            } else {
                if (at_wifi_config_save(AT_CONFIG_KEY_WIFI_MODE) != 1) {
                    LOG_E("Failed to save Wi-Fi mode\r\n");
                }
                if (credential_update(0) != 0) {
                    LOG_E("Failed to update Wi-Fi credential cache\r\n");
                }
            }
        }
#endif
    }

    taskENTER_CRITICAL();
    wifiopt_provision_reset();
    taskEXIT_CRITICAL();
    return true;
}
#endif

void at_wifi_event_notify(void *private_data, uint32_t code)
{
    switch (code) {

#if defined(CONFIG_ATMODULE_BLUFI)
        case AT_WIFI_EVENT_CONNECT_FAILED:
            taskENTER_CRITICAL();
            if (sta_provision_state == STA_PROVISION_CONNECTING || sta_provision_state == STA_PROVISION_CANCELLED) {
                wifiopt_provision_reset();
            }
            at_wifi_config->connecting_state = 0;
            taskEXIT_CRITICAL();
            if (g_wifi_connect_events) {
                xEventGroupClearBits(g_wifi_connect_events, AT_WIFI_CONNECT_GOT_IP);
                xEventGroupSetBits(g_wifi_connect_events, AT_WIFI_CONNECT_FAILED);
            }
            break;
#endif
        case AT_WIFI_EVENT_DISCONNECTED: {
            g_wifi_sta_got_ip = false;
            if (g_wifi_sta_is_connected) {
                if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
                    ||  at_base_config->sysmsg_cfg.bit.link_state_msg
                   ) {
                    if (at_wifi_config->wevt_enable) {
                        at_report_string("WIFI DISCONNECT\r\n");
                    }
                }
                g_wifi_sta_is_connected = 0;

                if (!g_wifi_reconnect_disable) {
                    at_wifi_sta_set_reconnect();
                }
            }
            // if (at_wifi_config->wevt_enable) {
            //     at_report_string("+CW:ERROR,%d\r\n", reason_code_get(at_wifi_mgmr_sta_info_status_code_get()));
            // }
            g_wifi_sta_disconnect_reason = at_wifi_mgmr_sta_info_status_code_get();// bl_fw_api.h eg: WLAN_FW_BEACON_LOSS
#if defined(CONFIG_ATMODULE_BLUFI)
            taskENTER_CRITICAL();
            if (sta_provision_state == STA_PROVISION_CONNECTING || sta_provision_state == STA_PROVISION_CANCELLED) {
                wifiopt_provision_reset();
            }
#endif
            at_wifi_config->connecting_state = 0;
#if defined(CONFIG_ATMODULE_BLUFI)
            taskEXIT_CRITICAL();
#endif
            if (g_wifi_connect_events) {
                xEventGroupClearBits(g_wifi_connect_events, AT_WIFI_CONNECT_GOT_IP);
                xEventGroupSetBits(g_wifi_connect_events, AT_WIFI_CONNECT_FAILED);
            }
        }
        break;
        case AT_WIFI_EVENT_SCAN_DONE: {
#ifdef CONFIG_ATMODULE_WIFI_STA
            at_scan_done_event(true);
#endif
#if defined(CONFIG_ATMODULE_BLUFI)
            at_ble_blufi_scan_done();
#endif

            // if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
            //     ||  at_base_config->sysmsg_cfg.bit.link_state_msg
            //    ) {
            //     if (at_wifi_config->wevt_enable) {
            //         at_report_string("+CW:SCAN_DONE\r\n");
            //     }
            // }
        }
        break;

        case AT_WIFI_EVENT_CONNECTED: {
            bool provisioned = false;
#if defined(CONFIG_ATMODULE_BLUFI)
            provisioned = wifiopt_provision_connected();
#endif
            g_wifi_sta_wps_active = false;
            if (!g_wifi_sta_is_connected) {
                if (at_wifi_config->wifi_mode == WIFI_STATION_MODE) {
                    int ret = at_wifi_modem_sleep_apply(at_base_config->sleep_mode);
                    if (ret != 0) {
                        AT_WIFI_MAIN_PRINTF("Failed to apply Wi-Fi sleep mode\r\n");
                    }
                }
                if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
                    ||  at_base_config->sysmsg_cfg.bit.link_state_msg
                   ) {
                    if (at_wifi_config->wevt_enable) {
                        at_report_string("WIFI CONNECTED\r\n");
                    }
                }
                g_wifi_sta_is_connected = 1;
                uint8_t store = at_wifi_config->sta_info.store;
                if (!provisioned && store != AT_WIFI_STA_STORE_DONE) {
                    at_wifi_config->sta_info.store = AT_WIFI_STA_STORE_DONE;
                    if (at->store) {
                        credential_update(store == AT_WIFI_STA_STORE_PENDING);
                    }
                }

                if (g_wifi_ap_is_start && at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
                    at_wifi_ap_start();
                }
                at_wifi_config->connecting_state = 0;
                //if (g_wifi_sta_use_dhcp == 0)
                //    aos_post_event(EV_WIFI, CODE_WIFI_ON_GOT_IP, 0);

#if 0
#ifdef AT_WIFI_SUPPORT_STORE_CHANNEL
                at_wifi_mgmr_connect_ind_stat_info_t stat;
                at_wifi_mgmr_sta_connect_ind_stat_get(&stat);
                if (at_wifi_config->sta_info.freq != stat.chan_freq) {
                    at_wifi_config->sta_info.freq = stat.chan_freq;
                    if (at->store) {
                        at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_INFO);
                    }
                }
#endif
#endif
            }
        }
        break;

        case AT_WIFI_EVENT_GOTIP: {
            if (g_wifi_sta_is_connected) {
                g_wifi_sta_got_ip = true;
                if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
                    ||  at_base_config->sysmsg_cfg.bit.link_state_msg
                   ) {
                    if (at_wifi_config->wevt_enable) {
                        at_report_string("WIFI GOT IP\r\n");
                    }
                }

                g_wifi_sta_disconnect_reason = 0;
            }
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
            at_net_dns_load();
#endif
            if (g_wifi_sta_is_connected && g_wifi_connect_events) {
                xEventGroupSetBits(g_wifi_connect_events, AT_WIFI_CONNECT_GOT_IP);
            }
        }
        break;

        case AT_WIFI_EVENT_GOTIP6_LL:
        case AT_WIFI_EVENT_GOTIP6_GL: {
            if (at_wifi_config->wevt_enable &&
                (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT || at_base_config->sysmsg_cfg.bit.link_state_msg)) {
                if (code == AT_WIFI_EVENT_GOTIP6_LL) {
                    at_report_string("WIFI GOT IPv6 LL\r\n");
                } else {
                    at_report_string("WIFI GOT IPv6 GL\r\n");
                }
            }
        }
        break;

#ifdef CONFIG_ATMODULE_WIFI_AP
        case AT_WIFI_EVENT_AP_STARTED: {
        }
        break;

        case AT_WIFI_EVENT_AP_STOP: {
        }
        break;

        case AT_WIFI_EVENT_AP_STA_ADD: {
            at_wifi_mgmr_sta_basic_info_t sta_info;
            int idx = wifi_ap_update_sta_index();
            at_wifi_mgmr_ap_sta_info_get(&sta_info, idx);
            if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
                ||  at_base_config->sysmsg_cfg.bit.link_state_msg
               ) {
                if (at_wifi_config->wevt_enable) {
                    at_report_string("+STA_CONNECTED:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                            sta_info.sta_mac[0],
                            sta_info.sta_mac[1],
                            sta_info.sta_mac[2],
                            sta_info.sta_mac[3],
                            sta_info.sta_mac[4],
                            sta_info.sta_mac[5]);
                }
            }
        }
        break;

        case AT_WIFI_EVENT_AP_STA_DEL: {
            uint8_t sta_mac[6] = {0, 0, 0, 0, 0, 0};
            wifi_ap_delete_sta_info(sta_mac);
            if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT
                ||  at_base_config->sysmsg_cfg.bit.link_state_msg
               ) {
                if (at_wifi_config->wevt_enable) {
                    at_report_string("+STA_DISCONNECTED:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                            sta_mac[0],
                            sta_mac[1],
                            sta_mac[2],
                            sta_mac[3],
                            sta_mac[4],
                            sta_mac[5]);
                }
            }
        }
#endif
        break;
        default: {
            /*nothing*/
        }
    }
}

static bool wifi_is_connected(void)
{
    return at_wifi_mgmr_sta_state_get();
}

int at_wifi_set_mode(void)
{
#ifdef CONFIG_ATMODULE_WIFI_STA
    if(at_wifi_config->wifi_mode == WIFI_STATION_MODE) {
        wifiopt_ap_stop(0);
        if (at_wifi_config->switch_mode_auto_conn == WIFI_AUTOCONN_ENABLE) {
            at_wifi_sta_set_reconnect();

            if (!wifi_is_connected()) {
                wifiopt_sta_connect(0);
            }
        }
    }
#endif
#ifdef CONFIG_ATMODULE_WIFI_AP
    else if(at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE) {
        wifiopt_sta_disconnect(0);
        if (!at_wifi_mgmr_ap_state_get()) {
            at_wifi_ap_start();
        }
    }
#endif
#if defined(CONFIG_ATMODULE_WIFI_AP) && defined(CONFIG_ATMODULE_WIFI_STA)
    else if(at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        if (!at_wifi_mgmr_ap_state_get()) {
            at_wifi_ap_start();
        }
        if (at_wifi_config->switch_mode_auto_conn == WIFI_AUTOCONN_ENABLE) {
            if (!wifi_is_connected()) {
                wifiopt_sta_connect(0);
            }
        }
    }
#endif
#if defined(CONFIG_ATMODULE_WIFI_AP) && defined(CONFIG_ATMODULE_WIFI_STA) && defined (CONFIG_ATMODULE_NETHUB_WIFICHANNELAUTO)
    if(at_wifi_config->wifi_mode == WIFI_STATION_MODE) {
        nethub_set_active_wifi_channel(NETHUB_CHANNEL_WIFI_STA);
    } else if(at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE) {
        nethub_set_active_wifi_channel(NETHUB_CHANNEL_WIFI_AP);
    }
#endif
    if (at_wifi_config->wifi_mode == WIFI_DISABLE) {
        wifiopt_ap_stop(0);
        wifiopt_sta_disconnect(0);
    }

    return 0;
}

int at_wifi_sta_connect(int timeout)
{
    TickType_t started = xTaskGetTickCount();
    TickType_t wait_time = pdMS_TO_TICKS(timeout);
    TickType_t retry_delay = at_wifi_config->reconn_cfg.interval_second * configTICK_RATE_HZ;
    unsigned int max_retries = at_wifi_config->reconn_cfg.repeat_count;
    unsigned int retries = 0;
    int ret = 1;

    if (!g_wifi_connect_events) {
        g_wifi_connect_events = xEventGroupCreate();
        if (!g_wifi_connect_events) {
            return 4;
        }
    }
#if defined(CONFIG_ATMODULE_BLUFI)
    vTaskSuspendAll();
    if (at_wifi_sta_provision_busy()) {
        xTaskResumeAll();
        return 4;
    }
#endif
    xEventGroupSetBits(g_wifi_connect_events, AT_WIFI_CONNECT_PENDING);
#if defined(CONFIG_ATMODULE_BLUFI)
    xTaskResumeAll();
#endif
    wifiopt_sta_disconnect(1);

    for (;;) {
        TickType_t elapsed = xTaskGetTickCount() - started;
        if (elapsed >= wait_time) {
            break;
        }
        xEventGroupClearBits(g_wifi_connect_events, AT_WIFI_CONNECT_GOT_IP | AT_WIFI_CONNECT_FAILED);
        if (wifiopt_sta_connect((wait_time - elapsed) * 1000 / configTICK_RATE_HZ) != 0) {
            ret = 4;
            break;
        }
        elapsed = xTaskGetTickCount() - started;
        TickType_t remaining = elapsed < wait_time ? wait_time - elapsed : 0;
        EventBits_t events = xEventGroupWaitBits(g_wifi_connect_events,
                                               AT_WIFI_CONNECT_GOT_IP | AT_WIFI_CONNECT_FAILED,
                                               pdTRUE, pdFALSE, remaining);
        if ((events & AT_WIFI_CONNECT_GOT_IP) && !(events & AT_WIFI_CONNECT_FAILED)) {
            ret = 0;
            break;
        }
        int error = at_wifi_mgmr_sta_connect_error_get();
        if (error) {
            ret = error;
        } else if (events & AT_WIFI_CONNECT_FAILED) {
            ret = 4;
        }
        elapsed = xTaskGetTickCount() - started;
        if (!(events & AT_WIFI_CONNECT_FAILED) || elapsed >= wait_time) {
            break;
        }

        remaining = wait_time - elapsed;
        bool retry = retry_delay && retry_delay < remaining && (!max_retries || retries < max_retries);
        /* The driver can also complete a connection while AT waits to retry. */
        if (xEventGroupWaitBits(g_wifi_connect_events, AT_WIFI_CONNECT_GOT_IP,
                               pdTRUE, pdFALSE, retry ? retry_delay : remaining) & AT_WIFI_CONNECT_GOT_IP) {
            ret = 0;
            break;
        }
        if (!retry) {
            break;
        }
        retries++;
    }
    if (ret) {
        wifiopt_sta_disconnect(1);
        at_wifi_config->connecting_state = 0;
    } else {
        g_wifi_reconnect_disable = 0;
    }
    xEventGroupClearBits(g_wifi_connect_events, AT_WIFI_CONNECT_PENDING);
    return ret;
}

#if defined(CONFIG_ATMODULE_BLUFI)
static int wifiopt_provision_set_credentials(wifi_sta_info *profile, const char *ssid, const char *password)
{
    char padded_password[sizeof(profile->psk)] = { 0 };

    if (strlcpy(profile->ssid, ssid, sizeof(profile->ssid)) >= sizeof(profile->ssid) || !profile->ssid[0] ||
        strlcpy(padded_password, password, sizeof(padded_password)) >= sizeof(padded_password)) {
        return -1;
    }
    if (!padded_password[0]) {
        return 0;
    }

    int ret = at_utils_crypto_get_random_iv(profile->iv);
    if (ret == 0) {
        ret = at_utils_crypto_aes_cbc_encrypt(profile->iv, sizeof(padded_password) - 1,
                                              (const uint8_t *)padded_password, profile->pwd_encrypted);
    }
    memset(padded_password, 0, sizeof(padded_password));
    return ret;
}

int at_wifi_sta_provision_connect(const char *ssid, const char *password, const uint8_t *bssid)
{
    wifi_sta_info profile = {
        .listen_interval = 3,
        .scan_mode = 1,
        .jap_timeout = 15,
    };
    if (wifiopt_provision_set_credentials(&profile, ssid, password) != 0) {
        return -1;
    }
    if (bssid) {
        memcpy(profile.bssid, bssid, sizeof(profile.bssid));
    }

    taskENTER_CRITICAL();
    if (!at_ble_blufi_active() || sta_join_starting || at_wifi_config->connecting_state ||
        (g_wifi_connect_events && (xEventGroupGetBits(g_wifi_connect_events) & AT_WIFI_CONNECT_PENDING)) ||
        sta_provision_state != STA_PROVISION_IDLE) {
        taskEXIT_CRITICAL();
        memset(&profile, 0, sizeof(profile));
        return -1;
    }
    sta_provision_state = STA_PROVISION_STARTING;
    taskEXIT_CRITICAL();

    wifiopt_sta_disconnect(1);
    int state = at_wifi_mgmr_state_get();

    taskENTER_CRITICAL();
    if (sta_provision_state != STA_PROVISION_STARTING || state != AT_WIFI_STATE_STA_DISCONNECTED ||
        g_wifi_sta_is_connected) {
        wifiopt_provision_reset();
        taskEXIT_CRITICAL();
        memset(&profile, 0, sizeof(profile));
        return -1;
    }
    sta_provision_profile = profile;
    sta_provision_state = STA_PROVISION_CONNECTING;
    taskEXIT_CRITICAL();

    int ret = wifiopt_sta_connect_profile(&profile, profile.jap_timeout * 1000);
    memset(&profile, 0, sizeof(profile));
    if (ret != 0) {
        taskENTER_CRITICAL();
        wifiopt_provision_reset();
        taskEXIT_CRITICAL();
    }
    return ret;
}
#endif

int at_wifi_sta_disconnect(void)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    at_wifi_sta_provision_cancel();
#endif
    wifiopt_sta_disconnect(1);
    return 0;
}

#ifdef CONFIG_ATMODULE_FULL_FEAT
int at_wifi_sta_wps_pbc(bool enable, int auth)
{
    int ret;

    if (enable) {
        ret = at_wifi_mgmr_sta_wps_pbc(auth, NULL, 0);
        if (ret == 0) {
            g_wifi_sta_wps_active = true;
        }
        return ret;
    }

    /* FHOST removes the STA interface when cancelling WPS. */
    if (g_wifi_sta_wps_active && !at_wifi_mgmr_sta_state_get()) {
        ret = at_wifi_mgmr_sta_wps_pbc_cancel();
        if (ret != 0) {
            return ret;
        }
    }
    g_wifi_sta_wps_active = false;
    return 0;
}
#endif

int at_wifi_sta_set_reconnect(void)
{
#ifdef CONFIG_ATMODULE_WIFI_STA
    vTaskSuspendAll();
    int ret = reconnect_start(false);
    xTaskResumeAll();
    return ret;
#else
    return 0;
#endif
}

int at_wifi_sta_update_reconnect(const wifi_sta_reconnect *config, bool reconnect_now)
{
    int ret = 0;

#ifdef CONFIG_ATMODULE_WIFI_STA
    vTaskSuspendAll();
#endif
    at_wifi_config->reconn_cfg = *config;
#ifdef CONFIG_ATMODULE_WIFI_STA
    if (reconnect_now && !g_wifi_sta_got_ip &&
        (at_wifi_config->wifi_mode == WIFI_STATION_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE)) {
        ret = reconnect_start(true);
    }
    if (g_wifi_reconnect_task) {
        xTaskNotifyGive(g_wifi_reconnect_task);
    }
    xTaskResumeAll();
#else
    (void)reconnect_now;
#endif
    return ret;
}

int at_wifi_ap_start(void)
{
#ifdef CONFIG_ATMODULE_WIFI_AP
    wifiopt_ap_stop(0);
    return wifi_ap_start();
#else
    return 0;
#endif
}

int at_wifi_ap_stop(void)
{
    return 0;
}

int at_wifi_config_set(uint16_t ap_inactive_time, uint16_t sta_inactive_time, uint8_t listen_interval)
{
    uint16_t previous_ap = at_wifi_config->ap_inactive_time;
    uint16_t previous_sta = at_wifi_config->sta_inactive_time;
    uint8_t previous_listen = at_wifi_config->sta_info.listen_interval;
    int restart_ap = ap_inactive_time && ap_inactive_time != previous_ap && g_wifi_ap_is_start;

    if (ap_inactive_time && !AT_WIFI_AP_INACTIVE_TIME_MAX) {
        return -1;
    }
    if (!ap_inactive_time && !sta_inactive_time && !listen_interval) {
        return 0;
    }
    if (listen_interval) {
        if (at_wifi_mgmr_sta_listen_interval_set(listen_interval) != 0) {
            return -1;
        }
        at_wifi_config->sta_info.listen_interval = listen_interval;
    }
    if (ap_inactive_time) {
        at_wifi_config->ap_inactive_time = ap_inactive_time;
    }
    if (sta_inactive_time) {
        /* The STA inactivity timeout is stored until the driver can apply it. */
        at_wifi_config->sta_inactive_time = sta_inactive_time;
    }
    if (restart_ap && at_wifi_ap_start() != 0) {
        goto restore;
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_wifi_config_save(AT_CONFIG_KEY_WIFI_CONFIG) != 1) {
        goto restore;
    }
#endif
    return 0;

restore:
    at_wifi_config->ap_inactive_time = previous_ap;
    at_wifi_config->sta_inactive_time = previous_sta;
    at_wifi_config->sta_info.listen_interval = previous_listen;
    if (listen_interval) {
        at_wifi_mgmr_sta_listen_interval_set(previous_listen);
    }
    if (restart_ap) {
        at_wifi_ap_start();
    }
    return -1;
}

#ifdef CONFIG_ATMODULE_WIFI_AP
int at_wifi_ap_config_check(uint8_t channel, uint8_t ecn, uint8_t max_conn, uint8_t ssid_hidden)
{
    if (!(AT_WIFI_AP_AUTHMODE_MASK & (1U << ecn)) || max_conn > AT_WIFI_MAX_STA_NUM ||
        ssid_hidden > AT_WIFI_AP_SSID_HIDDEN_MAX || !at_wifi_mgmr_ap_channel_valid(channel)) {
        return -1;
    }
    return 0;
}

int at_wifi_ap_bandwidth_set(uint8_t bandwidth_2g, uint8_t bandwidth_5g)
{
    uint8_t previous_2g = at_wifi_config->ap_bandwidth[AT_WIFI_BAND_2G4];
    uint8_t previous_5g = at_wifi_config->ap_bandwidth[AT_WIFI_BAND_5G];

    if (bandwidth_2g > at_wifi_mgmr_ap_bandwidth_max(AT_WIFI_BAND_2G4) ||
        bandwidth_5g > at_wifi_mgmr_ap_bandwidth_max(AT_WIFI_BAND_5G)) {
        return -1;
    }
    if ((bandwidth_2g || bandwidth_5g) &&
        at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE &&
        at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return -1;
    }
    if ((!bandwidth_2g || bandwidth_2g == previous_2g) &&
        (!bandwidth_5g || bandwidth_5g == previous_5g)) {
        return 0;
    }

    if (bandwidth_2g) {
        at_wifi_config->ap_bandwidth[AT_WIFI_BAND_2G4] = bandwidth_2g;
    }
    if (bandwidth_5g) {
        at_wifi_config->ap_bandwidth[AT_WIFI_BAND_5G] = bandwidth_5g;
    }
    if (g_wifi_ap_is_start && at_wifi_ap_start() != 0) {
        at_wifi_config->ap_bandwidth[AT_WIFI_BAND_2G4] = previous_2g;
        at_wifi_config->ap_bandwidth[AT_WIFI_BAND_5G] = previous_5g;
        at_wifi_ap_start();
        return -1;
    }
    return 0;
}

int at_wifi_ap_get_sta_ip(uint8_t *mac, char *ip, uint32_t ipbuf_size, int check_flag)
{
    uint32_t ip_addr;
    ip4_addr_t ipaddr;

    if (wifi_ap_get_sta_ip(mac, &ip_addr) != 0) {
        strlcpy(ip, "", ipbuf_size);
        return -1;
    }

    if (check_flag) {
        uint32_t start_ip, end_ip;
        start_ip = (at_wifi_config->ap_ip.ip & at_wifi_config->ap_ip.netmask) | (at_wifi_config->dhcp_server.start << 24);
        end_ip = (at_wifi_config->ap_ip.ip & at_wifi_config->ap_ip.netmask) | (at_wifi_config->dhcp_server.end << 24);
        if (ntohl(ip_addr) < ntohl(start_ip) || ntohl(ip_addr) > ntohl(end_ip))
            ip_addr = 0;
    }

    ipaddr.addr = ip_addr;
    strlcpy(ip, ip4addr_ntoa(&ipaddr), ipbuf_size);
    return 0;
}
#endif

int at_wifi_stop(void)
{
    wifiopt_ap_stop(1);
    wifiopt_sta_disconnect(1);

    return 0;
}

/* CWINIT support is disabled until the underlying driver lifecycle APIs are available. */
#if 0

int at_wifi_driver_init(void)
{
    int ret;

    if (!wifi_driver_init) {
        return AT_WIFI_DRIVER_NOT_SUPPORTED;
    }
    ret = wifi_driver_init();
    if (ret == 0) {
        g_wifi_driver_initialized = true;
    }
    return ret;
}

int at_wifi_driver_deinit(void)
{
    int ret;

    if (!wifi_driver_deinit) {
        return AT_WIFI_DRIVER_NOT_SUPPORTED;
    }
    at_wifi_stop();
    ret = wifi_driver_deinit();
    if (ret == 0) {
        g_wifi_driver_initialized = false;
    }
    return ret;
}

bool at_wifi_driver_is_initialized(void)
{
    return g_wifi_driver_initialized;
}
#endif

int at_wifi_hostname_set(char *hostname)
{
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK) && LWIP_NETIF_HOSTNAME
    struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_STA);
    if (netif) {
        netif_set_hostname(netif, hostname);
    }
#endif
    return 0;
}

const char *at_wifi_hostname_get(void)
{
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK) && LWIP_NETIF_HOSTNAME
    struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_STA);
    if (netif) {
        return netif_get_hostname(netif);
    }
#endif
    return NULL;
}

bool at_wifi_is_busy(void)
{
    if (!at_wifi_config) {
        return false;
    }

    if ((at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) &&
        g_wifi_ap_is_start == 1) {
        return true;
    }
    if ((at_wifi_config->wifi_mode == WIFI_STATION_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) &&
        at_wifi_config->connecting_state) {
        return true;
    }
    return false;
}

/* This function must be called after wifi init done */
int at_wifi_main_init(void)
{
#if LWIP_IPV6 && LWIP_NETIF_EXT_STATUS_CALLBACK
    /* Register before automatic connection can enable IPv6 and start DAD. */
    LOCK_TCPIP_CORE();
    if (!g_wifi_ip6_callback.callback_fn) {
        netif_add_ext_callback(&g_wifi_ip6_callback, wifi_ip6_status_callback);
    }
    UNLOCK_TCPIP_CORE();
#endif
#if defined(CONFIG_IPV6) && (CONFIG_IPV6) && defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
    if (at_net_config->ipv6_enable && wifi_sta_ipv6_enable(1) != 0) {
        LOG_E("Failed to restore IPv6 enable state\r\n");
    }
#endif
#ifdef CONFIG_ATMODULE_FULL_FEAT
    if (at_wifi_config->sta_proto.byte) {
        at_wifi_mode_set(0, at_wifi_config->sta_proto);
    } else {
        at_wifi_config->sta_proto = at_wifi_mode_get(0);
    }
    if (at_wifi_config->ap_proto.byte) {
        at_wifi_mode_set(1, at_wifi_config->ap_proto);
    } else {
        at_wifi_config->ap_proto = at_wifi_mode_get(1);
    }
#endif
    at_port_netmode_set(at_wifi_config->netmode);
    if (at_wifi_config->netmode == 0) {
        at_wifi_config->dhcp_state.bit.sta_dhcp = 0;
    }
    if (at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        at_wifi_ap_start();
    }

    if (at_wifi_config->wifi_mode == WIFI_STATION_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        if (at_wifi_config->auto_conn == WIFI_AUTOCONN_ENABLE) {
            at_wifi_sta_set_reconnect();
            wifiopt_sta_connect(0);
        }
    }
    return 0;
}
