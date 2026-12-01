/**
  ******************************************************************************
  * @file    at_net_main.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#include <FreeRTOS.h>
#include <lwip/sys.h>
#include <lwip/netdb.h>
#include <lwip/netif.h>
#include <lwip/sockets.h>
#include <lwip/tcpip.h>
#include "lwip/ip_addr.h"
#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
#include <lwip/apps/mdns.h>
#include <lwip/prot/dns.h>
#endif
#include <errno.h>
#include <mbedtls/platform_util.h>
#include <at_net_sntp.h>
#include <wifi_mgmr_ext.h>
#include "at_pal.h"

#include "at_main.h"
#include "at_core.h"
#include "at_config.h"
#include "at_base_config.h"
#include "at_kv.h"
#include "lfs.h"
#include "at_fs.h"
#include "at_net_main.h"
#include "at_net_config.h"
#include "at_net_cmd.h"
#include "at_net_ssl.h"
#include "at_wifi_config.h"
#include "at_wifi_main.h"
#include <lwip/dns.h>
#include "at_utils_crypto.h"
#include "utils_hex.h"

extern int at_wifi_sta_ip4_addr_get(uint32_t *ip, uint32_t *mask, uint32_t *gw, uint32_t *dns);

#define AT_LOCAL_LOOP_SOCKET_PORT  (9000)
#define AT_UDP_MAX_BUFFER_LEN      (1470)
#define AT_UDPV6_MAX_BUFFER_LEN    (1450)
#define AT_NET_TASK_STACK_SIZE     (1024)
#define AT_NET_TASK_PRIORITY_LOW   (27)
#define AT_NET_TASK_PRIORITY_HIGH  (28)
#define AT_NET_RECV_BUF_SIZE       (5760)
#define AT_NET_IPD_DATA_MAX        (2920)
#define AT_NET_UDP_RECV_MAX        (5760)
#define AT_NET_RECV_FRAME_CAPACITY LWIP_MAX(AT_NET_RECV_BUF_SIZE, TCP_WND)
#define AT_NET_RECV_FRAME_OVERHEAD (AT_NET_RECV_HEADROOM + sizeof(AT_CMD_MSG_OK) - 1)
#define AT_NET_CLOSE_TIMEOUT_MS    (10000)
#define AT_NET_SEND_BUF_SIZE       (1024*8)
#define AT_NET_PRINTF              printf
#define AT_NET_DEBUG               printf

#define AT_NET_SSL_FILE_TAG        "ENC:"
#define AT_NET_SSL_FILE_TAG_LEN    4
#define AT_NET_SSL_FILE_IV_LEN     16
#define AT_NET_SSL_FILE_RSV_LEN    44
#define AT_NET_SSL_FILE_HEADER_LEN sizeof(at_net_ssl_file_header_t)

typedef struct {
    char    tag[AT_NET_SSL_FILE_TAG_LEN];
    uint8_t iv[AT_NET_SSL_FILE_IV_LEN];
    uint8_t reserved[AT_NET_SSL_FILE_RSV_LEN];
} __attribute__((packed)) at_net_ssl_file_header_t;

#define CHECK_NET_CLIENT_ID_VALID(id) \
    if (!at_net_client_id_is_valid(id)) { \
        AT_NET_PRINTF("client id is invalid\r\n"); \
        return -1; \
    }

#define CHECK_NET_SERVER_ID_VALID(id) \
    if (!at_net_server_id_is_valid(id)) { \
        AT_NET_PRINTF("server id is invalid\r\n"); \
        return -1; \
    }

#define os_get_time_ms() ((xPortIsInsideInterrupt())?(xTaskGetTickCountFromISR()):(xTaskGetTickCount()))
#define udp_server_close(fd) udp_client_close(fd)

typedef enum {
    NET_CLIENT_TCP = 0,
    NET_CLIENT_UDP,
    NET_CLIENT_SSL,
} net_client_type;

typedef enum {
    NET_SERVER_TCP = 0,
	NET_SERVER_UDP,
    NET_SERVER_SSL,
} net_server_type;

typedef enum {
    NET_IPDINFO_CONNECTED = 0,
    NET_IPDINFO_DISCONNECTED,
    NET_IPDINFO_RECVDATA
} net_ipdinfo_type;

typedef struct {
    int valid;
    net_client_type type;
    int fd;
    void *priv;

    ip_addr_t remote_ip;
    ip_addr_t local_ip;
    ip_addr_t bind_ip;
    uint8_t netif_index;
    volatile uint8_t netif_lost;
    uint16_t remote_port;
    uint16_t local_port;
    uint8_t udp_mode;
    uint8_t tetype;
    uint16_t recv_timeout;
    uint32_t recv_time;
    uint32_t disconnect_time;

    int keep_alive;
    int so_linger;
    int tcp_nodelay;
    int so_sndtimeo;
    uint32_t recvbuf_size;

    uint8_t recv_mode;
    uint8_t recv_report_mode;
    uint8_t connecting;
    uint8_t ipd_notified;
    uint8_t recv_reading;
    uint8_t close_requested;
    uint8_t close_pending;
    uint8_t close_force;

    uint8_t conn_persist;

    char *ssl_hostname;
    char ssl_common_name[255];
    char *ssl_alpn[6];
    int ssl_alpn_num;
    int *ssl_ciphersuites;
    char ssl_psk[33];
    char ssl_pskhint[33];
    uint8_t ssl_psklen;
    uint8_t ssl_pskhint_len;
    uint8_t socket_accept;
}at_net_client_handle;

typedef struct {
    int valid;
    net_server_type type;
    int fd;

    uint16_t port;
    uint16_t recv_timeout;
    uint8_t ca_enable;
    bool require_ssl_credentials;
    uint8_t close_requested;
    uint8_t close_clients;
    int8_t client_max;
    int8_t client_num;
    int netif;

    uint8_t is_ipv6;
    char ca_path[32];
    char cert_path[32];
    char priv_key_path[32];
    char ssl_psk[32];
    char ssl_pskhint[32];
    uint8_t ssl_psklen;
    uint8_t ssl_pskhint_len;
}at_net_server_handle;

static at_net_client_handle *g_at_client_handle = NULL;
static at_net_server_handle *g_at_server_handle = NULL;
static SemaphoreHandle_t net_mutex;
/* Order: receive-report mutex before net_mutex; never wait for output under net_mutex. */
static SemaphoreHandle_t net_report_mutex;
static uint8_t net_recv_frame_default[AT_NET_RECV_FRAME_CAPACITY + AT_NET_RECV_FRAME_OVERHEAD];
static uint8_t *net_recv_frame = net_recv_frame_default;
static uint32_t net_recv_frame_capacity = AT_NET_RECV_FRAME_CAPACITY;
/* Close completion is signalled after CLOSED/socket close, under net_mutex. */
static SemaphoreHandle_t net_close_done;
static uint32_t net_close_pending;
static TimerHandle_t net_timer;
static uint8_t g_at_net_task_is_start = 0;
static uint8_t g_at_net_sntp_is_start = 0;
static char g_at_net_savelink_host[sizeof(((net_trans_link *)0)->remote_host)];
static int wake_socket_fd = -1;

static int net_main_wakeup(void);
static void net_poll_passive_ipd(void);
static void net_poll_close(void);
static void _net_server_close(int evtid, void *arg);
static int net_server_ssl_create(uint16_t port, int max_conn, int timeout, int ca_enable,
                                 uint8_t is_ipv6, int netif, bool require_credentials);
#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE && LWIP_NETIF_EXT_STATUS_CALLBACK
static void at_net_mdns_remove_interface_locked(struct netif *netif);
#endif
static struct {
    uint8_t pending;
    uint8_t created;
    uint8_t passthrough;
    uint8_t netif;
    uint8_t ca_enable;
    uint16_t port;
    char type[7];
    ip_addr_t local_ip;
    uint64_t retry_at;
} g_saved_server;

static int net_socket_accept(int fd, int type, uint16_t port, uint16_t timeout, uint8_t num, uint8_t max_conn, uint8_t is_ipv6, int keepalive, bool udp_force);

static void sockaddr_to_ipaddr(const struct sockaddr *sa, ip_addr_t *ipaddr)
{
    if (sa->sa_family == AF_INET) {
        const struct sockaddr_in *sa_in = (const struct sockaddr_in *)sa;
        ip4_addr_set_u32(ip_2_ip4(ipaddr), sa_in->sin_addr.s_addr);
        IP_SET_TYPE(ipaddr, IPADDR_TYPE_V4);
    }
#if defined(CFG_IPV6) && CFG_IPV6
    else if (sa->sa_family == AF_INET6) {
        const struct sockaddr_in6 *sa_in6 = (const struct sockaddr_in6 *)sa;
        ip6_addr_t *ip6addr = ip_2_ip6(ipaddr);

        memcpy(ip6addr->addr, sa_in6->sin6_addr.un.u32_addr, sizeof(ip6addr->addr));
        if (sa_in6->sin6_scope_id != 0) {
            ip6_addr_set_zone(ip6addr, (u8_t)sa_in6->sin6_scope_id);
        } else {
            ip6_addr_clear_zone(ip6addr);
        }
        IP_SET_TYPE_VAL(*ipaddr, IPADDR_TYPE_V6);
    }
#endif
    else {
        AT_NET_PRINTF("Unsupported address family: %d\n", sa->sa_family);
    }
}

static int ip_multicast_enable(int fd, ip_addr_t *ipaddr)
{
    if (fd < 0) {
        return -1;
    }
    if (!ip_addr_ismulticast(ipaddr)) {
        return -1;
    }
#if LWIP_IGMP
    char optval;
    /* Close multicast loop. */
    optval =0;
    if (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, (char *) &optval, sizeof(optval))) {
        AT_NET_PRINTF("sock set multicast loop failed\r\n");
        return -1;
    }

    /* Set multicast interface. */
#if defined(CFG_IPV6) && CFG_IPV6
    if (IP_IS_V6(ipaddr)) {
        struct in6_addr addr6;
        memset((void *)&addr6, 0, sizeof(struct in6_addr));
        addr6 = in6addr_any;
        if (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF,(char *)&addr6, sizeof(addr6))) {
            AT_NET_PRINTF("sock set multicast interface failed\r\n");
            return -1;
        }
    } else
#endif
    {
        struct in_addr addr;
        memset((void *)&addr, 0, sizeof(struct in_addr));
        addr.s_addr = htonl(INADDR_ANY);
        if (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF,(char *)&addr, sizeof(addr))) {
            AT_NET_PRINTF("sock set multicast interface failed\r\n");
            return -1;
        }
    }

    /* Setup time-to-live. */
    optval = 10; /* Hop count */
    if (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &optval, sizeof(optval))) {
        AT_NET_PRINTF("sock set multicast ttl failed\r\n");
        return -1;
    }

    /* Add membership to receiving socket. */
#if defined(CFG_IPV6) && CFG_IPV6
    if (IP_IS_V6(ipaddr)) {
        struct ipv6_mreq mreq6;
        memset(&mreq6, 0, sizeof(struct ipv6_mreq));
        mreq6.ipv6mr_interface = 0;
        memcpy(&mreq6.ipv6mr_multiaddr, ipaddr, sizeof(mreq6.ipv6mr_multiaddr));
        if (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *) &mreq6, sizeof(mreq6))) {
            AT_NET_PRINTF("sock set add membership failed\r\n");
            return -1;
        }
    } else
#endif
    {
        struct ip_mreq mreq;
        memset(&mreq, 0, sizeof(struct ip_mreq));
        mreq.imr_interface.s_addr = htonl(INADDR_ANY);
        mreq.imr_multiaddr.s_addr = ip4_addr_get_u32(ip_2_ip4(ipaddr));
        if (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *) &mreq, sizeof(mreq))) {
            AT_NET_PRINTF("sock set add membership failed\r\n");
            return -1;
        }
    }

#endif
    return 0;
}

static int so_keepalive_enable(int fd, int idle, int interval, int count)
{
    int keepAlive = 1;
    int keepIdle = idle;
    int keepInterval = interval;
    int keepCount = count;

    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (void*)&keepAlive, sizeof(keepAlive))) {
        AT_NET_PRINTF("sock enable tcp keepalive failed\r\n");
        return -1;
    }
    if (setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, (void*)&keepIdle, sizeof(keepIdle))) {
        AT_NET_PRINTF("sock set tcp keepidle failed\r\n");
        return -1;
    }
    if (setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, (void*)&keepInterval, sizeof(keepInterval))) {
        AT_NET_PRINTF("sock set tcp keepintvl failed\r\n");
        return -1;
    }
    if (setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, (void*)&keepCount, sizeof(keepCount))) {
        AT_NET_PRINTF("sock set tcp keepcnt failed\r\n");
        return -1;
    }

    return 0;
}

static int so_keepalive_disable(int fd)
{
    int keepAlive = 0;
    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (void*)&keepAlive, sizeof(keepAlive))) {
        AT_NET_PRINTF("sock disable tcp keepalive failed\r\n");
        return -1;
    }

    return 0;
}

static int so_linger_enable(int fd, int linger)
{
    struct linger so_linger;
    so_linger.l_onoff = 1;
    so_linger.l_linger = linger;
    if (setsockopt(fd, SOL_SOCKET, SO_LINGER, &so_linger, sizeof(so_linger))) {
        AT_NET_PRINTF("sock set enable linger failed\r\n");
        return -1;
    }

    return 0;
}

static int so_linger_disable(int fd)
{
    struct linger so_linger;
    so_linger.l_onoff = 0;
    so_linger.l_linger = 0;
    if (setsockopt(fd, SOL_SOCKET, SO_LINGER, &so_linger, sizeof(so_linger))) {
        AT_NET_PRINTF("sock set disable linger failed\r\n");
        return -1;
    }

    return 0;
}

static int so_sndtimeo_enable(int fd, int timeout_ms)
{
    struct timeval tv;
    tv.tv_sec = timeout_ms/1000;
    tv.tv_usec = (timeout_ms%1000)*1000;

    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (char*) &tv, sizeof(struct timeval))) {
        AT_NET_PRINTF("sock enable send timeout failed\r\n");
        return -1;
    }

    return 0;
}

static int so_localport_get(int fd)
{
    struct sockaddr_in local_addr;
    int n = sizeof(local_addr);

    getsockname(fd, (struct sockaddr *) &local_addr, (socklen_t *)&n);
    return ntohs(local_addr.sin_port);
}

static int __attribute__((unused)) so_recvsize_get(int fd)
{
    int bytes;

    if (ioctl(fd, FIONREAD, &bytes) != 0)
        return -1;
    return bytes;
}

static int tcp_nodelay_enable(int fd)
{
    int on = 1;

    if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on))) {
        AT_NET_PRINTF("sock set enable tcp nodelay\r\n");
        return -1;
    }

    return 0;
}

static int tcp_nodelay_disable(int fd)
{
    int on = 0;

    if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on))) {
        AT_NET_PRINTF("sock set disable tcp nodelay\r\n");
        return -1;
    }

    return 0;
}

#define UDP_LOCALPORT_BASE 50000
#define UDP_LOCALPORT_RANGE 10000
static uint16_t udp_localport_rand(void)
{
    uint16_t port = UDP_LOCALPORT_BASE + ((random()) % UDP_LOCALPORT_RANGE);
    return port;
}

static void net_timer_callback_func(TimerHandle_t xTimer)
{
    net_main_wakeup();
}

static inline void poll_timeout_update(int id)
{
    g_at_client_handle[id].recv_time = os_get_time_ms();
}

static int net_socket_bind(int fd, const ip_addr_t *remote_ip, const ip_addr_t *local_ip, uint16_t port)
{
#if LWIP_IPV6
    if (IP_IS_V6(remote_ip)) {
        struct sockaddr_in6 addr = {0};
        addr.sin6_family = AF_INET6;
        addr.sin6_port = htons(port);
        addr.sin6_scope_id = ip6_addr_zone(ip_2_ip6(remote_ip));
        if (local_ip) {
            memcpy(&addr.sin6_addr, ip_2_ip6(local_ip), sizeof(addr.sin6_addr));
            if (ip6_addr_has_zone(ip_2_ip6(local_ip))) {
                addr.sin6_scope_id = ip6_addr_zone(ip_2_ip6(local_ip));
            }
        }
        return bind(fd, (struct sockaddr *)&addr, sizeof(addr));
    }
#endif
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (local_ip) {
        addr.sin_addr.s_addr = ip4_addr_get_u32(ip_2_ip4(local_ip));
    }
    return bind(fd, (struct sockaddr *)&addr, sizeof(addr));
}

int at_net_tcp_socket_connect(const ip_addr_t *ipaddr, uint16_t port, uint32_t timeout, const ip_addr_t *local_ip,
                              int *socket_errno)
{
    int fd;
    int res;
    int socket_error;

    //struct hostent *hostinfo;
    struct sockaddr_in addr;

    AT_NET_PRINTF("tcp client connect %s:%d\r\n", ipaddr_ntoa(ipaddr), port);
    /*hostinfo = gethostbyname(host);
    if (!hostinfo) {
        AT_NET_PRINTF("gethostbyname failed\r\n");
        return -1;
    }*/

#if defined(CFG_IPV6) && CFG_IPV6
    struct sockaddr_in6 addr6 = {0};
    if(IP_IS_V6(ipaddr)) {
        if ( (fd =  socket(AF_INET6, SOCK_STREAM, IPPROTO_IPV6))  < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }

        memcpy(&addr6.sin6_addr, ipaddr, sizeof(addr6.sin6_addr));
        addr6.sin6_family = AF_INET6;
        addr6.sin6_port = htons(port);
        if (ip6_addr_has_zone(ip_2_ip6(ipaddr))) {
            addr6.sin6_scope_id = ip6_addr_zone(ip_2_ip6(ipaddr));
        }
    } else
#endif
    {
        if ( (fd =  socket(AF_INET, SOCK_STREAM, 0))  < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }

        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_len = sizeof(addr);
        addr.sin_port = htons(port);
        //addr.sin_addr.s_addr = ((struct in_addr *) hostinfo->h_addr)->s_addr;
        addr.sin_addr.s_addr = ip_addr_get_ip4_u32(ipaddr);
    }

    int on= 1;
    res = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on) );
    if (res != 0) {
        socket_error = errno;
        AT_NET_PRINTF("setsockopt failed, res:%d\r\n", res);
        res = -AT_SUB_CMD_EXEC_FAIL;
        goto _fail;
    }

    if (local_ip && net_socket_bind(fd, ipaddr, local_ip, 0) != 0) {
        socket_error = errno;
        res = -AT_SUB_OP_ADDR_ERROR;
        goto _fail;
    }

    if (timeout) {
        u32_t nonblocking = 1;
        if (ioctlsocket(fd, FIONBIO, &nonblocking) < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }
#if defined(CFG_IPV6) && CFG_IPV6
        if(IP_IS_V6(ipaddr)) {
            res = connect(fd, (struct sockaddr *)&addr6, sizeof(addr6));
        } else
#endif
        {
            res = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
        }

        if (res < 0 && errno != EINPROGRESS) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }

        fd_set writefds;
        FD_ZERO(&writefds);
        FD_SET(fd, &writefds);

        struct timeval tv;
        tv.tv_sec = timeout/1000;
        tv.tv_usec = (timeout%1000)*1000;

        res = select(fd + 1, NULL, &writefds, NULL, &tv);
        if (res == 0) {
            socket_error = ETIMEDOUT;
            res = -AT_SUB_TIMEOUT;
            goto _fail;
        }
        if (res < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }

        socklen_t len = sizeof(socket_error);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &len) < 0) {
            socket_error = errno;
        }
        if (socket_error != 0) {
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }
        nonblocking = 0;
        if (ioctlsocket(fd, FIONBIO, &nonblocking) < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }
    } else {
#if defined(CFG_IPV6) && CFG_IPV6
        if(IP_IS_V6(ipaddr)) {
            res = connect(fd, (struct sockaddr *)&addr6, sizeof(addr6));
        } else
#endif
        {
            res = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
        }

        if (res < 0) {
            socket_error = errno;
            res = -AT_SUB_CMD_EXEC_FAIL;
            goto _fail;
        }
    }
    return fd;

_fail:
    if (socket_errno) {
        *socket_errno = socket_error;
    }
    AT_NET_PRINTF("connect failed:%d\r\n", res);
    if (fd >= 0) {
        close(fd);
    }
    return res;
}

static int tcp_connected()
{
    int i;
    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (at_net_client_is_connected(i)) {
            if (g_at_client_handle[i].type != NET_CLIENT_UDP) {
                return 1;
            }
        }
    }
    return 0;
}

static int tcp_client_close(int fd)
{
    AT_NET_PRINTF("tcp client close\r\n");
    if (fd >= 0) {
        close(fd);
    }

    return 0;
}

static int tcp_client_send(int fd, void *buffer, int length)
{
    if (fd >= 0) {
        return send(fd, buffer, length, 0);
    }
    return 0;
}

static int udp_client_connect(uint16_t port, ip_addr_t *ipaddr, const ip_addr_t *local_ip,
                              int *socket_errno)
{
    int fd;
    int family = AF_INET;
    unsigned char loop= 0;
    int so_broadcast=1;
#if defined(CFG_IPV6) && CFG_IPV6
    if (IP_IS_V6(ipaddr)) {
        family = AF_INET6;
    }
#endif
    fd = socket(family, SOCK_DGRAM, 0);
    if (fd < 0) {
        if (socket_errno) {
            *socket_errno = errno;
        }
        return -AT_SUB_CMD_EXEC_FAIL;
    }
    AT_NET_PRINTF("udp client connect port %d\r\n", port);

    setsockopt(fd, SOL_SOCKET,SO_BROADCAST, &so_broadcast, sizeof(so_broadcast));
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop));

    if (net_socket_bind(fd, ipaddr, local_ip, port) != 0) {
        if (socket_errno) {
            *socket_errno = errno;
        }
        close(fd);
        return -AT_SUB_OP_ADDR_ERROR;
    }

    return fd;
}

static int udp_client_close(int fd)
{
    AT_NET_PRINTF("udp client close\r\n");
    if (fd >= 0) {
        close(fd);
    }

    return 0;
}

