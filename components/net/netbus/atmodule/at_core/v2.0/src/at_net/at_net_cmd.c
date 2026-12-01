/**
  ******************************************************************************
  * @file    at_net_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
//#include <aos/kernel.h>
//#include <wifi_mgmr_ext.h>
#include <lwip/sys.h>
#include <lwip/netdb.h>
#include <lwip/dns.h>
#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <lwip/prot/dns.h>
//#include <ping.h>
#include <at_net_ping.h>
#include <time.h>
//#include <utils_time.h>
#include <sys/stat.h>
#include "utils_hex.h"

#include "at_main.h"
#include "at_core.h"
#include "at_base_config.h"
#include "at_wifi_config.h"
#include "at_net_main.h"
#include "at_wifi_main.h"
#include "at_net_config.h"
#include "at_config.h"
#include "at_eth.h"
#include "at_net_cmd.h"
#include "at_pal.h"
#ifdef AT_NET_OTA
#include "at_net_ota.h"
#endif
#include "at_through.h"
#if defined(CONFIG_BLUETOOTH_APP)
#include "at_ble_spp.h"
#endif
#include "at_port.h"
#include "assert.h"
#include "wifi_mgmr_ext.h"
#include "at_fs.h"
#include "mbedtls/ssl_ciphersuites.h"
#ifdef CONFIG_BLUETOOTH_APP
#include "at_ble_config.h"
#endif

extern int at_wifi_sta_ip4_addr_get(uint32_t *ip, uint32_t *mask, uint32_t *gw, uint32_t *dns);
extern size_t kfree_size(uint32_t heap_id);
#include "wifi_iperf_status.h"
extern void shell_exe_cmd(uint8_t *cmd, uint16_t len);
#if defined(AT_TRANS_ZEROCOPY) && AT_TRANS_ZEROCOPY
#include "nxspi.h"
#endif
#define AT_NET_CMD_PRINTF printf

#define AT_THROUGHPUT_NOWIFI (0)
#define AT_NET_CIPSTART_TIMEOUT_DEFAULT_MS 0
#define AT_NET_CIPSTART_HOST_MAX_LEN 64

#define AT_NET_CIPSEND_MAX_LEN 8192
#define AT_NET_CIPSENDEX_MAX_LEN 8192

static int at_net_recv_arg_get_number(const char *arg, int *value);

static uint8_t at_net_tx_buffer[
    AT_NET_TX_MAX_LEN > AT_NET_CIPSEND_MAX_LEN ?
    AT_NET_TX_MAX_LEN : AT_NET_CIPSEND_MAX_LEN];

/*static int string_is_valid_ip(char *string)
{
    uint32_t ipaddr;

    ipaddr = ipaddr_addr(string);
    if (ipaddr == IPADDR_NONE || ipaddr == IPADDR_ANY) {
        return 0;
    }

    return 1;
}*/

static int file_exists(const char *path) {
    struct stat st;
    return (path && path[0] && at_fs_stat(path, &st) == 0);
}

typedef struct {
    bool present;
    ip4_addr_t ipv4;
    uint8_t mac[6];
#if LWIP_IPV6
    ip6_addr_t ipv6[LWIP_IPV6_NUM_ADDRESSES];
#endif
} at_cifsr_info_t;

static void at_cifsr_read_netif(at_cifsr_info_t *info, const struct netif *nif)
{
    if (!nif) {
        return;
    }
    info->present = true;
    info->ipv4 = *netif_ip4_addr(nif);
    memcpy(info->mac, nif->hwaddr, sizeof(info->mac));
#if LWIP_IPV6
    for (uint32_t i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        if (ip6_addr_isvalid(netif_ip6_addr_state(nif, i))) {
            ip6_addr_copy(info->ipv6[i], *netif_ip6_addr(nif, i));
        }
    }
#endif
}

static void at_cifsr_report_netif(const char *name, const at_cifsr_info_t *info)
{
    char address[IPADDR_STRLEN_MAX];

    if (!info->present) {
        return;
    }
    at_report_string("+CIFSR:%sIP,\"%s\"\r\n", name, ip4addr_ntoa_r(&info->ipv4, address, sizeof(address)));
#if LWIP_IPV6
    if (at_net_config->ipv6_enable) {
        for (uint32_t i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
            const ip6_addr_t *ipv6 = &info->ipv6[i];
            const char *kind;

            if (ip6_addr_islinklocal(ipv6)) {
                kind = "LL";
            } else if (ip6_addr_isglobal(ipv6)) {
                kind = "GL";
            } else {
                continue;
            }
            at_report_string("+CIFSR:%sIP6%s,\"%s\"\r\n", name, kind,
                             ip6addr_ntoa_r(ipv6, address, sizeof(address)));
        }
    }
#endif
    at_report_string("+CIFSR:%sMAC,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n", name,
                     info->mac[0], info->mac[1], info->mac[2], info->mac[3], info->mac[4], info->mac[5]);
}

