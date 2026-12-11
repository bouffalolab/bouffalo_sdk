#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "at_bredr_internal.h"
#include "at_main.h"
#include "at_pal.h"
#include "at_core.h"
#include "at_through.h"
#include "conn_internal.h"
#include "hci_host.h"
#include "spp.h"
#if defined(CONFIG_ATMODULE_BASE)
#include "at_base_config.h"
#endif
#include <bt_errno.h>

#define SPP_CONNECT_TIMEOUT_MS 25000
#define SPP_CONNECT_TASK_STACK_WORDS 1024
#define SPP_CONNECT_TASK_PRIORITY 15
#define SPP_SEND_MAX_LENGTH AT_THROUGH_MAX_LEN

enum spp_role {
    SPP_DISABLED,
    SPP_CLIENT,
    SPP_SERVER,
};

enum spp_connect_state {
    SPP_CONNECT_IDLE,
    SPP_CONNECT_ACL,
    SPP_CONNECT_SECURITY,
    SPP_CONNECT_RFCOMM,
    SPP_CONNECT_DONE,
    SPP_CONNECT_FAILED,
};

static enum spp_role spp_role;
static enum spp_connect_state connect_state;
static bool spp_listening;
static bool spp_passthrough;
static bool spp_closing;
static struct bt_conn *disconnect_reply;
static bool disconnect_report_pending;
static struct bt_conn *spp_link;
static struct bt_conn *spp_connecting;
static bt_security_t spp_requested_security;
static bt_addr_t spp_target;
static StaticSemaphore_t connect_event_storage;
static SemaphoreHandle_t connect_event;

bool at_bredr_spp_connect_pending(void)
{
    taskENTER_CRITICAL();
    bool pending = connect_state != SPP_CONNECT_IDLE;
    taskEXIT_CRITICAL();
    return pending;
}

static struct bt_conn *spp_link_ref(void)
{
    taskENTER_CRITICAL();
    struct bt_conn *conn = spp_link ? bt_conn_ref(spp_link) : NULL;
    taskEXIT_CRITICAL();
    return conn;
}

static void report_link(const char *event, struct bt_conn *conn, bool response)
{
    struct bt_conn_info info;
    char address[BT_ADDR_STR_LEN];

    if (bt_conn_get_info(conn, &info) || info.type != BT_CONN_TYPE_BR) {
        return;
    }
    const uint8_t *bytes = info.br.dst->val;
    snprintf(address, sizeof(address), "%02x:%02x:%02x:%02x:%02x:%02x", bytes[5], bytes[4], bytes[3], bytes[2],
             bytes[1], bytes[0]);
    if (response) {
        at_response_string("%s:0,\"%s\"", event, address);
    } else {
        at_report_string("%s:0,\"%s\"", event, address);
    }
}

static void update_connect_state(struct bt_conn *conn, enum spp_connect_state previous, enum spp_connect_state next)
{
    taskENTER_CRITICAL();
    if (conn == spp_connecting && connect_state == previous) {
        connect_state = next;
        xSemaphoreGive(connect_event);
    }
    taskEXIT_CRITICAL();
}

static void acl_connected(struct bt_conn *conn, uint8_t err)
{
    update_connect_state(conn, SPP_CONNECT_ACL, err ? SPP_CONNECT_FAILED : SPP_CONNECT_SECURITY);
}

static void acl_security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
    taskENTER_CRITICAL();
    if (conn == spp_connecting && connect_state == SPP_CONNECT_SECURITY && (err || level >= spp_requested_security)) {
        connect_state = err ? SPP_CONNECT_FAILED : SPP_CONNECT_RFCOMM;
        xSemaphoreGive(connect_event);
    }
    taskEXIT_CRITICAL();
}

static void stop_passthrough(void)
{
    taskENTER_CRITICAL();
    spp_passthrough = false;
    at_through_set_transport(NULL, NULL);
    at_set_work_mode(AT_WORK_MODE_CMD);
    taskEXIT_CRITICAL();
}