static int udp_client_send(int fd, void *buffer, int length, ip_addr_t *ipaddr, uint16_t port)
{
    int ret;
    uint32_t send_len = 0;

    if (fd >= 0) {
#if defined(CFG_IPV6) && CFG_IPV6
        if (IP_IS_V6(ipaddr)) {
            struct sockaddr_in6 toaddr6;
            memset(&toaddr6, 0, sizeof(toaddr6));
            toaddr6.sin6_family = AF_INET6;
            memcpy(&toaddr6.sin6_addr, ipaddr, sizeof(toaddr6.sin6_addr));
            toaddr6.sin6_port = htons(port);
            if (ip6_addr_has_zone(ip_2_ip6(ipaddr))) {
                toaddr6.sin6_scope_id = ip6_addr_zone(ip_2_ip6(ipaddr));
            }
            while (send_len < length) {

                ret = sendto(fd, ((uint8_t *)buffer) + send_len, (length - send_len > AT_UDPV6_MAX_BUFFER_LEN) ? AT_UDPV6_MAX_BUFFER_LEN : (length - send_len),
                        0, (struct sockaddr *)&toaddr6, sizeof(struct sockaddr_in6));
                if (ret <= 0) {
                    break;
                }
                send_len += ret;
            }
        } else
#endif
        {
            struct sockaddr_in toaddr;
            memset(&toaddr, 0, sizeof(toaddr));
            toaddr.sin_family = AF_INET;
            toaddr.sin_addr.s_addr = ip_addr_get_ip4_u32(ipaddr);
            toaddr.sin_port = htons(port);

            while (send_len < length) {

                ret = sendto(fd, ((uint8_t *)buffer) + send_len, (length - send_len > AT_UDP_MAX_BUFFER_LEN) ? AT_UDP_MAX_BUFFER_LEN : (length - send_len),
                        0, (struct sockaddr *)&toaddr, sizeof(struct sockaddr_in));
                if (ret <= 0) {
                    break;
                }
                send_len += ret;
            }
        }

        return send_len;
        //printf("sendto ret:%d len:%d\r\n", ret, length);
    }
    return 0;
}

static int net_ssl_load_mfg(const char *mfg_namespace, int index, bool prefer_default_key, char **buf, int *len)
{
    char key[AT_KV_NAME_MAX + 1];
    void *value = NULL;
    uint8_t type;
    int size = snprintf(key, sizeof(key), "%s.%d", mfg_namespace, index);

    if (index < 0 || size < 0 || size >= sizeof(key)) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    size = at_kv_get(mfg_namespace, prefer_default_key ? mfg_namespace : key, &type, &value);
    if (prefer_default_key && size == LFS_ERR_NOENT) {
        size = at_kv_get(mfg_namespace, key, &type, &value);
    }
    if (size <= 0 || size == INT_MAX || type != AT_KV_BINARY) {
        free(value);
        return -AT_SUB_CMD_EXEC_FAIL;
    }
    if (buf == NULL) {
        free(value);
        return 0;
    }
    *buf = at_calloc(1, (size_t)size + 1);
    if (!*buf) {
        free(value);
        return -AT_SUB_NO_MEMORY;
    }
    memcpy(*buf, value, size);
    free(value);
    /* PEM parsers require a terminating NUL in the supplied length; DER does not. */
    *len = size + (strstr(*buf, "-----BEGIN ") != NULL && (*buf)[size - 1] != '\0');
    return 0;
}

int at_net_ssl_load_mfg(const char *mfg_namespace, int index, char **buf, int *len)
{
    return net_ssl_load_mfg(mfg_namespace, index, false, buf, len);
}

int at_net_ssl_load_mfg_default(const char *mfg_namespace, char **buf, int *len)
{
    return net_ssl_load_mfg(mfg_namespace, 0, true, buf, len);
}

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
typedef struct {
    const char *namespace;
    const char *cert;
    const char *key;
    int cert_len;
    int key_len;
    int index;
} net_ssl_credential_match_t;

static int net_ssl_pem_length(const char *data, int len)
{
    if (len > 0 && data[len - 1] == '\0' && strstr(data, "-----BEGIN ")) {
        return len - 1;
    }
    return len;
}

static int net_ssl_mfg_matches(const char *namespace, int index, const char *data, int len)
{
    char *stored = NULL;
    int stored_len = 0;
    if (at_net_ssl_load_mfg(namespace, index, &stored, &stored_len) != 0) {
        return 0;
    }
    len = net_ssl_pem_length(data, len);
    int matches = len > 0 && len == net_ssl_pem_length(stored, stored_len) &&
                  memcmp(data, stored, len) == 0;
    if (strcmp(namespace, "client_key") == 0) {
        mbedtls_platform_zeroize(stored, stored_len);
    }
    at_free(stored);
    return matches;
}

static int net_ssl_find_credential(const char *name, uint8_t type, void *arg)
{
    net_ssl_credential_match_t *match = arg;
    size_t prefix_len = strlen(match->namespace);
    if (type != AT_KV_BINARY || strncmp(name, match->namespace, prefix_len) ||
        name[prefix_len] != '.') {
        return 0;
    }
    const char *number = name + prefix_len + 1;
    char *end;
    if (*number < '0' || *number > '9' || (*number == '0' && number[1])) {
        return 0;
    }
    long index = strtol(number, &end, 10);
    if (*end || index < 0 || index >= INT_MAX ||
        !net_ssl_mfg_matches(match->namespace, (int)index, match->cert, match->cert_len) ||
        (match->key && !net_ssl_mfg_matches("client_key", (int)index, match->key, match->key_len))) {
        return 0;
    }
    match->index = (int)index;
    return 1;
}

int at_net_ssl_client_conf_migrate(const net_ssl_conf_t *legacy, net_ssl_client_conf_t *conf)
{
    char *ca = NULL, *cert = NULL, *key = NULL;
    int ca_len = 0, cert_len = 0, key_len = 0;
    net_ssl_client_conf_t next = {0};
    int ret = -1;

    if (!memchr(legacy->ca_file, '\0', sizeof(legacy->ca_file)) ||
        !memchr(legacy->cert_file, '\0', sizeof(legacy->cert_file)) ||
        !memchr(legacy->key_file, '\0', sizeof(legacy->key_file))) {
        return -1;
    }

    if (legacy->ca_file[0]) {
        if (at_load_file(legacy->ca_file, &ca, &ca_len) != 0 || ca_len <= 0) {
            goto done;
        }
        net_ssl_credential_match_t match = {
            .namespace = "client_ca", .cert = ca, .cert_len = ca_len, .index = -1,
        };
        if (at_kv_foreach(match.namespace, net_ssl_find_credential, &match) != 1) {
            goto done;
        }
        next.auth_mode |= 2;
        next.ca_number = match.index;
    }
    if (legacy->cert_file[0] || legacy->key_file[0]) {
        if (!legacy->cert_file[0] || !legacy->key_file[0] ||
            at_load_file(legacy->cert_file, &cert, &cert_len) != 0 || cert_len <= 0 ||
            at_net_ssl_load_file_decrypt(legacy->key_file, &key, &key_len) != 0 || key_len <= 0) {
            goto done;
        }
        net_ssl_credential_match_t match = {
            .namespace = "client_cert", .cert = cert, .cert_len = cert_len,
            .key = key, .key_len = key_len, .index = -1,
        };
        if (at_kv_foreach(match.namespace, net_ssl_find_credential, &match) != 1) {
            goto done;
        }
        next.auth_mode |= 1;
        next.pki_number = match.index;
    }

    *conf = next;
    ret = 0;
done:
    at_free(ca);
    at_free(cert);
    if (key) {
        mbedtls_platform_zeroize(key, key_len);
        at_free(key);
    }
    return ret;
}
#endif

static int ssl_client_connect(int id, ip_addr_t *ipaddr, uint16_t port, void **priv, uint32_t timeout,
                              const ip_addr_t *local_ip, int *socket_errno)
{
    int fd;
    int auth_mode, pki_number, ca_number;
    void *handle;
    ssl_conn_param_t ssl_param = {0};
    struct timeval tv = {0};

    int ret = at_net_ssl_client_conf_get(id, &auth_mode, &pki_number, &ca_number);
    if (ret < 0) {
        return ret;
    }
    if (auth_mode == AT_NET_SSL_AUTH_RECONFIGURE) {
        return -AT_SUB_NOT_ALLOWED;
    }
    if (auth_mode < 0 || auth_mode > 3) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }

    if (timeout) {
        ssl_param.handshake_deadline_ms = at_current_ms_get() + timeout;
    }

    AT_NET_PRINTF("ssl client connect %s:%d\r\n", ipaddr_ntoa(ipaddr), port);

    fd = at_net_tcp_socket_connect(ipaddr, port, timeout, local_ip, socket_errno);
    if (fd < 0) {
        AT_NET_PRINTF("tcp_client_connect fd:%d\r\n", fd);
        return fd;
    }

    ret = at_net_ssl_cn_get(id, ssl_param.common_name, sizeof(ssl_param.common_name));
    if (ret == 0) {
        ret = at_net_ssl_cipher_copy(id, &ssl_param.ciphersuites);
    }
    if (ret < 0) {
        goto error;
    }

    if (auth_mode & 2) {
        ret = at_net_ssl_load_mfg("client_ca", ca_number, &ssl_param.ca_cert, &ssl_param.ca_cert_len);
        if (ret < 0) {
            goto error;
        }
    }
    if (auth_mode & 1) {
        ret = at_net_ssl_load_mfg("client_cert", pki_number, &ssl_param.own_cert, &ssl_param.own_cert_len);
        if (ret == 0) {
            ret = at_net_ssl_load_mfg("client_key", pki_number,
                                    &ssl_param.private_cert, &ssl_param.private_cert_len);
        }
        if (ret < 0) {
            goto error;
        }
        if (mbedtls_ssl_verify_cert_key_match(ssl_param.own_cert, ssl_param.own_cert_len,
                                             ssl_param.private_cert, ssl_param.private_cert_len) != 0) {
            ret = -AT_SUB_PARA_VALUE_INVALID;
            goto error;
        }
    }

    ssl_param.alpn = at_net_ssl_alpn_get(id, &ssl_param.alpn_num);
    at_net_ssl_psk_get(id, &ssl_param.psk, &ssl_param.psk_len, &ssl_param.pskhint, &ssl_param.pskhint_len);
    ssl_param.sni = at_net_ssl_sni_get(id);

    handle = mbedtls_ssl_connect(fd, &ssl_param);
    if (handle == NULL) {
        AT_NET_PRINTF("mbedtls_ssl_connect handle NULL, fd:%d\r\n", fd);
        ret = ssl_param.handshake_deadline_ms && at_current_ms_get() >= ssl_param.handshake_deadline_ms ?
            -AT_SUB_TIMEOUT : -AT_SUB_CMD_EXEC_FAIL;
        goto error;
    }

    if (timeout) {
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }

    *priv = handle;
    at_free(ssl_param.ca_cert);
    at_free(ssl_param.own_cert);
    at_free(ssl_param.private_cert);

    return fd;

error:
    close(fd);
    at_free(ssl_param.ciphersuites);
    at_free(ssl_param.ca_cert);
    at_free(ssl_param.own_cert);
    at_free(ssl_param.private_cert);
    return ret;
}

static int ssl_client_close(int fd, void *priv)
{
    AT_NET_PRINTF("ssl client close\r\n");
    if (priv)
        mbedtls_ssl_close(priv);
    if (fd >= 0)
        close(fd);

    return 0;
}

static int ssl_client_send(int fd, void *buffer, int length, void *priv)
{
    if (fd >= 0 && priv)
        return mbedtls_ssl_send(priv, buffer, length);

    return 0;
}

static int udp_server_create(uint16_t port, int listen, uint8_t is_ipv6)
{
    int fd;
    struct sockaddr_in servaddr;
    int on;
    struct timeval timeout = { 0 };

    AT_NET_PRINTF("udp server create port %d\r\n", port);

#if defined(CFG_IPV6) && CFG_IPV6
    struct sockaddr_in6 addr6 = {0};
    if (is_ipv6) {
        if ( (fd =  socket(AF_INET6, SOCK_DGRAM, 0))  < 0) {
            AT_NET_PRINTF("socket create failed\r\n");
            return -2;
        }

        memset(&addr6, 0, sizeof(addr6));
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = htons(port);
        //TODO: By default, this is associated with the STA netif.
        //Note: This modification will no longer be applicable when IPv6 is supported in AP mode.
        addr6.sin6_scope_id = netif_get_index(netif_find("wl1"));

    } else
#endif
    {
        if ( (fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
            return -1;
        }

        memset(&servaddr, 0, sizeof(servaddr));
        servaddr.sin_family = AF_INET;
        servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
        servaddr.sin_port = htons(port);
    }

#if defined(CFG_IPV6) && CFG_IPV6
    if (is_ipv6) {
        on= 0;
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &on, sizeof(on));
    }
#endif

    on= 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#if defined(CFG_IPV6) && CFG_IPV6
    if (is_ipv6) {
        if (bind(fd, (struct sockaddr*)&addr6, sizeof(addr6)) < 0) {
            close(fd);
            return -2;
        }
    } else
#endif
    {
        if (bind(fd, (struct sockaddr*)&servaddr, sizeof(servaddr)) < 0) {
            close(fd);
            return -2;
        }
    }

    timeout.tv_sec = 5;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    return fd;
}

static int at_net_server_bind_netif(int fd, int netif_id)
{
    struct ifreq req = {0};
    struct netif *wanted = NULL;
    struct netif *nif;

    if (netif_id == 0) {
        return 0;
    }
    if (netif_id < 1 || netif_id > 3) {
        return -1;
    }

    LOCK_TCPIP_CORE();
    if (netif_id == 1) {
        wanted = at_wifi_netif_get(AT_WIFI_VIF_STA);
    } else if (netif_id == 2) {
        wanted = at_wifi_netif_get(AT_WIFI_VIF_AP);
    }
    NETIF_FOREACH(nif) {
        if ((netif_id != 3 && nif == wanted) ||
            (netif_id == 3 && nif->name[0] == 'e' && nif->name[1] == 'x')) {
            netif_index_to_name(netif_get_index(nif), req.ifr_name);
            break;
        }
    }
    UNLOCK_TCPIP_CORE();

    if (!req.ifr_name[0]) {
        errno = ENODEV;
        return -1;
    }
    return setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, &req, sizeof(req));
}

static int tcp_server_create(uint16_t port, int listen, uint8_t is_ipv6, int netif)
{
    int fd;
    struct sockaddr_in servaddr;
    int on;
    int error;

    AT_NET_PRINTF("tcp server create port %d\r\n", port);

#if !defined(CFG_IPV6) || !CFG_IPV6
    if (is_ipv6) {
        return -EAFNOSUPPORT;
    }
#endif
#if defined(CFG_IPV6) && CFG_IPV6
    struct sockaddr_in6 addr6 = {0};
    if (is_ipv6) {
        if ( (fd =  socket(AF_INET6, SOCK_STREAM, 0))  < 0) {
            error = errno;
            AT_NET_PRINTF("socket create failed\r\n");
            return -error;
        }

        memset(&addr6, 0, sizeof(addr6));
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = htons(port);
    } else
#endif
    {
        if ( (fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            return -errno;
        }
        memset(&servaddr, 0, sizeof(servaddr));
        servaddr.sin_family = AF_INET;
        servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
        servaddr.sin_port = htons(port);
    }

    if (at_net_server_bind_netif(fd, netif) < 0) {
        goto failed;
    }

    on= 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#if defined(CFG_IPV6) && CFG_IPV6
    if (is_ipv6) {
        if (bind(fd, (struct sockaddr*)&addr6, sizeof(addr6)) < 0) {
            goto failed;
        }
    } else
#endif
    {
        if (bind(fd, (struct sockaddr*)&servaddr, sizeof(servaddr)) < 0) {
            goto failed;
        }
    }

    if (listen(fd, listen) < 0) {
        goto failed;
    }

    return fd;

failed:
    error = errno;
    close(fd);
    return -error;
}

static int tcp_server_close(int fd)
{
    AT_NET_PRINTF("tcp server close\r\n");
    if (fd >= 0) {
        close(fd);
    }

    return 0;
}

static inline int net_socket_fd_close(int fd, net_client_type type, bool tetype, void *priv)
{
    if (type == NET_CLIENT_TCP)
       tcp_client_close(fd);
    else if (type == NET_CLIENT_UDP && (!tetype))
       udp_client_close(fd);
    else if (type == NET_CLIENT_SSL)
       ssl_client_close(fd, priv);
    return 0;
}

static void net_lock(void)
{
    xSemaphoreTake(net_mutex, portMAX_DELAY);
}

static void net_unlock(void)
{
    xSemaphoreGive(net_mutex);
}

static int net_udp_peek(int fd, ip_addr_t *ipaddr, uint16_t *port)
{
    char byte;
    struct sockaddr_storage addr;
    struct iovec iov = { .iov_base = &byte, .iov_len = 1 };
    struct msghdr msg = { .msg_name = &addr, .msg_namelen = sizeof(addr), .msg_iov = &iov, .msg_iovlen = 1 };
    int length = recvmsg(fd, &msg, MSG_PEEK | MSG_DONTWAIT);

    if (length >= 0) {
        if (ipaddr) {
            sockaddr_to_ipaddr((struct sockaddr *)&addr, ipaddr);
        }
        if (port) {
            *port = ntohs(((struct sockaddr_in *)&addr)->sin_port);
        }
    }
    return length;
}

static int net_tcp_peek(int fd)
{
    return recv(fd, net_recv_frame + AT_NET_RECV_HEADROOM, TCP_WND, MSG_PEEK | MSG_DONTWAIT);
}

static int net_recvsize_locked(int id)
{
    at_net_client_handle *client = &g_at_client_handle[id];
    int length;

    if (!client->valid || client->fd < 0 || client->connecting) {
        return 0;
    }
    if (client->type == NET_CLIENT_UDP && client->recv_report_mode) {
        length = net_udp_peek(client->fd, NULL, NULL);
    } else if (client->type == NET_CLIENT_TCP && client->recv_report_mode) {
        length = net_tcp_peek(client->fd);
    } else if (client->type == NET_CLIENT_SSL && (length = at_net_ssl_pending(client->priv)) > 0) {
        return length;
    } else {
        length = so_recvsize_get(client->fd);
    }
    return length > 0 ? length : 0;
}

static int net_passive_recvsize_locked(int id)
{
    at_net_client_handle *client = &g_at_client_handle[id];
    int length = net_recvsize_locked(id);

    if (length > 0) {
        return length;
    }
    return client->type == NET_CLIENT_UDP ? net_udp_peek(client->fd, NULL, NULL) : -1;
}

static int net_client_reserve(int id)
{
    net_lock();
    if (g_at_client_handle[id].valid) {
        net_unlock();
        return -AT_SUB_HANDLE_INVALID;
    }
    g_at_client_handle[id].valid = 1;
    g_at_client_handle[id].connecting = 1;
    g_at_client_handle[id].fd = -1;
    g_at_client_handle[id].close_requested = 0;
    g_at_client_handle[id].close_pending = 0;
    g_at_client_handle[id].close_force = 0;
    g_at_client_handle[id].netif_index = NETIF_NO_INDEX;
    g_at_client_handle[id].netif_lost = 0;
    net_unlock();
    return 0;
}

static void net_udp_remote_update(int id, const ip_addr_t *ipaddr, uint16_t port)
{
    net_lock();
    at_net_client_handle *client = &g_at_client_handle[id];
    if (client->udp_mode == 2 ||
        (client->udp_mode == 1 &&
         (!ip_addr_cmp(&client->remote_ip, ipaddr) || client->remote_port != port))) {
        client->remote_ip = *ipaddr;
        client->remote_port = port;
        if (client->udp_mode == 1) {
            client->udp_mode = 0;
        }
    }
    net_unlock();
}

static int net_is_active(void)
{
    if (!at_wifi_config) {
        return 0;
    }

    if (at_wifi_config->wifi_mode == WIFI_STATION_MODE || at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
        uint32_t addr = 0;
    	at_wifi_sta_ip4_addr_get(&addr, NULL, NULL, NULL);
    	if (addr != IPADDR_ANY) {
    		return 1;
    	}
    } else if (at_wifi_config->wifi_mode == WIFI_SOFTAP_MODE) {

    }

    return 0;
}

static int net_main_wakeup(void)
{
    ip_addr_t loopback_addr;
    IP_ADDR4(&loopback_addr, 127, 0, 0, 1);

    return udp_client_send(wake_socket_fd, "wake", 4, &loopback_addr, AT_LOCAL_LOOP_SOCKET_PORT);
}

static int select_wake_clear(void)
{
    struct sockaddr_in remote_addr;
    int len = sizeof(remote_addr);
    int ret = -1;
    uint8_t clear_buf[10] = {0};

    ret = recvfrom(wake_socket_fd,
    		clear_buf,
            sizeof(clear_buf),
            0,
            (struct sockaddr *)&remote_addr,
            (socklen_t *)(&len));
    return ret;
}

static int net_socket_ipd(net_ipdinfo_type ipd, int id, void *buffer, int length, ip_addr_t *ipaddr, uint16_t port, uint32_t timeout)
{
    if (ipd == NET_IPDINFO_CONNECTED) {

        net_main_wakeup();

        if (tcp_connected()) {
            vTaskPrioritySet(NULL, AT_NET_TASK_PRIORITY_LOW);
        } else {
            vTaskPrioritySet(NULL, AT_NET_TASK_PRIORITY_HIGH);
        }

        if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT ||  at_base_config->sysmsg_cfg.bit.link_state_msg) {
            if (at_base_config->sysmsg_cfg.bit.link_msg_type) {
                char type[8] = {0};
                uint16_t local_port = 0;
                uint8_t tetype = 0;

                at_net_client_get_info(id, type, 8, NULL, NULL, &local_port, &tetype);
                if (at_net_config->wips_enable) {
                    at_report_string("+LINK_CONN:%d,%d,\"%s\",%d,\"%s\",%d,%d\r\n", 0, id, type, tetype, ipaddr_ntoa(ipaddr), port, local_port);
                }
            }
            else {
                if (at_net_config->wips_enable) {
                    if (at_net_config->mux_mode == NET_LINK_SINGLE)
                        at_report_string("CONNECT\r\n");
                    else
                        at_report_string("%d,CONNECT\r\n", id);
                }
            }
        }
    }
    else if (ipd == NET_IPDINFO_DISCONNECTED) {
        if (at_net_config->wips_enable) {
            if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT ||  at_base_config->sysmsg_cfg.bit.link_state_msg) {
                if (at_net_config->mux_mode == NET_LINK_SINGLE)
                    at_report_string("CLOSED\r\n");
                else
                    at_report_string("%d,CLOSED\r\n", id);
            }
        }
    }

    else if (ipd == NET_IPDINFO_RECVDATA) {
        char header[AT_NET_RECV_HEADROOM];
        char *data = buffer;
        int remaining = length;

        (void)timeout;
        if (at_net_config->cip_mode == NET_MODE_TRANS ||
            at_get_work_mode() == AT_WORK_MODE_THROUGHPUT || !at_net_config->wips_enable) {
            return AT_CMD_DATA_SEND(buffer, length);
        }
        /* The receive buffer reserves headroom. Submit each complete binary frame in one write. */
        do {
            int count = remaining;
            int head_len;

            if (g_at_client_handle[id].type != NET_CLIENT_UDP && count > AT_NET_IPD_DATA_MAX) {
                count = AT_NET_IPD_DATA_MAX;
            }

            if (at_net_config->mux_mode == NET_LINK_SINGLE) {
                head_len = snprintf(header, sizeof(header), "+IPD,%d", count);
            } else {
                head_len = snprintf(header, sizeof(header), "+IPD,%d,%d", id, count);
            }
            if (at_net_config->ipd_info == NET_IPDINFO_ENABLE_IPPORT) {
                head_len += snprintf(header + head_len, sizeof(header) - head_len, ",\"%s\",%u",
                                     ipaddr_ntoa(ipaddr), port);
            }
            header[head_len++] = ':';
            memcpy(data - head_len, header, head_len);
            if (AT_CMD_DATA_SEND(data - head_len, head_len + count) != head_len + count) {
                return -AT_SUB_CMD_EXEC_FAIL;
            }
            data += count;
            remaining -= count;
        } while (remaining > 0);
    }

    return 0;
}

