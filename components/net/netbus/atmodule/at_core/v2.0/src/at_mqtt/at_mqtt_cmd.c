/**
  ******************************************************************************
  * @file    at_mqtt_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include "at_main.h"
#include "at_core.h"
#include "at_pal.h"
#include "at_base/at_fs.h"
#include "at_mqtt_cmd.h"
#include "mqtt.h"
#include "lwip/netdb.h"
#include "at_mqtt_config.h"
#include "at_mqtt_ws.h"

#if !defined(MBEDTLS_CONFIG_FILE)
#include "mbedtls/config.h"
#else 
#include MBEDTLS_CONFIG_FILE
#endif 

#include "mbedtls/debug.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"
#include "at_net_ssl.h"
#include "at_net_main.h"
#include "at_fs.h"

#define AT_MQTT_LINK_MAX      (1)
#define AT_MQTT_ALPN_MAX      (6)
#define AT_MQTT_SUB_TOPIC_MAX (32)

#define AT_MQTT_STATE_NOT_INIT           0
#define AT_MQTT_STATE_USERCFG            1
#define AT_MQTT_STATE_CONNCFG            2
#define AT_MQTT_STATE_DISCONNECT         3
#define AT_MQTT_STATE_CONNECTED          4
#define AT_MQTT_STATE_CONNECTED_NO_TOPIC 5
#define AT_MQTT_STATE_CONNECTED_TOPIC    6

#define AT_MQTT_OVER_TCP                      1
#define AT_MQTT_OVER_TLS_NOT_AUTH             2
#define AT_MQTT_OVER_TLS_SERVER_AUTH          3
#define AT_MQTT_OVER_TLS_CLIENT_AUTH          4
#define AT_MQTT_OVER_TLS_BOTH_AUTH            5
#define AT_MQTT_OVER_WS                       6
#define AT_MQTT_OVER_WSS_BOTH_AUTH            10

#define AT_MQTT_ERROR_TYPE_TRANSPORT          1
#define AT_MQTT_ERROR_TYPE_CONNECTION_REFUSED 2

#define AT_MQTT_CLIENTID_MAX_LEN              23
#define AT_MQTT_USERNAME_MAX_LEN              128
#define AT_MQTT_PASSWD_MAX_LEN                128
#define AT_MQTT_LONG_MAX_LEN                  1024
#define AT_MQTT_PATH_MAX_LEN                  32
#define AT_MQTT_FIELD_MAX_LEN                 128
#define AT_MQTT_BUFFER_SIZE                   (3 * 1024)
#define AT_MQTT_TIMEOUT_DEFAULT               15000
#define AT_MQTT_TIMEOUT_MIN                   3000
#define AT_MQTT_TIMEOUT_MAX                   60000
#define AT_MQTT_REMAINING_LENGTH_MAX          268435455
#define AT_MQTT_SOCKET_FD_INVALID        (-1)
#define AT_MQTT_SOCKET_FD_IS_VALID(fd)   ((fd) >= LWIP_SOCKET_OFFSET && \
                                          (fd) < (LWIP_SOCKET_OFFSET + MEMP_NUM_NETCONN))
#define _at_offset(type, member) ((size_t) &((type *)0)->member)

#define _at_container_of(ptr, type, member) \
        ((type *)((char *)(ptr) - _at_offset(type,member)))

typedef struct at_mqtt {
    struct custom_socket_handle sockfd;
    at_mqtt_ws_t ws;

    uint8_t scheme;
    uint8_t reconnect;
    uint8_t state;
    volatile uint8_t refresher_run;
    bool indexed_credentials;
    uint32_t connect_timeout;
    struct mqtt_client client;
    TaskHandle_t client_task;

    char *ssl_hostname;
    char *ssl_alpn[AT_MQTT_ALPN_MAX];
    int ssl_alpn_num;

    char *client_id;
    char *user_name;
    char *password;
    uint16_t keepalive;
    uint16_t connect_flags;
    char will_topic[AT_MQTT_FIELD_MAX_LEN + 1];
    char will_message[AT_MQTT_FIELD_MAX_LEN + 1];
    char remote_host[AT_MQTT_FIELD_MAX_LEN + 1];
    uint16_t remote_port;
    char path[AT_MQTT_PATH_MAX_LEN + 1];
    uint8_t *p_sendbuf;
    uint8_t *p_recvbuf;
    size_t sendbuf_size;

    struct {
        char *topic;
        uint8_t qos;
    } sub_topic[AT_MQTT_SUB_TOPIC_MAX];
    SemaphoreHandle_t mutex;
} at_mqtt_t;

static __attribute__((section(".wifi_ram."))) at_mqtt_t g_at_mqtt[AT_MQTT_LINK_MAX];

ssize_t __real_mqtt_pal_sendall(mqtt_pal_socket_handle fd, const void *buf, size_t len, int flags);
ssize_t __real_mqtt_pal_recvall(mqtt_pal_socket_handle fd, void *buf, size_t len, int flags);

ssize_t __wrap_mqtt_pal_sendall(mqtt_pal_socket_handle fd, const void *buf, size_t len, int flags)
{
    if (fd->type == MQTTC_PAL_CONNTION_TYPE_WBS) {
        at_mqtt_t *mqtt = _at_container_of(fd, at_mqtt_t, sockfd);
        return at_mqtt_ws_send(&mqtt->ws, buf, len);
    }
    return __real_mqtt_pal_sendall(fd, buf, len, flags);
}

ssize_t __wrap_mqtt_pal_recvall(mqtt_pal_socket_handle fd, void *buf, size_t len, int flags)
{
    if (fd->type == MQTTC_PAL_CONNTION_TYPE_WBS) {
        at_mqtt_t *mqtt = _at_container_of(fd, at_mqtt_t, sockfd);
        return at_mqtt_ws_recv(&mqtt->ws, buf, len);
    }
    return __real_mqtt_pal_recvall(fd, buf, len, flags);
}

static void mqtt_lock(at_mqtt_t *mqtt)
{
    xSemaphoreTake(mqtt->mutex, portMAX_DELAY);
}

static void mqtt_unlock(at_mqtt_t *mqtt)
{
    xSemaphoreGive(mqtt->mutex);
}

static bool mqtt_get_number(const char *arg, int *value)
{
    char *end;

    if ((*arg < '0' || *arg > '9') && *arg != '-') {
        return false;
    }
    errno = 0;
    long parsed = strtol(arg, &end, arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X') ? 16 : 10);
    if (end == arg || *end || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX) {
        return false;
    }
    *value = parsed;
    return true;
}

#define MQTT_PARSE_NUMBER(i, value)                            \
    do {                                                       \
        if (!mqtt_get_number(argv[i], value)) {                \
            at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(i)); \
            return AT_RESULT_CODE_ERROR;                       \
        }                                                      \
    } while (0)

static int mqtt_get_timeout(int argc, const char **argv, int index, uint32_t *timeout)
{
    int value = AT_MQTT_TIMEOUT_DEFAULT;

    if (argc > index) {
        if (!mqtt_get_number(argv[index], &value)) {
            return AT_MQTT_TIMEOUT_READ_FAILED;
        }
        if (value < AT_MQTT_TIMEOUT_MIN || value > AT_MQTT_TIMEOUT_MAX) {
            return AT_MQTT_TIMEOUT_VALUE_IS_WRONG;
        }
    }
    *timeout = value;
    return 0;
}

static void at_ssl_alpn_clear(at_mqtt_t *mqtt)
{
    for (int i = 0; i < mqtt->ssl_alpn_num; i++) {
        at_free(mqtt->ssl_alpn[i]);
        mqtt->ssl_alpn[i] = NULL;
    }
    mqtt->ssl_alpn_num = 0;
}

static char **at_ssl_alpn_get(int linkid, int *alpn_num)
{
    if (alpn_num) {
        *alpn_num = g_at_mqtt[linkid].ssl_alpn_num;
    }
    return g_at_mqtt[linkid].ssl_alpn;
}

static void mqtt_report_error(int linkid, int type, unsigned int connack, int tls_error, uint32_t cert_flags,
                              int socket_errno)
{
    if (at->syslog) {
        at_report_string("+MQTTERR:%d,%d,0x%x,0x0,0x%x,0x%x,0x%x\r\n", linkid, type, connack, (unsigned int)tls_error,
                         (unsigned int)cert_flags, (unsigned int)socket_errno);
    }
}

static int mqtt_tcp_connect(char *host, uint16_t port, uint64_t deadline, int *socket_errno)
{
    uint64_t now = at_current_ms_get();
    if (now >= deadline) {
        return -AT_SUB_TIMEOUT;
    }
    ip_addr_t ip;
    int timeout = deadline - now;
    int ret = at_net_resolve_host(host, &ip, &timeout);

    return ret == 0 ? at_net_tcp_socket_connect(&ip, port, timeout, NULL, socket_errno) : ret;
}

static int mqtt_load_tls_credentials(const at_mqtt_t *mqtt, ssl_conn_param_t *param)
{
    int scheme = mqtt->scheme >= AT_MQTT_OVER_WS ? mqtt->scheme - 5 : mqtt->scheme;
    int ret = 0;

    if (scheme == AT_MQTT_OVER_TLS_SERVER_AUTH || scheme == AT_MQTT_OVER_TLS_BOTH_AUTH) {
        ret = mqtt->indexed_credentials ?
                  at_net_ssl_load_mfg_default("mqtt_ca", &param->ca_cert, &param->ca_cert_len) :
                  at_load_file(at_mqtt_config->ssl_conf.ca_file, &param->ca_cert, &param->ca_cert_len);
    }
    if (ret == 0 && (scheme == AT_MQTT_OVER_TLS_CLIENT_AUTH || scheme == AT_MQTT_OVER_TLS_BOTH_AUTH)) {
        if (mqtt->indexed_credentials) {
            ret = at_net_ssl_load_mfg_default("mqtt_cert", &param->own_cert, &param->own_cert_len);
            if (ret == 0) {
                ret = at_net_ssl_load_mfg_default("mqtt_key", &param->private_cert, &param->private_cert_len);
            }
        } else {
            ret = at_load_file(at_mqtt_config->ssl_conf.cert_file, &param->own_cert, &param->own_cert_len);
            if (ret == 0) {
                ret = at_net_ssl_load_file_decrypt(at_mqtt_config->ssl_conf.key_file, &param->private_cert,
                                                   &param->private_cert_len);
            }
        }
    }
    return ret;
}

static void socketfd_close(mqtt_pal_socket_handle sockfd);

static int mqtt_socket_open(int linkid, uint64_t deadline)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    struct custom_socket_handle *sockfd = &mqtt->sockfd;
    bool tls = mqtt->scheme != AT_MQTT_OVER_TCP && mqtt->scheme != AT_MQTT_OVER_WS;
    ssl_conn_error_t tls_error = { 0 };
    ssl_conn_param_t param = {
        .alpn = mqtt->ssl_alpn,
        .alpn_num = mqtt->ssl_alpn_num,
        .sni = mqtt->ssl_hostname ? mqtt->ssl_hostname : (mqtt->indexed_credentials ? mqtt->remote_host : NULL),
        .handshake_deadline_ms = deadline,
        .error = &tls_error,
    };
    int ret = tls ? mqtt_load_tls_credentials(mqtt, &param) : 0;

    if (ret != 0) {
        ret = -AT_SUB_PARA_VALUE_INVALID;
    } else {
        int socket_errno = 0;
        int fd = mqtt_tcp_connect(mqtt->remote_host, mqtt->remote_port, deadline, &socket_errno);
        if (fd < 0) {
            if (socket_errno > 0) {
                mqtt_report_error(linkid, AT_MQTT_ERROR_TYPE_TRANSPORT, 0, 0, 0, socket_errno);
            }
            ret = fd;
        } else if (!tls) {
            int nonblocking = 1;
            if (ioctlsocket(fd, FIONBIO, &nonblocking) == 0) {
                sockfd->type = MQTTC_PAL_CONNTION_TYPE_TCP;
                sockfd->ctx.fd = fd;
            } else {
                mqtt_report_error(linkid, AT_MQTT_ERROR_TYPE_TRANSPORT, 0, 0, 0, errno);
                close(fd);
                ret = -AT_SUB_CMD_EXEC_FAIL;
            }
        } else {
            ssl_param_t *ssl = mbedtls_ssl_connect(fd, &param);
            if (ssl) {
                sockfd->type = MQTTC_PAL_CONNTION_TYPE_TLS;
                sockfd->ctx.ssl_ctx = &ssl->ssl;
            } else {
                if (tls_error.tls_error || tls_error.cert_flags) {
                    mqtt_report_error(linkid, AT_MQTT_ERROR_TYPE_TRANSPORT, 0, tls_error.tls_error,
                                      tls_error.cert_flags, 0);
                }
                close(fd);
                ret = at_current_ms_get() >= deadline ? -AT_SUB_TIMEOUT : -AT_SUB_CMD_EXEC_FAIL;
            }
        }
    }

    if (ret == 0 && mqtt->scheme >= AT_MQTT_OVER_WS &&
        at_mqtt_ws_open(&mqtt->ws, sockfd, mqtt->remote_host, mqtt->remote_port, mqtt->path, deadline) != 0) {
        socketfd_close(sockfd);
        ret = at_current_ms_get() >= deadline ? -AT_SUB_TIMEOUT : -AT_SUB_CMD_EXEC_FAIL;
    }
    at_free(param.ca_cert);
    at_free(param.own_cert);
    at_free(param.private_cert);
    return ret;
}

/* Caller holds mqtt->mutex. */
static void socketfd_close(mqtt_pal_socket_handle sockfd)
{
    if (sockfd->type == MQTTC_PAL_CONNTION_TYPE_TCP && AT_MQTT_SOCKET_FD_IS_VALID(sockfd->ctx.fd)) {
        close(sockfd->ctx.fd);
    } else if (sockfd->type == MQTTC_PAL_CONNTION_TYPE_TLS && sockfd->ctx.ssl_ctx) {
        ssl_param_t *ssl_param = (ssl_param_t *)_at_container_of(sockfd->ctx.ssl_ctx, ssl_param_t, ssl);
        int tls_fd = ssl_param->net.fd;

        mbedtls_ssl_close(ssl_param);
        if (AT_MQTT_SOCKET_FD_IS_VALID(tls_fd)) {
            close(tls_fd);
        }
    } else if (sockfd->type == MQTTC_PAL_CONNTION_TYPE_WBS) {
        at_mqtt_t *mqtt = _at_container_of(sockfd, at_mqtt_t, sockfd);
        socketfd_close(&mqtt->ws.transport);
    }
    sockfd->type = MQTTC_PAL_CONNTION_TYPE_TCP;
    sockfd->ctx.fd = AT_MQTT_SOCKET_FD_INVALID;
}

