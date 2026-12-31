/**
  ******************************************************************************
  * @file    at_wifi_fhost.c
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
#include <queue.h>
#include <timers.h>
#include "wifi_mgmr.h"
#include "wifi_mgmr_ext.h"
#include "async_event.h"
#include "at_base_config.h"
#include "at_wifi_main.h"
#include "at_wifi_config.h"
#include "at_wifi_mgmr.h"
#include "mac_frame.h"
#include "net_al.h"
#include "net_al_ext.h"
#include "wifi_country_config.h"
#include "utils/build_config.h"
#include "utils/common.h"
#include "common/ieee802_11_common.h"
#include "common/wpa_common.h"
#include "rsn_supp/wpa.h"
#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
#include "antenna_al.h"
#endif
#include "at_main.h"
#ifdef CONFIG_LPAPP
#include "at_core.h"
#include "wifi_mgmr_coex.h"

int at_wifi_mgmr_sta_twt_status_get(at_wifi_twt_flow_t flows[AT_WIFI_TWT_MAX_FLOWS])
{
    struct twt_status_info status[AT_WIFI_TWT_MAX_FLOWS];
    uint8_t count = 0;

    if (wifi_mgmr_sta_twt_statusget(status, &count) != 0) {
        /* Keep reporting an unavailable session as inactive. */
        return 0;
    }

    int num_flows = count < AT_WIFI_TWT_MAX_FLOWS ? count : AT_WIFI_TWT_MAX_FLOWS;
    for (int i = 0; i < num_flows; i++) {
        flows[i] = (at_wifi_twt_flow_t){
            .flow_id = status[i].flow_id,
            .flow_type = status[i].flow_type,
            .wake_int_exp = status[i].wake_int_exp,
            .min_twt_wake_dur = status[i].min_twt_wake_dur,
            .wake_int_mantissa = status[i].wake_int_mantissa,
        };
    }
    return num_flows;
}

int at_wifi_mgmr_sta_twt_teardown(uint8_t neg_type, bool all_twt, uint8_t flow_id)
{
    twt_teardown_params_struct_t params = {
        .neg_type = neg_type,
        .all_twt = all_twt,
        .id = flow_id,
    };

    return wifi_mgmr_sta_twt_teardown(&params);
}

static int at_coex_result(int result)
{
    switch (result) {
        case WIFI_MGMR_COEX_OK:
            return AT_RESULT_CODE_OK;
        case WIFI_MGMR_COEX_ERR_INVALID_ARGUMENT:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        case WIFI_MGMR_COEX_ERR_NOT_SUPPORTED:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
        case WIFI_MGMR_COEX_ERR_NOT_READY:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
        case WIFI_MGMR_COEX_ERR_BUSY:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        default:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
}

int at_wifi_mgmr_coex_duty_set(uint8_t active_ms)
{
    return at_coex_result(wifi_mgmr_coex_duty_set(active_ms));
}

int at_wifi_mgmr_coex_status_get(at_wifi_coex_status_t *status)
{
    struct wifi_mgmr_coex_status wifi_status;
    int ret = wifi_mgmr_coex_status_get(&wifi_status);

    if (ret != WIFI_MGMR_COEX_OK) {
        return at_coex_result(ret);
    }

    *status = (at_wifi_coex_status_t){
        .hardware_configured = wifi_status.hardware_configured,
        .active = wifi_status.active,
        .ps_pta_running = wifi_status.ps_pta_running,
        .effective_runtime = wifi_status.effective_runtime,
        .band = wifi_status.band,
        .duty_active_ms = wifi_status.duty_active_ms,
    };
    return AT_RESULT_CODE_OK;
}

int at_wifi_mgmr_coex_ps_set(bool enable)
{
    return at_coex_result(enable ? wifi_mgmr_coex_start() : wifi_mgmr_coex_stop());
}
#endif

/* External function declarations */
extern int at_module_init(void);
extern int at_wifi_main_init(void);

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
        return wifi_mgmr_sta_ps_enter();
    default:
        return -1;
    }
}

int wifi_mgmr_sta_mac_set(uint8_t mac[6])
{
    if (!mac) {
        return -1;
    }
    memcpy(wifiMgmr.wlan_sta.mac, mac, 6);

    return 0;
}

int wifi_mgmr_ap_mac_set(uint8_t mac[6])
{
    if (!mac) {
        return -1;
    }
    memcpy(wifiMgmr.wlan_ap.mac, mac, 6);
    return 0;
}

