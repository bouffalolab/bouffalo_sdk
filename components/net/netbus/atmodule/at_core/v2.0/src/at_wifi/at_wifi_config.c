/**
  ******************************************************************************
  * @file    at_wifi_config.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <FreeRTOS.h>
//#ifdef EASYFLASH_ENABLE
#include "lfs_kv.h"
//#endif
#include "at_config.h"
#include "at_kv.h"
#include "at_wifi_config.h"
#include "at_wifi_main.h"
#include "at_port.h"
#include "at_pal.h"
#include "at_wifi_mgmr.h"
#include "at_utils_crypto.h"

/* Existing AP records use 4 for WPA3. Store WPA/WPA2 in the unused slot 5. */
#define AT_WIFI_AP_KV_ECN_WPA3     4
#define AT_WIFI_AP_KV_ECN_WPA_WPA2 5

wifi_config *at_wifi_config = NULL;

void at_wifi_dhcp_server_default(wifi_dhcp_server *config, uint32_t ap_ip)
{
    uint8_t host = ap_ip >> 24;

    config->lease_time = 120;
    if (host >= 128) {
        config->start = AT_WIFI_DHCP_START_MIN;
        config->end = 100;
    } else {
        config->start = host == 0 ? AT_WIFI_DHCP_START_MIN : host + 1;
        config->end = host + 100;
    }
}

int at_wifi_config_init(void)
{
    at_wifi_config = (wifi_config *)at_malloc(sizeof(wifi_config));
    if (at_wifi_config == NULL) {
        printf("[WIFI_CONFIG] Error: memory allocation failed\r\n");
        return -1;
    }

    memset(at_wifi_config, 0, sizeof(wifi_config));
    at_wifi_config->dhcp_state.bit.sta_dhcp = 1;
    at_wifi_config->dhcp_state.bit.ap_dhcp = 1;

    at_wifi_config->scan_option.max_count = WIFI_MGMR_SCAN_ITEMS_MAX;
    at_wifi_config->scan_option.rssi_filter = AT_WIFI_SCAN_RSSI_MIN;
    at_wifi_config->scan_option.print_mask = AT_WIFI_SCAN_PRINT_MASK_MAX;
    at_wifi_config->scan_option.authmode_mask = AT_WIFI_SCAN_AUTH_MASK_MAX;

    at_wifi_config->netmode = 1;
    at_wifi_config->wevt_enable = 1;
    at_wifi_mgmr_ap_mac_get(at_wifi_config->ap_mac.addr);
    at_wifi_mgmr_sta_mac_get(at_wifi_config->sta_mac.addr);
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AP_MAC, &at_wifi_config->ap_mac.addr, sizeof(wifi_mac_addr))) {
        at_wifi_mgmr_ap_mac_get(at_wifi_config->ap_mac.addr);
    } else {
        at_wifi_mgmr_ap_mac_set(at_wifi_config->ap_mac.addr);
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_STA_MAC, &at_wifi_config->sta_mac.addr, sizeof(wifi_mac_addr))) {
        at_wifi_mgmr_sta_mac_get(at_wifi_config->sta_mac.addr);
    } else {
        //TODO: AP/STA MAC neet to be different?
        at_wifi_mgmr_sta_mac_set(at_wifi_config->sta_mac.addr);
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_MODE, &at_wifi_config->wifi_mode, sizeof(wifi_work_mode))) {
        at_wifi_config->wifi_mode = WIFI_DISABLE;
    }
#endif
    at_wifi_config->switch_mode_auto_conn = WIFI_AUTOCONN_ENABLE;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    at_config_read(AT_CONFIG_KEY_WIFI_AP_BANDWIDTH, at_wifi_config->ap_bandwidth,
                   sizeof(at_wifi_config->ap_bandwidth));