static uint8_t socketfd_is_connected(mqtt_pal_socket_handle sockfd)
{
    if (sockfd->type == MQTTC_PAL_CONNTION_TYPE_TLS) {
        return sockfd->ctx.ssl_ctx != NULL;
    }
    return sockfd->type == MQTTC_PAL_CONNTION_TYPE_WBS || AT_MQTT_SOCKET_FD_IS_VALID(sockfd->ctx.fd);
}

static void mqtt_buf_free(at_mqtt_t *mqtt)
{
    at_free(mqtt->p_sendbuf);
    at_free(mqtt->p_recvbuf);
    mqtt->p_sendbuf = NULL;
    mqtt->p_recvbuf = NULL;
    mqtt->sendbuf_size = 0;
}

static void mqtt_close(int linkid)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    bool connected = mqtt->state >= AT_MQTT_STATE_CONNECTED;

    socketfd_close(&mqtt->sockfd);
    mqtt->state = AT_MQTT_STATE_DISCONNECT;
    if (!mqtt->reconnect) {
        mqtt->refresher_run = 0;
    }
    if (connected) {
        at_report_string("+MQTTDISCONNECTED:%d\r\n", linkid);
    }
}

static enum MQTTErrors mqtt_poll(struct mqtt_client *client)
{
    enum MQTTErrors ret = mqtt_sync(client);
    if (ret == MQTT_ERROR_SUBSCRIBE_FAILED) {
        client->error = MQTT_OK;
    }
    return ret;
}