static void spp_disconnected(struct bt_conn *conn)
{
    /* RFCOMM can report a NULL connection after ACL teardown. */
    if (!conn) {
        return;
    }

    taskENTER_CRITICAL();
    bool was_connected = conn == spp_link;
    bool was_passthrough = was_connected && spp_passthrough;
    if (was_connected) {
        spp_link = NULL;
        spp_closing = false;
        if (was_passthrough) {
            stop_passthrough();
        }
    }
    bool report = was_connected;
#if defined(CONFIG_ATMODULE_BASE)
    report = report && (!was_passthrough || at_base_config->sysmsg_cfg.bit.link_state_msg);
#endif
    if (report && conn == disconnect_reply) {
        disconnect_report_pending = true;
        report = false;
    }
    if (conn == spp_connecting && connect_state == SPP_CONNECT_RFCOMM) {
        connect_state = SPP_CONNECT_FAILED;
        xSemaphoreGive(connect_event);
    }
    taskEXIT_CRITICAL();

    if (report) {
        report_link("+BTSPPDISCONN", conn, false);
    }
    if (was_connected) {
        bt_conn_unref(conn);
    }
}

static void acl_disconnected(struct bt_conn *conn, uint8_t reason)
{
    update_connect_state(conn, SPP_CONNECT_ACL, SPP_CONNECT_FAILED);
    update_connect_state(conn, SPP_CONNECT_SECURITY, SPP_CONNECT_FAILED);
    spp_disconnected(conn);
}

static void spp_connected(struct bt_conn *conn)
{
    taskENTER_CRITICAL();
    bool outgoing = spp_role == SPP_CLIENT && conn == spp_connecting &&
                    connect_state == SPP_CONNECT_RFCOMM;
    bool incoming = spp_role == SPP_SERVER && spp_listening;
    bool accept = !spp_link && (outgoing || incoming);
    if (accept) {
        spp_link = bt_conn_ref(conn);
        if (outgoing) {
            connect_state = SPP_CONNECT_DONE;
            xSemaphoreGive(connect_event);
        }
    }
    taskEXIT_CRITICAL();

    if (!accept) {
        bt_spp_disconnect(conn);
        return;
    }
    if (incoming) {
        report_link("+BTSPPCONN", conn, false);
    }
}

static void spp_receive(struct bt_conn *conn, uint8_t *data, uint16_t length)
{
    if (conn != spp_link || !length) {
        return;
    }
    if (spp_passthrough) {
        at_write_data_without_filter(data, length);
        return;
    }

    char header[20];
    int header_length = snprintf(header, sizeof(header), "+BTDATA:%u,", (unsigned int)length);
    uint8_t *frame = at_malloc(header_length + length + 2);
    if (!frame) {
        return;
    }
    memcpy(frame, header, header_length);
    memcpy(frame + header_length, data, length);
    memcpy(frame + header_length + length, "\r\n", 2);
    AT_CMD_DATA_SEND(frame, header_length + length + 2);
    at_free(frame);
}

static struct bt_conn_cb acl_callbacks = {
    .connected = acl_connected,
    .disconnected = acl_disconnected,
    .security_changed = acl_security_changed,
};

static struct spp_callback_t spp_callbacks = {
    .connected = spp_connected,
    .disconnected = spp_disconnected,
    .bt_spp_recv = spp_receive,
};

void at_bredr_spp_register(void)
{
    if (!connect_event) {
        connect_event = xSemaphoreCreateBinaryStatic(&connect_event_storage);
    }
    bt_conn_cb_register(&acl_callbacks);
    spp_cb_register(&spp_callbacks);
}

int at_bredr_spp_set_role(int role)
{
    if (role < SPP_DISABLED || role > SPP_SERVER) {
        return -EINVAL;
    }
    if (role == spp_role) {
        return 0;
    }
    if (at_bredr_spp_connect_pending() || (role != SPP_DISABLED && spp_role != SPP_DISABLED)) {
        return -EBUSY;
    }

    taskENTER_CRITICAL();
    enum spp_role previous = spp_role;
    bool was_listening = spp_listening;
    spp_role = role;
    spp_listening = false;
    struct bt_conn *conn =
        spp_link && !spp_closing && spp_link->state == BT_CONN_CONNECTED ? bt_conn_ref(spp_link) : NULL;
    if (conn) {
        spp_closing = true;
    }
    taskEXIT_CRITICAL();

    if (conn) {
        int err = bt_spp_disconnect(conn);
        if (err) {
            taskENTER_CRITICAL();
            if (spp_link == conn) {
                spp_closing = false;
            }
            if (err != -ENOTCONN) {
                spp_role = previous;
                spp_listening = was_listening;
            }
            taskEXIT_CRITICAL();
        }
        bt_conn_unref(conn);
        if (err && err != -ENOTCONN) {
            return err;
        }
    }
    return 0;
}

