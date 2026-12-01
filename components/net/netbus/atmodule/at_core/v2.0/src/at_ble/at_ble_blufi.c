#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "bluetooth.h"
#include "conn.h"
#include "hci_host.h"
#include "blesync/bflb_blesync.h"
#include "lwip/ip4_addr.h"
#include "wifi_mgmr_ext.h"
#include "at_main.h"
#include "at_core.h"
#include "at_ble_config.h"
#include "at_ble_main.h"
#include "at_ble_blufi.h"
#include "at_wifi_mgmr.h"
#include "at_wifi_main.h"
#if defined(CONFIG_ATMODULE_BLE_OTA)
#include "at_ble_ota.h"
#endif

static bl_ble_sync_t provisioning;
static bool provisioning_active;
static int minimum_wifi_auth;
static SemaphoreHandle_t scan_complete;
static StaticSemaphore_t scan_complete_storage;
static void (*wifi_scan_callback)(void *);

struct blufi_ap {
    const char *ssid;
    int8_t rssi;
    bool found;
    uint8_t bssid[6];
};

static void blufi_select_access_point(void *env, void *arg, wifi_mgmr_scan_item_t *item)
{
    struct blufi_ap *ap = arg;
    int auth = at_wifi_mgmr_scan_get_ecn(item->auth);
    if (auth < minimum_wifi_auth || auth > 7 || strlen(ap->ssid) != item->ssid_len ||
        memcmp(ap->ssid, item->ssid, item->ssid_len) || (ap->found && item->rssi <= ap->rssi)) {
        return;
    }

    memcpy(ap->bssid, item->bssid, sizeof(ap->bssid));
    ap->rssi = item->rssi;
    ap->found = true;
}

static void blufi_connect_wifi(struct wifi_conn *credentials)
{
    char ssid[sizeof(credentials->ssid) + 1];
    char password[sizeof(credentials->pask) + 1];
    struct blufi_ap ap = { .ssid = ssid };

    memcpy(ssid, credentials->ssid, sizeof(credentials->ssid));
    ssid[sizeof(credentials->ssid)] = 0;
    memcpy(password, credentials->pask, sizeof(credentials->pask));
    password[sizeof(credentials->pask)] = 0;
    if (!ssid[0] || !bl_ble_sync_session_active()) {
        return;
    }

    at_report_string("+SSID:%s\r\n", ssid);
    at_report_string("+PASSWORD:%s\r\n", password);
    if (minimum_wifi_auth > 0) {
        wifi_mgmr_scan_params_t scan = { 0 };
        xSemaphoreTake(scan_complete, 0);
        if (wifi_mgmr_sta_scan(&scan) != 0 || xSemaphoreTake(scan_complete, pdMS_TO_TICKS(8000)) != pdTRUE) {
            return;
        }
        wifi_mgmr_scan_ap_all(NULL, &ap, blufi_select_access_point);
        if (!ap.found) {
            return;
        }
    }
    if (bl_ble_sync_session_active() &&
        at_wifi_sta_provision_connect(ssid, password, ap.found ? ap.bssid : NULL) != 0) {
        AT_CMD_PRINTF("[BLUFI] Wi-Fi connection could not start\r\n");
    }
    memset(password, 0, sizeof(password));
}

static void blufi_disconnect_wifi(void)
{
    at_wifi_sta_disconnect();
}

static void blufi_scan_wifi(void (*complete)(void *))
{
    wifi_mgmr_scan_params_t scan = { 0 };

    wifi_scan_callback = complete;
    if (wifi_mgmr_sta_scan(&scan)) {
        wifi_scan_callback = NULL;
        complete(NULL);
    }
}

static void blufi_scan_item(void *env, void *arg, wifi_mgmr_scan_item_t *item)
{
    void (*complete)(void *) = *(void (**)(void *))arg;
    blesync_wifi_item_t result = {
        .channel = item->channel,
        .auth = item->auth,
        .rssi = item->rssi,
    };

    memcpy(result.ssid, item->ssid, sizeof(result.ssid) - 1);
    memcpy(result.bssid, item->bssid, sizeof(result.bssid));
    complete(&result);
}

