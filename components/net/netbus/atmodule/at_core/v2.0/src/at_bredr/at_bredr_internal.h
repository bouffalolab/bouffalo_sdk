#ifndef AT_BREDR_INTERNAL_H
#define AT_BREDR_INTERNAL_H

#include <bluetooth.h>
#include <conn.h>
#include "at_bredr.h"

bool at_bredr_parse_number(const char *arg, long *value);
int at_bredr_security_enable(bool enable);
int at_bredr_clear_bonds(int argc, const char **argv);
int at_bredr_query_bonds(int argc, const char **argv);
int at_bredr_setup_confirm_reply(int argc, const char **argv);
int at_bredr_setup_pin_reply(int argc, const char **argv);
int at_bredr_reply_passkey(int argc, const char **argv);
int at_bredr_setup_security(int argc, const char **argv);
int at_bredr_query_security(int argc, const char **argv);

#if defined(CONFIG_ATMODULE_BT_SPP)
void at_bredr_spp_register(void);
bool at_bredr_spp_connect_pending(void);
int at_bredr_spp_set_role(int role);
int at_bredr_spp_query_role(int argc, const char **argv);
int at_bredr_spp_start(int argc, const char **argv);
int at_bredr_spp_query_connection(int argc, const char **argv);
int at_bredr_spp_connect(int argc, const char **argv);
int at_bredr_spp_disconnect(int argc, const char **argv);
int at_bredr_spp_send(int argc, const char **argv);
int at_bredr_spp_passthrough_start(int argc, const char **argv);
#endif

#if defined(CONFIG_ATMODULE_BT_A2DP)
bool at_bredr_a2dp_connect_pending(void);
int at_bredr_a2dp_deinit(bool wait_for_acl);
int at_bredr_a2dp_query_role(int argc, const char **argv);
int at_bredr_a2dp_setup_role(int argc, const char **argv);
int at_bredr_a2dp_query_connection(int argc, const char **argv);
int at_bredr_a2dp_connect(int argc, const char **argv);
int at_bredr_a2dp_disconnect(int argc, const char **argv);
int at_bredr_a2dp_query_source(int argc, const char **argv);
int at_bredr_a2dp_setup_source(int argc, const char **argv);
int at_bredr_a2dp_control(int argc, const char **argv);

bool at_bredr_a2dp_source_url_valid(const char *url);
int at_bredr_a2dp_source_control(struct bt_conn *conn, int control, const char *url);
void at_bredr_a2dp_source_stop(void);
void at_bredr_a2dp_source_handle_avrcp_key(uint8_t key_state, uint8_t key);
#if defined(CONFIG_ATMODULE_BT_A2DP_SINK)
int at_bredr_a2dp_sink_init(void);
#endif
#endif

#endif
