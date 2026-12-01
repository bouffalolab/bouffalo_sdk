#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>
#include <http/parser_url.h>
#include <mbedtls/platform_util.h>

#include "at_main.h"
#include "at_core.h"
#include "at_net_main.h"
#include "at_pal.h"
#include "at_ws_cmd.h"
#include "bflb_sec_trng.h"
#include "librws.h"
#include "rws_memory.h"
#include "rws_socket.h"

#define WS_LINK_COUNT        3
#define WS_MAX_PAYLOAD       16384
#define WS_HANDSHAKE_SIZE    512
#define WS_HANDSHAKE_FIXED   201
#define WS_DEFAULT_DATA_MASK 48

typedef enum {
    WS_CLOSED,
    WS_CONNECTING,
    WS_CONNECTED,
    WS_HANDSHAKE_DONE,
    WS_STOPPING,
} ws_state_t;

typedef struct {
    int ping_interval;
    int pong_timeout;
    int buffer_size;
    char *ca;
    int ca_len;
    char *cert;
    int cert_len;
    char *key;
    int key_len;
} ws_config_t;

typedef struct {
    rws_socket socket;
    SemaphoreHandle_t opened;
    char *uri;
    ws_config_t *config;
    ws_config_t *active_config;
    ws_state_t state;
    int data_level;
    int data_mask;
} ws_link_t;

typedef struct ws_header {
    struct ws_header *next;
    int len;
    char data[];
} ws_header_t;

static const ws_config_t ws_default_config = {
    .ping_interval = 10,
    .pong_timeout = 120,
    .buffer_size = 1024,
};
static ws_link_t ws_links[WS_LINK_COUNT];
static ws_header_t *ws_headers;
static size_t ws_header_bytes;

static bool ws_parse_number(const char *arg, int min, int max, int *out)
{
    char *end;
    int base = arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X') ? 16 : 10;
    if (arg[0] < '0' || arg[0] > '9') {
        return false;
    }
    errno = 0;
    long value = strtol(arg, &end, base);
    if (*end || errno == ERANGE || value < min || value > max) {
        return false;
    }
    *out = value;
    return true;
}

static bool ws_read_data(void *buf, int len)
{
    int received = 0;

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while (received < len) {
        int count = AT_CMD_DATA_RECV((uint8_t *)buf + received, len - received);
        if (count < 0) {
            return false;
        }
        received += count;
    }
    return true;
}

static ws_state_t ws_get_state(ws_link_t *link)
{
    taskENTER_CRITICAL();
    ws_state_t state = link->state;
    taskEXIT_CRITICAL();
    return state;
}

static void ws_free_config(ws_config_t *config)
{
    if (config) {
        at_free(config->ca);
        at_free(config->cert);
        if (config->key) {
            mbedtls_platform_zeroize(config->key, config->key_len);
            at_free(config->key);
        }
        at_free(config);
    }
}

static void ws_release(ws_link_t *link)
{
    if (link->socket) {
        taskENTER_CRITICAL();
        link->state = WS_STOPPING;
        taskEXIT_CRITICAL();
        rws_socket_disconnect_and_release(link->socket);
        link->socket = NULL;
        link->state = WS_CLOSED;
        at_free(link->uri);
        link->uri = NULL;
    }
    if (link->opened) {
        vSemaphoreDelete(link->opened);
        link->opened = NULL;
    }
    if (link->active_config != link->config) {
        ws_free_config(link->active_config);
    }
    link->active_config = NULL;
}

static void ws_clear_headers(void)
{
    while (ws_headers) {
        ws_header_t *head = ws_headers;
        ws_headers = head->next;
        at_free(head);
    }
    ws_header_bytes = 0;
}

static void ws_on_connected(rws_socket socket)
{
    ws_link_t *link = rws_socket_get_user_object(socket);

    taskENTER_CRITICAL();
    if (link->state == WS_CONNECTING) {
        link->state = WS_HANDSHAKE_DONE;
    }
    taskEXIT_CRITICAL();
    xSemaphoreGive(link->opened);
}

static void ws_on_disconnected(rws_socket socket)
{
    ws_link_t *link = rws_socket_get_user_object(socket);

    rws_mutex_lock(socket->work_mutex);
    rws_socket_close(socket);
    rws_mutex_unlock(socket->work_mutex);
    taskENTER_CRITICAL();
    ws_state_t previous = link->state;
    if (previous != WS_STOPPING) {
        link->state = WS_CLOSED;
    }
    taskEXIT_CRITICAL();
    if (previous == WS_CONNECTING) {
        xSemaphoreGive(link->opened);
    } else if (previous == WS_CONNECTED) {
        const char *event = "+WS_DISCONNECTED";
        /* TODO: Report +WS_CLOSED when the client exposes the peer close status. */
        // if (rws_socket_closed_by_peer(socket)) event = "+WS_CLOSED";
        at_report_string("%s:%d", event, (int)(link - ws_links));
    }
}

