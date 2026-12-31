#include <stdio.h>
#include <string.h>

#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "at_bredr_internal.h"
#include "at_bt_conn.h"
#include "at_main.h"
#include "at_core.h"
#include "at_pal.h"
#include "l2cap.h"
#include "a2dp.h"
#include "avrcp.h"
#include "bluetooth.h"
#include "bt_errno.h"
#include "conn_internal.h"

#define A2DP_CONNECT_TIMEOUT_MS   25000
#define A2DP_DISCONNECT_TIMEOUT_MS 5000
#define A2DP_DEINIT_TIMEOUT_MS    3000
#define A2DP_CONNECT_STACK_WORDS  768

enum a2dp_role {
    A2DP_DISABLED,
    A2DP_SOURCE,
    A2DP_SINK,
};

static enum a2dp_role a2dp_role;
static struct bt_conn *a2dp_link;
static bt_addr_t a2dp_target;
static bool connect_pending;
static StaticTask_t connect_task_storage;
static StackType_t connect_task_stack[A2DP_CONNECT_STACK_WORDS];
static TaskHandle_t connect_task;
static StaticSemaphore_t connect_event_storage;
static SemaphoreHandle_t connect_event;
static StaticSemaphore_t acl_event_storage;
static SemaphoreHandle_t acl_event;
static bool connect_failed;
static SemaphoreHandle_t disconnect_waiter;
static bool deinit_pending;
static char source_url[AT_CMD_MAX_LEN];

static struct bt_conn *a2dp_link_ref(void)
{
    taskENTER_CRITICAL();
    struct bt_conn *conn = !deinit_pending ? at_bt_conn_acquire(a2dp_link) : NULL;
    taskEXIT_CRITICAL();
    return conn;
}

static bool a2dp_accept_link(struct bt_conn *conn)
{
    return !deinit_pending && (a2dp_link ? a2dp_link == conn :
           !connect_pending || (!connect_failed && !bt_addr_cmp(&conn->br.dst, &a2dp_target)));
}

/* Existing AVCTP RX handler shared by incoming and outgoing channels. */
extern int bt_avctp_recv(struct bt_l2cap_chan *chan, struct net_buf *buf);

static struct bt_avctp *a2dp_avrcp_session(struct bt_conn *conn)
{
    struct bt_l2cap_chan *chan;
    struct bt_avctp *session = NULL;

    taskENTER_CRITICAL();
    SYS_SLIST_FOR_EACH_CONTAINER(&conn->channels, chan, node) {
        if (chan->ops && chan->ops->recv == bt_avctp_recv) {
            session = AVCTP_CHAN(chan);
            break;
        }
    }
    taskEXIT_CRITICAL();
    return session;
}

static void a2dp_format_address(const bt_addr_t *peer, char address[BT_ADDR_STR_LEN])
{
    snprintf(address, BT_ADDR_STR_LEN, "%02x:%02x:%02x:%02x:%02x:%02x",
             peer->val[5], peer->val[4], peer->val[3],
             peer->val[2], peer->val[1], peer->val[0]);
}

static void a2dp_report_link(const char *event, const bt_addr_t *peer)
{
    char address[BT_ADDR_STR_LEN];
    a2dp_format_address(peer, address);
    at_report_string("+%s:0,\"%s\"", event, address);
}

static void a2dp_signal_connect_failure(const struct bt_conn *conn)
{
    if (connect_pending && !bt_addr_cmp(&conn->br.dst, &a2dp_target)) {
        connect_failed = true;
        xSemaphoreGive(acl_event);
        xSemaphoreGive(connect_event);
    }
}

static void a2dp_acl_connected(struct bt_conn *conn, uint8_t err)
{
    if (conn->type != BT_CONN_TYPE_BR) {
        return;
    }

    taskENTER_CRITICAL();
    if (connect_pending && !bt_addr_cmp(&conn->br.dst, &a2dp_target)) {
        if (err) {
            connect_failed = true;
        }
        xSemaphoreGive(acl_event);
    }
    taskEXIT_CRITICAL();
}

static void a2dp_acl_disconnected(struct bt_conn *conn, uint8_t reason)
{
    if (conn->type != BT_CONN_TYPE_BR) {
        return;
    }

    taskENTER_CRITICAL();
    a2dp_signal_connect_failure(conn);
    taskEXIT_CRITICAL();
}

static struct bt_conn_cb a2dp_acl_callbacks = {
    .connected = a2dp_acl_connected,
    .disconnected = a2dp_acl_disconnected,
};

