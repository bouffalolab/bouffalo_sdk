#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <FreeRTOS.h>
#include <task.h>

#include "types.h"
#include "bluetooth.h"
#include "conn.h"
#include "gatt.h"
#include "att.h"
#include "hci_host.h"
#include "partition.h"
#include "oad.h"
#include "oad_main.h"
#include "oad_service.h"
#include "at_ble_ota.h"
#include "at_bt_conn.h"
#if defined(CONFIG_ATMODULE_BLUFI)
#include "at_ble_blufi.h"
#endif

#define OAD_HASH_SIZE             32
#define OAD_DISCONNECT_TIMEOUT_MS 3000

enum oad_state {
    OAD_DISABLED,
    OAD_ENABLED,
    OAD_STOPPING,
};

static enum oad_state oad_state;
static bool oad_initialized;
static bool upgrade_committed;
static struct bt_conn *oad_peer;

static oad_upper_recv_cb oad_receive_cb;
static oad_disc_cb oad_disconnect_cb;
static uint32_t image_size_limit;
static bool receiving_image;

/* The BL616 OAD engine uses this partition snapshot for the whole upload. */
extern pt_table_id_type active_id;
extern pt_table_stuff_config pt_table_stuff[2];
extern struct oad_env_tag oad_env;

static ssize_t oad_write_gatt(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf, u16_t len,
                              u16_t offset, u8_t flags)
{
    const uint8_t *packet = buf;

    taskENTER_CRITICAL();
    bool allowed = oad_state == OAD_ENABLED && conn == oad_peer && !upgrade_committed;
    taskEXIT_CRITICAL();

    if (!allowed || offset != 0) {
        return BT_GATT_ERR(BT_ATT_ERR_WRITE_NOT_PERMITTED);
    }
    if (len == 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }

    switch (packet[0]) {
        case OAD_CMD_IMAG_IDENTITY: {
            struct oad_image_identity_t identity;

            if (len != 1 + sizeof(identity)) {
                return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
            }
            memcpy(&identity, packet + 1, sizeof(identity));
            if (identity.file_size <= OAD_HASH_SIZE || identity.file_size > image_size_limit) {
                return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
            }
            oad_disconnect_cb(conn, 0);
            receiving_image = false;
            break;
        }
        case OAD_CMD_IMAG_BLOCK_RESP: {
            if (!receiving_image || len < 2) {
                return BT_GATT_ERR(BT_ATT_ERR_WRITE_NOT_PERMITTED);
            }
            if (packet[1] == OAD_ABORT) {
                /* Let OAD release the transfer on disconnect. */
                bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
                return len;
            }

            struct oad_block_rsp_t block;
            const size_t header_size = 1 + OAD_BLK_RSP_DATA_OFFSET;
            if (len <= header_size) {
                return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
            }
            memcpy(&block, packet + 1, OAD_BLK_RSP_DATA_OFFSET);
            if (block.status != OAD_SUCC || block.data_size != len - header_size ||
                block.file_offset != oad_env.upgrd_offset || block.file_offset >= oad_env.upgrd_file_size ||
                block.data_size > oad_env.upgrd_file_size - block.file_offset) {
                return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
            }
            break;
        }
        case OAD_CMD_IMAG_INFO:
            break;
        default:
            return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    }

    oad_receive_cb(conn, packet, len);
    return len;
}

static struct bt_gatt_attr oad_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_OAD),
    BT_GATT_CHARACTERISTIC(BT_UUID_OAD_DATA_IN, BT_GATT_CHRC_WRITE_WITHOUT_RESP, BT_GATT_PERM_WRITE, NULL,
                           oad_write_gatt, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_OAD_DATA_OUT, BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_NONE, NULL, NULL, NULL),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
};
static struct bt_gatt_service oad_service = BT_GATT_SERVICE(oad_attrs);

void bt_oad_register_recv_cb(oad_upper_recv_cb callback)
{
    oad_receive_cb = callback;
}

void bt_oad_register_disc_cb(oad_disc_cb callback)
{
    oad_disconnect_cb = callback;
}

void bt_oad_service_enable(void)
{
    /* Register the GATT attributes after the OAD engine has initialized. */
}

void bt_oad_notify(struct bt_conn *conn, const void *data, u16_t len)
{
    const uint8_t *packet = data;

    if (packet[0] == OAD_CMD_IMAG_BLOCK_REQ) {
        receiving_image = true;
    } else if (packet[0] == OAD_CMD_IMAG_UPGRD_END) {
        struct oad_upgrd_end_t result;

        memcpy(&result, packet + 1, sizeof(result));
        receiving_image = false;
        if (result.status == OAD_SUCC) {
            taskENTER_CRITICAL();
            upgrade_committed = true;
            taskEXIT_CRITICAL();
        }
    }
    bt_gatt_notify(conn, &oad_attrs[4], data, len);
}

static void oad_mtu_exchange_complete(struct bt_conn *conn, u8_t err, struct bt_gatt_exchange_params *params)
{
}

