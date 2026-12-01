/**
  ******************************************************************************
  * @file    at_ble_main.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <misc/byteorder.h>

#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <semphr.h>
#include <timers.h>
#include "at_pal.h"

#include "conn.h"
#include "conn_internal.h"
#include "gatt.h"
#include "hci_core.h"
#include "work_q.h"
#if defined(BL602) || defined(BL702)
#include "ble_lib_api.h"
#else
#include "btble_lib_api.h"
#endif
#include "l2cap_internal.h"
#include "att_internal.h"
#include "bluetooth.h"
#include "hci_driver.h"
#include "ble_tp_svc.h"
#include "rfparam_adapter.h"

#include "at_main.h"
#include "at_core.h"
#include "at_port.h"
#include "at_base_config.h"
#include "at_ble_config.h"
#include "at_ble_main.h"
#include "at_ble_spp.h"
#include "at_through.h"
#include "at_kv.h"
#if defined(CONFIG_ATMODULE_BLUFI)
#include "at_ble_blufi.h"
#endif
#if defined(CONFIG_ATMODULE_BLE_OTA)
#include "at_ble_ota.h"
#endif
#if defined(CONFIG_ATMODULE_BLE_HID)
#include "at_ble_hid.h"
#endif

#if defined(CONFIG_DYNAMIC_GATTS)
#include "dynamic_gatts.h"
#include "bt_uuid.h"
#endif

#if defined(CONFIG_BT_SMP)
#include "smp.h"
#include "keys.h"
#include "bt_log.h"
#endif

#include <bt_errno.h>
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
#include "at_bredr.h"
#endif

#define AT_BLE_PRINTF              AT_CMD_PRINTF

/* BLE Advertising Data Constants */
#define BLE_ADV_DATA_MAX_LEN           31      /* BLE 4.2 spec: max advertising data length */
#define BLE_MAC_ADDR_LEN               6       /* MAC address length in bytes */
#define BLE_UUID_128_LEN               16      /* 128-bit UUID length in bytes */
#define BLE_UUID_16_LEN                2       /* 16-bit UUID length in bytes */

/* AT Command Format Constants */
#define BLE_AT_FORMAT_MAX_LEN          64      /* Maximum length for AT command format string */
#define BLE_AT_HEX_STRING_MAX_LEN      62      /* Maximum HEX string length (31 bytes * 2) */

#define CHECK_BLE_SRV_IDX_VALID(idx) \
    if (!at_ble_srv_idx_is_valid(idx)) { \
        AT_BLE_PRINTF("service idx is invalid\r\n"); \
        return 0; \
    }

#define CHECK_BLE_CHAR_IDX_VALID(idx) \
    if (!at_ble_char_idx_is_valid(idx)) { \
        AT_BLE_PRINTF("characteristic idx is invalid\r\n"); \
        return 0; \
    }

static volatile int g_ble_is_inited = 0;
static int g_ble_dynamic_init = 0;

static ble_work_role g_ble_role = BLE_DISABLE;
static uint8_t g_ble_public_addr[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
static ble_scan_callback_t g_ble_scan_callback = NULL;
static uint8_t g_ble_selected_id = BT_ID_DEFAULT;
static int g_ble_tx_power = -255;
#if defined(CONFIG_BT_SMP)
static struct at_ble_security ble_security_params;
#endif

#define BLE_CONN_STATE_UNUSED       0
#define BLE_CONN_STATE_CONNCTING    1
#define BLE_CONN_STATE_CONNECTED    2
#define BLE_CONN_STATE_DISCONNECTED 3

struct ble_conn_data
{
    uint8_t role;
    uint8_t valid;
    uint8_t idx;
    uint8_t addr[6];
    uint8_t addr_type;
    struct bt_conn *conn;
    uint8_t state;
    uint16_t min_interval;
    uint16_t max_interval;
    uint16_t cur_interval;
    uint16_t latency;
    uint16_t timeout;
    uint16_t tx_octets;
    uint16_t tx_time;
    uint16_t rx_octets;
    uint16_t rx_time;
    uint8_t indicate_finish;
};

static struct ble_conn_data g_ble_conn_data[BLE_CONN_MAX_NUM];
static void ble_disc_conn_clear(int idx);
static struct bt_conn *ble_conn_ref_by_idx(int idx);
int at_ble_get_idx_by_conn(struct bt_conn *conn);
static bool g_ble_default_gatts_created;

struct at_ble_spp_config at_ble_spp_config = { .reconnect = 1 };
static bool spp_active;
static int spp_connection = -1;
static uint8_t spp_role;
static uint8_t spp_peer[6];
static uint8_t spp_peer_type;
static uint64_t spp_next_attempt;
static bool spp_server_advertising;
static bool spp_client_discovered;
static uint8_t spp_pending[AT_THROUGH_MAX_LEN];
static size_t spp_pending_length;
static bool ble_discovery_quiet;

static bool ble_spp_receive(int connection, int service, int characteristic,
                            const void *data, uint16_t length)
{
    if (!spp_active || at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        return false;
    }
    if (connection == spp_connection && service == at_ble_spp_config.rx_service &&
        characteristic == at_ble_spp_config.rx_characteristic) {
        AT_CMD_DATA_SEND(data, length);
    }
    return true;
}

struct ble_char_data
{
    uint8_t valid;
    struct bt_uuid_128 char_uuid;
    struct bt_uuid_16 char_uuid_16;
    uint32_t char_prop;
    uint32_t char_perm;
    uint8_t uuid_type;
    char *read_data;
    int read_data_len;
    struct bt_gatt_attr *attr;
};

struct ble_srv_data
{
    uint8_t valid;
    struct bt_uuid_128 srv_uuid;
    struct bt_uuid_16 srv_uuid_16;
    uint8_t srv_type;
    uint8_t uuid_type;
    struct ble_char_data srv_char[BLE_CHAR_MAX_NUM];
};

static struct ble_srv_data *g_ble_srv_data = NULL;

static void ble_gatts_srv_clean(void)
{
    if (g_ble_srv_data != NULL) {
        // Free read_data buffers for all characteristics before freeing service data
        for (int i = 0; i < BLE_SRV_MAX_NUM; i++) {
            if (g_ble_srv_data[i].valid) {
                for (int j = 0; j < BLE_CHAR_MAX_NUM; j++) {
                    if (g_ble_srv_data[i].srv_char[j].read_data != NULL) {
                        at_free(g_ble_srv_data[i].srv_char[j].read_data);
                        g_ble_srv_data[i].srv_char[j].read_data = NULL;
                    }
                    g_ble_srv_data[i].srv_char[j].read_data_len = 0;
                }
            }
        }

        memset(g_ble_srv_data, 0, sizeof(struct ble_srv_data) * BLE_SRV_MAX_NUM);
        at_free(g_ble_srv_data);
        g_ble_srv_data = NULL;
    }

}

static struct ble_conn_data *ble_conn_data_get_by_idx(int idx)
{
    if (idx < 0 || idx >= BLE_CONN_MAX_NUM)
        return NULL;

    if (!g_ble_conn_data[idx].valid)
        return NULL;

    return &g_ble_conn_data[idx];
}

static struct ble_conn_data *ble_conn_data_get_by_conn(struct bt_conn *conn)
{
    int i;

    if (conn == NULL)
        return NULL;

    for (i = 0; i < BLE_CONN_MAX_NUM; i++) {
        if (g_ble_conn_data[i].valid && g_ble_conn_data[i].conn == conn) {
            return &g_ble_conn_data[i];
        }
    }

    return NULL;
}

static void ble_conn_data_set(int idx, u8_t role, const uint8_t *addr, uint8_t addr_type, struct bt_conn *conn, uint16_t min_interval, uint16_t max_interval, uint16_t cur_interval, uint8_t state)
{
    if (idx < 0 || idx >= BLE_CONN_MAX_NUM)
        return;

    g_ble_conn_data[idx].idx = idx;
    memcpy(g_ble_conn_data[idx].addr, addr, 6);
    g_ble_conn_data[idx].role = role;
    g_ble_conn_data[idx].addr_type = addr_type;
    g_ble_conn_data[idx].conn = conn;
    g_ble_conn_data[idx].state = state;
    g_ble_conn_data[idx].min_interval = min_interval;
    g_ble_conn_data[idx].max_interval = max_interval;
    g_ble_conn_data[idx].cur_interval = cur_interval;
    g_ble_conn_data[idx].latency = 0;
    g_ble_conn_data[idx].timeout = 0;
    g_ble_conn_data[idx].valid = 1;
    g_ble_conn_data[idx].indicate_finish = 0;
}

static void ble_addr_trans(uint8_t *src, uint8_t *dst)
{
    int i;

    if (!src || !dst) {
        AT_BLE_PRINTF("ble_addr_trans: NULL pointer\r\n");
        return;
    }

    for (i = 0; i < BLE_MAC_ADDR_LEN; i++) {
        dst[i] = src[BLE_MAC_ADDR_LEN - 1 - i];
    }
}

static void ble_uuid_trans(uint8_t *src, uint8_t *dst)
{
    int i;

    if (!src || !dst) {
        AT_BLE_PRINTF("ble_uuid_trans: NULL pointer\r\n");
        return;
    }

    for (i = 0; i < BLE_UUID_128_LEN; i++) {
        dst[i] = src[BLE_UUID_128_LEN - 1 - i];
    }
}

static void ble_uuid_16_trans_get(uint16_t src, uint8_t *dst)
{
    if (!dst) {
        AT_BLE_PRINTF("ble_uuid_16_trans_get: NULL pointer\r\n");
        return;
    }

    dst[0] = (uint8_t)(src >> 8);
    dst[1] = (uint8_t)(src & 0xFF);
}

static void ble_uuid_16_trans_set(uint8_t *src, uint16_t *dst)
{
    if (!src || !dst) {
        AT_BLE_PRINTF("ble_uuid_16_trans_set: NULL pointer\r\n");
        return;
    }

    *dst = (uint16_t)(src[0] << 8) | src[1];
}

static int check_attr_ismatch(struct ble_char_data *srv_char, struct bt_gatt_attr *attr)
{

    if(srv_char->uuid_type == BT_UUID_TYPE_128)
    {
        if(ble_dynamic_gatt_get_attr(&srv_char->char_uuid.uuid)==(attr))
        {
            return 1;
        }

        if(ble_dynamic_gatt_get_attr(&srv_char->char_uuid.uuid)==(attr-1))
        {
            return 1;
        }
    }
    if(srv_char->uuid_type == BT_UUID_TYPE_16)
    {
        if(ble_dynamic_gatt_get_attr(&srv_char->char_uuid_16.uuid)==(attr))
        {
            return 1;
        }
        if(ble_dynamic_gatt_get_attr(&srv_char->char_uuid_16.uuid)==(attr-1))
        {
            return 1;
        }
    }
    return 0;
}

static int find_index_by_attr(const struct bt_gatt_attr *attr, int *srv_idx, int *char_idx)
{
    int i, j;

    for (i = 0; i < BLE_SRV_MAX_NUM; i++) {
        if (g_ble_srv_data[i].valid) {
            for (j = 0; j < BLE_CHAR_MAX_NUM; j++) {
                if (g_ble_srv_data[i].srv_char[j].valid && check_attr_ismatch(&g_ble_srv_data[i].srv_char[j], (struct bt_gatt_attr *)attr)) {
                    AT_BLE_PRINTF("find attr = %d %d\r\n", i,j);
                    *srv_idx = i;
                    *char_idx = j;
                    return 1;
                }
            }
        }
    }

    return 0;
}

static void ble_add_service(void)
{

    for (int i = 0; i < BLE_SRV_MAX_NUM; i++)
    {
        if (g_ble_srv_data[i].valid)
        {
            if(g_ble_srv_data[i].srv_type)
            {
                if(g_ble_srv_data[i].uuid_type == BT_UUID_TYPE_128)
                    ble_dynamic_gatt_add_service(&g_ble_srv_data[i].srv_uuid.uuid,BT_UUID_TYPE_128,GATT_SERVICE_PRIMARY);
                if(g_ble_srv_data[i].uuid_type == BT_UUID_TYPE_16)
                    ble_dynamic_gatt_add_service(&g_ble_srv_data[i].srv_uuid_16.uuid,BT_UUID_TYPE_16,GATT_SERVICE_PRIMARY);

            }
            else
            {
                if(g_ble_srv_data[i].uuid_type == BT_UUID_TYPE_128)
                    ble_dynamic_gatt_add_service(&g_ble_srv_data[i].srv_uuid.uuid,BT_UUID_TYPE_128,GATT_SERVICE_SECONDARY);
                if(g_ble_srv_data[i].uuid_type == BT_UUID_TYPE_16)
                    ble_dynamic_gatt_add_service(&g_ble_srv_data[i].srv_uuid_16.uuid,BT_UUID_TYPE_16,GATT_SERVICE_SECONDARY);

            }
            for (int n = 0; n < BLE_CHAR_MAX_NUM; n++)
            {
                if(g_ble_srv_data[i].srv_char[n].valid)
                {
                    struct gatt_add_characteristic cmd_data;
                    cmd_data.char_id = 0U;
                    cmd_data.properties  = g_ble_srv_data[i].srv_char[n].char_prop;
                    cmd_data.permissions = g_ble_srv_data[i].srv_char[n].char_perm;
                    if(g_ble_srv_data[i].srv_char[n].uuid_type == BT_UUID_TYPE_128)
                        cmd_data.uuid = &g_ble_srv_data[i].srv_char[n].char_uuid.uuid;
                    if(g_ble_srv_data[i].srv_char[n].uuid_type == BT_UUID_TYPE_16)
                        cmd_data.uuid = &g_ble_srv_data[i].srv_char[n].char_uuid_16.uuid;
                    ble_dynamic_gatt_add_characteristic(&cmd_data);

                    if(g_ble_srv_data[i].srv_char[n].char_prop&(BLE_GATT_CHAR_PROP_INDICATE|BLE_GATT_CHAR_PROP_NOTIFY))
                    {
                        struct gatt_add_descriptor desc_cmd;
                        desc_cmd.desc_id=0U;
                        desc_cmd.permissions= BT_GATT_PERM_READ | BT_GATT_PERM_WRITE;
                        desc_cmd.uuid=BT_UUID_GATT_CCC;
                        ble_dynamic_gatt_add_descriptor(&desc_cmd);
                    }
                }
            }
            ble_dynamic_gatt_start_server();
        }
    }

}

static bool at_ble_link_state_report_enabled(void)
{
    /* Command-mode events remain visible; SYSMSG bit2 controls passthrough events. */
    if (spp_active && at_ble_spp_config.reconnect) {
        return false;
    }
    return at_get_work_mode() != AT_WORK_MODE_THROUGHPUT ||
           at_base_config->sysmsg_cfg.bit.link_state_msg;
}

static void ble_connected(struct bt_conn *conn, u8_t err)
{
    if (conn->type != BT_CONN_TYPE_LE) {
        return;
    }
#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (!err && conn->role == BT_CONN_ROLE_SLAVE && at_ble_ota_connected(conn)) {
        return;
    }
#endif
#if defined(CONFIG_ATMODULE_BLE_HID)
    if (!err && conn->role == BT_CONN_ROLE_SLAVE && at_ble_hid_connected(conn)) {
        return;
    }
#endif
    AT_BLE_PRINTF("%s conn: 0x%x\r\n",__func__, conn);
    if (conn->role == BT_CONN_ROLE_MASTER) {
        taskENTER_CRITICAL();
        struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
        if (conn_data) {
            conn_data->state = err ? BLE_CONN_STATE_DISCONNECTED : BLE_CONN_STATE_CONNECTED;
            conn_data->cur_interval = conn->le.interval;
            conn_data->latency = conn->le.latency;
            conn_data->timeout = conn->le.timeout;
        }
        taskEXIT_CRITICAL();

    } else if (!err && conn->role == BT_CONN_ROLE_SLAVE) {
        const bt_addr_le_t *remote_addr = bt_conn_get_dst(conn);
        int idx;

        taskENTER_CRITICAL();
        for (idx = 0; idx < BLE_CONN_MAX_NUM; idx++) {
            if (!g_ble_conn_data[idx].valid) {
                ble_conn_data_set(idx, BT_CONN_ROLE_SLAVE, remote_addr->a.val, remote_addr->type, conn,
                                  conn->le.interval, conn->le.interval, conn->le.interval, BLE_CONN_STATE_CONNECTED);
                g_ble_conn_data[idx].latency = conn->le.latency;
                g_ble_conn_data[idx].timeout = conn->le.timeout;
                break;
            }
        }
        taskEXIT_CRITICAL();
        if (idx < BLE_CONN_MAX_NUM && at_ble_link_state_report_enabled()) {
            at_report_string("+BLECONN:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                             idx,
                             remote_addr->a.val[5],
                             remote_addr->a.val[4],
                             remote_addr->a.val[3],
                             remote_addr->a.val[2],
                             remote_addr->a.val[1],
                             remote_addr->a.val[0]);
        }
    }
}

static void ble_disconnected(struct bt_conn *conn, u8_t reason)
{
    if(conn->type != BT_CONN_TYPE_LE)
    {
        return;
    }

#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (at_ble_ota_disconnected(conn, reason)) {
        return;
    }
#endif
#if defined(CONFIG_ATMODULE_BLE_HID)
    if (at_ble_hid_disconnected(conn)) {
        return;
    }