static int mqtt_wait_result(at_mqtt_t *mqtt, uint64_t deadline, bool wait_ack)
{
    struct mqtt_client *client = &mqtt->client;
    struct mqtt_message_queue *queue = &client->mq;
    const struct mqtt_queued_message *packet = queue->queue_tail;
    enum MQTTControlPacketType type = packet->control_type;
    uint16_t packet_id = type == MQTT_CONTROL_CONNECT ? 0 : packet->packet_id;
    bool qos2 = type == MQTT_CONTROL_PUBLISH && (packet->start[0] & MQTT_PUBLISH_QOS_MASK) == MQTT_PUBLISH_QOS_2;

    while (at_current_ms_get() < deadline) {
        enum MQTTErrors ret = mqtt_poll(client);
        if (ret != MQTT_OK && ret != MQTT_ERROR_SUBSCRIBE_FAILED) {
            return -AT_SUB_CMD_EXEC_FAIL;
        }
        packet = mqtt_mq_find(queue, type, type == MQTT_CONTROL_CONNECT ? NULL : &packet_id);
        if (wait_ack && ret == MQTT_ERROR_SUBSCRIBE_FAILED && type == MQTT_CONTROL_SUBSCRIBE && packet &&
            packet->state == MQTT_QUEUED_COMPLETE) {
            return -AT_SUB_CMD_EXEC_FAIL;
        }
        if (!wait_ack && packet && packet->state == MQTT_QUEUED_AWAITING_ACK) {
            return 0;
        }
        if (!packet || packet->state == MQTT_QUEUED_COMPLETE) {
            packet = qos2 ? mqtt_mq_find(queue, MQTT_CONTROL_PUBREL, &packet_id) : NULL;
            if (!packet || packet->state == MQTT_QUEUED_COMPLETE) {
                return 0;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10) + 1);
    }
    return -AT_SUB_TIMEOUT;
}

static void mqtt_report_connected(int linkid)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    at_report_string("+MQTTCONNECTED:%d,%d,\"%s\",\"%u\",\"%s\",%d\r\n", linkid, mqtt->scheme, mqtt->remote_host,
                     mqtt->remote_port, mqtt->path, mqtt->reconnect);
}

static int mqtt_start_session(int linkid, uint64_t deadline)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    struct mqtt_client *client = &mqtt->client;
    int ret = mqtt_socket_open(linkid, deadline);

    if (ret < 0) {
        return ret;
    }
    mqtt_reinit(client, &mqtt->sockfd, mqtt->p_sendbuf, mqtt->sendbuf_size, mqtt->p_recvbuf, AT_MQTT_BUFFER_SIZE);
    client->send_offset = 0;
    client->time_of_last_send = MQTT_PAL_TIME();

    int response_timeout = client->response_timeout;
    client->response_timeout = (mqtt->connect_timeout + 999) / 1000;

    MQTT_PAL_MUTEX_LOCK(&client->mutex);
    ret =
        mqtt_connect(client, mqtt->client_id, mqtt->will_topic[0] ? mqtt->will_topic : NULL, mqtt->will_message,
                     strlen(mqtt->will_message), mqtt->user_name, mqtt->password, mqtt->connect_flags, mqtt->keepalive);
    if (ret == MQTT_OK) {
        ret = mqtt_wait_result(mqtt, deadline, true);
    } else {
        ret = -AT_SUB_CMD_EXEC_FAIL;
    }
    client->response_timeout = response_timeout;
    if (ret < 0) {
        if (client->error == MQTT_ERROR_CONNECT_CLIENT_ID_REFUSED) {
            mqtt_report_error(linkid, AT_MQTT_ERROR_TYPE_CONNECTION_REFUSED, MQTT_CONNACK_REFUSED_IDENTIFIER_REJECTED,
                              0, 0, 0);
        }
        socketfd_close(&mqtt->sockfd);
        return ret;
    }

    mqtt->state = AT_MQTT_STATE_CONNECTED;
    return 0;
}

static void client_refresher_task(void *arg)
{
    at_mqtt_t *mqtt = arg;
    int linkid = mqtt - g_at_mqtt;

    while (mqtt->refresher_run) {
        mqtt_lock(mqtt);
        if (!mqtt->refresher_run) {
            mqtt_unlock(mqtt);
            break;
        }
        if (socketfd_is_connected(&mqtt->sockfd)) {
            enum MQTTErrors ret = mqtt_poll(&mqtt->client);
            if (ret != MQTT_OK && ret != MQTT_ERROR_SUBSCRIBE_FAILED) {
                mqtt_close(linkid);
            }
        } else if (mqtt->reconnect) {
            uint64_t deadline = at_current_ms_get() + mqtt->connect_timeout;
            if (mqtt_start_session(linkid, deadline) == 0) {
                mqtt_report_connected(linkid);
                for (int i = 0; i < AT_MQTT_SUB_TOPIC_MAX; i++) {
                    if (!mqtt->sub_topic[i].topic) {
                        continue;
                    }
                    if (mqtt_subscribe(&mqtt->client, mqtt->sub_topic[i].topic, mqtt->sub_topic[i].qos) != MQTT_OK ||
                        mqtt_wait_result(mqtt, deadline, false) < 0) {
                        mqtt_close(linkid);
                        break;
                    }
                    mqtt->state = AT_MQTT_STATE_CONNECTED_TOPIC;
                }
            }
        }
        mqtt_unlock(mqtt);
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    mqtt_lock(mqtt);
    mqtt->client_task = NULL;
    mqtt_unlock(mqtt);
    vTaskDelete(NULL);
}

static void publish_callback_1(void** arg, struct mqtt_response_publish *published)
{
    char *buffer;
    uint32_t len;
    int offset = 0;
    int linkid = (int)(intptr_t)*arg;

    len = published->topic_name_size + published->application_message_size + 32;
    buffer = (char*)at_malloc(len);

    if (!buffer) {
        printf("[MQTT] Error: failed to allocate buffer\r\n");
        return;
    }

    offset = snprintf(buffer, len, "+MQTTSUBRECV:%d,\"%.*s\",%d,", linkid, (int)published->topic_name_size,
                      (const char *)published->topic_name, (int)published->application_message_size);
    if (offset <= 0 || offset >= len) {
        printf("[MQTT] Error: snprintf failed\r\n");
        at_free(buffer);
        return;
    }
    
    if (offset + published->application_message_size + 2 > len) {
        printf("[MQTT] Error: buffer too small\r\n");
        at_free(buffer);
        return;
    }
    memcpy(buffer + offset, published->application_message, published->application_message_size);
    offset += published->application_message_size;
    memcpy(buffer + offset, "\r\n", 2);
    offset += 2;

    AT_CMD_DATA_SEND(buffer, offset);

    at_free(buffer);
}


static int mqtt_linkid_valid(int linkid)
{
    return linkid < 0 || linkid >= AT_MQTT_LINK_MAX;
}

static void mqtt_unsub_all(int linkid)
{
    int i;
    for (i = 0; i < AT_MQTT_SUB_TOPIC_MAX; i++) {
        if (g_at_mqtt[linkid].sub_topic[i].topic) {
            at_free(g_at_mqtt[linkid].sub_topic[i].topic);
            g_at_mqtt[linkid].sub_topic[i].topic = NULL;
        }
    }
}

static void mqtt_handle_clear(int linkid)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];

    at_free(mqtt->client_id);
    at_free(mqtt->user_name);
    at_free(mqtt->password);
    at_free(mqtt->ssl_hostname);
    mqtt->client_id = NULL;
    mqtt->user_name = NULL;
    mqtt->password = NULL;
    mqtt->ssl_hostname = NULL;
    at_ssl_alpn_clear(mqtt);
    mqtt_unsub_all(linkid);

    mqtt->scheme = 0;
    mqtt->reconnect = 0;
    mqtt->indexed_credentials = false;
    mqtt->state = AT_MQTT_STATE_NOT_INIT;
    mqtt->keepalive = 120;
    mqtt->connect_flags = MQTT_CONNECT_CLEAN_SESSION;
    mqtt->will_topic[0] = '\0';
    mqtt->will_message[0] = '\0';
    mqtt->remote_host[0] = '\0';
    mqtt->remote_port = 0;
    mqtt->path[0] = '\0';
    memset(&at_mqtt_config->ssl_conf, 0, sizeof(at_mqtt_config->ssl_conf));
}

