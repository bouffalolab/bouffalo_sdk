#include <string.h>
#include <FreeRTOS.h>
#include <task.h>

#include "at_bredr_internal.h"
#include "at_main.h"
#include "at_core.h"
#include "conn_internal.h"
#include "hci_host.h"
#include "keys.h"
#include <bt_errno.h>

#define BREDR_PIN_MAX_LEN 16
#define BREDR_BOND_DISCONNECT_TIMEOUT_MS 3000
#define BREDR_IO_AUTO (-1)

enum pairing_request {
    PAIRING_NONE,
    PAIRING_PASSKEY_ENTRY,
    PAIRING_CONFIRM,
    PAIRING_PIN,
};

static struct bt_conn_auth_cb ble_auth;
static struct bt_conn_auth_cb shared_auth;
static bool classic_enabled;
static bool ble_uses_host_io;
static int classic_io = BREDR_IO_AUTO;
static char fixed_pin[BREDR_PIN_MAX_LEN + 1];
static struct bt_conn *pairing_conn;
static enum pairing_request pending_request;
static bool pin_requires_16_bytes;

static struct bt_conn *take_pairing_request(struct bt_conn *conn, enum pairing_request request,
                                            size_t pin_length)
{
    taskENTER_CRITICAL();
    struct bt_conn *pending = pairing_conn;
    if (!pending || (conn && conn != pending) ||
        (request != PAIRING_NONE && request != pending_request) ||
        (request == PAIRING_PIN && pin_requires_16_bytes && pin_length != BREDR_PIN_MAX_LEN)) {
        pending = NULL;
    } else {
        pairing_conn = NULL;
        pending_request = PAIRING_NONE;
    }
    taskEXIT_CRITICAL();
    return pending;
}

static void clear_pairing_request(struct bt_conn *conn)
{
    struct bt_conn *pending = take_pairing_request(conn, PAIRING_NONE, 0);
    if (pending) {
        bt_conn_unref(pending);
    }
}

static bool set_pairing_request(struct bt_conn *conn, enum pairing_request request, bool secure_pin)
{
    taskENTER_CRITICAL();
    bool available = classic_enabled && bt_conn_index(conn) == 0 &&
                     (!pairing_conn || pairing_conn == conn);
    if (available) {
        if (!pairing_conn) {
            pairing_conn = bt_conn_ref(conn);
        }
        pending_request = request;
        pin_requires_16_bytes = secure_pin;
    }
    taskEXIT_CRITICAL();
    return available;
}

static void format_peer(const struct bt_conn *conn, char address[BT_ADDR_STR_LEN])
{
    bt_addr_to_str(&conn->br.dst, address, BT_ADDR_STR_LEN);
}

static void auth_display(struct bt_conn *conn, unsigned int passkey)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        if (classic_enabled && bt_conn_index(conn) == 0) {
            at_report_string("+BTKEYNTF:0,%06u", passkey);
        } else {
            bt_conn_auth_cancel(conn);
        }
    } else if (ble_auth.passkey_display) {
        ble_auth.passkey_display(conn, passkey);
    }
}

static void auth_confirm(struct bt_conn *conn, unsigned int passkey)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        if (!set_pairing_request(conn, PAIRING_CONFIRM, false)) {
            bt_conn_auth_cancel(conn);
            return;
        }
        char address[BT_ADDR_STR_LEN];
        format_peer(conn, address);
        at_report_string("+BTCFMREQ:\"%s\",%06u", address, passkey);
    } else if (ble_auth.passkey_confirm) {
        ble_auth.passkey_confirm(conn, passkey);
    }
}

static void auth_entry(struct bt_conn *conn)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        if (!set_pairing_request(conn, PAIRING_PASSKEY_ENTRY, false)) {
            bt_conn_auth_cancel(conn);
            return;
        }
        char address[BT_ADDR_STR_LEN];
        format_peer(conn, address);
        at_report_string("+BTKEYREQ:\"%s\"", address);
    } else if (ble_auth.passkey_entry) {
        ble_auth.passkey_entry(conn);
    }
}