int at_bredr_spp_query_role(int argc, const char **argv)
{
    at_response_string("+BTSPPINIT:%d", spp_role);
    return AT_RESULT_CODE_OK;
}

int at_bredr_spp_start(int argc, const char **argv)
{
    if (spp_role != SPP_SERVER) {
        return AT_RESULT_CODE_ERROR;
    }
    spp_listening = true;
    return AT_RESULT_CODE_OK;
}

int at_bredr_spp_query_connection(int argc, const char **argv)
{
    struct bt_conn *conn = spp_link_ref();
    if (conn) {
        report_link("+BTSPPCONN", conn, true);
        bt_conn_unref(conn);
    } else {
        at_response_string("+BTSPPCONN:-1");
    }
    return AT_RESULT_CODE_OK;
}

static bool wait_for_state(enum spp_connect_state state, uint64_t deadline)
{
    taskENTER_CRITICAL();
    /* Clear the previous wakeup and check for an already completed stage. */
    xSemaphoreTake(connect_event, 0);
    bool pending = connect_state < state;
    taskEXIT_CRITICAL();

    uint64_t now = at_current_ms_get();
    if (pending && now < deadline) {
        xSemaphoreTake(connect_event, (deadline - now) / portTICK_PERIOD_MS);
    }

    taskENTER_CRITICAL();
    bool reached = connect_state >= state && connect_state != SPP_CONNECT_FAILED;
    taskEXIT_CRITICAL();
    return reached;
}

static void open_spp_client(struct bt_conn *conn, bt_security_t security, uint64_t deadline)
{
    if (!wait_for_state(SPP_CONNECT_SECURITY, deadline) || conn->state != BT_CONN_CONNECTED) {
        return;
    }
    if (security == BT_SECURITY_L1 || bt_conn_get_security(conn) >= security) {
        update_connect_state(conn, SPP_CONNECT_SECURITY, SPP_CONNECT_RFCOMM);
    } else if (bt_conn_set_security(conn, security)) {
        return;
    }
    if (wait_for_state(SPP_CONNECT_RFCOMM, deadline) && conn->state == BT_CONN_CONNECTED &&
        bt_conn_get_security(conn) >= security && !bt_spp_connect(conn)) {
        wait_for_state(SPP_CONNECT_DONE, deadline);
    }
}

static void connect_spp_task(void *arg)
{
    /* The AT task writes OK before the worker can report a pairing request. */
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    uint64_t deadline = at_current_ms_get() + SPP_CONNECT_TIMEOUT_MS;
    struct bt_conn *conn = bt_conn_lookup_addr_br(&spp_target);
    bool acl_requested = false;
    /* The SDK drops the Create Connection reference in its ACL callbacks. */
    if (!conn && bt_conn_create_br(&spp_target, BT_BR_CONN_PARAM_DEFAULT)) {
        conn = bt_conn_lookup_addr_br(&spp_target);
        acl_requested = true;
    }
    taskENTER_CRITICAL();
    spp_connecting = conn;
    /* The ACL can complete before the worker gets its reference. */
    if (conn && conn->state == BT_CONN_CONNECTED) {
        connect_state = SPP_CONNECT_SECURITY;
    } else if (!conn || conn->state != BT_CONN_CONNECT) {
        connect_state = SPP_CONNECT_FAILED;
    }
    taskEXIT_CRITICAL();
    if (conn) {
        open_spp_client(conn, spp_requested_security, deadline);
    }
    taskENTER_CRITICAL();
    bool connected = conn && spp_link == conn;
    connect_state = SPP_CONNECT_IDLE;
    spp_connecting = NULL;
    taskEXIT_CRITICAL();

    if (connected) {
        report_link("+BTSPPCONN", conn, false);
    } else {
        if (acl_requested && conn && conn->state == BT_CONN_CONNECT) {
            bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        }
        at_report_string("+BTSPPCONN:0,-1");
    }
    if (conn) {
        bt_conn_unref(conn);
    }
    vTaskDelete(NULL);
}