static void net_poll_passive_ipd(void)
{
    if (at_get_work_mode() == AT_WORK_MODE_THROUGHPUT || !at_net_config->wips_enable ||
        xSemaphoreTake(net_report_mutex, 0) != pdTRUE) {
        return;
    }
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        int length = 0;
        bool report = false;

        net_lock();
        at_net_client_handle *client = &g_at_client_handle[id];
        if (client->recv_mode == NET_RECV_MODE_PASSIVE && !client->ipd_notified && !client->recv_reading &&
            client->valid && client->fd >= 0 && !client->connecting && !client->close_force) {
            length = net_passive_recvsize_locked(id);
            report = length >= 0;
            if (report) {
                client->ipd_notified = 1;
            }
        }
        net_unlock();
        if (report) {
            if (at_net_config->mux_mode == NET_LINK_SINGLE) {
                at_report_string("+IPD,%d", length);
            } else {
                at_report_string("+IPD,%d,%d", id, length);
            }
        }
    }
    xSemaphoreGive(net_report_mutex);
}

static void net_client_track_netif(int id, int fd)
{
    struct sockaddr_storage addr;
    socklen_t len = sizeof(addr);
    ip_addr_t local_ip;
    struct netif *nif;

    if (getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
        return;
    }
    sockaddr_to_ipaddr((struct sockaddr *)&addr, &local_ip);
    LOCK_TCPIP_CORE();
    g_at_client_handle[id].local_ip = local_ip;
    g_at_client_handle[id].netif_index = NETIF_NO_INDEX;
    NETIF_FOREACH(nif) {
        if (IP_IS_V4_VAL(local_ip) && ip4_addr_cmp(ip_2_ip4(&local_ip), netif_ip4_addr(nif))) {
            g_at_client_handle[id].netif_index = netif_get_index(nif);
        }
#if LWIP_IPV6
        for (int i = 0; IP_IS_V6_VAL(local_ip) && i < LWIP_IPV6_NUM_ADDRESSES; i++) {
            if (ip6_addr_cmp_zoneless(ip_2_ip6(&local_ip), netif_ip6_addr(nif, i))) {
                g_at_client_handle[id].netif_index = netif_get_index(nif);
            }
        }
#endif
    }
    UNLOCK_TCPIP_CORE();
}

#if LWIP_NETIF_EXT_STATUS_CALLBACK
static netif_ext_callback_t netif_callback;

static void net_netif_wakeup(void *arg, uint32_t value)
{
    (void)arg;
    (void)value;
    net_main_wakeup();
}

static void net_netif_changed(struct netif *nif, netif_nsc_reason_t reason, const netif_ext_callback_args_t *args)
{
    bool stopped = (reason & LWIP_NSC_NETIF_REMOVED) ||
                   ((reason & LWIP_NSC_STATUS_CHANGED) && !args->status_changed.state) ||
                   ((reason & LWIP_NSC_LINK_CHANGED) && !args->link_changed.state);
    bool pending = false;

#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
    if (reason & LWIP_NSC_NETIF_REMOVED) {
        at_net_mdns_remove_interface_locked(nif);
    }
#endif

    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        at_net_client_handle *client = &g_at_client_handle[id];
        bool lost = stopped;

        if (!client->valid || client->type == NET_CLIENT_UDP || client->conn_persist ||
            client->netif_index != netif_get_index(nif)) {
            continue;
        }
        if ((reason & LWIP_NSC_IPV4_ADDRESS_CHANGED) && IP_IS_V4_VAL(client->local_ip) &&
            ip4_addr_cmp(ip_2_ip4(&client->local_ip), ip_2_ip4(args->ipv4_changed.old_address))) {
            lost = true;
        }
#if LWIP_IPV6
        if ((reason & LWIP_NSC_IPV6_ADDR_STATE_CHANGED) && IP_IS_V6_VAL(client->local_ip) &&
            ip6_addr_isvalid(args->ipv6_addr_state_changed.old_state) &&
            !ip6_addr_isvalid(netif_ip6_addr_state(nif, args->ipv6_addr_state_changed.addr_index)) &&
            ip6_addr_cmp_zoneless(ip_2_ip6(&client->local_ip),
                                 ip_2_ip6(args->ipv6_addr_state_changed.address))) {
            lost = true;
        }
#endif
        if (lost) {
            /* The TCP/IP callback only records the event; the network task owns close. */
            client->netif_lost = 1;
            pending = true;
        }
    }
    if (pending) {
        xTimerPendFunctionCall(net_netif_wakeup, NULL, 0, 0);
    }
}
#endif

static int net_socket_setopt(int fd, int keepalive, int so_linger, int tcp_nodelay, int sndtimeo)
{
    if (fd < 0)
        return -1;

    if (keepalive)
        so_keepalive_enable(fd, keepalive, 1, 3);
    else
        so_keepalive_disable(fd);

    if (so_linger>= 0)
        so_linger_enable(fd, so_linger);
    else
        so_linger_disable(fd);

    if (tcp_nodelay)
        tcp_nodelay_enable(fd);
    else
        tcp_nodelay_disable(fd);

    so_sndtimeo_enable(fd, sndtimeo);

    return 0;
}

static int net_socket_connect(int id, net_client_type type, ip_addr_t *ipaddr, uint16_t port, int keepalive,
                              uint16_t local_port, int mode, uint32_t timeout, const ip_addr_t *local_ip,
                              int *socket_errno)
{
    int fd;
    void *priv = NULL;
    int keep_alive = 0;
    int so_linger = -1;
    int tcp_nodelay = 0;
    int so_sndtimeo = 0;

    if (socket_errno) {
        *socket_errno = 0;
    }
    if (net_client_reserve(id) < 0) {
        return -AT_SUB_HANDLE_INVALID;
    }

    if (type == NET_CLIENT_TCP) {
        fd = at_net_tcp_socket_connect(ipaddr, port, timeout, local_ip, socket_errno);
        AT_NET_PRINTF("tcp_client_connect fd:%d\r\n", fd);
        if (fd >= 0) {
            keep_alive = keepalive;
            so_linger = at_net_config->tcp_opt[id].so_linger;
            tcp_nodelay = at_net_config->tcp_opt[id].tcp_nodelay;
            so_sndtimeo = at_net_config->tcp_opt[id].so_sndtimeo;
            local_port = so_localport_get(fd);

            net_socket_setopt(fd, keep_alive, so_linger, tcp_nodelay, so_sndtimeo);
        }
    }
    else if (type == NET_CLIENT_UDP) {
        if (local_port == 0)
            local_port = udp_localport_rand();
        fd = udp_client_connect(local_port, ipaddr, local_ip, socket_errno);
        ip_multicast_enable(fd, ipaddr);
    }
    else if (type == NET_CLIENT_SSL) {
        fd = ssl_client_connect(id, ipaddr, port, &priv, timeout, local_ip, socket_errno);
        if (fd >= 0) {
            keep_alive = keepalive;
            so_linger = at_net_config->tcp_opt[id].so_linger;
            tcp_nodelay = at_net_config->tcp_opt[id].tcp_nodelay;
            so_sndtimeo = at_net_config->tcp_opt[id].so_sndtimeo;
            net_socket_setopt(fd, keep_alive, so_linger, tcp_nodelay, so_sndtimeo);
            local_port = so_localport_get(fd);
        }
    }
    else {
        fd = -1;
    }

    if (fd < 0) {
        net_lock();
        g_at_client_handle[id].valid = 0;
        g_at_client_handle[id].connecting = 0;
        g_at_client_handle[id].close_requested = 0;
        g_at_client_handle[id].close_force = 0;
        net_unlock();
        return -AT_SUB_CMD_EXEC_FAIL;
    }

    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    net_lock();

    g_at_client_handle[id].valid = 1;
    g_at_client_handle[id].connecting = 0;
    g_at_client_handle[id].type = type;
    g_at_client_handle[id].fd = fd;
    g_at_client_handle[id].socket_accept = 0;
    g_at_client_handle[id].priv = priv;
    g_at_client_handle[id].remote_ip = *ipaddr;
    memset(&g_at_client_handle[id].bind_ip, 0, sizeof(ip_addr_t));
    if (local_ip) {
        g_at_client_handle[id].bind_ip = *local_ip;
    }
    g_at_client_handle[id].remote_port = port;
    g_at_client_handle[id].local_port = local_port;
    g_at_client_handle[id].udp_mode = mode;
    g_at_client_handle[id].tetype = 0;
    g_at_client_handle[id].recv_timeout = 0;
    g_at_client_handle[id].recv_time = 0;
    g_at_client_handle[id].keep_alive = keep_alive;
    g_at_client_handle[id].so_linger = so_linger;
    g_at_client_handle[id].tcp_nodelay = tcp_nodelay;
    g_at_client_handle[id].so_sndtimeo = so_sndtimeo;
    g_at_client_handle[id].ipd_notified = 0;
    g_at_client_handle[id].recv_reading = 0;
    g_at_client_handle[id].close_pending = 0;

    net_unlock();
#if LWIP_SO_RCVBUF
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &g_at_client_handle[id].recvbuf_size, sizeof(int));
#endif
    net_client_track_netif(id, fd);
    net_socket_ipd(NET_IPDINFO_CONNECTED, id, NULL, 0, &g_at_client_handle[id].remote_ip, g_at_client_handle[id].remote_port, 0);
    xSemaphoreGive(net_report_mutex);
    return 0;
}

static void net_socket_close_sync(int id)
{
    int fd;
    net_client_type type;
    void *priv;
    uint8_t tetype;

    if (xSemaphoreTake(net_report_mutex, 0) != pdTRUE) {
        return;
    }
    net_lock();
    at_net_client_handle *client = &g_at_client_handle[id];
    if (!client->valid || client->connecting || client->recv_reading ||
        (!client->close_force && net_recvsize_locked(id) > 0)) {
        net_unlock();
        xSemaphoreGive(net_report_mutex);
        return;
    }
    fd = client->fd;
    type = client->type;
    priv = client->priv;
    tetype = client->tetype;
    client->fd = -1;
    client->priv = NULL;
    client->socket_accept = 0;
    client->disconnect_time = os_get_time_ms();
    if (tetype && g_at_server_handle[0].client_num > 0) {
        g_at_server_handle[0].client_num--;
    }
    net_unlock();

    /* Only the network task closes receive sockets, after any command read has finished. */
    net_socket_fd_close(fd, type, tetype, priv);
    net_socket_ipd(NET_IPDINFO_DISCONNECTED, id, NULL, 0, NULL, 0, 0);

    net_lock();
    if (tetype && g_saved_server.passthrough) {
        g_saved_server.passthrough = 0;
        at_net_config->work_mode = NET_MODE_NORMAL;
        at_net_config->cip_mode = NET_MODE_NORMAL;
        at_set_work_mode(AT_WORK_MODE_CMD);
        at_module_schedule_work();
    }
    if (tetype || client->close_force || at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        client->valid = 0;
    }
    client->ipd_notified = 0;
    client->close_requested = 0;
    client->close_pending = 0;
    client->close_force = 0;
    if (net_close_pending & (1U << id)) {
        net_close_pending &= ~(1U << id);
        /* Signal under net_mutex so timeout cleanup cannot delete the semaphore first. */
        xSemaphoreGive(net_close_done);
    }
    net_unlock();
    xSemaphoreGive(net_report_mutex);
}

static int net_socket_close(int id)
{
    net_lock();
    g_at_client_handle[id].close_pending = 1;
    net_unlock();
    return 0;
}

static void net_poll_close(void)
{
    net_lock();
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (g_at_client_handle[id].netif_lost) {
            g_at_client_handle[id].netif_lost = 0;
            g_at_client_handle[id].close_pending = 1;
        }
    }
    if (g_at_server_handle[0].close_requested && g_at_server_handle[0].close_clients) {
        /* Include an accept that was already in progress when deletion was requested. */
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            if (g_at_client_handle[id].valid && g_at_client_handle[id].socket_accept) {
                g_at_client_handle[id].close_force = 1;
                g_at_client_handle[id].close_requested = 1;
            }
        }
    }
    net_unlock();
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (g_at_client_handle[id].close_requested || g_at_client_handle[id].close_pending) {
            net_socket_close_sync(id);
        }
    }
    if (g_at_server_handle[0].close_requested) {
        bool busy = false;
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            if (g_at_client_handle[id].valid && g_at_client_handle[id].socket_accept &&
                g_at_client_handle[id].close_requested) {
                busy = true;
            }
        }
        if (!busy) {
            _net_server_close(0, NULL);
        }
    }
}

static void wake_socket_close_sync(int evtid, void *arg)
{
    if (wake_socket_fd >= 0) {
        close(wake_socket_fd);
        wake_socket_fd = -1;
    }
}
static int wake_socket_close(void)
{
    struct at_workq wq = {
        .pfunc = wake_socket_close_sync,
        .arg = (void*)NULL,
    };

    at_workq_send(AT_EVENT_SOCKET_CLOSE, &wq, portMAX_DELAY);
    return 0;
}

static int net_socket_send(int id, void *buffer, int length)
{
    int ret = 0;

    int valid = g_at_client_handle[id].valid;
    int type = g_at_client_handle[id].type;
    int fd = g_at_client_handle[id].fd;
    void *priv = g_at_client_handle[id].priv;
    ip_addr_t remote_ip = g_at_client_handle[id].remote_ip;
    uint16_t remote_port = g_at_client_handle[id].remote_port;

    if (!valid)
        return -1;

    if (type == NET_CLIENT_TCP)
       ret = tcp_client_send(fd, buffer, length);
    else if (type == NET_CLIENT_UDP)
       ret = udp_client_send(fd, buffer, length, &remote_ip, remote_port);
    else if (type == NET_CLIENT_SSL)
       ret = ssl_client_send(fd, buffer, length, priv);

    poll_timeout_update(id);
    /* Long sends need the actual byte count for their progress reports. */
    if (ret != length && at_get_work_mode() != AT_WORK_MODE_CMD_THROUGHPUT) {
        return -1;
    }
    return ret;
}

