/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include "bt_uuid.h"
#include "conn.h"
#include "gatt.h"
#include "att.h"
#include "hci_core.h"
#include "hogp.h"

enum {
    KEYBOARD_REPORT_ID = 1,
    MOUSE_REPORT_ID,
    CONSUMER_REPORT_ID,
};

enum {
    REPORT_INPUT = 1,
    REPORT_OUTPUT,
    PROTOCOL_BOOT = 0,
    PROTOCOL_REPORT = 1,
    HID_SUSPEND = 0,
    HID_EXIT_SUSPEND = 1,
};

#define HID_READ      (BT_GATT_PERM_READ | BT_GATT_PERM_READ_ENCRYPT)
#define HID_WRITE     (BT_GATT_PERM_WRITE | BT_GATT_PERM_WRITE_ENCRYPT)
#define HID_READ_WRITE (HID_READ | HID_WRITE)
#define INPUT_PROPS   (BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY)
#define OUTPUT_PROPS  (BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP)
#define PROTOCOL_WRITE_PROPS (BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE_WITHOUT_RESP)

struct hogp_peer_state {
    uint32_t generation;
    uint8_t keyboard[2 + HOGP_KEY_COUNT];
    uint8_t mouse_buttons;
    uint8_t consumer[2];
    uint8_t leds;
    bool boot_protocol;
    bool suspended;
};

static struct hogp_peer_state peers[CONFIG_BT_MAX_CONN];
static bool service_registered;

static const uint8_t hid_information[] = { 0x11, 0x01, 0x00, 0x02 };
static const uint8_t keyboard_ref[] = { KEYBOARD_REPORT_ID, REPORT_INPUT };
static const uint8_t keyboard_led_ref[] = { KEYBOARD_REPORT_ID, REPORT_OUTPUT };
static const uint8_t mouse_ref[] = { MOUSE_REPORT_ID, REPORT_INPUT };
static const uint8_t consumer_ref[] = { CONSUMER_REPORT_ID, REPORT_INPUT };

static const uint8_t report_map[] = {
    0x05, 0x01,                   /* Generic Desktop */
    0x09, 0x06, 0xa1, 0x01,       /* Keyboard application */
    0x85, KEYBOARD_REPORT_ID,
    0x05, 0x07,                   /* Keyboard/Keypad usages */
    0x19, 0xe0, 0x29, 0xe7,
    0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02, /* Modifier bits */
    0x75, 0x08, 0x95, 0x01, 0x81, 0x01, /* Reserved byte */
    0x19, 0x00, 0x2a, 0xff, 0x00,
    0x15, 0x00, 0x26, 0xff, 0x00,
    0x75, 0x08, 0x95, HOGP_KEY_COUNT, 0x81, 0x00,
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, /* Keyboard LEDs */
    0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x05, 0x91, 0x02,
    0x75, 0x03, 0x95, 0x01, 0x91, 0x01, 0xc0,

    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, /* Mouse application */
    0x85, MOUSE_REPORT_ID,
    0x09, 0x01, 0xa1, 0x00,       /* Pointer physical collection */
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03,
    0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x03, 0x81, 0x02,
    0x75, 0x05, 0x95, 0x01, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
    0x15, 0x81, 0x25, 0x7f,
    0x75, 0x08, 0x95, 0x03, 0x81, 0x06, /* Relative X, Y and wheel */
    0xc0, 0xc0,

    0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, /* Consumer Control */
    0x85, CONSUMER_REPORT_ID,
    0x19, 0x00, 0x2a, HOGP_CONSUMER_USAGE_MAX & 0xff, HOGP_CONSUMER_USAGE_MAX >> 8,
    0x15, 0x00, 0x26, HOGP_CONSUMER_USAGE_MAX & 0xff, HOGP_CONSUMER_USAGE_MAX >> 8,
    0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xc0,
};

static struct hogp_peer_state *get_peer(struct bt_conn *conn)
{
    struct bt_conn_info info;

