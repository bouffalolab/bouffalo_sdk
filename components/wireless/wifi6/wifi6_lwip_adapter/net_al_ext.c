#include <assert.h>
#include "mac_types.h"
#include "fhost.h"
#include "fhost_api.h"

#include "net_al.h"
#include "net_al_ext.h"

/* forward declaration defined in net_al.c / fhost.c */
int is_sta_netif(struct netif *nif);
#include "platform_al.h"
#include "wifi_mgmr_ext.h"
#include "wifi_mgmr.h"

#include "coexm.h"

#include "lwip/netifapi.h"
#include "lwip/api.h"
#include "lwip/dns.h"
#include "lwip/prot/dhcp.h"
#include "dhcp_server.h"

#ifdef CONFIG_WIFI_GATEWAY
#include <lwip/lwip_napt.h>
#endif

#ifdef CFG_IPV6
#include <lwip/ethip6.h>
#include <lwip/dhcp6.h>
#include <lwip/nd6.h>

static struct netif *sta_ipv6_netif;
static uint8_t sta_ipv6_enabled;
#endif

#include "lwip/tcpip.h"

#ifdef NET_AL_NO_IP
int net_al_ext_set_vif_ip(int fvif_idx, struct net_al_ext_ip_addr_cfg *cfg)
{
    return -1;
}

int net_al_ext_get_vif_ip(int fvif_idx, struct net_al_ext_ip_addr_cfg *cfg)
{
    return -1;
}
int net_al_ext_dhcp_connect(int is_api, uint32_t to_ms)
{
    (void)is_api;
    (void)to_ms;
    return -1;
}
int net_al_ext_dhcp_connect_vif(int fhost_vif_idx, int is_api, uint32_t to_ms)
{
    (void)fhost_vif_idx;
    (void)is_api;
    (void)to_ms;
    return -1;
}
void net_al_ext_dhcp_disconnect_vif(int fhost_vif_idx)
{
    (void)fhost_vif_idx;
}
void net_al_ext_dhcp_disconnect(void)
{
}
int net_dhcpd_start(net_al_if_t net_if, int start, int limit)
{
    return -1
}
#else

static ip4_addr_t saved_ip_addr = {IPADDR_ANY};
static ip4_addr_t saved_ip_mask = {IPADDR_ANY};
static ip4_addr_t saved_ip_gw = {IPADDR_ANY};
static int dhcp_renew_ok = 0;

static uint8_t net_al_ext_sta_band(void)
{
    struct fhost_vif_status vif_status;

    if (fhost_get_vif_status(MGMR_VIF_STA, &vif_status)) {
        return PHY_BAND_MAX;
    }

    if (vif_status.chan.prim20_freq == 0) {
        return PHY_BAND_MAX;
    }

    return vif_status.chan.band;
}

static void net_if_disable_arp_for_us(net_al_if_t net_if)
{
    struct addr_ext ext;
    inet_if_t *nif = (inet_if_t *)net_if;

    netif_get_addr_ext(nif, &ext);
    ext.arp_for_us_disable = 1;
    netif_set_addr_ext(nif, &ext);
}

static void net_if_enable_arp_for_us(net_al_if_t net_if)
{
    struct addr_ext ext;
    inet_if_t *nif = (inet_if_t *)net_if;

    netif_get_addr_ext(nif, &ext);
    ext.arp_for_us_disable = 0;
    netif_set_addr_ext(nif, &ext);
}

static void net_if_set_default(net_al_if_t net_if)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    netifapi_netif_set_default(nif);
}

static bool net_if_ipv4_ready(struct netif *netif)
{
    return netif && netif_is_up(netif) && netif_is_link_up(netif) &&
           !ip4_addr_isany_val(*netif_ip4_addr(netif));
}

static bool net_al_ext_ipv4_subnets_overlap(struct netif *first,
                                            struct netif *second)
{
    uint32_t common_mask;

    if (!net_if_ipv4_ready(first) || !net_if_ipv4_ready(second) ||
        ip4_addr_isany_val(*netif_ip4_netmask(first)) ||
        ip4_addr_isany_val(*netif_ip4_netmask(second)))
        return false;

    /* A valid IPv4 mask intersection is the shorter of the two prefixes. */
    common_mask = ip4_addr_get_u32(netif_ip4_netmask(first)) &
                  ip4_addr_get_u32(netif_ip4_netmask(second));

    return ((ip4_addr_get_u32(netif_ip4_addr(first)) ^
             ip4_addr_get_u32(netif_ip4_addr(second))) & common_mask) == 0;
}

