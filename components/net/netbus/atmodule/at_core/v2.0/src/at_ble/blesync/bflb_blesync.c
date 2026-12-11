/** @file
 *  @brief wifiprov  Service
 */
#include "bflb_blesync.h"
#include "at_bt_conn.h"

#include <stdbool.h>
#include <zephyr/types.h>
#include <bluetooth.h>
#include <conn.h>
#include <gatt.h>
#include <bt_uuid.h>
#include <stdio.h>
#include "cJSON.h"
#include "hci_core.h"

static bl_ble_sync_t *active_sync = NULL;
struct bt_conn *bflb_blesync_conn = NULL;
static struct bt_gatt_exchange_params bflb_blesync_exchg_mtu;

static void bflb_blesync_exchange_func(struct bt_conn *conn, u8_t err,
              struct bt_gatt_exchange_params *params)
{
    printf("Exchange %s\r\n", err == 0U ? "successful" : "failed");
}

static void bflb_blesync_disconnected(struct bt_conn *conn, u8_t reason)
{
    taskENTER_CRITICAL();
    if (conn == bflb_blesync_conn) {
        bflb_blesync_conn = NULL;
        active_sync->rbuf_len = 0;
        if (active_sync->pro_handle) {
            pro_trans_ack(active_sync->pro_handle);
        }
    }
    taskEXIT_CRITICAL();
}

static void bflb_blesync_connected(struct bt_conn *conn, u8_t err)
{
    struct bt_conn_info info;

    if (err || bt_conn_get_info(conn, &info) || info.type != BT_CONN_TYPE_LE ||
        info.role != BT_CONN_ROLE_SLAVE) {
        return;
    }

    taskENTER_CRITICAL();
    if (!active_sync || active_sync->stop_flag || bflb_blesync_conn) {
        taskEXIT_CRITICAL();
        return;
    }
    active_sync->session++;
    bflb_blesync_conn = conn;
    taskEXIT_CRITICAL();

    bflb_blesync_exchg_mtu.func = bflb_blesync_exchange_func;
    int ret = bt_gatt_exchange_mtu(conn, &bflb_blesync_exchg_mtu);
    if (!ret) {
        printf("Exchange mtu size pending.\r\n");
    } else {
        printf("Exchange mtu size failure, err: %d\r\n", ret);
    }
}

static void scan_complete_cb(void *param)
{
    blesync_wifi_item_t *item = param;

    if (!active_sync) {
        return;
    }
    if (!item) {
        active_sync->scan_in_progress = 0;
        return;
    }

    if (active_sync->w_ap_item >= WIFI_SCAN_ITEMS_MAX) {
        return;
    }
    memcpy(&active_sync->ap_item[active_sync->w_ap_item], item, sizeof(blesync_wifi_item_t));
    active_sync->w_ap_item++;
}

static void wifi_state_get_cb(void *p_arg)
{
    const struct wifi_state *p_state = p_arg;
    active_sync->state = *p_state;
    xSemaphoreGive(active_sync->xSemaphore);
}

static ssize_t read_data(struct bt_conn *conn,
                         const struct bt_gatt_attr *attr, void *buf,
                         u16_t len, u16_t offset)
{
    taskENTER_CRITICAL();
    if (!active_sync || conn != bflb_blesync_conn || active_sync->rbuf_len == 0) {
        taskEXIT_CRITICAL();
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_PDU);
    }

    ssize_t ret = bt_gatt_attr_read(conn, attr, buf, len, offset,
                                   active_sync->attr_read_buf, active_sync->rbuf_len);
    if (ret >= 0 && offset + ret == active_sync->rbuf_len) {
        active_sync->rbuf_len = 0;
        pro_trans_ack(active_sync->pro_handle);
    }
    taskEXIT_CRITICAL();
    return ret;
}