static void auth_pairing_confirm(struct bt_conn *conn)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        if (classic_enabled && classic_io != BREDR_IO_AUTO) {
            auth_confirm(conn, 0);
        } else {
            bt_conn_auth_passkey_confirm(conn);
        }
    } else if (ble_auth.pairing_confirm) {
        ble_auth.pairing_confirm(conn);
    } else {
        bt_conn_auth_pairing_confirm(conn);
    }
}

static void auth_cancel(struct bt_conn *conn)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        clear_pairing_request(conn);
    } else if (ble_auth.cancel) {
        ble_auth.cancel(conn);
    }
}

static void auth_complete(struct bt_conn *conn, bool bonded)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        clear_pairing_request(conn);
    } else if (ble_auth.pairing_complete) {
        ble_auth.pairing_complete(conn, bonded);
    }
}

static void auth_failed(struct bt_conn *conn, enum bt_security_err reason)
{
    if (conn->type == BT_CONN_TYPE_BR) {
        clear_pairing_request(conn);
    } else if (ble_auth.pairing_failed) {
        ble_auth.pairing_failed(conn, reason);
    }
}

static int reply_pin(struct bt_conn *conn, const char *pin)
{
    if (strlen(pin) < BREDR_PIN_MAX_LEN) {
        return bt_conn_auth_pincode_entry(conn, pin);
    }

    /* The Host helper copies with strlcpy into the 16-byte HCI field. */
    struct net_buf *buf = bt_hci_cmd_create(BT_HCI_OP_PIN_CODE_REPLY,
                                           sizeof(struct bt_hci_cp_pin_code_reply));
    if (!buf) {
        return -ENOBUFS;
    }
    if (!atomic_test_and_clear_bit(conn->flags, BT_CONN_USER)) {
        net_buf_unref(buf);
        return -EPERM;
    }
    atomic_set_bit(conn->flags, BT_CONN_BR_LEGACY_SECURE);
    struct bt_hci_cp_pin_code_reply *params = net_buf_add(buf, sizeof(*params));
    params->bdaddr = conn->br.dst;
    params->pin_len = BREDR_PIN_MAX_LEN;
    memcpy(params->pin_code, pin, sizeof(params->pin_code));
    return bt_hci_cmd_send_sync(BT_HCI_OP_PIN_CODE_REPLY, buf, NULL);
}

static void auth_pin(struct bt_conn *conn, bool secure)
{
    if (classic_enabled && bt_conn_index(conn) == 0 && fixed_pin[0] &&
        (!secure || strlen(fixed_pin) == BREDR_PIN_MAX_LEN)) {
        if (!reply_pin(conn, fixed_pin)) {
            return;
        }
    }
    if (!fixed_pin[0] && set_pairing_request(conn, PAIRING_PIN, secure)) {
        char address[BT_ADDR_STR_LEN];
        format_peer(conn, address);
        at_report_string("+BTPINREQ:\"%s\"", address);
        return;
    }

    /* A legacy PIN request does not set the SSP pairing method. */
    atomic_clear_bit(conn->flags, BT_CONN_USER);
    struct net_buf *buf = bt_hci_cmd_create(BT_HCI_OP_PIN_CODE_NEG_REPLY,
                                           sizeof(struct bt_hci_cp_pin_code_neg_reply));
    if (buf) {
        struct bt_hci_cp_pin_code_neg_reply *params = net_buf_add(buf, sizeof(*params));
        params->bdaddr = conn->br.dst;
        bt_hci_cmd_send_sync(BT_HCI_OP_PIN_CODE_NEG_REPLY, buf, NULL);
    }
}

static uint8_t auth_io_capability(const struct bt_conn_auth_cb *auth)
{
    if (auth->passkey_display && auth->passkey_confirm) {
        return BT_IO_DISPLAY_YESNO;
    }
    if (auth->passkey_entry) {
        return BT_IO_KEYBOARD_ONLY;
    }
    return auth->passkey_display ? BT_IO_DISPLAY_ONLY : BT_IO_NO_INPUT_OUTPUT;
}

