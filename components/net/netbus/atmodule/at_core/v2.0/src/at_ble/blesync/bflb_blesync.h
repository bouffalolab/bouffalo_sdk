#ifndef _BL_BLE_SYNC_H_
#define _BL_BLE_SYNC_H_

#include "conn.h"
#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>
#include "transfer.h"

#define BFLB_BLESYNC_BLE_VERSION "v1.1.0"

#define BLE_PROV_BUF_SIZE 256
#define BLE_PROV_TASK_STACK_SIZE 512
#define WIFI_SCAN_ITEMS_MAX 50
#define BLE_PROV_QUEUE_NUMS 2

#define BT_UUID_WIFI_PROV   BT_UUID_DECLARE_16(0xffff)

#define BT_UUID_WIFIPROV_WRITE    BT_UUID_DECLARE_16(0xff01)
#define BT_UUID_WIFIPROV_READ     BT_UUID_DECLARE_16(0xff02)

typedef struct blesync_wifi_item {
    char ssid[33];
    uint8_t bssid[6];
    uint8_t channel;
    uint8_t auth;
    int8_t rssi;
} blesync_wifi_item_t;

struct wifi_conn {
    uint8_t ssid[32];
    uint8_t ssid_tail[1];
    uint8_t pask[64];
};

struct blesync_wifi_func {
    void (*local_connect_remote_ap) (struct wifi_conn *conn_info);
    void (*local_disconnect_remote_ap) (void);
    void (*local_wifi_scan) (void(*complete)(void *));
    void (*local_wifi_state_get) (void(*state_get)(void *));
};

struct queue_buf {
    uint8_t buf[BLE_PROV_BUF_SIZE];
    uint32_t len;
    uint32_t session;
};

struct wifi_state {
    char ip[16];
    char gw[16];
    char mask[16];
    char ssid[33];
    uint8_t bssid[6];
    uint8_t state;
};

typedef struct bl_ble_sync {
    SemaphoreHandle_t xSemaphore;
    StaticSemaphore_t xSemaphoreBuffer;
    struct wifi_state state;

    QueueHandle_t receive_queue;
    StaticQueue_t xQueueBuffer;
    struct queue_buf buf[BLE_PROV_QUEUE_NUMS];
    struct queue_buf send_buf;

    pro_handle_t pro_handle;
    const struct blesync_wifi_func *wifi_func;

    uint8_t attr_read_buf[BLE_PROV_BUF_SIZE];
    uint16_t rbuf_len;

    uint8_t worker_running;
    uint8_t scan_in_progress;
    uint8_t stop_flag;

    struct wifi_conn conn_info;

    uint32_t session;
    uint32_t worker_session;

    StackType_t stack[BLE_PROV_TASK_STACK_SIZE];
    StaticTask_t task;
    TaskHandle_t task_handle;

    struct pro_dev pro_dev;

    blesync_wifi_item_t ap_item[WIFI_SCAN_ITEMS_MAX];
    uint8_t w_ap_item;
    uint8_t r_ap_item;

} bl_ble_sync_t;

extern struct bt_conn *bflb_blesync_conn;

int bl_ble_sync_start(bl_ble_sync_t *index, const struct blesync_wifi_func *func);

int bl_ble_sync_stop(bl_ble_sync_t *index);

bool bl_ble_sync_session_active(void);

#endif