static void a2dp_chain_changed(struct bt_conn *conn, uint8_t state)
{
    if (!conn || conn->type != BT_CONN_TYPE_BR) {
        return;
    }

    if (state == BT_A2DP_CHAIN_CONNECTED) {
        taskENTER_CRITICAL();
        bool allowed = a2dp_accept_link(conn);
        bool accepted = allowed && !a2dp_link;
        if (accepted) {
            a2dp_link = at_bt_conn_acquire(conn);
            if (connect_pending) {
                xSemaphoreGive(connect_event);
            }
        }
        taskEXIT_CRITICAL();
        if (accepted) {
            a2dp_report_link("BTA2DPCONN", &conn->br.dst);
            if (a2dp_role == A2DP_SINK && !a2dp_avrcp_session(conn)) {
                bt_avrcp_connect(conn);
            }
        } else if (!allowed) {
            bt_a2dp_disconnect(conn);
        }
        return;
    }
    if (state != BT_A2DP_CHAIN_DISCONNECTED) {
        return;
    }

    taskENTER_CRITICAL();
    AT_BT_CONN_REF(link, a2dp_link == conn ? a2dp_link : NULL);
    bool report = link && !disconnect_waiter;
    if (link) {
        a2dp_link = NULL;
        at_bredr_a2dp_source_stop();
        if (disconnect_waiter) {
            xSemaphoreGive(disconnect_waiter);
            disconnect_waiter = NULL;
        }
    }
    a2dp_signal_connect_failure(conn);
    taskEXIT_CRITICAL();
    if (report) {
        a2dp_report_link("BTA2DPDISCONN", &link->br.dst);
    }
}

static struct a2dp_callback a2dp_callbacks = {
    .chain = a2dp_chain_changed,
};

static struct avrcp_callback a2dp_source_avrcp_callbacks = {
    .passthrough_handler = at_bredr_a2dp_source_handle_avrcp_key,
};

static void a2dp_sink_passthrough_response(uint8_t released, uint8_t key)
{
    /* Suppress automatic key release. AT+BTA2DPCTRL sends it explicitly. */
    (void)released;
    (void)key;
}

static struct avrcp_callback a2dp_sink_avrcp_callbacks = {
    .rp_passthrough = a2dp_sink_passthrough_response,
};

static void a2dp_open_connection(void)
{
    uint64_t deadline = at_current_ms_get() + A2DP_CONNECT_TIMEOUT_MS;
    AT_BT_CONN_REF(conn, bt_conn_lookup_addr_br(&a2dp_target));
    if (!conn && bt_conn_create_br(&a2dp_target, BT_BR_CONN_PARAM_DEFAULT)) {
        conn = bt_conn_lookup_addr_br(&a2dp_target);
    }
    uint64_t now = at_current_ms_get();
    if (conn && conn->state == BT_CONN_CONNECT && now < deadline) {
        xSemaphoreTake(acl_event, (deadline - now) / portTICK_PERIOD_MS);
    }

    taskENTER_CRITICAL();
    /* Inbound AVDTP may already have connected while opening the ACL. */
    bool start_profile = conn && conn->state == BT_CONN_CONNECTED && !connect_failed && !a2dp_link;
    taskEXIT_CRITICAL();

    bool profile_started = start_profile && bt_a2dp_connect(conn) != NULL;
    now = at_current_ms_get();
    if (profile_started && now < deadline) {
        xSemaphoreTake(connect_event, (deadline - now) / portTICK_PERIOD_MS);
    }

    taskENTER_CRITICAL();
    bool connected = a2dp_link && !bt_addr_cmp(&a2dp_link->br.dst, &a2dp_target);
    if (!connected) {
        /* Reject a late connection callback after deciding to fail. */
        connect_failed = true;
    }
    taskEXIT_CRITICAL();

    if (!connected) {
        if (profile_started) {
            bt_a2dp_disconnect(conn);
        }
        at_report_string("+BTA2DPCONN:0,-1");
    }
    at_bt_conn_release(&conn);
    taskENTER_CRITICAL();
    connect_pending = false;
    taskEXIT_CRITICAL();
}

static void a2dp_connect_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        a2dp_open_connection();
    }
}

static void a2dp_check_bredr_link(struct bt_conn *conn, void *arg)
{
    bool *busy = arg;
    *busy = true;
}

bool at_bredr_a2dp_connect_pending(void)
{
    taskENTER_CRITICAL();
    bool pending = connect_pending;
    taskEXIT_CRITICAL();
    return pending;
}