static int configure_auth(const struct bt_conn_auth_cb *le, bool use_host_io,
                          bool enabled, int io, const char *pin)
{
    bool explicit_io = enabled && io != BREDR_IO_AUTO;
    struct bt_conn_auth_cb next = {
        .passkey_display = le->passkey_display || (explicit_io &&
                           (io == BT_IO_DISPLAY_ONLY || io == BT_IO_DISPLAY_YESNO)) ? auth_display : NULL,
        .passkey_entry = le->passkey_entry || (explicit_io &&
                         io == BT_IO_KEYBOARD_ONLY) ? auth_entry : NULL,
        .passkey_confirm = le->passkey_confirm || (explicit_io &&
                           io == BT_IO_DISPLAY_YESNO) ? auth_confirm : NULL,
        .pairing_confirm = le->pairing_confirm || explicit_io ? auth_pairing_confirm : NULL,
        .cancel = auth_cancel,
        .pairing_complete = auth_complete,
        .pairing_failed = auth_failed,
        .pincode_entry = enabled ? auth_pin : NULL,
    };

    /* BR/EDR advertises the IO capability derived from this callback table. */
    if (explicit_io && auth_io_capability(&next) != io) {
        return -EINVAL;
    }

    /* Without a configured SMP IO capability, LE also infers it from these callbacks. */
    if (use_host_io &&
        (!!next.passkey_display != !!le->passkey_display ||
         !!next.passkey_entry != !!le->passkey_entry ||
         !!next.passkey_confirm != !!le->passkey_confirm)) {
        return -EINVAL;
    }

    taskENTER_CRITICAL();
    int err = bt_conn_auth_cb_register(&shared_auth);
    if (!err) {
        ble_auth = *le;
        ble_uses_host_io = use_host_io;
        shared_auth = next;
        classic_enabled = enabled;
        classic_io = io;
        if (pin) {
            strcpy(fixed_pin, pin);
        }
    }
    taskEXIT_CRITICAL();
    return err;
}

int at_bredr_auth_set_ble(const struct bt_conn_auth_cb *auth, bool use_host_io)
{
    return configure_auth(auth, use_host_io, classic_enabled, classic_io, NULL);
}

static void pairing_disconnected(struct bt_conn *conn, uint8_t reason)
{
    clear_pairing_request(conn);
}

static void pairing_security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
    clear_pairing_request(conn);
}

static struct bt_conn_cb pairing_callbacks = {
    .disconnected = pairing_disconnected,
    .security_changed = pairing_security_changed,
};

int at_bredr_security_enable(bool enable)
{
    int err = configure_auth(&ble_auth, ble_uses_host_io, enable, BREDR_IO_AUTO, "");
    if (!err) {
        if (enable) {
            bt_conn_cb_register(&pairing_callbacks);
        } else {
            clear_pairing_request(NULL);
        }
    }
    return err;
}

int at_bredr_query_security(int argc, const char **argv)
{
    if (!at_bredr_active()) {
        return AT_RESULT_CODE_ERROR;
    }
    at_response_string("+BTSECPARAM:%u,%d,\"%s\"", auth_io_capability(&shared_auth),
                       fixed_pin[0] != '\0', fixed_pin);
    return AT_RESULT_CODE_OK;
}

int at_bredr_setup_security(int argc, const char **argv)
{
    int io, pin_type;
    char pin[BREDR_PIN_MAX_LEN + 1];
    AT_CMD_PARSE_NUMBER(0, &io);
    AT_CMD_PARSE_NUMBER(1, &pin_type);

    if (!at_bredr_active() || io < BT_IO_DISPLAY_ONLY || io > BT_IO_NO_INPUT_OUTPUT ||
        pin_type < 0 || pin_type > 1) {
        return AT_RESULT_CODE_ERROR;
    }
    if (pin_type) {
        AT_CMD_PARSE_STRING(2, pin, sizeof(pin));
        if (!pin[0]) {
            return AT_RESULT_CODE_ERROR;
        }
    } else {
        pin[0] = '\0';
    }

    if (pairing_conn || configure_auth(&ble_auth, ble_uses_host_io, true, io, pin)) {
        return AT_RESULT_CODE_ERROR;
    }
    return AT_RESULT_CODE_OK;
}

