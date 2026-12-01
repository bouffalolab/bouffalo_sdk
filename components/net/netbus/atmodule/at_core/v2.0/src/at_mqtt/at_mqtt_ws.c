#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include <mbedtls/version.h>
#include "FreeRTOS.h"
#include "task.h"
#include "at_main.h"
#include "bflb_sec_trng.h"
#include "at_mqtt_ws.h"

static int ws_frame(at_mqtt_ws_t *ws, unsigned opcode, const uint8_t *data, size_t len)
{
    uint8_t *out = ws->tx;
    *out++ = 0x80 | opcode;
    if (len < 126) {
        *out++ = 0x80 | len;
    } else {
        *out++ = 0xfe;
        *out++ = len >> 8;
        *out++ = len;
    }
    uint8_t *mask = out;
    if (bflb_trng_readlen(mask, 4) != 0) {
        return -1;
    }
    out += 4;
    for (size_t i = 0; i < len; i++) {
        *out++ = data[i] ^ mask[i % 4];
    }
    ws->tx_len = out - ws->tx;
    ws->tx_sent = 0;
    ws->tx_payload = opcode == 2 ? len : 0;
    return 0;
}

static int ws_flush(at_mqtt_ws_t *ws)
{
    if (ws->tx_sent < ws->tx_len) {
        ssize_t n = mqtt_pal_sendall(&ws->transport, ws->tx + ws->tx_sent, ws->tx_len - ws->tx_sent, 0);
        if (n < 0) {
            return -1;
        }
        ws->tx_sent += n;
        if (ws->tx_sent < ws->tx_len) {
            return 0;
        }
    }
    ws->tx_len = 0;
    return 1;
}

ssize_t at_mqtt_ws_send(at_mqtt_ws_t *ws, const void *buf, size_t len)
{
    if (!ws->tx_len) {
        if (ws->pong || !len) {
            return 0;
        }
        /* MQTT packets may span several binary WebSocket messages. */
        if (ws_frame(ws, 2, buf, len < 512 ? len : 512) < 0) {
            return MQTT_ERROR_SOCKET_ERROR;
        }
    }
    int done = ws_flush(ws);
    return done < 0 ? MQTT_ERROR_SOCKET_ERROR : done ? (ssize_t)ws->tx_payload : 0;
}

ssize_t at_mqtt_ws_recv(at_mqtt_ws_t *ws, void *buf, size_t len)
{
    if (!len) {
        return 0;
    }
    if (ws->pong) {
        if (ws->tx_len && ws->tx_payload) {
            return 0;
        }
        if (!ws->tx_len && ws_frame(ws, 10, ws->control, ws->control_len) < 0) {
            return MQTT_ERROR_SOCKET_ERROR;
        }
        int done = ws_flush(ws);
        if (done <= 0) {
            return done < 0 ? MQTT_ERROR_SOCKET_ERROR : 0;
        }
        ws->pong = false;
    }
    if (!ws->remaining) {
        size_t needed = 2;
        do {
            if (ws->hdr_used >= 2) {
                uint8_t code = ws->hdr[1] & 127;
                needed = code == 127 ? 10 : code == 126 ? 4 : 2;
            }
            if (ws->hdr_used == needed) {
                break;
            }
            ssize_t n = mqtt_pal_recvall(&ws->transport, ws->hdr + ws->hdr_used, needed - ws->hdr_used, 0);
            if (n <= 0) {
                return n;
            }
            ws->hdr_used += n;
        } while (true);
        uint8_t first = ws->hdr[0], second = ws->hdr[1];
        uint8_t op = first & 15;
        bool fin = (first & 128) != 0;
        if ((first & 0x70) || (second & 128) || (needed == 10 && (ws->hdr[2] & 128))) {
            return MQTT_ERROR_SOCKET_ERROR;
        }
        ws->remaining = needed == 2 ? second : 0;
        for (size_t i = 2; i < needed; i++) {
            ws->remaining = (ws->remaining << 8) | ws->hdr[i];
        }
        if ((needed == 4 && ws->remaining < 126) || (needed == 10 && ws->remaining < 65536)) {
            return MQTT_ERROR_SOCKET_ERROR;
        }
        if (op == 0 || op == 2) {
            if ((op == 0) != ws->fragmented) {
                return MQTT_ERROR_SOCKET_ERROR;
            }
            ws->fragmented = !fin;
        } else if ((op != 9 && op != 10) || !fin || ws->remaining > 125) {
            return MQTT_ERROR_SOCKET_ERROR;
        }
        ws->opcode = op;
        ws->hdr_used = 0;
        ws->control_len = 0;
    }
    bool control = ws->opcode >= 8;
    if (control) {
        buf = ws->control + ws->control_len;
        len = sizeof(ws->control) - ws->control_len;
    }
    if (len > ws->remaining) {
        len = ws->remaining;
    }
    ssize_t n = len ? mqtt_pal_recvall(&ws->transport, buf, len, 0) : 0;
    if (n < 0) {
        return n;
    }
    ws->remaining -= n;
    if (control) {
        ws->control_len += n;
        ws->pong = !ws->remaining && ws->opcode == 9;
        return 0;
    }
    return n;
}

