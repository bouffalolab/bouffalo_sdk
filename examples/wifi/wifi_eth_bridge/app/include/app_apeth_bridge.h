#ifndef __APP_APETH_BRIDGE_H__
#define __APP_APETH_BRIDGE_H__

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

struct netif;

int app_apeth_bridge_init(void);
int app_emac_init(void);
uint8_t app_emac_port_count(void);
struct netif *app_emac_netif(uint8_t port);
uint8_t app_emac_physical_link_mask(void);
/* Apply the validated CLI timeout in seconds to the bridge and, in four-address mode, to FHOST. */
int app_wds_bridge_fdb_age(uint16_t seconds);
int app_wds_bridge_init(void);
void app_wds_bridge_wifi_ready(void);
void app_wds_bridge_poll(void);
void app_wds_bridge_radio_up(bool ap);
void app_wds_bridge_radio_down(bool ap);

#endif