static void net_al_ext_warn_ipv4_subnet_overlap(void)
{
    static bool warning_reported;
    struct netif *sta = fhost_to_net_if(MGMR_VIF_STA);
    struct netif *ap = fhost_to_net_if(MGMR_VIF_AP);
    bool overlap = net_al_ext_ipv4_subnets_overlap(sta, ap);
    char sta_addr[IP4ADDR_STRLEN_MAX];
    char sta_mask[IP4ADDR_STRLEN_MAX];
    char ap_addr[IP4ADDR_STRLEN_MAX];
    char ap_mask[IP4ADDR_STRLEN_MAX];

    if (!overlap) {
        warning_reported = false;
        return;
    }

    if (warning_reported)
        return;

    ip4addr_ntoa_r(netif_ip4_addr(sta), sta_addr, sizeof(sta_addr));
    ip4addr_ntoa_r(netif_ip4_netmask(sta), sta_mask, sizeof(sta_mask));
    ip4addr_ntoa_r(netif_ip4_addr(ap), ap_addr, sizeof(ap_addr));
    ip4addr_ntoa_r(netif_ip4_netmask(ap), ap_mask, sizeof(ap_mask));
    printf("[wifi][WARN] AP_STA_SUBNET_OVERLAP: STA=%s/%s AP=%s/%s; "
           "routing is ambiguous. Use different subnets or bind sockets "
           "to a netif.\r\n",
           sta_addr, sta_mask, ap_addr, ap_mask);
    warning_reported = true;
}

/* Called from the lwIP netif status callback while the TCP/IP core is locked. */
static void net_al_ext_update_default_netif(void)
{
    struct netif *sta = fhost_to_net_if(MGMR_VIF_STA);
    struct netif *ap = fhost_to_net_if(MGMR_VIF_AP);
    struct netif *selected = NULL;

    /* Do not override a usable default interface owned by another subsystem. */
    if (netif_default && netif_default != sta && netif_default != ap &&
        net_if_ipv4_ready(netif_default))
        return;

    if (net_if_ipv4_ready(sta))
        selected = sta;
    else if (net_if_ipv4_ready(ap))
        selected = ap;

    if (netif_default == selected)
        return;

    netif_set_default(selected);
    if (selected)
        printf("[lwip] default netif: %c%c%u\r\n",
               selected->name[0], selected->name[1], selected->num);
    else
        printf("[lwip] default netif cleared\r\n");
}

static void net_if_set_ip(net_al_if_t net_if, uint32_t ip, uint32_t mask, uint32_t gw)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    if (!net_if) {
        return;
    }

    netifapi_netif_set_addr(nif, (const ip4_addr_t *)&ip, (const ip4_addr_t *)&mask,
                   (const ip4_addr_t *)&gw);
}

int net_if_get_ip(net_al_if_t net_if, uint32_t *ip, uint32_t *mask, uint32_t *gw)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    if (!nif) {
        return -1;
    }

    if (ip)
        *ip = netif_ip4_addr(nif)->addr;
    if (mask)
        *mask = netif_ip4_netmask(nif)->addr;
    if (gw)
        *gw = netif_ip4_gw(nif)->addr;

    return 0;
}

struct dhcpc_session {
    uint32_t generation;
    uint32_t cancel_generation;
    rtos_task_handle task;
    bool running;
};

struct dhcp_task_cfg {
    uint8_t fhost_vif_idx;
    uint32_t to_ms;
    uint32_t generation;
    int from_api;
};

static struct dhcpc_session dhcpc_sessions[CFG_VIF_MAX];
static uint32_t default_dns_server;
static bool default_dns_valid;

static uint32_t dhcpc_session_begin(int fhost_vif_idx)
{
    struct dhcpc_session *session = &dhcpc_sessions[fhost_vif_idx];
    uint32_t protect = rtos_protect();
    uint32_t generation = 0;

    if (!session->running) {
        session->generation++;
        if (session->generation == 0)
            session->generation++;
        session->cancel_generation = 0;
        session->task = NULL;
        session->running = true;
        generation = session->generation;
    }

    rtos_unprotect(protect);
    return generation;
}

static bool dhcpc_session_wait_idle(int fhost_vif_idx)
{
    uint32_t start_ms = rtos_now(false);

    while (1) {
        uint32_t protect = rtos_protect();
        bool running = dhcpc_sessions[fhost_vif_idx].running;

        rtos_unprotect(protect);
        if (!running)
            return true;
        if (rtos_now(false) - start_ms >= 500)
            return false;
        rtos_task_suspend(10);
    }
}

static void dhcpc_session_set_task(int fhost_vif_idx, uint32_t generation,
                                   rtos_task_handle task)
{
    struct dhcpc_session *session = &dhcpc_sessions[fhost_vif_idx];
    uint32_t protect = rtos_protect();

    if (session->running && session->generation == generation)
        session->task = task;

    rtos_unprotect(protect);
}

static void dhcpc_session_cancel(int fhost_vif_idx)
{
    struct dhcpc_session *session = &dhcpc_sessions[fhost_vif_idx];
    uint32_t protect = rtos_protect();

    if (session->running)
        session->cancel_generation = session->generation;

    rtos_unprotect(protect);
}

