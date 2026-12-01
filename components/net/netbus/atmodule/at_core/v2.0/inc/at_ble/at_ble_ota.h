#ifndef AT_BLE_OTA_H
#define AT_BLE_OTA_H

#include <stdbool.h>
#include <stdint.h>

#define AT_BLE_OTA_NAME_MAX 29

struct bt_conn;

int at_ble_ota_start(const char *name);
int at_ble_ota_stop(void);
bool at_ble_ota_active(void);
bool at_ble_ota_connected(struct bt_conn *conn);
bool at_ble_ota_disconnected(struct bt_conn *conn, uint8_t reason);

int at_ble_host_start(void);
bool at_ble_host_ready(void);
bool at_ble_adv_is_active(void);

#if defined(CONFIG_ATMODULE_OTA)
bool at_uart_ota_active(void);
#endif

#endif