static int net_socket_recv(int id)
{
    int count;
    at_net_client_handle *client = &g_at_client_handle[id];
    int fd = client->fd;
    ip_addr_t source = client->remote_ip;
    uint16_t port = client->remote_port;

    if (xSemaphoreTake(net_report_mutex, 0) != pdTRUE) {
        return 0;
    }
    if (client->recv_reading || client->close_requested ||
        (client->close_pending && client->recv_mode == NET_RECV_MODE_PASSIVE)) {
        count = 0;
        goto done;
    }
    if (client->recv_mode == NET_RECV_MODE_PASSIVE) {
        char byte;
        net_lock();
        int available = net_recvsize_locked(id);
        net_unlock();
        if (available > 0) {
            count = 0;
            goto done;
        }
        if (client->type == NET_CLIENT_UDP) {
            count = 0;
            goto done;
        }
        count = recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT);
        if (count == 0 || (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            net_socket_close(id);
        }
        count = 0;
        goto done;
    }

    char *data = (char *)net_recv_frame + AT_NET_RECV_HEADROOM;
    if (client->type == NET_CLIENT_UDP) {
        struct sockaddr_storage addr;
        struct iovec iov = { .iov_base = data, .iov_len = AT_NET_UDP_RECV_MAX };
        struct msghdr msg = {
            .msg_name = &addr,
            .msg_namelen = sizeof(addr),
            .msg_iov = &iov,
            .msg_iovlen = 1,
        };

        count = recvmsg(fd, &msg, MSG_DONTWAIT);
        if (count >= 0 && ((msg.msg_flags & MSG_TRUNC) || count > AT_NET_UDP_RECV_MAX)) {
            AT_CMD_PRINTF("UDP RX drop: link=%d len=%d max=%d\r\n",
                          id, count, AT_NET_UDP_RECV_MAX);
            count = 0;
            goto done;
        }
        if (count >= 0) {
            sockaddr_to_ipaddr((struct sockaddr *)&addr, &source);
            port = ntohs(((struct sockaddr_in *)&addr)->sin_port);
            net_udp_remote_update(id, &source, port);
        }
    } else if (client->type == NET_CLIENT_SSL) {
        count = mbedtls_ssl_recv(client->priv, data, AT_NET_IPD_DATA_MAX);
        if (count == -EAGAIN) {
            count = 0;
            goto done;
        }
    } else {
        count = recv(fd, data, AT_NET_IPD_DATA_MAX, MSG_DONTWAIT);
    }
    if (count < 0 || (count == 0 && client->type != NET_CLIENT_UDP)) {
        if (client->type == NET_CLIENT_SSL || count == 0 ||
            (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            net_socket_close(id);
        }
    } else {
        net_socket_ipd(NET_IPDINFO_RECVDATA, id, data, count, &source, port, 0);
        poll_timeout_update(id);
    }
done:
    xSemaphoreGive(net_report_mutex);
    return count;
}

static int net_server_ssl_load_credentials(int id, int ca_enable, bool require_credentials,
                                           ssl_conn_param_t *param)
{
    const at_net_server_handle *server = &g_at_server_handle[id];
    bool cert_configured = server->cert_path[0] || server->priv_key_path[0];

    if (ca_enable) {
        int ret = server->ca_path[0] ?
                  at_load_file(server->ca_path, &param->ca_cert, &param->ca_cert_len) :
                  at_net_ssl_load_mfg("server_ca", 0, &param->ca_cert, &param->ca_cert_len);
        if (ret != 0 || !param->ca_cert || param->ca_cert_len <= 0) return -EACCES;
    }

    if (server->cert_path[0]) {
        at_load_file(server->cert_path, &param->own_cert, &param->own_cert_len);
    }
    if (server->priv_key_path[0]) {
        at_net_ssl_load_file_decrypt(server->priv_key_path, &param->private_cert,
                                     &param->private_cert_len);
    }
    at_net_ssl_server_psk_get(id, &param->psk, &param->psk_len, &param->pskhint, &param->pskhint_len);

    if (!cert_configured && (ca_enable || param->psk_len <= 0)) {
        at_net_ssl_load_mfg("server_cert", 0, &param->own_cert, &param->own_cert_len);
        at_net_ssl_load_mfg("server_key", 0, &param->private_cert, &param->private_cert_len);
        if (!!param->own_cert != !!param->private_cert) return -EACCES;
        cert_configured = param->own_cert && param->private_cert;
    }

    if (!require_credentials) {
        return 0;
    }
    if (ca_enable) {
        param->psk_len = 0;
    }
    if (cert_configured || ca_enable) {
        if (!param->own_cert || param->own_cert_len <= 0 ||
            !param->private_cert || param->private_cert_len <= 0) {
            return -EACCES;
        }
    } else if (!param->psk || param->psk_len <= 0 || !param->pskhint || param->pskhint_len <= 0) {
        return -EACCES;
    }
    return 0;
}

static void net_server_ssl_free_credentials(ssl_conn_param_t *param)
{
    at_free(param->ca_cert);
    at_free(param->own_cert);
    at_free(param->private_cert);
}

static int net_socket_accept(int fd, int type, uint16_t port, uint16_t timeout, uint8_t num, uint8_t max_conn, uint8_t is_ipv6, int keepalive, bool udp_force)
{
    int sock;
    struct sockaddr_storage remote_addr = {0};
    socklen_t len;
    int id;
    void *priv = NULL;

    if (type == NET_SERVER_UDP) {
    	for (int i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
    		if (!udp_force && g_at_client_handle[i].valid && g_at_client_handle[i].fd == fd) {
    			return -1;
    		}
    	}
        char byte;
        len = sizeof(remote_addr);
        if (recvfrom(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT, (struct sockaddr *)&remote_addr, &len) < 0) {
            return -1;
        }
        sock = fd;
    } else {
#if defined(CFG_IPV6) && CFG_IPV6
        if (is_ipv6) {
            len = sizeof(remote_addr);
            sock = accept(fd, (struct sockaddr*)&remote_addr, &len);
        } else
#endif
        {
            len = sizeof(remote_addr);
            sock = accept(fd, (struct sockaddr*)&remote_addr, &len);
        }
    }

    if (sock >= 0) {
        if (num+1 > max_conn) {
            if (type != NET_SERVER_UDP) {
                close(sock);
            }
            printf("socket num %d more than max:%d\r\n", num, max_conn);
            return -1;
        }

        if (g_saved_server.passthrough) {
            id = 0;
        } else {
            id = at_net_client_get_valid_id();
        }
        if (id < 0 || net_client_reserve(id) < 0) {
            if (type != NET_SERVER_UDP) {
                close(sock);
            }
            return -1;
        }

        net_lock();
        g_at_client_handle[id].socket_accept = 1;
        net_unlock();

        if (type == NET_SERVER_SSL) {
            ssl_conn_param_t ssl_param = {0};

            if (net_server_ssl_load_credentials(0, g_at_server_handle[0].ca_enable,
                                                g_at_server_handle[0].require_ssl_credentials, &ssl_param) == 0) {
                priv = mbedtls_ssl_accept(sock, ssl_param.ca_cert, ssl_param.ca_cert_len,
                                         ssl_param.own_cert, ssl_param.own_cert_len,
                                         ssl_param.private_cert, ssl_param.private_cert_len,
                                         ssl_param.psk, ssl_param.psk_len,
                                         ssl_param.pskhint, ssl_param.pskhint_len);
            }
            net_server_ssl_free_credentials(&ssl_param);
            if (priv == NULL) {
                AT_NET_PRINTF("mbedtls_ssl_accept priv NULL, fd:%d\r\n", fd);
                close(sock);
                net_lock();
                g_at_client_handle[id].valid = 0;
                g_at_client_handle[id].connecting = 0;
                g_at_client_handle[id].socket_accept = 0;
                g_at_client_handle[id].close_requested = 0;
                g_at_client_handle[id].close_force = 0;
                net_unlock();
                return -1;
            }
        }
        if (type == NET_SERVER_SSL || type == NET_SERVER_TCP) {
            if (keepalive > 0) {
                so_keepalive_enable(sock, keepalive, 1, 3);
            }
        }

        xSemaphoreTake(net_report_mutex, portMAX_DELAY);
        net_lock();

        g_at_client_handle[id].valid = 1;
        g_at_client_handle[id].connecting = 0;
        g_at_client_handle[id].type = type;
        g_at_client_handle[id].fd = sock;
        g_at_client_handle[id].socket_accept = 1;
        g_at_client_handle[id].priv = priv;
#if defined(CFG_IPV6) && CFG_IPV6
        if (is_ipv6) {
            sockaddr_to_ipaddr((struct sockaddr *)&remote_addr, &g_at_client_handle[id].remote_ip);
            g_at_client_handle[id].remote_port = ntohs(((struct sockaddr_in6 *)&remote_addr)->sin6_port);
        } else
#endif
        {
            sockaddr_to_ipaddr((struct sockaddr *)&remote_addr, &g_at_client_handle[id].remote_ip);
            g_at_client_handle[id].remote_port = ntohs(((struct sockaddr_in *)&remote_addr)->sin_port);
        }
        g_at_client_handle[id].local_port = port;
        g_at_client_handle[id].udp_mode = 0;
        g_at_client_handle[id].tetype = 1;
        g_at_client_handle[id].recv_timeout = timeout;
        g_at_client_handle[id].recv_time = os_get_time_ms();
        g_at_client_handle[id].keep_alive = 0;
        g_at_client_handle[id].so_linger = -1;
        g_at_client_handle[id].tcp_nodelay = 0;
        g_at_client_handle[id].so_sndtimeo = 0;

        g_at_client_handle[id].ipd_notified = 0;
        g_at_client_handle[id].recv_reading = 0;
        g_at_client_handle[id].close_pending = 0;

        net_unlock();

        at_net_client_tcp_opt_apply(id);
        setsockopt(sock, SOL_SOCKET, SO_RCVBUF, &g_at_client_handle[id].recvbuf_size, sizeof(int));
        net_client_track_netif(id, sock);
        net_socket_ipd(NET_IPDINFO_CONNECTED, id, NULL, 0, &g_at_client_handle[id].remote_ip, g_at_client_handle[id].remote_port, 0);
        if (g_saved_server.passthrough && id == 0) {
            struct sockaddr_storage local;
            socklen_t local_len = sizeof(local);

            if (getsockname(sock, (struct sockaddr *)&local, &local_len) == 0) {
                sockaddr_to_ipaddr((struct sockaddr *)&local, &g_saved_server.local_ip);
            }
            g_at_client_handle[id].recv_mode = NET_RECV_MODE_ACTIVE;
            at_net_config->recv_mode = NET_RECV_MODE_ACTIVE;
            at_net_config->cip_mode = NET_MODE_TRANS;
            at_net_config->work_mode = NET_MODE_TRANS;
            at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
            at_module_schedule_work();
        }
        xSemaphoreGive(net_report_mutex);
        return id;
    }

    return -1;
}

static void net_poll_reconnect(void)
{
    int id = 0;
    at_net_client_handle *client = &g_at_client_handle[id];
    int fd;
    void *priv = NULL;
    ip_addr_t ipaddr;
    uint16_t port;
    uint16_t local_port;
    const ip_addr_t *bind_ip = NULL;

    if (!ip_addr_isany_val(client->bind_ip)) {
        bind_ip = &client->bind_ip;
    }
    if (!at->initialized) {
        return;
    }

    if (g_at_client_handle[id].valid && !g_at_client_handle[id].tetype &&
        !g_at_client_handle[id].connecting &&
        !g_at_client_handle[id].close_pending && !g_at_client_handle[id].close_requested &&
        g_at_client_handle[id].fd < 0) {

        if ((at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) &&
            (at_get_work_mode() != AT_WORK_MODE_CMD_THROUGHPUT) &&
            (at_net_config->work_mode != NET_MODE_TRANS)) {
            net_lock();
            g_at_client_handle[id].valid = 0;
            net_unlock();
            return;
        }

        if (os_get_time_ms() - g_at_client_handle[id].disconnect_time <
            pdMS_TO_TICKS(at_net_config->reconn_intv * 100)) {
            vTaskDelay(1);
            net_main_wakeup();
            return;
        }
        g_at_client_handle[id].disconnect_time = os_get_time_ms();

        if (!net_is_active()) {
            vTaskDelay(pdMS_TO_TICKS(at_net_config->reconn_intv * 100));
            net_main_wakeup();
            return;
        }

        if (ip_addr_isany_val(g_at_client_handle[id].remote_ip)) {
            int res = at_string_host_to_ip(g_at_net_savelink_host, &ipaddr);
            if (res != 0) {
                return;
            }
        }
        else
            ipaddr = g_at_client_handle[id].remote_ip;
        port = g_at_client_handle[id].remote_port;
        local_port = g_at_client_handle[id].local_port;

        net_lock();
        if (!client->valid || client->close_pending ||
            client->close_requested || client->close_force ||
            (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT &&
            at_get_work_mode() != AT_WORK_MODE_CMD_THROUGHPUT &&
            at_net_config->work_mode != NET_MODE_TRANS)) {
            net_unlock();
            return;
        }
        client->connecting = 1;
        net_unlock();

        if (g_at_client_handle[id].type == NET_CLIENT_TCP) {
            fd = at_net_tcp_socket_connect(&ipaddr, port, 5000, bind_ip, NULL);
            if (fd >= 0) {
                net_socket_setopt(fd, g_at_client_handle[id].keep_alive, g_at_client_handle[id].so_linger, g_at_client_handle[id].tcp_nodelay, g_at_client_handle[id].so_sndtimeo);
                local_port = so_localport_get(fd);
            }
        }
        else if (g_at_client_handle[id].type == NET_CLIENT_UDP) {
            if (local_port == 0)
                local_port = udp_localport_rand();
            fd = udp_client_connect(local_port, &ipaddr, bind_ip, NULL);
            ip_multicast_enable(fd, &ipaddr);
        }
        else if (g_at_client_handle[id].type == NET_CLIENT_SSL) {
            fd = ssl_client_connect(id, &ipaddr, port, &priv, 5000, bind_ip, NULL);
            if (fd >= 0) {
                net_socket_setopt(fd, client->keep_alive, client->so_linger,
                                  client->tcp_nodelay, client->so_sndtimeo);
                local_port = so_localport_get(fd);
            }
        }
        else {
            net_lock();
            client->connecting = 0;
            net_unlock();
            return;
        }

        if (fd < 0) {
            net_lock();
            client->connecting = 0;
            net_unlock();

            vTaskDelay(pdMS_TO_TICKS(at_net_config->reconn_intv * 100));
            net_main_wakeup();
            return;
        }

        net_lock();

        client->connecting = 0;

    if (!client->valid || client->close_pending ||
        client->close_requested || client->close_force ||
        (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT &&
        at_get_work_mode() != AT_WORK_MODE_CMD_THROUGHPUT &&
        at_net_config->work_mode != NET_MODE_TRANS)) {
        net_unlock();

        net_socket_fd_close(fd, client->type, false, priv);
        net_main_wakeup();
        return;
    }

        g_at_client_handle[id].fd = fd;
        g_at_client_handle[id].socket_accept = 0;
        g_at_client_handle[id].priv = priv;
        g_at_client_handle[id].remote_ip = ipaddr;
        g_at_client_handle[id].remote_port = port;
        g_at_client_handle[id].local_port = local_port;

        g_at_client_handle[id].ipd_notified = 0;
        g_at_client_handle[id].recv_reading = 0;
        g_at_client_handle[id].close_pending = 0;
        g_at_client_handle[id].close_force = 0;

        if (at_net_config->work_mode == NET_MODE_TRANS) {
            at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
            at_module_schedule_work();
        }
        net_unlock();
        net_client_track_netif(id, fd);
        net_main_wakeup();
    }
}

static void net_poll_recv(void)
{
    fd_set fdR;
    fd_set fdW;
    struct timeval timeout;
    int maxfd = -1;
    int i, fd;
    bool ssl_pending = false;
    bool passive_pending = false;

    /* A command owns the output until its final OK. Block here instead of spinning on a ready fd. */
    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    FD_ZERO(&fdR);
    FD_ZERO(&fdW);
    if (wake_socket_fd >= 0) {
        FD_SET(wake_socket_fd, &fdR);
        maxfd = wake_socket_fd;
    }
    net_lock();
    bool report_passive = at_get_work_mode() != AT_WORK_MODE_THROUGHPUT && at_net_config->wips_enable;
    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        at_net_client_handle *client = &g_at_client_handle[i];
        if (!client->valid || client->fd < 0 || client->recv_reading || client->close_requested) {
            continue;
        }
        if (client->recv_mode == NET_RECV_MODE_PASSIVE) {
            if (client->ipd_notified) {
                continue;
            }
            if (!client->connecting && !client->close_force && net_passive_recvsize_locked(i) >= 0) {
                passive_pending |= report_passive;
                continue;
            }
            if (client->close_pending) {
                continue;
            }
        }
        if (client->recv_mode == NET_RECV_MODE_ACTIVE && client->type == NET_CLIENT_SSL &&
            at_net_ssl_recv_wants_write(client->priv)) {
            FD_SET(client->fd, &fdW);
        } else {
            FD_SET(client->fd, &fdR);
        }
        if (client->fd > maxfd) {
            maxfd = client->fd;
        }
    }
    net_unlock();
    xSemaphoreGive(net_report_mutex);
    for (i = 0; i < AT_NET_SERVER_HANDLE_MAX; i++) {
        if (g_at_server_handle[i].valid) {
            FD_SET(g_at_server_handle[i].fd, &fdR);
            if (g_at_server_handle[i].fd > maxfd)
                maxfd = g_at_server_handle[i].fd;
        }
    }

    if (maxfd == -1) {
        return;
    }

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid && g_at_client_handle[i].type == NET_CLIENT_SSL &&
            g_at_client_handle[i].recv_mode == NET_RECV_MODE_ACTIVE && !g_at_client_handle[i].recv_reading &&
            !g_at_client_handle[i].close_requested && at_net_ssl_pending(g_at_client_handle[i].priv) > 0) {
            net_socket_recv(i);
            ssl_pending |= at_net_ssl_pending(g_at_client_handle[i].priv) > 0;
        }
    }
    bool pending = ssl_pending || passive_pending;
    timeout.tv_sec= 0;
    timeout.tv_usec= pending ? 0 : 10000;
#ifdef CONFIG_LPAPP
    if(select(maxfd+1, &fdR, &fdW, NULL, pending ? &timeout : NULL) > 0) {
#else
    if(select(maxfd+1, &fdR, &fdW, NULL, &timeout) > 0) {
#endif
         for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
            fd = g_at_client_handle[i].fd;
            if (g_at_client_handle[i].valid && fd >= 0 && (FD_ISSET(fd, &fdR) || FD_ISSET(fd, &fdW))) {
                FD_CLR(fd, &fdR);
                FD_CLR(fd, &fdW);
                net_socket_recv(i);
            }
        }
        for (i = 0; i < AT_NET_SERVER_HANDLE_MAX; i++) {
            fd = g_at_server_handle[i].fd;
            if (g_at_server_handle[i].valid && !g_at_server_handle[i].close_requested && FD_ISSET(fd, &fdR)) {

                if (net_socket_accept(fd, g_at_server_handle[i].type,
                            g_at_server_handle[i].port, g_at_server_handle[i].recv_timeout,
                            g_at_server_handle[i].client_num, g_at_server_handle[i].client_max,
                            g_at_server_handle[i].is_ipv6, 0, 0) >= 0) {
                    g_at_server_handle[i].client_num++;
                }
            }
        }
        if ((wake_socket_fd >= 0) && FD_ISSET(wake_socket_fd, &fdR)) {
        	select_wake_clear();
        }
    }
}

static void net_poll_timeout(void)
{
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid && g_at_client_handle[i].recv_timeout > 0) {
            if ((os_get_time_ms() - g_at_client_handle[i].recv_time) / configTICK_RATE_HZ >=
                g_at_client_handle[i].recv_timeout)
                net_socket_close(i);
        }
    }
}

static void net_init_save_link(void)
{
    net_client_type type;
    int id;

    if (at_net_config->trans_link.enable == 3) {
        g_saved_server.pending = 1;
        g_saved_server.passthrough = 1;
        g_saved_server.port = at_net_config->trans_link.remote_port;
        g_saved_server.ca_enable = at_net_config->trans_link.ca_enable;
        g_saved_server.netif = at_net_config->trans_link.netif;
        strlcpy(g_saved_server.type, at_net_config->trans_link.type, sizeof(g_saved_server.type));
        at_net_config->server_maxconn = 1;
        return;
    }
    if (at_net_config->trans_link.enable == 1) {
        at_net_config->recv_mode = NET_RECV_MODE_ACTIVE;
        if (strstr(at_net_config->trans_link.type, "TCP") != NULL)
            type = NET_CLIENT_TCP;
        else if (strstr(at_net_config->trans_link.type, "UDP") != NULL)
            type = NET_CLIENT_UDP;
        else if (strstr(at_net_config->trans_link.type, "SSL") != NULL)
            type = NET_CLIENT_SSL;
        else
            return;

        at_net_config->work_mode = NET_MODE_TRANS;
        at_net_config->cip_mode = NET_MODE_TRANS;

        id = at_net_client_get_valid_id();
        net_lock();
        g_at_client_handle[id].valid = 1;
        g_at_client_handle[id].recv_mode = NET_RECV_MODE_ACTIVE;
        g_at_client_handle[id].type = type;
        g_at_client_handle[id].fd = -1;
        g_at_client_handle[id].socket_accept = 0;
        memset(&g_at_client_handle[id].remote_ip, 0, sizeof(g_at_client_handle[id].remote_ip));
        strlcpy(g_at_net_savelink_host, at_net_config->trans_link.remote_host, sizeof(g_at_net_savelink_host));
        g_at_client_handle[id].remote_port = at_net_config->trans_link.remote_port;
        g_at_client_handle[id].local_port = at_net_config->trans_link.local_port;
        g_at_client_handle[id].udp_mode = 0;
        g_at_client_handle[id].tetype = 0;
        g_at_client_handle[id].recv_timeout = 0;
        g_at_client_handle[id].recv_time = 0;
        g_at_client_handle[id].keep_alive = at_net_config->trans_link.keep_alive;
        g_at_client_handle[id].so_linger = -1;
        g_at_client_handle[id].tcp_nodelay = 0;
        g_at_client_handle[id].so_sndtimeo = 0;
        net_unlock();
    }
}

static void net_poll_saved_server(void)
{
    if (!at->initialized) {
        return;
    }
    if (g_saved_server.pending && at_current_ms_get() >= g_saved_server.retry_at) {
        int ret;
        int ipv6 = strstr(g_saved_server.type, "v6") != NULL;

        if (strstr(g_saved_server.type, "SSL")) {
            ret = net_server_ssl_create(g_saved_server.port, 1, 0, g_saved_server.ca_enable,
                                        ipv6, g_saved_server.netif, true);
            if (ret == -EACCES) {
                g_saved_server.pending = 0;
                g_saved_server.passthrough = 0;
                AT_NET_PRINTF("Saved SSL server credentials unavailable\r\n");
                return;
            }
        } else {
            ret = at_net_server_tcp_create(g_saved_server.port, 1, 0, ipv6, g_saved_server.netif);
        }
        g_saved_server.retry_at = at_current_ms_get() + 500;
        if (ret == 0) {
            g_saved_server.pending = 0;
            g_saved_server.created = 1;
            at_net_config->mux_mode = NET_LINK_SINGLE;
        }
    }
    if (g_saved_server.passthrough && g_at_client_handle[0].valid &&
        g_at_client_handle[0].socket_accept) {
        struct netif *nif;
        int active = 0;

        LOCK_TCPIP_CORE();
        NETIF_FOREACH(nif) {
            if (!netif_is_up(nif) || !netif_is_link_up(nif)) {
                continue;
            }
            if (IP_IS_V4_VAL(g_saved_server.local_ip)) {
                active = ip4_addr_cmp(netif_ip4_addr(nif), ip_2_ip4(&g_saved_server.local_ip));
            }
#if LWIP_IPV6
            else {
                for (int i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
                    if (ip6_addr_isvalid(netif_ip6_addr_state(nif, i)) &&
                        ip6_addr_cmp_zoneless(netif_ip6_addr(nif, i), ip_2_ip6(&g_saved_server.local_ip))) {
                        active = 1;
                        break;
                    }
                }
            }
#endif
            if (active) {
                break;
            }
        }
        UNLOCK_TCPIP_CORE();
        if (!active) {
            net_lock();
            g_at_client_handle[0].close_force = 1;
            g_at_client_handle[0].close_requested = 1;
            net_unlock();
        }
    }
}

static void net_main_task(void *pvParameters)
{
    g_at_net_task_is_start = 1;

    while(1) {
        net_poll_saved_server();

        net_poll_close();

        net_poll_reconnect();

        net_poll_passive_ipd();

        net_poll_recv();

        net_poll_timeout();

        net_poll_close();

        if (g_at_net_task_is_start == 2)
            break;
    }

    g_at_net_task_is_start = 0;
    vTaskDelete(NULL);
}

static int at_net_init(void)
{
    char buffer[255];
    if (g_at_client_handle)
        return 0;

    g_at_client_handle = (at_net_client_handle *)at_malloc(sizeof(at_net_client_handle) * AT_NET_CLIENT_HANDLE_MAX);
    if (!g_at_client_handle) {
        AT_NET_PRINTF("at_net malloc failed!\r\n");
        return -1;
    }

    g_at_server_handle = (at_net_server_handle *)at_malloc(sizeof(at_net_server_handle) * AT_NET_SERVER_HANDLE_MAX);
    if (!g_at_server_handle) {
        AT_NET_PRINTF("at_net malloc failed!\r\n");
        at_free(g_at_client_handle);
        g_at_client_handle = NULL;
        return -1;
    }
    net_mutex = xSemaphoreCreateMutex();
    net_report_mutex = xSemaphoreCreateMutex();
    if (!net_mutex || !net_report_mutex) {
        if (net_mutex) {
            vSemaphoreDelete(net_mutex);
            net_mutex = NULL;
        }
        if (net_report_mutex) {
            vSemaphoreDelete(net_report_mutex);
            net_report_mutex = NULL;
        }
        at_free(g_at_client_handle);
        at_free(g_at_server_handle);
        g_at_client_handle = NULL;
        g_at_server_handle = NULL;
        return -1;
    }

    memset(g_at_client_handle, 0, sizeof(at_net_client_handle) * AT_NET_CLIENT_HANDLE_MAX);
    memset(g_at_server_handle, 0, sizeof(at_net_server_handle) * AT_NET_SERVER_HANDLE_MAX);

    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        g_at_client_handle[id].fd = -1;
        g_at_client_handle[id].recv_mode = at_net_config->recv_mode;
        g_at_client_handle[id].recvbuf_size = AT_NET_RECV_BUF_SIZE;
        memset(buffer, 0, sizeof(buffer));
        if (at_config_read_with_id(AT_CONFIG_KEY_NET_SNI, id, buffer, sizeof(buffer))) {
            g_at_client_handle[id].ssl_hostname = strdup(buffer);
        }
    }

    for (int id = 0; id < AT_NET_SERVER_HANDLE_MAX; id++) {
        at_net_ssl_server_path_set(id, at_net_config->sslsconf[id].ca_file,
                                   at_net_config->sslsconf[id].cert_file,
                                   at_net_config->sslsconf[id].key_file);
    }

    wake_socket_fd =  socket(AF_INET, SOCK_DGRAM, 0);
    if (wake_socket_fd < 0) {
        AT_NET_PRINTF("loopback socket create failed\r\n");
        return -1;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(AT_LOCAL_LOOP_SOCKET_PORT),
        .sin_addr.s_addr = PP_HTONL(INADDR_LOOPBACK),
    };
    bind(wake_socket_fd, (struct sockaddr *)&addr, sizeof(addr));

    net_timer = xTimerCreate("net_poll",
                              pdMS_TO_TICKS(1000),
                              pdTRUE, NULL, net_timer_callback_func);
