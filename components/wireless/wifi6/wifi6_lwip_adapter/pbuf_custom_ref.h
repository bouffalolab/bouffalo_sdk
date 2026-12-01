#ifndef __PBUF_CUSTOM_REF_H
#define __PBUF_CUSTOM_REF_H

#include "lwip/pbuf.h"
#include "wifi6_chip.h"

#if WIFI6_HAS_WRAM_TX_VIEW && defined(LWIP_PBUF_POOL_IN_WIFI_RAM) && LWIP_PBUF_POOL_IN_WIFI_RAM && defined(CONFIG_WIFI_WDS)
#define BRIDGE_TX_VIEW_ENABLED 1
#else
#define BRIDGE_TX_VIEW_ENABLED 0
#endif

struct pbuf *pbuf_custom_ref_create(struct pbuf *orig, u16_t offset, u16_t len);

/* 14-byte Ethernet header, then one custom ref per remaining piece. */
struct pbuf *pbuf_tx_ref_chain(struct pbuf *orig);

#if BRIDGE_TX_VIEW_ENABLED
/* A view retaining an exclusive pool buffer and its reserved TX headroom.
 * NULL leaves ownership unchanged; success retains one reference. */
struct pbuf *bridge_tx_view_create(struct pbuf *p);
#endif

#endif