static bool dhcpc_session_cancelled(int fhost_vif_idx, uint32_t generation)
{
    struct dhcpc_session *session = &dhcpc_sessions[fhost_vif_idx];
    uint32_t protect = rtos_protect();
    bool cancelled = session->running &&
                     session->generation == generation &&
                     session->cancel_generation == generation;

    rtos_unprotect(protect);
    return cancelled;
}

static void dhcpc_session_complete(int fhost_vif_idx, uint32_t generation)
{
    struct dhcpc_session *session = &dhcpc_sessions[fhost_vif_idx];
    uint32_t protect = rtos_protect();

    if (session->running && session->generation == generation) {
        session->running = false;
        session->task = NULL;
        if (session->cancel_generation == generation)
            session->cancel_generation = 0;
    }

    rtos_unprotect(protect);
}

static int net_dhcp_start(net_al_if_t net_if)
{
    #if LWIP_IPV4 && LWIP_DHCP
    if (netifapi_dhcp_start(net_if) ==  ERR_OK)
        return 0;
    #endif //LWIP_IPV4 && LWIP_DHCP
    return -1;
}

static void net_dhcp_stop(net_al_if_t net_if)
{
    #if LWIP_IPV4 && LWIP_DHCP
    netifapi_dhcp_stop(net_if);
    #endif //LWIP_IPV4 && LWIP_DHCP
}

static int net_dhcp_release(net_al_if_t net_if)
{
    #if LWIP_IPV4 && LWIP_DHCP
    if (netifapi_dhcp_release(net_if) ==  ERR_OK)
        return 0;
    #endif //LWIP_IPV4 && LWIP_DHCP
    return -1;
}

static int net_dhcp_address_obtained(net_al_if_t net_if)
{
    #if LWIP_IPV4 && LWIP_DHCP
    if (dhcp_supplied_address(net_if))
        return 0;
    #endif //LWIP_IPV4 && LWIP_DHCP
    return -1;
}

static int net_set_dns(uint32_t dns_server)
{
    #if LWIP_DNS
    ip_addr_t ip;
    ip_addr_set_ip4_u32_val(ip, dns_server);
    dns_setserver(0, &ip);
    return 0;
    #else
    return -1;
    #endif
}

static int net_get_dns(uint32_t *dns_server)
{
    #if LWIP_DNS
    const ip_addr_t *ip;

    if (dns_server == NULL)
        return -1;

    ip = dns_getserver(0);
    *dns_server = ip_addr_get_ip4_u32(ip);
    return 0;
    #else
    return -1;
    #endif
}

static void net_dns_cache_default(void)
{
    uint32_t dns_server;

    if (!net_get_dns(&dns_server)) {
        uint32_t protect = rtos_protect();

        default_dns_server = dns_server;
        default_dns_valid = true;
        rtos_unprotect(protect);
    }
}

static void net_dns_restore_default(void)
{
    uint32_t protect = rtos_protect();
    uint32_t dns_server = default_dns_server;
    bool valid = default_dns_valid;

    rtos_unprotect(protect);
    if (valid)
        net_set_dns(dns_server);
}

static int fhost_dhcp_stop(net_al_if_t net_if)
{
    // Release DHCP lease
    if (!net_dhcp_address_obtained(net_if))
    {
        if (net_dhcp_release(net_if))
        {
            printf("Failed to release DHCP");
            return -1;
        }

        printf("IP released");
    }

    // Stop DHCP
    net_dhcp_stop(net_if);

    return 0;
}

static int net_quick_dhcp_restore(net_al_if_t net_if);

static int fhost_dhcp_start(int fvif_idx, net_al_if_t net_if, uint32_t to_ms,
                            uint32_t from_api, uint32_t generation)
{
    coex_protect_acquire_result_t coex_prot_result;
    uint32_t start_ms;
    bool coex_prot_acquired = false;
    uint8_t coex_prot_band = net_al_ext_sta_band();
    int ret = 0;
    int dhcp_renew = 0;

    coex_prot_result = coex_protect_acquire(COEX_PROT_DHCP,
                                             coex_prot_band);
    if (coex_prot_result == COEX_PROTECT_ACQUIRE_ERROR) {
        return DHCPC_START_FAILED;
    }
    coex_prot_acquired = coex_prot_result == COEX_PROTECT_ACQUIRED;

    if (dhcpc_session_cancelled(fvif_idx, generation)) {
        ret = DHCPC_START_ABORT;
        goto out;
    }

    // Run DHCP client
    if (!from_api && wifiMgmr.sta_connect_param.quick_connect) {
        dhcp_renew_ok = 0;
        dhcp_renew = net_quick_dhcp_restore(net_if);
    } else {
        if (net_dhcp_start(net_if))
        {
            printf("Failed to start DHCP");
            ret = DHCPC_START_FAILED;
            goto out;
        }
    }

    assert((unsigned int)fvif_idx < CFG_VIF_MAX);
    start_ms = rtos_now(false);
    while ((dhcp_renew ? (!dhcp_renew_ok) : (net_dhcp_address_obtained(net_if))) &&
          (rtos_now(false) - start_ms < to_ms) &&
          !dhcpc_session_cancelled(fvif_idx, generation))
    {
        rtos_task_suspend(dhcp_renew ? 50 : 100);
    }

    if (dhcpc_session_cancelled(fvif_idx, generation)) {
        fhost_dhcp_stop(net_if);
        ret = DHCPC_START_ABORT;
        goto out;
    }

    if (dhcp_renew ? (!dhcp_renew_ok) : (net_dhcp_address_obtained(net_if)))
    {
        printf("DHCP start timeout");
        fhost_dhcp_stop(net_if);
        ret = DHCPC_START_TIMEOUT;
        goto out;
    }

out:
    if (coex_prot_acquired) {
        if (coex_protect_release(COEX_PROT_DHCP, coex_prot_band) != 0 &&
            ret == 0) {
            ret = DHCPC_START_FAILED;
        }
    }

    return ret;
}

