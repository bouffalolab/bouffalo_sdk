#include <stdlib.h>
#include <string.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "at_bredr_internal.h"
#include "at_ble_main.h"
#include "at_main.h"
#include "at_core.h"
#include "at_kv.h"
#include "hci_host.h"
#include "conn_internal.h"
#include <bt_errno.h>

#define BT_AT_NAME_MAX 32
#define BT_AT_INQUIRY_CACHE_SIZE 16

static bool bredr_active;
static char bredr_name[BT_AT_NAME_MAX + 1] = CONFIG_BT_DEVICE_NAME;
static struct bt_br_discovery_result inquiry_results[BT_AT_INQUIRY_CACHE_SIZE];
static StaticSemaphore_t inquiry_done_storage;
static SemaphoreHandle_t inquiry_done;

bool at_bredr_active(void)
{
    return bredr_active;
}

bool at_bredr_parse_number(const char *arg, long *value)
{
    if (!arg || arg[0] < '0' || arg[0] > '9') {
        return false;
    }

    char *end;
    int base = 10;
    if (arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X')) {
        arg += 2;
        size_t digits = strspn(arg, "0123456789abcdefABCDEF");
        if (!digits || arg[digits] != '\0') {
            return false;
        }
        base = 16;
    }
    *value = strtol(arg, &end, base);
    return end != arg && *end == '\0';
}

static int write_name(char *name)
{
    size_t length = strlen(name);
    uint8_t eir[BT_AT_NAME_MAX + 3] = { length + 1, BT_DATA_NAME_COMPLETE };
    memcpy(eir + 2, name, length);

    int err = bt_br_write_local_name(name);
    return err ? err : bt_br_write_eir(1, eir);
}

static int set_scan_mode(int mode)
{
    int err = bt_br_set_connectable(mode == 1 || mode == 2);
    if (err && err != -EALREADY) {
        return err;
    }
    err = bt_br_set_discoverable(mode == 2 || mode == 3);
    return err == -EALREADY ? 0 : err;
}

static void disconnect_bredr(struct bt_conn *conn, void *arg)
{
    int *result = arg;
    int err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    if (err && err != -ENOTCONN && conn->state != BT_CONN_DISCONNECTED && !*result) {
        *result = err;
    }
}

static int query_init(int argc, const char **argv)
{
    at_response_string("+BTINIT:%d", bredr_active);
    return AT_RESULT_CODE_OK;
}

static int setup_init(int argc, const char **argv)
{
    int enable;
    AT_CMD_PARSE_NUMBER(0, &enable);

    if (enable < 0 || enable > 1) {
        return AT_RESULT_CODE_ERROR;
    }
    if (bredr_active == (enable != 0)) {
        return AT_RESULT_CODE_OK;
    }
    if (enable) {
        if (at_ble_host_start() || at_ble_host_wait_ready()) {
            return AT_RESULT_CODE_ERROR;
        }
        if (!inquiry_done) {
            inquiry_done = xSemaphoreCreateBinaryStatic(&inquiry_done_storage);
        }
        if (write_name(bredr_name) || at_bredr_security_enable(true)) {
            return AT_RESULT_CODE_ERROR;
        }
#if defined(CONFIG_ATMODULE_BT_SPP)
        at_bredr_spp_register();
#endif
        bredr_active = true;
        return AT_RESULT_CODE_OK;
    }

#if defined(CONFIG_ATMODULE_BT_SPP)
    if (at_bredr_spp_connect_pending()) {
        return AT_RESULT_CODE_ERROR;
    }
#endif
#if defined(CONFIG_ATMODULE_BT_A2DP)
    if (at_bredr_a2dp_connect_pending()) {
        return AT_RESULT_CODE_ERROR;
    }
#endif
    int err = set_scan_mode(0);
    if (err) {
        AT_CMD_PRINTF("BTINIT: stop scan failed (%d)\r\n", err);
        return AT_RESULT_CODE_ERROR;
    }

    /* ACL teardown already closes RFCOMM when disabling Classic Bluetooth. */
    bt_conn_foreach(BT_CONN_TYPE_BR, disconnect_bredr, &err);
    if (err) {
        AT_CMD_PRINTF("BTINIT: ACL disconnect failed (%d)\r\n", err);
        return AT_RESULT_CODE_ERROR;
    }
#if defined(CONFIG_ATMODULE_BT_SPP)
    err = at_bredr_spp_set_role(0);
    if (err) {
        AT_CMD_PRINTF("BTINIT: SPP shutdown failed (%d)\r\n", err);
        return AT_RESULT_CODE_ERROR;
    }
#endif
#if defined(CONFIG_ATMODULE_BT_A2DP)
    err = at_bredr_a2dp_deinit(true);
    if (err) {
        AT_CMD_PRINTF("BTINIT: A2DP shutdown failed (%d)\r\n", err);
        return AT_RESULT_CODE_ERROR;
    }
#endif
    err = at_bredr_security_enable(false);
    if (err) {
        AT_CMD_PRINTF("BTINIT: security shutdown failed (%d)\r\n", err);
        return AT_RESULT_CODE_ERROR;
    }
    bredr_active = false;
    return AT_RESULT_CODE_OK;
}

