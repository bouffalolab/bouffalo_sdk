/**
 * Copyright (c) 2022 Bouffalolab team
 * Copyright (c) 2001-2004 Swedish Institute of Computer Science.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
 * SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
 * OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY
 * OF SUCH DAMAGE.
 *
 * This file is part of the lwIP TCP/IP stack.
 *
 * Author: Adam Dunkels <adam@sics.se>
 ******************************************************************************/

#ifndef LWIP_HDR_LWIPOPTS_H__
#define LWIP_HDR_LWIPOPTS_H__

/* ===========================================================================
 * lwIP core and memory
 * =========================================================================== */
/* --- Diagnostics ---------------------------------------------------------- */
#define LWIP_DEBUG                     0
#define LWIP_STATS                     1
#define LWIP_STATS_DISPLAY             0
#define SYS_DEBUG                      LWIP_DBG_OFF
#define TIMERS_DEBUG                   LWIP_DBG_OFF
#define ETHARP_DEBUG                   LWIP_DBG_OFF
#define NETIF_DEBUG                    LWIP_DBG_OFF
#define ICMP_DEBUG                     LWIP_DBG_OFF
#define DNS_DEBUG                      LWIP_DBG_OFF
#define TCPIP_DEBUG                    LWIP_DBG_OFF
#define TCP_DEBUG                      LWIP_DBG_OFF
#define TCP_OUTPUT_DEBUG               LWIP_DBG_OFF
#define UDP_DEBUG                      LWIP_DBG_OFF
#define SOCKET_DEBUG                   LWIP_DBG_OFF
#define API_LIB_DEBUG                  LWIP_DBG_OFF
#define HTTPD_DEBUG                    LWIP_DBG_OFF
#define PBUF_DEBUG                     LWIP_DBG_OFF
#define IP_DEBUG                       LWIP_DBG_OFF
#define DHCP_DEBUG                     LWIP_DBG_OFF
#define NAPT_DEBUG                     LWIP_DBG_OFF
#define RAW_DEBUG                      LWIP_DBG_OFF
#define IP6_DEBUG                      LWIP_DBG_OFF
#define DHCP6_DEBUG                    LWIP_DBG_OFF

/* --- Threading and mailboxes, OTBR route table, and memory pools ----------- */
#define SYS_LIGHTWEIGHT_PROT           1
#define LWIP_COMPAT_MUTEX              0
#define LWIP_TCPIP_CORE_LOCKING        1
#define LWIP_TCPIP_CORE_LOCKING_INPUT  1

#define OTBR_MAX_RIO_ROUTE             20
#define OTBR_RIO_TIMEOUT               (0xffffffffU / (1000U * 4U))

#define MEM_ALIGNMENT                  4
#define MEM_SIZE                       (20 * 1024)
#define MEMP_NUM_PBUF                  26
#define MEMP_NUM_NETBUF                16
#define MEMP_NUM_NETCONN               16
#define MEMP_NUM_UDP_PCB               20
#define MEMP_NUM_TCP_PCB               10
#define MEMP_NUM_TCP_PCB_LISTEN        5
#define MEMP_NUM_TCPIP_MSG_API         64
#define MEMP_NUM_TCPIP_MSG_INPKT       64
#define IP_REASS_MAX_PBUFS             10
#define MEMP_NUM_REASSDATA             LWIP_MIN(IP_REASS_MAX_PBUFS, 5)
/* Reserve timers for lwIP services and every OTBR RIO route. */
#define MEMP_NUM_SYS_TIMEOUT           (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 8 + 3 + OTBR_MAX_RIO_ROUTE)

/* --- Packet buffers and Ethernet checksum handling ------------------------ */
#define PBUF_POOL_SIZE                 0
#define PBUF_LINK_ENCAPSULATION_HLEN   0
#define LWIP_NETIF_TX_SINGLE_PBUF      0
#define LWIP_CHECKSUM_ON_COPY          0
#define LWIP_CHKSUM_ALGORITHM          3

#ifdef CHECKSUM_BY_HARDWARE
#define CHECKSUM_GEN_IP                0
#define CHECKSUM_GEN_UDP               0
#define CHECKSUM_GEN_TCP               0
#define CHECKSUM_CHECK_IP              0
#define CHECKSUM_CHECK_UDP             0
#define CHECKSUM_CHECK_TCP             0
#define CHECKSUM_GEN_ICMP              0
#define CHECKSUM_CHECK_ICMP            0
#else
#define CHECKSUM_GEN_IP                1
#define CHECKSUM_GEN_UDP               1
#define CHECKSUM_GEN_TCP               1
#define CHECKSUM_CHECK_IP              1
#define CHECKSUM_CHECK_UDP             1
#define CHECKSUM_CHECK_TCP             1
#define CHECKSUM_GEN_ICMP              1
#define CHECKSUM_CHECK_ICMP            1
#endif