static int net_al_ext_set_vif_ip_internal(
    int fvif_idx, struct net_al_ext_ip_addr_cfg *cfg,
    uint32_t session_generation)
{
    int ret = 0;
    bool owns_session = false;
    net_al_if_t net_if;
    struct fhost_vif_status vif_status;
    int vif_type = VIF_UNKNOWN;

    if ((unsigned int)fvif_idx >= CFG_VIF_MAX || !cfg)
        return -1;

    net_if = fhost_to_net_if(fvif_idx);
    assert(net_if);

    if (cfg->default_output) {
        net_if_set_default(net_if);
        net_dns_cache_default();
    }

    if (!fhost_get_vif_status(fvif_idx, &vif_status))
        vif_type = vif_status.type;

    if (VIF_UNKNOWN == vif_type) {
        if (MGMR_VIF_AP == fvif_idx)
            vif_type = VIF_AP;
        else if (MGMR_VIF_STA == fvif_idx)
            vif_type = VIF_STA;
    }

    if (VIF_AP == vif_type)
    {
        switch (cfg->mode)
        {
        case IP_ADDR_NONE:
            // clear current IP address
            net_if_set_ip(net_if, 0, 0, 0);
            return 0;
        case IP_ADDR_STATIC_IPV4:
            // To be safe
            net_if_set_ip(net_if, cfg->ipv4.addr, cfg->ipv4.mask, cfg->ipv4.gw);
            if (cfg->default_output && cfg->ipv4.dns)
                net_set_dns(cfg->ipv4.dns);
            else if (cfg->default_output)
                net_get_dns(&cfg->ipv4.dns);
            if (cfg->default_output)
                net_dns_cache_default();
            break;
        default:
            return VIF_MODE_ERR;
        }
    }
    else if (VIF_STA == vif_type)
    {
        switch (cfg->mode)
        {
        case IP_ADDR_NONE:
            // clear current IP address
            dhcpc_session_cancel(fvif_idx);
            fhost_dhcp_stop(net_if);
            net_if_set_ip(net_if, 0, 0, 0);
            return 0;
        case IP_ADDR_STATIC_IPV4:
            // To be safe
            dhcpc_session_cancel(fvif_idx);
            net_if_enable_arp_for_us(net_if);
            fhost_dhcp_stop(net_if);
            net_if_set_ip(net_if, cfg->ipv4.addr, cfg->ipv4.mask, cfg->ipv4.gw);
            if (cfg->default_output && cfg->ipv4.dns)
                net_set_dns(cfg->ipv4.dns);
            else if (cfg->default_output)
                net_get_dns(&cfg->ipv4.dns);
            if (cfg->default_output)
                net_dns_cache_default();
            break;
        case IP_ADDR_DHCP_CLIENT:
            if (!session_generation) {
                if (!dhcpc_session_wait_idle(fvif_idx))
                    return DHCPC_START_FAILED;
                session_generation = dhcpc_session_begin(fvif_idx);
                if (!session_generation)
                    return DHCPC_START_FAILED;
                owns_session = true;
            }
            ret = fhost_dhcp_start(fvif_idx, net_if, cfg->dhcp.to_ms,
                                   cfg->dhcp.from_api, session_generation);
            if (owns_session)
                dhcpc_session_complete(fvif_idx, session_generation);
            if (ret)
                return ret;
            net_if_get_ip(net_if, &(cfg->ipv4.addr), &(cfg->ipv4.mask), &(cfg->ipv4.gw));
            if (cfg->default_output)
                net_get_dns(&cfg->ipv4.dns);
            else
                cfg->ipv4.dns = 0;
            printf("{FVIF-%d} ip=I4 gw=I4", fvif_idx);
            break;
        default:
            return VIF_MODE_ERR;
        }
    }
    else
    {
        printf("wrong vif mode: fvif_idx=%d type=%d", fvif_idx, vif_type);
        return VIF_MODE_ERR;
    }

    return VIF_SET_SUCCESS;
}

