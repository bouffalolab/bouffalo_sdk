/**
  ******************************************************************************
  * @file    at_wifi_wl80211.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "at_wifi_main.h"
extern int at_wifi_main_init(void);
#include <FreeRTOS.h>
#include <timers.h>
#include "wl80211.h"
#include "wifi_mgmr.h"
#include "at_wifi_mgmr.h"
#include "at_base_config.h"
#include "supplicant.h"
#include "bl_wpa.h"
#include "async_event.h"
#include <lwip/etharp.h>
#include <lwip/mem.h>
#include <lwip/netifapi.h>
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include "lwip/dns.h"

#ifdef CONFIG_LPAPP
#include "at_main.h"
#include "at_core.h"

int at_wifi_mgmr_sta_twt_status_get(at_wifi_twt_flow_t flows[AT_WIFI_TWT_MAX_FLOWS])
{
    return -1;
}

int at_wifi_mgmr_sta_twt_teardown(uint8_t neg_type, bool all_twt, uint8_t flow_id)
{
    return -1;
}

int at_wifi_mgmr_coex_duty_set(uint8_t active_ms)
{
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
}

int at_wifi_mgmr_coex_status_get(at_wifi_coex_status_t *status)
{
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
}

int at_wifi_mgmr_coex_ps_set(bool enable)
{
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
}
#endif

extern struct netif vif2netif[WL80211_VIF_MAX];

bool at_wifi_modem_sleep_listen_interval_supported(void)
{
    return false;
}

int at_wifi_modem_sleep_apply(int mode)
{
    switch (mode) {
    case BASE_SLEEP_MODE_DISABLE:
        wifi_mgmr_sta_ps_exit();
        return 0;
    case BASE_SLEEP_MODE_MODEM:
        wifi_mgmr_sta_ps_enter();
        return 0;
    default:
        return -1;
    }
}

static int at_wifi_event_code_get(uint32_t code)
{
    if (code == CODE_WIFI_ON_MGMR_DONE) {
        return AT_WIFI_EVENT_INIT_DONE;
    } else if (code == CODE_WIFI_ON_CONNECTED) {
        return AT_WIFI_EVENT_CONNECTED;
    } else if (code == CODE_WIFI_ON_GOT_IP) {
        return AT_WIFI_EVENT_GOTIP;
#ifdef CODE_WIFI_ON_GOT_IP6
    } else if (code == CODE_WIFI_ON_GOT_IP6) {
        return AT_WIFI_EVENT_GOTIP6_GL;
#endif
    } else if (code == CODE_WIFI_ON_DISCONNECT) {
        return AT_WIFI_EVENT_DISCONNECTED;
    } else if (code == CODE_WIFI_ON_AP_STARTED) {
        return AT_WIFI_EVENT_AP_STARTED;
    } else if (code == CODE_WIFI_ON_AP_STOPPED) {
        return AT_WIFI_EVENT_AP_STOP;
    } else if (code == CODE_WIFI_ON_AP_STA_ADD) {
        return AT_WIFI_EVENT_AP_STA_ADD;
    } else if (code == CODE_WIFI_ON_AP_STA_DEL) {
        return AT_WIFI_EVENT_AP_STA_DEL;
    }
    return 0;
}

static void _wifi_event(void *private_data, uint32_t code)
{
    at_wifi_event_notify(private_data, code);
}

static void wifi_event_start(uint32_t code)
{
    BaseType_t xReturn;

    xReturn = xTimerPendFunctionCall(_wifi_event, NULL, code, 0);
    configASSERT(xReturn == pdPASS);
}

static void wifi_mgmr_event_handler(async_input_event_t ev, void *priv)
{
    /* Application-layer observer of the system async event bus. The WL80211
     * -> EV_WIFI translation, netif/DHCP handling and manager processing are
     * owned by the Wi-Fi layer; the AT module only forwards the published
     * events to the AT core. */
