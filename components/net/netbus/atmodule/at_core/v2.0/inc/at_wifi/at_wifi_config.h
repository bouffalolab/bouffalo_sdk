/**
  ******************************************************************************
  * @file    at_wifi_config.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_WIFI_CONFIG_H
#define AT_WIFI_CONFIG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AT_CONFIG_KEY_WIFI_MODE             "WIFIMODE"
#define AT_CONFIG_KEY_WIFI_STA_INFO         "WIFISTA"
#define AT_CONFIG_KEY_WIFI_STA_ENTERPRISE   "WIFISTAENT"
#define AT_CONFIG_KEY_WIFI_RECONN_CFG       "RECONN"
#define AT_CONFIG_KEY_WIFI_AP_INFO          "WIFIAP"
#define AT_CONFIG_KEY_WIFI_DHCP_STATE       "DHCP"
#define AT_CONFIG_KEY_WIFI_DHCP_SERVER      "DHCPSERVER"
#define AT_CONFIG_KEY_WIFI_AUTO_CONN        "WIFIAUTOCONN"
#define AT_CONFIG_KEY_WIFI_AP_MAC           "WIFIAPMAC"
#define AT_CONFIG_KEY_WIFI_STA_MAC          "WIFISTAMAC"
#define AT_CONFIG_KEY_WIFI_AP_PROTO         "WIFIAPPROTO"
#define AT_CONFIG_KEY_WIFI_STA_PROTO        "WIFISTAPROTO"
#define AT_CONFIG_KEY_WIFI_AP_BANDWIDTH     "WIFIAPBW"
#define AT_CONFIG_KEY_WIFI_CONFIG           "WIFICONFIG"
#define AT_CONFIG_KEY_WIFI_AP_IP            "WIFIAPIP"
#define AT_CONFIG_KEY_WIFI_STA_IP           "WIFISTAIP"
#define AT_CONFIG_KEY_WIFI_COUNTRY_CODE     "WIFICOUNTRY"
#define AT_CONFIG_KEY_WIFI_HOSTNAME         "WIFIHOSTNAME"
#define AT_CONFIG_KEY_WIFI_LAPOPT           "WIFILAPOPT"
#define AT_CONFIG_KEY_WIFI_ANTDIV           "ANTDIV"
#define AT_CONFIG_KEY_WIFI_NETMODE          "NETMODE"
#define AT_CONFIG_KEY_WIFI_SEC_CRED         "WIFISECCRED"
#define AT_CONFIG_KEY_WIFI_AP_SEC_CRED      "WIFIAPSECCRED"

#define AT_WIFI_COUNTRY_CODE                {"CN", "JP", "US", "EU", "WW"}

#define IP_SET_ADDR(a,b,c,d) (((uint32_t)((a) & 0xff)) | \
                                            ((uint32_t)((b) & 0xff) << 8) | \
                                            ((uint32_t)((c) & 0xff) << 16) | \
                                            ((uint32_t)((d) & 0xff) << 24))

typedef enum {
    WIFI_DISABLE = 0,
    WIFI_STATION_MODE,
    WIFI_SOFTAP_MODE,
    WIFI_AP_STA_MODE,
} wifi_work_mode;

typedef struct {
    uint8_t addr[6];
} wifi_mac_addr;

enum {
    AT_WIFI_AUTH_AUTO = 0,
    AT_WIFI_AUTH_LEGACY_WEP = 1,
    AT_WIFI_AUTH_WPA_PSK = 2,
    AT_WIFI_AUTH_WPA2_PSK = 3,
    AT_WIFI_AUTH_WPA3_PSK = 6,
};

enum {
    AT_WIFI_STA_STORE_PENDING = 0,
    AT_WIFI_STA_STORE_DONE = 1,
    AT_WIFI_STA_PROFILE_SAVED = 2,
};

typedef struct {
    char ssid[33];
    union {
        char psk[65];
        uint8_t pwd_encrypted[65];
    };
    union {
        uint8_t iv[16];
        char pmk[66];
    };
    uint16_t freq;
    uint8_t bssid[6];
    uint8_t listen_interval;
    uint8_t scan_mode;
    uint8_t pmf;
    uint8_t authmode; /* Reuses the stored WEP field. Value 1 preserves legacy WEP settings. */
    uint8_t store;
    uint16_t jap_timeout;
} wifi_sta_info;

typedef struct {
    char ssid[33];
    char identity[33];
    char username[33];
    char password[33];
    uint16_t jeap_timeout; /* Seconds. */
    int8_t rssi;          /* Minimum RSSI in dBm. */
    uint8_t bssid[6];
    uint8_t bssid_set;    /* Apply bssid when set. */
    uint8_t channel;      /* Scan start channel, 0 for default. */
    uint8_t method;       /* 0: TLS, 1: PEAP, 2: TTLS. */
    uint8_t security;     /* Bit 0: client certificate, bit 1: verify server with CA. */
    uint8_t scan_mode;    /* 0: fast scan, 1: all channels. */
    uint8_t auth_mode;    /* Minimum security: 0: WPA2-Enterprise, 1: WPA3-Enterprise. */
} wifi_sta_enterprise_config;

