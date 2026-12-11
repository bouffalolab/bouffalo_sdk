/**
  ******************************************************************************
  * @file    at_wifi_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <stdint.h>
#include <ctype.h>
extern struct tm *localtime(const time_t *_timer);
extern size_t strftime(char *s, size_t maxsize, const char *fmt, const struct tm *t);
extern uint32_t rtos_now(bool isr);
#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>
#include "at_pal.h"
#include "utils_hex.h"

#include <lwip/tcpip.h>
#include <lwip/netdb.h>
#include <lwip/tcp.h>
#include <lwip/udp.h>
#include <lwip/altcp.h>
#include <lwip/altcp_tcp.h>
#include <lwip/altcp_tls.h>
#include <lwip/err.h>
#include <lwip/netif.h>

#include "at_main.h"
#include "at_core.h"
#include "at_wifi_config.h"
#include "at_wifi_main.h"
#include "at_wifi_mgmr.h"
#include "at_port.h"

#ifdef CONFIG_ATMODULE_NETWORK
#include "at_eth.h"
#endif
#include "at_net_main.h"
#include "at_net_config.h"
#include "at_config.h"
#include "at_utils_crypto.h"

#ifndef CONFIG_WL80211
#include "rtos_al.h"
#endif

/* 函数声明 */
extern int at_wifi_sta_ip4_addr_get(uint32_t *ip, uint32_t *mask, uint32_t *gw, uint32_t *dns);
extern int at_config_delete(const char *key);

#define AT_WIFI_CMD_PRINTF AT_CMD_PRINTF

#define AT_WIFI_SCAN_TIMEOUT_MS 75000 /* 42 channels at up to 1500 ms, plus time on the home channel. */
#define AT_WIFI_CWJAP_AUTHMODE_MAX 16

#define AT_WIFI_PROTO_BGN_MASK     0x07
#define AT_WIFI_PROTO_LR           0x08
#define AT_WIFI_PROTO_AX           0x10

#ifdef CONFIG_ATMODULE_WIFI_STA
static StaticQueue_t g_scan_done_storage;
static uint8_t g_scan_done_status[sizeof(bool)];
static QueueHandle_t g_scan_done;
static volatile bool g_scan_pending;
static bool g_scan_owned;
#endif

#if defined(CONFIG_ATMODULE_WIFI_STA) || defined(CONFIG_ATMODULE_FULL_FEAT)
static bool at_scan_get_number(const char *arg, long *value)
{
    char *end;

    if ((*arg < '0' || *arg > '9') && *arg != '-') {
        return false;
    }
    *value = strtol(arg, &end, arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X') ? 16 : 10);
    return end != arg && *end == '\0';
}
#endif

#define AT_WIFI_PARSE_OPT_NUMBER(i, value)            \
    do {                                              \
        if (argc > (i) && !at_arg_is_null(argv[i])) { \
            AT_CMD_PARSE_NUMBER(i, value);            \
        }                                             \
    } while (0)

static int get_mac_from_string(char *string, uint8_t mac[6])
{
    int i, j = 0;
    char mac_string[13];

    if (strlen(string) != 17) {
        return -1;
    }

    memset(mac_string, 0, sizeof(mac_string));
    for (i = 0; i < strlen(string); i++) {
        if (i % 3 == 2) {
            if (string[i] != ':') {
                return -1;
            }
        } else {
            mac_string[j++] = string[i];
        }
    }

    if (utils_hex2bin((const char *)mac_string, strlen(mac_string), mac, 6) > 0) {
        return 0;
    }

    return -1;
}

static bool mac_is_valid(const uint8_t mac[6])
{
    bool all_zero = true;

    if (mac[0] & 0x01) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        all_zero &= mac[i] == 0x00;
    }
    return !all_zero;
}

static bool mac_pair_is_valid(const uint8_t lhs[6], const uint8_t rhs[6])
{
#ifdef CONFIG_UNSINGLE_MAC_ADDR
    int count = 0;

    for (int i = 0; i < 6; i++) {
        uint8_t value = lhs[i] ^ rhs[i];
        while (value) {
            count += value & 1;
            value >>= 1;
        }
    }
    return count == 1;
#else
    return memcmp(lhs, rhs, 6) != 0;
#endif
}

static int __attribute__((unused)) at_query_cmd_wifisp(int argc, const char **argv)
{
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_report_string("+WIFISP:%d\r\n", !at_wifi_config->wlan_disable);
    return AT_RESULT_CODE_OK;
}

