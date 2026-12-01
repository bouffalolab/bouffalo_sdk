#ifndef AT_BLE_HID_H
#define AT_BLE_HID_H

#include <stdbool.h>

struct bt_conn;
struct bt_conn *at_ble_hid_peer_get(void);
bool at_ble_hid_active(void);
int at_ble_hid_start(void);
int at_ble_hid_stop(void);
bool at_ble_hid_connected(struct bt_conn *conn);
bool at_ble_hid_disconnected(struct bt_conn *conn);

#endif