int net_al_ext_set_vif_ip(int fvif_idx, struct net_al_ext_ip_addr_cfg *cfg)
{
    return net_al_ext_set_vif_ip_internal(fvif_idx, cfg, 0);
}

int net_al_ext_get_vif_ip(int fvif_idx, struct net_al_ext_ip_addr_cfg *cfg)
{
    net_al_if_t net_if;

    if (fvif_idx >= CFG_VIF_MAX)
        return -1;

    net_if = fhost_to_net_if(fvif_idx);
    if (!net_if)
        return -1;

    if (!net_dhcp_address_obtained(net_if))
        cfg->mode = IP_ADDR_DHCP_CLIENT;
    else
        cfg->mode = IP_ADDR_STATIC_IPV4;

    cfg->default_output = false;

    net_if_get_ip(net_if, &(cfg->ipv4.addr), &(cfg->ipv4.mask), &(cfg->ipv4.gw));
    net_get_dns(&(cfg->ipv4.dns));

    return 0;
}

static int show_ip(uint8_t fhost_vif_idx)
{
    char fmt[] = "[%d] %s: MAC=%02x:%02x:%02x:%02x:%02x:%02x ip=%d.%d.%d.%d/%d %s%s\n";
    char ifname[NET_AL_MAX_IFNAME];
    char *state, *connected;
    struct net_al_ext_ip_addr_cfg ip_cfg;
    const uint8_t *mac_addr;
    struct fhost_vif_status vif_status;

    fhost_get_vif_status(fhost_vif_idx, &vif_status);
    if (fhost_vif_is_up(fhost_vif_idx))
    {
        state = "UP";
        if (vif_status.chan.prim20_freq != 0)
            connected = ",CONNECTED";
        else
            connected = "";
    }
    else
    {
        state = "DOWN";
        connected = "";
    }
    mac_addr = net_if_get_mac_addr(fhost_to_net_if(fhost_vif_idx));

    if (fhost_vif_name(fhost_vif_idx, ifname, NET_AL_MAX_IFNAME) < 0)
        return -1;


    if (net_al_ext_get_vif_ip(fhost_vif_idx, &ip_cfg))
        return -1;

    /* Calculate subnet mask bits by counting all 1s in the mask */
    uint32_t mask = ip_cfg.ipv4.mask;
    int mask_bits = 0;
    while (mask) {
        mask_bits += (mask & 1);
        mask >>= 1;
    }

    printf(fmt, fhost_vif_idx, ifname,
                mac_addr[0], mac_addr[1], mac_addr[2],
                mac_addr[3], mac_addr[4], mac_addr[5],
                ip_cfg.ipv4.addr & 0xff, (ip_cfg.ipv4.addr >> 8) & 0xff,
                (ip_cfg.ipv4.addr >> 16) & 0xff, (ip_cfg.ipv4.addr >> 24) & 0xff,
                mask_bits, state, connected);
    return 0;
}

static int wifi_sta_dhcpc_start(uint8_t fhost_vif_idx, uint32_t to_ms,
                                int from_api, uint32_t generation)
{
    struct net_al_ext_ip_addr_cfg ip_cfg;
    bool dhcp_timeout_event_only = wifiMgmr.sta_connect_param.dhcp_timeout_event_only ? true : false;
    ip_cfg.mode = IP_ADDR_DHCP_CLIENT;
    ip_cfg.default_output = (fhost_vif_idx == MGMR_VIF_STA);
    if (to_ms == 0) {
        to_ms = WIFI_STA_DHCPC_TIMEOUT_MS_DEFAULT;
    }
    ip_cfg.dhcp.to_ms = to_ms;
    ip_cfg.dhcp.from_api = from_api;
    int ret = 0;

    ret = net_al_ext_set_vif_ip_internal(fhost_vif_idx, &ip_cfg, generation);
    if (ret)
    {
        if (fhost_vif_idx != MGMR_VIF_STA) {
            printf("p2p dhcpc failed on vif %u, ret is %d\n",
                   fhost_vif_idx, ret);
            return -1;
        }

        if (ret != DHCPC_START_ABORT) {
            if (ret == DHCPC_START_TIMEOUT) {
                printf("dhcpc obtain ip failed\n");
                if (dhcp_timeout_event_only) {
                    platform_post_event(EV_WIFI, CODE_WIFI_ON_GOT_IP_TIMEOUT, 0);
                } else {
                    if (!wifiMgmr.disable_autoreconnect) {
                        wifi_mgmr_sta_connect(&wifiMgmr.sta_connect_param);
                    } else {
                        wifi_sta_disconnect();
                    }
                }
            } else {
                printf("dhcpc start error, ret is %d\n", ret);
                if (!dhcp_timeout_event_only) {
                    if (!wifiMgmr.disable_autoreconnect) {
                        wifi_mgmr_sta_connect(&wifiMgmr.sta_connect_param);
                    } else {
                        wifi_sta_disconnect();
                    }
                }
            }
        } else {
            printf("dhcpc start abort\n");
            platform_post_event(EV_WIFI, CODE_WIFI_ON_GOT_IP_ABORT, 0);
        }

        // always clear saved_ip_addr
        ip4_addr_set_any(&saved_ip_addr);
        ip4_addr_set_any(&saved_ip_mask);
        ip4_addr_set_any(&saved_ip_gw);
        return -1;
    }

    show_ip(fhost_vif_idx);
#ifdef CONFIG_MACSW_P2P
    if (fhost_vif_idx != MGMR_VIF_STA)
        platform_post_event(EV_WIFI, CODE_WIFI_ON_P2P_GOT_IP,
                            fhost_vif_idx);
#endif
    if(!from_api && (wifi_mgmr_sta_connect_params_get() & LOW_RATE_CONNECT)) {
        wifi_mgmr_rate_config_sta(0xFFFF);
    }
    return 0;
}