#endif
    for (int band = AT_WIFI_BAND_2G4; band <= AT_WIFI_BAND_5G; band++) {
        int bandwidth_max = at_wifi_mgmr_ap_bandwidth_max(band);
        if (at_wifi_config->ap_bandwidth[band] == 0 ||
            at_wifi_config->ap_bandwidth[band] > bandwidth_max) {
            at_wifi_config->ap_bandwidth[band] = bandwidth_max;
        }
    }

    at_utils_crypto_aes_key_init();

    at_wifi_init_credential_cache();

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (!at_config_read(AT_CONFIG_KEY_WIFI_STA_INFO, &at_wifi_config->sta_info, sizeof(wifi_sta_info))) {
#endif
        memset(&at_wifi_config->sta_info, 0, sizeof(wifi_sta_info));
        at_wifi_config->sta_info.jap_timeout = 15;
        at_wifi_config->sta_info.pmf = 1;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }

    if (!at_config_read(AT_CONFIG_KEY_WIFI_STA_ENTERPRISE, &at_wifi_config->sta_enterprise,
                        sizeof(at_wifi_config->sta_enterprise))) {
        memset(&at_wifi_config->sta_enterprise, 0, sizeof(at_wifi_config->sta_enterprise));
    }

    if (at_wifi_config->sta_info.psk[0] &&
        memcmp(at_wifi_config->sta_info.iv, (const uint8_t[16]){0}, sizeof(at_wifi_config->sta_info.iv)) == 0
        && find_credential_slot(at_wifi_config->sta_info.ssid, NULL)==-1) {
        int slot = save_credential_to_cache(at_wifi_config->sta_info.ssid, at_wifi_config->sta_info.psk);
        if (slot >= 0) {
            memcpy(at_wifi_config->sta_info.pwd_encrypted,
                   at_wifi_config->credential_cache[slot].pwd_encrypted,
                   sizeof(at_wifi_config->sta_info.pwd_encrypted));
            memcpy(at_wifi_config->sta_info.iv,
                   at_wifi_config->credential_cache[slot].iv,
                   sizeof(at_wifi_config->sta_info.iv));
            at_config_write(AT_CONFIG_KEY_WIFI_STA_INFO, &at_wifi_config->sta_info, sizeof(wifi_sta_info));
        }
    }

    if (!at_config_read(AT_CONFIG_KEY_WIFI_RECONN_CFG, &at_wifi_config->reconn_cfg, sizeof(wifi_sta_reconnect))) {
#endif
        at_wifi_config->reconn_cfg.interval_second = 0;
        at_wifi_config->reconn_cfg.repeat_count = 0;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
#endif
    at_wifi_config->wevt_enable = 1;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AP_INFO, &at_wifi_config->ap_info, sizeof(wifi_ap_info))) {
#endif
        snprintf(at_wifi_config->ap_info.ssid, sizeof(at_wifi_config->ap_info.ssid), "AP_%02X%02X%02X", at_wifi_config->ap_mac.addr[3], at_wifi_config->ap_mac.addr[4], at_wifi_config->ap_mac.addr[5]);
        strlcpy(at_wifi_config->ap_info.pwd, "", sizeof(at_wifi_config->ap_info.pwd));
        at_wifi_config->ap_info.channel = 1;
        at_wifi_config->ap_info.ecn = AT_WIFI_ENC_OPEN;
        at_wifi_config->ap_info.max_conn = AT_WIFI_MAX_STA_NUM;
        at_wifi_config->ap_info.ssid_hidden = 0;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_AP_KV_ECN_WPA3) {
        at_wifi_config->ap_info.ecn = AT_WIFI_ENC_WPA3_PSK;
    } else if (at_wifi_config->ap_info.ecn == AT_WIFI_AP_KV_ECN_WPA_WPA2) {
        at_wifi_config->ap_info.ecn = AT_WIFI_ENC_WPA_WPA2_PSK;
    }
    if (at_wifi_config->ap_info.max_conn > AT_WIFI_MAX_STA_NUM) {
        at_wifi_config->ap_info.max_conn = AT_WIFI_MAX_STA_NUM;
    }
#if !(AT_WIFI_AP_AUTHMODE_MASK & (1U << AT_WIFI_ENC_WPA_PSK))
    if (at_wifi_config->ap_info.ecn != AT_WIFI_ENC_OPEN) {
        at_wifi_config->ap_info.ecn = AT_WIFI_ENC_WPA2_PSK;
    }