int at_bredr_spp_connect(int argc, const char **argv)
{
    int index;
    long security_mode;
    char address[BT_ADDR_STR_LEN];
    bt_addr_t peer;
    bt_security_t security;

    AT_CMD_PARSE_NUMBER(0, &index);
    if (!at_bredr_parse_number(argv[1], &security_mode)) {
        at_cmd_set_error(AT_CMD_ERROR_PARA_PARSE_FAIL(1));
        return AT_RESULT_CODE_ERROR;
    }
    AT_CMD_PARSE_STRING(2, address, sizeof(address));

    if (spp_role != SPP_CLIENT || at_bredr_spp_connect_pending() || spp_link || index != 0 || bt_addr_from_str(address, &peer)) {
        return AT_RESULT_CODE_ERROR;
    }

    switch (security_mode) {
        case 0:
            security = BT_SECURITY_L1;
            break;
        case 0x0036:
            security = BT_SECURITY_L2;
            break;
        case 0x3000:
            security = BT_SECURITY_L3;
            break;
        default:
            return AT_RESULT_CODE_ERROR;
    }

    TaskHandle_t task;
    if (xTaskCreate(connect_spp_task, "at_spp_connect", SPP_CONNECT_TASK_STACK_WORDS, NULL, SPP_CONNECT_TASK_PRIORITY,
                    &task) != pdPASS) {
        return AT_RESULT_CODE_ERROR;
    }

    taskENTER_CRITICAL();
    spp_target = peer;
    spp_requested_security = security;
    connect_state = SPP_CONNECT_ACL;
    taskEXIT_CRITICAL();
    at_response_result(AT_RESULT_CODE_OK);
    xTaskNotifyGive(task);
    return AT_RESULT_CODE_IGNORE;
}

int at_bredr_spp_disconnect(int argc, const char **argv)
{
    int index;
    AT_CMD_PARSE_NUMBER(0, &index);
    if (index != 0 || spp_role == SPP_DISABLED) {
        return AT_RESULT_CODE_ERROR;
    }

    taskENTER_CRITICAL();
    struct bt_conn *conn = spp_link && !spp_closing ? bt_conn_ref(spp_link) : NULL;
    if (conn) {
        spp_closing = true;
        disconnect_reply = conn;
    }
    taskEXIT_CRITICAL();
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }

    int err = bt_spp_disconnect(conn);
    at_response_result(err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK);

    taskENTER_CRITICAL();
    bool report = disconnect_report_pending;
    disconnect_reply = NULL;
    disconnect_report_pending = false;
    if (err && spp_link == conn) {
        spp_closing = false;
    }
    taskEXIT_CRITICAL();
    if (report) {
        report_link("+BTSPPDISCONN", conn, false);
    }
    bt_conn_unref(conn);
    return AT_RESULT_CODE_IGNORE;
}

static int send_spp_data(struct bt_conn *conn, uint8_t *data, int length)
{
    uint16_t mtu;
    if (bt_spp_get_tx_mtu(conn, &mtu) || mtu == 0) {
        return -ENOTCONN;
    }
    for (int offset = 0; offset < length;) {
        int chunk = length - offset < mtu ? length - offset : mtu;
        int err = bt_spp_send(conn, data + offset, chunk);
        if (err) {
            return err;
        }
        offset += chunk;
    }
    return length;
}

int at_bredr_spp_send(int argc, const char **argv)
{
    int index, length;
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &length);

    if (index != 0 || length <= 0 || length > SPP_SEND_MAX_LENGTH) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bt_conn *conn = spp_link_ref();
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }
    uint8_t *data = at_malloc(length);
    if (!data) {
        bt_conn_unref(conn);
        return AT_RESULT_CODE_ERROR;
    }

    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    int sent = at_cmd_recv_exact(data, length) == AT_RESULT_CODE_OK ? send_spp_data(conn, data, length) : -EIO;
    at_free(data);
    bt_conn_unref(conn);
    return sent == length ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

static int send_passthrough(uint8_t *data, int length)
{
    struct bt_conn *conn = spp_link_ref();
    if (!conn) {
        return -1;
    }
    int sent = send_spp_data(conn, data, length);
    bt_conn_unref(conn);
    return sent < 0 ? -1 : sent;
}

bool at_bredr_spp_passthrough(void)
{
    return spp_passthrough;
}

int at_bredr_spp_passthrough_start(int argc, const char **argv)
{
    taskENTER_CRITICAL();
    if (!spp_link || at_get_work_mode() != AT_WORK_MODE_CMD) {
        taskEXIT_CRITICAL();
        return AT_RESULT_CODE_ERROR;
    }
    spp_passthrough = true;
    at_through_set_transport(send_passthrough, stop_passthrough);
    at_set_work_mode(AT_WORK_MODE_THROUGHPUT);
    taskEXIT_CRITICAL();
    return AT_RESULT_CODE_IGNORE;
}
