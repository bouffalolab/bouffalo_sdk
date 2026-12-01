#ifndef AT_BLE_BLUFI_H
#define AT_BLE_BLUFI_H

#include <stdbool.h>

#define AT_BLUFI_NAME_MAX 26

bool at_ble_blufi_active(void);
int at_ble_blufi_start(int auth_floor, const char *name);
int at_ble_blufi_stop(void);
void at_ble_blufi_scan_done(void);

#endif