#endif
#ifdef CONFIG_WL80211
    at_wifi_config->ap_info.ssid_hidden = 0;
#endif

    memset(&at_wifi_config->ap_credential_cache, 0, sizeof(wifi_secure_credential_t));
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AP_SEC_CRED, &at_wifi_config->ap_credential_cache, sizeof(wifi_secure_credential_t))
        && strlen(at_wifi_config->ap_info.ssid) > 0 && strlen(at_wifi_config->ap_info.pwd) > 0) {
        at_utils_crypto_get_random_iv(at_wifi_config->ap_credential_cache.iv);
        at_utils_crypto_aes_cbc_encrypt(at_wifi_config->ap_credential_cache.iv,
                                        64,
                                        (const uint8_t *)at_wifi_config->ap_info.pwd,
                                        at_wifi_config->ap_credential_cache.pwd_encrypted);
        memcpy(at_wifi_config->ap_info.pwd_encrypted,
               at_wifi_config->ap_credential_cache.pwd_encrypted,
               sizeof(at_wifi_config->ap_info.pwd_encrypted));
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_INFO);
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_SEC_CRED);
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_DHCP_STATE, &at_wifi_config->dhcp_state, sizeof(wifi_dhcp_state))) {
#endif
        at_wifi_config->dhcp_state.bit.sta_dhcp = 1;
        at_wifi_config->dhcp_state.bit.ap_dhcp = 1;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AUTO_CONN, &at_wifi_config->auto_conn, sizeof(wifi_auto_conn))) {
#endif
        at_wifi_config->auto_conn = WIFI_AUTOCONN_ENABLE;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AP_PROTO, &at_wifi_config->ap_proto, sizeof(wifi_proto))) {
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_STA_PROTO, &at_wifi_config->sta_proto, sizeof(wifi_proto))) {
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_AP_IP, &at_wifi_config->ap_ip, sizeof(wifi_ip))) {
#endif
        at_wifi_config->ap_ip.ip = IP_SET_ADDR(192, 168, 4 , 1);
        at_wifi_config->ap_ip.gateway = IP_SET_ADDR(192, 168, 4 , 1);
        at_wifi_config->ap_ip.netmask = IP_SET_ADDR(255, 255, 255, 0);
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_DHCP_SERVER, &at_wifi_config->dhcp_server, sizeof(wifi_dhcp_server)) ||
        at_wifi_config->dhcp_server.end <= AT_WIFI_DHCP_START_MIN) {
#endif
        at_wifi_dhcp_server_default(&at_wifi_config->dhcp_server, at_wifi_config->ap_ip.ip);
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    } else if (at_wifi_config->dhcp_server.start < AT_WIFI_DHCP_START_MIN) {
        at_wifi_config->dhcp_server.start = AT_WIFI_DHCP_START_MIN;
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_STA_IP, &at_wifi_config->sta_ip, sizeof(wifi_ip))) {
#endif
        at_wifi_config->sta_ip.ip = IP_SET_ADDR(0, 0, 0, 0);
        at_wifi_config->sta_ip.gateway = IP_SET_ADDR(0, 0, 0, 0);
        at_wifi_config->sta_ip.netmask = IP_SET_ADDR(0, 0, 0, 0);
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_HOSTNAME, at_wifi_config->hostname, sizeof(at_wifi_config->hostname))) {
#endif
        strlcpy(at_wifi_config->hostname, "Wlan", sizeof(at_wifi_config->hostname));
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_ANTDIV, &at_wifi_config->ant_div, sizeof(at_wifi_config->ant_div))) {
#endif
        at_wifi_config->ant_div.static_ant_div_enable = 0;
        at_wifi_config->ant_div.dynamic_ant_div_enable = 0;
        at_wifi_config->ant_div.ant_div_pin = 0;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
    if (!at_config_read(AT_CONFIG_KEY_WIFI_NETMODE, &at_wifi_config->netmode, sizeof(at_wifi_config->netmode))) {
#endif
        at_wifi_config->netmode = at_port_netmode_get();
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    }
#endif
    uint16_t config[3] = {300, 6, at_wifi_config->sta_info.listen_interval};
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    at_config_read(AT_CONFIG_KEY_WIFI_CONFIG, config, sizeof(config));
#endif
#if AT_WIFI_AP_INACTIVE_TIME_MAX
    at_wifi_config->ap_inactive_time = 300;
    if (config[0] >= 10 && config[0] <= AT_WIFI_AP_INACTIVE_TIME_MAX) {
        at_wifi_config->ap_inactive_time = config[0];
    }
#endif
    at_wifi_config->sta_inactive_time = 6;
    if (config[1] >= 3 && config[1] <= 600) {
        at_wifi_config->sta_inactive_time = config[1];
    }
    at_wifi_config->sta_info.listen_interval = 3;
    if (config[2] >= 1 && config[2] <= AT_WIFI_STA_LISTEN_INTERVAL_MAX) {
        at_wifi_config->sta_info.listen_interval = config[2];
    }

    wifi_country_code *country = &at_wifi_config->wifi_country;
    uint8_t type;
    void *data;

    country->country_policy = AT_WIFI_COUNTRY_POLICY_AUTO;
    country->start_channel = 1;
    country->channel_num = 11;

    if (at_kv_get("factory_param", "country_code", &type, &data) == 2 && type == AT_KV_STRING) {
        memcpy(country->country_code, data, 2);
    }
    free(data);

    if (country->country_code[0] && country->country_code[1]) {
        int64_t start_channel, channel_num;

        if (at_kv_get_number("factory_param", "start_channel", AT_KV_U8, &start_channel) != 0 ||
            at_kv_get_number("factory_param", "channel_num", AT_KV_U8, &channel_num) != 0 || start_channel < 1 ||
            start_channel > 14 || channel_num < 1 || channel_num > 15 - start_channel) {
            start_channel = 0;
            channel_num = 0;
        }
        if (at_wifi_mgmr_check_country_code(country->country_code, start_channel, channel_num) == 0) {
            country->country_policy = AT_WIFI_COUNTRY_POLICY_MANUAL;
            if (channel_num != 0) {
                country->start_channel = start_channel;
                country->channel_num = channel_num;
            }
        }
    }
    if (country->country_policy == AT_WIFI_COUNTRY_POLICY_AUTO) {
        strlcpy(country->country_code, "WW", sizeof(country->country_code));
    }

    if (at_wifi_mgmr_set_country_code(country->country_code) != 0) {
        AT_CMD_PRINTF("Failed to set default Wi-Fi country\r\n");
        return -1;
    }
    at_wifi_mgmr_ieee80211d_enable(country->country_policy == AT_WIFI_COUNTRY_POLICY_AUTO);
    return 0;
}