#ifdef CONFIG_ATMODULE_WIFI_STA
    if (ev->code == CODE_WIFI_ON_SCAN_DONE) {
        at_scan_done_event(true);
        return;
    }
#endif
    wifi_event_start(at_wifi_event_code_get(ev->code));
}

struct netif *at_wifi_netif_get(uint8_t vif_idx)
{
    if (vif_idx == AT_WIFI_VIF_STA) {
        return &(vif2netif[WL80211_VIF_STA]);
    } else {
        return &(vif2netif[WL80211_VIF_AP]);
    }
}

int at_wifi_start(void)
{
    /* Application-layer listener only: EV_WL80211 is owned by the Wi-Fi layer
     * and must not be taken over by upper layers. */
    if (async_register_event_filter(EV_WIFI, wifi_mgmr_event_handler, NULL) != 0) {
        abort();
    }

    at_wifi_main_init();
    return 0;
}

void at_wifi_mgmr_ap_config_prepare(wifi_ap_info *info)
{
    if (info->ecn != AT_WIFI_ENC_OPEN) {
        info->ecn = AT_WIFI_ENC_WPA2_PSK;
    }
}

uint16_t at_wifi_mgmr_ap_inactive_time_max(void)
{
    return 0;
}

int at_wifi_mgmr_ap_bandwidth_max(uint8_t band)
{
    return band == AT_WIFI_BAND_2G4 ? AT_WIFI_BW_20 : 0;
}

int at_wifi_mgmr_ap_mac_get(uint8_t mac[6])
{
    struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_AP);

    if (!netif || netif->hwaddr_len != 6) {
        return -1;
    }
    memcpy(mac, netif->hwaddr, 6);
    return 0;
}

int at_wifi_mgmr_ap_mac_set(uint8_t mac[6])
{
    (void)mac;
    return -1;
}

int at_wifi_mgmr_sta_mac_set(uint8_t mac[6])
{
    (void)mac;
    return -1;
}

int at_wifi_mgmr_set_country(const char *code, uint8_t start_channel, uint8_t channel_count)
{
    return -1;
}

int at_wifi_mgmr_check_country_code(const char *code, uint8_t start_channel, uint8_t channel_count)
{
    const char *country_codes[] = AT_WIFI_COUNTRY_CODE;

    (void)start_channel;
    if (channel_count == 0) {
        return -1;
    }
    for (int i = 0; i < WIFI_COUNTRY_CODE_MAX; i++) {
        if (strcmp(code, country_codes[i]) == 0) {
            return 0;
        }
    }
    return -1;
}

void at_wifi_mgmr_ieee80211d_enable(bool enable)
{
    (void)enable;
}

int at_wifi_mgmr_state_get(void)
{
    return -1;
}

#ifdef CONFIG_ATMODULE_WIFI_STA
extern void _wifi_mgmr_sta_link_down(void);

bool at_wifi_mgmr_sta_authmode_supported(uint8_t authmode)
{
    return authmode == AT_WIFI_AUTH_AUTO;
}

int at_wifi_mgmr_sta_connect(const wifi_sta_info *info, const char *key, uint8_t use_dhcp, int timeout_ms)
{
    wifi_mgmr_sta_connect_params_t config = { 0 };

    config.freq1 = info->freq;
    config.freq2 = info->freq;
    config.pmf_cfg = info->pmf;
    config.use_dhcp = use_dhcp;
    if (memcmp(info->bssid, (const uint8_t[6]){ 0 }, sizeof(info->bssid)) != 0) {
        snprintf(config.bssid_str, sizeof(config.bssid_str), "%02x:%02x:%02x:%02x:%02x:%02x", info->bssid[0],
                 info->bssid[1], info->bssid[2], info->bssid[3], info->bssid[4], info->bssid[5]);
    }

    (void)timeout_ms;
    if (info->authmode >= AT_WIFI_AUTH_WPA_PSK) {
        return -1;
    }
    memcpy(config.ssid, info->ssid, strlen(info->ssid));
    memcpy(config.key, key, strlen(key));
    _wifi_mgmr_sta_link_down();
    return wifi_mgmr_sta_connect(&config);
}

