#ifndef AT_BREDR_H
#define AT_BREDR_H

#include <stdbool.h>

int at_bredr_cmd_register(void);
bool at_bredr_active(void);

struct bt_conn_auth_cb;
int at_bredr_auth_set_ble(const struct bt_conn_auth_cb *auth, bool use_host_io);

#if defined(CONFIG_ATMODULE_BT_SPP)
bool at_bredr_spp_passthrough(void);
#endif

#endif
