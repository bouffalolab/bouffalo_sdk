#ifndef AT_NET_MIGRATE_H
#define AT_NET_MIGRATE_H

#include "at_net_main.h"
#include "at_net_config.h"

#define AT_CONFIG_KEY_LEGACY_TRANS_LINK "NETTRANSLINK"
#define AT_CONFIG_KEY_LEGACY_SSLCONF "NETSSLCONF"

void at_net_trans_link_load(net_trans_link *link);
void at_net_ssl_client_conf_load(net_ssl_client_conf_t *conf);

#endif