static int at_query_cmd_mqttusercfg(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_mqtt_t *mqtt = &g_at_mqtt[i];
        at_report_string("+MQTTUSERCFG:%d,%d,\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"\r\n", i,
                         mqtt->scheme && !mqtt->indexed_credentials ? mqtt->scheme - 1 : mqtt->scheme,
                         mqtt->client_id ? mqtt->client_id : "", mqtt->user_name ? mqtt->user_name : "",
                         mqtt->password ? mqtt->password : "", at_mqtt_config->ssl_conf.cert_file,
                         at_mqtt_config->ssl_conf.key_file, at_mqtt_config->ssl_conf.ca_file);
    }
    return AT_RESULT_CODE_OK;
}

static int mqtt_error(at_mqtt_error_code error)
{
    at_cmd_set_error(AT_CMD_ERROR_CMD_EXEC_FAIL(error));
    return AT_RESULT_CODE_ERROR;
}

static int at_setup_cmd_mqttusercfg(int argc, const char **argv)
{
    int linkid, scheme;
    char client_id[257];
    char user_name[AT_MQTT_USERNAME_MAX_LEN + 1] = { 0 };
    char password[AT_MQTT_PASSWD_MAX_LEN + 1] = { 0 };
    char path[AT_MQTT_PATH_MAX_LEN + 1] = { 0 };
    char cert_file[32] = { 0 }, key_file[32] = { 0 }, ca_file[32] = { 0 };
    int user_present = 0, password_present = 0, cert_present = 0, key_present = 0, ca_present = 0;

    MQTT_PARSE_NUMBER(0, &linkid);
    MQTT_PARSE_NUMBER(1, &scheme);
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->client_task || mqtt->state >= AT_MQTT_STATE_DISCONNECT) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }

    AT_CMD_PARSE_STRING(2, client_id, sizeof(client_id));
    bool indexed = argc == 8 && argv[5][0] != '"' && argv[6][0] != '"' && (argv[5][0] || argv[6][0]);
    if (indexed) {
        int cert_key_id, ca_id;

        if (scheme < AT_MQTT_OVER_TCP || scheme > AT_MQTT_OVER_WSS_BOTH_AUTH) {
            return mqtt_error(AT_MQTT_SCHEME_VALUE_IS_WRONG);
        }
        AT_CMD_PARSE_STRING(3, user_name, 65);
        AT_CMD_PARSE_STRING(4, password, 65);
        MQTT_PARSE_NUMBER(5, &cert_key_id);
        MQTT_PARSE_NUMBER(6, &ca_id);
        if (cert_key_id != 0) {
            return mqtt_error(AT_MQTT_CERT_KEY_ID_VALUE_IS_WRONG);
        }
        if (ca_id != 0) {
            return mqtt_error(AT_MQTT_CA_ID_VALUE_IS_WRONG);
        }
        AT_CMD_PARSE_STRING(7, path, sizeof(path));
        user_present = user_name[0] != '\0';
        password_present = password[0] != '\0';
    } else {
        if (scheme < 0 || scheme >= AT_MQTT_OVER_TLS_BOTH_AUTH) {
            return mqtt_error(AT_MQTT_SCHEME_VALUE_IS_WRONG);
        }
        scheme++;
        if (strlen(client_id) > AT_MQTT_CLIENTID_MAX_LEN) {
            return mqtt_error(AT_MQTT_CLIENT_ID_IS_OVERLENGTH);
        }
        AT_CMD_PARSE_OPT_STRING(3, user_name, sizeof(user_name), user_present);
        AT_CMD_PARSE_OPT_STRING(4, password, sizeof(password), password_present);
        AT_CMD_PARSE_OPT_STRING(5, cert_file, sizeof(cert_file), cert_present);
        AT_CMD_PARSE_OPT_STRING(6, key_file, sizeof(key_file), key_present);
        AT_CMD_PARSE_OPT_STRING(7, ca_file, sizeof(ca_file), ca_present);
        bool client_auth = scheme == AT_MQTT_OVER_TLS_CLIENT_AUTH || scheme == AT_MQTT_OVER_TLS_BOTH_AUTH;
        bool server_auth = scheme == AT_MQTT_OVER_TLS_SERVER_AUTH || scheme == AT_MQTT_OVER_TLS_BOTH_AUTH;
        if ((client_auth && (!cert_present || !key_present)) || (server_auth && !ca_present)) {
            return mqtt_error(AT_MQTT_TLS_CONFIG_ERROR);
        }
    }

    char *new_id = strdup(client_id);
    char *new_user = user_present ? strdup(user_name) : NULL;
    char *new_password = password_present ? strdup(password) : NULL;
    if (!new_id || (user_present && !new_user) || (password_present && !new_password)) {
        at_free(new_id);
        at_free(new_user);
        at_free(new_password);
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    at_free(mqtt->client_id);
    mqtt->client_id = new_id;
    if (indexed || user_present) {
        at_free(mqtt->user_name);
        mqtt->user_name = new_user;
    }
    if (indexed || password_present) {
        at_free(mqtt->password);
        mqtt->password = new_password;
    }
    strlcpy(at_mqtt_config->ssl_conf.cert_file, cert_file, sizeof(at_mqtt_config->ssl_conf.cert_file));
    strlcpy(at_mqtt_config->ssl_conf.key_file, key_file, sizeof(at_mqtt_config->ssl_conf.key_file));
    strlcpy(at_mqtt_config->ssl_conf.ca_file, ca_file, sizeof(at_mqtt_config->ssl_conf.ca_file));
    strlcpy(mqtt->path, path, sizeof(mqtt->path));
    mqtt->indexed_credentials = indexed;
    mqtt->scheme = scheme;
    mqtt->state = AT_MQTT_STATE_USERCFG;

    return AT_RESULT_CODE_OK;
}

static bool mqtt_read_data(void *buffer, int length)
{
    uint8_t *data = buffer;
    int received = 0;

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while (received < length) {
        int count = AT_CMD_DATA_RECV(data + received, length - received);
        if (count < 0) {
            return false;
        }
        received += count;
    }
    return true;
}

static int mqtt_setup_long_field(const char **argv, size_t offset)
{
    int linkid, length;

    MQTT_PARSE_NUMBER(0, &linkid);
    MQTT_PARSE_NUMBER(1, &length);
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state != AT_MQTT_STATE_USERCFG) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }
    if (length < 1 || length > AT_MQTT_LONG_MAX_LEN) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    char *value = at_malloc(length + 1);
    if (!value) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }
    if (!mqtt_read_data(value, length)) {
        at_free(value);
        return mqtt_error(AT_MQTT_RECV_LENGTH_IS_WRONG);
    }
    value[length] = '\0';
    char **field = (char **)((uint8_t *)mqtt + offset);
    at_free(*field);
    *field = value;
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttlongclientid(int argc, const char **argv)
{
    return mqtt_setup_long_field(argv, _at_offset(at_mqtt_t, client_id));
}

