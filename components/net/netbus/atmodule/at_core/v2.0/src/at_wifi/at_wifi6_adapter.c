/**
  ******************************************************************************
  * @file    at_wifi_adapter.c
  * @version V1.0
  * @date
  * @brief   WiFi Adapter Layer Implementation
  ******************************************************************************
  */

#include <string.h>

#include "wifi_mgmr.h"
#include "at_wifi_mgmr.h"
#include "bl_fw_api.h"

extern int wifi_mgmr_rf_pwr_off(void);
extern int wifi_mgmr_rf_pwr_on(void);
extern int wifi_sta_disconnect(void);

int at_wifi_mgmr_sta_listen_interval_set(uint8_t listen_interval)
{
#if AT_WIFI_STA_LISTEN_INTERVAL_MAX
    return wifi_mgmr_sta_set_listen_itv(listen_interval);
#else
    return -1;
#endif
}

// WiFi MAC address management
int at_wifi_mgmr_sta_mac_get(uint8_t mac[6])
{
    return wifi_mgmr_sta_mac_get(mac);
}

#ifdef CONFIG_ATMODULE_WIFI_STA
int at_wifi_mgmr_sta_state_get(void)
{
    return wifi_mgmr_sta_state_get();
}

int at_wifi_mgmr_sta_connect_ind_stat_get(at_wifi_mgmr_connect_ind_stat_info_t *info)
{
    wifi_mgmr_connect_ind_stat_info_t wifi_info;
    int ret = wifi_mgmr_sta_connect_ind_stat_get(&wifi_info);

    if (ret == 0) {
        // Copy only needed members from wifi_mgmr structure to adapter structure
        strncpy(info->ssid, wifi_info.ssid, sizeof(info->ssid) - 1);
        info->ssid[sizeof(info->ssid) - 1] = '\0';
        memcpy(info->bssid, wifi_info.bssid, sizeof(info->bssid));
        info->channel = wifi_info.channel;
        info->security = wifi_info.security;
    }

    return ret;
}

int at_wifi_mgmr_sta_rssi_get(int *rssi)
{
    return wifi_mgmr_sta_rssi_get(rssi);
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

int at_wifi_mgmr_sta_disconnect(void)
{
    return wifi_sta_disconnect();
}

int at_wifi_mgmr_sta_autoconnect_disable(void)
{
    return wifi_mgmr_sta_autoconnect_disable();
}

int at_wifi_mgmr_sta_info_status_code_get(void)
{
    return wifi_mgmr_sta_info_status_code_get();
}

int at_wifi_mgmr_sta_connect_error_get(void)
{
    switch (wifi_mgmr_sta_info_status_code_get()) {
        case WLAN_FW_SUCCESSFUL:
        case WLAN_CODE_NOTUSED:
            return 0;
        case WLAN_FW_AUTH_OR_ASSOC_RESPONSE_TIMEOUT_FAILURE:
            return 1;
        case WLAN_FW_4WAY_HANDSHAKE_ERROR_PSK_TIMEOUT_FAILURE:
        case WLAN_FW_SAE_CONFIRM_FAIL:
        case WLAN_FW_4WAY_HANDSHAKE_EAPOL3_TIMEOUT:
            return 2;
        case WLAN_FW_SCAN_NO_BSSID_AND_CHANNEL:
            return 3;
        default:
            return 4;
    }
}

#endif

#ifdef CONFIG_ATMODULE_WIFI_AP
int at_wifi_mgmr_ap_state_get(void)
{
    return wifi_mgmr_ap_state_get();
}

int at_wifi_mgmr_ap_stop(void)
{
    return wifi_mgmr_ap_stop();
}

int at_wifi_mgmr_ap_start(at_wifi_mgmr_ap_params_t *config)
{
    // Convert adapter params to wifi_mgmr params
    wifi_mgmr_ap_params_t wifi_config;

    memset(&wifi_config, 0, sizeof(wifi_mgmr_ap_params_t));
    wifi_config.use_ipcfg = true; // hardcode

    wifi_config.ssid = config->ssid;
    wifi_config.key = config->key;
    wifi_config.hidden_ssid = config->hidden_ssid;
    wifi_config.channel = config->channel;
    wifi_config.type = config->bandwidth - AT_WIFI_BW_20;
    wifi_config.ap_max_inactivity = config->ap_inactive_time;
    wifi_config.use_dhcpd = config->use_dhcpd;
    wifi_config.start = config->start;
    wifi_config.limit = config->limit;
    wifi_config.ap_ipaddr = config->ap_ipaddr;
    wifi_config.ap_mask = config->ap_mask;
    wifi_config.akm = config->akm;

    return wifi_mgmr_ap_start(&wifi_config);
}

int at_wifi_mgmr_sta_channel_get(uint8_t *channel)
{
    return wifi_mgmr_sta_channel_get(channel);
}

int at_wifi_mgmr_conf_max_sta(uint8_t max_sta)
{
    return wifi_mgmr_conf_max_sta(max_sta);
}

#endif

int at_wifi_mgmr_set_country_code(const char *code)
{
    return wifi_mgmr_set_country_code((char *)code);
}

#ifdef CONFIG_ATMODULE_FULL_FEAT
int at_wifi_mgmr_rf_pwr_off(void)
{
    return wifi_mgmr_rf_pwr_off();
}

int at_wifi_mgmr_rf_pwr_on(void)
{
    return wifi_mgmr_rf_pwr_on();
}

void at_wifi_mgmr_get_country_code(char *country_code)
{
    wifi_mgmr_get_country_code(country_code);
}

int at_wifi_mgmr_get_channel_nums(const char *country_code, uint8_t *c24g_cnt, uint8_t *c5g_cnt)
{
    return wifi_mgmr_get_channel_nums(country_code, c24g_cnt, c5g_cnt);
}

#endif