static ssize_t write_data(struct bt_conn *conn,
                   const struct bt_gatt_attr *attr, const void *buf,
                   u16_t len, u16_t offset, u8_t flags)
{
    taskENTER_CRITICAL();
    if (!active_sync || active_sync->stop_flag || conn != bflb_blesync_conn || offset ||
        !active_sync->receive_queue || !len || len > sizeof(active_sync->send_buf.buf)) {
        taskEXIT_CRITICAL();
        return BT_GATT_ERR(BT_ATT_ERR_WRITE_NOT_PERMITTED);
    }
    active_sync->send_buf.session = active_sync->session;
    active_sync->send_buf.len = len;
    memcpy(active_sync->send_buf.buf, buf, len);
    BaseType_t queued = xQueueSend(active_sync->receive_queue, &active_sync->send_buf, 0);
    taskEXIT_CRITICAL();

    return queued == pdTRUE ? len : BT_GATT_ERR(BT_ATT_ERR_INSUFFICIENT_RESOURCES);
}

static bool blesync_has_worker_peer(const bl_ble_sync_t *sync)
{
    return !sync->stop_flag && bflb_blesync_conn && sync->worker_session == sync->session;
}

bool bl_ble_sync_session_active(void)
{
    taskENTER_CRITICAL();
    bool connected = active_sync && blesync_has_worker_peer(active_sync);
    taskEXIT_CRITICAL();
    return connected;
}

static int blesync_send(void *p_drv, const void *buf, size_t bytes)
{
    bl_ble_sync_t *sync = p_drv;

    taskENTER_CRITICAL();
    if (!blesync_has_worker_peer(sync) || bytes > sizeof(sync->attr_read_buf)) {
        taskEXIT_CRITICAL();
        return -1;
    }
    memcpy(sync->attr_read_buf, buf, bytes);
    sync->rbuf_len = bytes;
    taskEXIT_CRITICAL();
    return 0;
}

static int blesync_send_json(bl_ble_sync_t *sync, cJSON *root)
{
    char *json = root ? cJSON_Print(root) : NULL;
    int result = json ? pro_trans_layer_ack_read(sync->pro_handle, json, strlen(json)) : -PRO_NO_MEM;
    cJSON_free(json);
    cJSON_Delete(root);
    return result == PRO_OK ? PRO_OK : PRO_ERROR;
}