static int at_setup_cmd_mqttlongusername(int argc, const char **argv)
{
    return mqtt_setup_long_field(argv, _at_offset(at_mqtt_t, user_name));
}

static int at_setup_cmd_mqttlongpassword(int argc, const char **argv)
{
    return mqtt_setup_long_field(argv, _at_offset(at_mqtt_t, password));
}

static int at_query_cmd_mqttclientid(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_report_string("+MQTTCLIENTID:%d,\"%s\"\r\n",
                           i, 
                           g_at_mqtt[i].client_id ? g_at_mqtt[i].client_id : "");
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttclientid(int argc, const char **argv)
{
    int ret, linkid, length, recv_num = 0; 

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &length);
    
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (length < 1 || length > AT_MQTT_CLIENTID_MAX_LEN) {
        return mqtt_error(length < 1 ? AT_MQTT_CLIENT_ID_IS_NULL : AT_MQTT_CLIENT_ID_IS_OVERLENGTH);
    }

    if (g_at_mqtt[linkid].client_id) {
        at_free(g_at_mqtt[linkid].client_id);
        g_at_mqtt[linkid].client_id = NULL;
    }

    g_at_mqtt[linkid].client_id = at_malloc(length + 1);
    if (!g_at_mqtt[linkid].client_id) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);

    while(recv_num < length) {
        recv_num += AT_CMD_DATA_RECV(g_at_mqtt[linkid].client_id + recv_num, length - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);

    g_at_mqtt[linkid].client_id[length] = '\0';
    if (length == recv_num) {
        ret = AT_RESULT_CODE_SEND_OK;
    } else {
        at_cmd_set_error(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_MQTT_RECV_LENGTH_IS_WRONG));
        ret = AT_RESULT_CODE_SEND_FAIL;
    }

    return ret;
}

static int at_query_cmd_mqttusername(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_report_string("+MQTTUSERNAME:%d,\"%s\"\r\n",
                           i, 
                           g_at_mqtt[i].user_name ? g_at_mqtt[i].user_name : "");
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttusername(int argc, const char **argv)
{
    int ret, linkid, length, recv_num = 0; 

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &length);
    
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (length < 1 || length > AT_MQTT_USERNAME_MAX_LEN) {
        return mqtt_error(length < 1 ? AT_MQTT_USERNAME_IS_NULL : AT_MQTT_USERNAME_IS_OVERLENGTH);
    }

    if (g_at_mqtt[linkid].user_name) {
        at_free(g_at_mqtt[linkid].user_name);
        g_at_mqtt[linkid].user_name = NULL;
    }

    g_at_mqtt[linkid].user_name = at_malloc(length + 1);
    if (!g_at_mqtt[linkid].user_name) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);

    while(recv_num < length) {
        recv_num += AT_CMD_DATA_RECV(g_at_mqtt[linkid].user_name + recv_num, length - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);

    g_at_mqtt[linkid].user_name[length] = '\0';
    if (length == recv_num) {
        ret = AT_RESULT_CODE_SEND_OK;
    } else {
        at_cmd_set_error(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_MQTT_RECV_LENGTH_IS_WRONG));
        ret = AT_RESULT_CODE_SEND_FAIL;
    }

    return ret;
}

static int at_query_cmd_mqttpassword(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_report_string("+MQTTPASSWORD:%d,\"%s\"\r\n",
                           i, 
                           g_at_mqtt[i].password ? g_at_mqtt[i].password : "");
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttpassword(int argc, const char **argv)
{
    int ret, linkid, length, recv_num = 0; 

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &length);
    
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (length < 1 || length > AT_MQTT_PASSWD_MAX_LEN) {
        return mqtt_error(length < 1 ? AT_MQTT_PASSWORD_IS_NULL : AT_MQTT_PASSWORD_IS_OVERLENGTH);
    }

    if (g_at_mqtt[linkid].password) {
        at_free(g_at_mqtt[linkid].password);
        g_at_mqtt[linkid].password = NULL;
    }

    g_at_mqtt[linkid].password = at_malloc(length + 1);
    if (!g_at_mqtt[linkid].password) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);

    while(recv_num < length) {
        recv_num += AT_CMD_DATA_RECV(g_at_mqtt[linkid].password + recv_num, length - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);

    g_at_mqtt[linkid].password[length] = '\0';
    if (length == recv_num) {
        ret = AT_RESULT_CODE_SEND_OK;
    } else {
        at_cmd_set_error(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_MQTT_RECV_LENGTH_IS_WRONG));
        ret = AT_RESULT_CODE_SEND_FAIL;
    }

    return ret;
}

static int at_query_cmd_mqttconncfg(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_report_string("+MQTTCONNCFG:%d,%d,%d,\"%s\",\"%s\",%d,%d\r\n",
                           i, 
                           g_at_mqtt[i].keepalive,
                           (g_at_mqtt[i].connect_flags & MQTT_CONNECT_CLEAN_SESSION) ? 1 : 0,
                           g_at_mqtt[i].will_topic,
                           g_at_mqtt[i].will_message,
                           (g_at_mqtt[i].connect_flags >> 3) & 0x3,
                           (g_at_mqtt[i].connect_flags & MQTT_CONNECT_WILL_RETAIN) ? 1 : 0);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttconncfg(int argc, const char **argv)
{
    uint8_t connect_flags = 0;
    char will_topic[AT_MQTT_FIELD_MAX_LEN + 1];
    char will_message[AT_MQTT_FIELD_MAX_LEN + 1];
    int linkid, keepalive, disable_clean_session, will_qos, will_retain;

    MQTT_PARSE_NUMBER(0, &linkid);
    MQTT_PARSE_NUMBER(1, &keepalive);
    MQTT_PARSE_NUMBER(2, &disable_clean_session);
    AT_CMD_PARSE_STRING(3, will_topic, sizeof(will_topic));
    AT_CMD_PARSE_STRING(4, will_message, sizeof(will_message));
    MQTT_PARSE_NUMBER(5, &will_qos);
    MQTT_PARSE_NUMBER(6, &will_retain);

    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }

    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state != AT_MQTT_STATE_USERCFG && mqtt->state != AT_MQTT_STATE_CONNCFG) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }

    if (keepalive < 0 || keepalive > 7200) {
        return mqtt_error(AT_MQTT_KEEPALIVE_VALUE_IS_WRONG);
    }

    if (disable_clean_session != 0 && disable_clean_session != 1) {
        return mqtt_error(AT_MQTT_DISABLE_CLEAN_SESSION_VALUE_IS_WRONG);
    }

    if (will_qos < 0 || will_qos > 2) {
        return mqtt_error(AT_MQTT_LWT_QOS_VALUE_IS_WRONG);
    }
    
    if (will_retain != 0 && will_retain != 1) {
        return mqtt_error(AT_MQTT_LWT_RETAIN_VALUE_IS_WRONG);
    }

    mqtt->keepalive = keepalive ? keepalive : 120;

    if (!disable_clean_session) {
        connect_flags |= MQTT_CONNECT_CLEAN_SESSION;
    }

    strlcpy(g_at_mqtt[linkid].will_topic, will_topic, sizeof(g_at_mqtt[linkid].will_topic));
    strlcpy(g_at_mqtt[linkid].will_message, will_message, sizeof(g_at_mqtt[linkid].will_message));

    if (will_qos == 0) {
        connect_flags |= MQTT_CONNECT_WILL_QOS_0;
    } else if (will_qos == 1) {
        connect_flags |= MQTT_CONNECT_WILL_QOS_1;
    } else if (will_qos == 2) {
        connect_flags |= MQTT_CONNECT_WILL_QOS_2;
    }

    if (will_retain) {
        connect_flags |= MQTT_CONNECT_WILL_RETAIN;
    }

    g_at_mqtt[linkid].connect_flags = connect_flags;
    g_at_mqtt[linkid].state = AT_MQTT_STATE_CONNCFG;

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_mqttconn(int argc, const char **argv)
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_mqtt_t *mqtt = &g_at_mqtt[i];
        if (mqtt->state < AT_MQTT_STATE_DISCONNECT) {
            at_report_string("+MQTTCONN:%d,%d,%d,\"\",\"\",\"\",0\r\n", i, mqtt->state, mqtt->scheme);
        } else {
            at_report_string("+MQTTCONN:%d,%d,%d,\"%s\",\"%u\",\"%s\",%d\r\n", i, mqtt->state, mqtt->scheme,
                             mqtt->remote_host, mqtt->remote_port, mqtt->path, mqtt->reconnect);
        }
    }

    return AT_RESULT_CODE_OK;
}

