/**
  ******************************************************************************
  * @file    at_net_config.c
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
#include <lwip/ip_addr.h>
//#ifdef EASYFLASH_ENABLE
#include "lfs_kv.h"
//#endif
#include "at_config.h"
#include "at_main.h"
#include "at_net_main.h"
#include "at_net_config.h"
#include "at_eth.h"
#include "at_net_migrate.h"
#include "at_through.h"
#include "at_pal.h"

net_config *at_net_config = NULL;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
#define AT_SNTP_CLOCK_VERSION 1

typedef struct {
    int64_t utc_ms;
    int16_t timezone;
    uint16_t version;
    uint32_t reserved;
} net_sntp_clock_record;

bool at_net_config_sntp_load(int64_t *utc_ms, int16_t *timezone)
{
    net_sntp_clock_record record;

    if (at_config_read(AT_CONFIG_KEY_SNTP_CLOCK, &record, sizeof(record)) &&
        record.version == AT_SNTP_CLOCK_VERSION &&
        record.utc_ms > 0 && record.utc_ms <= (int64_t)UINT32_MAX * 1000 + 999 &&
        record.timezone >= -1259 && record.timezone <= 1459 &&
        record.timezone % 100 >= -59 && record.timezone % 100 <= 59) {
        *utc_ms = record.utc_ms;
        *timezone = record.timezone;
        return true;
    }
    return false;
}
#endif

int at_net_config_init(void)
{
    int i;

    at_net_config = (net_config *)at_malloc(sizeof(net_config));
    if (at_net_config == NULL) {
        AT_CMD_PRINTF("Failed to allocate memory for at_net_config\r\n");
        return -1;
    }

    memset(at_net_config, 0, sizeof(net_config));
    at_net_config->mux_mode = NET_LINK_SINGLE;
    at_net_config->work_mode = NET_MODE_NORMAL;
    at_net_config->cip_mode = NET_MODE_NORMAL;
    if (!at_config_read(AT_CONFIG_KEY_NET_TCP_OPT, &at_net_config->tcp_opt, sizeof(at_net_config->tcp_opt))) {
        AT_CMD_PRINTF("TCP OPT config read failed, using defaults\r\n");
        for (i = 0; i < sizeof(at_net_config->tcp_opt)/sizeof(net_tcp_opt); i++) {
            at_net_config->tcp_opt[i].so_linger = -1;
            at_net_config->tcp_opt[i].tcp_nodelay = 0;
            at_net_config->tcp_opt[i].so_sndtimeo = 0;
            at_net_config->tcp_opt[i].keep_alive = 0;
        }
    }
    at_net_config->server_maxconn = AT_NET_CLIENT_HANDLE_MAX;
    at_net_config->server_timeout = 0;
    memset(&at_net_config->sntp_cfg, 0, sizeof(net_sntp_cfg));
    at_net_config->sntp_intv.interval = 300;
    at_net_config->ipd_info = NET_IPDINFO_DISABLE_IPPORT;
    at_net_config->wips_enable = 1;
    if (!at_config_read(AT_CONFIG_KEY_NET_RECONN_INTV, &at_net_config->reconn_intv, sizeof(at_net_config->reconn_intv))) {
        AT_CMD_PRINTF("RECONN INTV config read failed, using default\r\n");
        at_net_config->reconn_intv = 1;
    }
    if (!at_config_read(AT_CONFIG_KEY_NET_RECVMODE, &at_net_config->recv_mode, sizeof(at_net_config->recv_mode))) {
        at_net_config->recv_mode = NET_RECV_MODE_ACTIVE;
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    at_net_trans_link_load(&at_net_config->trans_link);
    at_net_ssl_client_conf_load(at_net_config->sslconf);
#endif
    if (at_net_config->trans_link.enable == 1 && !strstr(at_net_config->trans_link.type, "UDP")) {
        at_net_config->tcp_opt[0].keep_alive = at_net_config->trans_link.keep_alive;
    }
    at_net_config->sendl_cfg.report_size = 1024;
    at_net_config->sendl_cfg.transmit_size = AT_THROUGH_MAX_LEN;
    if (!at_config_read(AT_CONFIG_KEY_NET_SSLSCONF, &at_net_config->sslsconf, sizeof(at_net_config->sslsconf))) {
        AT_CMD_PRINTF("SSL Server CONF config read failed\r\n");
    }
    if (!at_config_read(AT_CONFIG_KEY_NET_IPV6_ENABLE, &at_net_config->ipv6_enable, sizeof(at_net_config->ipv6_enable))) {
        AT_CMD_PRINTF("IPV6 ENABLE config read failed, using default\r\n");
        at_net_config->ipv6_enable = 0;
    }
    if (!at_config_read(AT_CONFIG_KEY_NET_DNS, &at_net_config->dns, sizeof(at_net_config->dns))) {
        AT_CMD_PRINTF("DNS config read failed\r\n");
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS1, &at_net_config->dns.dns[0]);
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS2, &at_net_config->dns.dns[1]);
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS3, &at_net_config->dns.dns[2]);
        at_net_config->dns.dns_isset = 0;
    }
    return 0;
}

int at_net_config_save(const char *key)
{
    if (!at_net_config || !key) {
        AT_CMD_PRINTF("Invalid arguments to at_net_config_save\r\n");
        return -1;
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (strcmp(key, AT_CONFIG_KEY_SNTP_CLOCK) == 0) {
        net_sntp_clock_record record = {
            .utc_ms = at_net_config->sntp_clock.utc_ms,
            .timezone = at_net_config->sntp_clock.timezone,
            .version = AT_SNTP_CLOCK_VERSION,
        };

        return at_config_write(key, &record, sizeof(record));
    }
#endif
    if (strcmp(key, AT_CONFIG_KEY_NET_TCP_OPT) == 0)
        return at_config_write(key, &at_net_config->tcp_opt, sizeof(at_net_config->tcp_opt));
    else if (strcmp(key, AT_CONFIG_KEY_NET_RECONN_INTV) == 0)
        return at_config_write(key, &at_net_config->reconn_intv, sizeof(at_net_config->reconn_intv));
    else if (strcmp(key, AT_CONFIG_KEY_NET_TRANS_LINK) == 0)
        return at_config_write(key, &at_net_config->trans_link, sizeof(at_net_config->trans_link));
    else if (strcmp(key, AT_CONFIG_KEY_NET_SSLCONF) == 0)
        return at_config_write(key, &at_net_config->sslconf, sizeof(at_net_config->sslconf));
    else if (strcmp(key, AT_CONFIG_KEY_NET_SSLSCONF) == 0)
        return at_config_write(key, &at_net_config->sslsconf, sizeof(at_net_config->sslsconf));
    else if (strcmp(key, AT_CONFIG_KEY_NET_IPV6_ENABLE) == 0) {
        return at_config_write(key, &at_net_config->ipv6_enable, sizeof(at_net_config->ipv6_enable));
    } else if (strcmp(key, AT_CONFIG_KEY_NET_DNS) == 0) {
        return at_config_write(key, &at_net_config->dns, sizeof(at_net_config->dns));
    } else if (strcmp(key, AT_CONFIG_KEY_NET_RECVMODE) == 0) {
        return at_config_write(key, &at_net_config->recv_mode, sizeof(at_net_config->recv_mode));
    }
        return -1;
}

int at_net_config_default(void)
{
    at_eth_config_clear();
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (at_config_delete(AT_CONFIG_KEY_SNTP_CLOCK) != 1) {
        return -1;
    }
#endif
    lfs_kv_del(AT_CONFIG_KEY_NET_TCP_OPT);
    lfs_kv_del(AT_CONFIG_KEY_NET_RECONN_INTV);
    lfs_kv_del(AT_CONFIG_KEY_NET_TRANS_LINK);
    lfs_kv_del(AT_CONFIG_KEY_NET_SSLCONF);
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    at_config_delete(AT_CONFIG_KEY_LEGACY_TRANS_LINK);
    at_config_delete(AT_CONFIG_KEY_LEGACY_SSLCONF);
#endif
    lfs_kv_del(AT_CONFIG_KEY_NET_SSLSCONF);
    lfs_kv_del(AT_CONFIG_KEY_NET_IPV6_ENABLE);
    lfs_kv_del(AT_CONFIG_KEY_NET_DNS);
    lfs_kv_del(AT_CONFIG_KEY_NET_RECVMODE);
    if (at_net_config) {
        memset(&at_net_config->tcp_opt, 0, sizeof(at_net_config->tcp_opt));
        memset(&at_net_config->reconn_intv, 0, sizeof(at_net_config->reconn_intv));
        memset(&at_net_config->trans_link, 0, sizeof(at_net_config->trans_link));
        memset(&at_net_config->sslconf, 0, sizeof(at_net_config->sslconf));
        memset(&at_net_config->sslsconf, 0, sizeof(at_net_config->sslsconf));
        memset(&at_net_config->ipv6_enable, 0, sizeof(at_net_config->ipv6_enable));
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS1, &at_net_config->dns.dns[0]);
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS2, &at_net_config->dns.dns[1]);
        ipaddr_aton(AT_CONFIG_DEFAULT_DNS3, &at_net_config->dns.dns[2]);
        at_net_config->dns.dns_isset = 0;
        memset(&at_net_config->recv_mode, 0, sizeof(at_net_config->recv_mode));
    }
    return 0;
}