static void ws_on_data(rws_socket socket, const void *data, unsigned int len, bool fin, int opcode, int payload_len,
                       int payload_offset, bool report_start, bool report_end)
{
    ws_link_t *link = rws_socket_get_user_object(socket);
    int mask;

    taskENTER_CRITICAL();
    bool connected = link->state == WS_CONNECTED;
    mask = link->data_mask ? link->data_mask : WS_DEFAULT_DATA_MASK;
    taskEXIT_CRITICAL();
    if (!connected) {
        return;
    }

    char prefix[80];
    int prefix_len = 0;
    if (report_start) {
        prefix_len = snprintf(prefix, sizeof(prefix), "+WS_DATA:%d", (int)(link - ws_links));
        int fields[] = { opcode, fin, payload_len, payload_offset, len };
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
            if ((mask & BIT(i)) && fields[i] >= 0) {
                prefix_len += snprintf(prefix + prefix_len, sizeof(prefix) - prefix_len, ",%d", fields[i]);
            }
        }
        prefix[prefix_len++] = ',';
    }
    bool newline = report_end && (mask & BIT(5));
    size_t total = prefix_len + (size_t)len + (newline ? 2 : 0);
    uint8_t *report = total ? at_malloc(total) : NULL;
    if (!report) {
        return;
    }
    memcpy(report, prefix, prefix_len);
    if (len) {
        memcpy(report + prefix_len, data, len);
    }
    if (newline) {
        memcpy(report + prefix_len + len, "\r\n", 2);
    }
    at_write_data(report, total);
    at_free(report);
}

static void ws_on_binary(rws_socket socket, const void *data, unsigned int len, bool fin)
{
    ws_on_data(socket, data, len, fin, -1, -1, -1, true, true);
}

static void ws_on_text(rws_socket socket, const char *data, unsigned int len, bool fin)
{
    ws_on_binary(socket, data, len, fin);
}

static int ws_prepare_socket(rws_socket socket, const char *uri, const char *subprotocol, const char *auth)
{
    struct http_parser_url url = { 0 };
    bool secure = strncmp(uri, "wss://", 6) == 0;
    if ((!secure && strncmp(uri, "ws://", 5) != 0) || http_parser_parse_url(uri, strlen(uri), 0, &url) ||
        !(url.field_set & BIT(UF_HOST)) || (url.field_set & (BIT(UF_USERINFO) | BIT(UF_FRAGMENT))) ||
        strpbrk(subprotocol, "\r\n") || strpbrk(auth, "\r\n")) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    const char *scheme = secure ? "wss" : "ws";
    int port = (url.field_set & BIT(UF_PORT)) ? url.port : (secure ? 443 : 80);
    if (port == 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    char host[AT_CMD_MAX_LEN];
    size_t host_len = url.field_data[UF_HOST].len;
    memcpy(host, uri + url.field_data[UF_HOST].off, host_len);
    host[host_len] = '\0';

    char path[AT_CMD_MAX_LEN + 1];
    if (url.field_set & BIT(UF_PATH)) {
        strcpy(path, uri + url.field_data[UF_PATH].off);
    } else if (url.field_set & BIT(UF_QUERY)) {
        snprintf(path, sizeof(path), "/?%s", uri + url.field_data[UF_QUERY].off);
    } else {
        strcpy(path, "/");
    }

    const char subprotocol_header[] = "Sec-WebSocket-Protocol: ";
    const char auth_header[] = "Authorization: ";
    size_t headers_len = ws_header_bytes;
    if (*subprotocol) {
        headers_len += sizeof(subprotocol_header) - 1 + strlen(subprotocol) + 2;
    }
    if (*auth) {
        headers_len += sizeof(auth_header) - 1 + strlen(auth) + 2;
    }
    size_t handshake_size = WS_HANDSHAKE_SIZE;
    /* TODO: Read the handshake buffer size from the WebSocket client. */
    // handshake_size = rws_socket_get_handshake_size(socket);
    if (WS_HANDSHAKE_FIXED + 2 * host_len + strlen(path) + headers_len >= handshake_size) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_LENGTH_MISMATCH);
    }

    rws_socket_set_scheme(socket, scheme);
    rws_socket_set_host(socket, host);
    rws_socket_set_port(socket, port);
    rws_socket_set_path(socket, path);
    if (!socket->scheme || !socket->host || !socket->path) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    if (headers_len) {
        char *headers = at_malloc(headers_len + 1);
        if (!headers) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
        char *pos = headers;
        if (*subprotocol) {
            pos += sprintf(pos, "%s%s\r\n", subprotocol_header, subprotocol);
        }
        if (*auth) {
            pos += sprintf(pos, "%s%s\r\n", auth_header, auth);
        }
        for (ws_header_t *header = ws_headers; header; header = header->next) {
            memcpy(pos, header->data, header->len);
            pos += header->len;
            memcpy(pos, "\r\n", 2);
            pos += 2;
        }
        *pos = '\0';
        rws_socket_set_user_str(socket, headers);
        at_free(headers);
        if (!socket->user_str) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
    }
    return AT_RESULT_CODE_OK;
}

