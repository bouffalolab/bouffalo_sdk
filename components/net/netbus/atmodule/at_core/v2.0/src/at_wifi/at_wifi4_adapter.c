/**
  ******************************************************************************
  * @file    at_wifi_adapter.c
  * @version V1.0
  * @date
  * @brief   WiFi Adapter Layer Implementation
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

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

#include <wifi_mgmr_ext.h>
#include "bl60x_fw_api.h"
#include "bl60x_wifi_driver/bl_msg_tx.h"
#include "bl60x_wifi_driver/wifi_mgmr.h"

extern int wifi_mgmr_rf_pwr_off(void);
extern int wifi_mgmr_rf_pwr_on(void);
extern int at_wifi_main_init(void);

#include "at_main.h"
#include "at_core.h"
#include "at_port.h"
#include "at_base_config.h"
#include "at_wifi_config.h"
#include "at_wifi_mgmr.h"

#define DBG_TAG "WIFI_ADAPTER"
#include "log.h"

#define AT_WIFI_ADAPTER_PRINTF AT_CMD_PRINTF

#ifdef CONFIG_LPAPP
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

bool at_wifi_modem_sleep_listen_interval_supported(void)
{
    return false;
}

int at_wifi_modem_sleep_apply(int mode)
{
    switch (mode) {
    case BASE_SLEEP_MODE_DISABLE:
        return wifi_mgmr_sta_ps_exit();
    case BASE_SLEEP_MODE_MODEM:
        return wifi_mgmr_sta_ps_enter(PS_MODE_ON_DYN);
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

static void _wifi_event_cb(void *private_data, uint32_t code)
{
    /* Wi-Fi firmware/manager startup is owned by the SDK; the AT module only
     * consumes runtime events and must not start the Wi-Fi stack itself. */
    if (code == CODE_WIFI_ON_INIT_DONE) {
        return;
    }

    at_wifi_event_notify(private_data, at_wifi_event_code_get(code));
}

static void wifi_event_start(uint32_t code)
{
    BaseType_t xReturn;

    xReturn = xTimerPendFunctionCall(_wifi_event_cb, NULL, code, 0);
    configASSERT(xReturn == pdPASS);
}

void mfg_config(void)
{

}

static void wifi_event_handler(async_input_event_t event, void *private_data)
{
#ifdef CONFIG_ATMODULE_WIFI_STA
    if (event->code == CODE_WIFI_ON_SCAN_DONE) {
        at_scan_done_event(event->value == WIFI_SCAN_DONE_EVENT_OK);
        return;
    }
#endif
    wifi_event_start(event->code);
}

// WiFi Adapter Wrapper Functions

int at_wifi_mgmr_sta_listen_interval_set(uint8_t listen_interval)
{
#ifdef CONFIG_ATMODULE_WIFI_STA
    return wifi_mgmr_set_listen_interval(listen_interval);
#else
    return -1;
#endif
}

struct netif *at_wifi_netif_get(uint8_t vif_idx)
{
    if (AT_WIFI_VIF_STA == vif_idx) {
        return wifi_mgmr_sta_netif_get();
    } else {
        return wifi_mgmr_ap_netif_get();
    }
}

int at_wifi_mgmr_sta_state_get(void)
{
    return at_wifi_mgmr_state_get() == AT_WIFI_STATE_STA_CONNECTED;
}

int at_wifi_mgmr_ap_state_get(void)
{
    int state;
    wifi_mgmr_state_get(&state);
    return WIFI_STATE_AP_IS_ENABLED(state);
}

bool at_wifi_mgmr_sta_authmode_supported(uint8_t authmode)
{
    return authmode == AT_WIFI_AUTH_AUTO || authmode == AT_WIFI_AUTH_WPA_PSK;
}

int at_wifi_mgmr_sta_connect(const wifi_sta_info *info, const char *key, uint8_t use_dhcp, int timeout_ms)
{
    ap_connect_adv_t config = {0};

    (void)timeout_ms;
    if (memcmp(info->bssid, (const uint8_t[6]){0}, sizeof(info->bssid)) != 0) {
        config.ap_info.type = AP_INFO_TYPE_PRESIST;
        config.ap_info.bssid = (uint8_t *)info->bssid;
    }
    config.ap_info.use_dhcp = use_dhcp;
    if (!info->scan_mode) {
        config.flags |= WIFI_CONNECT_STOP_SCAN_ALL_CHANNEL_IF_TARGET_AP_FOUND;
    }
    if (info->authmode == AT_WIFI_AUTH_WPA_PSK) {
        config.flags |= WIFI_CONNECT_PCI_EN;
    }
    if (info->pmf) {
        config.flags |= WIFI_CONNECT_PMF_CAPABLE;
    }
    if (info->pmf == 2) {
        config.flags |= WIFI_CONNECT_PMF_REQUIRED;
    }
    if (strlen(key) == 64) {
        config.psk = (char *)key;
    }

    wifi_mgmr_sta_autoconnect_disable();
    return wifi_mgmr_sta_connect_ext(wifi_mgmr_sta_enable(), (char *)info->ssid,
                                    key[0] && !config.psk ? (char *)key : NULL, &config);
}