static size_t mqtt_sendbuf_needed(size_t packet_size)
{
    size_t alignment = _Alignof(struct mqtt_queued_message);
    size_t size = packet_size + sizeof(struct mqtt_queued_message);

    return (size + alignment - 1) & ~(alignment - 1);
}

static int at_setup_cmd_mqttconn(int argc, const char **argv)
{
    int linkid, port, reconnect;
    uint32_t timeout;
    char host[AT_MQTT_FIELD_MAX_LEN + 1];

    MQTT_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, host, sizeof(host));
    MQTT_PARSE_NUMBER(2, &port);
    MQTT_PARSE_NUMBER(3, &reconnect);
    int timeout_error = mqtt_get_timeout(argc, argv, 4, &timeout);
    if (timeout_error != 0) {
        return mqtt_error(timeout_error);
    }
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (host[0] == '\0') {
        return mqtt_error(AT_MQTT_HOST_IS_NULL);
    }
    if (port < 1 || port > 65535) {
        return mqtt_error(AT_MQTT_PORT_VALUE_IS_WRONG);
    }
    if (reconnect != 0 && reconnect != 1) {
        return mqtt_error(AT_MQTT_RECONNECT_VALUE_IS_WRONG);
    }

    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state >= AT_MQTT_STATE_CONNECTED) {
        return mqtt_error(AT_MQTT_ALREADY_CONNECTED);
    }
    if (mqtt->state != AT_MQTT_STATE_USERCFG && mqtt->state != AT_MQTT_STATE_CONNCFG) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }

    size_t size = 25 + strlen(mqtt->will_topic) + strlen(mqtt->will_message);
    size += mqtt->client_id ? strlen(mqtt->client_id) : 0;
    size += mqtt->user_name ? strlen(mqtt->user_name) : 0;
    size += mqtt->password ? strlen(mqtt->password) : 0;
    size = mqtt_sendbuf_needed(size);
    mqtt->sendbuf_size = size > AT_MQTT_BUFFER_SIZE ? size : AT_MQTT_BUFFER_SIZE;
    mqtt->p_sendbuf = at_malloc(mqtt->sendbuf_size);
    mqtt->p_recvbuf = at_malloc(AT_MQTT_BUFFER_SIZE);
    if (!mqtt->p_sendbuf || !mqtt->p_recvbuf) {
        mqtt_buf_free(mqtt);
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    strlcpy(mqtt->remote_host, host, sizeof(mqtt->remote_host));
    mqtt->remote_port = port;
    mqtt->reconnect = reconnect;
    mqtt->connect_timeout = timeout;
    int ret = mqtt_start_session(linkid, at_current_ms_get() + timeout);
    if (ret < 0) {
        mqtt->reconnect = 0;
        mqtt_buf_free(mqtt);
        if (ret == -AT_SUB_UNSUPPORT_CMD) {
            return AT_RESULT_WITH_SUB_CODE(-ret);
        }
        if (ret == -AT_SUB_PARA_VALUE_INVALID) {
            return mqtt_error(AT_MQTT_TLS_CONFIG_ERROR);
        }
        mqtt->state = AT_MQTT_STATE_CONNCFG;
        return mqtt_error(ret == -AT_SUB_TIMEOUT ? AT_MQTT_CONNECT_TIMEOUT : AT_MQTT_CLIENT_START_FAILED);
    }

    mqtt_lock(mqtt);
    mqtt->refresher_run = 1;
    if (xTaskCreate(client_refresher_task, "client_ref", 1024, mqtt, 10, &mqtt->client_task) != pdPASS) {
        mqtt->refresher_run = 0;
        mqtt->reconnect = 0;
        socketfd_close(&mqtt->sockfd);
        mqtt_buf_free(mqtt);
        mqtt->state = AT_MQTT_STATE_DISCONNECT;
        mqtt_unlock(mqtt);
        return mqtt_error(AT_MQTT_CLIENT_START_FAILED);
    }
    mqtt_report_connected(linkid);
    mqtt_unlock(mqtt);
    return AT_RESULT_CODE_OK;
}

static int mqtt_complete_command(int linkid, enum MQTTErrors queued, uint64_t deadline, bool wait_ack,
                                 at_mqtt_error_code error)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    int ret = queued == MQTT_OK ? mqtt_wait_result(mqtt, deadline, wait_ack) : -AT_SUB_CMD_EXEC_FAIL;

    if (ret == 0) {
        return AT_RESULT_CODE_OK;
    }
    if (queued == MQTT_ERROR_SEND_BUFFER_IS_FULL) {
        mqtt->client.error = MQTT_OK;
    } else if (mqtt->client.error != MQTT_OK) {
        mqtt_close(linkid);
    }
    return ret == -AT_SUB_TIMEOUT ? AT_RESULT_CODE_ERROR : mqtt_error(error);
}

static int mqtt_publish_payload(int linkid, const char *topic, const void *data, size_t length, int qos, int retain,
                                uint32_t timeout)
{
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    uint64_t deadline = at_current_ms_get() + timeout;
    uint8_t flags = (qos << 1) | (retain ? MQTT_PUBLISH_RETAIN : 0);
    int result;

    mqtt_lock(mqtt);
    if (mqtt->state < AT_MQTT_STATE_CONNECTED) {
        result = mqtt_error(AT_MQTT_IN_DISCONNECTED_STATE);
        goto out;
    }

    size_t needed = mqtt_sendbuf_needed(length + strlen(topic) + 9);
    if (needed > mqtt->sendbuf_size) {
        struct mqtt_message_queue *queue = &mqtt->client.mq;
        mqtt_mq_clean(queue);
        while (mqtt_mq_length(queue) != 0) {
            if (at_current_ms_get() >= deadline) {
                result = AT_RESULT_CODE_ERROR;
                goto out;
            }
            enum MQTTErrors ret = mqtt_poll(&mqtt->client);
            if (ret != MQTT_OK && ret != MQTT_ERROR_SUBSCRIBE_FAILED) {
                mqtt_close(linkid);
                result = mqtt_error(AT_MQTT_CLIENT_PUBLISH_FAILED);
                goto out;
            }
            mqtt_mq_clean(queue);
            if (mqtt_mq_length(queue) != 0) {
                vTaskDelay(pdMS_TO_TICKS(10) + 1);
            }
        }
        uint8_t *buffer = at_malloc(needed);
        if (!buffer) {
            result = mqtt_error(AT_MQTT_MALLOC_FAILED);
            goto out;
        }
        at_free(mqtt->p_sendbuf);
        mqtt->p_sendbuf = buffer;
        mqtt->sendbuf_size = needed;
        mqtt_mq_init(queue, buffer, needed);
    }

    enum MQTTErrors queued = mqtt_publish(&mqtt->client, topic, data, length, flags);
    result = mqtt_complete_command(linkid, queued, deadline, true, AT_MQTT_CLIENT_PUBLISH_FAILED);

out:
    mqtt_unlock(mqtt);
    return result;
}