static RTOS_TASK_FCT(fhost_wpa_connected_task) {
    struct dhcp_task_cfg *cfg = (struct dhcp_task_cfg *)env;
    uint8_t fhost_vif_idx = cfg ? cfg->fhost_vif_idx : MGMR_VIF_STA;
    uint32_t to_ms = cfg ? cfg->to_ms : WIFI_STA_DHCPC_TIMEOUT_MS_DEFAULT;
    uint32_t generation = cfg ? cfg->generation : 0;
    int dhcp_from_api = cfg ? cfg->from_api : 0;

    wifi_sta_dhcpc_start(fhost_vif_idx, to_ms, dhcp_from_api, generation);

    if (cfg)
        rtos_free(cfg);

    dhcpc_session_complete(fhost_vif_idx, generation);

    rtos_task_delete(NULL);
}

static int wifi_sta_dhcpc_stop(uint8_t fhost_vif_idx)
{
    struct net_al_ext_ip_addr_cfg ip_cfg;
    ip_cfg.mode = IP_ADDR_NONE;
    if (net_al_ext_set_vif_ip(fhost_vif_idx, &ip_cfg)) {
        printf("dhcpc stop error\n");
        return -1;
    }
    return 0;
}

int net_al_dhcpd_start(net_al_if_t net_if, int start, int limit)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    netifapi_netif_set_link_up(nif);
    dhcpd_start(net_if, start, limit);

    return 0;
}

int net_al_link_set(net_al_if_t net_if)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    netifapi_netif_set_link_up(nif);

    return 0;
}

int net_al_gw_service_enable(net_al_if_t net_if)
{
#ifdef CONFIG_WIFI_GATEWAY
    struct net_al_ext_ip_addr_cfg ip_cfg;

#ifndef WIFI_GATEWAY_DNS_SERVER
    ip_addr_t back_dns_server;

    net_al_ext_get_vif_ip(MGMR_VIF_STA, &ip_cfg);
    fhost_printf("Reuse STA DNS sever: %08x\n\r", ip_cfg.ipv4.dns);
    dhcpd_add_dns_server(net_if, (const ip_addr_t *)&ip_cfg.ipv4.dns);

    IP_ADDR4(&back_dns_server, 223, 5, 5, 5);
    fhost_printf("Add backup DNS sever: %08x\n\r", ip_addr_get_ip4_u32(&back_dns_server));
    dhcpd_add_dns_server(net_if, (const ip_addr_t *)&back_dns_server);
#endif

    net_al_ext_get_vif_ip(MGMR_VIF_AP, &ip_cfg);
    LOCK_TCPIP_CORE();
    ip_napt_enable(ip_cfg.ipv4.addr, 1);
    UNLOCK_TCPIP_CORE();
#endif

    return 0;
}

int net_al_gw_service_disable(net_al_if_t net_if)
{
#ifdef CONFIG_WIFI_GATEWAY
    struct net_al_ext_ip_addr_cfg ip_cfg;

#ifndef WIFI_GATEWAY_DNS_SERVER
    dhcpd_clear_dns_server(net_if);
#endif
    net_al_ext_get_vif_ip(MGMR_VIF_AP, &ip_cfg);
    LOCK_TCPIP_CORE();
    ip_napt_enable(ip_cfg.ipv4.addr, 0);
    UNLOCK_TCPIP_CORE();
#endif

    return 0;
}

int net_al_dhcpd_stop(net_al_if_t net_if)
{
    if (!net_if) {
        return -1;
    }

    dhcpd_stop_with_netif(net_if);
    return 0;
}