int at_wifi_config_save(const char *key)
{
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (!key || !at_wifi_config) {
        printf("[WIFI_CONFIG] Error: null key or config\r\n");
        return -1;
    }

    if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_MAC) == 0)
        return at_config_write(key, &at_wifi_config->ap_mac.addr, sizeof(wifi_mac_addr));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_STA_MAC) == 0)
        return at_config_write(key, &at_wifi_config->sta_mac.addr, sizeof(wifi_mac_addr));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_MODE) == 0)
        return at_config_write(key, &at_wifi_config->wifi_mode, sizeof(wifi_work_mode));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_STA_INFO) == 0)
        return at_config_write(key, &at_wifi_config->sta_info, sizeof(wifi_sta_info));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_RECONN_CFG) == 0)
        return at_config_write(key, &at_wifi_config->reconn_cfg, sizeof(wifi_sta_reconnect));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_INFO) == 0) {
        wifi_ap_info ap_info = at_wifi_config->ap_info;

        if (ap_info.ecn == AT_WIFI_ENC_WPA3_PSK) {
            ap_info.ecn = AT_WIFI_AP_KV_ECN_WPA3;
        } else if (ap_info.ecn == AT_WIFI_ENC_WPA_WPA2_PSK) {
            ap_info.ecn = AT_WIFI_AP_KV_ECN_WPA_WPA2;
        }
        return at_config_write(key, &ap_info, sizeof(ap_info));
    } else if (strcmp(key, AT_CONFIG_KEY_WIFI_DHCP_STATE) == 0)
        return at_config_write(key, &at_wifi_config->dhcp_state, sizeof(wifi_dhcp_state));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_DHCP_SERVER) == 0)
        return at_config_write(key, &at_wifi_config->dhcp_server, sizeof(wifi_dhcp_server));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_AUTO_CONN) == 0)
        return at_config_write(key, &at_wifi_config->auto_conn, sizeof(wifi_auto_conn));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_PROTO) == 0)
        return at_config_write(key, &at_wifi_config->ap_proto, sizeof(wifi_proto));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_STA_PROTO) == 0)
        return at_config_write(key, &at_wifi_config->sta_proto, sizeof(wifi_proto));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_BANDWIDTH) == 0)
        return at_config_write(key, at_wifi_config->ap_bandwidth, sizeof(at_wifi_config->ap_bandwidth));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_CONFIG) == 0) {
        uint16_t config[3] = {at_wifi_config->ap_inactive_time, at_wifi_config->sta_inactive_time,
                              at_wifi_config->sta_info.listen_interval};
        return at_config_write(key, config, sizeof(config));
    } else if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_IP) == 0)
        return at_config_write(key, &at_wifi_config->ap_ip, sizeof(wifi_ip));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_STA_IP) == 0)
        return at_config_write(key, &at_wifi_config->sta_ip, sizeof(wifi_ip));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_HOSTNAME) == 0)
        return at_config_write(key, at_wifi_config->hostname, sizeof(at_wifi_config->hostname));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_ANTDIV) == 0)
        return at_config_write(key, &at_wifi_config->ant_div, sizeof(at_wifi_config->ant_div));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_NETMODE) == 0)
        return at_config_write(key, &at_wifi_config->netmode, sizeof(at_wifi_config->netmode));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_SEC_CRED) == 0)
        return at_config_write(key, at_wifi_config->credential_cache, sizeof(at_wifi_config->credential_cache));
    else if (strcmp(key, AT_CONFIG_KEY_WIFI_AP_SEC_CRED) == 0)
        return at_config_write(key, &at_wifi_config->ap_credential_cache, sizeof(wifi_secure_credential_t));