static bool ws_has_token(char *value, const char *wanted)
{
    while (value) {
        char *next = strchr(value, ',');
        if (next) {
            *next++ = 0;
        }
        value += strspn(value, " \t");
        size_t end = strlen(value);
        while (end && (value[end - 1] == ' ' || value[end - 1] == '\t')) {
            value[--end] = 0;
        }
        if (!strcasecmp(value, wanted)) {
            return true;
        }
        value = next;
    }
    return false;
}

static bool ws_upgrade_valid(char *response, const char *accept)
{
    bool upgrade = false, connection = false, accepted = false, protocol = false;
    char *line = strstr(response, "\r\n");
    if (!line || strncmp(response, "HTTP/1.1 101", 12) ||
        (response[12] != ' ' && response[12] != '\r')) {
        return false;
    }
    while (*(line += 2)) {
        char *end = strstr(line, "\r\n");
        if (!end || end == line) {
            break;
        }
        *end = 0;
        char *value = strchr(line, ':');
        if (!value) {
            return false;
        }
        *value++ = 0;
        value += strspn(value, " \t");
        size_t n = strlen(value);
        while (n && (value[n - 1] == ' ' || value[n - 1] == '\t')) {
            value[--n] = 0;
        }
        if (!strcasecmp(line, "Upgrade")) {
            upgrade |= ws_has_token(value, "websocket");
        } else if (!strcasecmp(line, "Connection")) {
            connection |= ws_has_token(value, "Upgrade");
        } else if (!strcasecmp(line, "Sec-WebSocket-Accept")) {
            if (accepted || strcmp(value, accept)) return false;
            accepted = true;
        } else if (!strcasecmp(line, "Sec-WebSocket-Protocol")) {
            if (protocol || strcmp(value, "mqtt")) return false;
            protocol = true;
        } else if (!strcasecmp(line, "Sec-WebSocket-Extensions")) {
            return false;
        }
        line = end;
    }
    return upgrade && connection && accepted && protocol;
}

int at_mqtt_ws_open(at_mqtt_ws_t *ws, struct custom_socket_handle *transport, const char *host,
                    unsigned port, const char *path, uint64_t deadline)
{
    uint8_t nonce[16], digest[20], key[61], accept[29];
    char header[768];
    size_t n;
    if (!*path) path = "/";
    if (*path != '/' || strpbrk(path, " \r\n\t") || strpbrk(host, " \r\n\t") ||
        bflb_trng_readlen(nonce, sizeof(nonce)) ||
        mbedtls_base64_encode(key, sizeof(key), &n, nonce, sizeof(nonce))) {
        return -1;
    }
    memcpy(key + n, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 37);
#if MBEDTLS_VERSION_MAJOR >= 3
    int ret = mbedtls_sha1(key, n + 36, digest);
#else
    int ret = mbedtls_sha1_ret(key, n + 36, digest);
#endif
    if (ret || mbedtls_base64_encode(accept, sizeof(accept), &n, digest, sizeof(digest))) return -1;
    key[24] = 0;
    bool ipv6 = strchr(host, ':') && host[0] != '[';
    int length = snprintf(header, sizeof(header),
                          "GET %s HTTP/1.1\r\nHost: %s%s%s:%u\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: mqtt\r\n\r\n",
                          path, ipv6 ? "[" : "", host, ipv6 ? "]" : "", port, key);
    if (length < 0 || (size_t)length >= sizeof(header)) return -1;
    for (int offset = 0; offset < length;) {
        if (at_current_ms_get() >= deadline) return -1;
        ssize_t sent = mqtt_pal_sendall(transport, header + offset, length - offset, 0);
        if (sent < 0) return -1;
        if (!sent) vTaskDelay(1);
        offset += sent;
    }
    /* Read only the upgrade headers. A coalesced MQTT frame stays in the socket. */
    for (size_t used = 0; used < sizeof(header) - 1 && at_current_ms_get() < deadline;) {
        ssize_t read = mqtt_pal_recvall(transport, header + used, 1, 0);
        if (read < 0) return -1;
        if (!read) {
            vTaskDelay(1);
            continue;
        }
        used++;
        if (used >= 4 && !memcmp(header + used - 4, "\r\n\r\n", 4)) {
            header[used] = 0;
            if (!ws_upgrade_valid(header, (char *)accept)) return -1;
            memset(ws, 0, sizeof(*ws));
            ws->transport = *transport;
            transport->type = MQTTC_PAL_CONNTION_TYPE_WBS;
            return 0;
        }
    }
    return -1;
}