#endif
    AT_BLE_PRINTF("%s conn: 0x%x, reason: %d\r\n",__func__, conn, reason);

    taskENTER_CRITICAL();
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data) {
        taskEXIT_CRITICAL();
        return;
    }
    struct ble_conn_data disconnected = *conn_data;
    if (spp_active && !memcmp(spp_peer, disconnected.addr, sizeof(spp_peer))) {
        spp_connection = -1;
        spp_client_discovered = false;
    }
    ble_disc_conn_clear(conn_data->idx);
    memset(conn_data, 0, sizeof(*conn_data));
    taskEXIT_CRITICAL();

    if (at_ble_link_state_report_enabled()) {
        at_report_string("+BLEDISCONN:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                         disconnected.idx,
                         disconnected.addr[5],
                         disconnected.addr[4],
                         disconnected.addr[3],
                         disconnected.addr[2],
                         disconnected.addr[1],
                         disconnected.addr[0]);
    }
}

static void ble_le_param_updated(struct bt_conn *conn, u16_t interval, u16_t latency, u16_t timeout)
{
    AT_BLE_PRINTF("LE conn param updated: int 0x%04x lat %d to %d \r\n", interval, latency, timeout);

    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return;

    conn_data->cur_interval = interval;
    conn_data->latency = latency;
    conn_data->timeout = timeout;
    if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        at_report_string("+BLE:CONNPARAM:%d,%d,%d,%d,%d,%d\r\n",
                conn_data->idx,
                conn_data->min_interval,
                conn_data->max_interval,
                conn_data->cur_interval,
                conn_data->latency,
                conn_data->timeout);
    }
}

static void ble_datalen_updated(struct bt_conn *conn, u16_t tx_octets, u16_t tx_time, u16_t rx_octets,u16_t rx_time)
{
    AT_BLE_PRINTF("LE datalen updated: %d %d %d %d\r\n", tx_octets, tx_time, rx_octets,rx_time);

    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return;

    conn_data->tx_octets = tx_octets;
    conn_data->tx_time = tx_time;
    conn_data->rx_octets = rx_octets;
    conn_data->rx_time = rx_time;
    if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        at_report_string("+BLE:DATALENUPDATED:%d,%d,%d,%d,%d\r\n",
                conn_data->idx,
                conn_data->tx_octets,
                conn_data->tx_time,
                conn_data->rx_octets,
                conn_data->rx_time);
    }
}
#if defined(CONFIG_BT_SMP)
static void ble_identity_resolved(struct bt_conn *conn, const bt_addr_le_t *rpa,
			      const bt_addr_le_t *identity)
{
	char addr_identity[BT_ADDR_LE_STR_LEN];
	char addr_rpa[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(identity, addr_identity, sizeof(addr_identity));
	bt_addr_le_to_str(rpa, addr_rpa, sizeof(addr_rpa));

	AT_BLE_PRINTF("Identity resolved %s -> %s \r\n", addr_rpa, addr_identity);
}

static void ble_security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
    int idx = at_ble_get_idx_by_conn(conn);
    int auth = ble_security_params.auth;
    bt_security_t required = (auth & 12) == 12 ? BT_SECURITY_L4 :
                             (auth & 4) ? BT_SECURITY_L3 : BT_SECURITY_L2;
    if (idx >= 0 && ble_security_params.strict &&
        (err || level < required || ((auth & 8) && !(conn->le.keys && (conn->le.keys->flags & BT_KEYS_SC))))) {
        bt_conn_disconnect(conn, BT_HCI_ERR_AUTH_FAIL);
    }
	AT_BLE_PRINTF("Security changed: %s level %u \r\n", addr, level);
    if (idx >= 0 && (err || level >= BT_SECURITY_L2)) {
        at_report_string("+BLEAUTHCMPL:%d,%u\r\n", idx, err ? 1 : 0);
    }
}
#endif

static struct bt_conn_cb ble_conn_callbacks = {
	.connected	=   ble_connected,
	.disconnected	=   ble_disconnected,
	.le_param_updated = ble_le_param_updated,
#if defined(CONFIG_BT_SMP)
	.identity_resolved = ble_identity_resolved,
	.security_changed = ble_security_changed,
#endif
#if defined(CONFIG_USER_DATA_LEN_UPDATE)
    .le_datalen_updated = ble_datalen_updated,
#endif
};

static void bt_enable_cb(int err)
{
    if (!err) {
        bt_addr_le_t bt_addr;
        bt_get_local_public_address(&bt_addr);
        AT_BLE_PRINTF("BD_ADDR:(MSB)%02x:%02x:%02x:%02x:%02x:%02x(LSB) \r\n",
               bt_addr.a.val[5], bt_addr.a.val[4], bt_addr.a.val[3], bt_addr.a.val[2], bt_addr.a.val[1], bt_addr.a.val[0]);
        AT_BLE_PRINTF("SUPPORT %d CONN\r\n",BLE_CONN_MAX_NUM);
        bt_conn_cb_register(&ble_conn_callbacks);
        g_ble_is_inited = 2;
    } else {
        g_ble_is_inited = 0;
    }
}

static void __attribute__((unused)) ble_notification_all_cb(struct bt_conn *conn, u16_t handle,const void *data, u16_t length)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return;

    char *rdata = (char *)at_malloc(BLE_AT_FORMAT_MAX_LEN + length);
    int data_len = 0;
    if (!rdata) {
        AT_BLE_PRINTF("ble_notificaion_callback malloc failed\r\n");
        return;
    }
    memset(rdata, 0, (BLE_AT_FORMAT_MAX_LEN + length));
    data_len = snprintf(rdata, BLE_AT_FORMAT_MAX_LEN, "+BLE:NOTIDATA:%d,%d,%d,", conn_data->idx, handle, length);
    /* Ensure we don't overflow the buffer */
    if (data_len < 0 || data_len >= BLE_AT_FORMAT_MAX_LEN) {
        AT_BLE_PRINTF("sprintf error or overflow\r\n");
        at_free(rdata);
        return;
    }
    memcpy(rdata + data_len, data, length);
    data_len += length;
    memcpy(rdata + data_len, "\r\n", 2);
    data_len += 2;
    AT_CMD_DATA_SEND(rdata, data_len);
    at_free(rdata);
    rdata = NULL;

}
#if defined(CONFIG_BT_SMP)

static void auth_passkey_display(struct bt_conn *conn, unsigned int passkey)
{
    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        at_report_string("+BLESECNTFYKEY:%d,%06u\r\n", idx, passkey);
    }
}

static void auth_passkey_confirm(struct bt_conn *conn, unsigned int passkey)
{
    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        at_report_string("+BLESECNTFYKEY:%d,%06u\r\n", idx, passkey);
    }
}

static void auth_passkey_entry(struct bt_conn *conn)
{
    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        at_report_string("+BLESECKEYREQ:%d\r\n", idx);
    }
}

static void auth_cancel(struct bt_conn *conn)
{
	char addr[BT_ADDR_LE_STR_LEN];

    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

	at_report_string("+BLE:PAIRCANNELED:%s\r\n", addr);
}

static void auth_pairing_confirm(struct bt_conn *conn)
{
    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        at_report_string("+BLESECREQ:%d\r\n", idx);
    }
}

static void auth_pairing_complete(struct bt_conn *conn, bool bonded)
{
	char addr[BT_ADDR_LE_STR_LEN];
    struct bt_keys *keys= NULL;
	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
    keys = bonded ? bt_keys_find(BT_KEYS_ALL, conn->id, bt_conn_get_dst(conn)) : NULL;

    AT_BLE_PRINTF("BLE %s %s\r\n", bonded ? "bonded" : "paired", addr);
    if (keys) {
        AT_BLE_PRINTF("Stored BLE bond for %s\r\n", addr);
    }

}

static void auth_pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
    at_report_string("+BLE:PAIRINGFAILED: %s\r\n", addr);
}

static const struct bt_conn_auth_cb auth_cb_default = {
    .cancel = auth_cancel,
    .pairing_complete = auth_pairing_complete,
    .pairing_failed = auth_pairing_failed,
};

#if !defined(CONFIG_ATMODULE_BT_CLASSIC)
static struct bt_conn_auth_cb auth_cb_display;
#endif

static int register_ble_auth(const struct bt_conn_auth_cb *auth, bool use_host_io)
{
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
    return at_bredr_auth_set_ble(auth, use_host_io);
#else
    auth_cb_display = *auth;
    return bt_conn_auth_cb_register(&auth_cb_display);
#endif
}

void at_ble_get_security(struct at_ble_security *params)
{
    *params = ble_security_params;
}

int at_ble_set_security(const struct at_ble_security *params)
{
    struct bt_conn_auth_cb auth = auth_cb_default;

    switch (params->io) {
        case BT_SMP_IO_DISPLAY_ONLY:
            auth.passkey_display = auth_passkey_display;
            break;
        case BT_SMP_IO_KEYBOARD_DISPLAY:
            auth.passkey_entry = auth_passkey_entry;
            /* fall through */
        case BT_SMP_IO_DISPLAY_YESNO:
            auth.passkey_display = auth_passkey_display;
            auth.passkey_confirm = auth_passkey_confirm;
            auth.pairing_confirm = auth_pairing_confirm;
            break;
        case BT_SMP_IO_KEYBOARD_ONLY:
            auth.passkey_entry = auth_passkey_entry;
            break;
        default:
            break;
    }

    taskENTER_CRITICAL();
    int err = register_ble_auth(&auth, !IS_ENABLED(CONFIG_BLE_AT_CMD));
    if (err) {
        taskEXIT_CRITICAL();
        return err;
    }
#if defined(CONFIG_BLE_AT_CMD)
    uint8_t send_keys = BT_SMP_DIST_ENC_KEY;
#if defined(CONFIG_BT_SIGNING)
    send_keys |= BT_SMP_DIST_SIGN;
#endif
#if defined(CONFIG_BT_BREDR)
    send_keys |= BT_SMP_DIST_LINK_KEY;
#endif
    uint8_t receive_keys = send_keys | BT_SMP_DIST_ID_KEY;
#if defined(CONFIG_BT_PRIVACY)
    send_keys |= BT_SMP_DIST_ID_KEY;
#endif

    /* The SMP override must only advertise keys the local host can send. */
    struct smp_parameters smp = {
        .auth = params->auth,
        .iocap = params->io,
        .key_size = params->key_size,
        .init_key = params->init_key & send_keys,
        .rsp_key = params->rsp_key & receive_keys,
        .set = 1,
    };
    ble_set_smp_paramters(&smp);
#endif
    ble_security_params = *params;
    taskEXIT_CRITICAL();

    int level = (params->auth & 8) && (params->auth & 4) ? BT_SECURITY_L4 :
                (params->auth & 4) ? BT_SECURITY_L3 : BT_SECURITY_L2;
    bt_set_bondable((params->auth & 1) != 0);

    for (int i = 0; i < BLE_CONN_MAX_NUM; i++) {
        struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(i);

        if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED) {
            continue;
        }

        err = bt_conn_set_security(conn_data->conn, level);
        if (err != 0) {
            return err;
        }
    }

    return 0;
}


int at_ble_sec_auth_cancel(int idx)
{
	struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);

    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
        return -EINVAL;
    return bt_conn_auth_cancel(conn_data->conn);
}

int at_ble_sec_auth_passkey_confirm(int idx)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);

    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
        return -EINVAL;

    return bt_conn_auth_passkey_confirm(conn_data->conn);
}

int at_ble_sec_auth_pairing_confirm(int idx)
{

    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);

    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
        return -EINVAL;
    return bt_conn_auth_pairing_confirm(conn_data->conn);
}

#define 		PASSKEY_MAX  		0xF423F

int at_ble_sec_auth_passkey(int idx, int passkey)
{

    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);

    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
        return -EINVAL;
    return bt_conn_auth_passkey_entry(conn_data->conn, passkey);
}

int at_ble_sec_start_security(int idx, int level)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);

    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
        return -EINVAL;

    if((bt_conn_get_security(conn_data->conn) >= level) || (at_ble_config->ble_sec_lvl > level))
    {
        return -EINVAL;
    }

    return bt_conn_set_security(conn_data->conn, level);
}

int at_ble_sec_encrypt(int idx, int action)
{
    static const bt_security_t level[] = {
        BT_SECURITY_L1, BT_SECURITY_L2, BT_SECURITY_L2, BT_SECURITY_L3,
    };
    if (action < 0 || action >= ARRAY_SIZE(level)) {
        return -EINVAL;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return -ENOTCONN;
    }
    int err = 0;
    if (action) {
        err = bt_conn_set_security(conn, level[action]);
    }
    bt_conn_unref(conn);
    return err;
}

struct ble_bond_lookup {
    int current;
    int wanted;
    bool found;
    bt_addr_le_t address;
};