#endif

    return -1;
}

int at_wifi_config_default(void)
{
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_MAC);
    at_config_delete(AT_CONFIG_KEY_WIFI_STA_MAC);
    at_config_delete(AT_CONFIG_KEY_WIFI_MODE);
    at_config_delete(AT_CONFIG_KEY_WIFI_STA_INFO);
    at_config_delete(AT_CONFIG_KEY_WIFI_STA_ENTERPRISE);
    at_config_delete(AT_CONFIG_KEY_WIFI_RECONN_CFG);
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_INFO);
    at_config_delete(AT_CONFIG_KEY_WIFI_DHCP_STATE);
    at_config_delete(AT_CONFIG_KEY_WIFI_DHCP_SERVER);
    at_config_delete(AT_CONFIG_KEY_WIFI_AUTO_CONN);
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_PROTO);
    at_config_delete(AT_CONFIG_KEY_WIFI_STA_PROTO);
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_BANDWIDTH);
    at_config_delete(AT_CONFIG_KEY_WIFI_CONFIG);
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_IP);
    at_config_delete(AT_CONFIG_KEY_WIFI_STA_IP);
    at_config_delete(AT_CONFIG_KEY_WIFI_COUNTRY_CODE);
    at_config_delete(AT_CONFIG_KEY_WIFI_HOSTNAME);
    at_config_delete(AT_CONFIG_KEY_WIFI_LAPOPT);
    at_config_delete(AT_CONFIG_KEY_WIFI_ANTDIV);
    at_config_delete(AT_CONFIG_KEY_WIFI_NETMODE);
    at_config_delete(AT_CONFIG_KEY_WIFI_SEC_CRED);
    at_config_delete(AT_CONFIG_KEY_WIFI_AP_SEC_CRED);
#endif

    return 0;
}

void at_wifi_init_credential_cache(void)
{
    memset(at_wifi_config->credential_cache, 0, sizeof(at_wifi_config->credential_cache));

    at_config_read(AT_CONFIG_KEY_WIFI_SEC_CRED, at_wifi_config->credential_cache,
                   sizeof(at_wifi_config->credential_cache));
}