    if (!conn || bt_conn_get_info(conn, &info) || info.type != BT_CONN_TYPE_LE) {
        return NULL;
    }
    return &peers[bt_conn_index(conn)];
}

static struct hogp_peer_state snapshot_peer(const struct hogp_peer_state *peer)
{
    unsigned int key = irq_lock();
    struct hogp_peer_state snapshot = *peer;

    irq_unlock(key);
    return snapshot;
}

static void save_input(struct hogp_peer_state *peer, uint32_t generation,
                       uint8_t *report, const uint8_t *value, size_t len)
{
    unsigned int key = irq_lock();

    if (peer->generation == generation) {
        memcpy(report, value, len);
    }
    irq_unlock(key);
}

static ssize_t read_information(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset,
                             hid_information, sizeof(hid_information));
}

static ssize_t read_report_map(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, report_map, sizeof(report_map));
}

static ssize_t read_report_reference(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                     void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, attr->user_data, 2);
}

static ssize_t read_keyboard(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset)
{
    const struct hogp_peer_state *peer = get_peer(conn);

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }

    const struct hogp_peer_state state = snapshot_peer(peer);

    return bt_gatt_attr_read(conn, attr, buf, len, offset, state.keyboard, sizeof(state.keyboard));
}

static ssize_t read_mouse(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset)
{
    const struct hogp_peer_state *peer = get_peer(conn);

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }
    const struct hogp_peer_state state = snapshot_peer(peer);
    const uint8_t value[] = { state.mouse_buttons, 0, 0, 0 };
    size_t size = !bt_uuid_cmp(attr->uuid, BT_UUID_HIDS_BOOT_MOUSE_IN_REPORT) ? 3 : sizeof(value);

    return bt_gatt_attr_read(conn, attr, buf, len, offset, value, size);
}

static ssize_t read_consumer(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset)
{
    const struct hogp_peer_state *peer = get_peer(conn);

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }

    const struct hogp_peer_state state = snapshot_peer(peer);

    return bt_gatt_attr_read(conn, attr, buf, len, offset, state.consumer, sizeof(state.consumer));
}

static ssize_t read_leds(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                         void *buf, uint16_t len, uint16_t offset)
{
    const struct hogp_peer_state *peer = get_peer(conn);

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }

    const struct hogp_peer_state state = snapshot_peer(peer);

    return bt_gatt_attr_read(conn, attr, buf, len, offset, &state.leds, sizeof(state.leds));
}

static ssize_t read_protocol(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset)
{
    const struct hogp_peer_state *peer = get_peer(conn);

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }
    uint8_t mode = snapshot_peer(peer).boot_protocol ? PROTOCOL_BOOT : PROTOCOL_REPORT;

    return bt_gatt_attr_read(conn, attr, buf, len, offset, &mode, sizeof(mode));
}

static ssize_t write_hid_byte(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                              const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
    struct hogp_peer_state *peer = get_peer(conn);
    const uint8_t *value = buf;

    if (!peer) {
        return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
    }

    if (offset != 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    if (len != 1) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }
    if (!bt_uuid_cmp(attr->uuid, BT_UUID_HIDS_PROTOCOL_MODE)) {
        if (*value != PROTOCOL_BOOT && *value != PROTOCOL_REPORT) {
            return BT_GATT_ERR(BT_ATT_ERR_WRITE_REQ_REJECTED);
        }
        unsigned int key = irq_lock();

        peer->boot_protocol = *value == PROTOCOL_BOOT;
        irq_unlock(key);
    } else if (!bt_uuid_cmp(attr->uuid, BT_UUID_HIDS_CTRL_POINT)) {
        if (*value != HID_SUSPEND && *value != HID_EXIT_SUSPEND) {
            return BT_GATT_ERR(BT_ATT_ERR_WRITE_REQ_REJECTED);
        }
        unsigned int key = irq_lock();

        peer->suspended = *value == HID_SUSPEND;
        irq_unlock(key);
    } else {
        unsigned int key = irq_lock();

        peer->leds = *value & 0x1f;
        irq_unlock(key);
    }
    return len;
}