static int query_name(int argc, const char **argv)
{
    if (!bredr_active) {
        return AT_RESULT_CODE_ERROR;
    }
    at_response_string("+BTNAME:\"%s\"", bredr_name);
    return AT_RESULT_CODE_OK;
}

static int setup_name(int argc, const char **argv)
{
    char name[sizeof(bredr_name)];
    AT_CMD_PARSE_STRING(0, name, sizeof(name));

    if (!bredr_active || !name[0]) {
        return AT_RESULT_CODE_ERROR;
    }
    if (write_name(name)) {
        write_name(bredr_name);
        return AT_RESULT_CODE_ERROR;
    }
    if (at->store && at_kv_set("bredr", "name", AT_KV_STRING, name, strlen(name) + 1)) {
        write_name(bredr_name);
        return AT_RESULT_CODE_ERROR;
    }
    strcpy(bredr_name, name);
    return AT_RESULT_CODE_OK;
}

static int setup_scan_mode(int argc, const char **argv)
{
    int mode;
    AT_CMD_PARSE_NUMBER(0, &mode);

    return bredr_active && mode >= 0 && mode <= 3 && !set_scan_mode(mode)
        ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

static void report_inquiry_result(const struct bt_br_discovery_result *result)
{
    char address[BT_ADDR_STR_LEN];
    const uint8_t *name = (const uint8_t *)"";
    size_t name_length = 0;
    uint32_t cod = result->cod[0] | ((uint32_t)result->cod[1] << 8) |
                   ((uint32_t)result->cod[2] << 16);

    for (size_t offset = 0; offset < sizeof(result->eir);) {
        size_t length = result->eir[offset++];
        if (!length || length > sizeof(result->eir) - offset) {
            break;
        }
        uint8_t type = result->eir[offset];
        if (type == BT_DATA_NAME_COMPLETE || type == BT_DATA_NAME_SHORTENED) {
            name = &result->eir[offset + 1];
            name_length = length - 1;
            if (type == BT_DATA_NAME_COMPLETE) {
                break;
            }
        }
        offset += length;
    }

    bt_addr_to_str(&result->addr, address, sizeof(address));
    at_response_string("+BTSTARTDISC:\"%s\",%.*s,0x%lx,0x%lx,0x%lx,%d",
                       address, (int)name_length, (const char *)name,
                       (unsigned long)((cod >> 8) & 0x1f),
                       (unsigned long)((cod >> 2) & 0x3f),
                       (unsigned long)(cod >> 13), result->rssi);
}

static void inquiry_complete(struct bt_br_discovery_result *results, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        report_inquiry_result(&results[i]);
    }
    xSemaphoreGive(inquiry_done);
}

static int setup_inquiry(int argc, const char **argv)
{
    int mode, duration, count;
    AT_CMD_PARSE_NUMBER(0, &mode);
    AT_CMD_PARSE_NUMBER(1, &duration);
    AT_CMD_PARSE_NUMBER(2, &count);

    if (!bredr_active || mode < 0 || mode > 1 || duration < 1 || duration > 0x30 ||
        count < 0 || count > UINT8_MAX) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bt_br_discovery_param params = { .length = duration, .limited = mode == 1 };
    size_t capacity = count > 0 && count < BT_AT_INQUIRY_CACHE_SIZE ? count : BT_AT_INQUIRY_CACHE_SIZE;

    xSemaphoreTake(inquiry_done, 0);
    if (bt_br_discovery_start(&params, inquiry_results, capacity, inquiry_complete)) {
        return AT_RESULT_CODE_ERROR;
    }

    TickType_t timeout = pdMS_TO_TICKS(duration * 1280U + 15000U);
    if (xSemaphoreTake(inquiry_done, timeout) != pdTRUE) {
        bt_br_discovery_stop();
        return AT_RESULT_CODE_ERROR;
    }
    return AT_RESULT_CODE_OK;
}

