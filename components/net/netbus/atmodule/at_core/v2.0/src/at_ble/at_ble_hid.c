#include <errno.h>
#include <FreeRTOS.h>
#include <task.h>

#include "bluetooth.h"
#include "conn.h"
#include "hci_host.h"
#include "dis.h"
#include "hogp.h"
#include "at_main.h"
#include "at_ble_config.h"
#include "at_ble_main.h"
#include "at_ble_hid.h"
#if defined(CONFIG_ATMODULE_BLUFI)
#include "at_ble_blufi.h"
#endif
#if defined(CONFIG_ATMODULE_BLE_OTA)
#include "at_ble_ota.h"
#endif

#define AT_BLE_HID_HOST_TIMEOUT_MS        5000
#define AT_BLE_HID_DISCONNECT_TIMEOUT_MS  3000

enum at_ble_hid_state {
    HID_DISABLED,
    HID_RUNNING,
    HID_STOPPING,
};

static enum at_ble_hid_state hid_state;
static struct bt_conn *hid_peer;

bool at_ble_hid_active(void)
{
    taskENTER_CRITICAL();
    bool active = hid_state != HID_DISABLED;
    taskEXIT_CRITICAL();
    return active;
}

struct bt_conn *at_ble_hid_peer_get(void)
{
    taskENTER_CRITICAL();
    struct bt_conn *peer = hid_state == HID_RUNNING && hid_peer ? bt_conn_ref(hid_peer) : NULL;
    taskEXIT_CRITICAL();
    return peer;
}

bool at_ble_hid_connected(struct bt_conn *conn)
{
    taskENTER_CRITICAL();
    bool active = hid_state != HID_DISABLED;
    bool accept = hid_state == HID_RUNNING && !hid_peer;
    if (accept) {
        hid_peer = bt_conn_ref(conn);
    }
    taskEXIT_CRITICAL();

    if (!active) {
        return false;
    }
    if (accept) {
        at_report_string("+BLEHIDCONN\r\n");
    } else {
        bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    }
    return true;
}

bool at_ble_hid_disconnected(struct bt_conn *conn)
{
    taskENTER_CRITICAL();
    bool active = hid_state != HID_DISABLED;
    bool release = conn == hid_peer;
    if (release) {
        hid_peer = NULL;
    }
    taskEXIT_CRITICAL();

    if (release) {
        bt_conn_unref(conn);
        at_report_string("+BLEHIDDISCONN\r\n");
    }
    return active;
}

int at_ble_hid_start(void)
{
    static const uint8_t name[] = "BFLB-HID";
    const struct bt_data ad[] = {
        BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR | BT_LE_AD_GENERAL),
        BT_DATA_BYTES(BT_DATA_UUID16_ALL, 0x12, 0x18),
        BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE, 0xc0, 0x03),
    };
    static const struct bt_data sd[] = {
        BT_DATA(BT_DATA_NAME_COMPLETE, name, sizeof(name) - 1),
    };
    static const struct bt_le_adv_param adv = {
        .id = BT_ID_DEFAULT,
        .options = BT_LE_ADV_OPT_CONNECTABLE | BT_LE_ADV_OPT_USE_IDENTITY,
        .interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
        .interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
    };

    if (hid_state != HID_DISABLED) {
        return hid_state == HID_RUNNING ? 0 : -EBUSY;
    }
    if (at_ble_config->work_role != BLE_DISABLE) {
        return -EBUSY;
    }
#if defined(CONFIG_ATMODULE_BLUFI)
    if (at_ble_blufi_active()) {
        return -EBUSY;
    }
#endif
#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (at_ble_ota_active()) {
        return -EBUSY;
    }
#endif

    int err = at_ble_host_start();
    if (err) {
        return err;
    }
    uint64_t start = at_current_ms_get();
    while (!at_ble_host_ready()) {
        if (at_current_ms_get() - start >= AT_BLE_HID_HOST_TIMEOUT_MS) {
            return -ETIMEDOUT;
        }
        vTaskDelay(1);
    }
    if (at_ble_adv_is_active() || bt_conn_get_remote_dev_info(NULL, BT_CONN_TYPE_LE) > 0) {
        return -EBUSY;
    }

    err = hogp_register();
    if (err) {
        return err;
    }
    /* Use the SDK Device Information Service's default PnP ID. */
    dis_init(DIS_PNP_VID_SRC, 0x0a38, 0x0707, 0);

    taskENTER_CRITICAL();
    hid_state = HID_RUNNING;
    taskEXIT_CRITICAL();
    err = bt_le_adv_start(&adv, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
    if (err) {
        at_ble_hid_stop();
    }
    return err;
}

int at_ble_hid_stop(void)
{
    if (hid_state == HID_DISABLED) {
        return 0;
    }

    int err = bt_le_adv_stop();
    if (err) {
        return err;
    }

    taskENTER_CRITICAL();
    hid_state = HID_STOPPING;
    struct bt_conn *peer = hid_peer ? bt_conn_ref(hid_peer) : NULL;
    taskEXIT_CRITICAL();
    if (peer) {
        err = bt_conn_disconnect(peer, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        bt_conn_unref(peer);
        if (err && err != -ENOTCONN) {
            return err;
        }
    }

    uint64_t start = at_current_ms_get();
    for (;;) {
        taskENTER_CRITICAL();
        bool disconnected = hid_peer == NULL;
        taskEXIT_CRITICAL();
        if (disconnected && bt_conn_get_remote_dev_info(NULL, BT_CONN_TYPE_LE) == 0) {
            break;
        }
        if (at_current_ms_get() - start >= AT_BLE_HID_DISCONNECT_TIMEOUT_MS) {
            return -ETIMEDOUT;
        }
        vTaskDelay(1);
    }

    err = hogp_unregister();
    if (err) {
        return err;
    }
    dis_deinit();

    taskENTER_CRITICAL();
    hid_state = HID_DISABLED;
    taskEXIT_CRITICAL();
    return 0;
}