#if LWIP_NETIF_EXT_STATUS_CALLBACK
    LOCK_TCPIP_CORE();
    netif_add_ext_callback(&netif_callback, net_netif_changed);
    UNLOCK_TCPIP_CORE();
#endif
    return 0;
}

static int at_net_deinit(void)
{
#if LWIP_NETIF_EXT_STATUS_CALLBACK
    LOCK_TCPIP_CORE();
    netif_remove_ext_callback(&netif_callback);
    UNLOCK_TCPIP_CORE();
#endif
    if (net_recv_frame != net_recv_frame_default) {
        at_free(net_recv_frame);
        net_recv_frame = net_recv_frame_default;
        net_recv_frame_capacity = AT_NET_RECV_FRAME_CAPACITY;
    }
    if (g_at_client_handle) {
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            at_free(g_at_client_handle[id].ssl_ciphersuites);
        }
        at_free(g_at_client_handle);
        g_at_client_handle = NULL;

        at_free(g_at_server_handle);
        g_at_server_handle = NULL;
    }

    if (net_report_mutex) {
        vSemaphoreDelete(net_report_mutex);
        net_report_mutex = NULL;
    }
    if (net_mutex) {
        vSemaphoreDelete(net_mutex);
        net_mutex = NULL;
    }
    if (net_timer) {
        xTimerDelete(net_timer, portMAX_DELAY);
        net_timer = NULL;
    }

    return 0;
}

int at_net_sock_is_build(void)
{
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid)
            return 1;
    }

    for (i = 0; i < AT_NET_SERVER_HANDLE_MAX; i++) {
        if (g_at_server_handle[i].valid)
            return 1;
    }

    return 0;
}

int at_net_client_get_valid_id(void)
{
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid == 0)
            return i;
    }
    return -1;
}

int at_net_client_tcp_connect(int id, ip_addr_t *remote_ip, uint16_t remote_port, int keepalive,
                              uint32_t timeout, const ip_addr_t *local_ip, int *socket_errno)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    return net_socket_connect(id, NET_CLIENT_TCP, remote_ip, remote_port, keepalive, 0, 0,
                              timeout, local_ip, socket_errno);
}

int at_net_client_udp_connect(int id, ip_addr_t *remote_ip, uint16_t remote_port, uint16_t local_port, int mode,
                              uint32_t timeout, const ip_addr_t *local_ip, int *socket_errno)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    return net_socket_connect(id, NET_CLIENT_UDP, remote_ip, remote_port, 0, local_port, mode,
                              timeout, local_ip, socket_errno);
}

int at_net_client_ssl_connect(int id, ip_addr_t *remote_ip, uint16_t remote_port, int keepalive,
                              uint32_t timeout, const ip_addr_t *local_ip, int *socket_errno)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    return net_socket_connect(id, NET_CLIENT_SSL, remote_ip, remote_port, keepalive, 0, 0,
                              timeout, local_ip, socket_errno);
}

int at_net_client_tcp_opt_apply(int id)
{
    CHECK_NET_CLIENT_ID_VALID(id);
    net_tcp_opt *opt = &at_net_config->tcp_opt[id];

    net_lock();
    at_net_client_handle *client = &g_at_client_handle[id];
    if (client->valid && client->type != NET_CLIENT_UDP && !client->connecting) {
        client->keep_alive = opt->keep_alive;
        client->so_linger = opt->so_linger;
        client->tcp_nodelay = opt->tcp_nodelay;
        client->so_sndtimeo = opt->so_sndtimeo;
        if (client->fd >= 0) {
            net_socket_setopt(client->fd, opt->keep_alive, opt->so_linger,
                              opt->tcp_nodelay, opt->so_sndtimeo);
        }
    }
    net_unlock();
    return 0;
}

int at_net_client_is_connected(int id)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    if (g_at_client_handle[id].valid && g_at_client_handle[id].fd >= 0)
        return 1;

    return 0;
}

void at_net_passthrough_exit(void)
{
    net_lock();
    if (g_saved_server.passthrough) {
        g_saved_server.passthrough = 0;
        at_net_config->cip_mode = NET_MODE_NORMAL;
    }
    at_net_config->work_mode = NET_MODE_NORMAL;
    at_set_work_mode(AT_WORK_MODE_CMD);
    net_unlock();

    net_main_wakeup();
}

int at_net_client_can_passthrough(int id)
{
    int allowed;

    if (!at_net_client_id_is_valid(id)) {
        return 0;
    }
    net_lock();
    at_net_client_handle *client = &g_at_client_handle[id];
    allowed = client->valid && client->fd >= 0 && !client->connecting &&
              (!client->tetype || (id == 0 && g_at_server_handle[0].valid && g_saved_server.created)) &&
              !client->close_requested && !client->close_pending && !client->close_force &&
              client->recv_mode == NET_RECV_MODE_ACTIVE &&
              (client->type == NET_CLIENT_TCP || client->type == NET_CLIENT_SSL ||
               (client->type == NET_CLIENT_UDP && client->udp_mode == 0));
    net_unlock();
    return allowed;
}

int at_net_client_set_remote(int id, ip_addr_t *ipaddr, uint16_t port)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    if (!g_at_client_handle[id].valid)
        return -1;

    if (g_at_client_handle[id].type != NET_CLIENT_UDP)
        return -1;

    g_at_client_handle[id].remote_ip = *ipaddr;
    g_at_client_handle[id].remote_port = port;
    //AT_NET_PRINTF("net set id: %d remote_ip: %s remote_port: %d\r\n", id, ipaddr_ntoa(ipaddr), port);
    return 0;
}

int at_net_client_get_info(int id, char *type, uint16_t len, ip_addr_t *remote_ipaddr, uint16_t *remote_port, uint16_t *local_port, uint8_t *tetype)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    if (g_at_client_handle[id].valid && (g_at_client_handle[id].fd >= 0)) {
        if (type) {
            if (g_at_client_handle[id].type == NET_CLIENT_TCP) {
#if defined(CFG_IPV6) && CFG_IPV6
                if (IP_IS_V6_VAL(g_at_client_handle[id].remote_ip)) {
                    strlcpy(type, "TCPv6", len);
                } else
#endif
                    strlcpy(type, "TCP", len);
            } else if (g_at_client_handle[id].type == NET_CLIENT_UDP) {
#if defined(CFG_IPV6) && CFG_IPV6
                if (IP_IS_V6_VAL(g_at_client_handle[id].remote_ip)) {
                    strlcpy(type, "UDPv6", len);
                } else
#endif
                    strlcpy(type, "UDP", len);
            } else if (g_at_client_handle[id].type == NET_CLIENT_SSL) {
#if defined(CFG_IPV6) && CFG_IPV6
                if (IP_IS_V6_VAL(g_at_client_handle[id].remote_ip)) {
                    strlcpy(type, "SSLv6", len);
                } else
#endif
                    strlcpy(type, "SSL", len);
            }
        }
        if (remote_ipaddr)
            *remote_ipaddr = g_at_client_handle[id].remote_ip;
        if (remote_port)
            *remote_port = g_at_client_handle[id].remote_port;
        if (local_port)
            *local_port = g_at_client_handle[id].local_port;
        if (tetype)
            *tetype = g_at_client_handle[id].tetype;
        return 0;
    }
    return -1;
}

int at_net_client_get_recvsize(int id)
{
    int length;
    CHECK_NET_CLIENT_ID_VALID(id);
    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    net_lock();
    length = net_recvsize_locked(id);
    net_unlock();
    xSemaphoreGive(net_report_mutex);
    return length;
}

int at_net_recvbuf_delete(int id)
{
    CHECK_NET_CLIENT_ID_VALID(id);
    net_lock();
    g_at_client_handle[id].ipd_notified = 0;
    net_unlock();
    return 0;
}

int at_net_client_send(int id, void * buffer, int length)
{
    CHECK_NET_CLIENT_ID_VALID(id);

    return net_socket_send(id, buffer, length);
}

int at_net_client_close(int id)
{
    CHECK_NET_CLIENT_ID_VALID(id);
    net_lock();
    if (!g_at_client_handle[id].valid) {
        net_unlock();
        return -AT_SUB_HANDLE_INVALID;
    }
    g_at_client_handle[id].close_force = 1;
    g_at_client_handle[id].close_requested = 1;
    net_unlock();
    net_main_wakeup();
    return 0;
}

int at_net_client_close_all(void)
{
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid)
            at_net_client_close(i);
    }

    return 0;
}

/* For server deletion, id == -1 retains clients; the listener owns the completion bit. */
static int net_close_wait(int id, bool close_server)
{
    SemaphoreHandle_t done;
    TimeOut_t timeout;
    TickType_t remaining;
    uint64_t timeout_ms = AT_NET_CLOSE_TIMEOUT_MS;
    uint64_t timeout_ticks;
    int ret = 0;

    if (id < (close_server ? -1 : 0) || id > AT_NET_CLIENT_HANDLE_MAX) {
        return -AT_SUB_HANDLE_INVALID;
    }
    done = xSemaphoreCreateBinary();
    if (!done) {
        return -AT_SUB_NO_MEMORY;
    }

    net_lock();
    if (net_close_done) {
        net_unlock();
        vSemaphoreDelete(done);
        return -AT_SUB_CMD_PROCESSING;
    }
    if (!close_server && id < AT_NET_CLIENT_HANDLE_MAX && !g_at_client_handle[id].valid) {
        net_unlock();
        vSemaphoreDelete(done);
        return -AT_SUB_CMD_EXEC_FAIL;
    }
    net_close_done = done;
    net_close_pending = 0;
    if (close_server) {
        at_net_server_handle *server = &g_at_server_handle[0];
        server->close_requested = 1;
        server->close_clients = id >= 0 || server->type == NET_SERVER_UDP;
        if (server->close_clients) {
            id = AT_NET_CLIENT_HANDLE_MAX;
        }
        net_close_pending = 1U << AT_NET_CLIENT_HANDLE_MAX;
    }
    for (int i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        at_net_client_handle *client = &g_at_client_handle[i];
        if ((id == AT_NET_CLIENT_HANDLE_MAX || id == i) && client->valid &&
            (!close_server || client->socket_accept)) {
            if (!close_server) {
                net_close_pending |= 1U << i;
            }
            client->close_force = 1;
            client->close_requested = 1;
            if (client->so_linger > 0) {
                timeout_ms += (uint64_t)client->so_linger * 1000;
            }
        }
    }
    net_unlock();

    /* Include each socket's configured linger time, and keep the wait finite. */
    timeout_ticks = (timeout_ms * configTICK_RATE_HZ + 999) / 1000;
    remaining = timeout_ticks < portMAX_DELAY ? (TickType_t)timeout_ticks : portMAX_DELAY - 1;
    vTaskSetTimeOutState(&timeout);
    net_main_wakeup();
    for (;;) {
        net_lock();
        if (!net_close_pending || xTaskCheckForTimeOut(&timeout, &remaining) != pdFALSE) {
            if (net_close_pending) {
                ret = -AT_SUB_TIMEOUT;
            }
            net_close_pending = 0;
            net_close_done = NULL;
            net_unlock();
            break;
        }
        net_unlock();
        /* A binary notification may cover several closes; always recheck the pending set. */
        xSemaphoreTake(done, remaining);
    }
    vSemaphoreDelete(done);
    return ret;
}

/* id == AT_NET_CLIENT_HANDLE_MAX closes the current set of connections. */
int at_net_client_close_wait(int id)
{
    return net_close_wait(id, false);
}

int at_net_server_sockets_close_all(void)
{
    int i;

    for (i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid && g_at_client_handle[i].socket_accept) {
            at_net_client_close(i);
        }
    }

    return 0;
}

int at_net_server_id_is_valid(int id)
{
    if (id < 0 || id >= AT_NET_SERVER_HANDLE_MAX)
        return 0;
    else
        return 1;
}

int at_net_server_udp_create(uint16_t port, int max_conn,  int timeout, uint8_t is_ipv6)
{
    int id = 0;
    int fd;

    if (g_at_server_handle[id].valid || g_at_server_handle[id].close_requested) {
        AT_NET_PRINTF("already create\r\n");
        return -1;
    }

    fd = udp_server_create(port, max_conn, is_ipv6);
    if (fd < 0) {
        AT_NET_PRINTF("create failed\r\n");
        return -1;
    }

    net_lock();
    g_at_server_handle[id].valid = 1;
    net_main_wakeup();
    g_at_server_handle[id].type = NET_SERVER_UDP;
    g_at_server_handle[id].fd = fd;
    g_at_server_handle[id].is_ipv6 = is_ipv6;
    g_at_server_handle[id].port = port;
    g_at_server_handle[id].recv_timeout = timeout;
    g_at_server_handle[id].ca_enable = 0;
    g_at_server_handle[id].client_max = max_conn;
    g_at_server_handle[id].client_num = 0;
    g_at_server_handle[id].netif = 0;
    net_unlock();
    return 0;
}

int at_net_server_tcp_create(uint16_t port, int max_conn,  int timeout, uint8_t is_ipv6, int netif)
{
    int id = 0;
    int fd;

    if (g_at_server_handle[id].valid || g_at_server_handle[id].close_requested) {
        AT_NET_PRINTF("already create\r\n");
        return -EALREADY;
    }

    fd = tcp_server_create(port, max_conn, is_ipv6, netif);
    if (fd < 0) {
        AT_NET_PRINTF("create failed\r\n");
        return fd;
    }

    net_lock();
    g_at_server_handle[id].valid = 1;
    net_main_wakeup();
    g_at_server_handle[id].type = NET_SERVER_TCP;
    g_at_server_handle[id].fd = fd;
    g_at_server_handle[id].is_ipv6 = is_ipv6;
    g_at_server_handle[id].port = port;
    g_at_server_handle[id].recv_timeout = timeout;
    g_at_server_handle[id].ca_enable = 0;
    g_at_server_handle[id].client_max = max_conn;
    g_at_server_handle[id].client_num = 0;
    for (int i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid && g_at_client_handle[i].socket_accept) {
            g_at_server_handle[id].client_num++;
        }
    }
    g_at_server_handle[id].netif = netif;
    net_unlock();
    return 0;
}

static int net_server_ssl_create(uint16_t port, int max_conn, int timeout, int ca_enable,
                                 uint8_t is_ipv6, int netif, bool require_credentials)
{
    int id = 0;
    int fd;

    if (g_at_server_handle[id].valid || g_at_server_handle[id].close_requested) {
        AT_NET_PRINTF("already create\r\n");
        return -EALREADY;
    }

    if (require_credentials) {
        ssl_conn_param_t param = {0};
        int ret = net_server_ssl_load_credentials(id, ca_enable, true, &param);

        if (ret == 0 && param.own_cert) {
            ret = mbedtls_ssl_verify_cert_key_match(param.own_cert, param.own_cert_len,
                                                   param.private_cert, param.private_cert_len);
        }
        if (ret == 0 && ca_enable) {
            mbedtls_x509_crt ca;
            mbedtls_x509_crt_init(&ca);
            ret = mbedtls_x509_crt_parse(&ca, (const unsigned char *)param.ca_cert, (size_t)param.ca_cert_len);
            mbedtls_x509_crt_free(&ca);
        }
        net_server_ssl_free_credentials(&param);
        if (ret != 0) {
            return -EACCES;
        }
    }

    fd = tcp_server_create(port, max_conn, is_ipv6, netif);
    if (fd < 0) {
        AT_NET_PRINTF("create failed\r\n");
        return fd;
    }


    net_lock();
    g_at_server_handle[id].valid = 1;
    net_main_wakeup();
    g_at_server_handle[id].type = NET_SERVER_SSL;
    g_at_server_handle[id].fd = fd;
    g_at_server_handle[id].is_ipv6 = is_ipv6;
    g_at_server_handle[id].port = port;
    g_at_server_handle[id].recv_timeout = timeout;
    g_at_server_handle[id].ca_enable = ca_enable;
    g_at_server_handle[id].require_ssl_credentials = require_credentials;
    g_at_server_handle[id].client_max = max_conn;
    g_at_server_handle[id].client_num = 0;
    for (int i = 0; i < AT_NET_CLIENT_HANDLE_MAX; i++) {
        if (g_at_client_handle[i].valid && g_at_client_handle[i].socket_accept) {
            g_at_server_handle[id].client_num++;
        }
    }
    g_at_server_handle[id].netif = netif;

    net_unlock();
    return 0;
}

int at_net_server_ssl_create(uint16_t port, int max_conn, int timeout, int ca_enable, uint8_t is_ipv6, int netif)
{
    return net_server_ssl_create(port, max_conn, timeout, ca_enable, is_ipv6, netif, false);
}

int at_net_server_is_created(uint16_t *port, char *type, int *ca_enable, int *netif)
{
    int id = 0;
    CHECK_NET_SERVER_ID_VALID(id);

    net_lock();
    if (!g_at_server_handle[id].valid) {
        net_unlock();
        return 0;
    }

    if (port) {
        *port = g_at_server_handle[id].port;
    }
    if (type) {
        const char *name = g_at_server_handle[id].type == NET_SERVER_TCP ? "TCP" :
                           g_at_server_handle[id].type == NET_SERVER_SSL ? "SSL" : "UDP";
        snprintf(type, 8, "%s%s", name, g_at_server_handle[id].is_ipv6 ? "v6" : "");
    }
    if (ca_enable) {
        *ca_enable = g_at_server_handle[id].ca_enable;
    }
    if (netif) {
        *netif = g_at_server_handle[id].netif;
    }
    net_unlock();
    return 1;
}

static void _net_server_close(int evtid, void *arg)
{
    int id = 0;
    net_lock();
    int valid = g_at_server_handle[id].valid;
    net_server_type type = g_at_server_handle[id].type;
    int fd = g_at_server_handle[id].fd;

    net_unlock();

    if (valid && (type == NET_SERVER_TCP || type == NET_SERVER_SSL))
       tcp_server_close(fd);

    if (valid && type == NET_SERVER_UDP)
       udp_server_close(fd);

    net_lock();
    g_at_server_handle[id].valid = 0;
    g_at_server_handle[id].close_requested = 0;
    g_at_server_handle[id].close_clients = 0;
    g_at_server_handle[id].fd = -1;
    if (net_close_pending & (1U << AT_NET_CLIENT_HANDLE_MAX)) {
        net_close_pending &= ~(1U << AT_NET_CLIENT_HANDLE_MAX);
        xSemaphoreGive(net_close_done);
    }
    net_unlock();
}

int at_net_server_close(int close_clients)
{
    return net_close_wait(close_clients ? AT_NET_CLIENT_HANDLE_MAX : -1, true);
}

int at_net_throuthput_udp_linktype(int linkid)
{
    if ((!at_net_client_id_is_valid(linkid)) || (!at_net_client_is_connected(linkid))) {
        return 0;
    }
    return (g_at_client_handle[linkid].type == NET_CLIENT_UDP);
}

#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
#define AT_MDNS_SEEN_PTR  0x01
#define AT_MDNS_SEEN_SRV  0x02
#define AT_MDNS_SEEN_TXT  0x04
#define AT_MDNS_SEEN_A    0x08
#define AT_MDNS_SEEN_AAAA 0x10
#define AT_MDNS_INTERFACE_COUNT 3
#define AT_MDNS_SOCKETS_PER_INTERFACE 2
#define AT_MDNS_SOCKET_COUNT (AT_MDNS_INTERFACE_COUNT * AT_MDNS_SOCKETS_PER_INTERFACE)
#define AT_MDNS_TTL      3600
#define AT_MDNS_PORT     5353
#define AT_MDNS_PACKET_MAX_LEN 2048

typedef struct {
    struct netif *netif;
    s8_t service_slot;
} at_net_mdns_service_t;

typedef struct {
    at_net_mdns_service_t services[AT_MDNS_INTERFACE_COUNT];
    uint8_t txt_count;
    char (*txt_items)[AT_NET_MDNS_TXT_ITEM_MAX_LEN];
} at_net_mdns_handle_t;

typedef struct {
    struct mdns_domain target;
    uint8_t seen;
} at_net_mdns_record_t;

typedef struct {
    const ip_addr_t *source;
    const struct mdns_domain *owner;
    struct pbuf *packet;
    uint16_t type;
    uint16_t offset;
    uint16_t length;
    uint8_t netif;
} at_net_mdns_rr_t;

typedef struct {
    struct mdns_domain domain;
    at_net_mdns_query_type_t type;
    at_net_mdns_result_t *results;
    at_net_mdns_record_t *records;
    int sockets[AT_MDNS_SOCKET_COUNT];
    uint8_t netif_index[AT_MDNS_INTERFACE_COUNT];
    uint16_t transaction_id;
    int complete;
    int max_results;
    int result_count;
    const char *service;
    const char *proto;
} at_net_mdns_search_t;

static at_net_mdns_handle_t *g_at_net_mdns;
static int g_at_net_mdns_is_init;

static const u16_t at_net_mdns_rrtypes[7][2] = {
    {DNS_RRTYPE_PTR, 0},
    {DNS_RRTYPE_TXT, 0},
    {DNS_RRTYPE_SRV, 0},
    {DNS_RRTYPE_TXT, DNS_RRTYPE_SRV},
    {DNS_RRTYPE_A, 0},
    {DNS_RRTYPE_AAAA, 0},
    {DNS_RRTYPE_A, DNS_RRTYPE_AAAA},
};

static int at_net_mdns_label_valid(const char *label)
{
    return label && label[0] && strlen(label) <= AT_NET_MDNS_LABEL_MAX_LEN;
}

static int at_net_mdns_proto_parse(const char *proto, enum mdns_sd_proto *out)
{
    if (proto && strcmp(proto, "_tcp") == 0) {
        *out = DNSSD_PROTO_TCP;
        return 0;
    }
    if (proto && strcmp(proto, "_udp") == 0) {
        *out = DNSSD_PROTO_UDP;
        return 0;
    }
    return -1;
}