static void wifi_background_init(uint8_t *ap_mac, uint8_t *sta_mac)
{
    uint8_t mac[6];

    /* init ap mac address */
    wifi_mgmr_ap_mac_get(mac);
    if (memcmp(mac, ap_mac, 6)) {
        wifi_mgmr_ap_mac_set(ap_mac);
    }

    /* init sta mac address */
    wifi_mgmr_sta_mac_get(mac);
    if (memcmp(mac, sta_mac, 6)) {
        wifi_mgmr_sta_mac_set(sta_mac);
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
    } else if (code == CODE_WIFI_ON_GOT_IP6) {
        return AT_WIFI_EVENT_GOTIP6_GL;
#if defined(CONFIG_ATMODULE_BLUFI) && defined(CODE_WIFI_ON_PARAMS_ERROR)
    } else if (code == CODE_WIFI_ON_PARAMS_ERROR) {
        return AT_WIFI_EVENT_CONNECT_FAILED;
#endif
    } else if (code == CODE_WIFI_ON_DISCONNECT) {
        return AT_WIFI_EVENT_DISCONNECTED;
    } else if (code == CODE_WIFI_ON_SCAN_DONE) {
        return AT_WIFI_EVENT_SCAN_DONE;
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

static void _wifi_fhost_event_cb(void *private_data, uint32_t code)
{
    /* Wi-Fi firmware/manager startup is owned by the SDK; the AT module only
     * consumes runtime events and must not start the Wi-Fi stack itself. */
    if (code == CODE_WIFI_ON_INIT_DONE) {
        return;
    }
    if (code == CODE_WIFI_ON_DISCONNECT) {
        at_wifi_mgmr_set_country_code(at_wifi_config->wifi_country.country_code);
    }

    at_wifi_event_notify(private_data, at_wifi_event_code_get(code));
}

struct netif *at_wifi_netif_get(uint8_t vif_idx)
{
    return wifi_mgmr_netif_get(vif_idx);
}


int wifi_mgmr_sta_scanlist_free(void)
{
    return 0;
}

static void wifi_event_start(uint32_t code)
{
    BaseType_t xReturn;

    xReturn = xTimerPendFunctionCall(_wifi_fhost_event_cb, NULL, code, 0);
    configASSERT(xReturn == pdPASS);
}

static void wifi_event_handler(async_input_event_t event, void *private_data)
{
    wifi_event_start(event->code);
}

int at_wifi_start(void)
{
    if (async_register_event_filter(EV_WIFI, wifi_event_handler, NULL) != 0) {
        abort();
    }

    /* The caller starts the AT module only after the SDK reports the Wi-Fi
     * manager ready (CODE_WIFI_ON_MGMR_DONE), so AT applies its own
     * configuration through the public runtime APIs here. */
    wifi_background_init(at_wifi_config->ap_mac.addr, at_wifi_config->sta_mac.addr);
    if (at_wifi_mgmr_set_country_code(at_wifi_config->wifi_country.country_code) != 0) {
        abort();
    }

    return at_wifi_main_init();
}

void at_wifi_mgmr_ap_config_prepare(wifi_ap_info *info)
{
    (void)info;
}

uint16_t at_wifi_mgmr_ap_inactive_time_max(void)
{
#ifdef CONFIG_ATMODULE_WIFI_AP
    return 3600;
#else
    return 0;
#endif
}

int at_wifi_mgmr_ap_bandwidth_max(uint8_t band)
{
    int max_mhz;
    switch (band) {
    case AT_WIFI_BAND_2G4:
        max_mhz = wifi_mgmr_bandwidth_max_get(WIFI_MGMR_BAND_2G4);
        break;
    case AT_WIFI_BAND_5G:
        max_mhz = wifi_mgmr_bandwidth_max_get(WIFI_MGMR_BAND_5G);
        break;
    default:
        return 0;
    }
    if (!max_mhz)
        return 0;
    return max_mhz >= 40 ? AT_WIFI_BW_40 : AT_WIFI_BW_20;
}

int at_wifi_mgmr_ap_mac_get(uint8_t mac[6])
{
    return wifi_mgmr_ap_mac_get(mac);
}

int at_wifi_mgmr_ap_mac_set(uint8_t mac[6])
{
    return wifi_mgmr_ap_mac_set(mac);
}

int at_wifi_mgmr_sta_mac_set(uint8_t mac[6])
{
    return wifi_mgmr_sta_mac_set(mac);
}

int at_wifi_mgmr_check_country_code(const char *code, uint8_t start_channel, uint8_t channel_count)
{
    if (wifi_mgmr_check_country_code(code) != 0) {
        return wifi_country_add_custom(code, channel_count, start_channel, NULL, 0);
    }
    return 0;
}

int at_wifi_mgmr_set_country(const char *code, uint8_t start_channel, uint8_t channel_count)
{
    int ret = at_wifi_mgmr_check_country_code(code, start_channel, channel_count);

    if (ret != 0) {
        return ret;
    }
    return at_wifi_mgmr_set_country_code(code);
}

void at_wifi_mgmr_ieee80211d_enable(bool enable)
{
    wifi_mgmr_ieee80211d_enable(enable);
}

int at_wifi_mgmr_state_get(void)
{
    int state = wifi_mgmr_sta_state_get_ext();

    switch (state) {
    case WIFI_MGMR_STA_CONNECTED:
    case WIFI_MGMR_STA_CONNECTED_SCANNING:
        return AT_WIFI_STATE_STA_CONNECTED;
    case WIFI_MGMR_STA_DISCONNECTED:
        return AT_WIFI_STATE_STA_DISCONNECTED;
    default:
        return -1;
    }
}

#ifdef CONFIG_ATMODULE_WIFI_STA
bool at_wifi_mgmr_sta_authmode_supported(uint8_t authmode)
{
    return authmode == AT_WIFI_AUTH_AUTO || authmode == AT_WIFI_AUTH_WPA_PSK || authmode == AT_WIFI_AUTH_WPA2_PSK ||
           authmode == AT_WIFI_AUTH_WPA3_PSK;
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

    const char *akm = "";

    switch (info->authmode) {
        case AT_WIFI_AUTH_AUTO:
            break;
        case AT_WIFI_AUTH_LEGACY_WEP:
            akm = "WEP";
            break;
        case AT_WIFI_AUTH_WPA_PSK:
            akm = "WPA,WPA2,WPA3";
            break;
        case AT_WIFI_AUTH_WPA2_PSK:
            akm = "WPA2,WPA3";
            break;
        case AT_WIFI_AUTH_WPA3_PSK:
            akm = "WPA3";
            break;
        default:
            return -1;
    }
    config.ssid_len = strlen(info->ssid);
    config.key_len = strlen(key);
    memcpy(config.ssid, info->ssid, config.ssid_len);
    memcpy(config.key, key, config.key_len);
    config.akm_len = strlcpy(config.akm_str, akm, sizeof(config.akm_str));
    config.timeout_ms = timeout_ms;
    config.scan_mode = !info->scan_mode; /* FHOST uses 1 for fast scan. */
#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
    if (antenna_hal_is_static_div_enabled()) {
        return wifi_sta_antenna_connect(info->ssid, key, config.bssid_str[0] ? config.bssid_str : NULL,
                                        config.akm_len ? config.akm_str : NULL, info->pmf, info->freq, info->freq,
                                        config.use_dhcp);
    }
#endif
    return wifi_mgmr_sta_connect(&config);
}

int at_wifi_mgmr_sta_ip_set(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns)
{
    int ret = wifi_mgmr_sta_ip_set(ip, mask, gw, dns);

    if (ret == 0) {
        wifiMgmr.sta_connect_param.use_dhcp = 0;
    }
    return ret;
}

int at_wifi_mgmr_sta_dhcp_set(uint8_t enable)
{
    if (enable) {
        if (at_wifi_mgmr_sta_state_get() && wifi_sta_dhcp_client_start(0) != 0) {
            return -1;
        }
    } else {
        struct net_al_ext_ip_addr_cfg config = { 0 };

        config.mode = IP_ADDR_NONE;
        if (net_al_ext_set_vif_ip(MGMR_VIF_STA, &config) != 0) {
            return -1;
        }
    }
    wifiMgmr.sta_connect_param.use_dhcp = enable;
    return 0;
}

struct at_wifi_scan_security {
    uint8_t bssid[6];
    uint8_t ecn;
    uint8_t pairwise_cipher;
    uint8_t group_cipher;
};

static struct at_wifi_scan_security g_scan_security[AT_WIFI_MGMR_SCAN_ITEMS_MAX];
static size_t g_scan_security_count;
static StaticQueue_t g_scan_security_queue_storage;
static uint8_t g_scan_security_queue_data[sizeof(g_scan_security)];
static QueueHandle_t g_scan_security_queue;

static uint8_t at_scan_wpa_cipher(int cipher)
{
    switch (cipher) {
        case WPA_CIPHER_NONE:
            return 0;
        case WPA_CIPHER_WEP40:
            return 1;
        case WPA_CIPHER_WEP104:
            return 2;
        case WPA_CIPHER_TKIP:
            return 3;
        case WPA_CIPHER_CCMP:
            return 4;
        case WPA_CIPHER_TKIP | WPA_CIPHER_CCMP:
            return 5;
        case WPA_CIPHER_AES_128_CMAC:
            return 6;
        case WPA_CIPHER_SMS4:
            return 7;
        case WPA_CIPHER_GCMP:
            return 8;
        case WPA_CIPHER_GCMP_256:
            return 9;
        case WPA_CIPHER_BIP_GMAC_128:
            return 10;
        case WPA_CIPHER_BIP_GMAC_256:
            return 11;
        default:
            return AT_WIFI_SCAN_CIPHER_UNKNOWN;
    }
}

static uint8_t at_scan_wpa_ecn(const struct wpa_ie_data *ie, bool wpa_psk)
{
    int akm = ie->key_mgmt;

    if (akm & WPA_KEY_MGMT_OWE) {
        return 9;
    }
    if (akm & WPA_KEY_MGMT_DPP) {
        return 13;
    }
    if (akm & WPA_KEY_MGMT_IEEE8021X_SUITE_B_192) {
        return 10;
    }
    if (wpa_key_mgmt_sae(akm)) {
        return wpa_key_mgmt_wpa_psk_no_sae(akm) ? 7 : 6;
    }
    if (wpa_key_mgmt_wpa_psk_no_sae(akm)) {
        if (ie->proto == WPA_PROTO_WPA) {
            return 2;
        }
        return wpa_psk ? 4 : 3;
    }
    if (wpa_key_mgmt_wpa_ieee8021x(akm)) {
        if (ie->proto == WPA_PROTO_RSN && (akm & WPA_KEY_MGMT_IEEE8021X_SHA256) &&
            (ie->capabilities & WPA_CAPABILITY_MFPC)) {
            if (ie->capabilities & WPA_CAPABILITY_MFPR) {
                return 14;
            }
            if (akm & WPA_KEY_MGMT_IEEE8021X) {
                return 15;
            }
        }
        return 5;
    }
    return AT_WIFI_SCAN_ECN_UNKNOWN;
}

static int at_scan_rsn_extra_akm(const uint8_t *rsn)
{
    size_t end = rsn[1] + 2;
    size_t offset = sizeof(struct rsn_ie_hdr) + RSN_SELECTOR_LEN;

    if (end < offset + 2) {
        return 0;
    }
    offset += 2 + WPA_GET_LE16(rsn + offset) * RSN_SELECTOR_LEN;
    if (end < offset + 2) {
        return 0;
    }
    uint16_t count = WPA_GET_LE16(rsn + offset);
    offset += 2;
    int akm = 0;

    /* The supplicant may compile out OWE and DPP even when APs advertise them. */
    for (uint16_t i = 0; i < count && offset + RSN_SELECTOR_LEN <= end; i++, offset += RSN_SELECTOR_LEN) {
        uint32_t selector = RSN_SELECTOR_GET(rsn + offset);
        if (selector == RSN_AUTH_KEY_MGMT_OWE) {
            akm |= WPA_KEY_MGMT_OWE;
        } else if (selector == RSN_AUTH_KEY_MGMT_DPP) {
            akm |= WPA_KEY_MGMT_DPP;
        }
    }
    return akm;
}

static bool at_scan_wapi_security(const uint8_t *ie, struct at_wifi_scan_security *security)
{
    size_t length = ie[1] + 2;
    size_t offset = MAC_WAPI_AKM_SUITE_LIST_OFT;

    if (length < offset || WPA_GET_LE16(ie + 2) != 1) {
        return false;
    }
    uint16_t akm_count = WPA_GET_LE16(ie + MAC_WAPI_AKM_SUITE_CNT_OFT);
    size_t pairwise_count_offset = offset + akm_count * RSN_SELECTOR_LEN;
    if (length < pairwise_count_offset + 2) {
        return false;
    }
    uint16_t pairwise_count = WPA_GET_LE16(ie + pairwise_count_offset);
    size_t pairwise_offset = pairwise_count_offset + 2;
    size_t group_offset = pairwise_offset + pairwise_count * RSN_SELECTOR_LEN;
    if (length < group_offset + RSN_SELECTOR_LEN) {
        return false;
    }

    for (; offset < pairwise_count_offset; offset += RSN_SELECTOR_LEN) {
        if (RSN_SELECTOR_GET(ie + offset) == MAC_WAPI_AKM_PSK) {
            security->ecn = 8;
            break;
        }
    }
    if (pairwise_count == 1 && RSN_SELECTOR_GET(ie + pairwise_offset) == RSN_CIPHER_SUITE_SMS4) {
        security->pairwise_cipher = at_scan_wpa_cipher(WPA_CIPHER_SMS4);
    }
    if (RSN_SELECTOR_GET(ie + group_offset) == RSN_CIPHER_SUITE_SMS4) {
        security->group_cipher = at_scan_wpa_cipher(WPA_CIPHER_SMS4);
    }
    return true;
}

static void at_wifi_scan_frame_cb(void *arg, void *queue, const wifi_mgmr_scan_frame_t *frame)
{
    const size_t ie_offset = offsetof(struct ieee80211_mgmt, u.beacon.variable);
    const struct ieee80211_mgmt *mgmt = (const struct ieee80211_mgmt *)frame->data;

    if (frame->length < ie_offset || g_scan_security_count >= AT_WIFI_MGMR_SCAN_ITEMS_MAX ||
        !(WPA_GET_LE16((const uint8_t *)&mgmt->u.beacon.capab_info) & WLAN_CAPABILITY_PRIVACY)) {
        return;
    }
    for (size_t i = 0; i < g_scan_security_count; i++) {
        if (!memcmp(g_scan_security[i].bssid, mgmt->bssid, sizeof(mgmt->bssid))) {
            return;
        }
    }

    const uint8_t *ies = frame->data + ie_offset;
    size_t ies_len = frame->length - ie_offset;
    const uint8_t *rsn = get_ie(ies, ies_len, WLAN_EID_RSN);
    const uint8_t *wpa = get_vendor_ie(ies, ies_len, WPA_IE_VENDOR_TYPE);
    struct wpa_ie_data rsn_ie, wpa_ie;
    bool has_rsn = rsn && wpa_parse_wpa_ie(rsn, rsn[1] + 2, &rsn_ie) == 0;
    bool has_wpa = wpa && wpa_parse_wpa_ie(wpa, wpa[1] + 2, &wpa_ie) == 0;

    struct at_wifi_scan_security security = {
        .ecn = AT_WIFI_SCAN_ECN_UNKNOWN,
        .pairwise_cipher = AT_WIFI_SCAN_CIPHER_UNKNOWN,
        .group_cipher = AT_WIFI_SCAN_CIPHER_UNKNOWN,
    };

    if (has_rsn || has_wpa) {
        if (has_rsn) {
            rsn_ie.key_mgmt |= at_scan_rsn_extra_akm(rsn);
        }
        const struct wpa_ie_data *ie = has_rsn ? &rsn_ie : &wpa_ie;
        int pairwise = ie->pairwise_cipher;
        if (has_rsn && has_wpa) {
            pairwise |= wpa_ie.pairwise_cipher;
        }
        security.ecn = at_scan_wpa_ecn(ie, has_wpa && wpa_key_mgmt_wpa_psk_no_sae(wpa_ie.key_mgmt));
        security.pairwise_cipher = at_scan_wpa_cipher(pairwise);
        security.group_cipher = at_scan_wpa_cipher(ie->group_cipher);
    } else {
        const uint8_t *wapi = get_ie(ies, ies_len, MAC_ELTID_WAPI);
        if (!wapi || !at_scan_wapi_security(wapi, &security)) {
            return;
        }
    }
    memcpy(security.bssid, mgmt->bssid, sizeof(security.bssid));

    if (xQueueSend(queue, &security, 0) == pdTRUE) {
        memcpy(g_scan_security[g_scan_security_count++].bssid, security.bssid, sizeof(security.bssid));
    }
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

    if (!g_scan_security_queue) {
        g_scan_security_queue = xQueueCreateStatic(AT_WIFI_MGMR_SCAN_ITEMS_MAX, sizeof(g_scan_security[0]),
                                                   g_scan_security_queue_data, &g_scan_security_queue_storage);
    }
    xQueueReset(g_scan_security_queue);
    g_scan_security_count = 0;
    wifi_scan_cfg.frame_cb = at_wifi_scan_frame_cb;
    wifi_scan_cfg.frame_queue = g_scan_security_queue;

#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
    if (antenna_hal_is_static_div_enabled()) {
        return ant_scan_task_start(&wifi_scan_cfg, NULL);
    }
#endif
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
    for (size_t i = 0; i < g_scan_security_count; i++) {
        const struct at_wifi_scan_security *security = &g_scan_security[i];

        if (!memcmp(security->bssid, item.bssid, sizeof(item.bssid))) {
            item.ecn = security->ecn;
            item.pairwise_cipher = security->pairwise_cipher;
            item.group_cipher = security->group_cipher;
            break;
        }
    }
    ctx->cb(ctx->env, &item);
}

int at_wifi_mgmr_scan_ap_all(void *env, void (*cb)(void *, const at_wifi_mgmr_scan_item_t *))
{
    struct at_wifi_scan_context ctx = { .env = env, .cb = cb };

    for (size_t i = 0; i < g_scan_security_count; i++) {
        xQueueReceive(g_scan_security_queue, &g_scan_security[i], 0);
    }
    return wifi_mgmr_scan_ap_all(&ctx, NULL, at_wifi_scan_item_convert);
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_AP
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

bool at_wifi_mgmr_ap_params_supported(uint8_t channel, uint8_t ecn, uint8_t ssid_hidden)
{
    return (ecn == AT_WIFI_ENC_OPEN || ecn == AT_WIFI_ENC_WPA_PSK || ecn == AT_WIFI_ENC_WPA2_PSK ||
            ecn == AT_WIFI_ENC_WPA_WPA2_PSK || ecn == AT_WIFI_ENC_WPA3_PSK || ecn == AT_WIFI_ENC_WPA2_WPA3_PSK) &&
           ssid_hidden <= 1 && wifi_mgmr_channel_valid_check(channel) == 0;
}

int at_wifi_mgmr_ap_channel_get(uint8_t *channel)
{
    return wifi_mgmr_ap_channel_get(channel);
}
#endif

#ifdef CONFIG_ATMODULE_FULL_FEAT
int at_wifi_mgmr_get_country(char *code, uint8_t *start_channel, uint8_t *channel_count)
{
    int ret = wifi_mgmr_get_country_code(code);

    if (ret != 0) {
        return ret;
    }
    *start_channel = wifiMgmr.channel24G_start;
    *channel_count = wifiMgmr.channel24G_num;
    return 0;
}

int at_wifi_mgmr_sta_wps_pbc(int auth, const uint8_t *bssid, uint8_t channel)
{
    return wifi_mgmr_sta_wps_pbc(auth, bssid, channel);
}

int at_wifi_mgmr_sta_wps_pbc_cancel(void)
{
    return wifi_mgmr_sta_wps_pbc_cancel();
}

int at_wifi_mgmr_set_mode(uint8_t ap_or_sta, at_wifi_mode_t mode)
{
    return wifi_mgmr_set_mode(ap_or_sta, mode);
}

int at_wifi_mgmr_get_mode(uint8_t ap_or_sta)
{
    return wifi_mgmr_get_mode(ap_or_sta);
}

void (*pfn_sniffer_cb)(uint8_t *pkt, int pkt_len, void *env) = NULL;
static void _sniffer_cb(struct bl_frame_info *info, void *arg)
{
    if (pfn_sniffer_cb) {
        pfn_sniffer_cb(info->payload, info->length, arg);
    }
}

int at_wifi_mgmr_sniffer_enable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    // These functions may not be available in current WiFi stack
    wifi_mgmr_sniffer_item_t item = {
        .itf = sniffer_item->itf,
        .type = 0,
        .prim20_freq = wifi_mgmr_channel_to_freq(WIFI_MGMR_BAND_2G4, sniffer_item->channel),
        .center1_freq = sniffer_item->center1_freq,
        .center2_freq = sniffer_item->center2_freq,
        .cb = _sniffer_cb,
        .cb_arg = sniffer_item->cb_arg,
    };
    pfn_sniffer_cb = sniffer_item->cb;
    wifi_mgmr_sniffer_enable(item);
    return 0;
}

int at_wifi_mgmr_sniffer_disable(at_wifi_mgmr_sniffer_item_t *sniffer_item)
{
    wifi_mgmr_sniffer_item_t item = {
        .itf = sniffer_item->itf,
    };

    wifi_mgmr_sniffer_disable(item);
    return -1;
}
#endif