int at_wifi_mgmr_sta_ip_set(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns)
{
    if (netifapi_dhcp_stop(at_wifi_netif_get(AT_WIFI_VIF_STA)) != ERR_OK) {
        return -1;
    }

    return wifi_mgmr_sta_ip_set(ip, mask, gw, dns);
}

int at_wifi_mgmr_sta_dhcp_set(uint8_t enable)
{
    /* The manager has no API to update DHCP policy on an active connection. */
    if (at_wifi_mgmr_sta_state_get()) {
        return -1;
    }
    return 0;
}

int at_wifi_mgmr_sta_scan(const at_wifi_mgmr_scan_params_t *scan_cfg)
{
    wifi_mgmr_scan_params_t wifi_scan_cfg = { 0 };

    /* The Wi-Fi manager currently accepts a fixed dwell time per channel. */
    if (scan_cfg->scan_time_min_ms && scan_cfg->scan_time_min_ms != scan_cfg->scan_time_max_ms) {
        return -1;
    }
    if ((size_t)scan_cfg->channels_cnt > sizeof(wifi_scan_cfg.channels)) {
        return -1;
    }
#ifndef BL618DG
    for (int i = 0; i < scan_cfg->channels_cnt; i++) {
        if (scan_cfg->channels[i] > AT_WIFI_SCAN_2G_CHANNELS) {
            return -1;
        }
    }
#endif
    wifi_scan_cfg.ssid_length = scan_cfg->ssid_length;
    memcpy(wifi_scan_cfg.ssid_array, scan_cfg->ssid_array, sizeof(wifi_scan_cfg.ssid_array));
    memcpy(wifi_scan_cfg.bssid, scan_cfg->bssid, sizeof(wifi_scan_cfg.bssid));
    wifi_scan_cfg.bssid_set_flag = scan_cfg->bssid_set_flag;
    wifi_scan_cfg.channels_cnt = scan_cfg->channels_cnt;
    memcpy(wifi_scan_cfg.channels, scan_cfg->channels, scan_cfg->channels_cnt);
    /* Convert milliseconds to the nearest 802.11 time unit (1024 us). */
    wifi_scan_cfg.duration = (scan_cfg->scan_time_max_ms * 1000U + 512U) / 1024U;
    wifi_scan_cfg.passive = scan_cfg->passive;

    /* wl80211 computes dwell time as probe interval multiplied by probe count. */
    wifi_scan_cfg.probe_cnt = 1;
    return wifi_mgmr_sta_scan(&wifi_scan_cfg);
}

static int at_wifi_mgmr_scan_get_cipher(uint8_t cipher)
{
    if (cipher == WIFI_EVENT_BEACON_IND_CIPHER_NONE) {
        return 0;
    } else if (cipher == WIFI_EVENT_BEACON_IND_CIPHER_WEP) {
        return 1;
    } else if (cipher == WIFI_EVENT_BEACON_IND_CIPHER_AES) {
        return 4;
    } else if (cipher == WIFI_EVENT_BEACON_IND_CIPHER_TKIP) {
        return 3;
    } else if (cipher == WIFI_EVENT_BEACON_IND_CIPHER_TKIP_AES) {
        return 5;
    } else {
        return AT_WIFI_SCAN_CIPHER_UNKNOWN;
    }
}

struct at_wifi_scan_context {
    void *env;
    void (*cb)(void *, const at_wifi_mgmr_scan_item_t *);
};