enum {
    KEYBOARD_INPUT_VALUE = 10,
    MOUSE_INPUT_VALUE = 17,
    CONSUMER_INPUT_VALUE = 21,
    BOOT_KEYBOARD_INPUT_VALUE = 25,
    BOOT_MOUSE_INPUT_VALUE = 30,
};

static struct bt_gatt_attr hid_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_HIDS),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_INFO, BT_GATT_CHRC_READ,
                           HID_READ, read_information, NULL, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT_MAP, BT_GATT_CHRC_READ,
                           HID_READ, read_report_map, NULL, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_CTRL_POINT, BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           HID_WRITE, NULL, write_hid_byte, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_PROTOCOL_MODE, PROTOCOL_WRITE_PROPS,
                           HID_READ_WRITE, read_protocol, write_hid_byte, NULL),

    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, INPUT_PROPS,
                           HID_READ, read_keyboard, NULL, NULL),
    BT_GATT_CCC(NULL, HID_READ_WRITE),
    BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, HID_READ, read_report_reference, NULL,
                       (void *)keyboard_ref),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, OUTPUT_PROPS,
                           HID_READ_WRITE, read_leds, write_hid_byte, NULL),
    BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, HID_READ, read_report_reference, NULL,
                       (void *)keyboard_led_ref),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, INPUT_PROPS,
                           HID_READ, read_mouse, NULL, NULL),
    BT_GATT_CCC(NULL, HID_READ_WRITE),
    BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, HID_READ, read_report_reference, NULL,
                       (void *)mouse_ref),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, INPUT_PROPS,
                           HID_READ, read_consumer, NULL, NULL),
    BT_GATT_CCC(NULL, HID_READ_WRITE),
    BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, HID_READ, read_report_reference, NULL,
                       (void *)consumer_ref),

    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_BOOT_KB_IN_REPORT, INPUT_PROPS,
                           HID_READ, read_keyboard, NULL, NULL),
    BT_GATT_CCC(NULL, HID_READ_WRITE),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_BOOT_KB_OUT_REPORT, OUTPUT_PROPS,
                           HID_READ_WRITE, read_leds, write_hid_byte, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_BOOT_MOUSE_IN_REPORT, INPUT_PROPS,
                           HID_READ, read_mouse, NULL, NULL),
    BT_GATT_CCC(NULL, HID_READ_WRITE),
};

static struct bt_gatt_service hid_service = BT_GATT_SERVICE(hid_attrs);

static void clear_peer_state(struct bt_conn *conn)
{
    struct hogp_peer_state *peer = get_peer(conn);

    if (peer) {
        unsigned int key = irq_lock();
        uint32_t generation = peer->generation + 1;

        memset(peer, 0, sizeof(*peer));
        peer->generation = generation;
        irq_unlock(key);
    }
}

static void hogp_connected(struct bt_conn *conn, uint8_t err)
{
    if (!err) {
        clear_peer_state(conn);
    }
}

static void hogp_disconnected(struct bt_conn *conn, uint8_t reason)
{
    (void)reason;
    clear_peer_state(conn);
}

static struct bt_conn_cb hogp_callbacks = {
    .connected = hogp_connected,
    .disconnected = hogp_disconnected,
};

int hogp_register(void)
{
    int err;

    if (!bt_is_ready()) {
        return -EAGAIN;
    }
    if (service_registered) {
        bt_conn_cb_register(&hogp_callbacks);
        return 0;
    }

    /* Bonded clients' CCC settings are keyed by the descriptor handle. */
    for (size_t i = 0; i < ARRAY_SIZE(hid_attrs); i++) {
        uint16_t handle = hid_attrs[i].handle;

        if (handle && bt_gatt_find_attr(handle)) {
            return -EADDRINUSE;
        }
    }
    err = bt_gatt_service_register(&hid_service);
    if (err) {
        return err;
    }
    service_registered = true;
    bt_conn_cb_register(&hogp_callbacks);
    return 0;
}