int at_wifi_mgmr_sta_dhcp_set(uint8_t enable)
{
    /* The manager cannot cancel an active IP acquisition timeout through its API. */
    if (netif_is_link_up(wifi_mgmr_sta_netif_get())) {
        return -1;
    }
    if (enable) {
        return wifi_mgmr_sta_ip_unset();
    }
    return 0;
}

int at_wifi_mgmr_rf_pwr_off(void)
{
    return wifi_mgmr_rf_pwr_off();
}

int at_wifi_mgmr_rf_pwr_on(void)
{
    return wifi_mgmr_rf_pwr_on();
}

int at_wifi_mgmr_sta_connect_ind_stat_get(at_wifi_mgmr_connect_ind_stat_info_t *info)
{
    wifi_mgmr_sta_connect_ind_stat_info_t wifi_info;
    wifi_mgmr_sta_connect_ind_stat_get(&wifi_info);

    // Copy only needed members from wifi_mgmr structure to adapter structure
    strncpy(info->ssid, wifi_info.ssid, sizeof(info->ssid) - 1);
    info->ssid[sizeof(info->ssid) - 1] = '\0';
    memcpy(info->bssid, wifi_info.bssid, sizeof(info->bssid));
    info->channel = wifi_info.chan_id;
    info->security = 0;

    return 0;
}

int at_wifi_mgmr_sta_rssi_get(int *rssi)
{
    return wifi_mgmr_rssi_get(rssi);
}

int at_wifi_mgmr_sta_ip_set(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns)
{
    return wifi_mgmr_sta_ip_set(ip, mask, gw, dns, 0);
}

int at_wifi_mgmr_sta_scan(const at_wifi_mgmr_scan_params_t *scan_cfg)
{
    uint16_t channels[AT_WIFI_SCAN_2G_CHANNELS];
    int channels_cnt = 0;
    char ssid[AT_WIFI_MGMR_SSID_LEN + 1];

    /* The Wi-Fi manager currently accepts a fixed dwell time per channel. */
    if (scan_cfg->scan_time_min_ms && scan_cfg->scan_time_min_ms != scan_cfg->scan_time_max_ms) {
        return -1;
    }

    int country_channel_count = bl_msg_get_channel_nums();
    for (int i = 0; i < scan_cfg->channels_cnt; i++) {
        uint8_t channel = scan_cfg->channels[i];

        if (channel > AT_WIFI_SCAN_2G_CHANNELS) {
            return -1;
        }
        if (channel <= country_channel_count) {
            channels[channels_cnt++] = channel;
        }
    }
    if (scan_cfg->channels_cnt && !channels_cnt) {
        return -1;
    }
    memcpy(ssid, scan_cfg->ssid_array, scan_cfg->ssid_length);
    ssid[scan_cfg->ssid_length] = '\0';

    /* A firmware SSID filter forces active scanning. AT filters passive scan results by SSID. */
    return wifi_mgmr_scan_adv(NULL, NULL, channels, channels_cnt, scan_cfg->bssid_set_flag ? scan_cfg->bssid : NULL,
                              !scan_cfg->passive && scan_cfg->ssid_length ? ssid : NULL, !scan_cfg->passive,
                              scan_cfg->scan_time_max_ms * 1000U);
}

int at_wifi_mgmr_ap_sta_info_get(at_wifi_mgmr_sta_basic_info_t *sta_info, int index)
{
    struct wifi_sta_basic_info wifi_sta_info;
    int ret = wifi_mgmr_ap_sta_info_get(&wifi_sta_info, index);

    if (ret == 0) {
        // Copy only available members to adapter structure
        sta_info->sta_idx = wifi_sta_info.sta_idx;
        sta_info->is_used = wifi_sta_info.is_used;
        memcpy(sta_info->sta_mac, wifi_sta_info.sta_mac, sizeof(sta_info->sta_mac));
        sta_info->rssi = 0; // Set default value if not available
    }

    return ret;
}

int at_wifi_mgmr_ap_sta_delete(int sta_idx)
{
    return wifi_mgmr_ap_sta_delete(sta_idx);
}

void at_wifi_mgmr_get_country_code(char *country_code)
{
    wifi_conf_t conf;
    wifi_mgmr_get_wifi_channel_conf(&conf);

    strlcpy(country_code, conf.country_code, sizeof(conf.country_code));
}