static void at_wifi_scan_item_convert(void *env, void *arg, wifi_mgmr_scan_item_t *scan)
{
    struct at_wifi_scan_context *ctx = env;
    uint8_t ecn = AT_WIFI_SCAN_ECN_UNKNOWN;
    if (scan->auth <= WIFI_EVENT_BEACON_IND_AUTH_WPA2_PSK_WPA3_SAE) {
        ecn = at_wifi_mgmr_scan_get_ecn(scan->auth);
    }
    struct wl80211_scan_result_item key = { 0 };
    memcpy(key.bssid, scan->bssid, sizeof(key.bssid));
    const struct wl80211_scan_result_item *result = RB_FIND(_scan_result_tree, &wl80211_scan_result, &key);
    if (result) {
        if (result->key_mgmt & WPA_KEY_MGMT_WAPI_PSK) {
            ecn = 8;
        } else if (result->key_mgmt & WPA_KEY_MGMT_IEEE8021X_SUITE_B_192) {
            ecn = 10;
        } else if (!result->key_mgmt &&
                   (result->flags & (WL80211_SCAN_AP_RESULT_FLAGS_HAS_RSN | WL80211_SCAN_AP_RESULT_FLAGS_HAS_WPA))) {
            ecn = AT_WIFI_SCAN_ECN_UNKNOWN;
        }
    }
    uint8_t pairwise = at_wifi_mgmr_scan_get_cipher(scan->cipher);
    at_wifi_mgmr_scan_item_t item = {
        .mode = scan->mode,
        .timestamp_lastseen = scan->timestamp_lastseen,
        .channel = scan->channel,
        .rssi = scan->rssi,
        .ecn = ecn,
        .pairwise_cipher = (ecn != 0 && pairwise == 0) ? AT_WIFI_SCAN_CIPHER_UNKNOWN : pairwise,
        .group_cipher = ecn == 0 ? 0 : AT_WIFI_SCAN_CIPHER_UNKNOWN,
        .wps = scan->wps,
    };

    memcpy(item.ssid, scan->ssid, sizeof(scan->ssid));
    memcpy(item.bssid, scan->bssid, sizeof(item.bssid));
    ctx->cb(ctx->env, &item);
}

int at_wifi_mgmr_scan_ap_all(void *env, void (*cb)(void *, const at_wifi_mgmr_scan_item_t *))
{
    struct at_wifi_scan_context ctx = { .env = env, .cb = cb };

    return wifi_mgmr_scan_ap_all(&ctx, NULL, at_wifi_scan_item_convert);
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_AP
int at_wifi_mgmr_ap_sta_info_get(at_wifi_mgmr_sta_basic_info_t *sta_info, int index)
{
    return 0;
}

int at_wifi_mgmr_ap_sta_delete(int sta_idx)
{
    return 0;
}

bool at_wifi_mgmr_ap_params_supported(uint8_t channel, uint8_t ecn, uint8_t ssid_hidden)
{
    return ssid_hidden <= 1 && (ecn == AT_WIFI_ENC_OPEN || ecn == AT_WIFI_ENC_WPA2_PSK) &&
           wl80211_channel_check(channel) >= 0;
}

int at_wifi_mgmr_ap_channel_get(uint8_t *channel)
{
    int current_channel = wl80211_freq_to_channel(wl80211_glb.ap_chan_freq);
    if (current_channel <= 0) {
        return -1;
    }
    *channel = current_channel;
    return 0;
}
#endif

#ifdef CONFIG_ATMODULE_FULL_FEAT
int at_wifi_mgmr_get_country(char *code, uint8_t *start_channel, uint8_t *channel_count)
{
    return -1;
}

int at_wifi_mgmr_sta_wps_pbc(int auth, const uint8_t *bssid, uint8_t channel)
{
    return -1;
}

int at_wifi_mgmr_sta_wps_pbc_cancel(void)
{
    return 0;
}

/* WL80211 provides no manager APIs for protocol mode or sniffer control. */
int at_wifi_mgmr_set_mode(uint8_t ap_or_sta, at_wifi_mode_t mode)
{
    return -1;
}

int at_wifi_mgmr_get_mode(uint8_t ap_or_sta)
{
    return -1;
}

int at_wifi_mgmr_sniffer_enable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    return -1;
}

int at_wifi_mgmr_sniffer_disable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    return -1;
}
#endif