static void qc_callback(struct netif *net_if)
{
    inet_if_t *nif = (inet_if_t *)net_if;

    printf("[quick_connect] dhcp bind ip callback\r\n"
            "  IP: %s\r\n", ip4addr_ntoa(netif_ip4_addr(nif)));
    printf("  MK: %s\r\n", ip4addr_ntoa(netif_ip4_netmask(nif)));
    printf("  GW: %s\r\n", ip4addr_ntoa(netif_ip4_gw(nif)));

    ip4_addr_copy(saved_ip_addr, *netif_ip4_addr(nif));
    ip4_addr_copy(saved_ip_mask, *netif_ip4_netmask(nif));
    ip4_addr_copy(saved_ip_gw, *netif_ip4_gw(nif));
    dhcp_renew_ok = 1;
}

static int net_quick_dhcp_restore(net_al_if_t net_if)
{
    inet_if_t *nif = (inet_if_t *)net_if;
    struct addr_ext ext;

    netifapi_netif_set_default(nif);

    netif_get_addr_ext(nif, &ext);
    ext.dhcp_qc_callback = qc_callback;
    netif_set_addr_ext(nif, &ext);

    if (!ip4_addr_isany_val(saved_ip_addr)) {
        netifapi_netif_set_addr(nif, &saved_ip_addr, &saved_ip_mask, &saved_ip_gw);
        // already got ip
        netifapi_dhcp_renew(nif);
        return 1;
    } else {
        /* start dhcp */
        netifapi_dhcp_start(nif);
        return 0;
    }
}

static void net_quick_dhcp_stop(net_al_if_t net_if)
{
    struct addr_ext ext;
    inet_if_t *nif = (inet_if_t *)net_if;
    struct dhcp *dhcp;

    dhcp = netif_dhcp_data(nif);

    netif_get_addr_ext(nif, &ext);
    ext.dhcp_qc_callback = NULL;
    netif_set_addr_ext(nif, &ext);

    if(dhcp) {
        // stop dhcp timer
        dhcp->state = DHCP_STATE_OFF;
        dhcp->request_timeout = 0;
    }
}

#ifdef CFG_IPV6
static err_t net_al_enable_ipv6_core(struct netif *netif)
{
    err_t err;

    LWIP_ASSERT_CORE_LOCKED();

    if (sta_ipv6_enabled && sta_ipv6_netif == netif) {
        u8_t state = netif_ip6_addr_state(netif, 0);

        if (ip6_addr_isduplicated(state)) {
            return ERR_USE;
        }
        if (!ip6_addr_isinvalid(state)) {
            return ERR_OK;
        }

        /* Recover explicit state after netif reinitialization or external
         * IPv6 teardown, then perform a real 0 -> 1 transition below. */
        sta_ipv6_enabled = 0;
        sta_ipv6_netif = NULL;
    }
    if (netif->hwaddr_len < 6) {
        return ERR_VAL;
    }

    /* A replaced STA netif starts a new explicit enable lifecycle. */
    sta_ipv6_enabled = 0;
    sta_ipv6_netif = NULL;

#if LWIP_IPV6_MLD
    netif_set_flags(netif, NETIF_FLAG_MLD6);
#endif
    netif_create_ip6_linklocal_address(netif, 1);
#if LWIP_IPV6_AUTOCONFIG
    netif_set_ip6_autoconfig_enabled(netif, 1);
#endif

#if LWIP_IPV6_DHCP6
    err = dhcp6_enable_stateless(netif);
    if (err != ERR_OK) {
        netif_ip6_disable(netif);
        return err;
    }
#else
    err = ERR_OK;
#endif

    sta_ipv6_netif = netif;
    sta_ipv6_enabled = 1;
    nd6_restart_netif(netif);

    return err;
}

static err_t net_al_disable_ipv6_core(struct netif *netif)
{
    LWIP_ASSERT_CORE_LOCKED();

    netif_ip6_disable(netif);
    sta_ipv6_enabled = 0;
    sta_ipv6_netif = NULL;

    return ERR_OK;
}

static err_t net_al_create_ip6_linklocal_address(int ipv6_enable)
{
    struct netif *netif = fhost_to_net_if(MGMR_VIF_STA);

    if (ipv6_enable != 0 && ipv6_enable != 1) {
        return ERR_ARG;
    }
    if (netif == NULL) {
        printf("Fail to get netif.\r\n");
        return ERR_IF;
    }

    return netifapi_netif_common(netif, NULL,
            ipv6_enable ? net_al_enable_ipv6_core :
                          net_al_disable_ipv6_core);
}
#endif