static int at_net_mdns_domain_build(struct mdns_domain *domain, const char *name,
                                    const char *service, const char *proto)
{
    memset(domain, 0, sizeof(*domain));
    if (name && mdns_domain_add_label(domain, name, strlen(name)) != ERR_OK) {
        return -1;
    }
    if (service &&
        (mdns_domain_add_label(domain, service, strlen(service)) != ERR_OK ||
         mdns_domain_add_label(domain, proto, strlen(proto)) != ERR_OK)) {
        return -1;
    }
    if (mdns_domain_add_label(domain, "local", 5) != ERR_OK ||
        mdns_domain_add_label(domain, "", 0) != ERR_OK) {
        return -1;
    }
    return 0;
}

static int at_net_mdns_domain_to_string(const struct mdns_domain *domain, char *out, size_t out_len)
{
    size_t pos = 0;
    uint16_t offset = 0;

    while (offset < domain->length) {
        uint8_t len = domain->name[offset++];

        if (!len) {
            if (pos >= out_len) {
                return -1;
            }
            out[pos] = '\0';
            return 0;
        }
        if (len > AT_NET_MDNS_LABEL_MAX_LEN || offset + len > domain->length ||
            pos + (pos != 0) + len >= out_len) {
            return -1;
        }
        if (pos) {
            out[pos++] = '.';
        }
        memcpy(out + pos, domain->name + offset, len);
        pos += len;
        offset += len;
    }
    return -1;
}

static int at_net_mdns_instance_name(const struct mdns_domain *domain,
                                     const struct mdns_domain *service, char *instance)
{
    struct mdns_domain suffix;
    uint8_t len = domain->name[0];

    if (!len || len > AT_NET_MDNS_LABEL_MAX_LEN || len + 1 >= domain->length) {
        return -1;
    }
    memset(&suffix, 0, sizeof(suffix));
    suffix.length = domain->length - len - 1;
    memcpy(suffix.name, domain->name + len + 1, suffix.length);
    if (!mdns_domain_eq(&suffix, (struct mdns_domain *)service)) {
        return -1;
    }
    memcpy(instance, domain->name + 1, len);
    instance[len] = '\0';
    return 0;
}

static int at_net_mdns_err_to_sub_code(err_t err)
{
    return err == ERR_OK ? 0 : (err == ERR_MEM ? AT_SUB_NO_MEMORY : AT_SUB_CMD_EXEC_FAIL);
}

static void at_net_mdns_txt_fn(struct mdns_service *service, void *txt_userdata)
{
    at_net_mdns_handle_t *handle = txt_userdata;
    int i;

    for (i = 0; i < handle->txt_count; i++) {
        if (mdns_resp_add_service_txtitem(service, handle->txt_items[i],
                                         strlen(handle->txt_items[i])) != ERR_OK) {
            AT_CMD_PRINTF("Failed to add mDNS TXT item\r\n");
            break;
        }
    }
}

/* Called with the TCP/IP core locked, including from start when replacing a service. */
/* The AT interface IDs are STA=1, SoftAP=2, Ethernet=3. */
static void at_net_mdns_get_interfaces(struct netif *interfaces[AT_MDNS_INTERFACE_COUNT])
{
    struct netif *sta = at_wifi_netif_get(AT_WIFI_VIF_STA);
    struct netif *ap = at_wifi_netif_get(AT_WIFI_VIF_AP);
    struct netif *netif;

    NETIF_FOREACH(netif) {
        if (netif == sta) {
            interfaces[0] = netif;
        } else if (netif == ap) {
            interfaces[1] = netif;
        } else if (!interfaces[2] && netif->name[0] == 'e' && netif->name[1] == 'x') {
            interfaces[2] = netif;
        }
    }
}

static void at_net_mdns_release_service_locked(at_net_mdns_service_t *entry)
{
    if (entry->netif) {
        if (entry->service_slot >= 0) {
            mdns_resp_del_service(entry->netif, entry->service_slot);
        }
        mdns_resp_remove_netif(entry->netif);
        entry->netif = NULL;
    }
}

#if LWIP_NETIF_EXT_STATUS_CALLBACK
static void at_net_mdns_remove_interface_locked(struct netif *netif)
{
    if (g_at_net_mdns) {
        for (int i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
            at_net_mdns_service_t *entry = &g_at_net_mdns->services[i];
            if (entry->netif == netif) {
                at_net_mdns_release_service_locked(entry);
                break;
            }
        }
    }
}
#endif

static void at_net_mdns_release_locked(at_net_mdns_handle_t *handle)
{
    if (!handle) {
        return;
    }
    for (int i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
        at_net_mdns_release_service_locked(&handle->services[i]);
    }
    at_free(handle->txt_items);
    at_free(handle);
}

static void at_net_mdns_stop_locked(void)
{
    at_net_mdns_release_locked(g_at_net_mdns);
    g_at_net_mdns = NULL;
}

int at_net_mdns_stop(void)
{
    LOCK_TCPIP_CORE();
    at_net_mdns_stop_locked();
    UNLOCK_TCPIP_CORE();
    return 0;
}

int at_net_mdns_start(const char *hostname, const char *service, uint16_t port,
                      const char *instance, const char *proto,
                      const char txt_items[][AT_NET_MDNS_TXT_ITEM_MAX_LEN], uint8_t txt_count)
{
    enum mdns_sd_proto mdns_proto;
    at_net_mdns_handle_t *handle;
    struct netif *interfaces[AT_MDNS_INTERFACE_COUNT] = {0};
    size_t txt_length = 0;
    int ret = 0;
    int i;

    if (!at_net_mdns_label_valid(hostname) || !at_net_mdns_label_valid(service) ||
        !at_net_mdns_label_valid(instance) || service[0] != '_' || !port ||
        txt_count > AT_NET_MDNS_TXT_ITEM_MAX_NUM || (txt_count && !txt_items) ||
        at_net_mdns_proto_parse(proto, &mdns_proto) != 0) {
        return AT_SUB_PARA_VALUE_INVALID;
    }
    for (i = 0; i < txt_count; i++) {
        size_t len = strnlen(txt_items[i], AT_NET_MDNS_TXT_ITEM_MAX_LEN);
        if (len == AT_NET_MDNS_TXT_ITEM_MAX_LEN) {
            return AT_SUB_PARA_LENGTH_MISMATCH;
        }
        txt_length += 1 + len;
    }
    if (txt_length >= MDNS_DOMAIN_MAXLEN) {
        return AT_SUB_PARA_LENGTH_MISMATCH;
    }

    handle = at_malloc(sizeof(*handle));
    if (!handle) {
        return AT_SUB_NO_MEMORY;
    }
    memset(handle, 0, sizeof(*handle));
    if (txt_count) {
        handle->txt_items = at_malloc(txt_count * AT_NET_MDNS_TXT_ITEM_MAX_LEN);
        if (!handle->txt_items) {
            at_free(handle);
            return AT_SUB_NO_MEMORY;
        }
        memcpy(handle->txt_items, txt_items, txt_count * AT_NET_MDNS_TXT_ITEM_MAX_LEN);
    }
    handle->txt_count = txt_count;

    LOCK_TCPIP_CORE();
    at_net_mdns_get_interfaces(interfaces);
    if (!interfaces[0] && !interfaces[1] && !interfaces[2]) {
        ret = AT_SUB_NOT_INIT;
        goto fail;
    }
    if (!g_at_net_mdns_is_init) {
        mdns_resp_init();
        g_at_net_mdns_is_init = 1;
    }
    at_net_mdns_stop_locked();
    for (i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
        struct netif *netif = interfaces[i];
        at_net_mdns_service_t *entry = &handle->services[i];

        if (!netif) {
            continue;
        }
        ret = at_net_mdns_err_to_sub_code(mdns_resp_add_netif(netif, hostname, AT_MDNS_TTL));
        if (ret) {
            goto fail;
        }
        entry->netif = netif;
        entry->service_slot = mdns_resp_add_service(netif, instance, service, mdns_proto, port,
                                                    AT_MDNS_TTL,
                                                    txt_count ? at_net_mdns_txt_fn : NULL, handle);
        if (entry->service_slot < 0) {
            ret = AT_SUB_NO_RESOURCE;
            goto fail;
        }
    }
    g_at_net_mdns = handle;
    UNLOCK_TCPIP_CORE();
    return 0;

fail:
    at_net_mdns_release_locked(handle);
    UNLOCK_TCPIP_CORE();
    return ret;
}

static int at_net_mdns_result_index(at_net_mdns_search_t *ctx, const char *instance,
                                    uint8_t netif, uint8_t ip_type, int create)
{
    int i;

    for (i = 0; i < ctx->result_count; i++) {
        if (ctx->results[i].netif == netif && ctx->results[i].ip_type == ip_type &&
            (!instance || strcasecmp(ctx->results[i].ptr, instance) == 0)) {
            return i;
        }
    }
    if (!create || ctx->result_count >= ctx->max_results) {
        return -1;
    }
    i = ctx->result_count++;
    ctx->results[i].netif = netif;
    ctx->results[i].ip_type = ip_type;
    if (instance) {
        strlcpy(ctx->results[i].ptr, instance, sizeof(ctx->results[i].ptr));
    }
    return i;
}

static int at_net_mdns_txt_parse(at_net_mdns_result_t *result, const at_net_mdns_rr_t *rr)
{
    uint16_t pos = 0;
    int i;

    /* Validate the complete TXT RDATA before adding any items. */
    while (pos < rr->length) {
        uint8_t len;
        if (pbuf_copy_partial(rr->packet, &len, 1, rr->offset + pos) != 1 ||
            pos + 1 + len > rr->length) {
            return -1;
        }
        pos += 1 + len;
    }
    pos = 0;
    while (pos < rr->length) {
        uint8_t len;
        char txt[AT_NET_MDNS_TXT_ITEM_MAX_LEN] = {0};
        int copy_len;

        pbuf_copy_partial(rr->packet, &len, 1, rr->offset + pos++);
        copy_len = LWIP_MIN(len, sizeof(txt) - 1);
        pbuf_copy_partial(rr->packet, txt, copy_len, rr->offset + pos);
        pos += len;
        if (!len) {
            continue;
        }
        for (i = 0; i < result->txt_num; i++) {
            if (strcmp(result->txt[i], txt) == 0) {
                break;
            }
        }
        if (i == result->txt_num && result->txt_num < AT_NET_MDNS_TXT_ITEM_MAX_NUM) {
            strlcpy(result->txt[result->txt_num++], txt, AT_NET_MDNS_TXT_ITEM_MAX_LEN);
        }
    }
    return 0;
}

static void at_net_mdns_store_record(at_net_mdns_search_t *ctx, int index,
                                     const at_net_mdns_rr_t *rr)
{
    at_net_mdns_result_t *result = &ctx->results[index];
    at_net_mdns_record_t *record = &ctx->records[index];
    int i;

    switch (rr->type) {
        case DNS_RRTYPE_SRV: {
            struct mdns_domain target;
            uint16_t port;
            uint16_t end;
            char hostname[AT_NET_MDNS_DOMAIN_MAX_LEN];

            if (rr->length < 7 ||
                pbuf_copy_partial(rr->packet, &port, 2, rr->offset + 4) != 2) {
                return;
            }
            end = mdns_readname(rr->packet, rr->offset + 6, &target);
            if (end == MDNS_READNAME_ERROR || end > rr->offset + rr->length ||
                at_net_mdns_domain_to_string(&target, hostname, sizeof(hostname)) != 0 || !hostname[0]) {
                return;
            }
            if ((record->seen & AT_MDNS_SEEN_SRV) &&
                (!mdns_domain_eq(&record->target, &target) || result->port != lwip_ntohs(port))) {
                result->a_num = 0;
                result->aaaa_num = 0;
                record->seen &= ~(AT_MDNS_SEEN_A | AT_MDNS_SEEN_AAAA);
            }
            record->target = target;
            strlcpy(result->srv, hostname, sizeof(result->srv));
            result->port = lwip_ntohs(port);
            record->seen |= AT_MDNS_SEEN_SRV;
            break;
        }
        case DNS_RRTYPE_TXT:
            if (at_net_mdns_txt_parse(result, rr) == 0) {
                record->seen |= AT_MDNS_SEEN_TXT;
            }
            break;
        case DNS_RRTYPE_A: {
            ip4_addr_t addr;
            char text[16];

            if (rr->length != 4 || pbuf_copy_partial(rr->packet, &addr, 4, rr->offset) != 4) {
                return;
            }
            ip4addr_ntoa_r(&addr, text, sizeof(text));
            for (i = 0; i < result->a_num; i++) {
                if (strcmp(result->a[i], text) == 0) {
                    break;
                }
            }
            if (i == result->a_num && result->a_num < AT_NET_MDNS_QUERY_RECORD_MAX) {
                strlcpy(result->a[result->a_num++], text, sizeof(text));
            }
            record->seen |= AT_MDNS_SEEN_A;
            break;
        }
#if LWIP_IPV6
        case DNS_RRTYPE_AAAA: {
            ip6_addr_t addr = {0};
            char text[40];

            if (rr->length != 16 || pbuf_copy_partial(rr->packet, addr.addr, 16, rr->offset) != 16) {
                return;
            }
            ip6addr_ntoa_r(&addr, text, sizeof(text));
            for (i = 0; i < result->aaaa_num; i++) {
                if (strcmp(result->aaaa[i], text) == 0) {
                    break;
                }
            }
            if (i == result->aaaa_num && result->aaaa_num < AT_NET_MDNS_QUERY_RECORD_MAX) {
                strlcpy(result->aaaa[result->aaaa_num++], text, sizeof(text));
            }
            record->seen |= AT_MDNS_SEEN_AAAA;
            break;
        }
#endif
        default:
            break;
    }
}

static void at_net_mdns_search_result(const at_net_mdns_rr_t *rr, void *arg)
{
    at_net_mdns_search_t *ctx = arg;
    char instance[AT_NET_MDNS_LABEL_MAX_LEN + 1];
    uint8_t ip_type;
    int index;
    int i;

    if (!rr) {
        static const uint8_t required[] = {
            AT_MDNS_SEEN_PTR | AT_MDNS_SEEN_SRV | AT_MDNS_SEEN_TXT,
            AT_MDNS_SEEN_TXT,
            AT_MDNS_SEEN_SRV,
            AT_MDNS_SEEN_TXT | AT_MDNS_SEEN_SRV,
            AT_MDNS_SEEN_A,
            AT_MDNS_SEEN_AAAA,
            AT_MDNS_SEEN_A | AT_MDNS_SEEN_AAAA,
        };
        int ready = 0;

        for (i = 0; i < ctx->result_count; i++) {
            uint8_t seen = ctx->records[i].seen;
            if ((seen & required[ctx->type]) == required[ctx->type] &&
                (ctx->type != AT_NET_MDNS_QUERY_PTR || (seen & (AT_MDNS_SEEN_A | AT_MDNS_SEEN_AAAA)))) {
                ready++;
            }
        }
        if (ready >= ctx->max_results) {
            ctx->complete = 1;
        }
        return;
    }

    ip_type = IP_IS_V6(rr->source) ? 1 : 0;
    if (ctx->type == AT_NET_MDNS_QUERY_PTR) {
        if (rr->type == DNS_RRTYPE_PTR && mdns_domain_eq(&ctx->domain, (struct mdns_domain *)rr->owner)) {
            struct mdns_domain target;
            uint16_t end = mdns_readname(rr->packet, rr->offset, &target);

            if (end == MDNS_READNAME_ERROR || end > rr->offset + rr->length ||
                at_net_mdns_instance_name(&target, &ctx->domain, instance) != 0) {
                return;
            }
            index = at_net_mdns_result_index(ctx, instance, rr->netif, ip_type, 1);
            if (index >= 0) {
                ctx->records[index].seen |= AT_MDNS_SEEN_PTR;
            }
        } else if (rr->type == DNS_RRTYPE_SRV || rr->type == DNS_RRTYPE_TXT) {
            if (at_net_mdns_instance_name(rr->owner, &ctx->domain, instance) != 0) {
                return;
            }
            index = at_net_mdns_result_index(ctx, instance, rr->netif, ip_type, 0);
            if (index >= 0) {
                at_net_mdns_store_record(ctx, index, rr);
            }
        } else if (rr->type == DNS_RRTYPE_A || rr->type == DNS_RRTYPE_AAAA) {
            for (i = 0; i < ctx->result_count; i++) {
                if (ctx->results[i].netif == rr->netif && ctx->results[i].ip_type == ip_type &&
                    (ctx->records[i].seen & AT_MDNS_SEEN_SRV) &&
                    mdns_domain_eq(&ctx->records[i].target, (struct mdns_domain *)rr->owner)) {
                    at_net_mdns_store_record(ctx, i, rr);
                }
            }
        }
        return;
    }

    if (!mdns_domain_eq(&ctx->domain, (struct mdns_domain *)rr->owner) ||
        (rr->type != at_net_mdns_rrtypes[ctx->type][0] &&
         rr->type != at_net_mdns_rrtypes[ctx->type][1])) {
        return;
    }
    index = at_net_mdns_result_index(ctx, NULL, rr->netif, ip_type, 1);
    if (index >= 0) {
        at_net_mdns_store_record(ctx, index, rr);
        if (!ctx->records[index].seen) {
            memset(&ctx->results[index], 0, sizeof(ctx->results[index]));
            ctx->result_count--;
        }
    }
}

/* Legacy unicast mDNS uses an ephemeral source port and does not bind port 5353. */
static err_t at_net_mdns_send(at_net_mdns_search_t *ctx, const struct mdns_domain *domain,
                              const uint16_t *types, uint8_t count, uint8_t netif)
{
    uint8_t packet[SIZEOF_DNS_HDR + 2 * (MDNS_DOMAIN_MAXLEN + 4)] = {0};
    struct dns_hdr header = {0};
    size_t length = SIZEOF_DNS_HDR;
    int sent = 0;
    int i;

    header.id = lwip_htons(ctx->transaction_id);
    header.numquestions = lwip_htons(count);
    memcpy(packet, &header, sizeof(header));
    for (i = 0; i < count; i++) {
        uint16_t value;

        memcpy(packet + length, domain->name, domain->length);
        length += domain->length;
        value = lwip_htons(types[i]);
        memcpy(packet + length, &value, sizeof(value));
        length += sizeof(value);
        value = lwip_htons(DNS_RRCLASS_IN | 0x8000);
        memcpy(packet + length, &value, sizeof(value));
        length += sizeof(value);
    }
    for (i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
        int slot = i * AT_MDNS_SOCKETS_PER_INTERFACE;
        if (netif && netif != i + 1) {
            continue;
        }
        if (ctx->sockets[slot] >= 0) {
            struct sockaddr_in peer = {0};
            peer.sin_family = AF_INET;
            peer.sin_port = lwip_htons(AT_MDNS_PORT);
            peer.sin_addr.s_addr = PP_HTONL(0xe00000fb);
            sent |= lwip_sendto(ctx->sockets[slot], packet, length, 0,
                                (struct sockaddr *)&peer, sizeof(peer)) == (int)length;
        }
#if LWIP_IPV6
        if (ctx->sockets[slot + 1] >= 0) {
            static const uint8_t group[16] = {0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xfb};
            struct sockaddr_in6 peer = {0};
            peer.sin6_family = AF_INET6;
            peer.sin6_port = lwip_htons(AT_MDNS_PORT);
            peer.sin6_scope_id = ctx->netif_index[i];
            memcpy(&peer.sin6_addr, group, sizeof(group));
            sent |= lwip_sendto(ctx->sockets[slot + 1], packet, length, 0,
                                (struct sockaddr *)&peer, sizeof(peer)) == (int)length;
        }
#endif
    }
    return sent ? ERR_OK : ERR_RTE;
}

static err_t at_net_mdns_send_queries(at_net_mdns_search_t *ctx)
{
    const u16_t *types = at_net_mdns_rrtypes[ctx->type];
    err_t err = at_net_mdns_send(ctx, &ctx->domain, types, types[1] ? 2 : 1, 0);
    int i;

    if (err != ERR_OK || ctx->type != AT_NET_MDNS_QUERY_PTR) {
        return err;
    }
    for (i = 0; i < ctx->result_count; i++) {
        if ((ctx->records[i].seen & (AT_MDNS_SEEN_SRV | AT_MDNS_SEEN_TXT)) !=
            (AT_MDNS_SEEN_SRV | AT_MDNS_SEEN_TXT)) {
            struct mdns_domain instance;
            if (at_net_mdns_domain_build(&instance, ctx->results[i].ptr, ctx->service, ctx->proto) == 0) {
                at_net_mdns_send(ctx, &instance, at_net_mdns_rrtypes[AT_NET_MDNS_QUERY_TXT_SRV], 2,
                                 ctx->results[i].netif);
            }
        }
        if (ctx->records[i].seen & AT_MDNS_SEEN_SRV) {
#if LWIP_IPV6
            at_net_mdns_send(ctx, &ctx->records[i].target,
                             at_net_mdns_rrtypes[AT_NET_MDNS_QUERY_A_AAAA], 2, ctx->results[i].netif);
#else
            at_net_mdns_send(ctx, &ctx->records[i].target,
                             at_net_mdns_rrtypes[AT_NET_MDNS_QUERY_A], 1, ctx->results[i].netif);
#endif
        }
    }
    return ERR_OK;
}

static int at_net_mdns_socket_open(const struct sockaddr *local, socklen_t length,
                                   const struct ifreq *interface)
{
    uint8_t ttl = 255;
    int fd = lwip_socket(local->sa_family, SOCK_DGRAM, IPPROTO_UDP);

    if (fd < 0) {
        return -1;
    }
    if (lwip_setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, interface, sizeof(*interface)) != 0 ||
        lwip_bind(fd, local, length) != 0 ||
        lwip_setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl)) != 0) {
        lwip_close(fd);
        return -1;
    }
    if (local->sa_family == AF_INET &&
        lwip_setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF,
                        &((const struct sockaddr_in *)local)->sin_addr, sizeof(struct in_addr)) != 0) {
        lwip_close(fd);
        return -1;
    }
    return fd;
}