static void ble_bond_entry(const struct bt_bond_info *info, void *data)
{
    struct ble_bond_lookup *lookup = data;
    int idx = lookup->current++;
    if (lookup->wanted == -1) {
        const uint8_t *mac = info->addr.a.val;
        at_report_string("+BLEENCDEV:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                         idx, mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
    } else if (idx == lookup->wanted) {
        lookup->address = info->addr;
        lookup->found = true;
    }
}

void at_ble_sec_report_bonds(void)
{
    struct ble_bond_lookup lookup = {.wanted = -1};
    bt_foreach_bond(g_ble_selected_id, ble_bond_entry, &lookup);
}

int at_ble_sec_clear_bonds(int idx)
{
    if (idx == -1) {
        return bt_unpair(g_ble_selected_id, NULL);
    }
    struct ble_bond_lookup lookup = {.wanted = idx};
    bt_foreach_bond(g_ble_selected_id, ble_bond_entry, &lookup);
    return lookup.found ? bt_unpair(g_ble_selected_id, &lookup.address) : -ENOENT;
}

#if defined(CONFIG_BT_FIXED_PASSKEY)
static int g_ble_static_key = -1;

int at_ble_sec_set_static_key(unsigned int key)
{
    int err = bt_passkey_set(key);
    if (!err) {
        g_ble_static_key = key;
    }
    return err;
}

int at_ble_sec_get_static_key(void)
{
    return g_ble_static_key;
}
#endif

static void at_ble_foreach_bond_info_cb(const struct bt_bond_info *info, void *user_data)
{
    char addr[BT_ADDR_LE_STR_LEN];
    struct bt_keys *keys=NULL;
    if(user_data)
        (*(u8_t *)user_data)++;

    bt_addr_le_to_str(&info->addr, addr, sizeof(addr));
    keys = bt_keys_find(BT_KEYS_ALL, 0, &info->addr);
    if (!keys) {
        return;
    }
	at_report_string("+BLESECGETLTKLIST: BONDADDR %s LTK:%s\r\n",addr,bt_hex(keys->ltk.val,BT_SMP_MAX_ENC_KEY_SIZE));
}

void at_ble_get_ltk_list(void)
{
    bt_foreach_bond(0, at_ble_foreach_bond_info_cb, NULL);
}

int at_ble_get_unpair(char *addr, int type)
{
    bt_addr_le_t btaddr;
    btaddr.type =type;
    reverse_bytearray((uint8_t *)addr, btaddr.a.val, 6);
    return bt_unpair(0, &btaddr);
}

#endif

static void ble_write_callback(int conn_idx, int srv_idx, int char_idx, const void *buf, u16_t len)
{
    char *data = at_malloc(BLE_AT_FORMAT_MAX_LEN + len + 2);
    int data_len = 0;
    if (!data) {
        AT_BLE_PRINTF("ble_write_callback malloc failed\r\n");
        return;
    }

    data_len = snprintf(data, BLE_AT_FORMAT_MAX_LEN, "+WRITE:%d,%d,%d,,%d,",
                        conn_idx, srv_idx, char_idx, len);
    memcpy(data + data_len, buf, len);
    data_len += len;
    memcpy(data + data_len, "\r\n", 2);
    data_len += 2;
    AT_CMD_DATA_SEND(data, data_len);

    at_free(data);
}

void ble_dynamic_wr_cb(struct bt_conn *conn,const struct bt_gatt_attr* attr,const u8_t *data, u16_t length)
{
    int srv_idx, char_idx;
    if (find_index_by_attr(attr, &srv_idx, &char_idx) == 0)
        return;
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (conn_data == NULL)
        return;
    if (!ble_spp_receive(conn_data->idx, srv_idx, char_idx, data, length) &&
        at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        ble_write_callback(conn_data->idx, srv_idx, char_idx, data, length);
    }
}
void ble_dynamic_rd_cb(struct bt_conn *conn,const struct bt_gatt_attr* attr,u8_t *data, u16_t *length)
{
    int srv_idx, char_idx;
    if (find_index_by_attr(attr, &srv_idx, &char_idx) == 0)
        return;
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (conn_data == NULL)
        return;

    /* Notify AT host that a remote client issued a read request. */
    if (at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        at_report_string("+BLE:READPERMISSION:%d,%d,%d\r\n", conn_data->idx, srv_idx, char_idx);
    }

    // Initialize length to 0
    *length = 0;

    // Check if read_data buffer exists (only allocated for characteristics with read permission)
    if(g_ble_srv_data[srv_idx].srv_char[char_idx].read_data == NULL)
    {
        AT_BLE_PRINTF("Warning: read_data is NULL for char %d,%d (no read permission or not allocated)\r\n", srv_idx, char_idx);
        return;
    }

    u16_t read_len = g_ble_srv_data[srv_idx].srv_char[char_idx].read_data_len;
    if (read_len > 0) {
        memcpy(data, g_ble_srv_data[srv_idx].srv_char[char_idx].read_data, read_len);
        *length = read_len;
    }
}
int at_ble_set_public_addr(uint8_t *addr)
{
    reverse_bytearray(addr,g_ble_public_addr, 6);

    return  bt_set_local_public_address(g_ble_public_addr);
}

int at_ble_get_public_addr(uint8_t *addr)
{
    bt_addr_le_t bt_addr;
    bt_get_local_public_address(&bt_addr);
    memcpy(addr,bt_addr.a.val, 6);
    memcpy(g_ble_public_addr,bt_addr.a.val, 6);
    return 0;
}

int at_ble_select_addr(int type, const uint8_t *address)
{
    if (!at_ble_host_ready() || at_ble_adv_is_active() ||
        atomic_test_bit(bt_dev.flags, BT_DEV_EXPLICIT_SCAN) || le_check_valid_conn()) {
        return -EBUSY;
    }
    if (type == BT_ADDR_LE_PUBLIC) {
        bt_addr_le_t public_address;
        bt_get_local_public_address(&public_address);
        bt_dev.id_addr[BT_ID_DEFAULT] = public_address;
        at_ble_config->use_static_random_addr = false;
        at_ble_config->adv_param.own_addr_type = BT_ADDR_LE_PUBLIC;
        at_ble_config->scan_param.own_addr_type = BT_ADDR_LE_PUBLIC;
        return 0;
    }

    bt_addr_le_t random_address = { .type = BT_ADDR_LE_RANDOM };
    if (address) {
        for (size_t i = 0; i < sizeof(random_address.a.val); i++) {
            random_address.a.val[i] = address[sizeof(random_address.a.val) - 1 - i];
        }
        uint8_t first = address[0] & 0x3f;
        bool all_zero = first == 0;
        bool all_one = first == 0x3f;
        for (size_t i = 1; i < sizeof(random_address.a.val); i++) {
            all_zero &= address[i] == 0;
            all_one &= address[i] == 0xff;
        }
        if (!BT_ADDR_IS_STATIC(&random_address.a) || all_zero || all_one) {
            return -EINVAL;
        }
    } else {
        int ret = bt_addr_le_create_static(&random_address);
        if (ret) {
            return ret;
        }
    }
    return at_ble_set_static_addr(&random_address);
}

int at_ble_set_random_addr(uint8_t *addr)
{
    //do nothing, default is random address
    return 0;
}

int at_ble_set_static_addr(const bt_addr_le_t *addr)
{
	if (!addr) {
		return -EINVAL;
	}

	int err = bt_set_local_random_address(addr);
	if (err) {
		return err;
	}

	at_ble_config->use_static_random_addr = true;
	at_ble_config->adv_param.own_addr_type = BT_ADDR_LE_RANDOM;

	if (at_ble_config->scan_param.own_addr_type == 0) {
		at_ble_config->scan_param.own_addr_type = 1;
		AT_BLE_PRINTF("Auto-updated scan own_addr_type to 1 (Random Address)\r\n");
	}

	return 0;
}

int at_ble_get_static_addr(bt_addr_le_t *addr)
{
	if (!addr) {
		return -EINVAL;
	}

	bt_get_local_ramdon_address(addr);

	return 0;
}

int at_ble_set_tx_power(int power)
{
    int err = bt_set_tx_pwr((int8_t)power);

    if(err){
        AT_BLE_PRINTF("ble_set_tx_pwr, Fail to set tx power (err %d)\r\n", err);
        return err;
    }
    else{
        AT_BLE_PRINTF("ble_set_tx_pwr, Set tx power successfully\r\n");
        g_ble_tx_power = power;
        return 0;
    }
}

int at_ble_get_tx_power(void)
{
    struct wl_cfg_t * rfparam = NULL;

    if (g_ble_tx_power != -255) {
        return g_ble_tx_power;
    } else {
        rfparam = rfparam_cfg_get();
        if (rfparam == NULL)
            return 0;

        return rfparam->param.pwrtarget.pwr_ble;
    }
}

static TimerHandle_t ble_scan_timer;
static struct k_work ble_scan_stop_work;
static SemaphoreHandle_t ble_scan_lock;
static uint64_t ble_scan_deadline_ms;
static struct ble_scan_filter ble_scan_filter;

static bool ble_scan_ad_matches(const struct ble_scan_filter *filter, const uint8_t *data, size_t len)
{
    while (len >= 2 && data[0] && data[0] < len) {
        uint8_t type = data[1];
        uint8_t field_len = data[0] - 1;
        const uint8_t *field = data + 2;
        if (filter->type == BLE_SCAN_FILTER_NAME &&
            (type == BT_DATA_NAME_SHORTENED || type == BT_DATA_NAME_COMPLETE) &&
            field_len >= filter->len && !memcmp(field, filter->data, filter->len)) {
            return true;
        }
        if (filter->type == BLE_SCAN_FILTER_UUID) {
            uint8_t list_type = filter->len == 2 ? BT_DATA_UUID16_SOME :
                                filter->len == 4 ? BT_DATA_UUID32_SOME : BT_DATA_UUID128_SOME;
            uint8_t svc_type = filter->len == 2 ? BT_DATA_SVC_DATA16 :
                               filter->len == 4 ? BT_DATA_SVC_DATA32 : BT_DATA_SVC_DATA128;
            if (type == list_type || type == list_type + 1) {
                for (size_t i = 0; i + filter->len <= field_len; i += filter->len) {
                    if (!memcmp(field + i, filter->data, filter->len)) {
                        return true;
                    }
                }
            } else if (type == svc_type && field_len >= filter->len &&
                       !memcmp(field, filter->data, filter->len)) {
                return true;
            }
        }
        len -= data[0] + 1;
        data += data[0] + 1;
    }
    return false;
}

static void ble_device_found(const bt_addr_le_t *addr, s8_t rssi, u8_t evtype, struct net_buf_simple *buf)
{
    uint8_t ble_addr[6];

    taskENTER_CRITICAL();
    ble_scan_callback_t callback = g_ble_scan_callback;
    struct ble_scan_filter filter = ble_scan_filter;
    taskEXIT_CRITICAL();

    if (!callback) {
        return;
    }
    for (size_t i = 0; i < sizeof(ble_addr); i++) {
        ble_addr[i] = addr->a.val[sizeof(ble_addr) - 1 - i];
    }
    if (filter.type == BLE_SCAN_FILTER_NONE ||
        (filter.type == BLE_SCAN_FILTER_MAC && !memcmp(ble_addr, filter.data, filter.len)) ||
        (filter.type == BLE_SCAN_FILTER_RSSI && rssi >= filter.min_rssi) ||
        ((filter.type == BLE_SCAN_FILTER_NAME || filter.type == BLE_SCAN_FILTER_UUID) &&
         ble_scan_ad_matches(&filter, buf->data, buf->len))) {
        callback(addr->type, ble_addr, rssi, evtype, buf->data, buf->len);
    }
}

static void ble_scan_finish(struct k_work *work)
{
    (void)work;
    xSemaphoreTake(ble_scan_lock, portMAX_DELAY);
    uint64_t now = at_current_ms_get();
    if (ble_scan_deadline_ms && now >= ble_scan_deadline_ms) {
        ble_scan_deadline_ms = 0;
        g_ble_scan_callback = NULL;
        if (bt_le_scan_stop() == 0) {
            at_report_string("+BLESCANDONE\r\n");
        }
    } else if (ble_scan_deadline_ms) {
        /* A stale work item or tick rounding can wake this worker early. */
        uint64_t remaining = ble_scan_deadline_ms - now;
        TickType_t ticks = (remaining * configTICK_RATE_HZ + 999) / 1000;
        xTimerChangePeriod(ble_scan_timer, ticks, portMAX_DELAY);
    }
    xSemaphoreGive(ble_scan_lock);
}

static void ble_scan_timeout(TimerHandle_t timer)
{
    (void)timer;
    /* Stopping the scan sends a synchronous HCI command. */
    k_work_submit(&ble_scan_stop_work);
}

int at_ble_scan_start(ble_scan_callback_t cb, uint32_t duration_seconds, const struct ble_scan_filter *filter)
{
    struct bt_le_scan_param scan_param;

    uint64_t duration_ticks = (uint64_t)duration_seconds * configTICK_RATE_HZ;
    if (duration_ticks >= portMAX_DELAY) {
        return -EINVAL;
    }
    if (!ble_scan_lock) {
        ble_scan_lock = xSemaphoreCreateMutex();
        if (!ble_scan_lock) {
            return -ENOMEM;
        }
    }
    if (duration_ticks && !ble_scan_timer) {
        k_work_init(&ble_scan_stop_work, ble_scan_finish);
        ble_scan_timer = xTimerCreate("BLE scan", 1, pdFALSE, NULL, ble_scan_timeout);
        if (!ble_scan_timer) {
            return -ENOMEM;
        }
    }
    xSemaphoreTake(ble_scan_lock, portMAX_DELAY);
    scan_param.type = at_ble_config->scan_param.scan_type;
    scan_param.filter_dup = filter->duplicates ? BT_LE_SCAN_FILTER_DUPLICATE : 0;
    if (at_ble_config->scan_param.filter_policy & 1) {
        scan_param.filter_dup |= BT_LE_SCAN_FILTER_WHITELIST;
    }
    scan_param.interval = at_ble_config->scan_param.scan_interval;
    scan_param.window = at_ble_config->scan_param.scan_window;

    int err = bt_le_scan_start(&scan_param, ble_device_found);
    if (!err) {
        taskENTER_CRITICAL();
        ble_scan_filter = *filter;
        g_ble_scan_callback = cb;
        taskEXIT_CRITICAL();
        if (duration_ticks) {
            ble_scan_deadline_ms = at_current_ms_get() + (uint64_t)duration_seconds * 1000;
            if (xTimerChangePeriod(ble_scan_timer, (TickType_t)duration_ticks, 0) != pdPASS) {
                ble_scan_deadline_ms = 0;
                g_ble_scan_callback = NULL;
                bt_le_scan_stop();
                err = -EAGAIN;
            }
        }
    }
    xSemaphoreGive(ble_scan_lock);
    return err;
}

int at_ble_scan_stop(void)
{
    if (!ble_scan_lock) {
        return -EALREADY;
    }
    xSemaphoreTake(ble_scan_lock, portMAX_DELAY);
    ble_scan_deadline_ms = 0;
    if (ble_scan_timer) {
        xTimerStop(ble_scan_timer, 0);
    }
    g_ble_scan_callback = NULL;
    int err = bt_le_scan_stop();
    xSemaphoreGive(ble_scan_lock);
    return err;
}

static int parse_ble_ad_data(const uint8_t *raw_data, size_t raw_data_len, struct bt_data *data)
{
    int count = 0;

    while (raw_data_len && raw_data[0]) {
        uint8_t field_len = raw_data[0];
        if (field_len >= raw_data_len) {
            return -EINVAL;
        }
        data[count++] = (struct bt_data)BT_DATA(raw_data[1], raw_data + 2, field_len - 1);
        raw_data += field_len + 1;
        raw_data_len -= field_len + 1;
    }
    return count;
}

int at_ble_adv_start(void)
{
#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (at_ble_ota_active()) {
        return -EBUSY;
    }
#endif
    const ble_adv_param *cfg = &at_ble_config->adv_param;
    struct bt_le_adv_param param = {
        .id = g_ble_selected_id,
        .options = BT_LE_ADV_OPT_ONE_TIME | BT_LE_ADV_OPT_USE_IDENTITY,
        .interval_min = cfg->adv_int_min,
        .interval_max = cfg->adv_int_max,
    };
    struct bt_data ad[BLE_ADV_DATA_MAX_LEN / 2];
    struct bt_data sd[BLE_ADV_DATA_MAX_LEN / 2];

    if (cfg->own_addr_type != bt_dev.id_addr[param.id].type) {
        return -EADDRNOTAVAIL;
    }
    if (set_adv_channel_map(cfg->channel_map) != 0) {
        return -EINVAL;
    }

    if (cfg->adv_filter_policy & 1) {
        param.options |= BT_LE_ADV_OPT_FILTER_SCAN_REQ;
    }
    if (cfg->adv_filter_policy & 2) {
        param.options |= BT_LE_ADV_OPT_FILTER_CONN;
    }

    if (cfg->adv_type == 0 || cfg->adv_type == 1 || cfg->adv_type == 4) {
        param.options |= BT_LE_ADV_OPT_CONNECTABLE;
    }
    if (cfg->adv_type == 4) {
        param.options |= BT_LE_ADV_OPT_DIR_MODE_LOW_DUTY;
    }
    if (cfg->adv_type == 1 || cfg->adv_type == 4) {
        const bt_addr_le_t peer = { .type = cfg->peer_addr_type,
                                    .a = { .val = { cfg->peer_addr[5], cfg->peer_addr[4],
                                                   cfg->peer_addr[3], cfg->peer_addr[2],
                                                   cfg->peer_addr[1], cfg->peer_addr[0] } } };
        if (bt_conn_get_remote_dev_info(NULL, BT_CONN_TYPE_LE) >= CONFIG_BT_MAX_CONN) {
            return -ENOMEM;
        }
        return bt_le_adv_start_internal(&param, NULL, 0, NULL, 0, &peer);
    }

    int ad_count = parse_ble_ad_data(at_ble_config->adv_data.data, at_ble_config->adv_data.len, ad);
    int sd_count = parse_ble_ad_data(at_ble_config->scan_rsp_data.data, at_ble_config->scan_rsp_data.len, sd);
    if (ad_count < 0 || sd_count < 0) {
        return -EINVAL;
    }
    struct bt_data *scan_response = cfg->adv_type == 3 ? NULL : sd;
    if (!scan_response) {
        sd_count = 0;
    }

    return bt_le_adv_start(&param, ad, ad_count, scan_response, sd_count);
}

int at_ble_adv_stop(void)
{
#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (at_ble_ota_active()) {
        return -EBUSY;
    }
#endif
    return bt_le_adv_stop();
}

bool at_ble_adv_is_active(void)
{
    return atomic_test_bit(bt_dev.flags, BT_DEV_ADVERTISING);
}

int at_ble_is_valid_conn_idx(int idx)
{
    if (idx < 0 || idx >= BLE_CONN_MAX_NUM)
        return 0;

    return 1;
}

int at_ble_get_idx_by_conn(struct bt_conn *conn)
{
    for (int i = 0; i < BLE_CONN_MAX_NUM; i++)
    {

        struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(i);

        if(conn_data == NULL)
            continue;

        if (conn_data->conn != NULL)
        {
            if(conn==conn_data->conn)
            {
                return i;
            }
        }

    }
    return -1;
}

int at_ble_is_connected(int idx)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (!conn_data)
        return 0;

    if (conn_data->state == BLE_CONN_STATE_CONNECTED)
        return 1;
    else
        return 0;
}


int at_ble_conn(int idx, uint8_t *addr, int addr_type, int timeout)
{
    bt_addr_le_t ble_addr;
    struct bt_conn *conn;
    struct bt_le_conn_param param = {
        .interval_min =  BT_GAP_INIT_CONN_INT_MIN,
        .interval_max =  BT_GAP_INIT_CONN_INT_MAX,
        .latency = 0,
        .timeout = 400,
    };

    if (!at_ble_is_valid_conn_idx(idx)) {
        return -EINVAL;
    }
    struct ble_conn_data *conn_data = &g_ble_conn_data[idx];
    ble_addr.type = addr_type;
    ble_addr_trans(addr, ble_addr.a.val);

    /* Reserve this index before the Host can receive a peripheral connection. */
    taskENTER_CRITICAL();
    if (conn_data->valid) {
        taskEXIT_CRITICAL();
        return -EINVAL;
    }
    ble_conn_data_set(idx, BT_CONN_ROLE_MASTER, ble_addr.a.val, addr_type, NULL,
                      param.interval_min, param.interval_max, 0, BLE_CONN_STATE_CONNCTING);
    taskEXIT_CRITICAL();

    uint64_t start_time = at_current_ms_get();
    /* The Bouffalo Host releases its creation reference in the connection callbacks. */
    conn = bt_conn_create_le(&ble_addr, &param);
    taskENTER_CRITICAL();
    if (!conn || ble_conn_data_get_by_conn(conn) || conn->role != BT_CONN_ROLE_MASTER) {
        conn_data->valid = 0;
        taskEXIT_CRITICAL();
        return -EIO;
    }
    bt_conn_ref(conn);
    conn_data->conn = conn;
    taskEXIT_CRITICAL();

    bool connected;
    for (;;) {
        bool timed_out = at_current_ms_get() - start_time >= (uint64_t)timeout * 1000;
        taskENTER_CRITICAL();
        connected = conn->state == BT_CONN_CONNECTED &&
                    conn_data->valid && conn_data->conn == conn;
        if (connected) {
            conn_data->state = BLE_CONN_STATE_CONNECTED;
            conn_data->cur_interval = conn->le.interval;
            conn_data->latency = conn->le.latency;
            conn_data->timeout = conn->le.timeout;
            taskEXIT_CRITICAL();
            break;
        }
        if (conn->state == BT_CONN_DISCONNECTED || timed_out || conn_data->conn != conn) {
            if (conn_data->conn == conn) {
                conn_data->conn = NULL;
                conn_data->valid = 0;
            }
            taskEXIT_CRITICAL();
            bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
            break;
        }
        taskEXIT_CRITICAL();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    bt_conn_unref(conn);

    if (at_ble_link_state_report_enabled()) {
        if (connected) {
            at_report_string("+BLECONN:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                             idx, addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
        } else {
            at_report_string("+BLECONN:%d,-1\r\n", idx);
        }
    }
    return connected;
}

int at_ble_conn_get_addr(int idx, uint8_t *addr)
{
    int found = 0;
    taskENTER_CRITICAL();
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data && conn_data->state == BLE_CONN_STATE_CONNECTED) {
        memcpy(addr, conn_data->addr, 6);
        found = 1;
    }
    taskEXIT_CRITICAL();
    return found;
}
int at_ble_conn_get_param(int idx, int *min_interval, int *max_interval, int *cur_interval, int *latency, int *timeout)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (!conn_data)
        return 0;

     if (conn_data->state != BLE_CONN_STATE_CONNECTED)
        return 0;

     *min_interval = conn_data->min_interval;
     *max_interval = conn_data->max_interval;
     *cur_interval = conn_data->cur_interval;
     *latency = conn_data->latency;
     *timeout = conn_data->timeout;
     return 1;
}