static int at_setup_cmd_mqttpub(int argc, const char **argv)
{
    char topic[AT_MQTT_FIELD_MAX_LEN + 1];
    char message[256];
    int linkid, qos, retain;
    uint32_t timeout;

    MQTT_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, topic, sizeof(topic));
    AT_CMD_PARSE_STRING(2, message, sizeof(message));
    MQTT_PARSE_NUMBER(3, &qos);
    MQTT_PARSE_NUMBER(4, &retain);
    if (mqtt_get_timeout(argc, argv, 5, &timeout) != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (topic[0] == '\0') {
        return mqtt_error(AT_MQTT_TOPIC_IS_NULL);
    }
    if (qos < 0 || qos > 2) {
        return mqtt_error(AT_MQTT_QOS_VALUE_IS_WRONG);
    }
    if (retain != 0 && retain != 1) {
        return mqtt_error(AT_MQTT_RETAIN_VALUE_IS_WRONG);
    }
    return mqtt_publish_payload(linkid, topic, message, strlen(message), qos, retain, timeout);
}

static int at_setup_cmd_mqttpubraw(int argc, const char **argv)
{
    char topic[AT_MQTT_FIELD_MAX_LEN + 1];
    int linkid, length, qos, retain;
    uint32_t timeout;

    MQTT_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, topic, sizeof(topic));
    MQTT_PARSE_NUMBER(2, &length);
    MQTT_PARSE_NUMBER(3, &qos);
    MQTT_PARSE_NUMBER(4, &retain);
    if (mqtt_get_timeout(argc, argv, 5, &timeout) != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (topic[0] == '\0') {
        return mqtt_error(AT_MQTT_TOPIC_IS_NULL);
    }
    if (qos < 0 || qos > 2) {
        return mqtt_error(AT_MQTT_QOS_VALUE_IS_WRONG);
    }
    if (retain != 0 && retain != 1) {
        return mqtt_error(AT_MQTT_RETAIN_VALUE_IS_WRONG);
    }
    if (length < 1 || (size_t)length + strlen(topic) + 2 + (qos ? 2 : 0) > AT_MQTT_REMAINING_LENGTH_MAX) {
        return mqtt_error(AT_MQTT_PUBLISH_LENGTH_VALUE_IS_WRONG);
    }
    if (g_at_mqtt[linkid].state < AT_MQTT_STATE_CONNECTED) {
        return mqtt_error(AT_MQTT_IN_DISCONNECTED_STATE);
    }

    char *buffer = at_malloc(length);
    if (!buffer) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }

    int result = mqtt_read_data(buffer, length) ?
                     mqtt_publish_payload(linkid, topic, buffer, length, qos, retain, timeout) :
                     AT_RESULT_CODE_ERROR;
    at_free(buffer);
    at_report_string(result == AT_RESULT_CODE_OK ? "\r\n+MQTTPUB:OK\r\n" : "\r\n+MQTTPUB:FAIL\r\n");
    return AT_RESULT_CODE_IGNORE;
}