int find_credential_slot(const char *ssid, int *free_index)
{
    if (free_index) {
        *free_index = -1;
    }

    for (int i = 0; i < MAX_SECURE_CRED_COUNT; i++) {
        if (at_wifi_config->credential_cache[i].ssid[0] == 0 && free_index && *free_index == -1) {
            *free_index = i;
        } else if (strcmp(at_wifi_config->credential_cache[i].ssid, ssid) == 0) {
            return i;
        }
    }

    return -1;
}

int credential_update(int save_profile)
{
    int slot, free_slot;
    slot = find_credential_slot(at_wifi_config->sta_info.ssid, &free_slot);

    if (slot == -1) {
        slot = free_slot;
    }

    if (slot == -1) {
        return -1;
    }

    strlcpy(at_wifi_config->credential_cache[slot].ssid,
            at_wifi_config->sta_info.ssid,
            sizeof(at_wifi_config->credential_cache[slot].ssid));

    memcpy(at_wifi_config->credential_cache[slot].pwd_encrypted,
           at_wifi_config->sta_info.pwd_encrypted,
           sizeof(at_wifi_config->credential_cache[slot].pwd_encrypted));

    memcpy(at_wifi_config->credential_cache[slot].iv,
           at_wifi_config->sta_info.iv,
           sizeof(at_wifi_config->credential_cache[slot].iv));

    if (at->store) {
        if (save_profile) {
            at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_INFO);
        }
        at_config_write(AT_CONFIG_KEY_WIFI_SEC_CRED, at_wifi_config->credential_cache,
                        sizeof(at_wifi_config->credential_cache));
    }
    return 0;
}

int save_credential_to_cache(const char *ssid, const char *password)
{
    int slot, free_slot;
    char pwd[65] = {0};

    slot = find_credential_slot(ssid, &free_slot);
    if (slot == -1) {
        slot = free_slot;
    }
    if (slot == -1) {
        return -1;
    }

    memset(&at_wifi_config->credential_cache[slot], 0, sizeof(wifi_secure_credential_t));
    strlcpy(at_wifi_config->credential_cache[slot].ssid, ssid, sizeof(at_wifi_config->credential_cache[slot].ssid));

    strlcpy(pwd, password, sizeof(pwd));

    at_utils_crypto_get_random_iv(at_wifi_config->credential_cache[slot].iv);
    at_utils_crypto_aes_cbc_encrypt(at_wifi_config->credential_cache[slot].iv,
                                    64,
                                    (const uint8_t *)pwd,
                                    at_wifi_config->credential_cache[slot].pwd_encrypted);

    memset(pwd, 0, sizeof(pwd));

    if (at->store) {
        at_config_write(AT_CONFIG_KEY_WIFI_SEC_CRED, at_wifi_config->credential_cache,
                        sizeof(at_wifi_config->credential_cache));
    }
    return slot;
}

int clear_cached_credential(const char *ssid)
{
    int slot;

    slot = find_credential_slot(ssid, NULL);
    if (slot == -1) {
        return -1;
    }

    memset(&at_wifi_config->credential_cache[slot], 0, sizeof(wifi_secure_credential_t));
    at_config_write(AT_CONFIG_KEY_WIFI_SEC_CRED, at_wifi_config->credential_cache,
                    sizeof(at_wifi_config->credential_cache));

    return 0;
}

int delete_credential_from_cache(const char *ssid)
{
    int ret;

    ret = clear_cached_credential(ssid);
    if (ret == -1) {
        return -1;
    }

    if (strcmp(at_wifi_config->sta_info.ssid, ssid) == 0) {
        uint8_t listen_interval = at_wifi_config->sta_info.listen_interval;
        memset(&at_wifi_config->sta_info, 0, sizeof(wifi_sta_info));
        at_wifi_config->sta_info.listen_interval = listen_interval;
        at_config_write(AT_CONFIG_KEY_WIFI_STA_INFO, &at_wifi_config->sta_info, sizeof(wifi_sta_info));
    }

    return 0;
}