int at_ble_conn_update_param(int idx, int min_interval, int max_interval, int latency, int timeout)
{
    struct bt_le_conn_param param;
    int err = 0;
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (!conn_data)
        return 0;

    conn_data->min_interval = min_interval;
    conn_data->max_interval = max_interval;

    param.interval_min = min_interval;
    param.interval_max = max_interval;
    param.latency = latency;
    param.timeout = timeout;

    err = bt_conn_le_param_update(conn_data->conn, &param);
    if (err) {
        AT_BLE_PRINTF("conn update failed (err %d)\r\n", err);
        return err;
    } else {
        AT_BLE_PRINTF("conn update initiated\r\n");
        return 0;
    }
}

int at_ble_disconn(int idx)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (!conn_data)
        return 0;

    if(!conn_data->conn){
        AT_BLE_PRINTF("Not connected\r\n");
        return 0;
    }

    if (bt_conn_disconnect(conn_data->conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN)) {
        AT_BLE_PRINTF("Disconnection failed\r\n");
        return 0;
    } else {
        AT_BLE_PRINTF("Disconnect successfully\r\n");
    }

    return 1;
}

int at_ble_conn_update_datalen(int idx, int data_len, int time)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (!conn_data)
        return 1;

    int ret = bt_le_set_data_len(conn_data->conn, data_len, time);
    if(ret == 0)
    {
        AT_BLE_PRINTF("ble set data length success.");
        return 0;
    }
    else
    {
        AT_BLE_PRINTF("ble set data length failure, err: %d\n", ret);
        return ret;
    }
}

static struct bt_conn *ble_conn_ref_by_idx(int idx)
{
    struct bt_conn *conn = NULL;

    taskENTER_CRITICAL();
    struct ble_conn_data *conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data && conn_data->state == BLE_CONN_STATE_CONNECTED && conn_data->conn) {
        conn = bt_conn_ref(conn_data->conn);
    }
    taskEXIT_CRITICAL();
    return conn;
}

int at_ble_conn_read_rssi(int idx, int8_t *rssi)
{
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    uint16_t handle;
    int err;

    if (!conn) {
        return -ENOTCONN;
    }

    err = bt_hci_get_conn_handle(conn, &handle);
    if (!err) {
        err = bt_le_read_rssi(handle, rssi);
    }
    bt_conn_unref(conn);
    return err;
}

static void exchange_func(struct bt_conn *conn, u8_t err,
			  struct bt_gatt_exchange_params *params)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return;

	AT_BLE_PRINTF("Exchange %s MTU Size =%d \r\n", err == 0U ? "successful" : "failed", bt_gatt_get_mtu(conn));
    if (err == 0U && at_get_work_mode() != AT_WORK_MODE_THROUGHPUT) {
        at_report_string("+BLE:MTUSIZE:%d,%d\r\n",conn_data->idx,bt_gatt_get_mtu(conn));
    }
}

static struct bt_gatt_exchange_params exchange_params[CONFIG_BT_MAX_CONN];
#if defined(BFLB_BLE_SET_LOCAL_ATT_MTU_SIZE)
static volatile uint16_t saved_local_mtu;

static void ble_restore_local_mtu(void)
{
    bt_gatt_set_mtu(saved_local_mtu);
    saved_local_mtu = 0;
}
#endif

int at_ble_conn_get_mtu(int idx, int *mtu_size)
{
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn)
        return 0;

    *mtu_size = bt_gatt_get_mtu(conn);
    bt_conn_unref(conn);
    return *mtu_size != 0;
}

#if defined(BFLB_BLE_SET_LOCAL_ATT_MTU_SIZE)
static void configure_mtu_complete(struct bt_conn *conn, u8_t err,
                                   struct bt_gatt_exchange_params *params)
{
    ble_restore_local_mtu();
    if (conn) {
        AT_BLE_PRINTF("Exchange %s MTU Size =%d\r\n", err ? "failed" : "successful", bt_gatt_get_mtu(conn));
    }
}
#endif

static int ble_conn_exchange_mtu(int idx, uint16_t mtu)
{
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn)
        return 0;

    struct bt_gatt_exchange_params *params = &exchange_params[bt_conn_index(conn)];
    int err = -EBUSY;
    if (params->_req.func) {
        bt_conn_unref(conn);
        return 0;
    }

    params->func = exchange_func;
#if defined(BFLB_BLE_SET_LOCAL_ATT_MTU_SIZE)
    if (saved_local_mtu ||
        (mtu && (mtu > BT_ATT_MTU || bt_conn_get_remote_dev_info(NULL, BT_CONN_TYPE_LE) != 1))) {
        bt_conn_unref(conn);
        return 0;
    }
    if (mtu) {
        /* The SDK's MTU response uses its global local MTU. Restore it on completion. */
        saved_local_mtu = bt_att_get_local_mtu();
        bt_gatt_set_mtu(mtu);
        params->func = configure_mtu_complete;
    }
#else
    if (mtu) {
        bt_conn_unref(conn);
        return 0;
    }
#endif
    err = bt_gatt_exchange_mtu(conn, params);
#if defined(BFLB_BLE_SET_LOCAL_ATT_MTU_SIZE)
    if (err && mtu) {
        ble_restore_local_mtu();
    }
#endif
    bt_conn_unref(conn);
    return err == 0;
}

int at_ble_conn_update_mtu(int idx)
{
    return ble_conn_exchange_mtu(idx, 0);
}

int at_ble_conn_configure_mtu(int idx, uint16_t mtu)
{
    return ble_conn_exchange_mtu(idx, mtu);
}

static int at_ble_srv_idx_is_valid(int idx)
{
    if (idx < 0 || idx >= BLE_SRV_MAX_NUM)
        return 0;
    else
        return 1;
}

struct ble_default_value {
    uint8_t *data;
    uint16_t capacity;
    uint16_t length;
};

static void ble_default_report_write(const struct bt_gatt_attr *attr, int idx, const void *data, uint16_t length);

static ssize_t ble_default_attr_read(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                     void *buf, uint16_t len, uint16_t offset)
{
    const struct ble_default_value *value = attr->user_data;
    ssize_t result = bt_gatt_attr_read(conn, attr, buf, len, offset, value->data, value->length);

    if (result >= 0 && offset == 0 && at_get_work_mode() == AT_WORK_MODE_CMD) {
        int idx = at_ble_get_idx_by_conn(conn);
        if (idx >= 0) {
            const uint8_t *addr = bt_conn_get_dst(conn)->a.val;
            at_report_string("+READ:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
                             idx, addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
        }
    }
    return result;
}

static bool ble_default_report_ccc_write(struct bt_conn *conn, const struct bt_gatt_attr *attr, uint16_t value)
{
    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        uint8_t data[2];
        sys_put_le16(value, data);
        ble_default_report_write(attr, idx, data, sizeof(data));
    }
    return true;
}

static ssize_t ble_default_attr_write(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                      const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
    struct ble_default_value *value = attr->user_data;
    if (offset > value->capacity) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    if (len > value->capacity - offset) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }
    if (flags & BT_GATT_WRITE_FLAG_PREPARE) {
        return 0;
    }
    memcpy(value->data + offset, buf, len);
    value->length = offset + len;

    int idx = at_ble_get_idx_by_conn(conn);
    if (idx >= 0) {
        ble_default_report_write(attr, idx, buf, len);
    }
    return len;
}

#define BLE_DEFAULT_VALUE(_size, _length, _first) \
    (&(struct ble_default_value){ .data = (uint8_t[_size]){ _first }, .capacity = (_size), .length = (_length) })
#define BLE_DEFAULT_CHARACTERISTIC(_uuid, _props, _perm, _size, _len, _first) \
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(_uuid), _props, _perm, ble_default_attr_read, \
                           ble_default_attr_write, BLE_DEFAULT_VALUE(_size, _len, _first))
#define BLE_DEFAULT_DESCRIPTION(_perm, _size, _len, _first) \
    BT_GATT_DESCRIPTOR(BT_UUID_DECLARE_16(0x2901), _perm, ble_default_attr_read, \
                       ble_default_attr_write, BLE_DEFAULT_VALUE(_size, _len, _first))

static struct bt_gatt_attr g_ble_default_a002_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_16(0xa002)),
    BLE_DEFAULT_CHARACTERISTIC(0xc300, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, 1, 1, '0'),
    BLE_DEFAULT_CHARACTERISTIC(0xc301, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, 512, 512, 0),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ | BT_GATT_PERM_WRITE | BT_GATT_PERM_PREPARE_WRITE, 512, 512, 0),
    BLE_DEFAULT_CHARACTERISTIC(0xc302, BT_GATT_CHRC_WRITE, BT_GATT_PERM_WRITE, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ, 1, 1, 1),
    BLE_DEFAULT_CHARACTERISTIC(0xc303, BT_GATT_CHRC_WRITE_WITHOUT_RESP, BT_GATT_PERM_WRITE, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_WRITE, 1, 1, '0'),
    BLE_DEFAULT_CHARACTERISTIC(0xc304, BT_GATT_CHRC_WRITE, BT_GATT_PERM_WRITE | BT_GATT_PERM_PREPARE_WRITE, 512, 512, 0),
    BLE_DEFAULT_CHARACTERISTIC(0xc305, BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_READ, 1, 1, 0),
    BT_GATT_CCC_MANAGED((&(struct _bt_gatt_ccc)BT_GATT_CCC_INITIALIZER(NULL, ble_default_report_ccc_write, NULL)),
                        BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
    BLE_DEFAULT_CHARACTERISTIC(0xc306, BT_GATT_CHRC_INDICATE, BT_GATT_PERM_READ, 1, 1, 0),
    BT_GATT_CCC_MANAGED((&(struct _bt_gatt_ccc)BT_GATT_CCC_INITIALIZER(NULL, ble_default_report_ccc_write, NULL)),
                        BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
    BLE_DEFAULT_CHARACTERISTIC(0xc307, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, 256, 1, '0'),
};

static struct bt_gatt_attr g_ble_default_a003_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_16(0xa003)),
    BLE_DEFAULT_CHARACTERISTIC(0xc400, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, 1, 1, '0'),
    BLE_DEFAULT_CHARACTERISTIC(0xc401, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, 1, 1, '0'),
    BLE_DEFAULT_DESCRIPTION(BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, 256, 1, '0'),
};

static struct bt_gatt_service g_ble_default_services[] = {
    BT_GATT_SERVICE(g_ble_default_a002_attrs),
    BT_GATT_SERVICE(g_ble_default_a003_attrs),
};
static bool g_ble_default_started[ARRAY_SIZE(g_ble_default_services)];

bool at_ble_gatts_default_active(void)
{
    return g_ble_default_gatts_created;
}

static const struct bt_gatt_attr *ble_default_attr(int srv_idx, int char_idx, int desc_idx)
{
    if (!g_ble_default_gatts_created || srv_idx < 1 || srv_idx > ARRAY_SIZE(g_ble_default_services) ||
        char_idx < 1 || desc_idx < 0) {
        return NULL;
    }
    const struct bt_gatt_service *service = &g_ble_default_services[srv_idx - 1];
    int characteristic = 0;
    int descriptor = 0;
    for (size_t i = 1; i < service->attr_count; i++) {
        const struct bt_gatt_attr *attr = &service->attrs[i];
        if (!bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CHRC)) {
            characteristic++;
            descriptor = 0;
            attr = &service->attrs[++i];
        } else {
            descriptor++;
        }
        if (characteristic == char_idx && descriptor == desc_idx) {
            return attr;
        }
    }
    return NULL;
}

int at_ble_gatts_default_value(int srv_idx, int char_idx, int desc_idx, const void *data, size_t len)
{
    const struct bt_gatt_attr *attr = ble_default_attr(srv_idx, char_idx, desc_idx);
    if (!attr || attr->read != ble_default_attr_read) {
        return -EINVAL;
    }
    struct ble_default_value *value = attr->user_data;
    if (len > value->capacity) {
        return -EINVAL;
    }
    if (data) {
        taskENTER_CRITICAL();
        memcpy(value->data, data, len);
        value->length = len;
        taskEXIT_CRITICAL();
    }
    return 0;
}

bool at_ble_gatts_create_default(void)
{
    if (g_ble_default_gatts_created) {
        return false;
    }
    for (int i = 0; i < BLE_CONN_MAX_NUM; i++) {
        if (at_ble_is_connected(i)) {
            return false;
        }
    }
    g_ble_default_gatts_created = true;
    return true;
}

int at_ble_gatts_default_set_started(int srv_idx, bool started)
{
    if (!g_ble_default_gatts_created || srv_idx < 0 || srv_idx > ARRAY_SIZE(g_ble_default_services)) {
        return -EINVAL;
    }
    for (size_t i = 0; i < ARRAY_SIZE(g_ble_default_services); i++) {
        if ((srv_idx && srv_idx != i + 1) || g_ble_default_started[i] == started) {
            continue;
        }
        int err = started ? bt_gatt_service_register(&g_ble_default_services[i]) :
                            bt_gatt_service_unregister(&g_ble_default_services[i]);
        if (err) {
            return err;
        }
        g_ble_default_started[i] = started;
    }
    return 0;
}

bool at_ble_gatts_default_report(bool characteristics)
{
    if (!g_ble_default_gatts_created) {
        return false;
    }
    for (size_t i = 0; i < ARRAY_SIZE(g_ble_default_services); i++) {
        const struct bt_gatt_service *service = &g_ble_default_services[i];
        if (!characteristics) {
            at_report_string("+BLEGATTSSRV:%u,%u,0x%04x,1\r\n",
                             i + 1, g_ble_default_started[i], BT_UUID_16(service->attrs[0].user_data)->val);
            continue;
        }
        unsigned int characteristic = 0;
        unsigned int descriptor = 0;
        for (size_t j = 1; j < service->attr_count; j++) {
            const struct bt_gatt_attr *attr = &service->attrs[j];
            if (!bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CHRC)) {
                const struct bt_gatt_chrc *decl = attr->user_data;
                at_report_string("+BLEGATTSCHAR:\"char\",%u,%u,0x%04x,0x%02x\r\n",
                                 i + 1, ++characteristic, BT_UUID_16(decl->uuid)->val, decl->properties);
                descriptor = 0;
                j++;
            } else {
                at_report_string("+BLEGATTSCHAR:\"desc\",%u,%u,%u,0x%04x\r\n",
                                 i + 1, characteristic, ++descriptor, BT_UUID_16(attr->uuid)->val);
            }
        }
    }
    return true;
}

static void ble_default_report_write(const struct bt_gatt_attr *written, int idx, const void *data, uint16_t length)
{
    for (size_t i = 0; i < ARRAY_SIZE(g_ble_default_services); i++) {
        const struct bt_gatt_service *service = &g_ble_default_services[i];
        unsigned int characteristic = 0;
        unsigned int descriptor = 0;
        for (size_t j = 1; j < service->attr_count; j++) {
            const struct bt_gatt_attr *attr = &service->attrs[j];
            if (!bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CHRC)) {
                characteristic++;
                descriptor = 0;
                attr = &service->attrs[++j];
            } else {
                descriptor++;
            }
            if (attr == written) {
                if (at_get_work_mode() == AT_WORK_MODE_THROUGHPUT) {
                    if (!descriptor) {
                        ble_spp_receive(idx, i + 1, characteristic, data, length);
                    } else if (at_base_config->sysmsg_cfg.bit.link_state_msg &&
                               !bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CCC)) {
                        at_report_string("+WRITE:%d\r\n", idx);
                    }
                    return;
                }
                uint8_t message[BLE_AT_FORMAT_MAX_LEN + BLE_GATT_ATTR_VALUE_MAX_LEN];
                int header = descriptor ?
                    snprintf((char *)message, BLE_AT_FORMAT_MAX_LEN, "+WRITE:%d,%u,%u,%u,%u,",
                             idx, i + 1, characteristic, descriptor, length) :
                    snprintf((char *)message, BLE_AT_FORMAT_MAX_LEN, "+WRITE:%d,%u,%u,,%u,",
                             idx, i + 1, characteristic, length);
                if (header > 0 && header < BLE_AT_FORMAT_MAX_LEN - 2) {
                    memcpy(message + header, data, length);
                    memcpy(message + header + length, "\r\n", 2);
                    AT_CMD_DATA_SEND(message, header + length + 2);
                }
                return;
            }
        }
    }
}

