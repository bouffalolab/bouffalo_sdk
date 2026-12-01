#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include "lwip/tcpip.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/netif.h"
#include "at_main.h"
#include "at_core.h"
#include "at_config.h"
#include "at_eth.h"
#include "at_wifi_config.h"
#include "utils_hex.h"
#ifdef CONFIG_BSP_LWIP_NETIF_EMAC
#include "lwip_netif_emac.h"
#endif

typedef struct {
    ip4_addr_t ip, gateway, mask;
} eth_ipv4_t;

static struct netif *eth_netif(void)
{
    struct netif *n, *first = NULL;
    NETIF_FOREACH(n) {
        if (n->name[0] == 'e' && n->name[1] == 'x' && n->hwaddr_len == 6 && (!first || n->num < first->num)) {
            first = n;
        }
    }
    return first;
}

static int eth_apply_mac(struct netif *n, const uint8_t mac[6])
{
    struct netif *other;
    if ((mac[0] & 1) || !memcmp(mac, (uint8_t[6]){0}, 6)) return -1;
    NETIF_FOREACH(other) {
        if (other != n && other->hwaddr_len == 6 && !memcmp(mac, other->hwaddr, 6)) return -1;
    }
#ifdef CONFIG_BSP_LWIP_NETIF_EMAC
    lwip_emac_port_ctx_t *ctx = n->state;
    if (!ctx || !ctx->emac_dev || bflb_emac_mac_addr_set(ctx->emac_dev, mac)) return -1;
    memcpy(ctx->cfg.emac_cfg.mac_addr, mac, 6);
    memcpy(n->hwaddr, mac, 6);
#if LWIP_IPV6
    netif_create_ip6_linklocal_address(n, 1);
#endif
    return 0;
#else
    return -1;
#endif
}

int at_eth_mac_get(int argc, const char **argv)
{
    uint8_t mac[6];
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    if (n) memcpy(mac, n->hwaddr, sizeof(mac));
    UNLOCK_TCPIP_CORE();
    if (!n) return AT_RESULT_CODE_ERROR;
    at_report_string("+CIPETHMAC:\"%02x:%02x:%02x:%02x:%02x:%02x\"", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return AT_RESULT_CODE_OK;
}

int at_eth_mac_set(int argc, const char **argv)
{
    char text[18];
    uint8_t mac[6];
    AT_CMD_PARSE_STRING(0, text, sizeof(text));
    if (strlen(text) != 17) return AT_RESULT_CODE_ERROR;
    for (int i = 0; i < 6; i++) {
        if ((i && text[i*3 - 1] != ':') || utils_hex2bin(text+i*3, 2, mac+i, 1) != 1) return AT_RESULT_CODE_ERROR;
    }
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    int ret = n ? eth_apply_mac(n, mac) : -1;
    UNLOCK_TCPIP_CORE();
    if (ret || (at->store && !at_config_write("ETHMAC", mac, sizeof(mac)))) return AT_RESULT_CODE_ERROR;
    return AT_RESULT_CODE_OK;
}

int at_eth_ip_get(int argc, const char **argv)
{
    eth_ipv4_t cfg;
    char text[16];
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    if (n) {
        cfg.ip = *netif_ip4_addr(n);
        cfg.gateway = *netif_ip4_gw(n);
        cfg.mask = *netif_ip4_netmask(n);
    }
    UNLOCK_TCPIP_CORE();
    if (!n) return AT_RESULT_CODE_ERROR;
    at_report_string("+CIPETH:ip:\"%s\"", ip4addr_ntoa_r(&cfg.ip, text, sizeof(text)));
    at_report_string("+CIPETH:gateway:\"%s\"", ip4addr_ntoa_r(&cfg.gateway, text, sizeof(text)));
    at_report_string("+CIPETH:netmask:\"%s\"", ip4addr_ntoa_r(&cfg.mask, text, sizeof(text)));
    return AT_RESULT_CODE_OK;
}

static void eth_apply_ip(struct netif *n, const eth_ipv4_t *cfg)
{
#if LWIP_DHCP
    dhcp_stop(n);
#endif
    netif_set_addr(n, &cfg->ip, &cfg->mask, &cfg->gateway);
}

static bool eth_ip_valid(const eth_ipv4_t *cfg)
{
    return !ip4_addr_isany_val(cfg->ip) && !ip4_addr_ismulticast(&cfg->ip) &&
           cfg->ip.addr != IPADDR_BROADCAST && ip4_addr_netmask_valid(cfg->mask.addr);
}

int at_eth_ip_set(int argc, const char **argv)
{
    eth_ipv4_t cfg;
    char text[16];
    if (!at_wifi_config || (argc != 1 && argc != 3)) return AT_RESULT_CODE_ERROR;
    AT_CMD_PARSE_STRING(0, text, sizeof(text));
    if (!ip4addr_aton(text, &cfg.ip)) return AT_RESULT_CODE_ERROR;
    if (argc == 3) {
        AT_CMD_PARSE_STRING(1, text, sizeof(text));
        if (!ip4addr_aton(text, &cfg.gateway)) return AT_RESULT_CODE_ERROR;
        AT_CMD_PARSE_STRING(2, text, sizeof(text));
        if (!ip4addr_aton(text, &cfg.mask)) return AT_RESULT_CODE_ERROR;
    } else {
        IP4_ADDR(&cfg.mask,255,255,255,0);
        cfg.gateway.addr = (cfg.ip.addr & cfg.mask.addr) | PP_HTONL(1);
    }
    if (!eth_ip_valid(&cfg)) return AT_RESULT_CODE_ERROR;
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    if (n) eth_apply_ip(n, &cfg);
    UNLOCK_TCPIP_CORE();
    if (!n) return AT_RESULT_CODE_ERROR;
    at_wifi_config->dhcp_state.bit.eth_dhcp = 0;
    if (at->store && (!at_config_write("ETHIP", &cfg, sizeof(cfg)) ||
        at_wifi_config_save(AT_CONFIG_KEY_WIFI_DHCP_STATE) <= 0)) return AT_RESULT_CODE_ERROR;
    return AT_RESULT_CODE_OK;
}

int at_eth_dhcp_set(int enabled)
{
    int ret = -1;
#if LWIP_DHCP
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    if (n) {
        if (enabled) ret = dhcp_start(n);
        else {
            dhcp_stop(n);
            ret = 0;
        }
    }
    UNLOCK_TCPIP_CORE();
#endif
    return ret;
}

void at_eth_config_load(void)
{
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    eth_ipv4_t cfg;
    uint8_t mac[6];
    bool has_mac = at_config_read("ETHMAC", mac, sizeof(mac));
    bool has_ip = at_config_read("ETHIP", &cfg, sizeof(cfg)) && eth_ip_valid(&cfg);
    LOCK_TCPIP_CORE();
    struct netif *n = eth_netif();
    if (n) {
        if (has_mac) eth_apply_mac(n, mac);
        if (has_ip && at_wifi_config && !at_wifi_config->dhcp_state.bit.eth_dhcp) eth_apply_ip(n, &cfg);
    }
    UNLOCK_TCPIP_CORE();
#endif
}

#ifdef CONFIG_BSP_LWIP_NETIF_EMAC
void lwip_emac_start_netif_ready(void)
{
    if (at_wifi_config) at_eth_config_load();
}
#endif

void at_eth_config_clear(void)
{
    at_config_delete("ETHMAC");
    at_config_delete("ETHIP");
}