int at_wifi_mgmr_get_country(char *code, uint8_t *start_channel, uint8_t *channel_count)
{
    wifi_conf_t conf;

    wifi_mgmr_get_wifi_channel_conf(&conf);
    strlcpy(code, conf.country_code, sizeof(conf.country_code));
    *start_channel = 1;
    *channel_count = conf.channel_nums;
    return 0;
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
    for (int i = 0; i < WIFI_COUNTRY_CODE_WORLD; i++) {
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

int at_wifi_mgmr_get_channel_nums(const char *country_code, uint8_t *c24g_cnt, uint8_t *c5g_cnt)
{
    wifi_conf_t conf;
    wifi_mgmr_get_wifi_channel_conf(&conf);

    if (c24g_cnt) {
        *c24g_cnt = conf.channel_nums;
    }
    return 0;
}

int at_wifi_mgmr_sta_disconnect(void)
{
    return wifi_mgmr_sta_disconnect();
}

int at_wifi_mgmr_sta_wps_pbc(int auth, const uint8_t *bssid, uint8_t channel)
{
    return -1;
}

int at_wifi_mgmr_sta_wps_pbc_cancel(void)
{
    return 0;
}

int at_wifi_mgmr_set_country_code(const char *code)
{
    return wifi_mgmr_set_country_code((char *)code);
}

int at_wifi_mgmr_sta_autoconnect_disable(void)
{
    return wifi_mgmr_sta_autoconnect_disable();
}

int at_wifi_mgmr_ap_stop(void)
{
    int state = 0;
    wifi_mgmr_state_get(&state);
    if (state == WIFI_STATE_WITH_AP_IDLE || state == WIFI_STATE_WITH_AP_CONNECTING ||
        state == WIFI_STATE_WITH_AP_CONNECTED_IP_GETTING || state == WIFI_STATE_WITH_AP_CONNECTED_IP_GOT)
        return wifi_mgmr_ap_stop(NULL);
    return 0;
}

int at_wifi_mgmr_ap_start(at_wifi_mgmr_ap_params_t *config)
{
    return wifi_mgmr_ap_start(wifi_mgmr_ap_enable(), config->ssid, config->hidden_ssid, config->key, config->channel);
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

int at_wifi_mgmr_conf_max_sta(uint8_t max_sta)
{
    return wifi_mgmr_conf_max_sta(max_sta);
}

bool at_wifi_mgmr_ap_params_supported(uint8_t channel, uint8_t ecn, uint8_t ssid_hidden)
{
    wifi_conf_t conf;

    if ((ecn != AT_WIFI_ENC_OPEN && ecn != AT_WIFI_ENC_WPA2_PSK) || ssid_hidden > 1) {
        return false;
    }
    wifi_mgmr_get_wifi_channel_conf(&conf);
    return channel <= conf.channel_nums;
}

int at_wifi_mgmr_ap_channel_get(uint8_t *channel)
{
    int current_channel;

    if (wifi_mgmr_channel_get(&current_channel) != 0 || current_channel <= 0) {
        return -1;
    }
    *channel = current_channel;
    return 0;
}

int at_wifi_mgmr_sta_channel_get(uint8_t *channel)
{
    int chan;
    int ret = wifi_mgmr_channel_get(&chan);
    *channel = chan;
    return ret;
}

int at_wifi_mgmr_set_mode(uint8_t ap_or_sta, at_wifi_mode_t mode)
{
    return -1;
}

int at_wifi_mgmr_get_mode(uint8_t ap_or_sta)
{
    return -1;
}

int at_wifi_mgmr_sta_info_status_code_get(void)
{
    int status_code;

    wifi_mgmr_status_code_get(&status_code);
    return status_code;
}

int at_wifi_mgmr_sta_connect_error_get(void)
{
    switch (at_wifi_mgmr_sta_info_status_code_get()) {
        case WLAN_FW_SUCCESSFUL:
        case UINT16_MAX:
            return 0;
        case WLAN_FW_AUTH_OR_ASSOC_RESPONSE_TIMEOUT_FAILURE:
            return 1;
        case WLAN_FW_4WAY_HANDSHAKE_ERROR_PSK_TIMEOUT_FAILURE:
            return 2;
        case WLAN_FW_SCAN_NO_BSSID_AND_CHANNEL:
            return 3;
        default:
            return 4;
    }
}

void (*pfn_sniffer_cb)(uint8_t *pkt, int pkt_len, void *env) = NULL;
static void _sniffer_cb_adv(void *env, void *pkt_wrap, bl_rx_info_t *info)
{
    //if (pfn_sniffer_cb) {
    //    pfn_sniffer_cb(pkt_wrap, info->length, env);
    //}
}

int at_wifi_mgmr_sniffer_enable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    pfn_sniffer_cb = sniffer_item->cb;
    wifi_mgmr_sniffer_register_adv(sniffer_item->cb_arg, _sniffer_cb_adv);
    wifi_mgmr_sniffer_enable();
    return 0;
}

int at_wifi_mgmr_sniffer_disable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    wifi_mgmr_sniffer_disable();
    return 0;
}

int at_wifi_mgmr_state_get(void)
{
    int state;
    wifi_mgmr_state_get(&state);
    switch (state) {
        case WIFI_STATE_CONNECTED_IP_GETTING:
        case WIFI_STATE_CONNECTED_IP_GOT:
        case WIFI_STATE_WITH_AP_CONNECTED_IP_GETTING:
        case WIFI_STATE_WITH_AP_CONNECTED_IP_GOT:
            return AT_WIFI_STATE_STA_CONNECTED;
        case WIFI_STATE_CONNECTING:
        case WIFI_STATE_WITH_AP_CONNECTING:
            return AT_WIFI_STATE_STA_CONNECTING;
        default:
            return AT_WIFI_STATE_STA_DISCONNECTED;
    }
}

// WiFi MAC address management
int at_wifi_mgmr_ap_mac_get(uint8_t mac[6])
{
    return wifi_mgmr_ap_mac_get(mac);
}

int at_wifi_mgmr_ap_mac_set(uint8_t mac[6])
{
    return wifi_mgmr_ap_mac_set(mac);
}

int at_wifi_mgmr_sta_mac_get(uint8_t mac[6])
{
    return wifi_mgmr_sta_mac_get(mac);
}

int at_wifi_mgmr_sta_mac_set(uint8_t mac[6])
{
    return wifi_mgmr_sta_mac_set(mac);
}

// WiFi utility functions
int at_wifi_mgmr_scan_get_ecn(uint8_t auth)
{
    if (auth == WIFI_EVENT_BEACON_IND_AUTH_OPEN) {
        return 0;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WEP) {
        return 1;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA_PSK) {
        return 2;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA2_PSK) {
        return 3;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA_WPA2_PSK) {
        return 4;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA_ENT) {
        return 5;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA3_SAE) {
        return 6;
    } else if (auth == WIFI_EVENT_BEACON_IND_AUTH_WPA2_PSK_WPA3_SAE) {
        return 7;
    } else {
        return 8;
    }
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

int at_wifi_mgmr_scan_ap_all(void *env, void (*cb)(void *, const at_wifi_mgmr_scan_item_t *))
{
    /* Read the group cipher, protocol, WPS and timestamp from the scan cache. */
    bflb_os_mutex_lock(wifiMgmr.scan_items_lock);
    for (size_t i = 0; i < sizeof(wifiMgmr.scan_items) / sizeof(wifiMgmr.scan_items[0]); i++) {
        wifi_mgmr_scan_item_t *scan = &wifiMgmr.scan_items[i];

        if (!scan->is_used || wifi_mgmr_scan_item_is_timeout(&wifiMgmr, scan)) {
            continue;
        }
        uint8_t ecn = AT_WIFI_SCAN_ECN_UNKNOWN;
        if (scan->auth <= WIFI_EVENT_BEACON_IND_AUTH_WPA2_PSK_WPA3_SAE) {
            ecn = at_wifi_mgmr_scan_get_ecn(scan->auth);
        }
        at_wifi_mgmr_scan_item_t item = {
            .mode = scan->mode,
            .timestamp_lastseen = scan->timestamp_lastseen,
            .channel = scan->channel,
            .rssi = scan->rssi,
            .ecn = ecn,
            .pairwise_cipher = at_wifi_mgmr_scan_get_cipher(scan->cipher),
            .group_cipher = at_wifi_mgmr_scan_get_cipher(scan->group_cipher),
            .wps = scan->wps,
        };
        memcpy(item.ssid, scan->ssid, sizeof(scan->ssid));
        memcpy(item.bssid, scan->bssid, sizeof(item.bssid));
        if (item.ecn != 0 && item.pairwise_cipher == 0) {
            item.pairwise_cipher = AT_WIFI_SCAN_CIPHER_UNKNOWN;
        }
        if (item.ecn != 0 && item.group_cipher == 0) {
            item.group_cipher = AT_WIFI_SCAN_CIPHER_UNKNOWN;
        }
        cb(env, &item);
    }
    bflb_os_mutex_unlock(wifiMgmr.scan_items_lock);
    return 0;
}

int at_wifi_start(void)
{
    async_register_event_filter(EV_WIFI, wifi_event_handler, NULL);
    at_wifi_main_init();
    return 0;
}