/* ===========================================================================
 * Network interfaces
 * =========================================================================== */
/* --- Netif and loopback ---------------------------------------------------- */
#define LWIP_HAVE_LOOPIF               1
#define LWIP_NETIF_LOOPBACK             1
#define LWIP_LOOPBACK_MAX_PBUFS        0
#define LWIP_NETIF_LINK_CALLBACK       1
#define LWIP_NETIF_STATUS_CALLBACK     1
#define LWIP_NETIF_API                 1
#define LWIP_NETIF_EXT_STATUS_CALLBACK 1
#define LWIP_NETIF_HOSTNAME            1

/* ===========================================================================
 * IP protocols
 * =========================================================================== */
/* --- IPv4, NAPT, and IPv6 -------------------------------------------------- */
#define LWIP_IPV4                      1
#define IP_FORWARD                     1
#define IP_NAPT                        1
#define BL_IP_FORWARD                  0

#define LWIP_IPV6                      1
#define LWIP_IPV6_SCOPES               0
#define LWIP_IPV6_FORWARD              1
#define LWIP_IPV6_NUM_ADDRESSES        20
#define LWIP_RAW                       1
#define LWIP_ICMP                      1

/* ===========================================================================
 * Network services
 * =========================================================================== */
/* --- DHCP, DNS, and multicast --------------------------------------------- */
#define LWIP_DHCP                      1
#define LWIP_IPV6_DHCP6                1
#define LWIP_DNS                       1
#define LWIP_DNS_SECURE                0
#define LWIP_DNS_SERVER                0

#define LWIP_IGMP                      1
#define LWIP_IPV6_MLD                  1
#define MEMP_NUM_MLD6_GROUP            300
#define LWIP_MULTICAST_TX_OPTIONS      1

/* --- Socket API, HTTP server, and services -------------------------------- */
#define LWIP_SOCKET                    1
#define LWIP_SOCKET_MAX_MEMBERSHIPS    300
#define LWIP_SO_RCVTIMEO               1
#define LWIP_SO_SNDTIMEO               1
#define SO_REUSE                       1
#define LWIP_TCP_KEEPALIVE             1
#define LWIP_TIMEVAL_PRIVATE           0  /* Use sys/time.h for struct timeval. */
#define LWIP_ERRNO_STDINCLUDE          1
#define LWIP_SOCKET_SET_ERRNO          1
#define LWIP_HTTPD_FILE_EXTENSION      1
#define LWIP_HOOK_FILENAME             "otbr_lwip_hooks.h"

/* ===========================================================================
 * OTBR and platform defaults
 * =========================================================================== */
/* --- Ethernet backend and RTOS settings ----------------------------------- */
#define osPriorityIdle                 2  /* idle (lowest) */
#define osPriorityLow                  5  /* low */
#define osPriorityBelowNormal          10 /* below normal */
#define osPriorityNormal               15 /* normal (default) */
#define osPriorityAboveNormal          20 /* above normal */
#define osPriorityHigh                 25 /* high */
#define osPriorityRealtime             29 /* realtime (highest) */

#define TCPIP_THREAD_NAME              "TCP/IP"
#define TCPIP_THREAD_STACKSIZE         2048
#define TCPIP_THREAD_PRIO              osPriorityHigh
#define TCPIP_MBOX_SIZE                50
#define DEFAULT_UDP_RECVMBOX_SIZE      100
#define DEFAULT_TCP_RECVMBOX_SIZE      100
#define DEFAULT_RAW_RECVMBOX_SIZE      100
#define DEFAULT_ACCEPTMBOX_SIZE        100
#define DEFAULT_THREAD_STACKSIZE       512
#define EMAC_DHCP_STACK_SIZE           1024

#define LWIP_RAND() ((u32_t)random())
#define LWIP_DECLARE_MEMORY_ALIGNED(variable_name, size) \
    u8_t variable_name[size] __attribute__((aligned(4)))

#endif /* LWIP_HDR_LWIPOPTS_H__ */