int hogp_unregister(void)
{
    int err;

    if (!service_registered) {
        return 0;
    }

    if (!bt_is_ready()) {
        return -EAGAIN;
    }
    err = bt_gatt_service_unregister(&hid_service);
    if (err && err != -ENOENT) {
        return err;
    }
    bt_conn_cb_unregister(&hogp_callbacks);
    service_registered = false;
    memset(peers, 0, sizeof(peers));
    return 0;
}

static int send_report(struct bt_conn *conn, const struct hogp_peer_state *peer,
                       unsigned int attr_index, const uint8_t *data, uint16_t len)
{
    const struct bt_gatt_attr *attr = &hid_attrs[attr_index];

    if (bt_conn_get_security(conn) < BT_SECURITY_L2) {
        return -EACCES;
    }
    if (peer->suspended || !bt_gatt_is_subscribed(conn, attr, BT_GATT_CCC_NOTIFY)) {
        return -EAGAIN;
    }
    return bt_gatt_notify(conn, attr, data, len);
}

int hogp_send_keyboard(struct bt_conn *conn, uint8_t modifiers, const uint8_t keys[HOGP_KEY_COUNT])
{
    struct hogp_peer_state *peer = get_peer(conn);

    if (!service_registered || !peer) {
        return -ENOTCONN;
    }

    if (!keys) {
        return -EINVAL;
    }
    const struct hogp_peer_state state = snapshot_peer(peer);
    unsigned int attr = state.boot_protocol ? BOOT_KEYBOARD_INPUT_VALUE : KEYBOARD_INPUT_VALUE;
    uint8_t value[sizeof(peer->keyboard)] = { modifiers, 0 };

    memcpy(value + 2, keys, HOGP_KEY_COUNT);
    int err = send_report(conn, &state, attr, value, sizeof(value));
    if (!err) {
        save_input(peer, state.generation, peer->keyboard, value, sizeof(value));
    }
    return err;
}

int hogp_send_mouse(struct bt_conn *conn, uint8_t buttons, int8_t x, int8_t y, int8_t wheel)
{
    struct hogp_peer_state *peer = get_peer(conn);

    if (!service_registered || !peer) {
        return -ENOTCONN;
    }

    const struct hogp_peer_state state = snapshot_peer(peer);
    const uint8_t value[] = { buttons, (uint8_t)x, (uint8_t)y, (uint8_t)wheel };
    unsigned int attr = state.boot_protocol ? BOOT_MOUSE_INPUT_VALUE : MOUSE_INPUT_VALUE;
    uint16_t len = state.boot_protocol ? 3 : sizeof(value);

    if (buttons > HOGP_MOUSE_BUTTON_MASK || x == INT8_MIN || y == INT8_MIN ||
        wheel == INT8_MIN || (state.boot_protocol && wheel != 0)) {
        return -EINVAL;
    }

    int err = send_report(conn, &state, attr, value, len);
    if (!err) {
        save_input(peer, state.generation, &peer->mouse_buttons, &buttons, sizeof(buttons));
    }
    return err;
}

int hogp_send_consumer(struct bt_conn *conn, uint16_t usage)
{
    struct hogp_peer_state *peer = get_peer(conn);

    if (!service_registered || !peer) {
        return -ENOTCONN;
    }

    const struct hogp_peer_state state = snapshot_peer(peer);

    if (usage > HOGP_CONSUMER_USAGE_MAX || state.boot_protocol) {
        return -EINVAL;
    }

    const uint8_t value[] = { usage & 0xff, usage >> 8 };
    int err = send_report(conn, &state, CONSUMER_INPUT_VALUE, value, sizeof(value));
    if (!err) {
        save_input(peer, state.generation, peer->consumer, value, sizeof(value));
    }
    return err;
}