static int blesync_receive_event(void *p_drv, struct pro_event *p_event)
{
    char bssid[20] = {0};
    blesync_wifi_item_t *p_item;
    cJSON *p_root;
    bl_ble_sync_t *sync = p_drv;

    if (!bl_ble_sync_session_active()) {
        return PRO_ERROR;
    }

    printf("event type %d, id %d\r\n", p_event->type, p_event->event_id);

    if (p_event->type == PROTOCOL_EVENT_DATA) {

        switch (p_event->event_id) {
        case DATA_STA_WIFI_BSSID:
            break;
        case DATA_STA_WIFI_SSID:
            if (p_event->length > sizeof(active_sync->conn_info.ssid)) {
                return PRO_ERROR;
            }
            memset(active_sync->conn_info.ssid, 0, sizeof(active_sync->conn_info.ssid));
            active_sync->conn_info.ssid_tail[0] = 0;
            if (p_event->length) {
                memcpy(active_sync->conn_info.ssid, p_event->p_buf, p_event->length);
            }
            break;
        case DATA_STA_WIFI_PASSWORD:
            if (p_event->length > sizeof(active_sync->conn_info.pask)) {
                return PRO_ERROR;
            }
            memset(active_sync->conn_info.pask, 0, sizeof(active_sync->conn_info.pask));
            if (p_event->length) {
                memcpy(active_sync->conn_info.pask, p_event->p_buf, p_event->length);
            }
            break;
        default:
            return PRO_ERROR;
        }

    } else if (p_event->type == PROTOCOL_EVENT_CMD) {

        switch (p_event->event_id) {
        case CMD_CONNECT_WIFI:
            if (active_sync->wifi_func->local_connect_remote_ap) {
                active_sync->wifi_func->local_connect_remote_ap(&active_sync->conn_info);
            }
            break;
        case CMD_DISCONNECT_WIFI:
            if (active_sync->wifi_func->local_disconnect_remote_ap) {
                active_sync->wifi_func->local_disconnect_remote_ap();
            }
            break;
        case CMD_WIFI_SCAN:
            if (!active_sync->scan_in_progress && active_sync->wifi_func->local_wifi_scan) {
                active_sync->r_ap_item = 0;
                active_sync->w_ap_item = 0;
                active_sync->scan_in_progress = 1;
                active_sync->wifi_func->local_wifi_scan(scan_complete_cb);
            }
            break;
        case CMD_WIFI_DATA_GET:

            if (active_sync->w_ap_item == 0) {
                return PRO_NOT_READY;
            }

            if (active_sync->r_ap_item == active_sync->w_ap_item) {
                active_sync->r_ap_item = 0;
                active_sync->w_ap_item = 0;
                printf("wifi list end\r\n");
                break;
            }

            printf("item_nums %d\r\n", active_sync->r_ap_item);
            p_item = &active_sync->ap_item[active_sync->r_ap_item++];

            p_root = cJSON_CreateObject();

            snprintf(bssid, sizeof(bssid), "%02X:%02X:%02X:%02X:%02X:%02X",
                    p_item->bssid[0],
                    p_item->bssid[1],
                    p_item->bssid[2],
                    p_item->bssid[3],
                    p_item->bssid[4],
                    p_item->bssid[5]);

            cJSON_AddNumberToObject(p_root, "chan", p_item->channel);
            cJSON_AddStringToObject(p_root, "bssid", bssid);
            cJSON_AddNumberToObject(p_root, "rssi", p_item->rssi);
            cJSON_AddStringToObject(p_root, "ssid", p_item->ssid);

            //0: open; 1:wep; 2:WPA/WPA2 - PSK; 3: WPA/WPA2 - Enterprise; 0xFF: unknown
            cJSON_AddNumberToObject(p_root, "auth", p_item->auth);
            return blesync_send_json(sync, p_root);
        case CMD_PROV_STOP:
            break;
        case CMD_WIFI_STATE_GET:
            if (active_sync->wifi_func->local_wifi_state_get) {
                active_sync->wifi_func->local_wifi_state_get(wifi_state_get_cb);
                if (xSemaphoreTake(active_sync->xSemaphore,
                                   (TickType_t)PRO_CONFIG_TIMEOUT) != pdTRUE) {
                    return PRO_ERROR;
                }
                snprintf(bssid, sizeof(bssid), "%02X:%02X:%02X:%02X:%02X:%02X",
                        active_sync->state.bssid[0],
                        active_sync->state.bssid[1],
                        active_sync->state.bssid[2],
                        active_sync->state.bssid[3],
                        active_sync->state.bssid[4],
                        active_sync->state.bssid[5]);
                p_root = cJSON_CreateObject();
                cJSON_AddNumberToObject(p_root, "state", active_sync->state.state);
                cJSON_AddStringToObject(p_root, "ip", active_sync->state.ip);
                cJSON_AddStringToObject(p_root, "gw", active_sync->state.gw);
                cJSON_AddStringToObject(p_root, "mask", active_sync->state.mask);
                cJSON_AddStringToObject(p_root, "ssid", active_sync->state.ssid);
                cJSON_AddStringToObject(p_root, "bssid", bssid);
                return blesync_send_json(sync, p_root);
            }
            break;
        case CMD_GET_VERSION:
            pro_trans_layer_ack_read(active_sync->pro_handle,
                                     BFLB_BLESYNC_BLE_VERSION,
                                     sizeof(BFLB_BLESYNC_BLE_VERSION));
            break;
        default:
            return PRO_ERROR;
        }
    }

    return PRO_OK;
}

static const struct pro_func ble_gatt_func = {
    blesync_send,
    blesync_receive_event,
};