int at_bredr_reply_passkey(int argc, const char **argv)
{
    int index;
    long passkey;
    AT_CMD_PARSE_NUMBER(0, &index);

    if (!at_bredr_active() || index != 0 ||
        !at_bredr_parse_number(argv[1], &passkey) || passkey > 999999) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bt_conn *conn = take_pairing_request(NULL, PAIRING_PASSKEY_ENTRY, 0);
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = bt_conn_auth_passkey_entry(conn, passkey);
    bt_conn_unref(conn);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

int at_bredr_setup_pin_reply(int argc, const char **argv)
{
    int index;
    char pin[BREDR_PIN_MAX_LEN + 1];
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_STRING(1, pin, sizeof(pin));

    if (!at_bredr_active() || index != 0 || !pin[0]) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bt_conn *conn = take_pairing_request(NULL, PAIRING_PIN, strlen(pin));
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = reply_pin(conn, pin);
    bt_conn_unref(conn);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

int at_bredr_setup_confirm_reply(int argc, const char **argv)
{
    int index, accept;
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &accept);

    if (!at_bredr_active() || index != 0 || accept < 0 || accept > 1) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bt_conn *conn = take_pairing_request(NULL, PAIRING_CONFIRM, 0);
    if (!conn) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = accept ? bt_conn_auth_passkey_confirm(conn) : bt_conn_auth_cancel(conn);
    bt_conn_unref(conn);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static void report_bond(const struct bt_br_bond_info *info, void *arg)
{
    int *index = arg;
    char address[BT_ADDR_STR_LEN];

    bt_addr_to_str(info->addr, address, sizeof(address));
    at_response_string("+BTENCDEV:%d,\"%s\"", (*index)++, address);
}

int at_bredr_query_bonds(int argc, const char **argv)
{
    if (!at_bredr_active()) {
        return AT_RESULT_CODE_ERROR;
    }
    int index = 0;
    bt_br_foreach_bond(report_bond, &index);
    return AT_RESULT_CODE_OK;
}

struct bond_selection {
    int index;
    int current;
    bool found;
    bt_addr_t address;
};

static void select_bond(const struct bt_br_bond_info *info, void *arg)
{
    struct bond_selection *selection = arg;

    if (selection->current++ == selection->index) {
        selection->address = *info->addr;
        selection->found = true;
    }
}

static int remove_bond(const bt_addr_t *address)
{
    struct bt_conn *conn = bt_conn_lookup_addr_br(address);
    if (conn) {
        int err = 0;
        if (conn->state != BT_CONN_DISCONNECTED && conn->state != BT_CONN_DISCONNECT) {
            err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        }

        uint64_t deadline = at_current_ms_get() + BREDR_BOND_DISCONNECT_TIMEOUT_MS;
        while ((!err || err == -ENOTCONN) && conn->state != BT_CONN_DISCONNECTED &&
               at_current_ms_get() < deadline) {
            vTaskDelay(1);
        }
        if (conn->state != BT_CONN_DISCONNECTED) {
            bt_conn_unref(conn);
            return err ? err : -ETIMEDOUT;
        }
    }
    bt_keys_link_key_clear_addr(address);
    if (conn) {
        bt_conn_unref(conn);
    }
    return 0;
}

static void remove_listed_bond(const struct bt_br_bond_info *info, void *arg)
{
    int *result = arg;
    if (!*result) {
        bt_addr_t address = *info->addr;
        *result = remove_bond(&address);
    }
}

int at_bredr_clear_bonds(int argc, const char **argv)
{
    if (!at_bredr_active()) {
        return AT_RESULT_CODE_ERROR;
    }
    if (!argc) {
        int err = 0;
        bt_br_foreach_bond(remove_listed_bond, &err);
        return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
    }

    struct bond_selection selection = { 0 };
    AT_CMD_PARSE_NUMBER(0, &selection.index);
    bt_br_foreach_bond(select_bond, &selection);
    return selection.found && !remove_bond(&selection.address) ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}