static int at_ble_char_idx_is_valid(int idx)
{
    if (idx < 0 || idx >= BLE_CHAR_MAX_NUM)
        return 0;
    else
        return 1;
}

int at_ble_gatts_service_get(int srv_idx, uint8_t *srv_uuid, uint8_t *srv_type,uint8_t *uuid_type)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].uuid_type == BT_UUID_TYPE_128)
        ble_uuid_trans(g_ble_srv_data[srv_idx].srv_uuid.val, srv_uuid);
    if (g_ble_srv_data[srv_idx].uuid_type == BT_UUID_TYPE_16)
        ble_uuid_16_trans_get(g_ble_srv_data[srv_idx].srv_uuid_16.val, srv_uuid);
    *srv_type = g_ble_srv_data[srv_idx].srv_type;
    *uuid_type = g_ble_srv_data[srv_idx].uuid_type;
    return 1;
}

int at_ble_gatts_service_set(int srv_idx, uint8_t *srv_uuid, uint8_t srv_type,uint8_t uuid_type)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    if (g_ble_srv_data[srv_idx].valid == 1)
        return 0;
	// TODO
    /*if (check_uuid_is_unique)
        return 0;*/

    if(uuid_type == BT_UUID_TYPE_16)
    {
        g_ble_srv_data[srv_idx].uuid_type = BT_UUID_TYPE_16;
        g_ble_srv_data[srv_idx].srv_uuid_16.uuid.type = BT_UUID_TYPE_16;
        ble_uuid_16_trans_set(srv_uuid, &g_ble_srv_data[srv_idx].srv_uuid_16.val);
    }
    else
    {
        g_ble_srv_data[srv_idx].uuid_type = BT_UUID_TYPE_128;
        g_ble_srv_data[srv_idx].srv_uuid.uuid.type = BT_UUID_TYPE_128;
        ble_uuid_trans(srv_uuid, g_ble_srv_data[srv_idx].srv_uuid.val);
    }
    g_ble_srv_data[srv_idx].srv_type = srv_type;
    g_ble_srv_data[srv_idx].valid = 1;
    return 1;
}

int at_ble_gatts_service_del(int srv_idx)
{
    int i;

    CHECK_BLE_SRV_IDX_VALID(srv_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;

    g_ble_srv_data[srv_idx].valid = 0;
    memset(&g_ble_srv_data[srv_idx].srv_uuid, 0, sizeof(g_ble_srv_data[srv_idx].srv_uuid));
    memset(&g_ble_srv_data[srv_idx].srv_uuid_16, 0, sizeof(g_ble_srv_data[srv_idx].srv_uuid_16));
    g_ble_srv_data[srv_idx].srv_type = 0;
    g_ble_srv_data[srv_idx].uuid_type = 0;
    for (i = 0; i < BLE_CHAR_MAX_NUM; i++) {
        g_ble_srv_data[srv_idx].srv_char[i].valid = 0;
        memset(&g_ble_srv_data[srv_idx].srv_char[i].char_uuid, 0, sizeof(g_ble_srv_data[srv_idx].srv_char[i].char_uuid));
        memset(&g_ble_srv_data[srv_idx].srv_char[i].char_uuid_16, 0, sizeof(g_ble_srv_data[srv_idx].srv_char[i].char_uuid_16));
        g_ble_srv_data[srv_idx].srv_char[i].char_prop = 0;
        g_ble_srv_data[srv_idx].srv_char[i].char_perm = 0;
        g_ble_srv_data[srv_idx].srv_char[i].uuid_type = 0;
        g_ble_srv_data[srv_idx].srv_char[i].attr = NULL;
        if (g_ble_srv_data[srv_idx].srv_char[i].read_data != NULL) {
            at_free(g_ble_srv_data[srv_idx].srv_char[i].read_data);
            g_ble_srv_data[srv_idx].srv_char[i].read_data = NULL;
        }
        g_ble_srv_data[srv_idx].srv_char[i].read_data_len = 0;
    }

    return 1;
}

int at_ble_gatts_service_char_get(int srv_idx, int char_idx, uint8_t *char_uuid, uint32_t *char_prop,uint32_t *char_perm,uint8_t *uuidtype)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    CHECK_BLE_CHAR_IDX_VALID(char_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type == BT_UUID_TYPE_16)
        ble_uuid_16_trans_get(g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid_16.val, char_uuid);
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type == BT_UUID_TYPE_128)
        ble_uuid_trans(g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid.val, char_uuid);
    *char_prop = g_ble_srv_data[srv_idx].srv_char[char_idx].char_prop;
    *char_perm = g_ble_srv_data[srv_idx].srv_char[char_idx].char_perm;
    *uuidtype=g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type;
    return 1;
}

int at_ble_gatts_service_register(int enable)
{
    if(enable == 1)
    {
        if(g_ble_dynamic_init == 0)
        {
            ble_dynamic_gatt_server_init();
            ble_dynamic_gatt_cb_register(ble_dynamic_rd_cb, ble_dynamic_wr_cb, NULL);
            g_ble_dynamic_init = 1;
        }
        ble_add_service();
    }
    if(enable == 0)
    {
        if(g_ble_dynamic_init == 1)
        {
            if(ble_dynamic_unregister_service())
            {
              return 1;
            }
            ble_dynamic_gatt_server_deinit();

            g_ble_dynamic_init = 0;
        }
    }

    return 0;
}

int at_ble_gatts_service_char_set(int srv_idx, int char_idx, uint8_t *char_uuid, uint32_t char_prop,uint32_t char_perm, uint8_t uuid_type)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    CHECK_BLE_CHAR_IDX_VALID(char_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].valid == 1)
        return 0;


    if(uuid_type == BT_UUID_TYPE_16)
    {
        g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type = BT_UUID_TYPE_16;
        g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid_16.uuid.type = BT_UUID_TYPE_16;
        ble_uuid_16_trans_set(char_uuid, &g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid_16.val);
    }
    else
    {
        g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type = BT_UUID_TYPE_128;
        g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid.uuid.type = BT_UUID_TYPE_128;
        ble_uuid_trans(char_uuid, g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid.val);
    }
    g_ble_srv_data[srv_idx].srv_char[char_idx].char_prop = char_prop;
    g_ble_srv_data[srv_idx].srv_char[char_idx].char_perm = char_perm;
    g_ble_srv_data[srv_idx].srv_char[char_idx].attr = NULL;

    if (g_ble_srv_data[srv_idx].srv_char[char_idx].read_data != NULL) {
        at_free(g_ble_srv_data[srv_idx].srv_char[char_idx].read_data);
        g_ble_srv_data[srv_idx].srv_char[char_idx].read_data = NULL;
    }

    if (char_prop & BLE_GATT_CHAR_PROP_READ) {
        g_ble_srv_data[srv_idx].srv_char[char_idx].read_data = (char *)at_malloc(244);
        if (g_ble_srv_data[srv_idx].srv_char[char_idx].read_data == NULL)
        {
            AT_BLE_PRINTF("Failed to allocate memory for read_data\r\n");
            return 0;
        }
        memset(g_ble_srv_data[srv_idx].srv_char[char_idx].read_data, 0, 244);
        g_ble_srv_data[srv_idx].srv_char[char_idx].read_data_len = 0;
    } else {
        g_ble_srv_data[srv_idx].srv_char[char_idx].read_data = NULL;
        g_ble_srv_data[srv_idx].srv_char[char_idx].read_data_len = 0;
    }

    g_ble_srv_data[srv_idx].srv_char[char_idx].valid = 1;
    return 1;
}

int at_ble_gatts_service_notify(int idx,int srv_idx, int char_idx, void * buffer, int length)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    CHECK_BLE_CHAR_IDX_VALID(char_idx);

    struct ble_conn_data *conn_data = NULL;
    conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED||conn_data->role != BT_CONN_ROLE_SLAVE)
        return 0;

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].char_prop & BLE_GATT_CHAR_PROP_NOTIFY && length <= 244) {

        struct bt_gatt_attr* noti_attr =NULL;
        if(g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type == BT_UUID_TYPE_16)
        {
            noti_attr=ble_dynamic_gatt_get_attr(&g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid_16.uuid);
        }
        else
        {
            noti_attr=ble_dynamic_gatt_get_attr(&g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid.uuid);
        }
        if(noti_attr)
        {
            if(bt_gatt_is_subscribed(conn_data->conn,noti_attr+1,BT_GATT_CCC_NOTIFY)==true)
            {
                int err = bt_gatt_notify(conn_data->conn,noti_attr, buffer, length);
                if (err != 0) {
                    AT_BLE_PRINTF("ble send notify data failed: %d\r\n", err);
                    noti_attr = NULL;
                    return 0;
                }
                noti_attr = NULL;
                return length;
            }
            else
            {
                AT_BLE_PRINTF("ble send notify not enable\r\n");
                noti_attr = NULL;
                return 0;
            }
        }
        else
        {
            noti_attr = NULL;
            return 0;
        }
    } else {
        return 0;
    }
}

static void ble_gatt_send_indicate_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,	u8_t err)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return;

    conn_data->indicate_finish = 0;
    at_report_string("+BLE:INDICATION:2,%d\r\n",err);

}

static int ble_gatt_send_indicate(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				                    const void *data, u16_t len)
{
    //indicate paramete must be allocated statically
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data)
        return 1;
    if(conn_data->indicate_finish)
        return 1;
    static struct bt_gatt_indicate_params ind_params;
    ind_params.attr = attr;
    ind_params.data = data;
    ind_params.len = len;
    ind_params.func = ble_gatt_send_indicate_cb;
    ind_params.uuid = NULL;
    /*it is possible to indicate by UUID by setting it on the
      parameters, when using this method the attribute given is used as the
      start range when looking up for possible matches.In this case,set uuid as follows.*/
    //ind_params->uuid = attrs[6].uuid;

    if(bt_gatt_indicate(conn, &ind_params)==0)
    {
        conn_data->indicate_finish = 1;
        return 0;
    }
    return 1;
}

static volatile bool g_ble_default_indication_pending;
static volatile uint8_t g_ble_default_indication_error;

static void ble_default_indication_done(struct bt_conn *conn, const struct bt_gatt_attr *attr, uint8_t err)
{
    g_ble_default_indication_error = err;
    g_ble_default_indication_pending = false;
}

static int ble_gatts_indication_result(int err)
{
    if (err) {
        g_ble_default_indication_pending = false;
        return err;
    }
    uint64_t start_time = at_current_ms_get();
    while (g_ble_default_indication_pending && at_current_ms_get() - start_time < 5000) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return g_ble_default_indication_pending || g_ble_default_indication_error ? -EIO : 0;
}

#if defined(CONFIG_BT_GATT_SERVICE_CHANGED)
static uint8_t ble_copy_gatt_attr(const struct bt_gatt_attr *attr, void *data)
{
    struct bt_gatt_attr *result = data;

    /* The host can supply a temporary copy for static attributes. */
    *result = *attr;
    return BT_GATT_ITER_STOP;
}
#endif

int at_ble_gatts_service_changed(int idx)
{
#if defined(CONFIG_BT_GATT_SERVICE_CHANGED)
    if (g_ble_default_indication_pending) {
        return -EBUSY;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return -ENOTCONN;
    }

    static struct bt_gatt_attr service_changed;
    service_changed.handle = 0;
    bt_gatt_foreach_attr_type(1, UINT16_MAX, BT_UUID_GATT_SC, NULL, 1,
                             ble_copy_gatt_attr, &service_changed);

    struct bt_gatt_attr ccc = {0};
    if (service_changed.handle && service_changed.handle < UINT16_MAX) {
        uint16_t ccc_handle = service_changed.handle + 1;
        bt_gatt_foreach_attr_type(ccc_handle, ccc_handle, BT_UUID_GATT_CCC, NULL, 1,
                                 ble_copy_gatt_attr, &ccc);
    }
    if (!ccc.handle || !bt_gatt_is_subscribed(conn, &ccc, BT_GATT_CCC_INDICATE)) {
        bt_conn_unref(conn);
        return -EACCES;
    }

    static const uint8_t full_range[] = {0x01, 0x00, 0xff, 0xff};
    static struct bt_gatt_indicate_params params;
    params = (struct bt_gatt_indicate_params) {
        .attr = &service_changed,
        .func = ble_default_indication_done,
        .data = full_range,
        .len = sizeof(full_range),
    };
    g_ble_default_indication_pending = true;
    int err = ble_gatts_indication_result(bt_gatt_indicate(conn, &params));
    bt_conn_unref(conn);
    return err;
#else
    return -ENOTSUP;
#endif
}

int at_ble_gatts_default_send(int idx, int srv_idx, int char_idx, const void *data, uint16_t len, bool indicate)
{
    const struct bt_gatt_attr *attr = ble_default_attr(srv_idx, char_idx, 0);
    const struct bt_gatt_attr *ccc = ble_default_attr(srv_idx, char_idx, 1);
    if (!attr || !ccc || bt_uuid_cmp(ccc->uuid, BT_UUID_GATT_CCC) ||
        !g_ble_default_started[srv_idx - 1]) {
        return -EINVAL;
    }
    const struct bt_gatt_chrc *decl = (attr - 1)->user_data;
    uint8_t prop = indicate ? BT_GATT_CHRC_INDICATE : BT_GATT_CHRC_NOTIFY;
    if (!(decl->properties & prop)) {
        return -EINVAL;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return -ENOTCONN;
    }
    int err = -EACCES;
    if (bt_gatt_is_subscribed(conn, ccc, indicate ? BT_GATT_CCC_INDICATE : BT_GATT_CCC_NOTIFY)) {
        if (!data) {
            err = 0;
        } else if (!indicate) {
            err = bt_gatt_notify(conn, attr, data, len);
        } else if (!g_ble_default_indication_pending) {
            static struct bt_gatt_indicate_params params;
            params = (struct bt_gatt_indicate_params) {
                .attr = attr,
                .func = ble_default_indication_done,
                .data = data,
                .len = len,
            };
            g_ble_default_indication_pending = true;
            err = ble_gatts_indication_result(bt_gatt_indicate(conn, &params));
        }
    }
    bt_conn_unref(conn);
    return err;
}

int at_ble_gatts_service_indicate(int idx,int srv_idx, int char_idx, void * buffer, int length)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    CHECK_BLE_CHAR_IDX_VALID(char_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].valid == 0)
        return 0;
    struct ble_conn_data *conn_data = NULL;
    conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED||conn_data->role != BT_CONN_ROLE_SLAVE)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].char_prop & BLE_GATT_CHAR_PROP_INDICATE && length <= 244) {

        struct bt_gatt_attr* indicate_attr =NULL;
        if(g_ble_srv_data[srv_idx].srv_char[char_idx].uuid_type == BT_UUID_TYPE_16)
        {
            indicate_attr=ble_dynamic_gatt_get_attr(&g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid_16.uuid);
        }
        else
        {
            indicate_attr=ble_dynamic_gatt_get_attr(&g_ble_srv_data[srv_idx].srv_char[char_idx].char_uuid.uuid);
        }
        if(indicate_attr)
        {
            if(bt_gatt_is_subscribed(conn_data->conn,indicate_attr+1,BT_GATT_CCC_INDICATE)==true)
            {
                int err = ble_gatt_send_indicate(conn_data->conn, indicate_attr, buffer, length);
                if (err != 0) {
                    AT_BLE_PRINTF("ble send indicate data failed: %d\r\n", err);
                    indicate_attr = NULL;
                    return 0;
                }
                indicate_attr = NULL;
                return length;

            }
            else
            {
                AT_BLE_PRINTF("ble send indicate not enable\r\n");
                indicate_attr = NULL;
                return 0;
            }
        }
        else
        {
            indicate_attr = NULL;
            return 0;
        }

    } else {
        return 0;
    }
}

int at_ble_gatts_service_read(int srv_idx, int char_idx, void * buffer, int length)
{
    CHECK_BLE_SRV_IDX_VALID(srv_idx);
    CHECK_BLE_CHAR_IDX_VALID(char_idx);

    if (g_ble_srv_data[srv_idx].valid == 0)
        return 0;
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].valid == 0)
        return 0;

    // Check if characteristic has read property
    if (!(g_ble_srv_data[srv_idx].srv_char[char_idx].char_prop & BLE_GATT_CHAR_PROP_READ)) {
        AT_BLE_PRINTF("Error: Characteristic %d,%d does not have read property\r\n", srv_idx, char_idx);
        return 0;
    }

    // Check if read_data buffer exists (should exist if characteristic has read permission)
    if (g_ble_srv_data[srv_idx].srv_char[char_idx].read_data == NULL) {
        AT_BLE_PRINTF("Error: read_data is NULL for characteristic %d,%d with read permission\r\n", srv_idx, char_idx);
        return 0;
    }

    // Validate length
    if (length > 244) {
        AT_BLE_PRINTF("Error: length %d exceeds maximum buffer size 244\r\n", length);
        return 0;
    }

    // Clear data buffer
    memset(g_ble_srv_data[srv_idx].srv_char[char_idx].read_data, 0, 244);

    // Copy data only if length > 0 and buffer is not NULL
    if (length > 0 && buffer != NULL) {
        memcpy(g_ble_srv_data[srv_idx].srv_char[char_idx].read_data, buffer, length);
    }

    g_ble_srv_data[srv_idx].srv_char[char_idx].read_data_len = length;
    return length;
}