static void at_net_mdns_receive(at_net_mdns_search_t *ctx, struct pbuf *packet,
                                const ip_addr_t *source, uint8_t netif)
{
    struct dns_hdr header;
    uint32_t answers;
    int pass;

    if (pbuf_copy_partial(packet, &header, sizeof(header), 0) != sizeof(header) ||
        !(header.flags1 & DNS_FLAG1_RESPONSE) || DNS_HDR_GET_OPCODE(&header) ||
        (header.id != lwip_htons(ctx->transaction_id) && header.id != 0)) {
        return;
    }
    answers = (uint32_t)lwip_ntohs(header.numanswers) +
              lwip_ntohs(header.numauthrr) + lwip_ntohs(header.numextrarr);
    /* Validate first, then process PTR, SRV/TXT and addresses in dependency order. */
    for (pass = -1; pass < 3; pass++) {
        struct mdns_domain owner;
        uint16_t offset = SIZEOF_DNS_HDR;
        uint32_t i;

        for (i = 0; i < lwip_ntohs(header.numquestions); i++) {
            offset = mdns_readname(packet, offset, &owner);
            if (offset == MDNS_READNAME_ERROR || (uint32_t)offset + 4 > packet->tot_len) {
                return;
            }
            offset += 4;
        }
        for (i = 0; i < answers; i++) {
            uint8_t fields[10];
            at_net_mdns_rr_t rr;
            uint16_t klass;
            uint32_t ttl;
            int record_pass;

            offset = mdns_readname(packet, offset, &owner);
            if (offset == MDNS_READNAME_ERROR ||
                pbuf_copy_partial(packet, fields, sizeof(fields), offset) != sizeof(fields)) {
                return;
            }
            rr.type = ((uint16_t)fields[0] << 8) | fields[1];
            klass = (((uint16_t)fields[2] << 8) | fields[3]) & 0x7fff;
            ttl = ((uint32_t)fields[4] << 24) | ((uint32_t)fields[5] << 16) |
                  ((uint32_t)fields[6] << 8) | fields[7];
            rr.length = ((uint16_t)fields[8] << 8) | fields[9];
            rr.offset = offset + sizeof(fields);
            if ((uint32_t)offset + sizeof(fields) + rr.length > packet->tot_len) {
                return;
            }
            offset = rr.offset + rr.length;
            if (pass < 0 || klass != DNS_RRCLASS_IN || !ttl) {
                continue;
            }
            switch (rr.type) {
                case DNS_RRTYPE_PTR: record_pass = 0; break;
                case DNS_RRTYPE_SRV:
                case DNS_RRTYPE_TXT: record_pass = 1; break;
                case DNS_RRTYPE_A:
                case DNS_RRTYPE_AAAA: record_pass = 2; break;
                default: continue;
            }
            if (record_pass == pass) {
                rr.source = source;
                rr.owner = &owner;
                rr.packet = packet;
                rr.netif = netif;
                at_net_mdns_search_result(&rr, ctx);
            }
        }
    }
    at_net_mdns_search_result(NULL, ctx);
}

int at_net_mdns_query(at_net_mdns_query_type_t query_type, const char *hostname,
                      const char *instance, const char *service, const char *proto,
                      int timeout_ms, at_net_mdns_result_t *results,
                      int max_results, int *result_count)
{
    enum mdns_sd_proto mdns_proto;
    at_net_mdns_search_t ctx;
    struct sockaddr_in local4[AT_MDNS_INTERFACE_COUNT] = {0};
#if LWIP_IPV6
    struct sockaddr_in6 local6[AT_MDNS_INTERFACE_COUNT] = {0};
#endif
    struct netif *interfaces[AT_MDNS_INTERFACE_COUNT] = {0};
    struct ifreq interface_req[AT_MDNS_INTERFACE_COUNT] = {0};
    bool has_interface = false;
    bool has_socket = false;
    uint8_t *buffer;
    uint64_t deadline;
    uint64_t next_send;
    int ret = 0;
    int i;

    if ((unsigned int)query_type > AT_NET_MDNS_QUERY_A_AAAA ||
        timeout_ms < AT_NET_MDNS_QUERY_TIMEOUT_MIN_MS || timeout_ms > AT_NET_MDNS_QUERY_TIMEOUT_MAX_MS ||
        max_results < 1 || max_results > AT_NET_MDNS_QUERY_RESULT_MAX || !results || !result_count) {
        return AT_SUB_PARA_VALUE_INVALID;
    }
    if (query_type >= AT_NET_MDNS_QUERY_A) {
        if (!at_net_mdns_label_valid(hostname)) {
            return AT_SUB_PARA_VALUE_INVALID;
        }
    } else if (!at_net_mdns_label_valid(service) || service[0] != '_' ||
               at_net_mdns_proto_parse(proto, &mdns_proto) != 0 ||
               (query_type != AT_NET_MDNS_QUERY_PTR && !at_net_mdns_label_valid(instance))) {
        return AT_SUB_PARA_VALUE_INVALID;
    }
#if !LWIP_IPV6
    if (query_type == AT_NET_MDNS_QUERY_AAAA || query_type == AT_NET_MDNS_QUERY_A_AAAA) {
        return AT_SUB_CMD_EXEC_FAIL;
    }
#endif
    memset(&ctx, 0, sizeof(ctx));
    for (i = 0; i < AT_MDNS_SOCKET_COUNT; i++) {
        ctx.sockets[i] = -1;
    }
    ctx.type = query_type;
    ctx.results = results;
    ctx.max_results = max_results;
    ctx.service = service;
    ctx.proto = proto;
    ctx.transaction_id = (uint16_t)at_current_ms_get() | 1;
    *result_count = 0;
    memset(results, 0, sizeof(*results) * max_results);
    if (at_net_mdns_domain_build(&ctx.domain,
                                 query_type >= AT_NET_MDNS_QUERY_A ? hostname :
                                 (query_type == AT_NET_MDNS_QUERY_PTR ? NULL : instance),
                                 query_type >= AT_NET_MDNS_QUERY_A ? NULL : service, proto) != 0) {
        return AT_SUB_PARA_VALUE_INVALID;
    }

    LOCK_TCPIP_CORE();
    at_net_mdns_get_interfaces(interfaces);
    for (i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
        struct netif *netif = interfaces[i];
        if (!netif || !netif_is_up(netif) || !netif_is_link_up(netif)) {
            continue;
        }
        has_interface = true;
        ctx.netif_index[i] = netif_get_index(netif);
        netif_index_to_name(ctx.netif_index[i], interface_req[i].ifr_name);
        if (!ip4_addr_isany_val(*netif_ip4_addr(netif))) {
            local4[i].sin_family = AF_INET;
            local4[i].sin_addr.s_addr = ip4_addr_get_u32(netif_ip4_addr(netif));
        }
#if LWIP_IPV6
        for (int j = 0; j < LWIP_IPV6_NUM_ADDRESSES; j++) {
            if (ip6_addr_isvalid(netif_ip6_addr_state(netif, j))) {
                local6[i].sin6_family = AF_INET6;
                local6[i].sin6_scope_id = ctx.netif_index[i];
                memcpy(&local6[i].sin6_addr, netif_ip6_addr(netif, j)->addr, 16);
                break;
            }
        }
#endif
    }
    UNLOCK_TCPIP_CORE();
    if (!has_interface) {
        return AT_SUB_NOT_INIT;
    }
    for (i = 0; i < AT_MDNS_INTERFACE_COUNT; i++) {
        int slot = i * AT_MDNS_SOCKETS_PER_INTERFACE;
        if (local4[i].sin_family) {
            ctx.sockets[slot] = at_net_mdns_socket_open((struct sockaddr *)&local4[i],
                                                        sizeof(local4[i]), &interface_req[i]);
            has_socket |= ctx.sockets[slot] >= 0;
        }
#if LWIP_IPV6
        if (local6[i].sin6_family) {
            ctx.sockets[slot + 1] = at_net_mdns_socket_open((struct sockaddr *)&local6[i],
                                                            sizeof(local6[i]), &interface_req[i]);
            has_socket |= ctx.sockets[slot + 1] >= 0;
        }
#endif
    }
    if (!has_socket) {
        return AT_SUB_CMD_EXEC_FAIL;
    }

    ctx.records = at_malloc(sizeof(*ctx.records) * max_results);
    buffer = at_malloc(AT_MDNS_PACKET_MAX_LEN);
    if (!ctx.records || !buffer) {
        ret = AT_SUB_NO_MEMORY;
        goto out;
    }
    memset(ctx.records, 0, sizeof(*ctx.records) * max_results);
    deadline = at_current_ms_get() + timeout_ms;
    next_send = 0;
    while (!ctx.complete) {
        struct timeval wait;
        fd_set readfds;
        uint64_t now = at_current_ms_get();
        uint64_t wait_ms;
        int max_fd = -1;
        int ready;

        if (now >= deadline) {
            break;
        }
        if (now >= next_send) {
            ret = at_net_mdns_err_to_sub_code(at_net_mdns_send_queries(&ctx));
            if (ret) {
                break;
            }
            next_send = now + 1000;
        }
        wait_ms = LWIP_MIN(deadline - now, next_send - now);
        wait.tv_sec = wait_ms / 1000;
        wait.tv_usec = (wait_ms % 1000) * 1000;
        FD_ZERO(&readfds);
        for (i = 0; i < AT_MDNS_SOCKET_COUNT; i++) {
            if (ctx.sockets[i] >= 0) {
                FD_SET(ctx.sockets[i], &readfds);
                max_fd = LWIP_MAX(max_fd, ctx.sockets[i]);
            }
        }
        ready = lwip_select(max_fd + 1, &readfds, NULL, NULL, &wait);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            ret = AT_SUB_CMD_EXEC_FAIL;
            break;
        }
        for (i = 0; i < AT_MDNS_SOCKET_COUNT; i++) {
            struct sockaddr_storage peer;
            socklen_t peer_len = sizeof(peer);
            ip_addr_t source = {0};
            struct pbuf *packet;
            int length;

            if (ctx.sockets[i] < 0 || !FD_ISSET(ctx.sockets[i], &readfds)) {
                continue;
            }
            length = lwip_recvfrom(ctx.sockets[i], buffer, AT_MDNS_PACKET_MAX_LEN, 0,
                                   (struct sockaddr *)&peer, &peer_len);
            if (length <= 0) {
                continue;
            }
            if ((peer.ss_family == AF_INET &&
                 ((struct sockaddr_in *)&peer)->sin_port != lwip_htons(AT_MDNS_PORT))
#if LWIP_IPV6
                || (peer.ss_family == AF_INET6 &&
                    ((struct sockaddr_in6 *)&peer)->sin6_port != lwip_htons(AT_MDNS_PORT))
#endif
                ) {
                continue;
            }
            sockaddr_to_ipaddr((struct sockaddr *)&peer, &source);
            packet = pbuf_alloc(PBUF_RAW, length, PBUF_REF);
            if (!packet) {
                ret = AT_SUB_NO_MEMORY;
                break;
            }
            packet->payload = buffer;
            at_net_mdns_receive(&ctx, packet, &source, i / AT_MDNS_SOCKETS_PER_INTERFACE + 1);
            pbuf_free(packet);
        }
        if (ret) {
            break;
        }
    }
    *result_count = ctx.result_count;
    if (!ret && !*result_count) {
        ret = AT_SUB_TIMEOUT;
    }
out:
    for (i = 0; i < AT_MDNS_SOCKET_COUNT; i++) {
        if (ctx.sockets[i] >= 0) {
            lwip_close(ctx.sockets[i]);
        }
    }
    at_free(buffer);
    at_free(ctx.records);
    return ret;
}
#endif

static uint8_t g_at_net_sntp_notify = 1;
static bool g_at_net_sntp_work_queued;

void at_net_sntp_notify_reset(int enable)
{
    g_at_net_sntp_notify = enable ? 1 : 0;
}

static void at_net_sntp_report(int eventid, void *arg)
{
    int report;

    (void)eventid;
    (void)arg;

    LOCK_TCPIP_CORE();
    report = (g_at_net_sntp_notify == 2);
    if (report) {
        g_at_net_sntp_notify = 0;
    }
    UNLOCK_TCPIP_CORE();

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (sntp_checkpoint(false) != 0) {
        AT_NET_PRINTF("Failed to save SNTP time\r\n");
    }
#endif
    LOCK_TCPIP_CORE();
    g_at_net_sntp_work_queued = false;
    UNLOCK_TCPIP_CORE();

    if (report) {
        at_report_string("+TIME_UPDATED\r\n");
    }
}

static void at_net_sntp_sync(void)
{
    bool checkpoint_due = false;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    checkpoint_due = sntp_checkpoint_due();
#endif

    if (!g_at_net_sntp_work_queued &&
        (g_at_net_sntp_notify == 1 || checkpoint_due)) {
        struct at_workq work = {
            .pfunc = at_net_sntp_report,
            .arg = NULL,
        };

        if (at_workq_send(0, &work, 0) == pdPASS) {
            g_at_net_sntp_work_queued = true;
            if (g_at_net_sntp_notify == 1) {
                g_at_net_sntp_notify = 2;
            }
        }
    }
}

int at_net_sntp_gettime(struct timespec * tp)
{
    uint32_t seconds, usec;
    int zone = (int)at_net_config->sntp_cfg.timezone;

    if (tp == NULL) {
        return -1;
    }
    if (zone >= -12 && zone <= 14)
        zone = zone*3600;
    else {
        int zone_h = zone/100;
        int zone_m = zone%100;
        zone = zone_h * 3600 + zone_m * 60;
    }

    sntp_get_time(&seconds, &usec);
    tp->tv_sec = (int64_t)seconds + zone;
    tp->tv_nsec = usec * 1000;

    return 0;
}

int at_net_sntp_start(void)
{
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setserver(0, NULL);
    sntp_setserver(1, NULL);
    sntp_setserver(2, NULL);
    if (at_net_config->sntp_cfg.servernum >= 1 && at_net_config->sntp_cfg.server1[0] != '\0')
        sntp_setservername(0, at_net_config->sntp_cfg.server1);
    else
        sntp_setservername(0, NULL);
    if (at_net_config->sntp_cfg.servernum >= 2 && at_net_config->sntp_cfg.server2[0] != '\0')
        sntp_setservername(1, at_net_config->sntp_cfg.server2);
    else
        sntp_setservername(1, NULL);
    if (at_net_config->sntp_cfg.servernum >= 3 && at_net_config->sntp_cfg.server3[0] != '\0')
        sntp_setservername(2, at_net_config->sntp_cfg.server3);
    else
        sntp_setservername(2, NULL);
    sntp_settimesynccb(at_net_sntp_sync);
    sntp_setupdatedelay(at_net_config->sntp_intv.interval);
    sntp_init();
    g_at_net_sntp_is_start = 1;
    return 0;
}

int at_net_sntp_stop(void)
{
    sntp_stop();
    g_at_net_sntp_is_start = 0;
    return 0;
}

int at_net_sntp_is_start(void)
{
    return g_at_net_sntp_is_start;
}

int at_net_start(void)
{
    int ret;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    sntp_restore_clock();
#endif

    ret = at_net_init();
    if (ret < 0) {
        return ret;
    }

    net_init_save_link();

    ret = xTaskCreate(net_main_task, (char*)"net_main_task", AT_NET_TASK_STACK_SIZE, NULL, AT_NET_TASK_PRIORITY_LOW, NULL);
    if (ret != pdPASS) {
        AT_NET_PRINTF("ERROR: create net_main_task failed, ret = %d\r\n", ret);
        return -1;
    }

    return 0;
}

int at_net_stop(void)
{
    int ret = 0;
#ifdef AT_NET_WEBSERVER
    at_webserver_stop();
#endif

    LOCK_TCPIP_CORE();
    at_net_sntp_stop();
    at_net_sntp_notify_reset(0);
    UNLOCK_TCPIP_CORE();
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (sntp_checkpoint(true) != 0) {
        AT_NET_PRINTF("Failed to save SNTP time\r\n");
        ret = -1;
    }
#endif

#if defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE
    at_net_mdns_stop();
#endif
#if LWIP_IPV6
    if (wifi_sta_ipv6_enable(0) != 0) {
        ret = -1;
    }
#endif

    at_net_client_close_all();

    wake_socket_close();
    if (g_at_net_task_is_start) {
        g_at_net_task_is_start = 2;
        while(g_at_net_task_is_start != 0) {
            vTaskDelay(100);
            net_main_wakeup();
        }
    }
    at_net_deinit();
    return ret;
}

int at_net_recvbuf_size_set(int linkid, uint32_t size)
{
    int ret = 0;
    CHECK_NET_CLIENT_ID_VALID(linkid);
    if (size == 0 || size > INT_MAX - AT_NET_RECV_FRAME_OVERHEAD) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    net_lock();
    if (g_at_client_handle[linkid].valid) {
        ret = -AT_SUB_NOT_ALLOWED;
        goto done;
    }
    if (size > net_recv_frame_capacity) {
        uint8_t *frame = at_malloc((size_t)size + AT_NET_RECV_FRAME_OVERHEAD);
        if (!frame) {
            ret = -AT_SUB_NO_MEMORY;
            goto done;
        }
        if (net_recv_frame != net_recv_frame_default) {
            at_free(net_recv_frame);
        }
        net_recv_frame = frame;
        net_recv_frame_capacity = size;
    }
    g_at_client_handle[linkid].recvbuf_size = size;
done:
    net_unlock();
    xSemaphoreGive(net_report_mutex);
    return ret;
}

int at_net_recvbuf_size_get(int linkid)
{
    return g_at_client_handle[linkid].recvbuf_size;
}

int at_net_recvbuf_read_begin(int linkid, uint8_t **payload, uint32_t *capacity)
{
    CHECK_NET_CLIENT_ID_VALID(linkid);
    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    net_lock();
    at_net_client_handle *client = &g_at_client_handle[linkid];
    if (client->recv_mode != NET_RECV_MODE_PASSIVE || !client->valid || client->fd < 0 ||
        client->connecting || client->close_requested || client->recv_reading) {
        net_unlock();
        xSemaphoreGive(net_report_mutex);
        return -AT_SUB_NOT_ALLOWED;
    }
    client->recv_reading = 1;
    *payload = net_recv_frame + AT_NET_RECV_HEADROOM;
    *capacity = net_recv_frame_capacity;
    net_unlock();
    return 0;
}

void at_net_recvbuf_read_end(int linkid, int consumed)
{
    net_lock();
    g_at_client_handle[linkid].recv_reading = 0;
    if (consumed >= 0) {
        g_at_client_handle[linkid].ipd_notified = 0;
    }
    net_unlock();
    xSemaphoreGive(net_report_mutex);
    net_main_wakeup();
}

int at_net_recvdata(int linkid, ip_addr_t *remote_ipaddr, uint16_t *remote_port, uint8_t *buf,
                    uint32_t size, uint32_t capacity, int keep_datagram_integrity)
{
    at_net_client_handle *client = &g_at_client_handle[linkid];
    uint32_t limit = LWIP_MIN(size, capacity);
    int total = 0;
    int count;

    if (limit == 0) {
        return -AT_SUB_CMD_OP_ERROR;
    }
    if (remote_ipaddr) {
        *remote_ipaddr = client->remote_ip;
    }
    if (remote_port) {
        *remote_port = client->remote_port;
    }
    if (client->type == NET_CLIENT_UDP) {
        do {
            struct sockaddr_storage addr;
            socklen_t addr_len = sizeof(addr);
            int datagram = net_udp_peek(client->fd, NULL, NULL);
            if (datagram < 0) {
                break;
            }
            if ((keep_datagram_integrity || limit < size) && (uint32_t)datagram > limit - total) {
                break;
            }
            count = recvfrom(client->fd, buf + total, limit - total, MSG_DONTWAIT,
                             (struct sockaddr *)&addr, &addr_len);
            if (count < 0) {
                break;
            }
            ip_addr_t source;
            sockaddr_to_ipaddr((struct sockaddr *)&addr, &source);
            uint16_t port = ntohs(((struct sockaddr_in *)&addr)->sin_port);
            net_udp_remote_update(linkid, &source, port);
            if (total == 0) {
                if (remote_ipaddr) {
                    *remote_ipaddr = source;
                }
                if (remote_port) {
                    *remote_port = port;
                }
            }
            total += count;
            if (keep_datagram_integrity || count == 0) {
                poll_timeout_update(linkid);
                return total;
            }
        } while ((uint32_t)total < limit);
    } else if (client->type == NET_CLIENT_SSL) {
        while ((uint32_t)total < limit &&
               (at_net_ssl_pending(client->priv) > 0 || so_recvsize_get(client->fd) > 0 ||
                at_net_ssl_recv_wants_write(client->priv))) {
            count = mbedtls_ssl_recv(client->priv, (char *)buf + total, limit - total);
            if (count > 0) {
                total += count;
            } else {
                if (count != -EAGAIN) {
                    net_socket_close(linkid);
                }
                break;
            }
        }
    } else {
        if (keep_datagram_integrity) {
            net_lock();
            count = net_tcp_peek(client->fd);
            net_unlock();
            if (count <= 0 || (uint32_t)count > limit) {
                return -AT_SUB_CMD_OP_ERROR;
            }
            limit = count;
        }
        count = recv(client->fd, buf, limit, MSG_DONTWAIT);
        if (count > 0) {
            total = count;
        } else if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            net_socket_close(linkid);
        }
    }
    if (total > 0) {
        poll_timeout_update(linkid);
        return total;
    }
    return -AT_SUB_CMD_OP_ERROR;
}

int at_net_recvbuf_read(int linkid, ip_addr_t *remote_ipaddr, uint16_t *remote_port, uint8_t *buf, uint32_t size)
{
    return at_net_recvdata(linkid, remote_ipaddr, remote_port, buf, size, size, 0);
}

int at_net_recvtype_get(int linkid)
{
    CHECK_NET_CLIENT_ID_VALID(linkid);
    return g_at_client_handle[linkid].recv_mode;
}

int at_net_event_enable(int enable)
{
    net_lock();
    at_net_config->wips_enable = enable;
    net_unlock();
    net_main_wakeup();
    return 0;
}

