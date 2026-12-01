#ifndef AT_MQTT_WS_H
#define AT_MQTT_WS_H

#include <stdbool.h>
#include "mqtt.h"

typedef struct {
    struct custom_socket_handle transport;
    uint8_t tx[520], hdr[10], control[125];
    size_t tx_len, tx_sent, tx_payload, hdr_used, control_len;
    uint64_t remaining;
    uint8_t opcode;
    bool fragmented, pong;
} at_mqtt_ws_t;

int at_mqtt_ws_open(at_mqtt_ws_t *ws, struct custom_socket_handle *transport, const char *host,
                    unsigned port, const char *path, uint64_t deadline);
ssize_t at_mqtt_ws_send(at_mqtt_ws_t *ws, const void *buf, size_t len);
ssize_t at_mqtt_ws_recv(at_mqtt_ws_t *ws, void *buf, size_t len);
#endif