static uint32_t print_chrc_props(u8_t properties)
{
    uint32_t props = 0;
    AT_BLE_PRINTF("Properties: ");

    if (properties & BT_GATT_CHRC_BROADCAST) {
        AT_BLE_PRINTF("[bcast]");
    }

    if (properties & BT_GATT_CHRC_READ) {
        AT_BLE_PRINTF("[read]");
        props |= BLE_GATT_CHAR_PROP_READ;
    }

    if (properties & BT_GATT_CHRC_WRITE) {
        AT_BLE_PRINTF("[write]");
        props |= BLE_GATT_CHAR_PROP_WRITE;
    }

    if (properties & BT_GATT_CHRC_WRITE_WITHOUT_RESP) {
        AT_BLE_PRINTF("[write w/w rsp]");
        props |= BLE_GATT_CHAR_PROP_WRITE_WITHOUT_RESP;
    }

    if (properties & BT_GATT_CHRC_NOTIFY) {
        AT_BLE_PRINTF("[notify]");
        props |= BLE_GATT_CHAR_PROP_NOTIFY;
    }

    if (properties & BT_GATT_CHRC_INDICATE) {
        AT_BLE_PRINTF("[indicate]");
        props |= BLE_GATT_CHAR_PROP_INDICATE;
    }

    if (properties & BT_GATT_CHRC_AUTH) {
        AT_BLE_PRINTF("[auth]");
    }

    if (properties & BT_GATT_CHRC_EXT_PROP) {
        AT_BLE_PRINTF("[ext prop]");
    }

    AT_BLE_PRINTF("\r\n");
    return props;
}

static struct bt_gatt_discover_params g_ble_discover_params;
static volatile bool g_ble_discover_pending;
static volatile bool g_ble_discover_success;
static volatile bool g_ble_discover_report;
static bool g_ble_discover_report_esp_format;
static struct bt_gatt_write_params g_ble_write_params;
static struct bt_gatt_read_params g_ble_read_params;
static int g_ble_discover_service_index = 0;


struct ble_disc_char
{
    uint8_t valid;
    uint8_t desc_count;
    uint16_t char_handle;
    uint16_t char_value_handle;
    uint32_t char_props;
    uint16_t desc_handles[8];
    uint16_t ccc_handle;
    uint16_t ccc_value;
};

struct ble_discover_data
{
    uint8_t valid;
    uint16_t start_handle;
    uint16_t end_handle;
    uint8_t type;
    char uuid[37];

    struct ble_disc_char disc_char[BLE_GATTC_CHAR_MAX_NUM];
};

struct ble_client_disc
{
   struct ble_discover_data disc_srv[BLE_GATTC_SRV_MAX_NUM];
};
static struct ble_client_disc* g_ble_disc_srv =NULL;

static void ble_disc_conn_clear(int idx)
{
    if (g_ble_disc_srv) {
        memset(&g_ble_disc_srv[idx], 0, sizeof(g_ble_disc_srv[idx]));
    }
}

static void ble_disc_srv_clean(void)
{
    if (g_ble_disc_srv != NULL) {
        memset(g_ble_disc_srv, 0, sizeof(struct ble_client_disc) * BLE_CONN_MAX_NUM);
        at_free(g_ble_disc_srv);
        g_ble_disc_srv = NULL;
    }
}

static int ble_disc_srv_set(int idx, uint16_t start_handle, uint16_t end_handle,
                            uint8_t type, const char *uuid)
{
    int i;

    for (i = 0; i < BLE_GATTC_SRV_MAX_NUM; i++) {
        if (g_ble_disc_srv[idx].disc_srv[i].valid == 0) {
            g_ble_disc_srv[idx].disc_srv[i].valid = 1;
            g_ble_disc_srv[idx].disc_srv[i].start_handle = start_handle;
            g_ble_disc_srv[idx].disc_srv[i].end_handle = end_handle;
            g_ble_disc_srv[idx].disc_srv[i].type = type;
            strlcpy(g_ble_disc_srv[idx].disc_srv[i].uuid, uuid, sizeof(g_ble_disc_srv[idx].disc_srv[i].uuid));
            return 1;
        }
    }

    return 0;
}
static int ble_disc_srv_handle_check(uint16_t handle,int idx)
{
    int i;
    for (i = 0; i < BLE_GATTC_SRV_MAX_NUM; i++) {
        if (g_ble_disc_srv[idx].disc_srv[i].valid == 1 && g_ble_disc_srv[idx].disc_srv[i].start_handle <= handle && g_ble_disc_srv[idx].disc_srv[i].end_handle >= handle) {
            return 1;
        }
    }
    return 0;
}

static int ble_get_disc_srv_idx(int idx,uint16_t handle)
{
    int i;
    for (i = 0; i < BLE_GATTC_SRV_MAX_NUM; i++) {
        if (g_ble_disc_srv[idx].disc_srv[i].start_handle == handle) {
            return i;
        }
    }
    return -1;
}

static void ble_disc_srv_clean_char(int srv_idx,int idx)
{
    int index = srv_idx - 1;

    if (index < 0 || index >= BLE_GATTC_SRV_MAX_NUM)
        return;
    for(int i = 0; i < BLE_GATTC_CHAR_MAX_NUM; i++)
    {
        memset(&g_ble_disc_srv[idx].disc_srv[index].disc_char[i], 0, sizeof(g_ble_disc_srv[idx].disc_srv[index].disc_char[i]));
    }

}

static struct ble_discover_data *ble_disc_srv_get_char(int srv_idx,int idx)
{
    if (!g_ble_disc_srv || !at_ble_is_valid_conn_idx(idx) || srv_idx < 1 || srv_idx > BLE_GATTC_SRV_MAX_NUM)
        return NULL;

    int index = srv_idx - 1;
    if (g_ble_disc_srv[idx].disc_srv[index].valid == 0)
        return NULL;
    return &g_ble_disc_srv[idx].disc_srv[index];
}

static int ble_disc_srv_get_char_idx(int idx,int srv_idx,uint16_t handle)
{
    int i;
    for (i = 0; i < BLE_GATTC_CHAR_MAX_NUM; i++) {
        if (g_ble_disc_srv[idx].disc_srv[srv_idx-1].disc_char[i].char_handle == handle) {
            return i;
        }
    }
    return -1;
}

static int ble_disc_srv_set_char(int idx, int srv_idx, uint16_t handle, uint16_t value_handle, uint32_t props)
{
    int index = srv_idx - 1;
    int i;
    if (index < 0 || index >= BLE_GATTC_SRV_MAX_NUM)
        return -1;
    if (g_ble_disc_srv[idx].disc_srv[index].valid) {
        for (i = 0; i < BLE_GATTC_CHAR_MAX_NUM; i++) {
            if (g_ble_disc_srv[idx].disc_srv[index].disc_char[i].valid == 0) {
                g_ble_disc_srv[idx].disc_srv[index].disc_char[i].valid = 1;
                g_ble_disc_srv[idx].disc_srv[index].disc_char[i].char_handle = handle;
                g_ble_disc_srv[idx].disc_srv[index].disc_char[i].char_value_handle = value_handle;
                g_ble_disc_srv[idx].disc_srv[index].disc_char[i].char_props = props;
                return 1;
            }
        }
    }

    return 0;
}
static u8_t ble_discover_func(struct bt_conn *conn, const struct bt_gatt_attr *attr, struct bt_gatt_discover_params *params)
{
    struct bt_gatt_service_val *gatt_service;
    struct bt_gatt_chrc *gatt_chrc;
    struct bt_gatt_include *gatt_include;
    char str[37]={0};
    uint32_t props = 0;

    if (!attr) {
        g_ble_discover_success = conn != NULL;
#if defined(BFLB_BLE_PATCH_ADD_ERRNO_IN_DISCOVER_CALLBACK)
        g_ble_discover_success &= params->err == 0 || params->err == BT_ATT_ERR_ATTRIBUTE_NOT_FOUND;
#endif
        g_ble_discover_pending = false;
        return BT_GATT_ITER_STOP;
    }

    if (!g_ble_discover_report) {
        g_ble_discover_pending = false;
        return BT_GATT_ITER_STOP;
    }
    int conn_idx = at_ble_get_idx_by_conn(conn);
    if (conn_idx < 0 || !g_ble_disc_srv) {
        g_ble_discover_success = false;
        g_ble_discover_pending = false;
        return BT_GATT_ITER_STOP;
    }

        switch (params->type) {
            case BT_GATT_DISCOVER_SECONDARY:
            case BT_GATT_DISCOVER_PRIMARY:
                gatt_service = attr->user_data;
                bt_uuid_to_str(gatt_service->uuid, str, sizeof(str));
                AT_BLE_PRINTF("Service %s found: start handle %x, end_handle %x\r\n", str, attr->handle, gatt_service->end_handle);
                uint8_t primary = params->type == BT_GATT_DISCOVER_PRIMARY;
                if (!ble_disc_srv_set(conn_idx, attr->handle, gatt_service->end_handle, primary, str)) {
                    g_ble_discover_pending = false;
                    return BT_GATT_ITER_STOP;
                }
                int srv_idx = ble_get_disc_srv_idx(conn_idx, attr->handle);
                if (g_ble_discover_report_esp_format && primary && !ble_discovery_quiet) {
                    at_report_string("+BLEGATTCPRIMSRV:%d,%d,%s%s,%u\r\n",
                                     conn_idx, srv_idx + 1,
                                     gatt_service->uuid->type == BT_UUID_TYPE_128 ? "" : "0x", str, primary);
                } else if (!g_ble_discover_report_esp_format && !ble_discovery_quiet) {
                    at_report_string("+BLE:SRV:%d,%d,%s,%u,%u,%u\r\n",
                                     conn_idx, srv_idx + 1, str, primary, attr->handle, gatt_service->end_handle);
                }
                break;
            case BT_GATT_DISCOVER_CHARACTERISTIC:
                gatt_chrc = attr->user_data;
                bt_uuid_to_str(gatt_chrc->uuid, str, sizeof(str));
                AT_BLE_PRINTF("Characteristic %s found: attr->handle %x  chrc->handle %x \r\n", str, attr->handle,gatt_chrc->value_handle);
                props = print_chrc_props(gatt_chrc->properties);
                if(at_ble_get_idx_by_conn(conn)>=0)
                {
                    if (!ble_disc_srv_set_char(conn_idx, g_ble_discover_service_index, attr->handle,
                                               gatt_chrc->value_handle, props)) {
                        g_ble_discover_pending = false;
                        return BT_GATT_ITER_STOP;
                    }

                    int char_idx = ble_disc_srv_get_char_idx(at_ble_get_idx_by_conn(conn),g_ble_discover_service_index,attr->handle);
                    if (char_idx >= 0 && g_ble_discover_report_esp_format && !ble_discovery_quiet) {
                        at_report_string("+BLEGATTCCHAR:\"char\",%d,%d,%d,%s%s,0x%02x\r\n",
                                         conn_idx, g_ble_discover_service_index, char_idx + 1,
                                         gatt_chrc->uuid->type == BT_UUID_TYPE_128 ? "" : "0x",
                                         str, gatt_chrc->properties);
                    } else if (char_idx >= 0 && !ble_discovery_quiet) {
                        at_report_string("+BLE:SRVCHAR:%d,%d,%d,%s,0x%02x,%d,%d\r\n", at_ble_get_idx_by_conn(conn), g_ble_discover_service_index, char_idx + 1, str, props, g_ble_disc_srv[at_ble_get_idx_by_conn(conn)].disc_srv[g_ble_discover_service_index-1].disc_char[char_idx].char_handle, g_ble_disc_srv[at_ble_get_idx_by_conn(conn)].disc_srv[g_ble_discover_service_index-1].disc_char[char_idx].char_value_handle);
                    }
                }
                break;
            case BT_GATT_DISCOVER_INCLUDE: {
                gatt_include = attr->user_data;
                struct ble_discover_data *parent = ble_disc_srv_get_char(g_ble_discover_service_index, conn_idx);
                if (!parent || !gatt_include->uuid) {
                    g_ble_discover_pending = false;
                    return BT_GATT_ITER_STOP;
                }
                int included_idx = ble_get_disc_srv_idx(conn_idx, gatt_include->start_handle);
                uint8_t included_type = included_idx < 0 ? 0 : g_ble_disc_srv[conn_idx].disc_srv[included_idx].type;
                bt_uuid_to_str(gatt_include->uuid, str, sizeof(str));
                at_report_string("+BLEGATTCINCLSRV:%d,%d,%s%s,%u,%s%s,%u\r\n",
                                 conn_idx, g_ble_discover_service_index,
                                 strlen(parent->uuid) == 36 ? "" : "0x", parent->uuid, parent->type,
                                 gatt_include->uuid->type == BT_UUID_TYPE_128 ? "" : "0x", str, included_type);
                break;
            }
            case BT_GATT_DISCOVER_DESCRIPTOR: {
                struct ble_discover_data *service = ble_disc_srv_get_char(g_ble_discover_service_index, conn_idx);
                if (!service) {
                    g_ble_discover_pending = false;
                    return BT_GATT_ITER_STOP;
                }
                for (int i = BLE_GATTC_CHAR_MAX_NUM - 1; i >= 0; i--) {
                    struct ble_disc_char *characteristic = &service->disc_char[i];
                    if (!characteristic->valid || attr->handle < characteristic->char_handle) {
                        continue;
                    }
                    if (attr->handle > characteristic->char_value_handle) {
                        if (characteristic->desc_count >= ARRAY_SIZE(characteristic->desc_handles)) {
                            g_ble_discover_pending = false;
                            return BT_GATT_ITER_STOP;
                        }
                        characteristic->desc_handles[characteristic->desc_count++] = attr->handle;
                        if (!bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CCC)) {
                            characteristic->ccc_handle = attr->handle;
                        }
                        if (!ble_discovery_quiet) {
                            bt_uuid_to_str(attr->uuid, str, sizeof(str));
                            at_report_string("+BLEGATTCCHAR:\"desc\",%d,%d,%d,%u,%s%s\r\n",
                                         conn_idx, g_ble_discover_service_index, i + 1,
                                         characteristic->desc_count,
                                             attr->uuid->type == BT_UUID_TYPE_128 ? "" : "0x", str);
                        }
                    }
                    break;
                }
                break;
            }
            default:
                bt_uuid_to_str(attr->uuid, str, sizeof(str));
                AT_BLE_PRINTF("Descriptor %s found: handle %x\r\n", str, attr->handle);
                break;
        }

        return BT_GATT_ITER_CONTINUE;
}

static bool ble_discover_wait(struct bt_conn *conn, uint8_t type, uint16_t start, uint16_t end,
                              int timeout)
{
    if (!start || start > end) {
        return false;
    }
    g_ble_discover_params = (struct bt_gatt_discover_params) {
        .func = ble_discover_func,
        .start_handle = start,
        .end_handle = end,
        .type = type,
    };
    g_ble_discover_report = true;
    g_ble_discover_success = false;
    g_ble_discover_pending = true;
    if (bt_gatt_discover(conn, &g_ble_discover_params)) {
        g_ble_discover_pending = false;
        return false;
    }

    uint64_t start_time = at_current_ms_get();
    while (g_ble_discover_pending && at_current_ms_get() - start_time < (uint64_t)timeout) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    g_ble_discover_report = false;
    return !g_ble_discover_pending && g_ble_discover_success;
}

int at_ble_gattc_service_discover(int idx, int timeout, bool esp_format)
{
    if (!g_ble_disc_srv || g_ble_discover_pending) {
        return 0;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return 0;
    }
    if (!esp_format && conn->role != BT_CONN_ROLE_MASTER) {
        bt_conn_unref(conn);
        return 0;
    }

    ble_disc_conn_clear(idx);
    g_ble_discover_report_esp_format = esp_format;
    g_ble_discover_service_index = 0;
    bool success = ble_discover_wait(conn, BT_GATT_DISCOVER_PRIMARY, 1, UINT16_MAX, timeout);
    if (success) {
        success = ble_discover_wait(conn, BT_GATT_DISCOVER_SECONDARY, 1, UINT16_MAX, timeout);
    }
    bt_conn_unref(conn);
    if (!success) {
        ble_disc_conn_clear(idx);
    }
    return success;
}