static int setup_cod(int argc, const char **argv)
{
    int major, minor, service;
    AT_CMD_PARSE_NUMBER(0, &major);
    AT_CMD_PARSE_NUMBER(1, &minor);
    AT_CMD_PARSE_NUMBER(2, &service);

    if (!bredr_active || major < 0 || major > 0x1f || minor < 0 || minor > 0x3f ||
        service < 0 || service > 0x7ff) {
        return AT_RESULT_CODE_ERROR;
    }

    struct net_buf *buffer = bt_hci_cmd_create(BT_HCI_OP_WRITE_CLASS_OF_DEVICE,
                                               sizeof(struct bt_hci_cp_write_class_of_device));
    if (!buffer) {
        return AT_RESULT_CODE_ERROR;
    }
    uint32_t cod = ((uint32_t)service << 13) | ((uint32_t)major << 8) | ((uint32_t)minor << 2);
    struct bt_hci_cp_write_class_of_device *params = net_buf_add(buffer, sizeof(*params));
    params->cod[0] = cod;
    params->cod[1] = cod >> 8;
    params->cod[2] = cod >> 16;
    return bt_hci_cmd_send_sync(BT_HCI_OP_WRITE_CLASS_OF_DEVICE, buffer, NULL)
        ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int setup_tx_power(int argc, const char **argv)
{
    long br_power, edr_power;
    if (!bredr_active ||
        !at_bredr_parse_number(argv[0], &br_power) ||
        !at_bredr_parse_number(argv[1], &edr_power) ||
        (br_power > 10 && br_power != 0xff) ||
        (edr_power > 8 && edr_power != 0xff) ||
        (br_power == 0xff && edr_power == 0xff)) {
        return AT_RESULT_CODE_ERROR;
    }

    /* The SDK represents the unchanged setting as signed -1. */
    int8_t br = br_power == 0xff ? -1 : (int8_t)br_power;
    int8_t edr = edr_power == 0xff ? -1 : (int8_t)edr_power;
    return bt_br_set_tx_pwr(br, edr) ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

#if defined(CONFIG_ATMODULE_BT_SPP)
static int setup_spp_role(int argc, const char **argv)
{
    int role;
    AT_CMD_PARSE_NUMBER(0, &role);
    return at_bredr_active() && !at_bredr_spp_set_role(role) ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}
#endif

static const at_cmd_struct bredr_commands[] = {
    { "+BTINIT", query_init, setup_init, NULL, 1, 1 },
    { "+BTNAME", query_name, setup_name, NULL, 1, 1 },
    { "+BTSCANMODE", NULL, setup_scan_mode, NULL, 1, 1 },
    { "+BTSTARTDISC", NULL, setup_inquiry, NULL, 3, 3 },
    { "+BTCOD", NULL, setup_cod, NULL, 3, 3 },
    { "+BTTXPWR", NULL, setup_tx_power, NULL, 2, 2 },
    { "+BTSECPARAM", at_bredr_query_security, at_bredr_setup_security, NULL, 3, 3 },
    { "+BTKEYREPLY", NULL, at_bredr_reply_passkey, NULL, 2, 2 },
    { "+BTPINREPLY", NULL, at_bredr_setup_pin_reply, NULL, 2, 2 },
    { "+BTSECCFM", NULL, at_bredr_setup_confirm_reply, NULL, 2, 2 },
    { "+BTENCDEV", at_bredr_query_bonds, NULL, NULL, 0, 0 },
    { "+BTENCCLEAR", NULL, at_bredr_clear_bonds, at_bredr_clear_bonds, 1, 1 },
#if defined(CONFIG_ATMODULE_BT_SPP)
    { "+BTSPPINIT", at_bredr_spp_query_role, setup_spp_role, NULL, 1, 1 },
    { "+BTSPPSTART", NULL, NULL, at_bredr_spp_start, 0, 0 },
    { "+BTSPPCONN", at_bredr_spp_query_connection, at_bredr_spp_connect, NULL, 3, 3 },
    { "+BTSPPDISCONN", NULL, at_bredr_spp_disconnect, NULL, 1, 1 },
    { "+BTSPPSEND", NULL, at_bredr_spp_send, at_bredr_spp_passthrough_start, 2, 2 },
#endif
#if defined(CONFIG_ATMODULE_BT_A2DP)
    { "+BTA2DPINIT", at_bredr_a2dp_query_role, at_bredr_a2dp_setup_role, NULL, 1, 1 },
    { "+BTA2DPCONN", at_bredr_a2dp_query_connection, at_bredr_a2dp_connect, NULL, 2, 2 },
    { "+BTA2DPDISCONN", NULL, at_bredr_a2dp_disconnect, NULL, 1, 1 },
    { "+BTA2DPSRC", at_bredr_a2dp_query_source, at_bredr_a2dp_setup_source, NULL, 2, 2 },
    { "+BTA2DPCTRL", NULL, at_bredr_a2dp_control, NULL, 2, 2 },
#endif
    { NULL },
};

int at_bredr_cmd_register(void)
{
    uint8_t type;
    void *value = NULL;
    int size = at_kv_get("bredr", "name", &type, &value);
    if (size > 1 && size <= (int)sizeof(bredr_name) && type == AT_KV_STRING &&
        ((const char *)value)[size - 1] == '\0') {
        memcpy(bredr_name, value, size);
    }
    free(value);
    return at_cmd_register(bredr_commands, ARRAY_SIZE(bredr_commands));
}