bool at_ble_ota_connected(struct bt_conn *conn)
{
    static struct bt_gatt_exchange_params mtu = { .func = oad_mtu_exchange_complete };

    taskENTER_CRITICAL();
    bool is_ota = oad_state != OAD_DISABLED;
    bool attach = oad_state == OAD_ENABLED && !oad_peer && !upgrade_committed;
    if (attach) {
        oad_peer = at_bt_conn_acquire(conn);
        receiving_image = false;
    }
    taskEXIT_CRITICAL();

    if (attach) {
        bt_gatt_exchange_mtu(conn, &mtu);
    } else if (is_ota) {
        bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    }
    return is_ota;
}

bool at_ble_ota_disconnected(struct bt_conn *conn, uint8_t reason)
{
    taskENTER_CRITICAL();
    bool is_ota = conn == oad_peer;
    taskEXIT_CRITICAL();
    if (!is_ota) {
        return false;
    }

    oad_disconnect_cb(conn, reason);
    receiving_image = false;

    taskENTER_CRITICAL();
    AT_BT_CONN_REF(peer, oad_peer == conn ? oad_peer : NULL);
    if (peer) {
        oad_peer = NULL;
    }
    taskEXIT_CRITICAL();
    return true;
}

bool at_ble_ota_active(void)
{
    taskENTER_CRITICAL();
    bool active = oad_state != OAD_DISABLED;
    taskEXIT_CRITICAL();
    return active;
}

static bool oad_check_image_version(u32_t current_version, u32_t new_version)
{
    return true;
}

int at_ble_ota_start(const char *name)
{
    const struct bt_data ad[] = {
        BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR | BT_LE_AD_GENERAL),
        BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_128_ENCODE(0x00070000, 0x0745, 0x4650, 0x8d93, 0xdf59be2fc10a)),
    };
    struct bt_data sd = BT_DATA(BT_DATA_NAME_COMPLETE, name, strlen(name));
    const struct bt_le_adv_param adv = {
        .id = BT_ID_DEFAULT,
        .options = BT_LE_ADV_OPT_CONNECTABLE | BT_LE_ADV_OPT_USE_IDENTITY,
        .interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
        .interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
    };
    pt_table_entry_config entry;

    if (oad_state != OAD_DISABLED) {
        return oad_state == OAD_ENABLED ? 0 : -1;
    }
#if defined(CONFIG_ATMODULE_OTA)
    if (at_uart_ota_active()) {
        return -1;
    }
#endif

#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_ble_blufi_active()) {
        return -1;
    }
#endif
    if (at_ble_host_start() != 0) {
        return -1;
    }
    for (unsigned int elapsed = 0; !at_ble_host_ready(); elapsed += 10) {
        if (elapsed >= 5000) {
            return -1;
        }
        vTaskDelay(pdMS_TO_TICKS(10) ? pdMS_TO_TICKS(10) : 1);
    }
    if (at_ble_adv_is_active()) {
        return -1;
    }

    active_id = pt_table_get_active_partition_need_lock(pt_table_stuff);
    if (active_id == PT_TABLE_ID_INVALID ||
        pt_table_get_active_entries_by_name(&pt_table_stuff[active_id], (uint8_t *)"FW", &entry) != 0 ||
        entry.active_index > 1 || !entry.start_address[!entry.active_index] ||
        entry.max_len[!entry.active_index] <= OAD_HASH_SIZE) {
        return -1;
    }
    image_size_limit = entry.max_len[!entry.active_index];

    if (!oad_initialized) {
        oad_service_enable(oad_check_image_version);
        if (!oad_receive_cb || !oad_disconnect_cb || active_id == PT_TABLE_ID_INVALID) {
            return -1;
        }
        oad_initialized = true;
    }

    for (size_t i = 0; i < ARRAY_SIZE(oad_attrs); i++) {
        oad_attrs[i].handle = 0;
    }
    if (bt_gatt_service_register(&oad_service) != 0) {
        return -1;
    }

    taskENTER_CRITICAL();
    oad_state = OAD_ENABLED;
    taskEXIT_CRITICAL();
    if (bt_le_adv_start(&adv, ad, ARRAY_SIZE(ad), &sd, 1) == 0) {
        return 0;
    }

    at_ble_ota_stop();
    return -1;
}

int at_ble_ota_stop(void)
{
    taskENTER_CRITICAL();
    if (oad_state == OAD_DISABLED || upgrade_committed) {
        bool committed = upgrade_committed;
        taskEXIT_CRITICAL();
        return committed ? -1 : 0;
    }
    oad_state = OAD_STOPPING;
    AT_BT_CONN_REF(peer, at_bt_conn_acquire(oad_peer));
    taskEXIT_CRITICAL();

    int result = bt_le_adv_stop();
    if (peer) {
        bt_conn_disconnect(peer, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        at_bt_conn_release(&peer);
    }
    if (result != 0) {
        return -1;
    }

    for (unsigned int elapsed = 0;; elapsed += 10) {
        taskENTER_CRITICAL();
        bool disconnected = oad_peer == NULL;
        bool committed = upgrade_committed;
        taskEXIT_CRITICAL();
        if (committed || elapsed >= OAD_DISCONNECT_TIMEOUT_MS) {
            return -1;
        }
        if (disconnected) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(10) ? pdMS_TO_TICKS(10) : 1);
    }

    if (bt_gatt_service_unregister(&oad_service) != 0) {
        return -1;
    }
    taskENTER_CRITICAL();
    oad_state = OAD_DISABLED;
    taskEXIT_CRITICAL();
    return 0;
}