int at_ble_gattc_included_discover(int idx, int srv_idx, int timeout)
{
    if (g_ble_discover_pending) {
        return 0;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    struct ble_discover_data *service = ble_disc_srv_get_char(srv_idx, idx);
    if (!conn || !service) {
        if (conn) {
            bt_conn_unref(conn);
        }
        return 0;
    }
    g_ble_discover_service_index = srv_idx;
    bool success = ble_discover_wait(conn, BT_GATT_DISCOVER_INCLUDE,
                                     service->start_handle, service->end_handle, timeout);
    bt_conn_unref(conn);
    return success;
}

int at_ble_gattc_service_char_discover(int idx, int srv_idx, int timeout, bool esp_format)
{
    if (g_ble_discover_pending) {
        return 0;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return 0;
    }
    struct ble_discover_data *service = ble_disc_srv_get_char(srv_idx, idx);
    if (!service || (!esp_format && conn->role != BT_CONN_ROLE_MASTER)) {
        bt_conn_unref(conn);
        return 0;
    }

    g_ble_discover_report_esp_format = esp_format;
    g_ble_discover_service_index = srv_idx;
    ble_disc_srv_clean_char(srv_idx, idx);
    bool success = ble_discover_wait(conn, BT_GATT_DISCOVER_CHARACTERISTIC,
                                     service->start_handle, service->end_handle, timeout);
    struct ble_disc_char *first = &service->disc_char[0];
    if (success && esp_format && first->valid && first->char_value_handle < service->end_handle) {
        success = ble_discover_wait(conn, BT_GATT_DISCOVER_DESCRIPTOR,
                                    first->char_value_handle + 1, service->end_handle, timeout);
    }
    bt_conn_unref(conn);
    if (!success) {
        ble_disc_srv_clean_char(srv_idx, idx);
    }
    return success;
}

#if defined(CONFIG_BT_GATT_CLIENT) && defined(BFLB_BLE_NOTIFY_ALL) && !defined(CONFIG_BT_CLASSIC)
static void ble_gattc_receive_value(struct bt_conn *conn, uint16_t handle, const void *data, uint16_t length)
{
    int conn_idx;
    int srv_idx = 0;
    int char_idx = 0;
    bool indication = false;

    taskENTER_CRITICAL();
    struct ble_conn_data *link = ble_conn_data_get_by_conn(conn);
    conn_idx = link ? link->idx : -1;
    if (link && g_ble_disc_srv) {
        for (int i = 0; i < BLE_GATTC_SRV_MAX_NUM; i++) {
            const struct ble_discover_data *srv = &g_ble_disc_srv[conn_idx].disc_srv[i];
            if (!srv->valid || handle < srv->start_handle || handle > srv->end_handle) {
                continue;
            }
            for (int j = 0; j < BLE_GATTC_CHAR_MAX_NUM; j++) {
                const struct ble_disc_char *ch = &srv->disc_char[j];
                if (ch->valid && ch->char_value_handle == handle) {
                    srv_idx = i + 1;
                    char_idx = j + 1;
                    /* The receive callback combines both ATT opcodes. Use the
                     * CCC write, or an unambiguous characteristic property. */
                    indication = ch->ccc_value == BT_GATT_CCC_INDICATE ||
                                 (!ch->ccc_value && (ch->char_props & BT_GATT_CHRC_INDICATE) &&
                                  !(ch->char_props & BT_GATT_CHRC_NOTIFY));
                    break;
                }
            }
            break;
        }
    }
    taskEXIT_CRITICAL();

    if (!char_idx || ble_spp_receive(conn_idx, srv_idx, char_idx, data, length)) {
        return;
    }

    char *message = at_malloc(BLE_AT_FORMAT_MAX_LEN + length + 2);
    if (!message) {
        return;
    }
    int header = snprintf(message, BLE_AT_FORMAT_MAX_LEN, "+%s:%d,%d,%d,%u,",
                          indication ? "INDICATE" : "NOTIFY",
                          conn_idx, srv_idx, char_idx, length);
    if (header >= 0 && header < BLE_AT_FORMAT_MAX_LEN) {
        memcpy(message + header, data, length);
        memcpy(message + header + length, "\r\n", 2);
        AT_CMD_DATA_SEND(message, header + length + 2);
    }
    at_free(message);
}
#endif

static struct bt_gatt_subscribe_params subscribe_params[BLE_GATTC_CHAR_MAX_NUM] = {0};


static uint8_t notify_func(struct bt_conn *conn,
			struct bt_gatt_subscribe_params *params,
			const void *data, u16_t length)
{
    if (!params->value) {
        AT_BLE_PRINTF("Unsubscribed\r\n");
        params->value_handle = 0U;
        return BT_GATT_ITER_STOP;
    }
    if(length)
    {
        struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
        if (!conn_data)
            return BT_GATT_ITER_STOP;

        char *rdata = (char *)at_malloc(BLE_AT_FORMAT_MAX_LEN + length);
        int data_len = 0;
        if (!rdata) {
            AT_BLE_PRINTF("ble_notificaion_callback malloc failed\r\n");
            return BT_GATT_ITER_STOP;
        }
        memset(rdata, 0, (64 + length));
        data_len = snprintf(rdata, BLE_AT_FORMAT_MAX_LEN, "+BLE:NOTIDATA:%d,%d,%d,", conn_data->idx, params->value_handle, length);
        /* Ensure we don't overflow the buffer */
        if (data_len < 0 || data_len >= BLE_AT_FORMAT_MAX_LEN) {
            AT_BLE_PRINTF("snprintf error or overflow\r\n");
            at_free(rdata);
            return BT_GATT_ITER_STOP;
        }
        memcpy(rdata + data_len, data, length);
        data_len += length;
        memcpy(rdata + data_len, "\r\n", 2);
        data_len += 2;
        AT_CMD_DATA_SEND(rdata, data_len);
        at_free(rdata);
        rdata = NULL;
    }
    return BT_GATT_ITER_CONTINUE;
}
int at_ble_subscribe(int idx, int ccc_handle, int value_handle,int value)
{
    struct ble_conn_data *conn_data = NULL;
    struct bt_gatt_subscribe_params *subscribe_index = NULL;

    conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED||conn_data->role != BT_CONN_ROLE_MASTER)
        return -EINVAL;
    if(!ble_disc_srv_handle_check(value_handle,idx)||!ble_disc_srv_handle_check(ccc_handle,idx))
    {
        AT_BLE_PRINTF("Unsubscribe failed (err: Invalid handle)\r\n");
        return -EINVAL;
    }
    // Iterate through the subscriptions array to find an available entry
    for (int i = 0; i < sizeof(subscribe_params) / sizeof(subscribe_params[0]); i++) {
        if(subscribe_params[i].value_handle == 0U){
            subscribe_index = &subscribe_params[i];
            break;
        }
    }

    if(subscribe_index == NULL){
        AT_BLE_PRINTF("Unsubscribe failed (err: Invalid handle)\r\n");
        return -EINVAL;
    }

    subscribe_index->ccc_handle=ccc_handle;
    subscribe_index->value_handle=value_handle;
    subscribe_index->value=value;
    subscribe_index->notify = notify_func;

    int err = bt_gatt_subscribe(conn_data->conn, subscribe_index);
    if (err) {
        AT_BLE_PRINTF("Subscribe failed (err %d)\r\n", err);
        return err;
    } else {
        AT_BLE_PRINTF("Subscribed\r\n");
        return 0;
    }

}

int at_ble_unsubscribe(int idx, int value_handle)
{
    struct ble_conn_data *conn_data = NULL;
    struct bt_gatt_subscribe_params *subscribe_index = NULL;

    conn_data = ble_conn_data_get_by_idx(idx);
    if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED||conn_data->role != BT_CONN_ROLE_MASTER)
        return -EINVAL;
    if(!ble_disc_srv_handle_check(value_handle,idx))
    {
        AT_BLE_PRINTF("Unsubscribe failed (err: Invalid handle)\r\n");
        return -EINVAL;
    }
    // Iterate through the subscriptions array to find an available entry
    for (int i = 0; i < sizeof(subscribe_params) / sizeof(subscribe_params[0]); i++) {
        if(subscribe_params[i].value_handle == value_handle){
            subscribe_index = &subscribe_params[i];
            break;
        }
    }

    if(subscribe_index == NULL){
        AT_BLE_PRINTF("Unsubscribe failed (err: Invalid handle)\r\n");
        return -EINVAL;
    }

    int err = bt_gatt_unsubscribe(conn_data->conn, subscribe_index);
    if (err) {
        AT_BLE_PRINTF("Unsubscribe failed (err %d)\r\n", err);
        return err;
    } else {
        AT_BLE_PRINTF("Unsubscribe success\r\n");
        return 0;
    }
}
static volatile bool g_ble_write_pending;
static volatile uint8_t g_ble_write_error;
static volatile bool g_ble_read_pending;
static volatile uint8_t g_ble_read_error;
static uint8_t g_ble_gatt_data[BLE_GATT_ATTR_VALUE_MAX_LEN];
static size_t g_ble_read_length;

static uint16_t ble_gattc_attr_handle(int idx, int srv_idx, int char_idx, int desc_idx, uint32_t *props)
{
    uint16_t handle = 0;

    taskENTER_CRITICAL();
    struct ble_discover_data *service = ble_disc_srv_get_char(srv_idx, idx);
    if (service && char_idx > 0 && char_idx <= BLE_GATTC_CHAR_MAX_NUM) {
        const struct ble_disc_char *characteristic = &service->disc_char[char_idx - 1];
        if (characteristic->valid) {
            *props = characteristic->char_props;
            if (desc_idx == 0) {
                handle = characteristic->char_value_handle;
            } else if (desc_idx > 0 && desc_idx <= characteristic->desc_count) {
                handle = characteristic->desc_handles[desc_idx - 1];
            }
        }
    }
    taskEXIT_CRITICAL();
    return handle;
}

bool at_ble_gattc_is_writable(int idx, int srv_idx, int char_idx, int desc_idx)
{
    uint32_t props = 0;
    return !g_ble_write_pending && !g_ble_read_pending &&
           ble_gattc_attr_handle(idx, srv_idx, char_idx, desc_idx, &props) &&
           (desc_idx || (props & (BLE_GATT_CHAR_PROP_WRITE | BLE_GATT_CHAR_PROP_WRITE_WITHOUT_RESP)));
}

static void ble_write_func(struct bt_conn *conn, u8_t err, struct bt_gatt_write_params *params)
{
    if (!err && conn && !params->offset && params->length == 2) {
        taskENTER_CRITICAL();
        struct ble_conn_data *link = ble_conn_data_get_by_conn(conn);
        if (link && g_ble_disc_srv) {
            for (int i = 0; i < BLE_GATTC_SRV_MAX_NUM; i++) {
                struct ble_discover_data *srv = &g_ble_disc_srv[link->idx].disc_srv[i];
                if (!srv->valid || params->handle < srv->start_handle ||
                    params->handle > srv->end_handle) {
                    continue;
                }
                for (int j = 0; j < BLE_GATTC_CHAR_MAX_NUM; j++) {
                    struct ble_disc_char *ch = &srv->disc_char[j];
                    if (ch->valid && ch->ccc_handle == params->handle) {
                        ch->ccc_value = sys_get_le16(params->data);
                        break;
                    }
                }
                break;
            }
        }
        taskEXIT_CRITICAL();
    }
    g_ble_write_error = err;
    g_ble_write_pending = false;
}

bool at_ble_gattc_service_write(int idx, int srv_idx, int char_idx, int desc_idx,
                               const void *buffer, uint16_t length)
{
    uint32_t props = 0;
    uint16_t handle = ble_gattc_attr_handle(idx, srv_idx, char_idx, desc_idx, &props);
    if (!handle || g_ble_write_pending || g_ble_read_pending || length > sizeof(g_ble_gatt_data)) {
        return false;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return false;
    }

    bool success = false;
    if (desc_idx || (props & BLE_GATT_CHAR_PROP_WRITE)) {
        memcpy(g_ble_gatt_data, buffer, length);
        g_ble_write_params = (struct bt_gatt_write_params) {
            .handle = handle,
            .length = length,
            .data = g_ble_gatt_data,
            .func = ble_write_func,
        };
        g_ble_write_pending = true;
        if (bt_gatt_write(conn, &g_ble_write_params) == 0) {
            uint64_t start_time = at_current_ms_get();
            while (g_ble_write_pending && at_current_ms_get() - start_time < 5000) {
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            success = !g_ble_write_pending && !g_ble_write_error;
        } else {
            g_ble_write_pending = false;
        }
    } else if (props & BLE_GATT_CHAR_PROP_WRITE_WITHOUT_RESP) {
        success = bt_gatt_write_without_response(conn, handle, buffer, length, 0) == 0;
    }
    bt_conn_unref(conn);
    return success;
}

static u8_t ble_read_func(struct bt_conn *conn, u8_t err, struct bt_gatt_read_params *params,
                          const void *data, u16_t length)
{
    if (!err && data) {
        if (length <= sizeof(g_ble_gatt_data) - g_ble_read_length) {
            memcpy(g_ble_gatt_data + g_ble_read_length, data, length);
            g_ble_read_length += length;
            return BT_GATT_ITER_CONTINUE;
        }
        err = BT_ATT_ERR_INVALID_ATTRIBUTE_LEN;
    }
    g_ble_read_error = err;
    g_ble_read_pending = false;
    return BT_GATT_ITER_STOP;
}

bool at_ble_gattc_service_read(int idx, int srv_idx, int char_idx, int desc_idx, int timeout)
{
    uint32_t props = 0;
    uint16_t handle = ble_gattc_attr_handle(idx, srv_idx, char_idx, desc_idx, &props);
    if (!handle || g_ble_read_pending || g_ble_write_pending || (!desc_idx && !(props & BLE_GATT_CHAR_PROP_READ))) {
        return false;
    }
    struct bt_conn *conn = ble_conn_ref_by_idx(idx);
    if (!conn) {
        return false;
    }

    g_ble_read_length = 0;
    g_ble_read_params = (struct bt_gatt_read_params) {
        .func = ble_read_func,
        .handle_count = 1,
        .single.handle = handle,
    };
    g_ble_read_pending = true;
    int err = bt_gatt_read(conn, &g_ble_read_params);
    bt_conn_unref(conn);
    if (err) {
        g_ble_read_pending = false;
        return false;
    }

    uint64_t start_time = at_current_ms_get();
    while (g_ble_read_pending && at_current_ms_get() - start_time < (uint64_t)timeout) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (g_ble_read_pending || g_ble_read_error) {
        return false;
    }

    uint8_t response[BLE_AT_FORMAT_MAX_LEN + BLE_GATT_ATTR_VALUE_MAX_LEN];
    int header_len = snprintf((char *)response, BLE_AT_FORMAT_MAX_LEN, "+BLEGATTCRD:%d,%zu,", idx, g_ble_read_length);
    if (header_len < 0 || header_len > BLE_AT_FORMAT_MAX_LEN - 2) {
        return false;
    }
    memcpy(response + header_len, g_ble_gatt_data, g_ble_read_length);
    memcpy(response + header_len + g_ble_read_length, "\r\n", 2);
    AT_CMD_DATA_SEND(response, header_len + g_ble_read_length + 2);
    return true;
}

static void at_bt_gatt_mtu_changed_cb(struct bt_conn *conn, int mtu)
{
    struct ble_conn_data *conn_data = ble_conn_data_get_by_conn(conn);
    if (!conn_data || at_get_work_mode() == AT_WORK_MODE_THROUGHPUT) {
        return;
    }
    at_report_string("+BLE:MTUSIZE:%d,%d\r\n",conn_data->idx,bt_gatt_get_mtu(conn));
}

#if defined(CONFIG_BT_BAS_SERVER)
#include "bas.h"

int at_ble_register_bas(void)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        bas_init();
        return 0;
    }
    else
    {
        return -1;
    }

}

int at_ble_unregister_bas(void)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        bas_deinit();
        return 0;
    }
    else
    {
        return -1;
    }

}

int at_ble_get_battery_level(void)
{
    if(g_ble_role == BLE_SERVER||g_ble_role == BLE_DUALMODE)
    {
        return bt_gatt_bas_get_battery_level();
    }
    else
    {
        return -1;
    }

}

int at_ble_set_battery_level(int idx, int lvl)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        struct ble_conn_data *conn_data = NULL;

        conn_data = ble_conn_data_get_by_idx(idx);
        if (conn_data == NULL || conn_data->state != BLE_CONN_STATE_CONNECTED)
            return -EINVAL;

        return bt_gatt_bas_set_battery_level(conn_data->conn,lvl);
    }
    else
    {
        return -EINVAL;
    }

}
#endif

#if defined (CONFIG_BT_IAS_SERVER)
#include "ias.h"
static void ias_recv(struct bt_conn *conn, void *buf, u8_t len)
{
    at_report_string("+BLE:IAS:%s\r\n",bt_hex(buf,len));
}

int at_ble_register_ias(void)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        ias_init();
        ias_register_recv_callback(ias_recv);
        return 0;
    }
    else
    {
        return -1;
    }

}

int at_ble_unregister_ias(void)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        ias_deinit();
        return 0;
    }
    else
    {
        return -1;
    }

}
#endif

#if defined (CONFIG_BT_DIS_SERVER)

#include "dis.h"

int at_ble_register_dis(int at_vid_src, int at_vid, int at_pid, int at_pnp_ver)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        dis_init(at_vid_src,at_vid,at_pid,at_pnp_ver);
        return 0;
    }
    else
    {
        return -1;
    }

}

int at_ble_unregister_dis(void)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        dis_deinit();
        return 0;
    }
    else
    {
        return -1;
    }

}

#if defined(CONFIG_BT_SETTINGS) && defined(CONFIG_BT_GATT_DIS_SETTINGS)
int at_ble_dis_set(char* dis_name, char* dis_value, int dis_value_len)
{
    if(g_ble_role==BLE_SERVER||g_ble_role==BLE_DUALMODE)
    {
        return dis_settings_init(dis_name,dis_value,dis_value_len);
    }
    else
    {
        return -EINVAL;
    }

}
#endif
#endif
bool at_ble_host_ready(void)
{
    return g_ble_is_inited == 2;
}

