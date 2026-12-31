/**
  ******************************************************************************
  * @file    at_wifi_main.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_WIFI_MAIN_H
#define AT_WIFI_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "at_wifi_config.h"
#include <lwip/netif.h>
#include "async_event.h"

#ifndef WIFI_MGMR_SCAN_ITEMS_MAX
#define WIFI_MGMR_SCAN_ITEMS_MAX 50
#endif
#define  AT_WIFI_EVENT_INIT_DONE       1
#define  AT_WIFI_EVENT_CONNECTED       2
#define  AT_WIFI_EVENT_DISCONNECTED    3
#define  AT_WIFI_EVENT_GOTIP           4
#define  AT_WIFI_EVENT_SCAN_DONE       5
#define  AT_WIFI_EVENT_AP_STARTED      6
#define  AT_WIFI_EVENT_AP_STOP         7
#define  AT_WIFI_EVENT_AP_STA_ADD      8
#define  AT_WIFI_EVENT_AP_STA_DEL      9
#define  AT_WIFI_EVENT_GOTIP6_LL       10
#define  AT_WIFI_EVENT_GOTIP6_GL       11
#define  AT_WIFI_EVENT_CONNECT_FAILED  12

#define AT_WIFI_VIF_STA      0
#define AT_WIFI_VIF_AP       1

#define AT_WIFI_BAND_2G4     0
#define AT_WIFI_BAND_5G      1
#define AT_WIFI_BW_20        1
#define AT_WIFI_BW_40        2

#define AT_WIFI_ENC_OPEN               0
#define AT_WIFI_ENC_WPA_PSK            2
#define AT_WIFI_ENC_WPA2_PSK           3
#define AT_WIFI_ENC_WPA_WPA2_PSK       4
#define AT_WIFI_ENC_WPA3_PSK           6
#define AT_WIFI_ENC_WPA2_WPA3_PSK      7

enum at_wifi_state {
    AT_WIFI_STATE_STA_DISCONNECTED = 0,
    AT_WIFI_STATE_STA_SCANNING,
    AT_WIFI_STATE_STA_CONNECTING,
    AT_WIFI_STATE_STA_4WAY_HANDSHAKE,
    AT_WIFI_STATE_STA_GROUP_HANDSHAKE,
    AT_WIFI_STATE_STA_CONNECTED,
};

/// WiFi Mode
typedef enum {
    /// 802.ll b
    AT_WIFI_MODE_802_11B       = 0x01,
    /// 802.11 a
    AT_WIFI_MODE_802_11A       = 0x02,
    /// 802.11 g
    AT_WIFI_MODE_802_11G       = 0x04,
    /// 802.11n at 2.4GHz
    AT_WIFI_MODE_802_11N_2_4   = 0x08,
    /// 802.11n at 5GHz
    AT_WIFI_MODE_802_11N_5     = 0x10,
    /// 802.11ac at 5GHz
    AT_WIFI_MODE_802_11AC_5    = 0x20,
    /// 802.11ac at 2.4GHz
    AT_WIFI_MODE_802_11AC_2_4  = 0x40,
    /// 802.11ax at 2.4GHz
    AT_WIFI_MODE_802_11AX_2_4  = 0x80,
    /// 802.11ax at 5GHz
    AT_WIFI_MODE_802_11AX_5    = 0x100,
} at_wifi_mode_t;

int at_wifi_start(void);
void at_scan_done_event(bool success);

struct netif *at_wifi_netif_get(uint8_t vif_idx);
bool at_wifi_modem_sleep_listen_interval_supported(void);
int at_wifi_modem_sleep_apply(int mode);

int at_wifi_stop(void);

#if 0
#define AT_WIFI_DRIVER_NOT_SUPPORTED (-2)

int at_wifi_driver_init(void);

int at_wifi_driver_deinit(void);

bool at_wifi_driver_is_initialized(void);
#endif

int at_wifi_set_mode(void);

/* Wait for IPv4 readiness. Return 0 on success or a CWJAP error code (1 to 4). */
int at_wifi_sta_connect(int timeout);

/* Wait for enterprise connection readiness using config->jeap_timeout.
 * Return 0 on success, 1 on timeout, or another nonzero code on failure.
 * Copy any configuration needed after the call returns.
 */
int at_wifi_sta_enterprise_connect(const wifi_sta_enterprise_config *config);

#if defined(CONFIG_ATMODULE_BLUFI)
int at_wifi_sta_provision_connect(const char *ssid, const char *password, const uint8_t *bssid);
void at_wifi_sta_provision_cancel(void);
bool at_wifi_sta_provision_busy(void);
#endif

int at_wifi_sta_disconnect(void);

int at_wifi_sta_ip4_addr_get(uint32_t *addr, uint32_t *mask, uint32_t *gw, uint32_t *dns);

int at_wifi_sta_wps_pbc(bool enable, int auth);

int at_wifi_sta_set_reconnect(void);

int at_wifi_sta_update_reconnect(const wifi_sta_reconnect *config, bool reconnect_now);

int at_wifi_ap_config_check(uint8_t channel, uint8_t ecn, uint8_t max_conn, uint8_t ssid_hidden);

int at_wifi_ap_start(void);

void at_wifi_ap_password_get(char password[65]);

int at_wifi_ap_stop(void);

int at_wifi_ap_bandwidth_set(uint8_t bandwidth_2g, uint8_t bandwidth_5g);

/* Zero keeps the current value; listen interval applies on the next connection.
 * STA inactivity is stored only; the driver does not expose a setter.
 * Save according to SYSSTORE and restore the previous settings on failure. */
int at_wifi_config_set(uint16_t ap_inactive_time, uint16_t sta_inactive_time, uint8_t listen_interval);

int at_wifi_ap_get_sta_ip(uint8_t *mac, char *ip, uint32_t ipbuf_size, int check_flag);

int at_wifi_ap_set_dhcp_config(const wifi_dhcp_server *config);

int at_wifi_dhcp_set(uint8_t enable, uint8_t mode);

int at_wifi_ap_ip_get(wifi_ip *config);

int at_wifi_ap_ip_set(const wifi_ip *config);

int at_wifi_sniffer_start(void);

int at_wifi_sniffer_set_channel(int channel, void *cb, void *arg);

int at_wifi_sniffer_stop(void);

int at_wifi_state_get(void);

int at_wifi_hostname_set(char *hostname);

const char *at_wifi_hostname_get(void);

int at_wifi_mode_set(uint8_t ap_or_sta, wifi_proto proto);

wifi_proto at_wifi_mode_get(uint8_t ap_or_sta);

void at_wifi_event_notify(void *private_data, uint32_t code);

bool at_wifi_is_busy(void);

#ifdef __cplusplus
}
#endif

#endif/* AT_WIFI_MAIN_H */