int net_al_ext_dhcp_connect_vif(int fhost_vif_idx, int is_api, uint32_t to_ms)
{
    net_al_if_t net_if;
    struct dhcp_task_cfg *cfg;
    rtos_task_handle task = NULL;
    uint32_t generation;

#if !LWIP_TCPIP_CORE_LOCKING
    #error To do add netif msg call
#endif
    if ((unsigned int)fhost_vif_idx >= CFG_VIF_MAX)
        return -1;

    net_if = fhost_to_net_if(fhost_vif_idx);
    if (!net_if)
        return -1;

    if (wifiMgmr.sta_connect_param.use_dhcp || is_api) {
        if (!dhcpc_session_wait_idle(fhost_vif_idx)) {
            printf("already dhcping ...\n");
            return -1;
        }

        if (to_ms == 0) {
            to_ms = WIFI_STA_DHCPC_TIMEOUT_MS_DEFAULT;
        }
        cfg = rtos_malloc(sizeof(*cfg));
        if (!cfg)
            return -2;
        cfg->fhost_vif_idx = fhost_vif_idx;
        cfg->to_ms = to_ms;
        cfg->from_api = is_api;
        generation = dhcpc_session_begin(fhost_vif_idx);
        if (!generation) {
            rtos_free(cfg);
            return -1;
        }
        cfg->generation = generation;

        /* disable arp */
        net_if_disable_arp_for_us(net_if);

        /* start dhcp */
        printf("start dhcping on vif %d ... \r\n", fhost_vif_idx);
        if (rtos_task_create(fhost_wpa_connected_task,
                            fhost_vif_idx == MGMR_VIF_STA ?
                            "wifi_dhcpc" : "wifi_dhcpc_p2p",
                            WPA_CONNECTED_TASK, 512, cfg, fhost_wpa_priority, &task)) {
            printf("start dhcping failed\n");
            rtos_free(cfg);
            dhcpc_session_complete(fhost_vif_idx, generation);
            return -2;
        }
        dhcpc_session_set_task(fhost_vif_idx, generation, task);

        return 0;
    }

#ifdef CFG_IPV6
#if !IPV6_TIMER_PRECISE_NEEDED
    (void)net_al_create_ip6_linklocal_address(1);
#endif
#endif
    return -3;
}

int net_al_ext_dhcp_connect(int is_api, uint32_t to_ms)
{
    return net_al_ext_dhcp_connect_vif(MGMR_VIF_STA, is_api, to_ms);
}

int net_al_set_ipv6_enable(int enable)
{
#ifdef CFG_IPV6
    return (int)net_al_create_ip6_linklocal_address(enable);
#else
    (void)enable;
    return -1;
#endif

}

void net_al_ext_dhcp_disconnect(void)
{
    net_al_ext_dhcp_disconnect_vif(MGMR_VIF_STA);
}

void net_al_ext_dhcp_disconnect_vif(int fhost_vif_idx)
{
    if (fhost_vif_idx < 0 || fhost_vif_idx >= CFG_VIF_MAX)
        return;

    dhcpc_session_cancel(fhost_vif_idx);

    if (fhost_vif_idx == MGMR_VIF_STA) {
        if (!wifiMgmr.sta_connect_param.use_dhcp)
            return;
        if (wifiMgmr.sta_connect_param.quick_connect) {
            net_al_if_t netif = fhost_to_net_if(MGMR_VIF_STA);
            net_quick_dhcp_stop(netif);
        } else {
            wifi_sta_dhcpc_stop(MGMR_VIF_STA);
        }
    } else {
        wifi_sta_dhcpc_stop(fhost_vif_idx);
    }
}

void net_al_ext_netif_status_callback(struct netif *netif)
{
    static ip4_addr_t old_addr;

    net_al_ext_update_default_netif();
    if (netif == netif_default)
        net_dns_cache_default();
    else
        net_dns_restore_default();
    net_al_ext_warn_ipv4_subnet_overlap();

    if (!is_sta_netif(netif))
        return;

    printf("[lwip] netif status callback\r\n");
    if (ip4_addr_cmp((&old_addr), netif_ip4_addr(netif)) == 0) {
        if (ip4_addr_isany(netif_ip4_addr(netif))) {
            platform_post_event(EV_WIFI, CODE_WIFI_ON_LOST_IP, 0);
        } else if (netif_is_flag_set(netif, NETIF_FLAG_UP)){
            platform_post_event(EV_WIFI, CODE_WIFI_ON_GOT_IP, 0);
        }
    }
    ip4_addr_copy(old_addr, *netif_ip4_addr(netif));

#ifdef CFG_IPV6
    static uint8_t old_state[LWIP_IPV6_NUM_ADDRESSES];
    uint8_t state;
    for (uint8_t i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        state = netif_ip6_addr_state(netif, i);
        if (ip6_addr_isglobal(netif_ip6_addr(netif, i))) {
            if (state & IP6_ADDR_VALID && !(old_state[i] & IP6_ADDR_VALID)) {
                platform_post_event(EV_WIFI, CODE_WIFI_ON_GOT_IP6, 0);
            } else if (old_state[i] & IP6_ADDR_VALID && !(state & IP6_ADDR_VALID)){
                platform_post_event(EV_WIFI, CODE_WIFI_ON_LOST_IP6, 0);
            }
        }
        old_state[i] = netif_ip6_addr_state(netif, i);
    }
#endif
}
#endif // NET_AL_NO_IP