int at_ble_host_start(void)
{
    AT_MODULE_INIT_WAIT(at_wifi_is_busy);

    if (g_ble_is_inited != 0) {
        return 0;
    }
#if (CONFIG_BLE_USING_DYNAMIC_RAM)
    if (p_bt_dev && atomic_test_bit(bt_dev.flags, BT_DEV_READY)) {
#else
    if (atomic_test_bit(bt_dev.flags, BT_DEV_READY)) {
#endif
        bt_enable_cb(0);
        return 0;
    }

    g_ble_is_inited = 1;
#if defined(BL602) || defined(BL702)
    ble_controller_init(configMAX_PRIORITIES - 1);
#else
    btble_controller_init(configMAX_PRIORITIES - 1);
#endif
    hci_driver_init();
    int ret = bt_enable(bt_enable_cb);
    if (ret != 0) {
        g_ble_is_inited = 0;
    }
    return ret;
}

#if defined(CONFIG_ATMODULE_BT_CLASSIC)
static void disconnect_le(struct bt_conn *conn, void *arg)
{
    int *result = arg;
    int err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    if (err && err != -ENOTCONN && !*result) {
        *result = err;
    }
}
#endif

int at_ble_init(int role)
{
#if defined(CONFIG_ATMODULE_BLE_HID)
    if (at_ble_hid_active()) {
        return -EBUSY;
    }
#endif
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_ble_blufi_active()) {
        return -EBUSY;
    }
#endif
    AT_MODULE_INIT_WAIT(at_wifi_is_busy);

    if (g_ble_role == BLE_DISABLE && role != BLE_DISABLE) {
#if defined(CONFIG_ATMODULE_BT_CLASSIC) && defined(CONFIG_BT_SMP)
        if (register_ble_auth(&auth_cb_default, true)) {
            return -EBUSY;
        }
#endif
        if (at_ble_host_start() != 0) {
#if defined(CONFIG_ATMODULE_BT_CLASSIC) && defined(CONFIG_BT_SMP)
            register_ble_auth(&auth_cb_default, false);
#endif
            return -1;
        }
    }
    else {
        if(role ==BLE_DISABLE)
        {
#if defined(CONFIG_ATMODULE_BLE_OTA)
            if (at_ble_ota_active()) {
                return -EBUSY;
            }
#endif
            if (atomic_test_bit(bt_dev.flags, BT_DEV_ENABLE))
            {
                if (g_ble_default_gatts_created) {
                    if (at_ble_gatts_default_set_started(0, false)) {
                        return -1;
                    }
                    g_ble_default_gatts_created = false;
                }
                if (g_ble_role == BLE_CLIENT || g_ble_role == BLE_DUALMODE) {
                    at_ble_scan_stop();
                }

                if(g_ble_role==BLE_SERVER)
                {
                    ble_gatts_srv_clean();
                    at_ble_gatts_service_register(0);

                }

                if(g_ble_role == BLE_DUALMODE)
                {
                    ble_gatts_srv_clean();
                    at_ble_gatts_service_register(0);
                }
                bool keep_host = false;
                int disable_error;
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
                keep_host = at_bredr_active();
                if (keep_host) {
                    disable_error = at_ble_adv_is_active() ? at_ble_adv_stop() : 0;
                    bt_conn_foreach(BT_CONN_TYPE_LE, disconnect_le, &disable_error);
                } else
#endif
                {
                    disable_error = bt_force_disable();
                }
                if (disable_error)
                {
                    return -1;
                }
                else
                {
                    ble_disc_srv_clean();
                    g_ble_discover_pending = false;
                    at_ble_config_default();
#if defined(CONFIG_BT_SMP)
                    memset(&ble_security_params, 0, sizeof(ble_security_params));
#if defined(CONFIG_BLE_AT_CMD)
                    const struct smp_parameters default_smp = {0};
                    ble_set_smp_paramters(&default_smp);
#endif
#endif
                    if (!keep_host) {
                        g_ble_is_inited = 0;
                    }
                }
            }
        }
        else
        {
            return -1;
        }

    }

    g_ble_role = role;

    if(g_ble_role == BLE_CLIENT)
    {
        if(g_ble_disc_srv == NULL)
            g_ble_disc_srv = at_malloc(sizeof(struct ble_client_disc)*BLE_CONN_MAX_NUM);

        if (!g_ble_disc_srv) {
            return -1;
        }
        memset(g_ble_disc_srv, 0, sizeof(struct ble_client_disc)*BLE_CONN_MAX_NUM);
    }

    if(g_ble_role == BLE_SERVER)
    {
        if(g_ble_srv_data == NULL)
            g_ble_srv_data = at_malloc(sizeof(struct ble_srv_data)*BLE_SRV_MAX_NUM);
        if (!g_ble_srv_data) {
            return -1;
        }
        memset(g_ble_srv_data,0,sizeof(struct ble_srv_data)*BLE_SRV_MAX_NUM);

    }

    if(g_ble_role == BLE_DUALMODE)
    {
        if(g_ble_disc_srv == NULL)
            g_ble_disc_srv = at_malloc(sizeof(struct ble_client_disc)*BLE_CONN_MAX_NUM);

        if (!g_ble_disc_srv) {
            return -1;
        }
        memset(g_ble_disc_srv, 0, sizeof(struct ble_client_disc)*BLE_CONN_MAX_NUM);

        if(g_ble_srv_data == NULL)
            g_ble_srv_data = at_malloc(sizeof(struct ble_srv_data)*BLE_SRV_MAX_NUM);
        if (!g_ble_srv_data) {
            return -1;
        }
        memset(g_ble_srv_data,0,sizeof(struct ble_srv_data)*BLE_SRV_MAX_NUM);
    }

#if defined(CONFIG_BT_GATT_CLIENT) && defined(BFLB_BLE_NOTIFY_ALL) && !defined(CONFIG_BT_CLASSIC)
    bt_gatt_register_notification_callback(g_ble_role == BLE_CLIENT || g_ble_role == BLE_DUALMODE
                                            ? ble_gattc_receive_value : NULL);
#endif
    #if defined(BFLB_BLE_MTU_CHANGE_CB)
    bt_gatt_register_mtu_callback(at_bt_gatt_mtu_changed_cb);
    #endif
#if defined(CONFIG_BT_SMP)
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
    if (role == BLE_DISABLE && register_ble_auth(&auth_cb_default, false)) {
        return -1;
    }
#else
    auth_cb_display.cancel = auth_cancel;
    auth_cb_display.pairing_complete = auth_pairing_complete;
    auth_cb_display.pairing_failed = auth_pairing_failed;
    if (bt_conn_auth_cb_register(&auth_cb_display)) {
        return -1;
    }
#endif
#endif

    return 0;
}

int at_ble_start(void)
{
    return 0;
}

int at_ble_stop(void)
{
    return 0;
}

bool at_ble_is_busy(void)
{
    return (g_ble_is_inited == 1);
}

#define BLE_SPP_KV_NAMESPACE "ble"
#define BLE_SPP_KV_KEY       "spp_link"

struct saved_ble_spp_link {
    uint8_t role;
    struct at_ble_spp_config config;
    uint8_t peer[6];
};

static int ble_spp_find_connection(const uint8_t *peer)
{
    int index = -1;

    taskENTER_CRITICAL();
    for (int i = 0; i < BLE_CONN_MAX_NUM; i++) {
        const struct ble_conn_data *link = &g_ble_conn_data[i];
        if (link->valid && link->state == BLE_CONN_STATE_CONNECTED &&
            (!peer || !memcmp(link->addr, peer, sizeof(link->addr)))) {
            if (index >= 0) {
                index = -1;
                break;
            }
            index = i;
        }
    }
    taskEXIT_CRITICAL();
    return index;
}

static bool ble_spp_prepare(int idx, bool subscribe)
{
    const struct at_ble_spp_config *cfg = &at_ble_spp_config;

    if (spp_role == BLE_SERVER) {
        const struct bt_gatt_attr *rx = ble_default_attr(cfg->rx_service, cfg->rx_characteristic, 0);
        return rx && rx->write && (rx->perm & BT_GATT_PERM_WRITE) &&
               (at_ble_gatts_default_send(idx, cfg->tx_service, cfg->tx_characteristic, NULL, 0, false) == 0 ||
                at_ble_gatts_default_send(idx, cfg->tx_service, cfg->tx_characteristic, NULL, 0, true) == 0);
    }

    if (!at_ble_gattc_is_writable(idx, cfg->tx_service, cfg->tx_characteristic, 0)) {
        return false;
    }
    struct ble_discover_data *service = ble_disc_srv_get_char(cfg->rx_service, idx);
    if (!service || !cfg->rx_characteristic || cfg->rx_characteristic > BLE_GATTC_CHAR_MAX_NUM) {
        return false;
    }
    const struct ble_disc_char *rx = &service->disc_char[cfg->rx_characteristic - 1];
    if (!rx->valid || !rx->ccc_handle ||
        !(rx->char_props & (BT_GATT_CHRC_NOTIFY | BT_GATT_CHRC_INDICATE))) {
        return false;
    }
    if (rx->ccc_value == BT_GATT_CCC_NOTIFY || rx->ccc_value == BT_GATT_CCC_INDICATE) {
        return true;
    }
    if (!subscribe) {
        return false;
    }

    for (int i = 0; i < rx->desc_count; i++) {
        if (rx->desc_handles[i] == rx->ccc_handle) {
            uint8_t ccc[2] = { rx->char_props & BT_GATT_CHRC_NOTIFY ?
                               BT_GATT_CCC_NOTIFY : BT_GATT_CCC_INDICATE, 0 };
            return at_ble_gattc_service_write(idx, cfg->rx_service, cfg->rx_characteristic,
                                              i + 1, ccc, sizeof(ccc));
        }
    }
    return false;
}

int at_ble_spp_start(void)
{
    if (g_ble_role != BLE_CLIENT && g_ble_role != BLE_SERVER) {
        return -EINVAL;
    }

    int index = ble_spp_find_connection(NULL);
    spp_role = g_ble_role;
    if (index < 0 || !ble_spp_prepare(index, false)) {
        return -ENOTCONN;
    }
    taskENTER_CRITICAL();
    const struct ble_conn_data *link = ble_conn_data_get_by_idx(index);
    if (!link || link->state != BLE_CONN_STATE_CONNECTED) {
        taskEXIT_CRITICAL();
        return -ENOTCONN;
    }
    memcpy(spp_peer, link->addr, sizeof(spp_peer));
    spp_peer_type = link->addr_type;
    spp_connection = index;
    spp_client_discovered = true;
    spp_next_attempt = 0;
    spp_active = true;
    taskEXIT_CRITICAL();
    return at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
}

bool at_ble_spp_active(void)
{
    return spp_active;
}

void at_ble_spp_report_enter(void)
{
    if (spp_active && at_base_config->sysmsg_cfg.bit.link_state_msg) {
        at_report_string("+BLE_TT_MODE\r\n");
    }
}

void at_ble_spp_stop(void)
{
    taskENTER_CRITICAL();
    spp_active = false;
    spp_connection = -1;
    spp_client_discovered = false;
    spp_pending_length = 0;
    taskEXIT_CRITICAL();
    if (spp_server_advertising) {
        at_ble_adv_stop();
        spp_server_advertising = false;
    }
}

static int ble_spp_reconnect(void)
{
    if (!at_ble_spp_config.reconnect || !at_ble_host_ready()) {
        return at_ble_spp_config.reconnect ? 0 : -1;
    }
    if (at_current_ms_get() < spp_next_attempt) {
        return 0;
    }
    spp_next_attempt = at_current_ms_get() + 1000;

    int idx = ble_spp_find_connection(spp_peer);
    if (idx < 0) {
        if (spp_role == BLE_SERVER) {
            if (!at_ble_adv_is_active() && at_ble_adv_start() == 0) {
                spp_server_advertising = true;
            }
            return 0;
        }

        uint8_t address[sizeof(spp_peer)];
        for (size_t i = 0; i < sizeof(address); i++) {
            address[i] = spp_peer[sizeof(address) - 1 - i];
        }
        if (at_ble_conn(0, address, spp_peer_type, 1) != 1) {
            return 0;
        }
        idx = 0;
    }

    if (spp_role == BLE_CLIENT && !spp_client_discovered) {
        const struct at_ble_spp_config *cfg = &at_ble_spp_config;
        ble_discovery_quiet = true;
        spp_client_discovered = at_ble_gattc_service_discover(idx, 1000, true) &&
            at_ble_gattc_service_char_discover(idx, cfg->tx_service, 1000, true) &&
            (cfg->tx_service == cfg->rx_service ||
             at_ble_gattc_service_char_discover(idx, cfg->rx_service, 1000, true));
        ble_discovery_quiet = false;
        if (!spp_client_discovered) {
            return 0;
        }
    }
    if (ble_spp_prepare(idx, true)) {
        taskENTER_CRITICAL();
        const struct ble_conn_data *link = ble_conn_data_get_by_idx(idx);
        if (link && link->state == BLE_CONN_STATE_CONNECTED &&
            !memcmp(link->addr, spp_peer, sizeof(spp_peer))) {
            spp_connection = idx;
        }
        taskEXIT_CRITICAL();
    }
    return 0;
}

static int ble_spp_write(const uint8_t *data, size_t length)
{
    const struct at_ble_spp_config *cfg = &at_ble_spp_config;
    int index = spp_connection;
    struct bt_conn *conn = ble_conn_ref_by_idx(index);
    if (!conn) {
        if (ble_spp_reconnect() < 0) {
            return -1;
        }
        index = spp_connection;
        conn = ble_conn_ref_by_idx(index);
        if (!conn) {
            return 0;
        }
    }
    int capacity = bt_gatt_get_mtu(conn) - 3;
    bt_conn_unref(conn);
    if (capacity <= 0) {
        return -1;
    }
    for (size_t sent = 0; sent < length;) {
        size_t size = length - sent < (size_t)capacity ? length - sent : (size_t)capacity;
        bool ok;
        if (spp_role == BLE_CLIENT) {
            ok = at_ble_gattc_service_write(index, cfg->tx_service, cfg->tx_characteristic, 0,
                                            (void *)(data + sent), size);
        } else {
            ok = at_ble_gatts_default_send(index, cfg->tx_service, cfg->tx_characteristic,
                                            data + sent, size, false) == 0 ||
                 at_ble_gatts_default_send(index, cfg->tx_service, cfg->tx_characteristic,
                                            data + sent, size, true) == 0;
        }
        if (!ok) {
            return spp_connection < 0 && cfg->reconnect ? (int)sent : -1;
        }
        sent += size;
    }
    return length;
}

int at_ble_spp_send(uint8_t *data, int length)
{
    if (spp_pending_length) {
        int sent = ble_spp_write(spp_pending, spp_pending_length);
        if (sent < 0) {
            return sent;
        }
        spp_pending_length -= sent;
        memmove(spp_pending, spp_pending + sent, spp_pending_length);
    }

    int sent = spp_pending_length ? 0 : ble_spp_write(data, length);
    if (sent < 0) {
        return sent;
    }
    size_t unsent = length - sent;
    if (unsent > sizeof(spp_pending) - spp_pending_length) {
        return -ENOBUFS;
    }
    if (unsent) {
        memcpy(spp_pending + spp_pending_length, data + sent, unsent);
        spp_pending_length += unsent;
    }
    return length;
}

int at_ble_spp_save(int role, const struct at_ble_spp_config *config, const uint8_t *peer)
{
    struct saved_ble_spp_link stored = {0};
    if (role) {
        stored.role = role;
        stored.config = *config;
        memcpy(stored.peer, peer, sizeof(stored.peer));
    }
    /* A role of zero also replaces a stale saved link with an explicit disabled record. */
    return at_kv_set(BLE_SPP_KV_NAMESPACE, BLE_SPP_KV_KEY, AT_KV_BINARY, &stored, sizeof(stored));
}

void at_ble_spp_restore(void)
{
    struct saved_ble_spp_link stored;
    uint8_t type;
    void *value = NULL;
    int size = at_kv_get(BLE_SPP_KV_NAMESPACE, BLE_SPP_KV_KEY, &type, &value);
    if (size != sizeof(stored) || type != AT_KV_BINARY) {
        free(value);
        return;
    }
    memcpy(&stored, value, sizeof(stored));
    free(value);
    if ((stored.role != BLE_CLIENT && stored.role != BLE_SERVER) || at_ble_init(stored.role)) {
        return;
    }
    uint64_t start = at_current_ms_get();
    while (!at_ble_host_ready() && at_current_ms_get() - start < 5000) {
        vTaskDelay(1);
    }
    if (!at_ble_host_ready()) {
        return;
    }
    at_ble_config->work_role = stored.role;
    if (stored.role == BLE_SERVER &&
        (!at_ble_gatts_create_default() || at_ble_gatts_default_set_started(0, true))) {
        return;
    }

    at_ble_spp_config = stored.config;
    spp_role = stored.role;
    memcpy(spp_peer, stored.peer, sizeof(spp_peer));
    spp_peer_type = BT_ADDR_LE_PUBLIC;
    spp_next_attempt = 0;
    spp_active = true;
    at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
}