static int at_exe_cmd_cifsr(int argc, const char **argv)
{
    at_cifsr_info_t ap = {0}, sta = {0}, eth = {0};
    struct netif *nif, *eth_netif = NULL;

    LOCK_TCPIP_CORE();
    if (at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        at_cifsr_read_netif(&ap, at_wifi_netif_get(AT_WIFI_VIF_AP));
    }
    if (at_wifi_config->wifi_mode == WIFI_STATION_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        at_cifsr_read_netif(&sta, at_wifi_netif_get(AT_WIFI_VIF_STA));
    }
    /* EMAC netifs use "ex"; their numeric suffix also counts Wi-Fi netifs. */
    NETIF_FOREACH(nif) {
        if (nif->name[0] == 'e' && nif->name[1] == 'x' && nif->hwaddr_len == sizeof(eth.mac) &&
            (!eth_netif || nif->num < eth_netif->num)) {
            eth_netif = nif;
        }
    }
    at_cifsr_read_netif(&eth, eth_netif);
    UNLOCK_TCPIP_CORE();

    at_cifsr_report_netif("AP", &ap);
    at_cifsr_report_netif("STA", &sta);
    at_cifsr_report_netif("ETH", &eth);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipv6(int argc, const char **argv)
{
    at_report_string("+CIPV6:%d\r\n", at_net_config->ipv6_enable);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipv6(int argc, const char **argv)
{
    int ipv6 = 0;
#if LWIP_IPV6
    int ret;
#endif

    AT_CMD_PARSE_NUMBER(0, &ipv6);

    if (ipv6 != 0 && ipv6 != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
#if LWIP_IPV6
    ret = wifi_sta_ipv6_enable(ipv6);
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#else
    if (ipv6) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
#endif
    at_net_config->ipv6_enable = ipv6;

    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_IPV6_ENABLE);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipdns(int argc, const char **argv)
{
    const ip_addr_t *dns1, *dns2, *dns3;
    char dns_str1[IPADDR_STRLEN_MAX] = {0};
    char dns_str2[IPADDR_STRLEN_MAX] = {0};
    char dns_str3[IPADDR_STRLEN_MAX] = {0};

    dns1 = dns_getserver(0);
    dns2 = dns_getserver(1);
    dns3 = dns_getserver(2);

    strlcpy(dns_str1, ipaddr_ntoa(dns1), sizeof(dns_str1));
    strlcpy(dns_str2, ipaddr_ntoa(dns2), sizeof(dns_str2));
    strlcpy(dns_str3, ipaddr_ntoa(dns3), sizeof(dns_str3));
    at_report_string("+CIPDNS:%d,\"%s\",\"%s\",\"%s\"\r\n", at_net_config->dns.dns_isset, dns_str1, dns_str2, dns_str3);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipdns(int argc, const char **argv)
{
    char dns_str1[IPADDR_STRLEN_MAX] = {0};
    char dns_str2[IPADDR_STRLEN_MAX] = {0};
    char dns_str3[IPADDR_STRLEN_MAX] = {0};
    int enable;
    int dns1_valid = 0, dns2_valid = 0, dns3_valid = 0;
    ip_addr_t dns1 = {0};
    ip_addr_t dns2 = {0};
    ip_addr_t dns3 = {0};

    ipaddr_aton(AT_CONFIG_DEFAULT_DNS1, &dns1);
    ipaddr_aton(AT_CONFIG_DEFAULT_DNS2, &dns2);
    ipaddr_aton(AT_CONFIG_DEFAULT_DNS3, &dns3);

    AT_CMD_PARSE_NUMBER(0, &enable);
    AT_CMD_PARSE_OPT_STRING(1, dns_str1, sizeof(dns_str1), dns1_valid);
    AT_CMD_PARSE_OPT_STRING(2, dns_str2, sizeof(dns_str2), dns2_valid);
    AT_CMD_PARSE_OPT_STRING(3, dns_str3, sizeof(dns_str3), dns3_valid);

    if (enable < 0 || enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (enable == 0 && argc != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (dns1_valid &&
        (!ipaddr_aton(dns_str1, &dns1) ||
        ip_addr_isany_val(dns1))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if (dns2_valid &&
        (!ipaddr_aton(dns_str2, &dns2) ||
        ip_addr_isany_val(dns2))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    if (dns3_valid &&
        (!ipaddr_aton(dns_str3, &dns3) ||
        ip_addr_isany_val(dns3))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }

    if (ip_addr_cmp(&dns1, &dns2) ||
        ip_addr_cmp(&dns1, &dns3) ||
        ip_addr_cmp(&dns2, &dns3)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    LOCK_TCPIP_CORE();
    at_net_config->dns.dns[0] = dns1;
    at_net_config->dns.dns[1] = dns2;
    at_net_config->dns.dns[2] = dns3;
    at_net_config->dns.dns_isset = enable;

    dns_setserver(0, &at_net_config->dns.dns[0]);
    dns_setserver(1, &at_net_config->dns.dns[1]);
    dns_setserver(2, &at_net_config->dns.dns[2]);
    UNLOCK_TCPIP_CORE();

    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_DNS);
    }
    return AT_RESULT_CODE_OK;
}
#ifndef CONFIG_AT_CIPDOMAIN_MAX_IP
#define CONFIG_AT_CIPDOMAIN_MAX_IP 4
#endif
#define AT_NET_DNS_MAX_ALIASES 8

typedef struct {
    SemaphoreHandle_t sem;
    char hostname[129];
    ip_addr_t addrs[CONFIG_AT_CIPDOMAIN_MAX_IP];
    ip_addr_t servers[DNS_MAX_SERVERS];
    uint8_t addr_count;
    uint8_t dns_addrtype;
    uint8_t refs;
    bool success;
    bool show_all_ip;
} at_cipdomain_query_t;

typedef struct {
    uint8_t query[SIZEOF_DNS_HDR + DNS_MAX_NAME_LENGTH + 5];
    uint8_t reply[512];
    char name[DNS_MAX_NAME_LENGTH];
    char owner[DNS_MAX_NAME_LENGTH];
    char alias[DNS_MAX_NAME_LENGTH];
    char cname[DNS_MAX_NAME_LENGTH];
    uint8_t aliases;
} at_cipdomain_dns_t;

typedef struct {
    TimeOut_t *timeout;
    TickType_t *ticks;
    uint32_t started;
    uint32_t duration;
} at_cipdomain_io_t;

enum {
    AT_CIPDOMAIN_DNS_IGNORE,
    AT_CIPDOMAIN_DNS_DONE,
    AT_CIPDOMAIN_DNS_RETRY,
    AT_CIPDOMAIN_DNS_ALIAS,
    AT_CIPDOMAIN_DNS_TRUNCATED,
};

static uint16_t at_cipdomain_u16(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) | data[1];
}

static int at_cipdomain_read_name(const uint8_t *packet, size_t size, size_t *offset, char *name)
{
    size_t pos = *offset;
    size_t used = 0;
    bool jumped = false;

    for (int steps = 0; steps < DNS_MAX_NAME_LENGTH; steps++) {
        if (pos >= size) {
            return -1;
        }
        uint8_t len = packet[pos++];
        if ((len & 0xc0) == 0xc0) {
            if (pos >= size) {
                return -1;
            }
            size_t target = ((size_t)(len & 0x3f) << 8) | packet[pos++];
            if (target < SIZEOF_DNS_HDR || target >= pos - 2) {
                return -1;
            }
            if (!jumped) {
                *offset = pos;
                jumped = true;
            }
            pos = target;
        } else if (len == 0) {
            if (!jumped) {
                *offset = pos;
            }
            name[used] = '\0';
            return 0;
        } else {
            if ((len & 0xc0) || pos + len > size || used + len + (used != 0) >= DNS_MAX_NAME_LENGTH) {
                return -1;
            }
            if (used) {
                name[used++] = '.';
            }
            for (int i = 0; i < len; i++) {
                if (packet[pos + i] == 0 || packet[pos + i] == '.') {
                    return -1;
                }
            }
            memcpy(name + used, packet + pos, len);
            used += len;
            pos += len;
        }
    }
    return -1;
}

static int at_cipdomain_make_query(at_cipdomain_dns_t *dns, uint16_t type)
{
    struct dns_hdr hdr = {0};
    const char *label = dns->name;
    size_t offset = SIZEOF_DNS_HDR;

    hdr.id = lwip_htons((uint16_t)LWIP_RAND());
    hdr.flags1 = DNS_FLAG1_RD;
    hdr.numquestions = PP_HTONS(1);
    memcpy(dns->query, &hdr, SIZEOF_DNS_HDR);
    while (*label) {
        const char *dot = strchr(label, '.');
        size_t len = dot ? (size_t)(dot - label) : strlen(label);
        if (len == 0 || len > 63 || offset + len + 6 > sizeof(dns->query)) {
            return -AT_SUB_PARA_VALUE_INVALID;
        }
        dns->query[offset++] = len;
        memcpy(dns->query + offset, label, len);
        offset += len;
        label += len;
        if (*label) {
            label++;
        }
    }
    if (offset == SIZEOF_DNS_HDR || offset - SIZEOF_DNS_HDR + 1 > 255) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    dns->query[offset++] = 0;
    dns->query[offset++] = type >> 8;
    dns->query[offset++] = type;
    dns->query[offset++] = 0;
    dns->query[offset++] = DNS_RRCLASS_IN;
    return offset;
}

static int at_cipdomain_parse_reply(at_cipdomain_query_t *ctx, at_cipdomain_dns_t *dns,
                                    const uint8_t *packet, size_t size, uint16_t type)
{
    size_t offset = SIZEOF_DNS_HDR;
    struct dns_hdr hdr;
    int hops = 0;

    if (size < SIZEOF_DNS_HDR || memcmp(packet, dns->query, 2) != 0) {
        return AT_CIPDOMAIN_DNS_IGNORE;
    }
    memcpy(&hdr, packet, SIZEOF_DNS_HDR);
    if (!(hdr.flags1 & DNS_FLAG1_RESPONSE) || (hdr.flags1 & 0x78)) {
        return AT_CIPDOMAIN_DNS_IGNORE;
    }
    if (hdr.flags1 & DNS_FLAG1_TRUNC) {
        return AT_CIPDOMAIN_DNS_TRUNCATED;
    }
    if (hdr.numquestions != PP_HTONS(1) ||
        at_cipdomain_read_name(packet, size, &offset, dns->owner) < 0 ||
        lwip_stricmp(dns->owner, dns->name) != 0 || offset + 4 > size ||
        at_cipdomain_u16(packet + offset) != type ||
        at_cipdomain_u16(packet + offset + 2) != DNS_RRCLASS_IN) {
        return AT_CIPDOMAIN_DNS_IGNORE;
    }
    if (hdr.flags2 & DNS_FLAG2_ERR_MASK) {
        return AT_CIPDOMAIN_DNS_RETRY;
    }
    size_t answers = offset + 4;
    strcpy(dns->alias, dns->name);
    for (;;) {
        uint8_t count = 0;
        dns->cname[0] = '\0';
        offset = answers;
        for (uint16_t i = 0; i < lwip_ntohs(hdr.numanswers); i++) {
            if (at_cipdomain_read_name(packet, size, &offset, dns->owner) < 0 || offset + 10 > size) {
                return AT_CIPDOMAIN_DNS_IGNORE;
            }
            uint16_t rrtype = at_cipdomain_u16(packet + offset);
            uint16_t rrclass = at_cipdomain_u16(packet + offset + 2);
            uint16_t len = at_cipdomain_u16(packet + offset + 8);
            offset += 10;
            if (offset + len > size) {
                return AT_CIPDOMAIN_DNS_IGNORE;
            }
            if (rrclass == DNS_RRCLASS_IN && lwip_stricmp(dns->owner, dns->alias) == 0) {
                if (rrtype == DNS_RRTYPE_CNAME) {
                    size_t end = offset;
                    if (at_cipdomain_read_name(packet, size, &end, dns->owner) < 0 || end != offset + len ||
                        (dns->cname[0] && lwip_stricmp(dns->cname, dns->owner) != 0)) {
                        return AT_CIPDOMAIN_DNS_IGNORE;
                    }
                    strcpy(dns->cname, dns->owner);
                } else if (rrtype == type) {
                    ip_addr_t address;
                    if (type == DNS_RRTYPE_A && len == sizeof(ip4_addr_t)) {
                        ip4_addr_t ipv4;
                        memcpy(&ipv4, packet + offset, sizeof(ipv4));
                        ip_addr_copy_from_ip4(address, ipv4);
#if LWIP_IPV6
                    } else if (type == DNS_RRTYPE_AAAA && len == sizeof(ip6_addr_p_t)) {
                        ip6_addr_p_t ipv6;
                        memcpy(&ipv6, packet + offset, sizeof(ipv6));
                        ip_addr_copy_from_ip6_packed(address, ipv6);
#endif
                    } else {
                        return AT_CIPDOMAIN_DNS_IGNORE;
                    }
                    uint8_t j;
                    for (j = 0; j < count; j++) {
                        if (ip_addr_cmp(&ctx->addrs[j], &address)) {
                            break;
                        }
                    }
                    if (j == count && count < CONFIG_AT_CIPDOMAIN_MAX_IP) {
                        ctx->addrs[count++] = address;
                    }
                }
            }
            offset += len;
        }
        if (count > 0 && !dns->cname[0]) {
            ctx->addr_count = count;
            return AT_CIPDOMAIN_DNS_DONE;
        }
        if (!dns->cname[0]) {
            if (hops > 0) {
                dns->aliases += hops;
                strcpy(dns->name, dns->alias);
                return AT_CIPDOMAIN_DNS_ALIAS;
            }
            return AT_CIPDOMAIN_DNS_RETRY;
        }
        if (count > 0 || lwip_stricmp(dns->alias, dns->cname) == 0 ||
            dns->aliases + ++hops > AT_NET_DNS_MAX_ALIASES) {
            return AT_CIPDOMAIN_DNS_RETRY;
        }
        strcpy(dns->alias, dns->cname);
    }
}

/* Every I/O operation shares the command deadline and this retry's deadline. */
static int at_cipdomain_wait(int fd, bool writing, at_cipdomain_io_t *io)
{
    for (;;) {
        uint32_t elapsed = sys_now() - io->started;
        if (elapsed >= io->duration ||
            (*io->ticks != portMAX_DELAY && xTaskCheckForTimeOut(io->timeout, io->ticks) != pdFALSE)) {
            return -AT_SUB_TIMEOUT;
        }
        uint32_t remaining = io->duration - elapsed;
        if (*io->ticks != portMAX_DELAY) {
            uint32_t budget = ((uint64_t)*io->ticks * 1000 + configTICK_RATE_HZ - 1) / configTICK_RATE_HZ;
            remaining = remaining < budget ? remaining : budget;
        }
        struct timeval timeout = {.tv_sec = remaining / 1000, .tv_usec = (remaining % 1000) * 1000};
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(fd, &ready);
        int ret = select(fd + 1, writing ? NULL : &ready, writing ? &ready : NULL, NULL, &timeout);
        if (ret > 0) {
            return 0;
        }
        if (ret < 0 && errno != EINTR) {
            return -AT_SUB_CMD_EXEC_FAIL;
        }
    }
}

static int at_cipdomain_open(const ip_addr_t *server, bool tcp, at_cipdomain_io_t *io)
{
    struct sockaddr_storage storage = {0};
    struct sockaddr_in *ipv4 = (struct sockaddr_in *)&storage;
    socklen_t size = sizeof(*ipv4);
    int family = AF_INET;

#if LWIP_IPV6
    if (IP_IS_V6(server)) {
        struct sockaddr_in6 *ipv6 = (struct sockaddr_in6 *)&storage;
        family = AF_INET6;
        size = sizeof(*ipv6);
        ipv6->sin6_family = AF_INET6;
        ipv6->sin6_port = lwip_htons(DNS_SERVER_PORT);
        inet6_addr_from_ip6addr(&ipv6->sin6_addr, ip_2_ip6(server));
        ipv6->sin6_scope_id = ip6_addr_zone(ip_2_ip6(server));
    } else
#endif
    {
        ipv4->sin_family = AF_INET;
        ipv4->sin_port = lwip_htons(DNS_SERVER_PORT);
        inet_addr_from_ip4addr(&ipv4->sin_addr, ip_2_ip4(server));
    }
    int fd = socket(family, tcp ? SOCK_STREAM : SOCK_DGRAM, 0);
    if (fd < 0) {
        return -AT_SUB_NO_RESOURCE;
    }
    int ret = -AT_SUB_CMD_EXEC_FAIL;
    int nonblocking = 1;
    if (ioctlsocket(fd, FIONBIO, &nonblocking) >= 0) {
        ret = connect(fd, (struct sockaddr *)&storage, size);
        if (ret < 0 && (errno == EINPROGRESS || errno == EWOULDBLOCK)) {
            ret = at_cipdomain_wait(fd, true, io);
            if (ret == 0) {
                int error = 0;
                socklen_t error_size = sizeof(error);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_size) < 0 || error != 0) {
                    ret = -AT_SUB_CMD_EXEC_FAIL;
                }
            }
        } else if (ret < 0) {
            ret = -AT_SUB_CMD_EXEC_FAIL;
        }
    }
    if (ret < 0) {
        close(fd);
        return ret;
    }
    return fd;
}

static int at_cipdomain_stream(int fd, uint8_t *data, size_t size, bool writing, at_cipdomain_io_t *io)
{
    while (size > 0) {
        int ret = at_cipdomain_wait(fd, writing, io);
        if (ret < 0) {
            return ret;
        }
        ret = writing ? send(fd, data, size, 0) : recv(fd, data, size, 0);
        if (ret < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            continue;
        }
        if (ret <= 0) {
            return -AT_SUB_CMD_EXEC_FAIL;
        }
        data += ret;
        size -= ret;
    }
    return 0;
}

static int at_cipdomain_exchange(at_cipdomain_query_t *ctx, at_cipdomain_dns_t *dns,
                                const ip_addr_t *server, int query_size, uint16_t type,
                                at_cipdomain_io_t *io)
{
    int fd = at_cipdomain_open(server, false, io);
    if (fd < 0) {
        return fd;
    }
    int ret = at_cipdomain_wait(fd, true, io);
    if (ret == 0 && send(fd, dns->query, query_size, 0) != query_size) {
        ret = -AT_SUB_CMD_EXEC_FAIL;
    }
    while (ret == 0) {
        ret = at_cipdomain_wait(fd, false, io);
        if (ret < 0) {
            break;
        }
        int size = recv(fd, dns->reply, sizeof(dns->reply), 0);
        if (size < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            ret = -AT_SUB_CMD_EXEC_FAIL;
            break;
        }
        ret = at_cipdomain_parse_reply(ctx, dns, dns->reply, size, type);
    }
    close(fd);
    if (ret != AT_CIPDOMAIN_DNS_TRUNCATED) {
        return ret;
    }

    fd = at_cipdomain_open(server, true, io);
    if (fd < 0) {
        return fd;
    }
    uint8_t prefix[2] = {query_size >> 8, query_size};
    uint8_t *packet = NULL;
    ret = at_cipdomain_stream(fd, prefix, sizeof(prefix), true, io);
    if (ret == 0) {
        ret = at_cipdomain_stream(fd, dns->query, query_size, true, io);
    }
    if (ret == 0) {
        ret = at_cipdomain_stream(fd, prefix, sizeof(prefix), false, io);
    }
    if (ret == 0) {
        size_t size = at_cipdomain_u16(prefix);
        if (size < SIZEOF_DNS_HDR) {
            ret = -AT_SUB_CMD_EXEC_FAIL;
        } else if (!(packet = at_malloc(size))) {
            ret = -AT_SUB_NO_MEMORY;
        } else {
            ret = at_cipdomain_stream(fd, packet, size, false, io);
            if (ret == 0) {
                ret = at_cipdomain_parse_reply(ctx, dns, packet, size, type);
                if (ret == AT_CIPDOMAIN_DNS_IGNORE || ret == AT_CIPDOMAIN_DNS_TRUNCATED) {
                    ret = AT_CIPDOMAIN_DNS_RETRY;
                }
            }
        }
    }
    if (packet) {
        at_free(packet);
    }
    close(fd);
    return ret;
}

static int at_cipdomain_query_all(at_cipdomain_query_t *ctx, TimeOut_t *timeout, TickType_t *ticks)
{
    at_cipdomain_dns_t *dns = at_malloc(sizeof(*dns));
    int ret = -AT_SUB_CMD_EXEC_FAIL;
    int families = ctx->dns_addrtype == LWIP_DNS_ADDRTYPE_IPV4_IPV6 ? 2 : 1;

    if (!dns) {
        return -AT_SUB_NO_MEMORY;
    }
    for (int family = 0; family < families; family++) {
        uint16_t type = ctx->dns_addrtype == LWIP_DNS_ADDRTYPE_IPV6 || family > 0 ? DNS_RRTYPE_AAAA : DNS_RRTYPE_A;
        int query_size;
        strcpy(dns->name, ctx->hostname);
        dns->aliases = 0;
next_name:
        query_size = at_cipdomain_make_query(dns, type);
        if (query_size < 0) {
            ret = query_size;
            goto out;
        }
        for (int server = 0; server < DNS_MAX_SERVERS; server++) {
            if (ip_addr_isany_val(ctx->servers[server])) {
                continue;
            }
            for (int retry = 0; retry < DNS_MAX_RETRIES; retry++) {
                if (*ticks != portMAX_DELAY && xTaskCheckForTimeOut(timeout, ticks) != pdFALSE) {
                    ret = -AT_SUB_TIMEOUT;
                    goto out;
                }
                at_cipdomain_io_t io = {
                    .timeout = timeout, .ticks = ticks, .started = sys_now(),
                    .duration = (retry > 0 ? retry : 1) * DNS_TMR_INTERVAL,
                };
                int result = at_cipdomain_exchange(ctx, dns, &ctx->servers[server], query_size, type, &io);
                if (result == AT_CIPDOMAIN_DNS_DONE) {
                    ret = 0;
                    goto out;
                }
                if (result == AT_CIPDOMAIN_DNS_ALIAS) {
                    goto next_name;
                }
                if (result == -AT_SUB_NO_MEMORY || result == -AT_SUB_NO_RESOURCE) {
                    ret = result;
                    goto out;
                }
                ret = result == -AT_SUB_TIMEOUT ? result : -AT_SUB_CMD_EXEC_FAIL;
                if (result == AT_CIPDOMAIN_DNS_RETRY) {
                    break;
                }
            }
        }
    }
out:
    at_free(dns);
    return ret;
}

static at_cipdomain_query_t *at_cipdomain_query_create(const char *host, uint8_t addrtype)
{
    at_cipdomain_query_t *ctx = at_malloc(sizeof(*ctx));
    if (!ctx) {
        return NULL;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->sem = xSemaphoreCreateBinary();
    if (!ctx->sem) {
        at_free(ctx);
        return NULL;
    }
    strlcpy(ctx->hostname, host, sizeof(ctx->hostname));
    ctx->dns_addrtype = addrtype;
    ctx->refs = 2;
    return ctx;
}

static void at_cipdomain_query_put(at_cipdomain_query_t *ctx)
{
    bool release;

    taskENTER_CRITICAL();
    release = (--ctx->refs == 0);
    taskEXIT_CRITICAL();

    if (release) {
        vSemaphoreDelete(ctx->sem);
        at_free(ctx);
    }
}

static void _dns_found_callback(const char *name, const ip_addr_t *ipaddr, void *callback_arg)
{
    at_cipdomain_query_t *ctx = callback_arg;

    (void)name;

    ctx->success = ipaddr != NULL;
    if (ctx->success) {
        ctx->addrs[0] = *ipaddr;
        ctx->addr_count = 1;
    }

    xSemaphoreGive(ctx->sem);
    at_cipdomain_query_put(ctx);
}

static void at_cipdomain_query_start(void *arg)
{
    at_cipdomain_query_t *ctx = arg;
    err_t err;

    if (ctx->show_all_ip && !ipaddr_aton(ctx->hostname, &ctx->addrs[0]) &&
        strcmp(ctx->hostname, "localhost") != 0) {
        /* Snapshot DHCP/manual DNS settings in the TCP/IP thread. */
        for (int i = 0; i < DNS_MAX_SERVERS; i++) {
            ctx->servers[i] = *dns_getserver(i);
        }
        ctx->success = true;
        xSemaphoreGive(ctx->sem);
        at_cipdomain_query_put(ctx);
        return;
    }
    err = dns_gethostbyname_addrtype(ctx->hostname, &ctx->addrs[0], _dns_found_callback, ctx, ctx->dns_addrtype);

    if (err != ERR_INPROGRESS) {
        _dns_found_callback(
            ctx->hostname,
            err == ERR_OK ? &ctx->addrs[0] : NULL,
            ctx);
    }
}

/* A DNS callback can complete after the AT command has timed out. */
int at_net_resolve_host(char *host, ip_addr_t *ip, int *timeout_ms)
{
    uint64_t started = at_current_ms_get();
    int ret = 0;

    if (*timeout_ms == 0) {
        return at_string_host_to_ip(host, ip) == 0 ? 0 : -AT_SUB_OP_ADDR_ERROR;
    }

    if (ipaddr_aton(host, ip)) {
        /* Keep the standard resolver's zone selection for IPv6 literals. */
        if (at_string_host_to_ip(host, ip) != 0) {
            return -AT_SUB_OP_ADDR_ERROR;
        }
    } else {
        at_cipdomain_query_t *ctx = at_cipdomain_query_create(host, LWIP_DNS_ADDRTYPE_DEFAULT);
        if (!ctx) {
            return -AT_SUB_NO_MEMORY;
        }

        TickType_t wait = ((uint64_t)*timeout_ms * configTICK_RATE_HZ + 999) / 1000;
        TimeOut_t timeout;
        vTaskSetTimeOutState(&timeout);
        if (tcpip_try_callback(at_cipdomain_query_start, ctx) != ERR_OK) {
            at_cipdomain_query_put(ctx);
            ret = -AT_SUB_NO_RESOURCE;
        } else if (xTaskCheckForTimeOut(&timeout, &wait) != pdFALSE ||
                   xSemaphoreTake(ctx->sem, wait) != pdTRUE) {
            ret = -AT_SUB_TIMEOUT;
        } else if (!ctx->success) {
            ret = -AT_SUB_OP_ADDR_ERROR;
        } else {
            *ip = ctx->addrs[0];
        }
        at_cipdomain_query_put(ctx);
#if LWIP_IPV6
        if (!ret && IP_IS_V6(ip) && ip_addr_islinklocal(ip)) {
            LOCK_TCPIP_CORE();
            struct netif *sta = at_wifi_netif_get(AT_WIFI_VIF_STA);
            if (sta) {
                ip6_addr_assign_zone(ip_2_ip6(ip), IP6_UNICAST, sta);
            }
            UNLOCK_TCPIP_CORE();
        }
#endif
    }

    if (ret) {
        return ret;
    }
    uint64_t elapsed = at_current_ms_get() - started;
    if (elapsed >= (uint64_t)*timeout_ms) {
        return -AT_SUB_TIMEOUT;
    }
    *timeout_ms -= (int)elapsed;
    return 0;
}

static int at_setup_cmd_cipdomain(int argc, const char **argv)
{
    char hostname[128];
    int ip_network = 1;
    int timeout_ms = 0;
    int show_all_ip = 0;
    int ip_network_valid = 0;
    int timeout_valid = 0;
    int show_all_ip_valid = 0;
    uint8_t dns_addrtype = LWIP_DNS_ADDRTYPE_IPV4;
    at_cipdomain_query_t *ctx;
    TickType_t wait_ticks = portMAX_DELAY;
    TimeOut_t timeout;
    int ret;

    AT_CMD_PARSE_STRING(0, hostname, sizeof(hostname));
    AT_CMD_PARSE_OPT_NUMBER(1, &ip_network, ip_network_valid);
    AT_CMD_PARSE_OPT_NUMBER(2, &timeout_ms, timeout_valid);
    AT_CMD_PARSE_OPT_NUMBER(3, &show_all_ip, show_all_ip_valid);

    size_t hostname_len = strlen(hostname);
    if (hostname_len > 0 && hostname[hostname_len - 1] == '.') {
        hostname[hostname_len - 1] = '\0';
    }
    if (hostname[0] == '\0') {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if ((ip_network_valid && (ip_network < 1 || ip_network > 3)) ||
        (timeout_valid && (timeout_ms < 0 || timeout_ms > 60000)) ||
        (show_all_ip_valid && (show_all_ip < 0 || show_all_ip > 1))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (ip_network == 2) {
        dns_addrtype = LWIP_DNS_ADDRTYPE_IPV4;
    }
#if LWIP_IPV6
    else if (ip_network == 1) {
        if (at_net_config->ipv6_enable) {
            dns_addrtype = LWIP_DNS_ADDRTYPE_IPV4_IPV6;
        }
    } else if (ip_network == 3 && at_net_config->ipv6_enable) {
        dns_addrtype = LWIP_DNS_ADDRTYPE_IPV6;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#else
    else if (ip_network == 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif

    ip_addr_t literal;
    bool is_literal = ipaddr_aton(hostname, &literal);
    if (!is_literal && strchr(hostname, ':')) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
#if LWIP_IPV6
    if (is_literal &&
        ((IP_IS_V6_VAL(literal) && dns_addrtype == LWIP_DNS_ADDRTYPE_IPV4) ||
         (IP_IS_V4_VAL(literal) && dns_addrtype == LWIP_DNS_ADDRTYPE_IPV6))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
#endif

    ctx = at_cipdomain_query_create(hostname, dns_addrtype);
    if (!ctx) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    ctx->show_all_ip = show_all_ip;

    if (timeout_ms > 0) {
        uint64_t ticks =
            ((uint64_t)timeout_ms * configTICK_RATE_HZ + 999) / 1000;

        wait_ticks = ticks < portMAX_DELAY ? (TickType_t)ticks : portMAX_DELAY - 1;
        vTaskSetTimeOutState(&timeout);
    }

    ret = tcpip_try_callback(at_cipdomain_query_start, ctx);
    if (ret != ERR_OK) {
        at_cipdomain_query_put(ctx);
        at_cipdomain_query_put(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_RESOURCE);
    }

    if (timeout_ms > 0 &&
        xTaskCheckForTimeOut(&timeout, &wait_ticks) != pdFALSE) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_TIMEOUT);
    } else if (xSemaphoreTake(ctx->sem, wait_ticks) != pdTRUE) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_TIMEOUT);
    } else if (!ctx->success) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    } else if (ctx->addr_count == 0 && (ret = at_cipdomain_query_all(ctx, &timeout, &wait_ticks)) < 0) {
        ret = AT_RESULT_WITH_SUB_CODE(-ret);
    } else {
        char address[IPADDR_STRLEN_MAX];
        uint8_t count = show_all_ip ? ctx->addr_count : 1;

        for (uint8_t i = 0; i < count; i++) {
            ipaddr_ntoa_r(&ctx->addrs[i], address, sizeof(address));
            at_report_string("+CIPDOMAIN:\"%s\"\r\n", address);
        }
        ret = AT_RESULT_CODE_OK;
    }

    at_cipdomain_query_put(ctx);
    return ret;
}

static int at_query_cmd_cipstate(int argc, const char **argv)
{
    char type[8];
    uint16_t remote_port, local_port;
    uint8_t tetype;
    ip_addr_t ipaddr;
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (at_net_client_get_info(i, type, 8, &ipaddr, &remote_port, &local_port, &tetype) == 0) {
            at_report_string("+CIPSTATE:%d,\"%s\",\"%s\",%d,%d,%d\r\n", i, type, ipaddr_ntoa(&ipaddr), remote_port, local_port, tetype);
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipstart(int argc, const char **argv)
{
    int linkid = 0;
    int socket_errno = 0;
    char type[8];
    char remote_host[AT_NET_CIPSTART_HOST_MAX_LEN + 1];
    int remote_port;
    int keepalive_valid = 0, keepalive = 0;
    int local_port_valid = 0, local_port = 0;
    int mode_valid = 0, mode = 0;
    int timeout_valid = 0, timeout = AT_NET_CIPSTART_TIMEOUT_DEFAULT_MS;
    char local_ip[48]={0};
    int local_ip_valid = 0;
    ip_addr_t remote_ipaddr;
    int argc_index = 0, ret = 0;
    ip_addr_t local_ipaddr;
    const ip_addr_t *bind_ip = NULL;

    if (at_net_config->mux_mode == NET_LINK_MULT) {
        AT_CMD_PARSE_NUMBER(argc_index, &linkid);
        argc_index++;
    }

    AT_CMD_PARSE_STRING(argc_index, type, sizeof(type));
    argc_index++;
    AT_CMD_PARSE_STRING(argc_index, remote_host, sizeof(remote_host));
    argc_index++;
    AT_CMD_PARSE_NUMBER(argc_index, &remote_port);
    argc_index++;

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (remote_port < 1 || remote_port > 65535) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (strcasecmp(type, "TCP") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "TCPv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "UDP") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &local_port, local_port_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &mode, mode_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "UDPv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &local_port, local_port_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &mode, mode_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "SSL") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "SSLv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    AT_CMD_PARSE_OPT_NUMBER(argc_index, &timeout, timeout_valid);
    argc_index++;

    if (timeout_valid && (timeout < 0 || timeout > 60000)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (keepalive_valid && (keepalive < 0 || keepalive > 7200)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (local_port_valid && (local_port < 0 || local_port > 65535)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (mode_valid && (mode < 0 || mode > 2)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_net_config->cip_mode == NET_MODE_TRANS && mode != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    ret = at_net_resolve_host(remote_host, &remote_ipaddr, &timeout);
    if (ret) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }
    if (local_ip_valid && local_ip[0]) {
        if (!ipaddr_aton(local_ip, &local_ipaddr) || IP_IS_V6_VAL(local_ipaddr) != IP_IS_V6_VAL(remote_ipaddr)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        bind_ip = &local_ipaddr;
    }
    if (!keepalive_valid) {
        keepalive = at_net_config->tcp_opt[linkid].keep_alive;
    }

    if (strcasecmp(type, "TCP") == 0 || strcasecmp(type, "TCPv6") == 0) {
        ret = at_net_client_tcp_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, keepalive,
                                        timeout, bind_ip, &socket_errno);
    } else if (strcasecmp(type, "UDP") == 0 || strcasecmp(type, "UDPv6") == 0) {
        ret = at_net_client_udp_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, (uint16_t)local_port,
                                        mode, timeout, bind_ip, &socket_errno);
    } else if (strcasecmp(type, "SSL") == 0 || strcasecmp(type, "SSLv6") == 0) {
        ret = at_net_client_ssl_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, keepalive,
                                        timeout, bind_ip, &socket_errno);
    }

    if (ret != 0) {
        if (at->syslog && socket_errno > 0) {
            at_report_string("+ERRNO:%d", socket_errno);
            return AT_RESULT_CODE_ERROR;
        }
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    if (keepalive_valid) {
        at_net_config->tcp_opt[linkid].keep_alive = keepalive;
        if (at->store) {
            at_net_config_save(AT_CONFIG_KEY_NET_TCP_OPT);
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipstartex(int argc, const char **argv)
{
    int linkid = 0;
    char type[8];
    char remote_host[AT_NET_CIPSTART_HOST_MAX_LEN + 1];
    int remote_port;
    int keepalive_valid = 0, keepalive = 0;
    int local_port_valid = 0, local_port = 0;
    int mode_valid = 0, mode = 0;
    int timeout_valid = 0, timeout = AT_NET_CIPSTART_TIMEOUT_DEFAULT_MS;
    char local_ip[48]={0};
    int local_ip_valid = 0;
    ip_addr_t remote_ipaddr = {0};
    int argc_index = 0, ret = 0;
    ip_addr_t local_ipaddr;
    const ip_addr_t *bind_ip = NULL;

    linkid = at_net_client_get_valid_id();
    if (linkid < 0 || (at_net_config->mux_mode == NET_LINK_SINGLE && linkid != 0))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);

    AT_CMD_PARSE_STRING(argc_index, type, sizeof(type));
    argc_index++;
    AT_CMD_PARSE_STRING(argc_index, remote_host, sizeof(remote_host));
    argc_index++;
    AT_CMD_PARSE_NUMBER(argc_index, &remote_port);
    argc_index++;

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (remote_port < 1 || remote_port > 65535) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (strcasecmp(type, "TCP") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "TCPv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
  } else if (strcasecmp(type, "UDP") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &local_port, local_port_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &mode, mode_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
  } else if (strcasecmp(type, "UDPv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &local_port, local_port_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &mode, mode_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "SSL") == 0) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else if (strcasecmp(type, "SSLv6") == 0 && at_net_config->ipv6_enable) {
        AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
        argc_index++;
        AT_CMD_PARSE_OPT_STRING(argc_index, local_ip, sizeof(local_ip), local_ip_valid);
        argc_index++;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    AT_CMD_PARSE_OPT_NUMBER(argc_index, &timeout, timeout_valid);
    argc_index++;

    if (timeout_valid && (timeout < 0 || timeout > 60000)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (keepalive_valid && (keepalive < 0 || keepalive > 7200)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (local_port_valid && (local_port < 0 || local_port > 65535)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (mode_valid && (mode < 0 || mode > 2)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_net_config->cip_mode == NET_MODE_TRANS && mode != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    ret = at_net_resolve_host(remote_host, &remote_ipaddr, &timeout);
    if (ret) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }
    if (local_ip_valid && local_ip[0]) {
        if (!ipaddr_aton(local_ip, &local_ipaddr) || IP_IS_V6_VAL(local_ipaddr) != IP_IS_V6_VAL(remote_ipaddr)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        bind_ip = &local_ipaddr;
    }
    if (!keepalive_valid) {
        keepalive = at_net_config->tcp_opt[linkid].keep_alive;
    }

    if (strcasecmp(type, "TCP") == 0 || strcasecmp(type, "TCPv6") == 0) {
        ret = at_net_client_tcp_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, keepalive,
                                        timeout, bind_ip, NULL);
    } else if (strcasecmp(type, "UDP") == 0 || strcasecmp(type, "UDPv6") == 0) {
        ret = at_net_client_udp_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, (uint16_t)local_port,
                                        mode, timeout, bind_ip, NULL);
    } else if (strcasecmp(type, "SSL") == 0 || strcasecmp(type, "SSLv6") == 0) {
        ret = at_net_client_ssl_connect(linkid, &remote_ipaddr, (uint16_t)remote_port, keepalive,
                                        timeout, bind_ip, NULL);
    }

    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(ret);
    }

    if (keepalive_valid) {
        at_net_config->tcp_opt[linkid].keep_alive = keepalive;
        if (at->store) {
            at_net_config_save(AT_CONFIG_KEY_NET_TCP_OPT);
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ciptcport(int argc, const char **argv)
{
    int i;

    for (i = 0; i < sizeof(at_net_config->tcp_opt)/sizeof(net_tcp_opt); i++) {
        at_report_string("+CIPTCPOPT:%d,%d,%d,%d,%d\r\n", i,
                at_net_config->tcp_opt[i].so_linger,
                at_net_config->tcp_opt[i].tcp_nodelay,
                at_net_config->tcp_opt[i].so_sndtimeo,
                at_net_config->tcp_opt[i].keep_alive);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ciptcport(int argc, const char **argv)
{
    int linkid = 0;
    int so_linger_valid = 0, so_linger;
    int tcp_nodelay_valid = 0, tcp_nodelay;
    int so_sndtimeo_valid = 0, so_sndtimeo;
    int keepalive_valid = 0, keepalive;
    int argc_index = 0;

    if (at_net_config->mux_mode == NET_LINK_MULT) {
        AT_CMD_PARSE_NUMBER(argc_index, &linkid);
        argc_index++;
    }

    AT_CMD_PARSE_OPT_NUMBER(argc_index, &so_linger, so_linger_valid);
    argc_index++;
    AT_CMD_PARSE_OPT_NUMBER(argc_index, &tcp_nodelay, tcp_nodelay_valid);
    argc_index++;
    AT_CMD_PARSE_OPT_NUMBER(argc_index, &so_sndtimeo, so_sndtimeo_valid);
    argc_index++;
    AT_CMD_PARSE_OPT_NUMBER(argc_index, &keepalive, keepalive_valid);
    argc_index++;

    if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (linkid != AT_NET_CLIENT_HANDLE_MAX && id != linkid) {
            continue;
        }

        if (so_linger_valid) {
            if (so_linger < 0 && so_linger != -1) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            at_net_config->tcp_opt[id].so_linger = so_linger;
        }
        if (tcp_nodelay_valid) {
            if (tcp_nodelay != 0 && tcp_nodelay != 1) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            at_net_config->tcp_opt[id].tcp_nodelay = tcp_nodelay;
        }
        if (so_sndtimeo_valid) {
            if (so_sndtimeo < 0) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            at_net_config->tcp_opt[id].so_sndtimeo = so_sndtimeo;
        }
        if (keepalive_valid) {
            if (keepalive < 0 || keepalive > 7200) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            at_net_config->tcp_opt[id].keep_alive = keepalive;
        }
        at_net_client_tcp_opt_apply(id);
    }


    if (keepalive_valid && (linkid == 0 || linkid == AT_NET_CLIENT_HANDLE_MAX) &&
        at_net_config->trans_link.enable == 1 && !strstr(at_net_config->trans_link.type, "UDP")) {
        net_trans_link link = at_net_config->trans_link;

        link.keep_alive = keepalive;
        if (at_config_write(AT_CONFIG_KEY_NET_TRANS_LINK, &link, sizeof(link)) != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
        at_net_config->trans_link = link;
    }
    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_TCP_OPT);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipclose(int argc, const char **argv)
{
    int linkid;
    int ret;

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    AT_CMD_PARSE_NUMBER(0, &linkid);

    if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    ret = at_net_client_close_wait(linkid);
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_cipclose(int argc, const char **argv)
{
    int linkid = 0;
    int ret;

    if (at_net_config->mux_mode == NET_LINK_MULT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    ret = at_net_client_close_wait(linkid);
    if (ret != 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipconnpersist(int argc, const char **argv)
{
    char buffer[64];
    int count = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : AT_NET_CLIENT_HANDLE_MAX;
    int offset = snprintf(buffer, sizeof(buffer), "+CIPCONNPERSIST:");

    for (int id = 0; id < count; id++) {
        int persist = at_net_connpersist_get(id);

        if (persist < 0) {
            return AT_RESULT_WITH_SUB_CODE(-persist);
        }

        offset += snprintf(buffer + offset, sizeof(buffer) - offset, "%s%d", id ? "," : "", persist);
    }

    at_report_string("%s", buffer);
    return AT_RESULT_CODE_OK;
}


static int at_setup_cmd_cipconnpersist(int argc, const char **argv)
{
    int linkid = 0;
    int persist;
    int index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;

    if (argc != index + 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    if (index) {
        AT_CMD_PARSE_NUMBER(0, &linkid);
    }
    AT_CMD_PARSE_NUMBER(index, &persist);

    int ret = at_net_connpersist_set(linkid, persist);

    return ret < 0 ? AT_RESULT_WITH_SUB_CODE(-ret) : AT_RESULT_CODE_OK;
}


#if defined(AT_TRANS_ZEROCOPY) && AT_TRANS_ZEROCOPY
static void _net_tx_async(int linkid, void *arg)
{
    trans_desc_t *desc_buf = (trans_desc_t *)arg;
#if (!AT_THROUGHPUT_NOWIFI)
    at_net_client_send(linkid, desc_buf->payload, desc_buf->len);
#endif
    nxspi_readbuf_push(desc_buf);
}
#endif

static int at_setup_cmd_cipsend(int argc, const char **argv)
{
    int linkid = 0;
    int length;
    char remote_host[128];
    int remote_port = 0;
    int remote_host_valid = 0;
    int remote_port_valid = 0;
    ip_addr_t remote_ipaddr;
    int recv_num = 0;
    int index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;
#if defined(AT_TRANS_ZEROCOPY) && AT_TRANS_ZEROCOPY
    trans_desc_t *desc_buf = NULL;
#else
    uint8_t *buffer = at_net_tx_buffer;
#endif

    //AT_DEBUG_POINT(0);

    if (at_net_config->cip_mode != NET_MODE_NORMAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (argc != index + 1 && argc != index + 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_NUMBER(0, &length);
        AT_CMD_PARSE_OPT_STRING(1, remote_host, sizeof(remote_host), remote_host_valid);
        AT_CMD_PARSE_OPT_NUMBER(2, &remote_port, remote_port_valid);
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        AT_CMD_PARSE_NUMBER(1, &length);
        AT_CMD_PARSE_OPT_STRING(2, remote_host, sizeof(remote_host), remote_host_valid);
        AT_CMD_PARSE_OPT_NUMBER(3, &remote_port, remote_port_valid);
    }

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (length <= 0 || length > AT_NET_CIPSEND_MAX_LEN) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (!at_net_client_is_connected(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (remote_host_valid) {
        if (at_string_host_to_ip(remote_host, &remote_ipaddr) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
    }
    if (remote_port_valid && (remote_port <= 0 || remote_port > 65535)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (remote_host_valid != remote_port_valid) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (remote_host_valid) {
        if (at_net_client_set_remote(linkid, &remote_ipaddr, (uint16_t)remote_port) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
    }
    //AT_DEBUG_POINT(0);

    AT_CMD_DATA_SEND("\r\nOK\r\n"AT_CMD_MSG_WAIT_DATA, strlen("\r\nOK\r\n"AT_CMD_MSG_WAIT_DATA));

#if defined(AT_TRANS_ZEROCOPY) && AT_TRANS_ZEROCOPY

    at_workq_dowork(linkid, 0);

    do {
        desc_buf = nxspi_readbuf_pop(NXSPI_TYPE_AT, portMAX_DELAY);
        if (desc_buf) {
            desc_buf->len = desc_buf->len > (length - recv_num) ? (length - recv_num) : desc_buf->len;
            recv_num += desc_buf->len;
        }

        struct at_workq wq = {
            .pfunc = _net_tx_async,
            .arg = desc_buf,
        };
        at_workq_send(linkid, &wq, portMAX_DELAY);

    } while(recv_num < length);

#else 
    while(recv_num < length) {
        //AT_DEBUG_POINT(0);
        int received = AT_CMD_DATA_RECV(buffer + recv_num, length - recv_num);
        if (received < 0) {
            return AT_RESULT_CODE_SEND_FAIL;
        }
        recv_num += received;
    }

    if (at_net_client_send(linkid, buffer, recv_num) != recv_num) {
        return AT_RESULT_CODE_SEND_FAIL;
    }
#endif

    //AT_DEBUG_POINT(0);
    at_report_string("Recv %d bytes\r\n", recv_num);
    //AT_DEBUG_POINT(0);

    return AT_RESULT_CODE_SEND_OK;
}

static int at_exe_cmd_cipsend(int argc, const char **argv)
{
    (void)argc; (void)argv;
    printf("at_set_work_mode AT_WORK_MODE_THROUGHPUT\r\n");
    if (at_net_config->cip_mode != NET_MODE_TRANS || at_net_config->mux_mode != NET_LINK_SINGLE ||
        !at_net_client_can_passthrough(0)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    at_through_set_length(0, 0, 0, 0);
    at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsendl(int argc, const char **argv)
{
    int linkid = 0;
    int length;
    int index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;
    char remote_host[128];
    int remote_port = 0;
    ip_addr_t remote_ipaddr;

    if (at_net_config->cip_mode != NET_MODE_NORMAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (argc != index + 1 && argc != index + 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if (index) {
        AT_CMD_PARSE_NUMBER(0, &linkid);
    }
    if (!at_net_recv_arg_get_number(argv[index], &length) || length <= 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }

    if (!at_net_client_is_connected(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (argc == index + 3) {
        AT_CMD_PARSE_STRING(index + 1, remote_host, sizeof(remote_host));
        AT_CMD_PARSE_NUMBER(index + 2, &remote_port);
        if (!remote_host[0] || remote_port <= 0 || remote_port > 65535) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (at_string_host_to_ip(remote_host, &remote_ipaddr) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        if (at_net_client_set_remote(linkid, &remote_ipaddr, (uint16_t)remote_port) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
    }

    at_through_set_length(linkid, length, at_net_config->sendl_cfg.report_size, at_net_config->sendl_cfg.transmit_size);
    at_set_work_mode(AT_WORK_MODE_CMD_THROUGHPUT);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsendlcfg(int argc, const char **argv)
{
    at_report_string("+CIPSENDLCFG:%d,%d\r\n", at_net_config->sendl_cfg.report_size, at_net_config->sendl_cfg.transmit_size);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsendlcfg(int argc, const char **argv)
{
    int report_size;
    int transmit_size = at_net_config->sendl_cfg.transmit_size;

    AT_CMD_PARSE_NUMBER(0, &report_size);
    if (argc > 1) {
        AT_CMD_PARSE_NUMBER(1, &transmit_size);
    }

    if (report_size < 100 || report_size > (1 << 20)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (transmit_size < 100 || transmit_size > 2920) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_net_config->sendl_cfg.report_size = (uint32_t)report_size;
    at_net_config->sendl_cfg.transmit_size = (uint16_t)transmit_size;
    return AT_RESULT_CODE_OK;
}

static int at_senddata_parse(char *data, int length, int *index, int *finish)
{
    int i;
    int flag_slash = 0;

    for (i = *index; i < length; i++) {
        if (data[i] == 0x30 && flag_slash == 1) {
            *index = 0;
            *finish = 1;
            return i - 1;
        }

        if (flag_slash) {
            memmove(data + (i - 1), data + i, length - i);
            length--;
            i--;
            flag_slash = 0;
            *index = i;
        } else {
            if (data[i] == 0x5C) {
                flag_slash = 1;
            } else {
                flag_slash = 0;
            }
        }
    }

    *index = flag_slash ? length - 1 : length;
    return length;
}

static int at_setup_cmd_cipsendex(int argc, const char **argv)
{
    int linkid = 0;
    int length;
    char remote_host[128];
    int remote_port = 0;
    int remote_host_valid = 0;
    int remote_port_valid = 0;
    ip_addr_t remote_ipaddr;
    int recv_num = 0;
    int index = 0, finish = 0;
    int ret;
    uint8_t *buffer;
    int param_index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;

    if (at_net_config->cip_mode != NET_MODE_NORMAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (argc != param_index + 1 && argc != param_index + 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_NUMBER(0, &length);
        AT_CMD_PARSE_OPT_STRING(1, remote_host, sizeof(remote_host), remote_host_valid);
        AT_CMD_PARSE_OPT_NUMBER(2, &remote_port, remote_port_valid);
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        AT_CMD_PARSE_NUMBER(1, &length);
        AT_CMD_PARSE_OPT_STRING(2, remote_host, sizeof(remote_host), remote_host_valid);
        AT_CMD_PARSE_OPT_NUMBER(3, &remote_port, remote_port_valid);
    }

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (length <= 0 || length > AT_NET_CIPSENDEX_MAX_LEN) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc == param_index + 3 &&
        (!remote_host_valid || !remote_port_valid || !remote_host[0])) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (remote_host_valid) {
        if (at_string_host_to_ip(remote_host, &remote_ipaddr) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
    }
    if (remote_port_valid && (remote_port <= 0 || remote_port > 65535)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (!at_net_client_is_connected(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (remote_host_valid) {
        if (at_net_client_set_remote(linkid, &remote_ipaddr, (uint16_t)remote_port) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
    }

    buffer = at_malloc(length + 1);
    if (!buffer) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }

    at_report_string("%s%s", AT_CMD_MSG_OK, AT_CMD_MSG_WAIT_DATA);

    while (recv_num < length || index < recv_num) {
        int remaining = length - recv_num;

        ret = AT_CMD_DATA_RECV(buffer + recv_num, remaining > 0 ? remaining : 1);
        if (ret < 0) {
            at_free(buffer);
            return AT_RESULT_CODE_SEND_FAIL;
        }
        if (ret > 0) {
            recv_num += ret;
            recv_num = at_senddata_parse((char *)buffer, recv_num, &index, &finish);
            if (finish) {
                break;
            }
        }
    }

    ret = at_net_client_send(linkid, buffer, recv_num);
    at_free(buffer);

    if (ret < 0) {
        return AT_RESULT_CODE_SEND_FAIL;
    }

    at_report_string("Recv %d bytes\r\n", recv_num);

    return AT_RESULT_CODE_SEND_OK;
}

static int at_query_cmd_cipdinfo(int argc, const char **argv)
{
    if (at_net_config->ipd_info == NET_IPDINFO_DISABLE_IPPORT) {
        at_report_string("+CIPDINFO:%s", "false");
    } else {
        at_report_string("+CIPDINFO:%s", "true");
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipdinfo(int argc, const char **argv)
{
    int enable;

    AT_CMD_PARSE_NUMBER(0, &enable);
    if (enable != NET_IPDINFO_DISABLE_IPPORT && enable != NET_IPDINFO_ENABLE_IPPORT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_net_config->ipd_info = (net_ipd_info)enable;
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipevt(int argc, const char **argv)
{
    int enable;

    AT_CMD_PARSE_NUMBER(0, &enable);

    if (enable < 0 || enable > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_net_event_enable(enable);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipevt(int argc, const char **argv)
{
    at_report_string("+CIPEVT:%d\r\n", at_net_config->wips_enable);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipmux(int argc, const char **argv)
{
    at_report_string("+CIPMUX:%d\r\n", at_net_config->mux_mode);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipmode(int argc, const char **argv)
{
    at_report_string("+CIPMODE:%d", at_net_config->cip_mode);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipmode(int argc, const char **argv)
{
    int mode;

    AT_CMD_PARSE_NUMBER(0, &mode);
    if (mode != NET_MODE_NORMAL && mode != NET_MODE_TRANS) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (mode == NET_MODE_TRANS &&
        (at_net_config->mux_mode != NET_LINK_SINGLE || at_net_recvtype_get(0) != NET_RECV_MODE_ACTIVE ||
         (at_net_client_is_connected(0) && !at_net_client_can_passthrough(0)))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    #ifdef CONFIG_BLUETOOTH_APP
    if (mode == NET_MODE_TRANS && at_ble_config &&
        at_ble_config->work_role != BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    #endif

    at_net_config->cip_mode = mode;
    if (mode == NET_MODE_NORMAL) {
        at_net_config->work_mode = NET_MODE_NORMAL;
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipmux(int argc, const char **argv)
{
    int mode;

    AT_CMD_PARSE_NUMBER(0, &mode);
    if(mode != NET_LINK_SINGLE && mode != NET_LINK_MULT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (mode == NET_LINK_MULT && at_net_config->cip_mode != NET_MODE_NORMAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    if (at_net_sock_is_build()) {
        AT_NET_CMD_PRINTF("link is builded\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }

    at_net_config->mux_mode = mode;
    return AT_RESULT_CODE_OK;
}

static int at_net_recv_arg_get_number(const char *arg, int *value)
{
    char *end;
    long number;

    if (!arg || !*arg || (arg[0] != '-' && (arg[0] < '0' || arg[0] > '9'))) {
        return 0;
    }
    errno = 0;
    number = strtol(arg, &end, 10);
    if (errno || end == arg || *end || number < INT_MIN || number > INT_MAX) {
        return 0;
    }
    *value = (int)number;
    return 1;
}

static int at_query_cmd_ciprecvmode(int argc, const char **argv)
{
    at_report_string("+CIPRECVMODE:%d\r\n", at_net_config->recv_mode);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ciprecvmode(int argc, const char **argv)
{
    int mode;

    AT_CMD_PARSE_NUMBER(0, &mode);
    if(mode != NET_RECV_MODE_ACTIVE && mode != NET_RECV_MODE_PASSIVE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (mode == NET_RECV_MODE_PASSIVE && at_net_config->cip_mode == NET_MODE_TRANS) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    if (at_get_work_mode() != AT_WORK_MODE_CMD) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
    for (int linkid = 0; linkid < AT_NET_CLIENT_HANDLE_MAX; linkid++) {
        if (at_net_client_is_connected(linkid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        if (mode == NET_RECV_MODE_ACTIVE) {
            at_net_recvbuf_delete(linkid);
        }
    }

    at_net_recvtype_set(AT_NET_CLIENT_HANDLE_MAX, mode, 0);
    at_net_config->recv_mode = mode;
    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_RECVMODE);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ciprecvtype(int argc, const char **argv)
{
    int count = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : AT_NET_CLIENT_HANDLE_MAX;
    for (int id = 0; id < count; id++) {
        at_report_string("+CIPRECVTYPE:%d,%d", id, at_net_recvtype_get(id));
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ciprecvtype(int argc, const char **argv)
{
    int linkid = 0, mode, report_mode = 0;
    int index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;
    if (argc < index + 1 || argc > index + 2) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if (index) {
        if (!at_net_recv_arg_get_number(argv[0], &linkid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (!at_net_recv_arg_get_number(argv[index], &mode)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc > index + 1) {
        if (!at_net_recv_arg_get_number(argv[index + 1], &report_mode)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    int ret = at_net_recvtype_set(linkid, mode, report_mode);
    return ret < 0 ? AT_RESULT_WITH_SUB_CODE(-ret) : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ciprecvdata(int argc, const char **argv)
{
    int linkid = 0, size, keep_integrity = 0;
    int index = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;
    int actual, head_len, ret;
    char header[AT_NET_RECV_HEADROOM];
    uint8_t *payload;
    uint32_t capacity;
    const size_t tail_len = sizeof(AT_CMD_MSG_OK) - 1;
    ip_addr_t remote_ip;
    uint16_t remote_port;

    if (argc < index + 1 || argc > index + 2) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if (index) {
        if (!at_net_recv_arg_get_number(argv[0], &linkid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (!at_net_recv_arg_get_number(argv[index], &size)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc > index + 1) {
        if (!at_net_recv_arg_get_number(argv[index + 1], &keep_integrity)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (size <= 0 || (keep_integrity != 0 && keep_integrity != 1)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ret = at_net_recvbuf_read_begin(linkid, &payload, &capacity);
    if (ret < 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }
    actual = at_net_recvdata(linkid, &remote_ip, &remote_port, payload, size, capacity, keep_integrity);
    if (actual < 0) {
        at_response_result(AT_RESULT_WITH_SUB_CODE(-actual));
        at_net_recvbuf_read_end(linkid, 0);
        return AT_RESULT_CODE_IGNORE;
    }
    if (at_net_config->ipd_info == NET_IPDINFO_ENABLE_IPPORT) {
        head_len = snprintf(header, sizeof(header), "+CIPRECVDATA:%d,\"%s\",%u,",
                            actual, ipaddr_ntoa(&remote_ip), remote_port);
    } else {
        head_len = snprintf(header, sizeof(header), "+CIPRECVDATA:%d,", actual);
    }
    uint8_t *frame = payload - head_len;
    memcpy(frame, header, head_len);
    memcpy(payload + actual, AT_CMD_MSG_OK, tail_len);
    at_write_data_without_filter(frame, head_len + actual + tail_len);
    at_net_recvbuf_read_end(linkid, actual);
    return AT_RESULT_CODE_IGNORE;
}

static int at_setup_cmd_ciprecvbuf(int argc, const char **argv)
{
    int linkid = 0, size;
    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_NUMBER(0, &size);
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        AT_CMD_PARSE_NUMBER(1, &size);
    }

    /* Reserve some size to prevent fragmented memory */
    if (size <= 0 || ((size_t)size + 10240 > kfree_size(0))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }

    if (at_net_client_is_connected(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    int ret = at_net_recvbuf_size_set(linkid, size);
    return ret < 0 ? AT_RESULT_WITH_SUB_CODE(-ret) : AT_RESULT_CODE_OK;
}


static int at_query_cmd_ciprecvbuf(int argc, const char **argv)
{
    int linkid = 0, linkid_valid = 0;

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_OPT_NUMBER(0, &linkid, linkid_valid);
        if (linkid_valid) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
    } else {
    	if (argc <= 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    	}
        AT_CMD_PARSE_NUMBER(0, &linkid);
    }

    if (!at_net_client_id_is_valid(linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }

    at_report_string("+CIPRECVBUF:%d\r\n", at_net_recvbuf_size_get(linkid));
    return AT_RESULT_CODE_OK;
}
static int at_query_cmd_ciprecvlen(int argc, const char **argv)
{
    char buffer[AT_NET_CLIENT_HANDLE_MAX * 12 + 16];
    int offset = snprintf(buffer, sizeof(buffer), "+CIPRECVLEN:");
    int count = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : AT_NET_CLIENT_HANDLE_MAX;

    for (int id = 0; id < count; id++) {
        if (id) {
            buffer[offset++] = ',';
        }
        if (at_net_client_is_connected(id) || count == 1) {
            offset += snprintf(buffer + offset, sizeof(buffer) - offset, "%d", at_net_client_get_recvsize(id));
        }
    }
    if (count > 1) {
       buffer[offset++] = ',';
    }
    buffer[offset] = '\0';
    at_report_string("%s", buffer);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipserver(int argc, const char **argv)
{
    uint16_t port;
    char type[8];
    int ca_enable;
    int netif;

    if (at_net_server_is_created(&port, type, &ca_enable, &netif)) {
        at_report_string("+CIPSERVER:%d,%d,\"%s\",%d,%d\r\n", 1, port, type, ca_enable, netif);
    } else {
        at_report_string("+CIPSERVER:%d\r\n", 0);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipserver(int argc, const char **argv)
{
    int mode;
    int param_valid = 0, param = 0;
    int port = 333;
    char type[8];
    int type_valid = 0;
    int ca_enable_valid = 0, ca_enable = 0;
    int netif_valid = 0, netif = 0;
    int ret = 0;
    (void)param_valid; (void)ca_enable_valid;

    if (at_net_config->mux_mode != NET_LINK_MULT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    AT_CMD_PARSE_NUMBER(0, &mode);
    if (mode == 0) {
        if (argc > 2) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        AT_CMD_PARSE_OPT_NUMBER(1, &param, param_valid);

        if (param != 0 && param != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        ret = at_net_server_close(param);
    } else if (mode == 1) {
        AT_CMD_PARSE_OPT_NUMBER(1, &port, param_valid);
        AT_CMD_PARSE_OPT_STRING(2, type, sizeof(type), type_valid);
        if (!type_valid) {
            strlcpy(type, "TCP", sizeof(type));
        }
        AT_CMD_PARSE_OPT_NUMBER(3, &ca_enable, ca_enable_valid);
        AT_CMD_PARSE_OPT_NUMBER(4, &netif, netif_valid);

        if (port <= 0 || port > 65535) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (ca_enable != 0 && ca_enable != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (netif_valid && (netif < 0 || netif > 3)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        if (strcasecmp(type, "TCP") == 0) {
            ret = at_net_server_tcp_create((uint16_t)port, at_net_config->server_maxconn, at_net_config->server_timeout, 0, netif);
        } else  if (strcasecmp(type, "SSL") == 0) {
            ret = at_net_server_ssl_create((uint16_t)port, at_net_config->server_maxconn, at_net_config->server_timeout, ca_enable, 0, netif);
        } else  if (strcasecmp(type, "TCPv6") == 0 && at_net_config->ipv6_enable) {
            ret = at_net_server_tcp_create((uint16_t)port, at_net_config->server_maxconn, at_net_config->server_timeout, 1, netif);
        } else  if (strcasecmp(type, "SSLv6") == 0 && at_net_config->ipv6_enable) {
            ret = at_net_server_ssl_create((uint16_t)port, at_net_config->server_maxconn, at_net_config->server_timeout, ca_enable, 1, netif);
        } else {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (ret != 0) {
        if (mode == 1 && at->syslog) {
            at_report_string("+ERRNO:%d", -ret);
        }
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipservermaxconn(int argc, const char **argv)
{
    at_report_string("+CIPSERVERMAXCONN:%d\r\n", at_net_config->server_maxconn);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipservermaxconn(int argc, const char **argv)
{
    int maxconn = 0;

    AT_CMD_PARSE_NUMBER(0, &maxconn);

    if (maxconn < 1 || maxconn > AT_NET_CLIENT_HANDLE_MAX)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (at_net_server_is_created(NULL, NULL, NULL, NULL))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);

    at_net_config->server_maxconn = maxconn;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslccn(int argc, const char **argv)
{
    int links = at_net_config->mux_mode == NET_LINK_SINGLE ?
                1 : AT_NET_CLIENT_HANDLE_MAX;
    char common_name[255];

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int id = 0; id < links; id++) {
        int ret = at_net_ssl_cn_get(id, common_name, sizeof(common_name));
        if (ret < 0) {
            return AT_RESULT_WITH_SUB_CODE(-ret);
        }

        at_report_string("+CIPSSLCCN:%d,\"%s\"", id, common_name);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslccn(int argc, const char **argv)
{
    int linkid = 0;
    int offset = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;
    char common_name[255];

    if (argc != offset + 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    if (offset &&
        !at_net_recv_arg_get_number(argv[0], &linkid)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    AT_CMD_PARSE_STRING(offset, common_name, sizeof(common_name));

    int ret = at_net_ssl_cn_set(linkid, common_name);
    if (ret < 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslcsni(int argc, const char **argv)
{
    int links;

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        links = 1;
    } else {
        links = AT_NET_CLIENT_HANDLE_MAX;
    }

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int linkid = 0; linkid < links; linkid++) {
        const char *sni = at_net_ssl_sni_get(linkid);

        if (!sni) {
            sni = "";
        }

        at_report_string("+CIPSSLCSNI:%d,\"%s\"\r\n", linkid, sni);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslcsni(int argc, const char **argv)
{
    int linkid = 0;
    char hostname[255] = {0};

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_STRING(0, hostname, sizeof(hostname));
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
        AT_CMD_PARSE_STRING(1, hostname, sizeof(hostname));
    }

    if (linkid == AT_NET_CLIENT_HANDLE_MAX) {
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            if (at_net_ssl_sni_set(id, hostname) != 0) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
            }
        }

        return AT_RESULT_CODE_OK;
    }

    if (at_net_ssl_sni_set(linkid, hostname) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslcalpn(int argc, const char **argv)
{
    int links = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : AT_NET_CLIENT_HANDLE_MAX;

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int linkid = 0; linkid < links; linkid++) {
        int count = 0;
        char **alpn = at_net_ssl_alpn_get(linkid, &count);
        char output[AT_CMD_MAX_LEN + 32];
        int offset = snprintf(output, sizeof(output), "+CIPSSLCALPN:%d", linkid);

        for (int i = 0; i < count; i++) {
            int n = snprintf(output + offset, sizeof(output) - offset, ",\"%s\"", alpn[i]);

            if (n < 0 || n >= sizeof(output) - offset) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
            }
            offset += n;
        }

        at_report_string("%s", output);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslcalpn(int argc, const char **argv)
{
    int i, offset;
    int linkid = 0, count = 0;
    char alpn[255] = {0};

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_NUMBER(0, &count);
        if (count != argc - 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        offset = 1;
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        if (!at_net_client_id_is_valid(linkid) &&
            linkid != AT_NET_CLIENT_HANDLE_MAX) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
        AT_CMD_PARSE_NUMBER(1, &count);
        if (count != argc - 2) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        offset = 2;
    }

    if (count < 0 || count > 5) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    for (i = 0; i < count; i++) {
        AT_CMD_PARSE_STRING(i + offset, alpn, sizeof(alpn));
        if (at_net_ssl_alpn_set(linkid, i, alpn) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
    }
    for (; i < 6; i++) {
        at_net_ssl_alpn_set(linkid, i, NULL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslccipher(int argc, const char **argv)
{
    const int *ciphersuites = mbedtls_ssl_list_ciphersuites();

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int i = 0; ciphersuites[i] != 0; i++) {
        at_report_string("+CIPSSLCCIPHER:%d,0x%04X", i, (unsigned int)ciphersuites[i]);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslccipher(int argc, const char **argv)
{
    int linkid = 0;
    int count;
    int offset = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : 2;
    int ciphersuites[AT_CMD_MAX_PARA];
    const int *supported = mbedtls_ssl_list_ciphersuites();

    if (argc < offset) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    if (offset == 2) {
        if (!at_net_recv_arg_get_number(argv[0], &linkid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
    }

    if (!at_net_recv_arg_get_number(argv[offset - 1], &count) ||
        count < 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (count != argc - offset) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int i = 0; i < count; i++) {
        const char *arg = argv[offset + i];
        const int *suite = supported;
        char *end;
        long value;
        int base;

        if (!arg || arg[0] < '0' || arg[0] > '9') {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        if (arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X')) {
            base = 16;
        } else {
            base = 10;
        }

        errno = 0;
        value = strtol(arg, &end, base);
        if (errno || end == arg || *end ||
            value <= 0 || value > 0xffff) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        while (*suite && *suite != value) {
            suite++;
        }
        if (*suite == 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        ciphersuites[i] = (int)value;
    }

    int ret = at_net_ssl_cipher_set(linkid, ciphersuites, count);
    if (ret < 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslcpsk(int argc, const char **argv)
{
    int links;
    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        links = 1;
    } else {
        links = AT_NET_CLIENT_HANDLE_MAX;
    }

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int linkid = 0; linkid < links; linkid++) {
        char *psk, *hint;
        int psk_len, hint_len;

        at_net_ssl_psk_get(linkid, &psk, &psk_len,
                           &hint, &hint_len);

        at_report_string("+CIPSSLCPSK:%d,\"%s\",\"%s\"\r\n",
                         linkid, psk, hint);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslcpsk(int argc, const char **argv)
{
    int linkid = 0;
    char psk[32 + 1] = {0};
    char hint[32 + 1] = {0};
    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_STRING(0, psk, sizeof(psk));
        AT_CMD_PARSE_STRING(1, hint, sizeof(hint));
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
        AT_CMD_PARSE_STRING(1, psk, sizeof(psk));
        AT_CMD_PARSE_STRING(2, hint, sizeof(hint));
    }
    at_net_ssl_psk_set(linkid, psk, strlen(psk), hint, strlen(hint));
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslcpskhex(int argc, const char **argv)
{
    int links;

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        links = 1;
    } else {
        links = AT_NET_CLIENT_HANDLE_MAX;
    }

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int linkid = 0; linkid < links; linkid++) {
        char *psk, *hint;
        int psk_len, hint_len;
        char output[128];
        int offset = 0, n;

        at_net_ssl_psk_get(linkid, &psk, &psk_len, &hint, &hint_len);

        n = snprintf(output + offset, sizeof(output) - offset, "+CIPSSLCPSKHEX:%d,\"", linkid);
        if (n > 0) {
            offset += n;
        }

        for (int i = 0; i < psk_len; i++) {
            n = snprintf(output + offset, sizeof(output) - offset, "%02x", (unsigned char)psk[i]);
            if (n > 0) {
                offset += n;
            }
        }

        n = snprintf(output + offset, sizeof(output) - offset, "\",\"%s\"\r\n", hint);
        if (n > 0) {
            offset += n;
        }

        at_report_string("%s", output);
    }

    return AT_RESULT_CODE_OK;
}

static int _str_to_hex(const char *str, uint8_t *hex)
{
    int i;
    int len = 0;

    len = strlen(str) / 2;

    for (i = 0; i < len; i++) {
        sscanf(str, "%02x", &hex[i]);
        str += 2;
    }

    return len;
}

static int at_setup_cmd_cipsslcpskhex(int argc, const char **argv)
{
    int linkid = 0, psk_len;
    char psk[64 + 1] = {0};
    char psk_hex[32] = {0};
    char hint[32 + 1] = {0};

    if (at_net_config->mux_mode == NET_LINK_SINGLE) {
        AT_CMD_PARSE_STRING(0, psk, sizeof(psk));
        AT_CMD_PARSE_STRING(1, hint, sizeof(hint));
    } else {
        AT_CMD_PARSE_NUMBER(0, &linkid);
        if (!at_net_client_id_is_valid(linkid) && linkid != AT_NET_CLIENT_HANDLE_MAX) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
        }
        AT_CMD_PARSE_STRING(1, psk, sizeof(psk));
        AT_CMD_PARSE_STRING(2, hint, sizeof(hint));
    }

    size_t hex_len = strlen(psk);
    if (hex_len % 2 != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    psk_len = utils_hex2bin(psk, hex_len, (uint8_t *)psk_hex, sizeof(psk_hex));
    if (psk_len != hex_len / 2) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_net_ssl_psk_set(linkid, psk_hex, psk_len, hint, strlen(hint));

    return AT_RESULT_CODE_OK;
}
static int at_query_cmd_cipsslspsk(int argc, const char **argv)
{
    int linkid = 0;
    char *psk, *hint;
    int psk_len, hint_len;

    at_net_ssl_server_psk_get(linkid, &psk, &psk_len, &hint, &hint_len);
    at_report_string("+CIPSSLSPSK:\"%s\",\"%s\"\r\n", psk, hint);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslspsk(int argc, const char **argv)
{
    int linkid = 0;
    char psk[32 + 1] = {0};
    char hint[32 + 1] = {0};
    AT_CMD_PARSE_STRING(0, psk, sizeof(psk));
    AT_CMD_PARSE_STRING(1, hint, sizeof(hint));
    at_net_ssl_server_psk_set(linkid, psk, strlen(psk), hint, strlen(hint));
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslspskhex(int argc, const char **argv)
{
    int linkid = 0;
    char *psk, *hint;
    int psk_len, hint_len;
    char output[128] = {0};
    int offset = 0, n;

    at_net_ssl_server_psk_get(linkid, &psk, &psk_len, &hint, &hint_len);

    n = snprintf(output + offset, sizeof(output) - offset, "+CIPSSLSPSKHEX:\"");
    offset += n;

    for (int i = 0; i < psk_len; i++) {
        n = snprintf(output + offset, sizeof(output) - offset, "%02x", (unsigned char)psk[i]);
        offset += n;
    }

    n = snprintf(output + offset, sizeof(output) - offset, "\",\"%s\"\r\n", hint);
    offset += n;

    at_report_string("%s", output);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslspskhex(int argc, const char **argv)
{
    int linkid = 0;
    int psk_len;
    char psk[64] = {0};
    char psk_hex[32] = {0};
    char hint[32] = {0};

    AT_CMD_PARSE_STRING(0, psk, sizeof(psk));
    AT_CMD_PARSE_STRING(1, hint, sizeof(hint));

    psk_len = _str_to_hex(psk, (uint8_t *)psk_hex);

    at_net_ssl_server_psk_set(linkid, psk_hex, psk_len, hint, strlen(hint));

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsto(int argc, const char **argv)
{
    at_report_string("+CIPSTO:%d\r\n", at_net_config->server_timeout);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsto(int argc, const char **argv)
{
    int timeout;

    AT_CMD_PARSE_NUMBER(0, &timeout);
    if (timeout < 0 || timeout > 7200) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_net_poll_start(timeout * 1000) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_net_config->server_timeout = (net_server_timeout)timeout;
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_savetranslink(int argc, const char **argv)
{
    net_trans_link link = {0};
    int mode;
    int port = 333;
    char remote_host[65];
    char type[8] = "TCP";
    int valid = 0, param_valid = 0;
    int param = 0, ca_enable = 0, netif = 0;

    AT_CMD_PARSE_NUMBER(0, &mode);
#if defined(CONFIG_BLUETOOTH_APP)
    if (mode == 2) {
        int role, tx_service, tx_char, rx_service, rx_char;
        char address[18];
        uint8_t mac[6];
        if (argc != 7) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        AT_CMD_PARSE_NUMBER(1, &role);
        AT_CMD_PARSE_NUMBER(2, &tx_service);
        AT_CMD_PARSE_NUMBER(3, &tx_char);
        AT_CMD_PARSE_NUMBER(4, &rx_service);
        AT_CMD_PARSE_NUMBER(5, &rx_char);
        AT_CMD_PARSE_STRING(6, address, sizeof(address));
        if ((role != 1 && role != 2) || tx_service < 1 || tx_service > UINT8_MAX || tx_char < 1 ||
            tx_char > UINT8_MAX || rx_service < 1 || rx_service > UINT8_MAX || rx_char < 1 || rx_char > UINT8_MAX ||
            strlen(address) != 17) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        for (size_t i = 0; i < sizeof(mac); i++) {
            const char *octet = address + 3 * i;
            if (utils_hex2bin(octet, 2, &mac[sizeof(mac) - 1 - i], 1) != 1 ||
                (i < sizeof(mac) - 1 && octet[2] != ':')) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
        }
        const struct at_ble_spp_config config = { tx_service, tx_char, rx_service, rx_char, 1 };
        link = at_net_config->trans_link;
        link.enable = 0;
        if (at_config_write(AT_CONFIG_KEY_NET_TRANS_LINK, &link, sizeof(link)) != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
        at_net_config->trans_link = link;
        if (at_ble_spp_save(role, &config, mac)) {
            return AT_RESULT_CODE_ERROR;
        }
        return AT_RESULT_CODE_OK;
    }
#endif
    if (mode == 0) {
        if (argc != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
    } else if (mode == 1) {
        if (argc < 3 || argc > 5) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        AT_CMD_PARSE_STRING(1, remote_host, sizeof(remote_host));
        AT_CMD_PARSE_NUMBER(2, &port);
        AT_CMD_PARSE_OPT_STRING(3, type, sizeof(type), valid);
        AT_CMD_PARSE_OPT_NUMBER(4, &param, param_valid);
        strlcpy(link.remote_host, remote_host, sizeof(link.remote_host));
    } else if (mode == 3) {
        if (argc > 5) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        AT_CMD_PARSE_OPT_NUMBER(1, &port, valid);
        AT_CMD_PARSE_OPT_STRING(2, type, sizeof(type), valid);
        AT_CMD_PARSE_OPT_NUMBER(3, &ca_enable, valid);
        AT_CMD_PARSE_OPT_NUMBER(4, &netif, valid);
        if (ca_enable < 0 || ca_enable > 1 || netif < 0 || netif > 3) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        link.ca_enable = ca_enable;
        link.netif = netif;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (mode == 1 || mode == 3) {
        if (port < 0 || port > 65535) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (strcmp(type, "TCP") == 0 || strcmp(type, "SSL") == 0 ||
            strcmp(type, "TCPv6") == 0 || strcmp(type, "SSLv6") == 0) {
            if (mode == 1) {
                if (param_valid && (param < 0 || param > 7200)) {
                    return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                }
                link.keep_alive = param_valid ? param : at_net_config->tcp_opt[0].keep_alive;
            } else if (strcmp(type, "SSL") != 0 && strcmp(type, "SSLv6") != 0) {
                link.ca_enable = 0;
            }
        } else if (mode == 1 && (strcmp(type, "UDP") == 0 || strcmp(type, "UDPv6") == 0)) {
            if (param < 0 || param > 65535) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            link.local_port = param;
        } else {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
#if !LWIP_IPV6
        if (strstr(type, "v6")) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
        }
#endif
        strlcpy(link.type, type, sizeof(link.type));
        link.remote_port = port;
    }
    (void)valid;
#if defined(CONFIG_BLUETOOTH_APP)
    if (at_ble_spp_save(0, NULL, NULL)) {
        return AT_RESULT_CODE_ERROR;
    }
#endif
    link.enable = mode;
    if (at_config_write(AT_CONFIG_KEY_NET_TRANS_LINK, &link, sizeof(link)) != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_net_config->trans_link = link;
    if (mode == 1 && !strstr(type, "UDP")) {
        at_net_config->tcp_opt[0].keep_alive = link.keep_alive;
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsntpcfg(int argc, const char **argv)
{
    int enable, servernum, timezone;

    enable = at_net_config->sntp_cfg.enable;
    servernum = at_net_config->sntp_cfg.servernum;
    timezone = at_net_config->sntp_cfg.timezone;
    if (timezone < -12 || timezone > 14) {
        timezone = timezone/100;
    }
    if (enable) {
        if (servernum == 1) {
            at_report_string("+CIPSNTPCFG:1,%d,\"%s\"\r\n", timezone,
                at_net_config->sntp_cfg.server1);
        } else if (servernum == 2) {
            at_report_string("+CIPSNTPCFG:1,%d,\"%s\",\"%s\"\r\n", timezone,
                at_net_config->sntp_cfg.server1,
                at_net_config->sntp_cfg.server2);
        } else if (servernum == 3) {
            at_report_string("+CIPSNTPCFG:1,%d,\"%s\",\"%s\",\"%s\"\r\n", timezone,
                at_net_config->sntp_cfg.server1,
                at_net_config->sntp_cfg.server2,
                at_net_config->sntp_cfg.server3);
        }
    } else {
        at_report_string("+CIPSNTPCFG:0,%d\r\n", timezone);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsntpcfg(int argc, const char **argv)
{
    int enable;
    int timezone = 0;
    char server1[64];
    char server2[64];
    char server3[64];
    int timezone_valid = 0;
    int server1_valid = 0;
    int server2_valid = 0;
    int server3_valid = 0;

    AT_CMD_PARSE_NUMBER(0, &enable);
    if (argc > 1 && !at_arg_is_null(argv[1])) {
        const char *arg = argv[1];

        if (arg[0] == '+' && arg[1] >= '0' && arg[1] <= '9') {
            arg++;
        }
        if (!at_net_recv_arg_get_number(arg, &timezone)) {
            AT_CMD_PRINTF("para parse error!\r\n");
            at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(1));
            return AT_RESULT_CODE_ERROR;
        }
        timezone_valid = 1;
    }
    AT_CMD_PARSE_OPT_STRING(2, server1, sizeof(server1), server1_valid);
    AT_CMD_PARSE_OPT_STRING(3, server2, sizeof(server2), server2_valid);
    AT_CMD_PARSE_OPT_STRING(4, server3, sizeof(server3), server3_valid);

    if (enable != 0 && enable != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (timezone < -1259 || timezone > 1459 || timezone % 100 < -59 || timezone % 100 > 59) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    LOCK_TCPIP_CORE();
    at_net_sntp_stop();
    at_net_config->sntp_cfg.enable = enable;
    at_net_config->sntp_cfg.servernum = 0;
    if (timezone_valid) {
        at_net_config->sntp_cfg.timezone = timezone;
    } else {
        at_net_config->sntp_cfg.timezone = 0;
    }
    if (server1_valid == 0 && server2_valid == 0 && server3_valid == 0) {
        at_net_config->sntp_cfg.servernum = 3;
        strlcpy(at_net_config->sntp_cfg.server1, "cn.ntp.org.cn", sizeof(at_net_config->sntp_cfg.server1));
        strlcpy(at_net_config->sntp_cfg.server2, "ntp.sjtu.edu.cn", sizeof(at_net_config->sntp_cfg.server2));
        strlcpy(at_net_config->sntp_cfg.server3, "us.pool.ntp.org", sizeof(at_net_config->sntp_cfg.server3));
    } else {
        at_net_config->sntp_cfg.server1[0] = '\0';
        at_net_config->sntp_cfg.server2[0] = '\0';
        at_net_config->sntp_cfg.server3[0] = '\0';
        if (server1_valid) {
            strlcpy(at_net_config->sntp_cfg.server1, server1, sizeof(at_net_config->sntp_cfg.server1));
            at_net_config->sntp_cfg.servernum = 1;
        }
        if (server2_valid) {
            strlcpy(at_net_config->sntp_cfg.server2, server2, sizeof(at_net_config->sntp_cfg.server2));
            at_net_config->sntp_cfg.servernum = 2;
        }
        if (server3_valid) {
            strlcpy(at_net_config->sntp_cfg.server3, server3, sizeof(at_net_config->sntp_cfg.server3));
            at_net_config->sntp_cfg.servernum = 3;
        }
    }

    at_net_sntp_notify_reset(enable);
    if (enable == 1) {
        at_net_sntp_start();
    }
    UNLOCK_TCPIP_CORE();
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsntptime(int argc, const char **argv)
{
    struct timespec tp;
    char time_buf[32];

    at_net_sntp_gettime(&tp);

    ctime_r(&tp.tv_sec, time_buf);

    time_buf[strlen(time_buf)-1] = '\0'; // delete last 0x0A

    at_report_string("+CIPSNTPTIME:%s\r\n", time_buf);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsntpintv(int argc, const char **argv)
{
    at_report_string("+CIPSNTPINTV:%d\r\n", at_net_config->sntp_intv.interval);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsntpintv(int argc, const char **argv)
{
    int interval;

    AT_CMD_PARSE_NUMBER(0, &interval);

    if (interval < 15 || interval > 4294967) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    LOCK_TCPIP_CORE();
    at_net_config->sntp_intv.interval = interval;
    if (at_net_sntp_is_start()) {
        at_net_sntp_stop();
        at_net_sntp_start();
    }
    UNLOCK_TCPIP_CORE();
    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
static int at_mdns_result_payload_len(at_net_mdns_result_t *result)
{
    int len = 0;
    int i;

    len += snprintf(NULL, 0, "IF=%u\r\n", result->netif);
    len += snprintf(NULL, 0, "IP=%u\r\n", result->ip_type);
    if (result->ptr[0]) {
        len += snprintf(NULL, 0, "PTR=%s\r\n", result->ptr);
    }
    if (result->srv[0]) {
        len += snprintf(NULL, 0, "SRV=%s:%u\r\n", result->srv, result->port);
    }
    for (i = 0; i < result->txt_num; i++) {
        len += snprintf(NULL, 0, "TXT=%s\r\n", result->txt[i]);
    }
    for (i = 0; i < result->a_num; i++) {
        len += snprintf(NULL, 0, "A=%s\r\n", result->a[i]);
    }
    for (i = 0; i < result->aaaa_num; i++) {
        len += snprintf(NULL, 0, "AAAA=%s\r\n", result->aaaa[i]);
    }

    return len;
}

static void at_mdns_result_output(at_net_mdns_result_t *result)
{
    int i;

    at_report_string("+MDNS:%d,\r\n", at_mdns_result_payload_len(result));
    at_report_string("IF=%u\r\n", result->netif);
    at_report_string("IP=%u\r\n", result->ip_type);
    if (result->ptr[0]) {
        at_report_string("PTR=%s\r\n", result->ptr);
    }
    if (result->srv[0]) {
        at_report_string("SRV=%s:%u\r\n", result->srv, result->port);
    }
    for (i = 0; i < result->txt_num; i++) {
        at_report_string("TXT=%s\r\n", result->txt[i]);
    }
    for (i = 0; i < result->a_num; i++) {
        at_report_string("A=%s\r\n", result->a[i]);
    }
    for (i = 0; i < result->aaaa_num; i++) {
        at_report_string("AAAA=%s\r\n", result->aaaa[i]);
    }
}

#define AT_MDNS_QUERY_NAME_MAX_LEN 64

static int at_mdns_parse_query_name(const char *arg, char *name, int index)
{
    size_t len = strlen(arg);

    if (len < 2 || arg[0] != '"' || arg[len - 1] != '"') {
        at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(index));
        return 0;
    }

    len = LWIP_MIN(len - 2, AT_MDNS_QUERY_NAME_MAX_LEN);
    memcpy(name, arg + 1, len);
    name[len] = '\0';
    return 1;
}

static int at_setup_cmd_mdns(int argc, const char **argv)
{
    int mode;
    char hostname[AT_MDNS_QUERY_NAME_MAX_LEN + 1] = {0};
    char service[AT_MDNS_QUERY_NAME_MAX_LEN + 1] = {0};
    char instance[AT_MDNS_QUERY_NAME_MAX_LEN + 1] = {0};
    char proto[5] = "_tcp";
    char txt_items[AT_NET_MDNS_TXT_ITEM_MAX_NUM][AT_NET_MDNS_TXT_ITEM_MAX_LEN] = {0};
    at_net_mdns_result_t *results = NULL;
    int port = 0;
    int query_type = 0;
    int option_index;
    int instance_valid = 0;
    int proto_valid = 0;
    int txt_count = 0;
    int txt_count_valid = 0;
    int timeout_ms = AT_NET_MDNS_QUERY_TIMEOUT_DEFAULT_MS;
    int timeout_valid = 0;
    int max_results = 1;
    int max_results_valid = 0;
    int result_count = 0;
    int ret;
    int i;

    AT_CMD_PARSE_NUMBER(0, &mode);

    if (mode == 0) {
        if (argc != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }
        ret = at_net_mdns_stop();
        if (ret != 0) {
            return AT_RESULT_WITH_SUB_CODE(ret);
        }
        return AT_RESULT_CODE_OK;
    } else if (mode == 1) {
        if (argc < 4) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }

        AT_CMD_PARSE_STRING(1, hostname, AT_NET_MDNS_LABEL_MAX_LEN + 1);
        AT_CMD_PARSE_STRING(2, service, AT_NET_MDNS_LABEL_MAX_LEN + 1);
        AT_CMD_PARSE_NUMBER(3, &port);
        AT_CMD_PARSE_OPT_STRING(4, instance, AT_NET_MDNS_LABEL_MAX_LEN + 1, instance_valid);
        AT_CMD_PARSE_OPT_STRING(5, proto, sizeof(proto), proto_valid);
        AT_CMD_PARSE_OPT_NUMBER(6, &txt_count, txt_count_valid);

        if (port <= 0 || port > 65535) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        if (!instance_valid) {
            strlcpy(instance, hostname, sizeof(instance));
        }
        if (!proto_valid) {
            strlcpy(proto, "_tcp", sizeof(proto));
        }

        if (txt_count_valid) {
            if (txt_count < 1 || txt_count > AT_NET_MDNS_TXT_ITEM_MAX_NUM ||
                argc != 7 + txt_count * 2) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }

            for (i = 0; i < txt_count; i++) {
                char key[AT_NET_MDNS_TXT_ITEM_MAX_LEN] = {0};
                char value[AT_NET_MDNS_TXT_ITEM_MAX_LEN] = {0};
                int len;

                AT_CMD_PARSE_STRING(7 + i * 2, key, sizeof(key));
                AT_CMD_PARSE_STRING(8 + i * 2, value, sizeof(value));
                len = snprintf(txt_items[i], sizeof(txt_items[i]), "%s=%s", key, value);
                if (len < 0 || len >= (int)sizeof(txt_items[i])) {
                    return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_LENGTH_MISMATCH);
                }
            }
        } else if (argc > 6) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
        }

        ret = at_net_mdns_start(hostname, service, (uint16_t)port,
                                instance, proto, txt_items,
                                (uint8_t)txt_count);
        if (ret != 0) {
            return AT_RESULT_WITH_SUB_CODE(ret);
        }
        return AT_RESULT_CODE_OK;
    } else if (mode != 2) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (argc < 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    AT_CMD_PARSE_NUMBER(1, &query_type);
    switch (query_type) {
        case AT_NET_MDNS_QUERY_PTR:
            if (argc < 4 || argc > 6) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
            }
            if (!at_mdns_parse_query_name(argv[2], service, 2)) {
                return AT_RESULT_CODE_ERROR;
            }
            AT_CMD_PARSE_STRING(3, proto, sizeof(proto));
            option_index = 4;
            break;
        case AT_NET_MDNS_QUERY_TXT:
        case AT_NET_MDNS_QUERY_SRV:
        case AT_NET_MDNS_QUERY_TXT_SRV:
            if (argc < 5 || argc > 7) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
            }
            if (!at_mdns_parse_query_name(argv[2], instance, 2) ||
                !at_mdns_parse_query_name(argv[3], service, 3)) {
                return AT_RESULT_CODE_ERROR;
            }
            AT_CMD_PARSE_STRING(4, proto, sizeof(proto));
            option_index = 5;
            break;
        case AT_NET_MDNS_QUERY_A:
        case AT_NET_MDNS_QUERY_AAAA:
        case AT_NET_MDNS_QUERY_A_AAAA:
            if (argc < 3 || argc > 5) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
            }
            if (!at_mdns_parse_query_name(argv[2], hostname, 2)) {
                return AT_RESULT_CODE_ERROR;
            }
            option_index = 3;
            break;
        default:
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    AT_CMD_PARSE_OPT_NUMBER(option_index, &timeout_ms, timeout_valid);
    AT_CMD_PARSE_OPT_NUMBER(option_index + 1, &max_results, max_results_valid);

    if (!timeout_valid) {
        timeout_ms = AT_NET_MDNS_QUERY_TIMEOUT_DEFAULT_MS;
    }
    if (!max_results_valid) {
        max_results = 1;
    }

    if (timeout_ms < AT_NET_MDNS_QUERY_TIMEOUT_MIN_MS ||
        timeout_ms > AT_NET_MDNS_QUERY_TIMEOUT_MAX_MS ||
        max_results <= 0 || max_results > AT_NET_MDNS_QUERY_RESULT_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    /* The AT query accepts 64 bytes, but each DNS wire label can use only 63. */
    hostname[AT_NET_MDNS_LABEL_MAX_LEN] = '\0';
    service[AT_NET_MDNS_LABEL_MAX_LEN] = '\0';
    instance[AT_NET_MDNS_LABEL_MAX_LEN] = '\0';

    results = at_malloc(sizeof(*results) * max_results);
    if (!results) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    ret = at_net_mdns_query(query_type, hostname, instance, service, proto,
                           timeout_ms, results, max_results, &result_count);
    if (ret != 0) {
        at_free(results);
        return AT_RESULT_WITH_SUB_CODE(ret);
    }

    for (i = 0; i < result_count; i++) {
        at_mdns_result_output(&results[i]);
    }
    at_free(results);
    return AT_RESULT_CODE_OK;
}
#endif

static int at_query_cmd_cipreconnintv(int argc, const char **argv)
{
    at_report_string("+CIPRECONNINTV:%d\r\n", at_net_config->reconn_intv);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipreconnintv(int argc, const char **argv)
{
    int reconn_intv;

    AT_CMD_PARSE_NUMBER(0, &reconn_intv);
    if (reconn_intv < 1 || reconn_intv > 36000) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_net_config->reconn_intv = (net_reconn_intv)reconn_intv;
    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_RECONN_INTV);
    }
    return AT_RESULT_CODE_OK;
}

static int _ping_callback(int ping_time)
{
    if (ping_time >= 0) {
        at_report_string("+PING:%d\r\n", ping_time);
        at_response_result(AT_RESULT_CODE_OK);
    } else {
        at_report_string("+PING:%s\r\n", "TIMEOUT");
        at_response_result(AT_RESULT_CODE_ERROR);
    }
    return 0;
}

static int at_setup_cmd_ping(int argc, const char **argv)
{
    // TODO: FIXME
#if 1
    char hostname[128];
    struct hostent *hostinfo;

    AT_CMD_PARSE_STRING(0, hostname, sizeof(hostname));
    hostinfo = gethostbyname(hostname);
    if (!hostinfo) {
        _ping_callback(-1);
        return AT_RESULT_CODE_IGNORE;
    }
#if LWIP_IPV6
        if (IP_IS_V6((ip_addr_t *)hostinfo->h_addr) && !at_net_config->ipv6_enable) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
#endif
    if (!ping_api_init(1000, 64, 1, 1000, (ip_addr_t *)hostinfo->h_addr, _ping_callback)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_IGNORE;
#endif
}

#ifdef CONFIG_WIFI_IPERF
static int at_iperf_redirect(void)
{
    enum wifi_iperf_status status = wifi_iperf_status_get();
    if (status == WIFI_IPERF_IDLE) {
        return 0;
    }
    return status == WIFI_IPERF_CURRENT_TASK || strcmp(pcTaskGetName(NULL), "RX") == 0;
}

static int at_setup_cmd_iperf(int argc, const char **argv)
{
    int is_server = 0;
    int is_udp = 0;
    int t, t_valid = 0;
    int p, p_valid = 0;
    int ip_valid = 0;
    char ipaddr[32] = {0};
    char type[4] = {0};
    char direct[3] = {0};
    char buffer[128];

    AT_CMD_PARSE_STRING(0, direct, sizeof(direct));
    AT_CMD_PARSE_STRING(1, type, sizeof(type));
    AT_CMD_PARSE_OPT_STRING(2, ipaddr, sizeof(ipaddr), ip_valid);
    AT_CMD_PARSE_OPT_NUMBER(3, &t, t_valid);
    AT_CMD_PARSE_OPT_NUMBER(4, &p, p_valid);

    if (strcmp(direct, "TX") == 0) {
        is_server = 0;
    } else if (strcmp(direct, "RX") == 0) {
        is_server = 1;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_TYPE_MISMATCH);
    }

    if (strcmp(type, "TCP") == 0) {
        is_udp = 0;
    } else if (strcmp(type, "UDP") == 0) {
        is_udp = 1;
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_TYPE_MISMATCH);
    }

    if (!t_valid) {
        t = 10;
    }

    if (!p_valid) {
        p = 5001;
    }

    if (!is_server && !ip_valid) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    if (wifi_iperf_status_get() != WIFI_IPERF_IDLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }

    snprintf(buffer, sizeof(buffer),
             "iperf "\
             "%s "\
             "%s "\
             "%s "\
             "%s "\
             "-i 1 "\
             "-t %d "\
             "-p %d\r\n",
             is_udp?"-u":"",
             is_server?"-s":"-c",
             is_server?"":ipaddr,
             (is_udp && !is_server)?"-b 200M":"",
             t,
             p);

    printf(buffer);
    at_output_redirect_register(at_iperf_redirect);
    shell_exe_cmd((uint8_t *)buffer, (uint16_t)strlen(buffer));

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_iperf_stop(int argc, const char **argv)
{
    shell_exe_cmd((uint8_t *)"iperf stop\r\n", (uint16_t)strlen("iperf stop\r\n"));

    return AT_RESULT_CODE_OK;
}

#endif /* CONFIG_WIFI_IPERF */

#define AT_NET_SSL_NOT_AUTH         0
#define AT_NET_SSL_CLIENT_AUTH      1
#define AT_NET_SSL_SERVER_AUTH      2
#define AT_NET_SSL_BOTH_AUTH        3

static int at_setup_cmd_cipsslcconf(int argc, const char **argv)
{
    int linkid = 0, auth_mode;
    int pki_number = 0, ca_number = 0;
    int offset = at_net_config->mux_mode == NET_LINK_SINGLE ? 0 : 1;

    if (argc < offset + 1 || argc > offset + 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if ((offset && !at_net_recv_arg_get_number(argv[0], &linkid)) ||
        !at_net_recv_arg_get_number(argv[offset], &auth_mode)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc > offset + 1 && !at_arg_is_null(argv[offset + 1]) &&
        !at_net_recv_arg_get_number(argv[offset + 1], &pki_number)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc > offset + 2 && !at_arg_is_null(argv[offset + 2]) &&
        !at_net_recv_arg_get_number(argv[offset + 2], &ca_number)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    int ret = at_net_ssl_client_conf_set(linkid, auth_mode, pki_number, ca_number);
    if (ret < 0) {
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_cipsslcconf(int argc, const char **argv)
{
    int links = at_net_config->mux_mode == NET_LINK_SINGLE ? 1 : AT_NET_CLIENT_HANDLE_MAX;

    if (argc != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    for (int id = 0; id < links; id++) {
        int auth_mode, pki_number, ca_number;
        int ret = at_net_ssl_client_conf_get(id, &auth_mode, &pki_number, &ca_number);
        if (ret < 0) {
            return AT_RESULT_WITH_SUB_CODE(-ret);
        }

        at_report_string("+CIPSSLCCONF:%d,%d,%d,%d", id, auth_mode, pki_number, ca_number);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_cipsslsconf(int argc, const char **argv)
{
    int linkid = 0, auth_mode;
    char cert_file[32] = {0};
    char key_file[32] = {0};
    char ca_file[32] = {0};
    int cert_file_valid = 0, key_file_valid = 0, ca_file_valid = 0;

    if (at_net_config->mux_mode != NET_LINK_MULT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    AT_CMD_PARSE_NUMBER(0, &auth_mode);
    AT_CMD_PARSE_OPT_STRING(1, cert_file, sizeof(cert_file), cert_file_valid);
    AT_CMD_PARSE_OPT_STRING(2, key_file, sizeof(key_file), key_file_valid);
    AT_CMD_PARSE_OPT_STRING(3, ca_file, sizeof(ca_file), ca_file_valid);

    if (auth_mode < AT_NET_SSL_NOT_AUTH || auth_mode > AT_NET_SSL_BOTH_AUTH) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (auth_mode == AT_NET_SSL_NOT_AUTH) {
        at_net_ssl_server_path_set(linkid, NULL, NULL, NULL);
    } else if (auth_mode == AT_NET_SSL_CLIENT_AUTH) {
        if (ca_file_valid == 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        if (!file_exists(ca_file)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }

        if (at_net_ssl_verify_credential_file(ca_file) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        at_net_ssl_server_path_set(linkid, ca_file, NULL, NULL);
    } else if (auth_mode == AT_NET_SSL_SERVER_AUTH) {
        if (cert_file_valid == 0 || key_file_valid == 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        if (!file_exists(cert_file) || !file_exists(key_file)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }

        if (at_net_ssl_verify_cert_key_pair(cert_file, key_file) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        at_net_ssl_server_path_set(linkid, NULL, cert_file, key_file);
    } else if (auth_mode == AT_NET_SSL_BOTH_AUTH) {
        if (cert_file_valid == 0 || key_file_valid == 0 || ca_file_valid == 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        if (!file_exists(cert_file) || !file_exists(key_file) || !file_exists(ca_file)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }

        if ((at_net_ssl_verify_cert_key_pair(cert_file, key_file) != 0) ||
            (at_net_ssl_verify_credential_file(ca_file) != 0)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        at_net_ssl_server_path_set(linkid, ca_file, cert_file, key_file);
    }

    strlcpy(at_net_config->sslsconf[linkid].ca_file, ca_file, sizeof(at_net_config->sslsconf[linkid].ca_file));
    strlcpy(at_net_config->sslsconf[linkid].cert_file, cert_file, sizeof(at_net_config->sslsconf[linkid].cert_file));
    strlcpy(at_net_config->sslsconf[linkid].key_file, key_file, sizeof(at_net_config->sslsconf[linkid].key_file));

    if (at->store) {
        at_net_config_save(AT_CONFIG_KEY_NET_SSLSCONF);
    }

    return AT_RESULT_CODE_OK;
}


static int at_query_cmd_cipsslsconf(int argc, const char **argv)
{
    int linkid = 0, auth_mode = 0;
    const char *ca, *cert, *key;

    at_net_ssl_server_path_get(linkid, &ca, &cert, &key);

    if (strlen(ca)) {
        auth_mode |= 1;
    }

    if (strlen(cert) && strlen(key)) {
        auth_mode |= 2;
    }

    at_report_string("+CIPSSLSCONF:%d,\"%s\",\"%s\",\"%s\"\r\n", auth_mode, cert, key, ca);

    return AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_net_cmd[] = {
#ifdef CONFIG_BSP_LWIP_NETIF_EMAC
    {"+CIPETH", at_eth_ip_get, at_eth_ip_set, NULL, 1, 3},
    {"+CIPETHMAC", at_eth_mac_get, at_eth_mac_set, NULL, 1, 1},
#endif
#ifdef AT_NET_OTA
    {"+USEROTA", NULL, at_setup_userota, NULL, 1, 5},
    {"+CIPFWVER", at_query_cipfwver, NULL, NULL, 0, 0},
    {"+CIUPDATE", at_query_ciupdate, at_setup_ciupdate, at_exec_ciupdate, 1, 4},
#endif
    {"+CIPSEND", NULL, at_setup_cmd_cipsend, at_exe_cmd_cipsend, 1, 4},
    {"+CIPRECVDATA", NULL, at_setup_cmd_ciprecvdata, NULL, 1, 3},
    {"+CIFSR", NULL, NULL, at_exe_cmd_cifsr, 0, 0},
    {"+CIPV6", at_query_cmd_cipv6, at_setup_cmd_cipv6, NULL, 1, 1},
    {"+CIPDNS", at_query_cmd_cipdns, at_setup_cmd_cipdns, NULL, 1, 4},
    {"+CIPDOMAIN", NULL, at_setup_cmd_cipdomain, NULL, 1, 4},
    {"+CIPSTATE", at_query_cmd_cipstate, NULL, NULL, 0, 0},
    {"+CIPSTART", NULL, at_setup_cmd_cipstart, NULL, 3, 8},
    {"+CIPSTARTEX", NULL, at_setup_cmd_cipstartex, NULL, 3, 7},
    {"+CIPTCPOPT", at_query_cmd_ciptcport, at_setup_cmd_ciptcport, NULL, 1, 5},
    {"+CIPCLOSE", NULL, at_setup_cmd_cipclose, at_exe_cmd_cipclose, 1, 1},
    {"+CIPCONNPERSIST", at_query_cmd_cipconnpersist, at_setup_cmd_cipconnpersist, NULL, 1, 2},
    {"+CIPSENDL", NULL, at_setup_cmd_cipsendl, NULL, 1, 4},
    {"+CIPSENDLCFG", at_query_cmd_cipsendlcfg, at_setup_cmd_cipsendlcfg, NULL, 1, 2},
    {"+CIPSENDEX", NULL, at_setup_cmd_cipsendex, NULL, 1, 4},
    {"+CIPDINFO", at_query_cmd_cipdinfo, at_setup_cmd_cipdinfo, NULL, 1, 1},
    {"+CIPEVT", at_query_cmd_cipevt, at_setup_cmd_cipevt, NULL, 1, 1},
    {"+CIPMUX", at_query_cmd_cipmux, at_setup_cmd_cipmux, NULL, 1, 1},
    {"+CIPMODE", at_query_cmd_cipmode, at_setup_cmd_cipmode, NULL, 1, 1},
    {"+CIPRECVTYPE", at_query_cmd_ciprecvtype, at_setup_cmd_ciprecvtype, NULL, 1, 3},
    {"+CIPRECVMODE", at_query_cmd_ciprecvmode, at_setup_cmd_ciprecvmode, NULL, 1, 1},
    {"+CIPRECVBUF", at_query_cmd_ciprecvbuf, at_setup_cmd_ciprecvbuf, NULL, 1, 2},
    {"+CIPRECVLEN", at_query_cmd_ciprecvlen, NULL, NULL, 0, 0},
    {"+CIPSERVER", at_query_cmd_cipserver, at_setup_cmd_cipserver, NULL, 1, 5},
    {"+CIPSERVERMAXCONN", at_query_cmd_cipservermaxconn, at_setup_cmd_cipservermaxconn, NULL, 1, 1},
    {"+CIPSSLCCONF", at_query_cmd_cipsslcconf, at_setup_cmd_cipsslcconf, NULL, 1, 4},
    {"+CIPSSLSCONF", at_query_cmd_cipsslsconf, at_setup_cmd_cipsslsconf, NULL, 1, 4},
    {"+CIPSSLCCN", at_query_cmd_cipsslccn, at_setup_cmd_cipsslccn, NULL, 1, 2},
    {"+CIPSSLCSNI", at_query_cmd_cipsslcsni, at_setup_cmd_cipsslcsni, NULL, 1, 2},
    {"+CIPSSLCALPN", at_query_cmd_cipsslcalpn, at_setup_cmd_cipsslcalpn, NULL, 1, 7},
    {"+CIPSSLCCIPHER", at_query_cmd_cipsslccipher, at_setup_cmd_cipsslccipher, NULL, 1, AT_CMD_MAX_PARA - 1},
    {"+CIPSSLCPSK", at_query_cmd_cipsslcpsk, at_setup_cmd_cipsslcpsk, NULL, 2, 3},
    {"+CIPSSLCPSKHEX", at_query_cmd_cipsslcpskhex, at_setup_cmd_cipsslcpskhex, NULL, 2, 3},
    {"+CIPSSLSPSK", at_query_cmd_cipsslspsk, at_setup_cmd_cipsslspsk, NULL, 1, 2},
    {"+CIPSSLSPSKHEX", at_query_cmd_cipsslspskhex, at_setup_cmd_cipsslspskhex, NULL, 1, 2},
    {"+CIPSTO", at_query_cmd_cipsto, at_setup_cmd_cipsto, NULL,  1, 1},
#ifdef AT_NET_WEBSERVER
    {"+WEBSERVER", NULL, at_setup_webserver, NULL, 1, 3},
#endif
    {"+SAVETRANSLINK", NULL, at_setup_cmd_savetranslink, NULL, 1, 7},
    {"+CIPSNTPCFG", at_query_cmd_cipsntpcfg, at_setup_cmd_cipsntpcfg, NULL, 1, 5},
    {"+CIPSNTPTIME", at_query_cmd_cipsntptime, NULL, NULL, 0, 0},
    {"+CIPSNTPINTV", at_query_cmd_cipsntpintv, at_setup_cmd_cipsntpintv, NULL, 1, 1},
#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
    {"+MDNS", NULL, at_setup_cmd_mdns, NULL, 1, 47},
#endif
    {"+CIPRECONNINTV", at_query_cmd_cipreconnintv, at_setup_cmd_cipreconnintv, NULL, 1, 1},
    {"+PING", NULL, at_setup_cmd_ping, NULL, 1, 1},
#ifdef CONFIG_WIFI_IPERF
    {"+IPERF", NULL, at_setup_cmd_iperf, NULL, 2, 5},
    {"+IPERFSTOP", NULL, NULL, at_setup_cmd_iperf_stop, 0, 0},
#endif
    {NULL, NULL, NULL, NULL, 0, 0},
};

bool at_net_cmd_regist(void)
{
    if (at_net_config_init() < 0) {
        return false;
    }
    at_net_dns_load();

    at_net_ssl_enc_storage_init();

    at_net_start();

    at_register_function(at_net_config_default, at_net_stop);

    if (at_cmd_register(at_net_cmd, sizeof(at_net_cmd) / sizeof(at_net_cmd[0])) == 0)
        return true;
    else
        return false;
}