static void ws_apply_config(ws_link_t *link, int timeout)
{
    rws_socket socket = link->socket;
    const ws_config_t *config = link->active_config ? link->active_config : &ws_default_config;

    rws_socket_set_read_timeout(socket, timeout);
    rws_socket_set_write_timeout(socket, timeout);
    rws_socket_set_server_cert(socket, config->ca, config->ca_len);
    socket->client_cert = config->cert;
    socket->client_cert_len = config->cert_len;
    socket->client_pk = config->key;
    socket->client_pk_len = config->key_len;
    /* TODO: Pass the ping interval, pong timeout, buffer size and connect timeout to the client. */
    // rws_socket_set_ping_interval(socket, config->ping_interval);
    // rws_socket_set_pong_timeout(socket, config->pong_timeout);
    // rws_socket_set_buffer_size(socket, config->buffer_size);
    // rws_socket_set_connect_timeout(socket, timeout);
}

static int ws_send_frame(ws_link_t *link, _rws_frame *frame, int timeout)
{
    rws_socket socket = link->socket;
    int frame_len = frame->data_size;
    int written = 0;

    rws_mutex_lock(socket->work_mutex);
    if (socket->command != COMMAND_IDLE || !socket->is_connected) {
        rws_mutex_unlock(socket->work_mutex);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    if (strcmp(socket->scheme, "wss") == 0) {
        uint64_t deadline = at_current_ms_get() + timeout;
        do {
            int ret = mbedtls_ssl_write(&socket->ssl->ssl_ctx, (uint8_t *)frame->data + written, frame_len - written);
            if (ret > 0) {
                written += ret;
            } else if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
                if (at_current_ms_get() < deadline) {
                    vTaskDelay(1);
                }
            } else {
                break;
            }
        } while (written < frame_len && at_current_ms_get() < deadline);
    } else {
        written = socket->n.net_write(&socket->n, frame->data, frame_len, timeout);
    }
    if (written == frame_len) {
        rws_mutex_unlock(socket->work_mutex);
        return AT_RESULT_CODE_SEND_OK;
    }
    rws_socket_close(socket);
    socket->command = COMMAND_END;
    rws_mutex_unlock(socket->work_mutex);
    ws_release(link);
    at_report_string("+WS_DISCONNECTED:%d", (int)(link - ws_links));
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
}