int at_net_recvtype_set(int linkid, int mode, int report_mode)
{
    if (linkid < 0 || linkid > AT_NET_CLIENT_HANDLE_MAX || mode < 0 || mode > 1 ||
        report_mode < 0 || report_mode > 1 || at_get_work_mode() != AT_WORK_MODE_CMD) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    if (at_net_config->cip_mode == NET_MODE_TRANS && mode == NET_RECV_MODE_PASSIVE &&
        (linkid == 0 || linkid == AT_NET_CLIENT_HANDLE_MAX)) {
        return -AT_SUB_NOT_ALLOWED;
    }
    xSemaphoreTake(net_report_mutex, portMAX_DELAY);
    net_lock();
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (id == linkid || linkid == AT_NET_CLIENT_HANDLE_MAX) {
            g_at_client_handle[id].recv_mode = mode;
            g_at_client_handle[id].recv_report_mode = report_mode;
            g_at_client_handle[id].ipd_notified = 0;
        }
    }
    net_unlock();
    xSemaphoreGive(net_report_mutex);
    net_main_wakeup();
    return 0;
}

int at_net_ssl_client_conf_set(int linkid, int auth_mode, int pki_number, int ca_number)
{
    net_ssl_client_conf_t next[AT_NET_CLIENT_HANDLE_MAX];
    char key[AT_KV_NAME_MAX + 1];

    if (linkid < 0 || linkid > AT_NET_CLIENT_HANDLE_MAX) {
        return -AT_SUB_HANDLE_INVALID;
    }
    if (auth_mode < 0 || auth_mode > 3 || pki_number < 0 || ca_number < 0 ||
        snprintf(key, sizeof(key), "client_cert.%d", pki_number) >= sizeof(key) ||
        snprintf(key, sizeof(key), "client_ca.%d", ca_number) >= sizeof(key)) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    net_lock();
    memcpy(next, at_net_config->sslconf, sizeof(next));
    net_unlock();
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (id == linkid || linkid == AT_NET_CLIENT_HANDLE_MAX) {
            next[id].auth_mode = auth_mode;
            next[id].pki_number = pki_number;
            next[id].ca_number = ca_number;
        }
    }
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (at_config_write(AT_CONFIG_KEY_NET_SSLCONF, next, sizeof(next)) != 1) {
        return -AT_SUB_CMD_EXEC_FAIL;
    }
#endif
    net_lock();
    memcpy(at_net_config->sslconf, next, sizeof(next));
    net_unlock();
    return 0;
}
int at_net_ssl_server_path_set(int linkid, const char *ca, const char *cert, const char *key)
{
    if (linkid != 0) {
        return -1;
    }
    if (ca) {
        strlcpy(g_at_server_handle[linkid].ca_path, ca, sizeof(g_at_server_handle[linkid].ca_path));
    } else {
        g_at_server_handle[linkid].ca_path[0] = '\0';
    }

    if (cert) {
        strlcpy(g_at_server_handle[linkid].cert_path, cert, sizeof(g_at_server_handle[linkid].cert_path));
    } else {
        g_at_server_handle[linkid].cert_path[0] = '\0';
    }

    if (key) {
        strlcpy(g_at_server_handle[linkid].priv_key_path, key, sizeof(g_at_server_handle[linkid].priv_key_path));
    } else {
        g_at_server_handle[linkid].priv_key_path[0] = '\0';
    }
    return 0;
}

int at_net_ssl_client_conf_get(int linkid, int *auth_mode, int *pki_number, int *ca_number)
{
    CHECK_NET_CLIENT_ID_VALID(linkid);

    net_lock();
    *auth_mode = at_net_config->sslconf[linkid].auth_mode;
    *pki_number = at_net_config->sslconf[linkid].pki_number;
    *ca_number = at_net_config->sslconf[linkid].ca_number;
    net_unlock();
    return 0;
}
int at_net_ssl_server_path_get(int linkid, const char **ca, const char **cert, const char **key)
{
    if (linkid != 0) {
        return -1;
    }
    *ca = g_at_server_handle[linkid].ca_path;
    *cert = g_at_server_handle[linkid].cert_path;
    *key = g_at_server_handle[linkid].priv_key_path;
    return 0;
}

int at_net_ssl_sni_set(int linkid, const char *sni)
{
    char *next_hostname = NULL;

    CHECK_NET_CLIENT_ID_VALID(linkid);

    if (sni && sni[0] != '\0') {
        next_hostname = strdup(sni);
        if (!next_hostname) {
            return -1;
        }
    }

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (at->store) {
        int saved;

        if (next_hostname) {
            saved = at_config_write_with_id(AT_CONFIG_KEY_NET_SNI, linkid,
                                             next_hostname, strlen(next_hostname));
        } else {
            saved = at_config_delete_with_id(AT_CONFIG_KEY_NET_SNI, linkid);
        }

        if (saved != 1) {
            if (next_hostname) {
                at_free(next_hostname);
            }
            return -1;
        }
    }
#endif

    /* Replace the old RAM value only after all required operations succeed. */
    if (g_at_client_handle[linkid].ssl_hostname) {
        at_free(g_at_client_handle[linkid].ssl_hostname);
    }
    g_at_client_handle[linkid].ssl_hostname = next_hostname;

    return 0;
}

char *at_net_ssl_sni_get(int linkid)
{
    return g_at_client_handle[linkid].ssl_hostname;
}

int at_net_ssl_cn_set(int linkid, const char *common_name)
{
    if (!at_net_client_id_is_valid(linkid) &&
        linkid != AT_NET_CLIENT_HANDLE_MAX) {
        return -AT_SUB_HANDLE_INVALID;
    }

    if (!common_name ||
        strlen(common_name) >= sizeof(g_at_client_handle[0].ssl_common_name)) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }

    int first, end;

    if (linkid == AT_NET_CLIENT_HANDLE_MAX) {
        first = 0;
        end = AT_NET_CLIENT_HANDLE_MAX;
    } else {
        first = linkid;
        end = linkid + 1;
    }

    net_lock();
    for (int id = first; id < end; id++) {
        strlcpy(g_at_client_handle[id].ssl_common_name,
                common_name,
                sizeof(g_at_client_handle[id].ssl_common_name));
    }
    net_unlock();

    return 0;
}

int at_net_ssl_cn_get(int linkid, char *common_name, int max)
{
    if (!at_net_client_id_is_valid(linkid)) {
        return -AT_SUB_HANDLE_INVALID;
    }
    if (!common_name || max <= 0) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }

    net_lock();
    strlcpy(common_name, g_at_client_handle[linkid].ssl_common_name, max);
    net_unlock();

    return 0;
}

int at_net_ssl_alpn_set(int linkid, int alpn_num, const char *alpn)
{
    if (linkid == AT_NET_CLIENT_HANDLE_MAX) {
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            if (at_net_ssl_alpn_set(id, alpn_num, alpn) != 0) {
                return -1;
            }
        }
        return 0;
    }
    net_lock();

    if (alpn == NULL) {
        at_free(g_at_client_handle[linkid].ssl_alpn[alpn_num]);
        g_at_client_handle[linkid].ssl_alpn[alpn_num] = NULL;
    } else {
        if (g_at_client_handle[linkid].ssl_alpn[alpn_num]) {
            at_free(g_at_client_handle[linkid].ssl_alpn[alpn_num]);
        }
        g_at_client_handle[linkid].ssl_alpn[alpn_num] = strdup(alpn);
        if (g_at_client_handle[linkid].ssl_alpn[alpn_num] == NULL) {
            net_unlock();
            return -1;
        }
    }

    g_at_client_handle[linkid].ssl_alpn_num = 0;
    for (int i = 0; i < 6; i++) {
        if (g_at_client_handle[linkid].ssl_alpn[i]) {
            g_at_client_handle[linkid].ssl_alpn_num++;
        }
    }
    net_unlock();
    return 0;
}

char **at_net_ssl_alpn_get(int linkid, int *alpn_num)
{
    if (alpn_num) {
        *alpn_num = g_at_client_handle[linkid].ssl_alpn_num;
    }
    return g_at_client_handle[linkid].ssl_alpn;
}

int at_net_ssl_cipher_set(int linkid, const int *ciphersuites, int count)
{
    int first, end;
    int *next[AT_NET_CLIENT_HANDLE_MAX] = {0};

    if (!at_net_client_id_is_valid(linkid) &&
        linkid != AT_NET_CLIENT_HANDLE_MAX) {
        return -AT_SUB_HANDLE_INVALID;
    }
    if (count < 0 || count >= AT_CMD_MAX_PARA ||
        (count > 0 && !ciphersuites)) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }

    if (linkid == AT_NET_CLIENT_HANDLE_MAX) {
        first = 0;
        end = AT_NET_CLIENT_HANDLE_MAX;
    } else {
        first = linkid;
        end = linkid + 1;
    }

    for (int id = first; id < end; id++) {
        if (count > 0) {
            next[id] = at_malloc((count + 1) * sizeof(int));
            if (!next[id]) {
                for (int i = first; i < end; i++) {
                    at_free(next[i]);
                }
                return -AT_SUB_NO_MEMORY;
            }

            memcpy(next[id], ciphersuites, count * sizeof(int));
            next[id][count] = 0;
        }
    }

    net_lock();
    for (int id = first; id < end; id++) {
        at_free(g_at_client_handle[id].ssl_ciphersuites);
        g_at_client_handle[id].ssl_ciphersuites = next[id];
    }
    net_unlock();

    return 0;
}

int at_net_ssl_cipher_copy(int linkid, int **ciphersuites)
{
    if (!at_net_client_id_is_valid(linkid)) {
        return -AT_SUB_HANDLE_INVALID;
    }

    *ciphersuites = NULL;

    net_lock();
    const int *configured = g_at_client_handle[linkid].ssl_ciphersuites;

    if (configured) {
        int count = 0;

        while (configured[count] != 0) {
            count++;
        }

        *ciphersuites = at_malloc((count + 1) * sizeof(int));
        if (!*ciphersuites) {
            net_unlock();
            return -AT_SUB_NO_MEMORY;
        }

        memcpy(*ciphersuites, configured, (count + 1) * sizeof(int));
    }
    net_unlock();

    return 0;
}

int at_net_ssl_psk_set(int linkid, char *psk, int psk_len, char *pskhint, int pskhint_len)
{
    if (linkid == AT_NET_CLIENT_HANDLE_MAX) {
        for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
            at_net_ssl_psk_set(id, psk, psk_len, pskhint, pskhint_len);
        }
        return 0;
    }

    memcpy(g_at_client_handle[linkid].ssl_psk, psk, psk_len);
    g_at_client_handle[linkid].ssl_psk[psk_len] = '\0';
    g_at_client_handle[linkid].ssl_psklen = psk_len;

    strlcpy(g_at_client_handle[linkid].ssl_pskhint, pskhint, sizeof(g_at_client_handle[linkid].ssl_pskhint));
    g_at_client_handle[linkid].ssl_pskhint_len = pskhint_len;
    return 0;
}

int at_net_ssl_psk_get(int linkid, char **psk, int *psk_len, char **pskhint, int *pskhint_len)
{
    if (psk) {
        *psk = g_at_client_handle[linkid].ssl_psk;
    }
    if (psk_len) {
        *psk_len = g_at_client_handle[linkid].ssl_psklen;
    }

    if (pskhint) {
        *pskhint = g_at_client_handle[linkid].ssl_pskhint;
    }
    if (pskhint_len) {
        *pskhint_len = g_at_client_handle[linkid].ssl_pskhint_len;
    }
    return 0;
}

int at_net_ssl_server_psk_set(int linkid, char *psk, int psk_len, char *pskhint, int pskhint_len)
{
    strlcpy(g_at_server_handle[linkid].ssl_psk, psk, sizeof(g_at_server_handle[linkid].ssl_psk));
    g_at_server_handle[linkid].ssl_psklen = psk_len;

    strlcpy(g_at_server_handle[linkid].ssl_pskhint, pskhint, sizeof(g_at_server_handle[linkid].ssl_pskhint));
    g_at_server_handle[linkid].ssl_pskhint_len = pskhint_len;
    return 0;
}

int at_net_ssl_server_psk_get(int linkid, char **psk, int *psk_len, char **pskhint, int *pskhint_len)
{
    if (linkid < 0 || linkid >= AT_NET_SERVER_HANDLE_MAX) {
        return -1;
    }

    if (psk) {
        *psk = g_at_server_handle[linkid].ssl_psk;
    }

    if (psk_len) {
        *psk_len = g_at_server_handle[linkid].ssl_psklen;
    }

    if (pskhint) {
        *pskhint = g_at_server_handle[linkid].ssl_pskhint;
    }

    if (pskhint_len) {
        *pskhint_len = g_at_server_handle[linkid].ssl_pskhint_len;
    }

    return 0;
}

int at_string_host_to_ip(char *host, ip_addr_t *ip)
{
    struct hostent *hostinfo = gethostbyname(host);
    if (hostinfo) {
        *ip = *(ip_addr_t *)hostinfo->h_addr;

        #if defined(CFG_IPV6) && CFG_IPV6
        if (IP_IS_V6(ip) && ip_addr_islinklocal(ip)) {
            printf("linkloacl address:%s\r\n", host);
            //TODO: By default, this is associated with the STA netif.
            //Note: This modification will no longer be applicable when IPv6 is supported in AP mode.
            ip6_addr_assign_zone(ip_2_ip6(ip), IP6_UNICAST, netif_find("wl1"));
        }
        #endif
        return 0;
    }

    return -1;
}

#ifdef CONFIG_ATMODULE_UART
extern void __real_dns_setserver(u8_t numdns, const ip_addr_t *dnsserver);

/* Keep manual DNS effective for DHCP renewals as well as initial address acquisition. */
void __wrap_dns_setserver(u8_t numdns, const ip_addr_t *dnsserver)
{
    if (at_net_config && at_net_config->dns.dns_isset == 1 && numdns < DNS_MAX_SERVERS) {
        dnsserver = &at_net_config->dns.dns[numdns];
    }
    __real_dns_setserver(numdns, dnsserver);
}
#endif

int at_net_dns_load(void)
{
    ip_addr_t defaults[DNS_MAX_SERVERS];

    ipaddr_aton(AT_CONFIG_DEFAULT_DNS1, &defaults[0]);
    ipaddr_aton(AT_CONFIG_DEFAULT_DNS2, &defaults[1]);
    ipaddr_aton(AT_CONFIG_DEFAULT_DNS3, &defaults[2]);

    if (at_net_config->dns.dns_isset == 1) {
        for (int i = 0; i < DNS_MAX_SERVERS; i++) {
            if (ip_addr_isany_val(at_net_config->dns.dns[i])) {
                at_net_config->dns.dns[i] = defaults[i];
            }
            dns_setserver(i, &at_net_config->dns.dns[i]);
        }
        return 0;
    }

    for (int i = 0; i < DNS_MAX_SERVERS; i++) {
        const ip_addr_t *current = dns_getserver(i);

        if (ip_addr_isany_val(*current)) {
            at_net_config->dns.dns[i] = defaults[i];
        } else {
            at_net_config->dns.dns[i] = *current;
        }
        dns_setserver(i, &at_net_config->dns.dns[i]);
    }

    return 0;
}

int at_lwip_heap_free_size(void)
{
    int lwip_heap = 0;
#if MEM_STATS
    extern struct stats_ lwip_stats;
    lwip_heap = lwip_stats.mem.avail - lwip_stats.mem.used;
#endif
    return lwip_heap;
}

int at_net_poll_start(int interval_ms)
{
    int ret;

    if (interval_ms < 0 || net_timer == NULL) {
        return -1;
    }

    if (interval_ms > 0) {
        ret = xTimerChangePeriod(net_timer, pdMS_TO_TICKS(1000), portMAX_DELAY);
    } else {
        ret = xTimerStop(net_timer, portMAX_DELAY);
    }
    if (ret != pdPASS) {
        return -1;
    }

    net_lock();
    g_at_server_handle[0].recv_timeout = interval_ms / 1000;
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (g_at_client_handle[id].valid && g_at_client_handle[id].socket_accept &&
            g_at_client_handle[id].type != NET_CLIENT_UDP) {
            g_at_client_handle[id].recv_timeout = interval_ms / 1000;
        }
    }
    net_unlock();
    net_main_wakeup();
    return 0;
}

int at_net_ssl_enc_storage_init(void)
{
    at_dir_t dir = at_fs_opendir("/");
    if (!dir) {
        return 0;
    }

    struct at_direct entry;
    while (at_fs_readdir(dir, &entry) == 0) {
        int name_len = strlen(entry.d_name);

        if ((name_len > 4 && strcmp(entry.d_name + name_len - 4, ".key") == 0) ||
            (name_len > 4 && strcmp(entry.d_name + name_len - 4, ".pem") == 0) ||
            strstr(entry.d_name, "_private.") != NULL) {
            if (at_net_ssl_save_file_encrypt(entry.d_name) != 0) {
                AT_NET_PRINTF("ssl key encrypt failed: %s\r\n", entry.d_name);
            }
        }
    }
    at_fs_closedir(dir);
    return 0;
}

int at_net_ssl_save_file_encrypt(const char *path)
{
    char *file_data = NULL;
    uint8_t *output_buf = NULL;
    int file_len = 0;
    uint32_t cipher_len = 0;
    int ret = -1;
    at_net_ssl_file_header_t header = {0};

    if (at_load_file(path, &file_data, &file_len) != 0) {
        goto exit;
    }

    if (memcmp(file_data, AT_NET_SSL_FILE_TAG, AT_NET_SSL_FILE_TAG_LEN) == 0) {
        ret = 0;
        goto exit;
    }

    if (mbedtls_ssl_verify_credential(file_data, file_len) != 0) {
        goto exit;
    }

    memcpy(header.tag, AT_NET_SSL_FILE_TAG, AT_NET_SSL_FILE_TAG_LEN);
    at_utils_crypto_get_random_iv(header.iv);
    memset(header.reserved, 0, AT_NET_SSL_FILE_RSV_LEN);

    output_buf = at_malloc(AT_NET_SSL_FILE_HEADER_LEN + ((file_len / AT_UTILS_CRYPTO_AES_BLOCK_SIZE) + 1) * AT_UTILS_CRYPTO_AES_BLOCK_SIZE);
    if (!output_buf) {
        goto exit;
    }

    if (at_utils_crypto_aes_cbc_encrypt_pad((uint8_t *)file_data, file_len,
                                            output_buf + AT_NET_SSL_FILE_HEADER_LEN,
                                            &cipher_len, header.iv) != 0) {
        goto exit;
    }

    memcpy(output_buf, &header, AT_NET_SSL_FILE_HEADER_LEN);

    int fd = at_fs_open(path, O_CREAT | O_WRONLY | O_TRUNC);
    if (fd < 0) {
        goto exit;
    }
    at_fs_write(fd, output_buf, AT_NET_SSL_FILE_HEADER_LEN + cipher_len);
    at_fs_close(fd);
    ret = 0;

exit:
    at_free(file_data);
    at_free(output_buf);
    return ret;
}

int at_net_ssl_load_file_decrypt(const char *path, char **buf, int *len)
{
    char *file_data = NULL;
    int file_len = 0;

    if (at_load_file(path, &file_data, &file_len) != 0) {
        *buf = NULL;
        *len = 0;
        return -1;
    }

    if (file_len < AT_NET_SSL_FILE_HEADER_LEN ||
        memcmp(file_data, AT_NET_SSL_FILE_TAG, AT_NET_SSL_FILE_TAG_LEN) != 0) {
        *buf = file_data;
        *len = file_len;
        return 0;
    }

    uint8_t *cipher_data = (uint8_t *)file_data + AT_NET_SSL_FILE_HEADER_LEN;
    int cipher_len = file_len - AT_NET_SSL_FILE_HEADER_LEN;
    uint32_t plain_len = 0;

    if (at_utils_crypto_aes_cbc_decrypt_unpad(cipher_data, cipher_len,
                                             cipher_data, &plain_len,
                                             ((at_net_ssl_file_header_t *)file_data)->iv) != 0) {
        at_free(file_data);
        *buf = NULL;
        *len = 0;
        return -1;
    }

    memmove(file_data, cipher_data, plain_len);
    file_data[plain_len] = '\0';

    *buf = file_data;
    *len = plain_len;
    return 0;
}

int at_net_ssl_verify_credential_file(const char *path)
{
    char *data = NULL;
    int len = 0;
    int ret = -1;

    at_load_file(path, &data, &len);

    ret = mbedtls_ssl_verify_credential(data, len);
    at_free(data);
    return ret;
}

int at_net_ssl_verify_cert_key_pair(const char *cert_path, const char *key_path)
{
    char *cert_buf = NULL;
    char *key_buf = NULL;
    int cert_len = 0;
    int key_len = 0;
    int ret = -1;

    at_load_file(cert_path, &cert_buf, &cert_len);
    at_net_ssl_load_file_decrypt(key_path, &key_buf, &key_len);

    ret = mbedtls_ssl_verify_cert_key_match(cert_buf, cert_len, key_buf, key_len);

    at_free(cert_buf);
    at_free(key_buf);
    return ret;
}

int at_net_connpersist_get(int linkid)
{
    int persist;

    if (!at_net_client_id_is_valid(linkid)) {
        return -AT_SUB_HANDLE_INVALID;
    }
    if (!g_at_client_handle || !net_mutex) {
        return -AT_SUB_NOT_INIT;
    }

    net_lock();
    persist = g_at_client_handle[linkid].conn_persist;
    net_unlock();

    return persist;
}

int at_net_connpersist_set(int linkid, int persist)
{
    if (!at_net_client_id_is_valid(linkid)) {
        return -AT_SUB_HANDLE_INVALID;
    }
    if (persist != 0 && persist != 1) {
        return -AT_SUB_PARA_VALUE_INVALID;
    }
    if (!g_at_client_handle || !net_mutex) {
        return -AT_SUB_NOT_INIT;
    }

    net_lock();
    g_at_client_handle[linkid].conn_persist = persist;
    net_unlock();

    return 0;
}