static int at_query_cmd_mqttsub(int argc, const char **argv)
{
    int i, linkid;

    for (linkid = 0; linkid < AT_MQTT_LINK_MAX; linkid++) {
        if (g_at_mqtt[linkid].state < AT_MQTT_STATE_DISCONNECT) {
            at_report_string("+MQTTSUB:%d,%d,\"\",0\r\n", linkid, g_at_mqtt[linkid].state);
            continue;
        }
        for (i = 0; i < AT_MQTT_SUB_TOPIC_MAX; i++) {
            if (g_at_mqtt[linkid].sub_topic[i].topic) {
                at_report_string("+MQTTSUB:%d,%d,\"%s\",%d\r\n", linkid, g_at_mqtt[linkid].state,
                                 g_at_mqtt[linkid].sub_topic[i].topic, g_at_mqtt[linkid].sub_topic[i].qos);
            }
        }
    }
    
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttsub(int argc, const char **argv)
{
    int linkid, qos;
    uint32_t timeout;
    char topic[AT_MQTT_FIELD_MAX_LEN + 1];

    MQTT_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, topic, sizeof(topic));
    MQTT_PARSE_NUMBER(2, &qos);
    if (mqtt_get_timeout(argc, argv, 3, &timeout) != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (topic[0] == '\0') {
        return mqtt_error(AT_MQTT_TOPIC_IS_NULL);
    }
    if (qos < 0 || qos > 2) {
        return mqtt_error(AT_MQTT_QOS_VALUE_IS_WRONG);
    }

    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    int result = AT_RESULT_CODE_OK;
    int free_slot = -1;
    bool already_subscribed = false;

    mqtt_lock(mqtt);
    if (mqtt->state < AT_MQTT_STATE_CONNECTED) {
        result = mqtt_error(AT_MQTT_IN_DISCONNECTED_STATE);
        goto out;
    }

    for (int i = 0; i < AT_MQTT_SUB_TOPIC_MAX; i++) {
        if (!mqtt->sub_topic[i].topic) {
            if (free_slot < 0) {
                free_slot = i;
            }
        } else if (strcmp(mqtt->sub_topic[i].topic, topic) == 0) {
            already_subscribed = true;
            break;
        }
    }
    if (!already_subscribed && free_slot < 0) {
        result = mqtt_error(AT_MQTT_CLIENT_SUBSCRIBE_FAILED);
        goto out;
    }

    char *copy = already_subscribed ? NULL : strdup(topic);
    if (!already_subscribed && !copy) {
        result = mqtt_error(AT_MQTT_MALLOC_FAILED);
        goto out;
    }
    uint64_t deadline = at_current_ms_get() + timeout;
    enum MQTTErrors queued = mqtt_subscribe(&mqtt->client, topic, qos);
    result = mqtt_complete_command(linkid, queued, deadline, qos != 0, AT_MQTT_CLIENT_SUBSCRIBE_FAILED);
    if (result != AT_RESULT_CODE_OK) {
        at_free(copy);
    } else if (already_subscribed) {
        at_report_string("ALREADY SUBSCRIBE\r\n");
    } else {
        mqtt->sub_topic[free_slot].topic = copy;
        mqtt->sub_topic[free_slot].qos = qos;
        mqtt->state = AT_MQTT_STATE_CONNECTED_TOPIC;
    }

out:
    mqtt_unlock(mqtt);
    return result;
}

static int at_setup_cmd_mqttunsub(int argc, const char **argv)
{
    int linkid;
    uint32_t timeout;
    char topic[AT_MQTT_FIELD_MAX_LEN + 1];

    MQTT_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, topic, sizeof(topic));
    if (mqtt_get_timeout(argc, argv, 2, &timeout) != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    if (topic[0] == '\0') {
        return mqtt_error(AT_MQTT_TOPIC_IS_NULL);
    }

    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    int result = AT_RESULT_CODE_OK;

    mqtt_lock(mqtt);
    if (mqtt->state < AT_MQTT_STATE_CONNECTED) {
        result = mqtt_error(AT_MQTT_IN_DISCONNECTED_STATE);
        goto out;
    }

    int slot = -1;
    int count = 0;
    for (int i = 0; i < AT_MQTT_SUB_TOPIC_MAX; i++) {
        if (mqtt->sub_topic[i].topic) {
            count++;
            if (strcmp(mqtt->sub_topic[i].topic, topic) == 0) {
                slot = i;
            }
        }
    }
    uint64_t deadline = at_current_ms_get() + timeout;
    enum MQTTErrors queued = mqtt_unsubscribe(&mqtt->client, topic);
    result = mqtt_complete_command(linkid, queued, deadline, true, AT_MQTT_CLIENT_UNSUBSCRIBE_FAILED);
    if (result == AT_RESULT_CODE_OK) {
        if (slot < 0) {
            at_report_string("NO UNSUBSCRIBE\r\n");
        } else {
            at_free(mqtt->sub_topic[slot].topic);
            mqtt->sub_topic[slot].topic = NULL;
            count--;
        }
        mqtt->state = count > 0 ? AT_MQTT_STATE_CONNECTED_TOPIC : AT_MQTT_STATE_CONNECTED_NO_TOPIC;
    }

out:
    mqtt_unlock(mqtt);
    return result;
}

static int at_setup_cmd_mqttclean(int argc, const char **argv)
{
    int linkid;

    MQTT_PARSE_NUMBER(0, &linkid);
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state == AT_MQTT_STATE_NOT_INIT) {
        return mqtt_error(AT_MQTT_UNINITIATED_OR_ALREADY_CLEAN);
    }

    mqtt->refresher_run = 0;
    mqtt_lock(mqtt);
    if (socketfd_is_connected(&mqtt->sockfd) && mqtt_disconnect(&mqtt->client) == MQTT_OK) {
        mqtt_sync(&mqtt->client);
    }
    mqtt_close(linkid);
    mqtt_unlock(mqtt);

    for (int i = 0; i < 20 && mqtt->client_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (mqtt->client_task != NULL) {
        return mqtt_error(AT_MQTT_CLIENT_DISCONNECT_FAILED);
    }

    mqtt_buf_free(mqtt);
    mqtt_handle_clear(linkid);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttalpn(int argc, const char **argv)
{
    int linkid, count;
    char alpn[255];

    MQTT_PARSE_NUMBER(0, &linkid);
    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state != AT_MQTT_STATE_USERCFG || mqtt->client_task || socketfd_is_connected(&mqtt->sockfd)) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }

    MQTT_PARSE_NUMBER(1, &count);
    if (count < 0 || count >= AT_MQTT_ALPN_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (count != argc - 2) {
        return mqtt_error(AT_MQTT_PARAMETER_COUNTS_IS_WRONG);
    }
    at_ssl_alpn_clear(mqtt);
    for (int i = 0; i < count; i++) {
        if (!at_arg_get_string(argv[i + 2], alpn, sizeof(alpn))) {
            at_ssl_alpn_clear(mqtt);
            at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(i + 2));
            return AT_RESULT_CODE_ERROR;
        }
        mqtt->ssl_alpn[i] = strdup(alpn);
        if (mqtt->ssl_alpn[i] == NULL) {
            at_ssl_alpn_clear(mqtt);
            return mqtt_error(AT_MQTT_MALLOC_FAILED);
        }
        mqtt->ssl_alpn_num++;
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_mqttalpn(int argc, const char **argv)
{
    int i, n, offset = 0;
    int count = 0;
    char **alpn;
    char output[255] = {0};

    
    for (i = 0; i < AT_MQTT_LINK_MAX; i++) {
        alpn = at_ssl_alpn_get(i, &count);

        n = snprintf(output + offset, sizeof(output) - offset, "+MQTTALPN:%d", i);
        if (n > 0) {
            offset += n;
        }

        for (i = 0; i < count; i++) {
            n = snprintf(output + offset, sizeof(output) - offset, ",\"%s\"", alpn[i]);
            if (n > 0) {
                offset += n;
            }
        }
        
        n = snprintf(output + offset, sizeof(output) - offset, "%s", "\r\n");
        if (n > 0) {
            offset += n;
        }
        AT_CMD_DATA_SEND(output, strlen(output));
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_mqttsni(int argc, const char **argv)
{
    int linkid;
    char hostname[255];

    MQTT_PARSE_NUMBER(0, &linkid);

    if (mqtt_linkid_valid(linkid)) {
        return mqtt_error(AT_MQTT_LINK_ID_VALUE_IS_WRONG);
    }
    at_mqtt_t *mqtt = &g_at_mqtt[linkid];
    if (mqtt->state != AT_MQTT_STATE_USERCFG) {
        return mqtt_error(AT_MQTT_NOT_IN_CONFIGURED_STATE);
    }
    AT_CMD_PARSE_STRING(1, hostname, sizeof(hostname));

    char *sni = hostname[0] ? strdup(hostname) : NULL;
    if (hostname[0] && !sni) {
        return mqtt_error(AT_MQTT_MALLOC_FAILED);
    }
    at_free(mqtt->ssl_hostname);
    mqtt->ssl_hostname = sni;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_mqttsni(int argc, const char **argv)
{
    int i = 0;

    for (i = 0; i < AT_MQTT_LINK_MAX; i++) {
        at_report_string("+MQTTSNI:%d,%s\r\n", i, g_at_mqtt[i].ssl_hostname ? g_at_mqtt[i].ssl_hostname : "");
    }

    return AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_mqtt_cmd[] = {
    { "+MQTTUSERCFG", at_query_cmd_mqttusercfg, at_setup_cmd_mqttusercfg, NULL, 3, 8 },
    { "+MQTTLONGCLIENTID", NULL, at_setup_cmd_mqttlongclientid, NULL, 2, 2 },
    { "+MQTTLONGUSERNAME", NULL, at_setup_cmd_mqttlongusername, NULL, 2, 2 },
    { "+MQTTLONGPASSWORD", NULL, at_setup_cmd_mqttlongpassword, NULL, 2, 2 },
    { "+MQTTCLIENTID", at_query_cmd_mqttclientid, at_setup_cmd_mqttclientid, NULL, 2, 2 },
    { "+MQTTUSERNAME", at_query_cmd_mqttusername, at_setup_cmd_mqttusername, NULL, 2, 2 },
    { "+MQTTPASSWORD", at_query_cmd_mqttpassword, at_setup_cmd_mqttpassword, NULL, 2, 2 },
    { "+MQTTCONNCFG", at_query_cmd_mqttconncfg, at_setup_cmd_mqttconncfg, NULL, 7, 7 },
    { "+MQTTCONN", at_query_cmd_mqttconn, at_setup_cmd_mqttconn, NULL, 4, 5 },
    { "+MQTTALPN", at_query_cmd_mqttalpn, at_setup_cmd_mqttalpn, NULL, 2, 8 },
    { "+MQTTSNI", at_query_cmd_mqttsni, at_setup_cmd_mqttsni, NULL, 2, 2 },
    { "+MQTTPUB", NULL, at_setup_cmd_mqttpub, NULL, 5, 6 },
    { "+MQTTPUBRAW", NULL, at_setup_cmd_mqttpubraw, NULL, 5, 6 },
    { "+MQTTSUB", at_query_cmd_mqttsub, at_setup_cmd_mqttsub, NULL, 3, 4 },
    { "+MQTTUNSUB", NULL, at_setup_cmd_mqttunsub, NULL, 2, 3 },
    { "+MQTTCLEAN", NULL, at_setup_cmd_mqttclean, NULL, 1, 1 },
    { NULL, NULL, NULL, NULL, 0, 0 },
};

int at_mqtt_init()
{
    for (int i = 0; i < AT_MQTT_LINK_MAX; i++) {
        g_at_mqtt[i].mutex = xSemaphoreCreateMutex();
        g_at_mqtt[i].sockfd.ctx.fd = AT_MQTT_SOCKET_FD_INVALID;
        g_at_mqtt[i].connect_flags = MQTT_CONNECT_CLEAN_SESSION;
        g_at_mqtt[i].keepalive = 120;

        g_at_mqtt[i].client.publish_response_callback_state = (void *)(intptr_t)i;
        g_at_mqtt[i].client.socketfd = &g_at_mqtt[i].sockfd;
        mqtt_init_reconnect(&g_at_mqtt[i].client, NULL, NULL, publish_callback_1);
    }
    return 0;
}

bool at_mqtt_cmd_regist(void)
{
    at_mqtt_config_init();

    at_mqtt_init();

    if (at_cmd_register(at_mqtt_cmd, sizeof(at_mqtt_cmd) / sizeof(at_mqtt_cmd[0])) == 0)
        return true;
    else
        return false;
}