int at_bredr_a2dp_deinit(bool wait_for_acl)
{
    if (a2dp_role == A2DP_DISABLED) {
        return 0;
    }
    taskENTER_CRITICAL();
    if (connect_pending) {
        taskEXIT_CRITICAL();
        return -EBUSY;
    }
    deinit_pending = true;
    taskEXIT_CRITICAL();

    int scan_err = bt_br_set_connectable(false);
    if (scan_err && scan_err != -EALREADY) {
        deinit_pending = false;
        return scan_err;
    }

    if (wait_for_acl) {
        at_bredr_a2dp_source_stop();
    }
    uint64_t deadline = at_current_ms_get() + A2DP_DEINIT_TIMEOUT_MS;
    int err = -EBUSY;
    do {
        bool busy = false;
        bt_conn_foreach(BT_CONN_TYPE_BR, a2dp_check_bredr_link, &busy);
        if (!busy) {
            at_bredr_a2dp_source_stop();
            bt_a2dp_deinit();
            avrcp_cb_register(NULL);
            a2dp_role = A2DP_DISABLED;
            source_url[0] = '\0';
            err = 0;
            break;
        }
        if (!wait_for_acl || at_current_ms_get() >= deadline) {
            break;
        }
        vTaskDelay(1);
    } while (true);

    deinit_pending = false;
    if (!scan_err) {
        int restore_err = bt_br_set_connectable(true);
        if (!err && restore_err != -EALREADY) {
            err = restore_err;
        }
    }
    return err;
}

int at_bredr_a2dp_query_role(int argc, const char **argv)
{
    at_response_string("+BTA2DPINIT:%d", a2dp_role);
    return AT_RESULT_CODE_OK;
}

int at_bredr_a2dp_setup_role(int argc, const char **argv)
{
    int role;
    AT_CMD_PARSE_NUMBER(0, &role);
    if (!at_bredr_active() || role < A2DP_DISABLED || role > A2DP_SINK) {
        return AT_RESULT_CODE_ERROR;
    }
    if (role == A2DP_DISABLED) {
        return at_bredr_a2dp_deinit(false) ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
    }
    if (deinit_pending) {
        return AT_RESULT_CODE_ERROR;
    }
    if (role == a2dp_role) {
        return AT_RESULT_CODE_OK;
    }
    if (a2dp_role != A2DP_DISABLED) {
        return AT_RESULT_CODE_ERROR;
    }
    if (role == A2DP_SINK) {
#if defined(CONFIG_ATMODULE_BT_A2DP_SINK)
        if (at_bredr_a2dp_sink_init()) {
            return AT_RESULT_CODE_ERROR;
        }
#else
        return AT_RESULT_CODE_ERROR;
#endif
    }

    a2dp_cb_register(&a2dp_callbacks);
    a2dp_role = role;
    if (bt_a2dp_register(role == A2DP_SOURCE ? BT_A2DP_SOURCE : BT_A2DP_SINK)) {
        a2dp_role = A2DP_DISABLED;
        return AT_RESULT_CODE_ERROR;
    }
    avrcp_cb_register(role == A2DP_SOURCE ? &a2dp_source_avrcp_callbacks :
                      &a2dp_sink_avrcp_callbacks);
    return AT_RESULT_CODE_OK;
}

int at_bredr_a2dp_query_connection(int argc, const char **argv)
{
    AT_BT_CONN_REF(conn, a2dp_link_ref());
    if (conn) {
        char address[BT_ADDR_STR_LEN];
        a2dp_format_address(&conn->br.dst, address);
        at_response_string("+BTA2DPCONN:0,\"%s\"", address);
    } else {
        at_response_string("+BTA2DPCONN:-1");
    }
    return AT_RESULT_CODE_OK;
}

int at_bredr_a2dp_connect(int argc, const char **argv)
{
    int index;
    char address[BT_ADDR_STR_LEN];
    bt_addr_t peer;
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_STRING(1, address, sizeof(address));

    if (!at_bredr_active() || a2dp_role == A2DP_DISABLED || deinit_pending ||
        index != 0 || bt_addr_from_str(address, &peer)) {
        return AT_RESULT_CODE_ERROR;
    }

    if (!connect_event) {
        connect_event = xSemaphoreCreateBinaryStatic(&connect_event_storage);
        acl_event = xSemaphoreCreateBinaryStatic(&acl_event_storage);
    }

    taskENTER_CRITICAL();
    if (a2dp_link || connect_pending) {
        taskEXIT_CRITICAL();
        return AT_RESULT_CODE_ERROR;
    }
    /* The host clears these callbacks when Bluetooth is disabled. */
    bt_conn_cb_register(&a2dp_acl_callbacks);
    xSemaphoreTake(acl_event, 0);
    xSemaphoreTake(connect_event, 0);
    a2dp_target = peer;
    connect_pending = true;
    connect_failed = false;
    taskEXIT_CRITICAL();

    if (!connect_task) {
        connect_task = xTaskCreateStatic(a2dp_connect_task, "at_a2dp_conn",
                                        A2DP_CONNECT_STACK_WORDS, NULL, 15,
                                        connect_task_stack, &connect_task_storage);
    }
    at_response_result(AT_RESULT_CODE_OK);
    xTaskNotifyGive(connect_task);
    return AT_RESULT_CODE_IGNORE;
}