static void blesync_task (void *p_arg)
{
    uint16_t protocol_mtu = 0;
    struct queue_buf recv_buf;
    bl_ble_sync_t *index = (bl_ble_sync_t *)p_arg;

    index->pro_handle = pro_trans_init(&index->pro_dev, &ble_gatt_func, index);

    index->xSemaphore = xSemaphoreCreateBinaryStatic(&index->xSemaphoreBuffer);
    index->receive_queue = xQueueCreateStatic(BLE_PROV_QUEUE_NUMS,
                                        sizeof(index->buf[0]),
                                        (uint8_t *)index->buf,
                                        &index->xQueueBuffer);

    while (!index->stop_flag) {

        if (xQueueReceive(index->receive_queue,
                          &recv_buf,
                          (TickType_t)PRO_CONFIG_TIMEOUT) == pdTRUE) {
            if (index->stop_flag) {
                break;
            }
            taskENTER_CRITICAL();
            bool current = bflb_blesync_conn && recv_buf.session == index->session;
            AT_BT_CONN_REF(peer, current ? at_bt_conn_acquire(bflb_blesync_conn) : NULL);
            bool new_session = current && index->worker_session != recv_buf.session;
            if (new_session) {
                index->worker_session = recv_buf.session;
            }
            taskEXIT_CRITICAL();
            if (!peer) {
                continue;
            }
            if (new_session) {
                memset(&index->conn_info, 0, sizeof(index->conn_info));
                pro_trans_reset(index->pro_handle);
            }
            protocol_mtu = bt_gatt_get_mtu(peer) - 3;
            at_bt_conn_release(&peer);
            if (bl_ble_sync_session_active() &&
                pro_trans_read(index->pro_handle, recv_buf.buf,
                               recv_buf.len, protocol_mtu) != PRO_OK) {
                printf("protocol analyze failed\r\n");
            }

        } else {
            pro_trans_reset(index->pro_handle);
        }
    }
    pro_trans_reset(index->pro_handle);
    memset(&index->conn_info, 0, sizeof(index->conn_info));
    /* The AT task deletes this suspended worker before reusing its static TCB. */
    taskENTER_CRITICAL();
    index->worker_running = 0;
    vTaskSuspend(NULL);
    taskEXIT_CRITICAL();
}

static struct bt_gatt_attr attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_WIFI_PROV),
    BT_GATT_CHARACTERISTIC(BT_UUID_WIFIPROV_READ,
                                BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                                BT_GATT_PERM_READ ,
                                read_data,
                                NULL,
                                NULL),

    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    BT_GATT_CHARACTERISTIC(BT_UUID_WIFIPROV_WRITE,
                                BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                                BT_GATT_PERM_WRITE,
                                NULL,
                                write_data,
                                NULL),
};

static struct bt_gatt_service wifiprov_server = BT_GATT_SERVICE(attrs);

static struct bt_conn_cb bflb_blesync_conn_callbacks = {
    .connected = bflb_blesync_connected,
    .disconnected = bflb_blesync_disconnected,
};

int bl_ble_sync_start(bl_ble_sync_t *index, const struct blesync_wifi_func *func)
{
    if (index == NULL || func == NULL || active_sync) {
        printf("ble sync init failed\r\n");
        return -1;
    }

    memset(index, 0, sizeof(bl_ble_sync_t));
    active_sync = index;
    index->wifi_func = func;
    for (size_t i = 0; i < ARRAY_SIZE(attrs); i++) {
        attrs[i].handle = 0;
    }
    if (bt_gatt_service_register(&wifiprov_server)) {
        active_sync = NULL;
        return -1;
    }

    index->worker_running = 1;
    index->task_handle = xTaskCreateStatic(blesync_task,
                                    "pro",
                                    BLE_PROV_TASK_STACK_SIZE,
                                    index,
                                    10,
                                    index->stack,
                                    &index->task);
    if (!index->task_handle) {
        bt_gatt_service_unregister(&wifiprov_server);
        active_sync = NULL;
        return -1;
    }
    bt_conn_cb_register(&bflb_blesync_conn_callbacks);
    return 0;
}

int bl_ble_sync_stop(bl_ble_sync_t *index)
{
    if (!index || active_sync != index) {
        return -1;
    }

    taskENTER_CRITICAL();
    index->stop_flag = 1;
    if (index->pro_handle) {
        pro_trans_ack(index->pro_handle);
    }
    taskEXIT_CRITICAL();
    bt_conn_cb_unregister(&bflb_blesync_conn_callbacks);
    bt_gatt_service_unregister(&wifiprov_server);
    struct queue_buf wake = {0};
    if (index->receive_queue) {
        xQueueSend(index->receive_queue, &wake, 0);
    }

    while (index->scan_in_progress || index->worker_running) {
        vTaskDelay(10);
    }
    vTaskDelete(index->task_handle);
    active_sync = NULL;
    bflb_blesync_conn = NULL;
    return 0;
}