static int __attribute__((unused)) at_setup_cmd_wifisp(int argc, const char **argv)
{
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    int enable = 0;

    AT_CMD_PARSE_NUMBER(0, &enable);

    if (enable == 0) {
        if (!at_wifi_mgmr_sta_state_get() && !at_wifi_mgmr_ap_state_get()) {
            at_wifi_mgmr_rf_pwr_off();
        } else {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
    } else if (enable == 1) {
        at_wifi_mgmr_rf_pwr_on();
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_wifi_config->wlan_disable = !enable;

    return AT_RESULT_CODE_OK;
}

#if 0
/* CWINIT requires SDK APIs for Wi-Fi driver initialization and deinitialization. */
static int at_query_cmd_cwinit(int argc, const char **argv)
{
    at_report_string("+CWINIT:%d\r\n", at_wifi_driver_is_initialized());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwinit(int argc, const char **argv)
{
    int init;
    int ret;

    AT_CMD_PARSE_NUMBER(0, &init);
    if (init < 0 || init > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (init) {
        ret = at_wifi_driver_init();
    } else {
        ret = at_wifi_driver_deinit();
    }
    if (ret == AT_WIFI_DRIVER_NOT_SUPPORTED) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
    }
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}
#endif

static int get_ip_from_string(char *string, uint32_t *ip)
{
    uint32_t ipaddr;

    ipaddr = ipaddr_addr(string);
    if (ipaddr == IPADDR_NONE || ipaddr == IPADDR_ANY) {
        return -1;
    }

    *ip = ipaddr;
    return 0;
}

static int get_ip_from_string_strict(const char *string, uint32_t *ip)
{
    ip4_addr_t ipaddr;
    char ip_string[16];

    if (!ip4addr_aton(string, &ipaddr)) {
        return -1;
    }

    /* Require four decimal octets without multi-digit leading zeros. */
    ip4addr_ntoa_r(&ipaddr, ip_string, sizeof(ip_string));
    if (strcmp(string, ip_string) != 0) {
        return -1;
    }

    *ip = ipaddr.addr;
    return 0;
}

static int at_parse_ip_config(int argc, const char **argv, wifi_ip *config)
{
    char ip[16];
    char gateway[16];
    char netmask[16];
    int gateway_valid = 0;
    int netmask_valid = 0;

    AT_CMD_PARSE_STRING(0, ip, sizeof(ip));
    AT_CMD_PARSE_OPT_STRING(1, gateway, sizeof(gateway), gateway_valid);
    AT_CMD_PARSE_OPT_STRING(2, netmask, sizeof(netmask), netmask_valid);

    if ((argc > 1 && !gateway_valid) || (argc > 2 && !netmask_valid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (get_ip_from_string_strict(ip, &config->ip) != 0 || config->ip == IPADDR_ANY || config->ip == IPADDR_NONE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if (gateway_valid) {
        if (get_ip_from_string_strict(gateway, &config->gateway) != 0 || config->gateway == IPADDR_ANY ||
            config->gateway == IPADDR_NONE) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
    } else {
        config->gateway = (config->ip & IP_SET_ADDR(255, 255, 255, 0)) | IP_SET_ADDR(0, 0, 0, 1);
    }
    if (netmask_valid && get_ip_from_string_strict(netmask, &config->netmask) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if (!netmask_valid || config->netmask == IPADDR_ANY) {
        config->netmask = IP_SET_ADDR(255, 255, 255, 0);
    }
    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK) && LWIP_IPV6
static void at_report_ipv6_addresses(const char *command, uint8_t vif)
{
    struct netif *netif = at_wifi_netif_get(vif);

    if (!at_net_config->ipv6_enable || !netif || !netif_is_up(netif)) {
        return;
    }
    if (ip6_addr_ispreferred(netif_ip6_addr_state(netif, 0))) {
        at_report_string("%s:ip6ll:\"%s\"\r\n", command, ip6addr_ntoa(netif_ip6_addr(netif, 0)));
    }
    for (uint32_t i = 1; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        const ip6_addr_t *ip6addr = netif_ip6_addr(netif, i);
        if (ip6_addr_ispreferred(netif_ip6_addr_state(netif, i)) && ip6_addr_isglobal(ip6addr)) {
            at_report_string("%s:ip6gl:\"%s\"\r\n", command, ip6addr_ntoa(ip6addr));
            break;
        }
    }
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_STA
static int at_query_cmd_cwnetmode(int argc, const char **argv)
{
    // 0: RCP mode
    // 1: NCP mode
    at_report_string("+CWNETMODE:%d\r\n", at_port_netmode_get());
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwmode(int argc, const char **argv)
{
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_report_string("+CWMODE:%d\r\n", at_wifi_config->wifi_mode);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwmode(int argc, const char **argv)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_wifi_sta_provision_busy()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    int mode = 0;
    int auto_connect_valid =0, auto_connect;

    AT_CMD_PARSE_NUMBER(0, &mode);
    AT_CMD_PARSE_OPT_NUMBER(1, &auto_connect, auto_connect_valid);

    if (mode < WIFI_DISABLE || mode > WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (auto_connect_valid) {
        if (auto_connect != WIFI_AUTOCONN_DISABLE && auto_connect != WIFI_AUTOCONN_ENABLE) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        at_wifi_config->switch_mode_auto_conn = auto_connect;
    } else {
        at_wifi_config->switch_mode_auto_conn = WIFI_AUTOCONN_ENABLE;
    }

    if (at_wifi_config->wifi_mode != mode) {
        at_wifi_config->wifi_mode = mode;
        at_wifi_set_mode();
    }

    if (at->store) {
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_MODE);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwjap(int argc, const char **argv)
{
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    int rssi = 0;
    at_wifi_mgmr_connect_ind_stat_info_t info = {0};

    if (at_wifi_mgmr_sta_state_get()) {
        if (at_wifi_mgmr_sta_connect_ind_stat_get(&info) != 0 ||
            at_wifi_mgmr_sta_rssi_get(&rssi) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
        at_report_string("+CWJAP:\"%s\",\"%02x:%02x:%02x:%02x:%02x:%02x\",%d,%d,%d,%d,%d,%d,%d\r\n",
            info.ssid,
            info.bssid[0], info.bssid[1], info.bssid[2], info.bssid[3], info.bssid[4], info.bssid[5],
            info.channel,
            rssi,
            at_wifi_config->sta_info.authmode >= AT_WIFI_AUTH_WPA_PSK,
            at_wifi_config->reconn_cfg.interval_second,
            at_wifi_config->sta_info.listen_interval,
            at_wifi_config->sta_info.scan_mode,
            at_wifi_config->sta_info.pmf == 2 ? 3 : at_wifi_config->sta_info.pmf);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwjap(int argc, const char **argv)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_wifi_sta_provision_busy()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    wifi_sta_info *info = &at_wifi_config->sta_info;
    char ssid[33] = {0};
    char password[65] = {0};
    char bssidString[20];
    int ssid_valid = 0, password_valid = 0;
    int bssid_valid = 0;
    uint8_t bssid[6] = {0};
    int authmode = AT_WIFI_AUTH_AUTO;
    int reconn_interval = 1;
    int listen_interval_valid = 0, listen_interval = info->listen_interval;
    int scan_mode = 0;
    int jap_timeout = 15;
    int pmf = 1;

    AT_CMD_PARSE_OPT_STRING(0, ssid, sizeof(ssid), ssid_valid);
    AT_CMD_PARSE_OPT_STRING(1, password, sizeof(password), password_valid);
    if (ssid_valid ? !ssid[0] : (password_valid || !info->ssid[0])) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    AT_CMD_PARSE_OPT_STRING(2, bssidString, sizeof(bssidString), bssid_valid);
    AT_WIFI_PARSE_OPT_NUMBER(3, &authmode);
    AT_WIFI_PARSE_OPT_NUMBER(4, &reconn_interval);
    AT_CMD_PARSE_OPT_NUMBER(5, &listen_interval, listen_interval_valid);
    AT_WIFI_PARSE_OPT_NUMBER(6, &scan_mode);
    AT_WIFI_PARSE_OPT_NUMBER(7, &jap_timeout);
    AT_WIFI_PARSE_OPT_NUMBER(8, &pmf);

    if (bssid_valid && (get_mac_from_string(bssidString, bssid) != 0)) {
        AT_WIFI_CMD_PRINTF("err bssid_valid\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if ((unsigned int)authmode > AT_WIFI_CWJAP_AUTHMODE_MAX || (unsigned int)reconn_interval > 7200) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (listen_interval_valid && (listen_interval < 1 || listen_interval > 100)) {
        AT_WIFI_CMD_PRINTF("err listen_interval_valid\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if ((unsigned int)scan_mode > 1) {
        AT_WIFI_CMD_PRINTF("err scan_mode_valid\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (jap_timeout < 3 || jap_timeout > 600) {
        AT_WIFI_CMD_PRINTF("err jap_timeout_valid\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if ((unsigned int)pmf > 3) {
        AT_WIFI_CMD_PRINTF("err pmf_valid \r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if ((at_wifi_config->wifi_mode != WIFI_STATION_MODE) && (at_wifi_config->wifi_mode != WIFI_AP_STA_MODE)) {
        AT_WIFI_CMD_PRINTF("err at_wifi_config\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    if (authmode == 1) {
        authmode = AT_WIFI_AUTH_WPA_PSK;
    }
    if (!(AT_WIFI_STA_AUTHMODE_MASK & (1U << authmode))) {
        at_report_string("+CWJAP:4\r\n");
        return AT_RESULT_CODE_ERROR;
    }

    if (listen_interval_valid && at_wifi_config_set(0, 0, listen_interval) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    if (ssid_valid) {
        memset(info, 0, sizeof(*info));
        strlcpy(info->ssid, ssid, sizeof(info->ssid));
        if (password[0]) {
            at_utils_crypto_get_random_iv(info->iv);
            at_utils_crypto_aes_cbc_encrypt(info->iv,
                                            64,
                                            (const uint8_t *)password,
                                            info->pwd_encrypted);
        }
        memset(password, 0, sizeof(password));
    }
    memcpy(info->bssid, bssid, sizeof(info->bssid));
    info->authmode = authmode;
    info->listen_interval = listen_interval;
    info->scan_mode = scan_mode;
    info->jap_timeout = jap_timeout;
    info->pmf = (pmf & 2) ? 2 : pmf;
    info->freq = 0;
    info->store = AT_WIFI_STA_STORE_PENDING;
    at_wifi_config->reconn_cfg.interval_second = reconn_interval;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store) {
        info->store = AT_WIFI_STA_PROFILE_SAVED;
        if (at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_INFO) != 1) {
            info->store = AT_WIFI_STA_STORE_PENDING;
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
        if (at_wifi_config_save(AT_CONFIG_KEY_WIFI_RECONN_CFG) != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
#endif

    int ret = at_wifi_sta_connect(jap_timeout * 1000);
    if (ret != 0) {
        at_report_string("+CWJAP:%d\r\n", ret);
        return AT_RESULT_CODE_ERROR;
    }

    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_cwjap(int argc, const char **argv)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_wifi_sta_provision_busy()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    ip4_addr_t ipaddr = {0};

    if ((at_wifi_config->wifi_mode != WIFI_STATION_MODE &&
         at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) ||
        at_wifi_config->sta_info.ssid[0] == '\0') {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    if (at_wifi_sta_ip4_addr_get(&ipaddr.addr, NULL, NULL, NULL) == 0 &&
        !ip4_addr_isany_val(ipaddr)) {
        return AT_RESULT_CODE_OK;
    }
    int ret = at_wifi_sta_connect(at_wifi_config->sta_info.jap_timeout * 1000);
    if (ret != 0) {
        at_report_string("+CWJAP:%d\r\n", ret);
        return AT_RESULT_CODE_ERROR;
    }
    return AT_RESULT_CODE_OK;
}

static void at_cwjeap_escape_string(const char *src, char *dst)
{
    while (*src) {
        if (*src == ',' || *src == '"' || *src == '\\') {
            *dst++ = '\\';
        }
        *dst++ = *src++;
    }
    *dst = '\0';
}

static int at_query_cmd_cwjeap(int argc, const char **argv)
{
    const wifi_sta_enterprise_config *config = &at_wifi_config->sta_enterprise;
    char ssid[2 * sizeof(config->ssid) - 1];
    char identity[2 * sizeof(config->identity) - 1];
    char username[2 * sizeof(config->username) - 1];
    char password[2 * sizeof(config->password) - 1];

    if (!config->ssid[0]) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }

    at_cwjeap_escape_string(config->ssid, ssid);
    at_cwjeap_escape_string(config->identity, identity);
    at_cwjeap_escape_string(config->username, username);
    at_cwjeap_escape_string(config->password, password);
    at_report_string("+CWJEAP:\"%s\",%d,\"%s\",\"%s\",\"%s\",%d\r\n",
                     ssid, config->method, identity, username, password, config->security);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwjeap(int argc, const char **argv)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_wifi_sta_provision_busy()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    wifi_sta_enterprise_config config = {0};
    char bssid_str[18];
    int method, security;
    int jeap_timeout = 15, rssi = -127, channel = 0, scan_mode = 0, auth_mode = 0;

    AT_CMD_PARSE_STRING(0, config.ssid, sizeof(config.ssid));
    AT_CMD_PARSE_NUMBER(1, &method);
    AT_CMD_PARSE_STRING(2, config.identity, sizeof(config.identity));
    if (!at_arg_is_null(argv[3])) {
        AT_CMD_PARSE_STRING(3, config.username, sizeof(config.username));
    }
    if (!at_arg_is_null(argv[4])) {
        AT_CMD_PARSE_STRING(4, config.password, sizeof(config.password));
    }
    AT_CMD_PARSE_NUMBER(5, &security);
    AT_WIFI_PARSE_OPT_NUMBER(6, &jeap_timeout);
    AT_WIFI_PARSE_OPT_NUMBER(7, &rssi);
    AT_CMD_PARSE_OPT_STRING(8, bssid_str, sizeof(bssid_str), config.bssid_set);
    AT_WIFI_PARSE_OPT_NUMBER(9, &channel);
    AT_WIFI_PARSE_OPT_NUMBER(10, &scan_mode);
    AT_WIFI_PARSE_OPT_NUMBER(11, &auth_mode);

    if (config.ssid[0] == '\0' || config.identity[0] == '\0' ||
        method < 0 || method > 2 || security < 0 || security > 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (method == 0 && !(security & BIT(0))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (method != 0 && (!config.username[0] || !config.password[0])) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (config.bssid_set && get_mac_from_string(bssid_str, config.bssid) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if (jeap_timeout < 3 || jeap_timeout > 600 || rssi < INT8_MIN || rssi > INT8_MAX || channel < 0 ||
        channel > UINT8_MAX || scan_mode < 0 || scan_mode > 1 || auth_mode < 0 || auth_mode > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    config.method = method;
    config.security = security;
    config.jeap_timeout = jeap_timeout;
    config.rssi = rssi;
    config.channel = channel;
    config.scan_mode = scan_mode;
    config.auth_mode = auth_mode;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && !at_config_write(AT_CONFIG_KEY_WIFI_STA_ENTERPRISE, &config, sizeof(config))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif
    at_wifi_config->sta_enterprise = config;

    /* Enable this block when the SDK implements the enterprise connection API.

    if (at_wifi_config->wifi_mode != WIFI_STATION_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    int ret = at_wifi_sta_enterprise_connect(&config);
    if (ret == 1) {
        at_report_string("+CWJEAP:Timeout\r\n");
        return AT_RESULT_CODE_ERROR;
    }
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    */
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsta(int argc, const char **argv)
{
    ip4_addr_t ipaddr = {0}, gwaddr = {0}, maskaddr = {0};

    if (at_wifi_sta_ip4_addr_get(&ipaddr.addr, &maskaddr.addr, &gwaddr.addr, NULL) != 0 &&
        !at_wifi_config->dhcp_state.bit.sta_dhcp) {
        ipaddr.addr = at_wifi_config->sta_ip.ip;
        gwaddr.addr = at_wifi_config->sta_ip.gateway;
        maskaddr.addr = at_wifi_config->sta_ip.netmask;
    }
    at_report_string("+CIPSTA:%s:\"%s\"\r\n", "ip", ip4addr_ntoa(&ipaddr));
    at_report_string("+CIPSTA:%s:\"%s\"\r\n", "gateway", ip4addr_ntoa(&gwaddr));
    at_report_string("+CIPSTA:%s:\"%s\"\r\n", "netmask", ip4addr_ntoa(&maskaddr));
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK) && LWIP_IPV6
    at_report_ipv6_addresses("+CIPSTA", AT_WIFI_VIF_STA);
#endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsta(int argc, const char **argv)
{
    wifi_ip config;
    int ret = at_parse_ip_config(argc, argv, &config);

    if (ret != AT_RESULT_CODE_OK) {
        return ret;
    }

    if (at_wifi_mgmr_sta_ip_set(config.ip, config.netmask, config.gateway, 0) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    at_wifi_config->sta_ip = config;
    at_wifi_config->dhcp_state.bit.sta_dhcp = 0;
    if (at->store && (at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_STATE) <= 0 ||
                      at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_IP) <= 0)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK)
    at_net_dns_load();
#endif
    return AT_RESULT_CODE_OK;
}

void at_scan_done_event(bool success)
{
    if (g_scan_pending) {
        xQueueSend(g_scan_done, &success, 0);
    }
}

static void at_scan_sort(int num, const at_wifi_mgmr_scan_item_t *items, uint8_t *index)
{
    for (int i = 0; i < num; i++) {
        for (int j = 0; j < num - i - 1; j++) {
            if (items[index[j]].rssi < items[index[j + 1]].rssi) {
                uint8_t index_temp = index[j + 1];
                index[j + 1] = index[j];
                index[j] = index_temp;
            }
        }
    }
}

struct scan_res {
    const at_wifi_mgmr_scan_params_t *params;
    uint32_t started_at;
    int array_num;
    uint8_t index_array[AT_WIFI_MGMR_SCAN_ITEMS_MAX];
    at_wifi_mgmr_scan_item_t scan_items[AT_WIFI_MGMR_SCAN_ITEMS_MAX];
};

static void _scan_item_cb(void *env, const at_wifi_mgmr_scan_item_t *scan)
{
    const wifi_scan_option *option = &at_wifi_config->scan_option;
    struct scan_res *pres = env;
    const at_wifi_mgmr_scan_params_t *params = pres->params;
    uint8_t auth_bit = scan->ecn == 18 ? 16 : scan->ecn;

    if (scan->rssi < option->rssi_filter || (scan->ecn > 15 && scan->ecn != 18) ||
        !BIT_ISSET(option->authmode_mask, auth_bit)) {
        return;
    }
    if (scan->timestamp_lastseen && (int32_t)(pres->started_at - scan->timestamp_lastseen) >= 1000) {
        return;
    }
    if ((params->ssid_length &&
         (strlen(scan->ssid) != params->ssid_length || memcmp(params->ssid_array, scan->ssid, params->ssid_length))) ||
        (params->bssid_set_flag && memcmp(params->bssid, scan->bssid, sizeof(scan->bssid))) ||
        (params->channels_cnt && !memchr(params->channels, scan->channel, params->channels_cnt))) {
        return;
    }

    int index = pres->array_num;
    if (index >= AT_WIFI_MGMR_SCAN_ITEMS_MAX) {
        return;
    }
    pres->array_num++;
    pres->scan_items[index] = *scan;
    pres->index_array[index] = index;
}

static int at_scan_dump(const at_wifi_mgmr_scan_params_t *params, uint32_t started_at)
{
    at_wifi_mgmr_scan_item_t *scan;
    struct scan_res *p_scan;
    uint16_t print_mask = at_wifi_config->scan_option.print_mask;
    char outbuf[128];

    p_scan = at_calloc(1, sizeof(struct scan_res));
    if (!p_scan) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    p_scan->params = params;
    p_scan->started_at = started_at;
    int ret = at_wifi_mgmr_scan_ap_all(p_scan, _scan_item_cb);
    if (ret) {
        at_free(p_scan);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_scan_sort(p_scan->array_num, p_scan->scan_items, p_scan->index_array);

    if (p_scan->array_num > at_wifi_config->scan_option.max_count) {
        p_scan->array_num = at_wifi_config->scan_option.max_count;
    }

    for (int i = 0; i < p_scan->array_num; i++) {
        scan = &p_scan->scan_items[p_scan->index_array[i]];

        snprintf(outbuf, sizeof(outbuf), "+CWLAP:(");
        if (BIT_ISSET(print_mask, 0)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->ecn);
        }
        if (BIT_ISSET(print_mask, 1)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "\"%s\",", scan->ssid);
        }
        if (BIT_ISSET(print_mask, 2)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->rssi);
        }
        if (BIT_ISSET(print_mask, 3)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "\"%02x:%02x:%02x:%02x:%02x:%02x\",",
                    scan->bssid[0],
                    scan->bssid[1],
                    scan->bssid[2],
                    scan->bssid[3],
                    scan->bssid[4],
                    scan->bssid[5]);
        }
        if (BIT_ISSET(print_mask, 4)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->channel);
        }
        if (BIT_ISSET(print_mask, 5)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", -1);
        }
        if (BIT_ISSET(print_mask, 6)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", -1);
        }
        if (BIT_ISSET(print_mask, 7)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->pairwise_cipher);
        }
        if (BIT_ISSET(print_mask, 8)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->group_cipher);
        }
        if (BIT_ISSET(print_mask, 9)) {
            int mode = 0;
            if (scan->mode & AT_WIFI_MODE_802_11B) {
                mode |= 0x01;
            }
            if (scan->mode & AT_WIFI_MODE_802_11G) {
                mode |= 0x02;
            }
            if (scan->mode & (AT_WIFI_MODE_802_11N_2_4 | AT_WIFI_MODE_802_11N_5)) {
                mode |= 0x04;
            }
            /* Bit 3 is reserved for 802.11 LR. */
            if (scan->mode & (AT_WIFI_MODE_802_11AX_2_4 | AT_WIFI_MODE_802_11AX_5)) {
                mode |= AT_WIFI_PROTO_AX;
            }
            if (scan->mode & AT_WIFI_MODE_802_11A) {
                mode |= 0x20;
            }
            if (scan->mode & (AT_WIFI_MODE_802_11AC_2_4 | AT_WIFI_MODE_802_11AC_5)) {
                mode |= 0x40;
            }
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", mode);
        }
        if (BIT_ISSET(print_mask, 10)) {
            snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), "%d,", scan->wps != 0);
        }
        if (outbuf[strlen(outbuf)-1] == ',') {
            outbuf[strlen(outbuf)-1] = '\0';
        }
        snprintf(outbuf + strlen(outbuf), sizeof(outbuf) - strlen(outbuf), ")\r\n");
        AT_CMD_RESPONSE(outbuf);
    }
    at_free(p_scan);
    return AT_RESULT_CODE_OK;
}

static int at_scan_wait(at_wifi_mgmr_scan_params_t *scan_cfg, uint32_t timeout_ms)
{
    bool success;

    if (at_wifi_config->wifi_mode != WIFI_STATION_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    if (!g_scan_done) {
        g_scan_done = xQueueCreateStatic(1, sizeof(bool), g_scan_done_status, &g_scan_done_storage);
    }
    /* A timed-out scan still owns its completion event. */
    if (g_scan_pending && xQueueReceive(g_scan_done, &success, 0) != pdTRUE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (!scan_cfg->scan_time_max_ms) {
        scan_cfg->scan_time_max_ms = scan_cfg->passive ? 360 : 120;
    }

    g_scan_pending = true;
    if (at_wifi_mgmr_sta_scan(scan_cfg) != 0) {
        g_scan_pending = false;
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (xQueueReceive(g_scan_done, &success, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_TIMEOUT);
    }
    g_scan_pending = false;
    if (!success) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    return AT_RESULT_CODE_OK;
}

static bool at_scan_claim(void)
{
    taskENTER_CRITICAL();
    bool available = !g_scan_owned;
    if (available) g_scan_owned = true;
    taskEXIT_CRITICAL();
    return available;
}

static void at_scan_release(void)
{
    taskENTER_CRITICAL();
    g_scan_owned = false;
    taskEXIT_CRITICAL();
}

static int at_scan_wifi(at_wifi_mgmr_scan_params_t *scan_cfg)
{
    if (!at_scan_claim()) return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    uint32_t started_at = rtos_now(0);
    int ret = at_scan_wait(scan_cfg, AT_WIFI_SCAN_TIMEOUT_MS);
    if (ret == AT_RESULT_CODE_OK) ret = at_scan_dump(scan_cfg, started_at);
    at_scan_release();
    return ret;
}

#ifdef AT_NET_WEBSERVER
int at_wifi_scan_records(void *env, void (*cb)(void *, const at_wifi_mgmr_scan_item_t *))
{
    if (!at_scan_claim()) return -1;
    at_wifi_mgmr_scan_params_t cfg = { 0 };
    int ret = at_scan_wait(&cfg, 10000) == AT_RESULT_CODE_OK ? at_wifi_mgmr_scan_ap_all(env, cb) : -1;
    at_scan_release();
    return ret;
}
#endif

static int at_setup_cmd_cwlap(int argc, const char **argv)
{
    static const long maximum[] = { UINT8_MAX, 1, 1500, 1500, 0x7FFE, 0x1FFFFFFE };
    static const uint8_t channels_5g[] = {
        36,  40,  44,  48,  52,  56,  60,  64,  100, 104, 108, 112, 116, 120,
        124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165, 169, 173, 177,
    };
    at_wifi_mgmr_scan_params_t scan_cfg = { 0 };
    long numbers[sizeof(maximum) / sizeof(maximum[0])] = { 0 };

    if (argc > 0 && !at_arg_is_null(argv[0])) {
        char ssid[AT_WIFI_MGMR_SSID_LEN + 1];
        AT_CMD_PARSE_STRING(0, ssid, sizeof(ssid));
        scan_cfg.ssid_length = strlen(ssid);
        memcpy(scan_cfg.ssid_array, ssid, scan_cfg.ssid_length);
    }
    if (argc > 1 && !at_arg_is_null(argv[1])) {
        char mac[18];
        AT_CMD_PARSE_STRING(1, mac, sizeof(mac));
        if (mac[0] && get_mac_from_string(mac, scan_cfg.bssid) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        scan_cfg.bssid_set_flag = mac[0] != '\0';
    }

    for (int i = 2; i < argc; i++) {
        long value;

        if (at_arg_is_null(argv[i])) {
            continue;
        }
        if (!at_scan_get_number(argv[i], &value)) {
            at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(i));
            return AT_RESULT_CODE_ERROR;
        }
        if (value < 0 || value > maximum[i - 2] || (i == 2 && value == 0) || (i >= 6 && (value & 1))) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        numbers[i - 2] = value;
    }

    scan_cfg.passive = numbers[1];
    scan_cfg.scan_time_min_ms = scan_cfg.passive ? 0 : numbers[2];
    scan_cfg.scan_time_max_ms = numbers[3];
    if (argc > 5 && !at_arg_is_null(argv[5]) && scan_cfg.scan_time_min_ms > scan_cfg.scan_time_max_ms) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (numbers[0]) {
        scan_cfg.channels[scan_cfg.channels_cnt++] = numbers[0];
    } else {
        for (int channel = 1; channel <= AT_WIFI_SCAN_2G_CHANNELS; channel++) {
            if (BIT_ISSET(numbers[4], channel)) {
                scan_cfg.channels[scan_cfg.channels_cnt++] = channel;
            }
        }
        for (size_t i = 0; i < sizeof(channels_5g); i++) {
            if (BIT_ISSET(numbers[5], i + 1)) {
                scan_cfg.channels[scan_cfg.channels_cnt++] = channels_5g[i];
            }
        }
    }

    return at_scan_wifi(&scan_cfg);
}

static int at_exe_cmd_cwlap(int argc, const char **argv)
{
    at_wifi_mgmr_scan_params_t scan_cfg = { 0 };

    return at_scan_wifi(&scan_cfg);
}

static int at_cwqap(int restore)
{
    if ((at_wifi_config->wifi_mode != WIFI_STATION_MODE) && (at_wifi_config->wifi_mode != WIFI_AP_STA_MODE)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    if (restore != 0 && restore != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (restore == 1) {
        memset(&at_wifi_config->sta_info.ssid, 0, sizeof(at_wifi_config->sta_info.ssid));
        at_config_delete(AT_CONFIG_KEY_WIFI_STA_INFO);
    }

    at_wifi_sta_disconnect();
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwqap(int argc, const char **argv)
{
    int restore;
    AT_CMD_PARSE_NUMBER(0, &restore);
    return at_cwqap(restore);
}

static int at_exe_cmd_cwqap(int argc, const char **argv)
{
    return at_cwqap(0);
}

static int at_start_smartconfig(int type, int auth_floor, const char *key)
{
    if (at_wifi_config->wifi_mode != WIFI_STATION_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    /* SmartConfig start requires SDK provisioning support. */
    int ret = -1;
    /* The SDK must copy the key if it retains it after this call. */
    /* ret = at_wifi_smartconfig_start(type, auth_floor, key); */
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwstartsmart(int argc, const char **argv)
{
    int type;
    int auth_floor = 0;
    char key[16 + 1];

    AT_CMD_PARSE_NUMBER(0, &type);
    if (type < 1 || type > 4) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc > 1 && !at_arg_is_null(argv[1])) {
        AT_CMD_PARSE_NUMBER(1, &auth_floor);
        if (auth_floor < 0 || auth_floor > 17) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (argc > 2) {
        if (type != 4) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        AT_CMD_PARSE_STRING(2, key, sizeof(key));
        if (strlen(key) != sizeof(key) - 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_LENGTH_MISMATCH);
        }
    }

    return at_start_smartconfig(type, auth_floor, argc > 2 ? key : NULL);
}

static int at_exe_cmd_cwstartsmart(int argc, const char **argv)
{
    return at_start_smartconfig(3, 0, NULL); /* Combined provisioning mode. */
}

static int at_exe_cmd_cwstopsmart(int argc, const char **argv)
{
    /* SmartConfig stop requires SDK provisioning support. */
    int ret = -1;
    /* ret = at_wifi_smartconfig_stop(); */
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwdhcp(int argc, const char **argv)
{
    at_report_string("+CWDHCP:%d", at_wifi_config->dhcp_state.byte);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwdhcp(int argc, const char **argv)
{
    int operate, mode;

    AT_CMD_PARSE_NUMBER(0, &operate);
    AT_CMD_PARSE_NUMBER(1, &mode);

    if ((operate != 0 && operate != 1) || mode < 1 || mode > 7) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_wifi_dhcp_set(operate, mode) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_STATE) <= 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif

    return AT_RESULT_CODE_OK;
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_AP
#define AT_WIFI_CWSAP_MAX_CONN 15

static int at_query_cmd_cwsap(int argc, const char **argv)
{
    if (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    char pwd[65];
    uint8_t channel = at_wifi_config->ap_info.channel;

    at_wifi_ap_password_get(pwd);
    if (at_wifi_mgmr_ap_state_get()) {
        at_wifi_mgmr_ap_channel_get(&channel);
    }
    at_report_string("+CWSAP:\"%s\",\"%s\",%d,%d,%d,%d\r\n", at_wifi_config->ap_info.ssid, pwd, channel,
                     at_wifi_config->ap_info.ecn, at_wifi_config->ap_info.max_conn,
                     at_wifi_config->ap_info.ssid_hidden);
    memset(pwd, 0, sizeof(pwd));
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwsap(int argc, const char **argv)
{
    char ssid[33];
    char pwd[65] = { 0 };
    int channel, ecn;
    int max_conn = AT_WIFI_MAX_STA_NUM;
    int ssid_hidden = 0;

    AT_CMD_PARSE_STRING(0, ssid, sizeof(ssid));
    if (!at_arg_is_null(argv[1])) {
        AT_CMD_PARSE_STRING(1, pwd, sizeof(pwd));
    }
    AT_CMD_PARSE_NUMBER(2, &channel);
    AT_CMD_PARSE_NUMBER(3, &ecn);
    if (argc > 4) {
        AT_CMD_PARSE_NUMBER(4, &max_conn);
    }
    if (argc > 5) {
        AT_CMD_PARSE_NUMBER(5, &ssid_hidden);
    }

    if (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    if (ssid[0] == '\0' || channel < 1 || channel > UINT8_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (ecn < AT_WIFI_ENC_OPEN || ecn > AT_WIFI_ENC_WPA2_WPA3_PSK || ecn == 1 || ecn == 5 ||
        (ecn != AT_WIFI_ENC_OPEN && strlen(pwd) < 8)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (max_conn < 1 || (max_conn > AT_WIFI_CWSAP_MAX_CONN && max_conn > AT_WIFI_MAX_STA_NUM)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (ssid_hidden < 0 || ssid_hidden > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_wifi_ap_config_check(channel, ecn, max_conn, ssid_hidden) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    wifi_ap_info previous_info = at_wifi_config->ap_info;
    wifi_secure_credential_t previous_credential = at_wifi_config->ap_credential_cache;
    bool ap_started = at_wifi_mgmr_ap_state_get();

    strlcpy(at_wifi_config->ap_info.ssid, ssid, sizeof(at_wifi_config->ap_info.ssid));
    if (ecn == AT_WIFI_ENC_OPEN) {
        memset(at_wifi_config->ap_info.pwd, 0, sizeof(at_wifi_config->ap_info.pwd));
        memset(&at_wifi_config->ap_credential_cache, 0, sizeof(wifi_secure_credential_t));
    } else {
        at_utils_crypto_get_random_iv(at_wifi_config->ap_credential_cache.iv);
        at_utils_crypto_aes_cbc_encrypt(at_wifi_config->ap_credential_cache.iv, 64, (const uint8_t *)pwd,
                                        at_wifi_config->ap_credential_cache.pwd_encrypted);
        memcpy(at_wifi_config->ap_info.pwd_encrypted, at_wifi_config->ap_credential_cache.pwd_encrypted,
               sizeof(at_wifi_config->ap_info.pwd_encrypted));
    }
    memset(pwd, 0, sizeof(pwd));
    at_wifi_config->ap_info.channel = channel;
    at_wifi_config->ap_info.ecn = ecn;
    at_wifi_config->ap_info.max_conn = max_conn;
    at_wifi_config->ap_info.ssid_hidden = ssid_hidden;

    if (at_wifi_ap_start() != 0) {
        at_wifi_config->ap_info = previous_info;
        at_wifi_config->ap_credential_cache = previous_credential;
        if (ap_started) {
            at_wifi_ap_start();
        }
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && (at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_INFO) <= 0 ||
                      at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_SEC_CRED) <= 0)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif
    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_cwlif(int argc, const char **argv)
{
    int i;
    at_wifi_mgmr_sta_basic_info_t sta_info;
    char ip[20];

    //wifi_mgmr_ap_sta_cnt_get(&sta_cnt);
    for(i = 0; i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_ap_sta_info_get(&sta_info, i);
        if(!sta_info.is_used || (sta_info.sta_idx == 0xef)) {
            continue;
        }

        at_wifi_ap_get_sta_ip(sta_info.sta_mac, ip, sizeof(ip), 1);
        at_report_string("+CWLIF:%s,%02x:%02x:%02x:%02x:%02x:%02x\r\n", ip,
                sta_info.sta_mac[0],
                sta_info.sta_mac[1],
                sta_info.sta_mac[2],
                sta_info.sta_mac[3],
                sta_info.sta_mac[4],
                sta_info.sta_mac[5]);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwqif(int argc, const char **argv)
{
    char mac_string[18];
    uint8_t mac[6];
    int i, sta_index = -1;
    at_wifi_mgmr_sta_basic_info_t sta_info;

    if (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    AT_CMD_PARSE_STRING(0, mac_string, sizeof(mac_string));
    if (get_mac_from_string(mac_string, mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }

    for(i = 0; i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_ap_sta_info_get(&sta_info, i);
        if(!sta_info.is_used || (sta_info.sta_idx == 0xef))
            continue;

        if (memcmp(mac, sta_info.sta_mac, 6) == 0) {
            sta_index = i;
            break;
        }
    }

    if (sta_index == -1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    at_wifi_mgmr_ap_sta_delete(sta_index);
    vTaskDelay(200);
    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_cwqif(int argc, const char **argv)
{
    int i;
    at_wifi_mgmr_sta_basic_info_t sta_info;

    if (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    for(i = 0; i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_ap_sta_info_get(&sta_info, i);
        if(!sta_info.is_used || (sta_info.sta_idx == 0xef)) {
            continue;
        }

        at_wifi_mgmr_ap_sta_delete(sta_info.sta_idx);
    }
    vTaskDelay(200);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipap(int argc, const char **argv)
{
    wifi_ip config;
    ip4_addr_t ipaddr, gwaddr, maskaddr;

    if (at_wifi_ap_ip_get(&config) != 0) {
        config = at_wifi_config->ap_ip;
    }
    ipaddr.addr = config.ip;
    gwaddr.addr = config.gateway;
    maskaddr.addr = config.netmask;

    at_report_string("+CIPAP:%s:\"%s\"\r\n", "ip", ip4addr_ntoa(&ipaddr));
    at_report_string("+CIPAP:%s:\"%s\"\r\n", "gateway", ip4addr_ntoa(&gwaddr));
    at_report_string("+CIPAP:%s:\"%s\"\r\n", "netmask", ip4addr_ntoa(&maskaddr));
#if defined(CONFIG_ATMODULE_NETWORK) && (CONFIG_ATMODULE_NETWORK) && LWIP_IPV6
    at_report_ipv6_addresses("+CIPAP", AT_WIFI_VIF_AP);
#endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipap(int argc, const char **argv)
{
    wifi_ip config;
    int ret = at_parse_ip_config(argc, argv, &config);

    if (ret != AT_RESULT_CODE_OK) {
        return ret;
    }

    if (at_wifi_ap_ip_set(&config) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    at_wifi_config->ap_ip = config;
    if (at->store && (at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_STATE) <= 0 ||
                      at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_IP) <= 0 ||
                      at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_SERVER) <= 0)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_cwdhcps_fail(void)
{
    at_cmd_syslog(AT_CMD_ERROR_CMD_EXEC_FAIL(0));
    at_response_string("\r\nFAIL");
    return AT_RESULT_CODE_PROCESS_DONE;
}

static int at_query_cmd_cwdhcps(int argc, const char **argv)
{
    ip4_addr_t startaddr, stopaddr;
    char start_ip[16];
    char stop_ip[16];

    if (!at_wifi_config->dhcp_state.bit.ap_dhcp) {
        return at_cwdhcps_fail();
    }

    startaddr.addr = (at_wifi_config->ap_ip.ip & at_wifi_config->ap_ip.netmask) | ((uint32_t)at_wifi_config->dhcp_server.start << 24);
    stopaddr.addr = (at_wifi_config->ap_ip.ip & at_wifi_config->ap_ip.netmask) | ((uint32_t)at_wifi_config->dhcp_server.end << 24);
    strlcpy(start_ip, ip4addr_ntoa(&startaddr), sizeof(start_ip));
    strlcpy(stop_ip, ip4addr_ntoa(&stopaddr), sizeof(stop_ip));
    at_report_string("+CWDHCPS:%d,%s,%s", at_wifi_config->dhcp_server.lease_time, start_ip, stop_ip);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwdhcps(int argc, const char **argv)
{
    int enable;
    int lease_time;
    char start_ip[16];
    char stop_ip[16];
    wifi_dhcp_server config;
    uint32_t startaddr, stopaddr;
    uint32_t apaddr, network, broadcast;

    AT_CMD_PARSE_NUMBER(0, &enable);

    if ((enable != 0 && enable != 1) ||
        (enable == 0 && argc != 1) || (enable == 1 && argc != 4)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (enable == 0) {
        at_wifi_dhcp_server_default(&config, at_wifi_config->ap_ip.ip);
    } else {
        AT_CMD_PARSE_NUMBER(1, &lease_time);
        AT_CMD_PARSE_STRING(2, start_ip, sizeof(start_ip));
        AT_CMD_PARSE_STRING(3, stop_ip, sizeof(stop_ip));

        if (lease_time < 1 || lease_time > 2880) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (get_ip_from_string(start_ip, &startaddr) != 0 ||
            get_ip_from_string(stop_ip, &stopaddr) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        if (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE &&
            at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
        }
        if (at_wifi_config->ap_ip.netmask != IP_SET_ADDR(255, 255, 255, 0)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        apaddr = lwip_ntohl(at_wifi_config->ap_ip.ip);
        network = apaddr & 0xFFFFFF00;
        broadcast = network | 0xFF;
        startaddr = lwip_ntohl(startaddr);
        stopaddr = lwip_ntohl(stopaddr);
        if (apaddr == network || apaddr == broadcast || startaddr < network + AT_WIFI_DHCP_START_MIN ||
            stopaddr >= broadcast || startaddr >= stopaddr || stopaddr - startaddr + 1 > 100 ||
            (apaddr >= startaddr && apaddr <= stopaddr)) {
            return at_cwdhcps_fail();
        }

        config.lease_time = lease_time;
        config.start = startaddr & 0xFF;
        config.end = stopaddr & 0xFF;
    }

    if (at_wifi_ap_set_dhcp_config(&config) != 0) {
        return at_cwdhcps_fail();
    }
    at_wifi_config->dhcp_server = config;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_SERVER) <= 0) {
        return at_cwdhcps_fail();
    }
#endif

    return AT_RESULT_CODE_OK;
}
#endif

#ifdef CONFIG_ATMODULE_FULL_FEAT
static int at_query_cmd_cwlapopt(int argc, const char **argv)
{
    at_report_string("+CWLAPOPT:%d,%d,%d,%u,%d\r\n", at_wifi_config->scan_option.sort_enable,
                     at_wifi_config->scan_option.print_mask, at_wifi_config->scan_option.rssi_filter,
                     at_wifi_config->scan_option.authmode_mask, at_wifi_config->scan_option.max_count);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwlapopt(int argc, const char **argv)
{
    static const int minimum[] = { 0, 0, AT_WIFI_SCAN_RSSI_MIN, 0, 1 };
    static const int maximum[] = { 1, AT_WIFI_SCAN_PRINT_MASK_MAX, 40, AT_WIFI_SCAN_AUTH_MASK_MAX, 50 };
    int options[] = { 0, AT_WIFI_SCAN_PRINT_MASK_MAX, AT_WIFI_SCAN_RSSI_MIN, AT_WIFI_SCAN_AUTH_MASK_OMITTED,
                      at_wifi_config->scan_option.max_count };

    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];
        long value;

        if (*arg == '\0' && (i != 3 || argc == 5)) {
            if (i == 3) {
                options[i] = at_wifi_config->scan_option.authmode_mask;
            }
            continue;
        }
        if (!at_scan_get_number(arg, &value)) {
            at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(i));
            return AT_RESULT_CODE_ERROR;
        }
        if (value < minimum[i] || value > maximum[i]) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        options[i] = value;
    }

    at_wifi_config->scan_option = (wifi_scan_option){
        .sort_enable = options[0],
        .print_mask = options[1],
        .rssi_filter = options[2],
        .authmode_mask = options[3],
        .max_count = options[4],
    };
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwstate(int argc, const char **argv)
{
    if (!at_wifi_config) {
        AT_WIFI_CMD_PRINTF("[AT_WIFI_CMD] Error: at_wifi_config is NULL\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    int sta_state = at_wifi_mgmr_state_get();
    const char *ssid = at_wifi_config->sta_info.ssid;
    int state = 0;

    if (sta_state == AT_WIFI_STATE_STA_CONNECTED) {
        ip4_addr_t ipaddr = { 0 };
        at_wifi_sta_ip4_addr_get(&ipaddr.addr, NULL, NULL, NULL);
        state = 1;
        if (!ip4_addr_isany_val(ipaddr)) {
            state = 2;
        }
    } else if (at_wifi_config->connecting_state || sta_state == AT_WIFI_STATE_STA_CONNECTING ||
               sta_state == AT_WIFI_STATE_STA_4WAY_HANDSHAKE || sta_state == AT_WIFI_STATE_STA_GROUP_HANDSHAKE) {
        state = 3;
    } else if (ssid[0]) {
        state = 4;
    }

    at_report_string("+CWSTATE:%d,\"%s\"\r\n", state, ssid);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwreconncfg(int argc, const char **argv)
{
    at_report_string("+CWRECONNCFG:%d,%d\r\n", at_wifi_config->reconn_cfg.interval_second, at_wifi_config->reconn_cfg.repeat_count);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwreconncfg(int argc, const char **argv)
{
    int interval_second, repeat_count;
    int reconnect_now = 0;

    AT_CMD_PARSE_NUMBER(0, &interval_second);
    AT_CMD_PARSE_NUMBER(1, &repeat_count);
    if (argc > 2 && !at_arg_is_null(argv[2])) {
        AT_CMD_PARSE_NUMBER(2, &reconnect_now);
    }

    if ((unsigned int)interval_second > 7200 || (unsigned int)repeat_count > 1000 || (unsigned int)reconnect_now > 1 ||
        (reconnect_now && !interval_second)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    wifi_sta_reconnect config = {
        .interval_second = (uint16_t)interval_second,
        .repeat_count = (uint16_t)repeat_count,
    };
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_config_write(AT_CONFIG_KEY_WIFI_RECONN_CFG, &config, sizeof(config)) != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif
    if (at_wifi_sta_update_reconnect(&config, reconnect_now) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwautoconn(int argc, const char **argv)
{
    at_report_string("+CWAUTOCONN:%d", at_wifi_config->auto_conn);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwautoconn(int argc, const char **argv)
{
    int auto_conn = 0;
    wifi_auto_conn previous;

    AT_CMD_PARSE_NUMBER(0, &auto_conn);
    if (auto_conn != WIFI_AUTOCONN_DISABLE &&
        auto_conn != WIFI_AUTOCONN_ENABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    previous = at_wifi_config->auto_conn;
    at_wifi_config->auto_conn = (wifi_auto_conn)auto_conn;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (at_wifi_config_save(AT_CONFIG_KEY_WIFI_AUTO_CONN) != 1) {
        at_wifi_config->auto_conn = previous;
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#else
    (void)previous;
#endif

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipstamac(int argc, const char **argv)
{
    uint8_t mac[6];

    if (at_wifi_mgmr_sta_mac_get(mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_report_string("+CIPSTAMAC:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipstamac(int argc, const char **argv)
{
    char mac_string[18];
    uint8_t mac[6];
    uint8_t old_mac[6];
    uint8_t ap_mac[6];

    AT_CMD_PARSE_STRING(0, mac_string, sizeof(mac_string));
    if (get_mac_from_string(mac_string, mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }

    if (!mac_is_valid(mac)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_wifi_mgmr_sta_mac_get(old_mac) != 0 ||
        at_wifi_mgmr_ap_mac_get(ap_mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (!mac_pair_is_valid(mac, ap_mac)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_wifi_mgmr_sta_mac_set(mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    memcpy(at_wifi_config->sta_mac.addr, mac, sizeof(mac));
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_MAC) != 1) {
        at_wifi_mgmr_sta_mac_set(old_mac);
        memcpy(at_wifi_config->sta_mac.addr, old_mac, sizeof(old_mac));
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipapmac(int argc, const char **argv)
{
    uint8_t mac[6];

    if (at_wifi_mgmr_ap_mac_get(mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_report_string("+CIPAPMAC:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipapmac(int argc, const char **argv)
{
    char mac_string[18];
    uint8_t mac[6];
    uint8_t old_mac[6];
    uint8_t sta_mac[6];

    AT_CMD_PARSE_STRING(0, mac_string, sizeof(mac_string));
    if (get_mac_from_string(mac_string, mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }

    if (!mac_is_valid(mac)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_wifi_mgmr_ap_mac_get(old_mac) != 0 ||
        at_wifi_mgmr_sta_mac_get(sta_mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (!mac_pair_is_valid(mac, sta_mac)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_wifi_mgmr_ap_mac_set(mac) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    memcpy(at_wifi_config->ap_mac.addr, mac, sizeof(mac));
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_MAC) != 1) {
        at_wifi_mgmr_ap_mac_set(old_mac);
        memcpy(at_wifi_config->ap_mac.addr, old_mac, sizeof(old_mac));
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwapproto(int argc, const char **argv)
{
    wifi_proto proto = at_wifi_config->ap_proto;
    int protocol = (proto.byte & AT_WIFI_PROTO_BGN_MASK) | (proto.bit.ax_mode ? AT_WIFI_PROTO_AX : 0);

    at_report_string("+CWAPPROTO:%d", protocol);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwapproto(int argc, const char **argv)
{
    int protocol;

    AT_CMD_PARSE_NUMBER(0, &protocol);

    if ((unsigned int)protocol > (AT_WIFI_PROTO_BGN_MASK | AT_WIFI_PROTO_LR | AT_WIFI_PROTO_AX)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (protocol & AT_WIFI_PROTO_LR) {
        /* 802.11 LR requires Wi-Fi backend support. */
        return AT_RESULT_CODE_ERROR;
    }

    wifi_proto proto = { .byte = protocol & AT_WIFI_PROTO_BGN_MASK };
    proto.bit.ax_mode = (protocol & AT_WIFI_PROTO_AX) != 0;
    if (at_wifi_mode_set(AT_WIFI_VIF_AP, proto) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_wifi_config->ap_proto = at_wifi_mode_get(AT_WIFI_VIF_AP);
    if (at->store) {
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_PROTO);
    }

    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_ATMODULE_WIFI_STA) || defined(CONFIG_ATMODULE_WIFI_AP)
static int at_query_cmd_cwbandwidth(int argc, const char **argv)
{
#ifdef CONFIG_ATMODULE_WIFI_AP
    at_report_string("+CWBANDWIDTH:1,%d,%d\r\n",
                     at_wifi_config->ap_bandwidth[AT_WIFI_BAND_2G4],
                     at_wifi_config->ap_bandwidth[AT_WIFI_BAND_5G]);
    return AT_RESULT_CODE_OK;
#else
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
#endif
}

static int at_setup_cmd_cwbandwidth(int argc, const char **argv)
{
    int netif, bandwidth_2g;
    int bandwidth_5g = 0;

    AT_CMD_PARSE_NUMBER(0, &netif);
    AT_CMD_PARSE_NUMBER(1, &bandwidth_2g);
    AT_WIFI_PARSE_OPT_NUMBER(2, &bandwidth_5g);

    if (netif < AT_WIFI_VIF_STA || netif > AT_WIFI_VIF_AP || bandwidth_2g < 0 || bandwidth_2g > AT_WIFI_BW_40 ||
        bandwidth_5g < 0 || bandwidth_5g > AT_WIFI_BW_40) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (netif == AT_WIFI_VIF_STA) {
        /* STA bandwidth selection requires driver support. */
        int ret = -1;
        /* ret = at_wifi_sta_bandwidth_set(bandwidth_2g, bandwidth_5g); */
        return ret == 0 ? AT_RESULT_CODE_OK : AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#ifdef CONFIG_ATMODULE_WIFI_AP
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    uint8_t previous_2g = at_wifi_config->ap_bandwidth[AT_WIFI_BAND_2G4];
    uint8_t previous_5g = at_wifi_config->ap_bandwidth[AT_WIFI_BAND_5G];
#endif
    if (at_wifi_ap_bandwidth_set(bandwidth_2g, bandwidth_5g) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (at->store && (bandwidth_2g || bandwidth_5g) &&
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_AP_BANDWIDTH) != 1) {
        at_wifi_ap_bandwidth_set(previous_2g, previous_5g);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif
    return AT_RESULT_CODE_OK;
#else
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
#endif
}
#endif

static int at_query_cmd_cwconfig(int argc, const char **argv)
{
    int listen_interval = AT_WIFI_STA_LISTEN_INTERVAL_MAX ?
                          at_wifi_config->sta_info.listen_interval : 0;

    at_report_string("+CWCONFIG:%d,%d,%d\r\n", at_wifi_config->ap_inactive_time,
                     at_wifi_config->sta_inactive_time, listen_interval);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwconfig(int argc, const char **argv)
{
    int ap_inactive_time = 0, ap_valid = 0;
    int sta_inactive_time = 0, sta_valid = 0;
    int listen_interval = 0, listen_valid = 0;

    AT_CMD_PARSE_OPT_NUMBER(0, &ap_inactive_time, ap_valid);
    AT_CMD_PARSE_OPT_NUMBER(1, &sta_inactive_time, sta_valid);
    AT_CMD_PARSE_OPT_NUMBER(2, &listen_interval, listen_valid);

    if ((ap_valid && (ap_inactive_time < 10 || ap_inactive_time > 3600)) ||
        (sta_valid && (sta_inactive_time < 3 || sta_inactive_time > 600)) ||
        (listen_valid && (listen_interval < 1 || listen_interval > 100))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_wifi_config_set(ap_inactive_time, sta_inactive_time, listen_interval) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwstaproto(int argc, const char **argv)
{
    wifi_proto proto = at_wifi_config->sta_proto;
    int protocol = (proto.byte & AT_WIFI_PROTO_BGN_MASK) | (proto.bit.ax_mode ? AT_WIFI_PROTO_AX : 0);

    at_report_string("+CWSTAPROTO:%d", protocol);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwstaproto(int argc, const char **argv)
{
    int protocol;

    AT_CMD_PARSE_NUMBER(0, &protocol);

    if ((unsigned int)protocol > (AT_WIFI_PROTO_BGN_MASK | AT_WIFI_PROTO_LR | AT_WIFI_PROTO_AX)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (protocol & AT_WIFI_PROTO_LR) {
        /* 802.11 LR requires Wi-Fi backend support. */
        return AT_RESULT_CODE_ERROR;
    }

    wifi_proto proto = { .byte = protocol & AT_WIFI_PROTO_BGN_MASK };
    proto.bit.ax_mode = (protocol & AT_WIFI_PROTO_AX) != 0;
    if (at_wifi_mode_set(AT_WIFI_VIF_STA, proto) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_wifi_config->sta_proto = at_wifi_mode_get(AT_WIFI_VIF_STA);
    if (at->store) {
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_PROTO);
    }

    return AT_RESULT_CODE_OK;
}

int time_info_get(char *buffer, uint32_t buffer_len)
{
    struct timespec timespec = {0,0};
    struct tm *tm_info;
    int offset, len = 0;
#if defined(CONFIG_ANTENNA_NETWORK) && CONFIG_ANTENNA_NETWORK
    at_net_sntp_gettime(&timespec);
#endif
    tm_info = localtime(&timespec.tv_sec);

    offset = strftime(buffer, buffer_len, "%Y-%m-%d:%H:%M:%S", tm_info);
    len += offset;

    len += snprintf(buffer + offset, buffer_len - offset, ".%03ld ", timespec.tv_nsec/1000000);
    return len;
}

static int g_min_pkg_len = 0, g_max_pkg_len = 0;
static void cb_sniffer(uint8_t *payload, uint32_t length, void *arg)
{
    int n, offset = 0;
    uint32_t buffer_len;
    uint8_t *buffer = NULL;

    if (payload != NULL) {
        struct mac_hdr *hdr __attribute__((unused)) = (struct mac_hdr *)payload;
        //TRACE_APP(INF, "%pM %pM %pM %fc SN:%d length = %d", TR_MAC(hdr->addr1.array),
        //          TR_MAC(hdr->addr2.array), TR_MAC(hdr->addr3.array), hdr->fctl, hdr->seq >> 4,
        //          length);
        //fhost_printf("SN:%d length = %d\r\n", hdr->seq >> 4, length);
        if (g_min_pkg_len && length < g_min_pkg_len) {
            return;
        }

        if (g_max_pkg_len && length > g_max_pkg_len) {
            return;
        }
        buffer_len = length * 2 + 30;
        buffer = at_malloc(buffer_len + 64);
        if (!buffer) {
            return;
        }

        n = time_info_get((char *)buffer, 64);
        if (n > 0) {
            offset += n;
        }

        //n = snprintf(buffer, buffer_len, "\r\n+CWMONITOR,%d,%d:", phy_freq_to_channel(0, freq), length);

        for (int i = 0; i < length && offset < (buffer_len + 64) - 2; i++) {
            n = snprintf((char *)buffer + offset, (buffer_len + 64) - offset, "%02x", payload[i]);
            if (n > 0 && n < (buffer_len + 64) - offset) {
                offset += n;
            } else {
                break; // Buffer overflow protection
            }
        }
        n = snprintf((char *)buffer + offset, (buffer_len + 64) - offset, "\r\n");
        if (n > 0 && n < (buffer_len + 64) - offset) {
            offset += n;
        }

        AT_CMD_DATA_SEND(buffer, offset);
        at_free(buffer);
    }
}

static int at_setup_cmd_cwmonitor(int argc, const char **argv)
{
    int channel = 0;
    int enable = 0;
    int min_pkg_len, max_pkg_len;
    uint8_t start_channel, channel_count;
    char country_code[5] = {0};
    int channel_valid = 0;
    int min_pkg_len_valid = 0;
    int max_pkg_len_valid = 0;

    AT_CMD_PARSE_NUMBER(0, &enable);
    AT_CMD_PARSE_OPT_NUMBER(1, &channel, channel_valid);
    AT_CMD_PARSE_OPT_NUMBER(2, &min_pkg_len, min_pkg_len_valid);
    AT_CMD_PARSE_OPT_NUMBER(3, &max_pkg_len, max_pkg_len_valid);

    if (enable < 0 || enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (enable == 0) {
        at_wifi_sniffer_stop();
        return AT_RESULT_CODE_OK;
    }

    if (!channel_valid) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    if (at_wifi_mgmr_get_country(country_code, &start_channel, &channel_count) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    if (channel < start_channel || channel >= start_channel + channel_count) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (min_pkg_len_valid) {
        g_min_pkg_len = min_pkg_len;
    } else {
        g_min_pkg_len = 0;
    }

    if (max_pkg_len_valid) {
        g_max_pkg_len = max_pkg_len;
    } else {
        g_max_pkg_len = 0;
    }

    at_wifi_sniffer_start();
    at_wifi_sniffer_set_channel(channel, cb_sniffer, NULL);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_wps(int argc, const char **argv)
{
    int enable;
    int auth = 0;
    AT_CMD_PARSE_NUMBER(0, &enable);

    if ((enable != 0 && enable != 1) || (enable == 0 && argc != 1)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc == 2) {
        AT_CMD_PARSE_NUMBER(1, &auth);
    }
    if (auth < 0 || auth > 15) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_wifi_config->wifi_mode != WIFI_STATION_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    if (at_wifi_sta_wps_pbc(enable, auth) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mdns(int argc, const char **argv) __attribute__((unused));
static int at_setup_cmd_mdns(int argc, const char **argv)
{
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
}

static int at_query_cmd_cwhostname(int argc, const char **argv)
{
#if LWIP_NETIF_HOSTNAME
#include <lwip/netif.h>
    struct netif *netif = (struct netif *)netif_find("wl1");

    at_report_string("+CWHOSTNAME:%s\r\n", netif_get_hostname(netif));
#endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwhostname(int argc, const char **argv)
{
    char hostname[28];

    AT_CMD_PARSE_STRING(0, hostname, sizeof(hostname));

    strlcpy(at_wifi_config->hostname, hostname, sizeof(at_wifi_config->hostname));
    at_wifi_hostname_set(at_wifi_config->hostname);

    if (at->store) {
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_HOSTNAME);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwcountry(int argc, const char **argv)
{
    char code[3];
    uint8_t start_channel, channel_count;

    if (at_wifi_mgmr_get_country(code, &start_channel, &channel_count) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_report_string("+CWCOUNTRY:%d,\"%s\",%u,%u\r\n",
            at_wifi_config->wifi_country.country_policy,
            code, start_channel, channel_count);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwcountry(int argc, const char **argv)
{
    char code[4];
    int country_policy;
    int start_channel, channel_count;

    AT_CMD_PARSE_NUMBER(0, &country_policy);
    AT_CMD_PARSE_STRING(1, code, sizeof(code));
    AT_CMD_PARSE_NUMBER(2, &start_channel);
    AT_CMD_PARSE_NUMBER(3, &channel_count);

    if (country_policy != AT_WIFI_COUNTRY_POLICY_AUTO && country_policy != AT_WIFI_COUNTRY_POLICY_MANUAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (strlen(code) < 2 || start_channel < 1 || start_channel > 14 ||
        channel_count < 1 || channel_count > 15 - start_channel) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    code[0] = toupper((unsigned char)code[0]);
    code[1] = toupper((unsigned char)code[1]);
    code[2] = '\0';
    if (strcmp(code, "00") == 0) {
        strcpy(code, "WW");
    }

    if (at_wifi_mgmr_set_country(code, start_channel, channel_count) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    strlcpy(at_wifi_config->wifi_country.country_code, code,
            sizeof(at_wifi_config->wifi_country.country_code));
    at_wifi_config->wifi_country.start_channel = start_channel;
    at_wifi_config->wifi_country.channel_num = channel_count;
    at_wifi_mgmr_ieee80211d_enable(country_policy == AT_WIFI_COUNTRY_POLICY_AUTO);
    at_wifi_config->wifi_country.country_policy = (uint8_t)country_policy;
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwevt(int argc, const char **argv)
{
    int enable;
    AT_CMD_PARSE_NUMBER(0, &enable);
    if (enable < 0 || enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    at_wifi_config->wevt_enable = enable;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwevt(int argc, const char **argv)
{
    at_report_string("+CWEVT:%d\r\n", at_wifi_config->wevt_enable);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwcredadd(int argc, const char **argv)
{
    char ssid[33];
    char pwd[65];
    int slot;

    AT_CMD_PARSE_STRING(0, ssid, sizeof(ssid));
    AT_CMD_PARSE_STRING(1, pwd, sizeof(pwd));

    if (strlen(ssid) == 0 || strlen(ssid) > 32) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (strlen(pwd) < 8 || strlen(pwd) > 64) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    slot = save_credential_to_cache(ssid, pwd);
    memset(pwd, 0, sizeof(pwd));
    if (slot == -1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwcreddel(int argc, const char **argv)
{
    char ssid[33];

    AT_CMD_PARSE_STRING(0, ssid, sizeof(ssid));

    if (strlen(ssid) == 0 || strlen(ssid) > 32) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (delete_credential_from_cache(ssid) == -1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwcred(int argc, const char **argv)
{
    for (int i = 0; i < MAX_SECURE_CRED_COUNT; i++) {
        if (at_wifi_config->credential_cache[i].ssid[0] != 0) {
            at_report_string("+CWCRED:\"%s\"\r\n", at_wifi_config->credential_cache[i].ssid);
        }
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwjaps(int argc, const char **argv)
{
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_wifi_sta_provision_busy()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    char ssid[33];
    int slot;
    int ret;
    uint8_t listen_interval = at_wifi_config->sta_info.listen_interval;

    AT_CMD_PARSE_STRING(0, ssid, sizeof(ssid));

    if (strlen(ssid) == 0 || strlen(ssid) > 32) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if ((at_wifi_config->wifi_mode != WIFI_STATION_MODE) &&
        (at_wifi_config->wifi_mode != WIFI_AP_STA_MODE)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }

    slot = find_credential_slot(ssid, NULL);
    if (slot == -1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    memset(&at_wifi_config->sta_info, 0, sizeof(at_wifi_config->sta_info));
    strlcpy(at_wifi_config->sta_info.ssid, ssid, sizeof(at_wifi_config->sta_info.ssid));
    memcpy(at_wifi_config->sta_info.pwd_encrypted,
           at_wifi_config->credential_cache[slot].pwd_encrypted,
           64);
    memcpy(at_wifi_config->sta_info.iv,
           at_wifi_config->credential_cache[slot].iv,
           sizeof(at_wifi_config->sta_info.iv));

    at_wifi_config->sta_info.listen_interval = listen_interval;
    at_wifi_config->sta_info.scan_mode = 1;
    at_wifi_config->sta_info.jap_timeout = 15;
    at_wifi_config->sta_info.pmf = 1;
    at_wifi_config->sta_info.store = 0;

    ret = at_wifi_sta_connect(at_wifi_config->sta_info.jap_timeout * 1000);
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}
#endif

#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
static int at_setup_cmd_cwantenable(int argc, const char **argv)
{
    int dynamic_enable, static_enable;
    int pin_is_vaild = 0, pin = 0;

    AT_CMD_PARSE_NUMBER(0, &dynamic_enable);
    AT_CMD_PARSE_NUMBER(1, &static_enable);
    AT_CMD_PARSE_OPT_NUMBER(2, &pin, pin_is_vaild);

    if (dynamic_enable < 0 || dynamic_enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (static_enable < 0 || static_enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if ((dynamic_enable || static_enable) && pin_is_vaild == 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    at_wifi_config->ant_div.static_ant_div_enable = static_enable;
    at_wifi_config->ant_div.dynamic_ant_div_enable = dynamic_enable;
    at_wifi_config->ant_div.ant_div_pin = pin;

    if (at->store) {
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_ANTDIV);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwantenable(int argc, const char **argv)
{
    at_report_string("+CWANTENABLE:%d,%d,%d\r\n", antenna_hal_is_dynamic_div_enabled(), antenna_hal_is_static_div_enabled(), at_wifi_config->ant_div.ant_div_pin);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cwant(int argc, const char **argv)
{
    int ant_id;
    AT_CMD_PARSE_NUMBER(0, &ant_id);

    if (ant_id < 0 || ant_id > antenna_hal_get_antenna_count()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    antenna_hal_switch_antenna(ant_id);

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwant(int argc, const char **argv)
{
    at_report_string("+CWANT:%d\r\n", antenna_hal_get_current_antenna());
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cwantnum(int argc, const char **argv)
{
    at_report_string("+CWANTNUM:%d\r\n", antenna_hal_get_antenna_count());

    return AT_RESULT_CODE_OK;
}
#endif

static const at_cmd_struct at_wifi_cmd[] = {
    //{"+WIFISP",      NULL, at_query_cmd_wifisp,      at_setup_cmd_wifisp,       NULL,                    1, 1},
#if 0
    {"+CWINIT",       at_query_cmd_cwinit,    at_setup_cmd_cwinit,    NULL,                    1, 1},
#endif
#ifdef CONFIG_ATMODULE_WIFI_STA
    {"+CWNETMODE",    at_query_cmd_cwnetmode,   NULL,                      NULL,                    1, 1},
    {"+CWMODE",       at_query_cmd_cwmode,      at_setup_cmd_cwmode,       NULL,                    1, 2},
    {"+CWJAP",        at_query_cmd_cwjap,       at_setup_cmd_cwjap,        at_exe_cmd_cwjap,        1, 9},
    {"+CWJEAP",       at_query_cmd_cwjeap,      at_setup_cmd_cwjeap,       NULL,                    6, 12},
    {"+CIPSTA",       at_query_cmd_cipsta,      at_setup_cmd_cipsta,       NULL,                    1, 3},
    {"+CWQAP",        NULL,                     at_setup_cmd_cwqap,        at_exe_cmd_cwqap,        1, 1},
    {"+CWLAP",        NULL,                     at_setup_cmd_cwlap,        at_exe_cmd_cwlap,        0, 8,
     .allow_empty_setup = 1},
    {"+CWDHCP",       at_query_cmd_cwdhcp,      at_setup_cmd_cwdhcp,       NULL,                    2, 2},
    {"+CWSTARTSMART", NULL,                     at_setup_cmd_cwstartsmart, at_exe_cmd_cwstartsmart, 1, 3},
    {"+CWSTOPSMART",  NULL,                     NULL,                      at_exe_cmd_cwstopsmart,  0, 0},
#endif
#ifdef CONFIG_ATMODULE_WIFI_AP
    {"+CWSAP",        at_query_cmd_cwsap,       at_setup_cmd_cwsap,        NULL,                    4, 6},
    {"+CWLIF",        NULL,                     NULL,                      at_exe_cmd_cwlif,        0, 0},
    {"+CWQIF",        NULL,                     at_setup_cmd_cwqif,        at_exe_cmd_cwqif,        1, 1},
    {"+CIPAP",        at_query_cmd_cipap,       at_setup_cmd_cipap,        NULL,                    1, 3},
    {"+CWDHCPS",      at_query_cmd_cwdhcps,     at_setup_cmd_cwdhcps,      NULL,                    1, 4},
#endif
#ifdef CONFIG_ATMODULE_FULL_FEAT
    {"+CWHOSTNAME",   at_query_cmd_cwhostname,  at_setup_cmd_cwhostname,   NULL,                    1, 1},
    {"+CWRECONNCFG",  at_query_cmd_cwreconncfg, at_setup_cmd_cwreconncfg,  NULL,                    2, 3},
    {"+CWLAPOPT",     at_query_cmd_cwlapopt,    at_setup_cmd_cwlapopt,     NULL,                    0, 5,
     .allow_empty_setup = 1},
    {"+CWAUTOCONN",   at_query_cmd_cwautoconn,  at_setup_cmd_cwautoconn,   NULL,                    1, 1},
    {"+CWSTATE",      at_query_cmd_cwstate,     NULL,                      NULL,                    0, 0},
    {"+CWSTAPROTO",   at_query_cmd_cwstaproto,  at_setup_cmd_cwstaproto,   NULL,                    1, 1},
    {"+CIPSTAMAC",    at_query_cmd_cipstamac,   at_setup_cmd_cipstamac,    NULL,                    1, 1},
    {"+CWMONITOR",    NULL,                     at_setup_cmd_cwmonitor,    NULL,                    1, 4},
    {"+WPS",          NULL,                     at_setup_cmd_wps,          NULL,                    1, 2},
    {"+CWAPPROTO",    at_query_cmd_cwapproto,   at_setup_cmd_cwapproto,    NULL,                    1, 1},
#if defined(CONFIG_ATMODULE_WIFI_STA) || defined(CONFIG_ATMODULE_WIFI_AP)
    {"+CWBANDWIDTH",  at_query_cmd_cwbandwidth, at_setup_cmd_cwbandwidth,  NULL,                    2, 3},
#endif
    {"+CWCONFIG",     at_query_cmd_cwconfig,    at_setup_cmd_cwconfig,     NULL,                    1, 3},
    {"+CIPAPMAC",     at_query_cmd_cipapmac,    at_setup_cmd_cipapmac,     NULL,                    1, 1},
    {"+CWCOUNTRY",    at_query_cmd_cwcountry,   at_setup_cmd_cwcountry,    NULL,                    4, 4},
    {"+CWEVT",        at_query_cmd_cwevt,       at_setup_cmd_cwevt,        NULL,                    1, 1},
    {"+CWCREDADD",    NULL,                     at_setup_cmd_cwcredadd,    NULL,                    2, 2},
    {"+CWCREDDEL",    NULL,                     at_setup_cmd_cwcreddel,    NULL,                    1, 1},
    {"+CWCRED",       at_query_cmd_cwcred,      NULL,                      NULL,                    0, 0},
    {"+CWJAPS",       NULL,                     at_setup_cmd_cwjaps,       NULL,                    1, 1},
#endif
#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
    {"+CWANTENABLE",  at_query_cmd_cwantenable, at_setup_cmd_cwantenable,  NULL,                    2, 3},
    {"+CWANTNUM",     at_query_cmd_cwantnum,    NULL,                      NULL,                    0, 0},
    {"+CWANT",        at_query_cmd_cwant,       at_setup_cmd_cwant,        NULL,                    1, 1},

#endif
    {NULL, NULL, NULL, NULL, 0, 0},
};

bool at_wifi_cmd_regist(void)
{
    at_wifi_config_init();
#ifdef CONFIG_ATMODULE_NETWORK
    at_eth_config_load();
#endif

#ifdef CONFIG_ATMODULE_WIFI_ANTENNA_CTL
    board_antenna_init(at_wifi_config->ant_div.dynamic_ant_div_enable, at_wifi_config->ant_div.static_ant_div_enable, at_wifi_config->ant_div.ant_div_pin);
#endif
    at_wifi_start();

    at_register_function(at_wifi_config_default, at_wifi_stop);

    if (at_cmd_register(at_wifi_cmd, sizeof(at_wifi_cmd) / sizeof(at_wifi_cmd[0])) != 0) {
        return false;
    }

    return true;
}