static void blufi_get_wifi_state(void (*complete)(void *))
{
    wifi_mgmr_connect_ind_stat_info_t info = { 0 };
    ip4_addr_t ip = { 0 }, mask = { 0 }, gateway = { 0 };
    struct wifi_state state = { 0 };

    wifi_sta_ip4_addr_get(&ip.addr, &mask.addr, &gateway.addr, NULL);
    wifi_mgmr_sta_connect_ind_stat_get(&info);

    state.state = ip.addr ? 0x04 : 0x03;
    ip4addr_ntoa_r(&ip, state.ip, sizeof(state.ip));
    ip4addr_ntoa_r(&mask, state.mask, sizeof(state.mask));
    ip4addr_ntoa_r(&gateway, state.gw, sizeof(state.gw));
    memcpy(state.ssid, info.ssid, sizeof(state.ssid) - 1);
    memcpy(state.bssid, info.bssid, sizeof(state.bssid));
    complete(&state);
}

static const struct blesync_wifi_func wifi_callbacks = {
    .local_connect_remote_ap = blufi_connect_wifi,
    .local_disconnect_remote_ap = blufi_disconnect_wifi,
    .local_wifi_scan = blufi_scan_wifi,
    .local_wifi_state_get = blufi_get_wifi_state,
};

void at_ble_blufi_scan_done(void)
{
    if (provisioning_active) {
        void (*complete)(void *) = wifi_scan_callback;
        wifi_scan_callback = NULL;
        if (complete) {
            wifi_mgmr_scan_ap_all(NULL, &complete, blufi_scan_item);
            complete(NULL);
        }
        xSemaphoreGive(scan_complete);
    }
}

bool at_ble_blufi_active(void)
{
    return provisioning_active && !provisioning.stop_flag;
}

int at_ble_blufi_start(int minimum_auth, const char *name)
{
    const struct bt_data data[] = {
        BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR | BT_LE_AD_GENERAL),
        BT_DATA_BYTES(BT_DATA_MANUFACTURER_DATA, "BL616"),
    };
    const struct bt_data response = BT_DATA(BT_DATA_NAME_COMPLETE, name, strlen(name));
    const struct bt_le_adv_param adv = {
        .id = BT_ID_DEFAULT,
        .options = BT_LE_ADV_OPT_CONNECTABLE | BT_LE_ADV_OPT_USE_IDENTITY,
        .interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
        .interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
    };

    if (provisioning_active) {
        return minimum_auth == minimum_wifi_auth ? 0 : -1;
    }
    if (at_ble_config->work_role != BLE_DISABLE) {
        return -1;
    }
#if defined(CONFIG_ATMODULE_BLE_OTA)
    if (at_ble_ota_active()) {
        return -1;
    }
#endif
    if (at_ble_host_start()) {
        return -1;
    }
    for (unsigned int i = 0; !at_ble_host_ready(); i++) {
        if (i == 500) {
            return -1;
        }
        vTaskDelay(pdMS_TO_TICKS(10) ? pdMS_TO_TICKS(10) : 1);
    }
    if (at_ble_adv_is_active()) {
        return -1;
    }

    if (!scan_complete) {
        scan_complete = xSemaphoreCreateBinaryStatic(&scan_complete_storage);
    }
    minimum_wifi_auth = minimum_auth;
    if (bl_ble_sync_start(&provisioning, &wifi_callbacks)) {
        return -1;
    }
    provisioning_active = true;
    if (bt_le_adv_start(&adv, data, ARRAY_SIZE(data), &response, 1)) {
        at_ble_blufi_stop();
        return -1;
    }
    return 0;
}

int at_ble_blufi_stop(void)
{
    if (!provisioning_active) {
        return 0;
    }
    if (bt_le_adv_stop()) {
        return -1;
    }
    taskENTER_CRITICAL();
    provisioning.stop_flag = 1;
    at_wifi_sta_provision_cancel();
    struct bt_conn *peer = bflb_blesync_conn ? bt_conn_ref(bflb_blesync_conn) : NULL;
    taskEXIT_CRITICAL();
    xSemaphoreGive(scan_complete);
    if (peer) {
        bt_conn_disconnect(peer, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        bt_conn_unref(peer);
    }
    int result = bl_ble_sync_stop(&provisioning);
    if (result == 0) {
        provisioning_active = false;
    }
    return result;
}