typedef struct {
    char ssid[33];
    union {
        char pwd[65];
        uint8_t pwd_encrypted[65];
    };
    uint8_t channel;
    uint8_t ecn;
    uint8_t max_conn;
    uint8_t ssid_hidden;
} wifi_ap_info;

#define AT_WIFI_SCAN_PRINT_MASK_MAX    0x7FF
#define AT_WIFI_SCAN_RSSI_MIN          (-100)
#define AT_WIFI_SCAN_AUTH_MASK_MAX     0xFFFF
#define AT_WIFI_SCAN_AUTH_MASK_OMITTED 0x3FFFF

typedef struct {
    uint8_t sort_enable;
    int8_t rssi_filter;
    uint8_t max_count;
    uint16_t print_mask;
    uint32_t authmode_mask;
} wifi_scan_option;

typedef struct {
    uint16_t interval_second;
    uint16_t repeat_count;
} wifi_sta_reconnect;

typedef union {
    struct {
        uint8_t sta_dhcp : 1;
        uint8_t ap_dhcp  : 1;
        uint8_t eth_dhcp : 1;
    } bit;
    uint8_t byte;
} wifi_dhcp_state;

#define AT_WIFI_DHCP_START_MIN 2

typedef struct {
    uint16_t lease_time; /* Minutes. */
    uint8_t start;
    uint8_t end;
} wifi_dhcp_server;

typedef enum {
    WIFI_AUTOCONN_DISABLE = 0,
    WIFI_AUTOCONN_ENABLE,
} wifi_auto_conn;

typedef union {
    struct
    {
        uint8_t b_mode:1;
        uint8_t g_mode:1;
        uint8_t n_mode:1;
        uint8_t ax_mode:1;
    } bit;
    uint8_t byte;
} wifi_proto;

typedef struct {
    uint32_t ip;
    uint32_t gateway;
    uint32_t netmask;
} wifi_ip;

typedef enum {
    WIFI_COUNTRY_CODE_CN = 0,
    WIFI_COUNTRY_CODE_JP,
    WIFI_COUNTRY_CODE_US,
    WIFI_COUNTRY_CODE_EU,
    WIFI_COUNTRY_CODE_WORLD,
    WIFI_COUNTRY_CODE_MAX
} country_code_type;

enum {
    AT_WIFI_COUNTRY_POLICY_AUTO = 0,
    AT_WIFI_COUNTRY_POLICY_MANUAL = 1,
};

typedef struct {
    uint8_t country_policy;
    char country_code[3];
    uint8_t start_channel;
    uint8_t channel_num;
} wifi_country_code;

typedef struct {
    uint8_t  static_ant_div_enable;
    uint8_t  dynamic_ant_div_enable;
    uint8_t  ant_div_pin;
} wifi_ant_div;

#define MAX_SECURE_CRED_COUNT    5

typedef struct {
    char ssid[33];
    uint8_t pwd_encrypted[65];
    uint8_t iv[16];
} wifi_secure_credential_t;

typedef struct {
    wifi_work_mode wifi_mode;
    wifi_auto_conn switch_mode_auto_conn;
    wifi_mac_addr ap_mac;
    wifi_mac_addr sta_mac;
    wifi_sta_info sta_info;
    wifi_sta_reconnect reconn_cfg;
    wifi_scan_option scan_option;
    wifi_ap_info ap_info;
    wifi_dhcp_state dhcp_state;
    wifi_dhcp_server dhcp_server;
    wifi_auto_conn auto_conn;
    wifi_proto ap_proto;
    wifi_proto sta_proto;
    uint8_t ap_bandwidth[2]; /* 2.4 GHz, 5 GHz; 0: unavailable, 1: 20 MHz, 2: 40 MHz. */
    uint16_t ap_inactive_time;
    uint16_t sta_inactive_time;
    wifi_ip ap_ip;
    wifi_ip sta_ip;
    wifi_country_code wifi_country;
    char hostname[28];
    uint8_t  reconnect_state;
    uint8_t  connecting_state;
    uint8_t  wlan_disable;
    uint8_t  wevt_enable;
    wifi_ant_div ant_div;
    uint8_t  netmode;
    wifi_secure_credential_t credential_cache[MAX_SECURE_CRED_COUNT];
    wifi_secure_credential_t ap_credential_cache;
    wifi_sta_enterprise_config sta_enterprise;
}wifi_config;

extern wifi_config *at_wifi_config;

int at_wifi_config_init(void);

int at_wifi_config_save(const char *key);

int at_wifi_config_default(void);

void at_wifi_dhcp_server_default(wifi_dhcp_server *config, uint32_t ap_ip);

void at_wifi_init_credential_cache(void);

int save_credential_to_cache(const char *ssid, const char *password);

int find_credential_slot(const char *ssid, int *free_index);

int credential_update(int save_profile);

int clear_cached_credential(const char *ssid);

int delete_credential_from_cache(const char *ssid);

#ifdef __cplusplus
}
#endif

#endif/* AT_WIFI_CONFIG_H */
