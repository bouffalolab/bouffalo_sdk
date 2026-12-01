#ifndef AT_BLE_SPP_H
#define AT_BLE_SPP_H

#include <stdbool.h>
#include <stdint.h>

struct at_ble_spp_config {
    uint8_t tx_service;
    uint8_t tx_characteristic;
    uint8_t rx_service;
    uint8_t rx_characteristic;
    uint8_t reconnect;
};

extern struct at_ble_spp_config at_ble_spp_config;
int at_ble_spp_start(void);
void at_ble_spp_report_enter(void);
void at_ble_spp_stop(void);
bool at_ble_spp_active(void);
int at_ble_spp_send(uint8_t *data, int length);
int at_ble_spp_save(int role, const struct at_ble_spp_config *config, const uint8_t *peer);
void at_ble_spp_restore(void);

#endif
