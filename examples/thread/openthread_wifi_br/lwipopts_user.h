/*
 *    All rights reserved.
 *
 *    Licensed under the Apache License, Version 2.0 (the "License");
 *    you may not use this file except in compliance with the License.
 *    You may obtain a copy of the License at
 *
 *        http://www.apache.org/licenses/LICENSE-2.0
 *
 *    Unless required by applicable law or agreed to in writing, software
 *    distributed under the License is distributed on an "AS IS" BASIS,
 *    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *    See the License for the specific language governing permissions and
 *    limitations under the License.
 */

#ifndef LWIP_HDR_LWIPOPTS_H__
#define LWIP_HDR_LWIPOPTS_H__

#ifdef __cplusplus
extern "C" {
#endif
/* ===========================================================================
 * Platform integration
 * =========================================================================== */
/* --- Backend includes and declarations ----------------------------------- */
#if defined(CONFIG_FHOST)
#undef MACSW_MAC_HE
#include "macsw.h"
#include "arch/sys_arch.h"
#endif /* CONFIG_FHOST */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(CONFIG_FHOST)
extern uint16_t wifi_lwip_ip_chksum(const void *dataptr, int len);
extern const int fhost_tcpip_priority;
extern sys_mutex_t lock_tcpip_core;
extern int sys_is_inside_interrupt(void);
extern int sys_mutex_is_locked(sys_mutex_t *mutex);
extern int sys_current_is_tcpip(void);
#endif /* CONFIG_FHOST */
extern int * __errno(void);

/* ===========================================================================
 * lwIP core and memory
 * =========================================================================== */
/* --- Diagnostics ---------------------------------------------------------- */
#if defined(CONFIG_FHOST)
#define LWIP_DEBUG                    1
#define LWIP_STATS_DISPLAY            1  /* fhost shell calls stats_display() */
#else /* WL80211 */
#define LWIP_DEBUG                    0
#define LWIP_STATS_DISPLAY            0
#endif /* CONFIG_FHOST */
#define DHCP_DEBUG                    LWIP_DBG_OFF
#define DHCP6_DEBUG                   LWIP_DBG_OFF
#define ETHARP_DEBUG                  LWIP_DBG_OFF
#define ICMP_DEBUG                    LWIP_DBG_OFF
#define IP6_DEBUG                     LWIP_DBG_OFF
#define IP_DEBUG                      LWIP_DBG_OFF
#define NETIF_DEBUG                   LWIP_DBG_OFF
#define SOCKETS_DEBUG                 LWIP_DBG_OFF
#define TCP_DEBUG                     LWIP_DBG_OFF
#define TCP_INPUT_DEBUG               LWIP_DBG_OFF

/* --- Threading and mailboxes ---------------------------------------------- */
#if defined(CONFIG_FHOST)
#define LWIP_TCPIP_CORE_LOCKING       1
#define LWIP_TCPIP_CORE_LOCKING_INPUT 1
#define TCPIP_THREAD_PRIO             fhost_tcpip_priority

#if defined(CONFIG_HIGH_PERFORMANCE) && (CONFIG_HIGH_PERFORMANCE == 1)
#define LWIP_ASSERT_CORE_LOCKED()
#define LWIP_NOASSERT
#else
#if LWIP_TCPIP_CORE_LOCKING
#define LWIP_ASSERT_CORE_LOCKED()       do { if(lock_tcpip_core) { LWIP_ASSERT("api must call with lwip core lock", !sys_is_inside_interrupt() && sys_mutex_is_locked(&lock_tcpip_core)); } } while(0)
#else
#define LWIP_ASSERT_CORE_LOCKED()       do { LWIP_ASSERT("api must call inside lwip task", !sys_is_inside_interrupt() && sys_current_is_tcpip()); } while(0)
#endif
#endif
#else /* WL80211 */
#define LWIP_TCPIP_CORE_LOCKING_INPUT 0
#define TCPIP_THREAD_PRIO             28
#endif /* CONFIG_FHOST */

#define DEFAULT_ACCEPTMBOX_SIZE       32
#define DEFAULT_RAW_RECVMBOX_SIZE     32
#define DEFAULT_TCP_RECVMBOX_SIZE     64
#define DEFAULT_THREAD_PRIO           1
#define DEFAULT_THREAD_STACKSIZE      1024
#define DEFAULT_UDP_RECVMBOX_SIZE     64
#define TCPIP_MBOX_SIZE               64
#define TCPIP_THREAD_STACKSIZE        1024

/* --- Checksum ------------------------------------------------------------- */
#if defined(CONFIG_FHOST)
#define LWIP_CHKSUM                   wifi_lwip_ip_chksum
#endif /* CONFIG_FHOST */
#define LWIP_CHKSUM_ALGORITHM         3

/* --- PBUF configuration --------------------------------------------------- */
#if defined(CONFIG_FHOST)
#define PBUF_LINK_ENCAPSULATION_HLEN  388
#else /* WL80211 */
#define PBUF_LINK_ENCAPSULATION_HLEN  360
#endif /* CONFIG_FHOST */
#define PBUF_POOL_SIZE                0
#define LWIP_SUPPORT_CUSTOM_PBUF      1

/* --- MEMP pool capacities ------------------------------------------------ */
#if defined(CONFIG_FHOST)
#define MEMP_NUM_NETCONN              16
#define MEMP_NUM_UDP_PCB              16
#else /* WL80211 */
#define MEMP_NUM_NETCONN              8
#define MEMP_NUM_TCP_PCB              8
#define MEMP_NUM_TCPIP_MSG_API        16
#define MEMP_NUM_TCPIP_MSG_INPKT      16
#define MEMP_NUM_UDP_PCB              8
#endif /* CONFIG_FHOST */
#define MEMP_NUM_NETBUF               32
#define MEMP_NUM_REASSDATA            LWIP_MIN(IP_REASS_MAX_PBUFS, 5)
/* Keep the pool large enough for the OTBR route timers below. */
#define MEMP_NUM_SYS_TIMEOUT          (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 8 + 3 + OTBR_MAX_RIO_ROUTE)

/* These pools are sized from the TCP settings in the next section. */
#if defined(CONFIG_FHOST)
#define MEMP_NUM_TCP_SEG              ((4 * TCP_SND_BUF) / TCP_MSS)
#if defined(CONFIG_HIGH_PERFORMANCE) && (CONFIG_HIGH_PERFORMANCE == 1)
#define MEMP_NUM_PBUF                 178
#else
#define MEMP_NUM_PBUF                 (TCP_SND_BUF / TCP_MSS)
#endif
#else /* WL80211 */
#define MEMP_NUM_TCP_SEG              ((4 * TCP_SND_BUF + TCP_MSS - 1) / TCP_MSS)
#define MEMP_NUM_PBUF                 48
#endif /* CONFIG_FHOST */

/* --- Backend queue sizing and IP reassembly ------------------------------- */
#if defined(CONFIG_FHOST)
#if CFG_TXDESC0 > CFG_TXDESC1
#define MAC_TXQ_DEPTH_0_1             CFG_TXDESC0
#else
#define MAC_TXQ_DEPTH_0_1             CFG_TXDESC1
#endif
#if CFG_TXDESC2 > CFG_TXDESC3
#define MAC_TXQ_DEPTH_2_3             CFG_TXDESC2
#else
#define MAC_TXQ_DEPTH_2_3             CFG_TXDESC3
#endif
#if MAC_TXQ_DEPTH_0_1 > MAC_TXQ_DEPTH_2_3
#define MAC_TXQ_DEPTH                 MAC_TXQ_DEPTH_0_1
#else
#define MAC_TXQ_DEPTH                 MAC_TXQ_DEPTH_2_3
#endif
#if MACSW_AMPDU_RX
#define MAC_RXQ_DEPTH                 CFG_REORD_BUF
/* Match fhost_config_buffer.c: reserve two buffers outside the reorder pool. */
#ifdef FHOST_RX_BUF_CNT
#define IP_REASS_MAX_PBUFS            (FHOST_RX_BUF_CNT - 2)
#elif defined(CFG_BARX) && !defined(CFG_ADHOC_ENABLE)
#define IP_REASS_MAX_PBUFS            (CFG_BARX * MAC_RXQ_DEPTH)
#else
#define IP_REASS_MAX_PBUFS            MAC_RXQ_DEPTH
#endif
#else
#define MAC_RXQ_DEPTH                 4
#define IP_REASS_MAX_PBUFS            (MAC_RXQ_DEPTH - 2)
#endif
#else /* WL80211 */
#define IP_REASS_MAX_PBUFS            4
#endif /* CONFIG_FHOST */

/* --- TCP sizing ----------------------------------------------------------- */
#if defined(CONFIG_FHOST)
#define TCP_MSS                       1460
#if defined(CONFIG_HIGH_PERFORMANCE) && (CONFIG_HIGH_PERFORMANCE == 1) && (!CFG_LINK_ALL_IN_FLASH)
#define TCP_WND                       (128 * TCP_MSS)
#else
#define TCP_WND                       (MAC_RXQ_DEPTH * TCP_MSS)
#endif

#if MACSW_BEACONING
#define TCP_SND_BUF                   (4 * MAC_TXQ_DEPTH * TCP_MSS)
#else
#define TCP_SND_BUF                   (2 * MAC_TXQ_DEPTH * TCP_MSS)
#endif

#ifdef BL_TCP_OPTIMIZE
#define TCP_MAXRTX                    48
#endif

#if defined(CONFIG_HIGH_PERFORMANCE) && (CONFIG_HIGH_PERFORMANCE == 1)
#define TCP_OOSEQ_MAX_BYTES           ((MAC_RXQ_DEPTH) * TCP_MSS)
#endif
#else /* WL80211 */
#define TCP_MSS                       (1500 - 40)
#define TCP_WND                       (((32 * 1024 + TCP_MSS) / TCP_MSS) * TCP_MSS)
#define TCP_SND_BUF                   (((16 * 1024 + TCP_MSS) / TCP_MSS) * TCP_MSS)
#define TCP_OVERSIZE                  128
#endif /* CONFIG_FHOST */

#define LWIP_TCP_KEEPALIVE            1
#define LWIP_WND_SCALE                1
#define TCP_QUEUE_OOSEQ               1
#define TCP_RCV_SCALE                 2
#define TCP_SNDLOWAT                  LWIP_MIN(LWIP_MAX((TCP_SND_BUF / 4), (2 * TCP_MSS) + 1), TCP_SND_BUF - 1)

/* --- Heap and allocator --------------------------------------------------- */
#define MEM_ALIGNMENT                 4
#if defined(CONFIG_FHOST)
#define MEM_MIN_TCP                   (2048 + MEMP_NUM_PBUF * (100 + PBUF_LINK_ENCAPSULATION_HLEN + 1514))
#if MACSW_TG
#define MEM_MIN_TG                    16384
#else
#define MEM_MIN_TG                    0
#endif
#if MEM_MIN_TCP > MEM_MIN_TG
#define MEM_MIN                       MEM_MIN_TCP
#else
#define MEM_MIN                       MEM_MIN_TG
#endif
#if defined(CFG_SDIOWIFI)
#undef MEM_MIN
#ifdef CONFIG_LPAPP
#define MEM_MIN                       (14 * 1024)
#else
#define MEM_MIN                       (48 * 1024)
#endif
#endif

#if defined(CONFIG_HIGH_PERFORMANCE) && (CONFIG_HIGH_PERFORMANCE == 1)
#undef MEM_MIN
#define MEM_MIN (78 * 1024)
#else
// heap size upper limit
#if MEM_MIN > (64 * 1024)
#undef MEM_MIN
#define MEM_MIN (64 * 1024)
#endif
#endif

#ifdef LWIP_HEAP_SIZE
#define MEM_SIZE LWIP_HEAP_SIZE
#else
#if MEM_MIN > 8192
#define MEM_SIZE                      MEM_MIN
#else
#define MEM_SIZE                      8192
#endif
#endif
#else /* WL80211 */
/* lwIP heap and MEMP objects live in the WiFi-dedicated WRAM heap. */
#define MEMP_MEM_MALLOC               1
#define MEM_LIBC_MALLOC               1

#if MEM_LIBC_MALLOC
#ifndef mem_clib_free
void wl80211_platform_free_wram(void * ptr);
#define mem_clib_free(ptr) wl80211_platform_free_wram(ptr)
#endif
#ifndef mem_clib_malloc
void * wl80211_platform_malloc_wram(size_t size);
#define mem_clib_malloc(size) wl80211_platform_malloc_wram(size)
#endif
#ifndef mem_clib_calloc
void * wl80211_platform_malloc_wram(size_t size);
static inline void * _lwip_calloc(size_t count, size_t size)
{
    void * ptr = wl80211_platform_malloc_wram(count * size);
    if (ptr != NULL)
    {
        memset(ptr, 0, count * size);
    }
    return ptr;
}
#define mem_clib_calloc(count, size) _lwip_calloc(count, size)
#endif
#define LWIP_DECLARE_MEMORY_ALIGNED(variable_name, size) u8_t variable_name[LWIP_MEM_ALIGN_BUFFER(size)]
#endif
#endif /* CONFIG_FHOST */

/* ===========================================================================
 * Network interfaces
 * =========================================================================== */
/* --- Netif, ARP, hooks, and transmit path --------------------------------- */
#define LWIP_NETIF_API                1
#define LWIP_NETIF_EXT_STATUS_CALLBACK 1
#define LWIP_NETIF_STATUS_CALLBACK    1
#define LWIP_NETIF_HOSTNAME           1
#define LWIP_NETIF_LOOPBACK           1
#define LWIP_HAVE_LOOPIF              1
#define ETHARP_SUPPORT_STATIC_ENTRIES 1

#if defined(CONFIG_FHOST)
#define LWIP_HOOK_INCLUDE             "lwiphooks.h"
#ifdef  HIGH_PERFORMANCE_PBUF
#define LWIP_NETIF_TX_SINGLE_PBUF     0
#else
#define LWIP_NETIF_TX_SINGLE_PBUF     1
#endif
#else /* WL80211 */
#define LWIP_TCPIP_FORCE_TX_COPY      1
#endif /* CONFIG_FHOST */
#define LWIP_HOOK_FILENAME            "otbr_lwip_hooks.h"

/* ===========================================================================
 * IP protocols
 * =========================================================================== */
/* --- IPv4 and NAPT -------------------------------------------------------- */
#define BL_IP_FORWARD                 0
#define IP_FORWARD                    1
#define IP_NAPT                       1
#if IP_NAPT
#ifndef IP_NAPT_MAX
#define IP_NAPT_MAX                   512
#endif
#ifdef CFG_IP_NAPT_TIMEOUT_MS_TCP
#define IP_NAPT_TIMEOUT_MS_TCP        CFG_IP_NAPT_TIMEOUT_MS_TCP
#endif
#ifdef CFG_IP_NAPT_TIMEOUT_MS_TCP_DISCON
#define IP_NAPT_TIMEOUT_MS_TCP_DISCON CFG_IP_NAPT_TIMEOUT_MS_TCP_DISCON
#endif
#ifdef CFG_IP_NAPT_TIMEOUT_MS_UDP
#define IP_NAPT_TIMEOUT_MS_UDP        CFG_IP_NAPT_TIMEOUT_MS_UDP
#endif
#ifdef CFG_IP_NAPT_TIMEOUT_MS_ICMP
#define IP_NAPT_TIMEOUT_MS_ICMP       CFG_IP_NAPT_TIMEOUT_MS_ICMP
#endif
#endif /* IP_NAPT */

/* --- IPv6 ----------------------------------------------------------------- */
#define LWIP_IPV6                     1
#define LWIP_IPV6_FORWARD             1
#define LWIP_IPV6_NUM_ADDRESSES       20
#define LWIP_IPV6_SCOPES              0

/* --- Raw IP --------------------------------------------------------------- */
#define LWIP_RAW                      1

/* ===========================================================================
 * Network services
 * =========================================================================== */
/* --- DHCP and DNS --------------------------------------------------------- */
#define LWIP_DHCP                     1
#define LWIP_IPV6_DHCP6               1
#define LWIP_DNS                      1

/* --- Multicast ------------------------------------------------------------ */
#define LWIP_IGMP                     1
#define LWIP_IPV6_MLD                 1
#define LWIP_MULTICAST_TX_OPTIONS     1

/* --- HTTP server ---------------------------------------------------------- */
#define LWIP_HTTPD_FILE_EXTENSION     1

/* --- Socket API and errno ------------------------------------------------- */
#if defined(CONFIG_FHOST)
#define LWIP_SO_RCVBUF                1
#endif /* CONFIG_FHOST */
#ifndef errno
#define errno (*__errno())
#endif
#define LWIP_ERRNO_STDINCLUDE         1
#define LWIP_SOCKET_SET_ERRNO         1
#define LWIP_SO_RCVTIMEO              1
#define LWIP_SO_SNDTIMEO              1
#define LWIP_TIMEVAL_PRIVATE          0  // use sys/time.h for struct timeval
#define SO_REUSE                      1

/* ===========================================================================
 * OTBR and platform defaults
 * =========================================================================== */
/* --- OTBR route table and timers ------------------------------------------ */
#define OTBR_MAX_RIO_ROUTE            20
#define OTBR_RIO_TIMEOUT              (0xffffffffU / (1000U * 4U))

/* --- Backend-specific defaults -------------------------------------------- */
#if defined(CONFIG_FHOST)
#define IP_DEFAULT_TTL                128
#endif /* CONFIG_FHOST */

/* --- Random source -------------------------------------------------------- */
#define LWIP_RAND() ((u32_t)random())

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* LWIP_HDR_LWIPOPTS_H__ */