static int at_setup_cmd_wscfg(int argc, const char **argv)
{
    int id, mode = 0, pki = 0, ca = 0;
    ws_config_t config = ws_default_config;

    if (!ws_parse_number(argv[0], 0, WS_LINK_COUNT - 1, &id) ||
        !ws_parse_number(argv[1], 1, 7200, &config.ping_interval) ||
        !ws_parse_number(argv[2], 1, 7200, &config.pong_timeout) ||
        (argc >= 4 && !ws_parse_number(argv[3], 1, WS_MAX_PAYLOAD, &config.buffer_size)) ||
        (argc >= 5 && !ws_parse_number(argv[4], 0, 3, &mode))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if ((!mode && argc > 5) || (mode && argc != 7)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    if (mode && (!ws_parse_number(argv[5], 0, INT_MAX, &pki) || !ws_parse_number(argv[6], 0, INT_MAX, &ca))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    ws_config_t *next = at_malloc(sizeof(*next));
    if (!next) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    *next = config;
    int ret = 0;
    if (mode & 1) {
        ret = at_net_ssl_load_mfg("wss_cert", pki, &next->cert, &next->cert_len);
        if (ret == 0) {
            ret = at_net_ssl_load_mfg("wss_key", pki, &next->key, &next->key_len);
        }
    }
    if (ret == 0 && (mode & 2)) {
        ret = at_net_ssl_load_mfg("wss_ca", ca, &next->ca, &next->ca_len);
    }
    if (ret != 0) {
        ws_free_config(next);
        return AT_RESULT_WITH_SUB_CODE(-ret);
    }

    ws_link_t *link = &ws_links[id];
    if (link->config != link->active_config) {
        ws_free_config(link->config);
    }
    link->config = next;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_wshead(int argc, const char **argv)
{
    int index = 0;
    for (ws_header_t *header = ws_headers; header; header = header->next) {
        at_response_string("+WSHEAD:%d,\"%s\"", index++, header->data);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_wshead(int argc, const char **argv)
{
    int len;
    if (!ws_parse_number(argv[0], 0, INT_MAX, &len)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (len == 0) {
        ws_clear_headers();
        return AT_RESULT_CODE_OK;
    }
    ws_header_t *header = at_malloc(sizeof(*header) + len + 1);
    if (!header) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    if (!ws_read_data(header->data, len)) {
        at_free(header);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
    }
    header->data[len] = '\0';
    const char *colon = strchr(header->data, ':');
    if (!colon || colon == header->data || memchr(header->data, '\0', len) || strpbrk(header->data, "\r\n")) {
        at_free(header);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    header->len = len;
    header->next = ws_headers;
    ws_headers = header;
    ws_header_bytes += (size_t)len + 2;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_wsopen(int argc, const char **argv)
{
    for (int id = 0; id < WS_LINK_COUNT; id++) {
        ws_link_t *link = &ws_links[id];
        if (link->socket) {
            at_response_string("+WSOPEN:%d,%d,\"%s\"", id, ws_get_state(link), link->uri);
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_wsopen(int argc, const char **argv)
{
    int id, timeout = 15000;
    char uri[AT_CMD_MAX_LEN];
    char subprotocol[AT_CMD_MAX_LEN] = "";
    char auth[AT_CMD_MAX_LEN] = "";

    if (!ws_parse_number(argv[0], 0, WS_LINK_COUNT - 1, &id) ||
        (argc >= 4 && !ws_parse_number(argv[3], 1, 180000, &timeout))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    AT_CMD_PARSE_STRING(1, uri, sizeof(uri));
    if (argc >= 3 && !at_arg_is_null(argv[2])) {
        AT_CMD_PARSE_STRING(2, subprotocol, sizeof(subprotocol));
    }
    if (argc >= 5 && !at_arg_is_null(argv[4])) {
        AT_CMD_PARSE_STRING(4, auth, sizeof(auth));
    }

    ws_link_t *link = &ws_links[id];
    if (ws_get_state(link) != WS_CLOSED) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    ws_release(link);
    link->socket = rws_socket_create();
    if (!link->socket) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    int ret = ws_prepare_socket(link->socket, uri, subprotocol, auth);
    if (ret != AT_RESULT_CODE_OK) {
        goto fail;
    }
    link->uri = at_malloc(strlen(uri) + 1);
    link->opened = xSemaphoreCreateBinary();
    if (!link->uri || !link->opened) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        goto fail;
    }
    strcpy(link->uri, uri);
    link->active_config = link->config;
    ws_apply_config(link, timeout);
    rws_socket_set_user_object(link->socket, link);
    rws_socket_set_on_connected(link->socket, ws_on_connected);
    rws_socket_set_on_disconnected(link->socket, ws_on_disconnected);
    rws_socket_set_on_received_text(link->socket, ws_on_text);
    rws_socket_set_on_received_bin(link->socket, ws_on_binary);
    /* TODO: Register the client receive callback that provides frame metadata. */
    // rws_socket_set_on_received_data(link->socket, link->data_level, ws_on_data);
    link->state = WS_CONNECTING;
    if (!rws_socket_connect(link->socket)) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        goto fail_connect;
    }
    TickType_t wait = pdMS_TO_TICKS(timeout);
    if (xSemaphoreTake(link->opened, wait ? wait : 1) != pdTRUE) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_TIMEOUT);
        goto fail_connect;
    }
    if (ws_get_state(link) != WS_HANDSHAKE_DONE) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        goto fail_connect;
    }
    at_report_string("+WS_CONNECTED:%d", id);
    at_response_result(AT_RESULT_CODE_OK);
    taskENTER_CRITICAL();
    bool disconnected = link->state == WS_CLOSED;
    if (!disconnected) {
        link->state = WS_CONNECTED;
    }
    taskEXIT_CRITICAL();
    if (disconnected) {
        at_report_string("+WS_DISCONNECTED:%d", id);
    }
    return AT_RESULT_CODE_PROCESS_DONE;

fail_connect:
    link->config = NULL;
fail:
    ws_release(link);
    return ret;
}

static int at_setup_cmd_wssend(int argc, const char **argv)
{
    int id, len, opcode = 1, timeout = 10000, fin = 1;
    if (!ws_parse_number(argv[0], 0, WS_LINK_COUNT - 1, &id) || !ws_parse_number(argv[1], 0, WS_MAX_PAYLOAD, &len) ||
        (argc >= 3 && !ws_parse_number(argv[2], 0, 15, &opcode)) ||
        (argc >= 4 && !ws_parse_number(argv[3], 0, 60000, &timeout)) ||
        (argc >= 5 && !ws_parse_number(argv[4], 0, 1, &fin))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ws_link_t *link = &ws_links[id];
    if (ws_get_state(link) != WS_CONNECTED) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    void *data = len ? at_malloc(len) : NULL;
    if (len && !data) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    if (len && !ws_read_data(data, len)) {
        at_free(data);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
    }
    if (opcode > rws_opcode_binary_frame && !fin) {
        at_free(data);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    int payload_len = opcode == rws_opcode_continuation && fin ? 0 : len;
    _rws_frame frame = { .opcode = opcode, .is_masked = rws_true };
    if (bflb_trng_readlen(frame.mask, sizeof(frame.mask)) != 0) {
        at_free(data);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    rws_frame_fill_with_send_data(&frame, data, payload_len, fin != 0);
    at_free(data);
    if (!frame.data) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    int ret = ws_send_frame(link, &frame, timeout);
    rws_free(frame.data);
    if (ret == AT_RESULT_CODE_SEND_OK && payload_len != len) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return ret;
}

static int at_setup_cmd_wsdatafmt(int argc, const char **argv)
{
    int id, level = 0, mask = WS_DEFAULT_DATA_MASK;
    if (!ws_parse_number(argv[0], 0, WS_LINK_COUNT - 1, &id) ||
        (!at_arg_is_null(argv[1]) && !ws_parse_number(argv[1], 0, 2, &level)) ||
        (!at_arg_is_null(argv[2]) && !ws_parse_number(argv[2], 1, 63, &mask))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ws_link_t *link = &ws_links[id];
    taskENTER_CRITICAL();
    link->data_level = level;
    link->data_mask = mask;
    taskEXIT_CRITICAL();
    /* TODO: Pass the receive level to the active WebSocket client. */
    // if (link->socket) rws_socket_set_receive_level(link->socket, level);
    return AT_RESULT_CODE_OK;
}

static void ws_close_link(ws_link_t *link)
{
    ws_release(link);
    ws_free_config(link->config);
    link->config = NULL;
}

static int at_setup_cmd_wsclose(int argc, const char **argv)
{
    int id;
    if (!ws_parse_number(argv[0], 0, WS_LINK_COUNT - 1, &id)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ws_close_link(&ws_links[id]);
    return AT_RESULT_CODE_OK;
}

int at_ws_stop(void)
{
    for (int id = 0; id < WS_LINK_COUNT; id++) {
        ws_close_link(&ws_links[id]);
        ws_links[id].data_level = 0;
        ws_links[id].data_mask = WS_DEFAULT_DATA_MASK;
    }
    ws_clear_headers();
    return 0;
}

static const at_cmd_struct at_ws_cmd[] = {
    { "+WSCFG", NULL, at_setup_cmd_wscfg, NULL, 3, 7 },
    { "+WSHEAD", at_query_cmd_wshead, at_setup_cmd_wshead, NULL, 1, 1 },
    { "+WSOPEN", at_query_cmd_wsopen, at_setup_cmd_wsopen, NULL, 2, 5 },
    { "+WSSEND", NULL, at_setup_cmd_wssend, NULL, 2, 5 },
    { "+WSDATAFMT", NULL, at_setup_cmd_wsdatafmt, NULL, 3, 3 },
    { "+WSCLOSE", NULL, at_setup_cmd_wsclose, NULL, 1, 1 },
    { NULL, NULL, NULL, NULL, 0, 0 },
};

int at_ws_cmd_regist(void)
{
    if (at_cmd_register(at_ws_cmd, sizeof(at_ws_cmd) / sizeof(at_ws_cmd[0])) != 0) {
        return -1;
    }
    return at_register_function(NULL, at_ws_stop);
}