int at_bredr_a2dp_disconnect(int argc, const char **argv)
{
    int index;
    AT_CMD_PARSE_NUMBER(0, &index);
    if (index != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    /* Arm before disconnect, which may complete synchronously. */
    static StaticSemaphore_t storage;
    SemaphoreHandle_t done = xSemaphoreCreateBinaryStatic(&storage);
    taskENTER_CRITICAL();
    AT_BT_CONN_REF(conn, a2dp_link_ref());
    if (conn) {
        disconnect_waiter = done;
    }
    taskEXIT_CRITICAL();
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }

    int err = bt_a2dp_disconnect(conn);
    if (!err) {
        at_bredr_a2dp_source_stop();
        xSemaphoreTake(done, pdMS_TO_TICKS(A2DP_DISCONNECT_TIMEOUT_MS));
    }
    /* Resolve a callback racing the timeout before releasing the waiter. */
    taskENTER_CRITICAL();
    bool disconnected = !disconnect_waiter;
    disconnect_waiter = NULL;
    taskEXIT_CRITICAL();
    if (disconnected) {
        a2dp_report_link("BTA2DPDISCONN", &conn->br.dst);
    }
    return !err && disconnected ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

int at_bredr_a2dp_query_source(int argc, const char **argv)
{
    if (source_url[0]) {
        at_response_string("+BTA2DPSRC:%s,mp3", source_url);
    } else {
        at_response_string("+BTA2DPSRC:NULL,NULL");
    }
    return AT_RESULT_CODE_OK;
}

int at_bredr_a2dp_setup_source(int argc, const char **argv)
{
    int index;
    char url[sizeof(source_url)];
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_STRING(1, url, sizeof(url));
    if (index != 0 || a2dp_role != A2DP_SOURCE || deinit_pending ||
        !at_bredr_a2dp_source_url_valid(url)) {
        return AT_RESULT_CODE_ERROR;
    }
    strcpy(source_url, url);
    return AT_RESULT_CODE_OK;
}

static int a2dp_sink_control(struct bt_conn *conn, int control)
{
    enum {
        SINK_CONTROL_FAST_FORWARD_PRESS = 4,
        SINK_CONTROL_FAST_FORWARD_RELEASE = 5,
    };
    static const uint8_t keys[] = {
        AVRCP_KEY_STOP, AVRCP_KEY_PLAY, AVRCP_KEY_FORWARD, AVRCP_KEY_BACKWARD,
        [SINK_CONTROL_FAST_FORWARD_PRESS] = AVRCP_KEY_FAST_FORWARD,
        [SINK_CONTROL_FAST_FORWARD_RELEASE] = AVRCP_KEY_FAST_FORWARD,
    };
    if (control < 0 || control >= (int)(sizeof(keys) / sizeof(keys[0]))) {
        return -EINVAL;
    }
    struct bt_avctp *session = a2dp_avrcp_session(conn);
    if (!session || session->br_chan.chan.state != BT_L2CAP_CONNECTED) {
        return -ENOTCONN;
    }
    uint8_t key_state = control == SINK_CONTROL_FAST_FORWARD_RELEASE ?
                        PASTHR_STATE_RELEASED : PASTHR_STATE_PRESSED;
    int err = avrcp_pasthr_cmd(session, key_state, keys[control]);
    if (!err && control < SINK_CONTROL_FAST_FORWARD_PRESS) {
        err = avrcp_pasthr_cmd(session, PASTHR_STATE_RELEASED, keys[control]);
    }
    return err;
}

int at_bredr_a2dp_control(int argc, const char **argv)
{
    int index;
    int control;
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &control);
    if (index != 0) {
        return AT_RESULT_CODE_ERROR;
    }
    AT_BT_CONN_REF(conn, a2dp_link_ref());
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = a2dp_role == A2DP_SOURCE ?
              at_bredr_a2dp_source_control(conn, control, source_url) :
              a2dp_sink_control(conn, control);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}
