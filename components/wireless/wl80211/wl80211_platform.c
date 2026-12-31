#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdarg.h>

#include "bflb_irq.h"
#include "mm.h"

#include "wl80211_mac.h"
#include "wl80211_platform.h"
#include "lwip/tcpip.h"

/* MACSW_MAX_BA_RX is not defined by macsw.h (no hard-coded value there);
 * derive it from the config value that was pulled in above. */
#if !MACSW_AMPDU_RX
#define MACSW_MAX_BA_RX 0
#elif defined(CFG_BARX)
#define MACSW_MAX_BA_RX CFG_BARX
#else
#define MACSW_MAX_BA_RX 2 /* safe fallback */
#endif

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include "timers.h"

#include "wl80211.h"

#include "wl80211_async_event.h"
#include "sysinit.h"
#include "wifi_mgmr.h"

#ifdef BL616
#include "bl616_sys.h"
#endif

/* Real startup entry points used only by the SDK. */
void _wifi_task_create(void);
void _wl80211_init(void);
void _wl80211_mgmr_init(void);

#define DBG_TAG "WIFI_INIT"
#include "log.h"

static void wifi_sysinit_event_loop(void *arg, uint32_t value)
{
    (void)arg;
    (void)value;

    vTaskSuspendAll();
    async_event_loop();
    xTaskResumeAll();
}

static void wifi_sysinit_event_loop_wake(void)
{
    TickType_t wait = portMAX_DELAY;

    if (xTimerGetTimerDaemonTaskHandle() == xTaskGetCurrentTaskHandle()) {
        wait = 0;
    }

    if (xTimerPendFunctionCall(wifi_sysinit_event_loop, NULL, 0, wait) != pdPASS) {
        abort();
    }
}

static void wifi_sysinit_events(const void *arg)
{
    (void)arg;
    /* The async event loop must be ready before the synchronous Wi-Fi
     * bring-up and the application main(). */
    async_event_init(wifi_sysinit_event_loop_wake);
}
SYSINIT(wifi_events, SI_SUB_EVENTS, SI_ORDER_FIRST, wifi_sysinit_events, NULL);

#ifndef WL80211_WIFI_STARTUP_PRIORITY
#define WL80211_WIFI_STARTUP_PRIORITY 10
#endif
#ifndef WL80211_FIRMWARE_SETTLE_DELAY_MS
#define WL80211_FIRMWARE_SETTLE_DELAY_MS 300
#endif
#ifndef WL80211_APP_EVENTS_PRIORITY
#define WL80211_APP_EVENTS_PRIORITY 1
#endif

/* WL80211 bring-up needs a task priority below the Wi-Fi firmware task (27);
 * otherwise the SYSINIT continuation task (configMAX_PRIORITIES - 1) sends the
 * first KE message before the firmware has run macswl_init()/ke_init(). The
 * MM_RESET_REQ is then dropped and macif_kmsg_call() waits forever. Temporarily
 * lower the SYSINIT task priority instead of creating a private startup task. */
#if !defined(INCLUDE_vTaskPrioritySet) || (INCLUDE_vTaskPrioritySet != 1)
#error "WL80211 SYSINIT bring-up requires INCLUDE_vTaskPrioritySet = 1 in FreeRTOSConfig.h"
#endif

static void wifi_sysinit_start(const void *arg)
{
    (void)arg;

    /* Runs synchronously before the application main(); the async event loop is
     * already initialized (SI_SUB_EVENTS). */
#ifdef BL616
    /* Restore the configured Wi-Fi/BT memory split after low-power setup. */
    if (bl_sys_em_config() != 0) {
        abort();
    }
#endif

    /* The continuation task runs at configMAX_PRIORITIES - 1, above the Wi-Fi
     * firmware task (27). Lower it so the firmware preempts the SYSINIT task
     * right after _wifi_task_create() and finishes macswl_init()/ke_init()
     * before the first KE message is sent. */
    vTaskPrioritySet(NULL, WL80211_WIFI_STARTUP_PRIORITY);

    LOG_I("Starting wifi ...\r\n");
    _wifi_task_create();

    /* The WL80211 port needs firmware settling before host setup. */
    vTaskDelay(pdMS_TO_TICKS(WL80211_FIRMWARE_SETTLE_DELAY_MS));

    /* The SDK owns TCP/IP initialization; WIRELESS runs before SI_SUB_APP. */
    _tcpip_init(NULL, NULL);
    _wl80211_init();
    /* The Wi-Fi layer always owns the low-level event bridge
     * (EV_WL80211 -> EV_WIFI translation and manager handling). Upper layers
     * only observe the system async event bus; the Wi-Fi layer never depends
     * on their configuration. */
    _wl80211_mgmr_init();

    /* Back to the priority used by sysinit_freertos.c for the continuation
     * task; the remaining WIRELESS/NET/APP records must not be preempted by
     * application tasks. */
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1);

    /* System-internal readiness events (isolated from the application-facing
     * compatibility events). */
    if (async_post_event(EV_WIFI, CODE_WIFI_ON_INIT_DONE_SYS, 0) != 0 ||
        async_post_event(EV_WIFI, CODE_WIFI_ON_MGMR_DONE_SYS, 0) != 0) {
        abort();
    }
}
SYSINIT(wifi_start, SI_SUB_WIRELESS, SI_ORDER_FIRST, wifi_sysinit_start, NULL);

/* Application-facing compatibility events. This record runs after the APP
 * main() record (SI_SUB_APP/MIDDLE), so application filters and tasks created
 * by main() exist. The SYSINIT task is temporarily lowered to let application
 * tasks run while the events are queued, then restored for the remaining
 * records. The events stay isolated from the internal CODE_WIFI_ON_*_SYS
 * events. */
static void wifi_app_events(const void *arg)
{
    (void)arg;

    vTaskPrioritySet(NULL, WL80211_APP_EVENTS_PRIORITY);
    if (async_post_event(EV_WIFI, CODE_WIFI_ON_INIT_DONE, 0) != 0 ||
        async_post_event(EV_WIFI, CODE_WIFI_ON_MGMR_DONE, 0) != 0) {
        abort();
    }
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1);
}
SYSINIT(wifi_app_events, SI_SUB_APP, SI_ORDER_LAST, wifi_app_events, NULL);

extern int mfg_media_read_macaddr_with_lock(uint8_t mac[6], uint8_t reload);

static TimerHandle_t timeout_tmr;
const struct platform_feature wl80211_platform_feature[] = {
    { .he_mcs = 1, .band_5g = 1 },
    { .he_mcs = 1, .band_5g = 0 },
};

/// RX Packet Reordering Buffer Size
#define MACSW_AMPDU_RX_BUF_SIZE CFG_REORD_BUF
#if (MACSW_AMPDU_RX && ((MACSW_AMPDU_RX_BUF_SIZE < 4) || (MACSW_AMPDU_RX_BUF_SIZE > 64)))
#error "Incorrect reordering buffer size"
#endif

// for station/ap mode
#define WL80211_RX_DESC_MPDU_LEN  (sizeof(struct wl80211_mac_rx_desc) + CO_ALIGN4_HI(RX_MAX_AMSDU_SUBFRAME_LEN + 1))
// for monitor mode
#define WL80211_RX_DESC_AMSDU_LEN (sizeof(struct wl80211_mac_rx_desc) + CO_ALIGN4_HI(MACSW_CONFIG(MACSW_MAX_AMSDU_RX)))

/* Keep enough ordinary RX buffers when no BA/reordering buffers are reserved. */
#if MACSW_AMPDU_RX
#define WL80211_RX_BUF_NUM 2
#else
#define WL80211_RX_BUF_NUM 4
#endif
#define WL80211_RX_BUF_MEM_LEN    ((MACSW_MAX_BA_RX * MACSW_AMPDU_RX_BUF_SIZE + WL80211_RX_BUF_NUM) * WL80211_RX_DESC_MPDU_LEN)
const unsigned int wl80211_rx_buf_mem_len = WL80211_RX_BUF_MEM_LEN;
uint32_t wl80211_rx_buf_mem[CO_ALIGN4_HI(WL80211_RX_BUF_MEM_LEN) / sizeof(uint32_t)] __SHAREDRAM;

uint32_t rtos_ms2tick(int ms)
{
    uint32_t tick;

    tick = (uint32_t)(pdMS_TO_TICKS(ms));

    return tick;
}

static TickType_t rtos_timeout_2_tickcount(int timeout_ms)
{
    if (timeout_ms < 0) {
        return portMAX_DELAY;
    } else {
        return pdMS_TO_TICKS(timeout_ms);
    }
}

void rtos_lock(void)
{
    vTaskEnterCritical();
}

void rtos_unlock(void)
{
    vTaskExitCritical();
}

uint32_t rtos_now(bool isr)
{
    TickType_t ticks;

    if (isr) {
        ticks = xTaskGetTickCountFromISR();
    } else {
        ticks = xTaskGetTickCount();
    }

    return (uint32_t)(((uint64_t)ticks * 1000U) / configTICK_RATE_HZ);
}

int rtos_semaphore_create(rtos_semaphore *semaphore, int max_count, int init_count)
{
    int res = -1;

    if (max_count == 1) {
        *semaphore = xSemaphoreCreateBinary();

        if (*semaphore != 0) {
            if (init_count) {
                xSemaphoreGive(*semaphore);
            }
            res = 0;
        }
    } else {
        *semaphore = xSemaphoreCreateCounting(max_count, init_count);

        if (*semaphore != 0) {
            res = 0;
        }
    }

    return res;
}

void rtos_semaphore_delete(rtos_semaphore semaphore)
{
    vSemaphoreDelete(semaphore);
}

int rtos_semaphore_wait(rtos_semaphore semaphore, int timeout)
{
    BaseType_t res = pdPASS;

    res = xSemaphoreTake(semaphore, rtos_timeout_2_tickcount(timeout));

    return (res == errQUEUE_EMPTY);
}

int rtos_semaphore_signal(rtos_semaphore semaphore, bool isr)
{
    BaseType_t res;

    if (isr) {
        BaseType_t task_woken = pdFALSE;

        res = xSemaphoreGiveFromISR(semaphore, &task_woken);
        portYIELD_FROM_ISR(task_woken);
    } else {
        res = xSemaphoreGive(semaphore);
    }

    return (res == errQUEUE_FULL);
}

int rtos_mutex_create(rtos_mutex *mutex)
{
    int res = -1;

    *mutex = xSemaphoreCreateMutex();
    if (*mutex != 0) {
        res = 0;
    }

    return res;
}

void rtos_mutex_delete(rtos_mutex mutex)
{
    assert(xSemaphoreGetMutexHolder(mutex) == NULL);
    vSemaphoreDelete(mutex);
}

void rtos_mutex_lock(rtos_mutex mutex)
{
    xSemaphoreTake(mutex, portMAX_DELAY);
}

void rtos_mutex_unlock(rtos_mutex mutex)
{
    xSemaphoreGive(mutex);
}

extern unsigned int timeouts_handler(void);
static void timeout_tmr_do(TimerHandle_t xTimer)
{
    unsigned int t = timeouts_handler();
    if (xTimerChangePeriod(timeout_tmr, t, 0) != pdPASS) {
        wl80211_printf("Change timeout timer period failed!!!");
    }
}

void rtos_timeouts_init(void)
{
    timeout_tmr = xTimerCreate("sys_timeout", portMAX_DELAY, pdTRUE, NULL, timeout_tmr_do);
    if (timeout_tmr == NULL) {
        abort();
    }

    if (xTimerStart(timeout_tmr, portMAX_DELAY) != pdPASS) {
        abort();
    }
}

void rtos_timeouts_start(unsigned int delay)
{
    xTimerChangePeriod(timeout_tmr, delay, portMAX_DELAY);
}

#ifdef COMPAT_WIFI_MGMR
#if defined(CONFIG_WL80211_P2P)
#define WL80211_EVT_TASK_STACK_DEPTH 1536
#else
#define WL80211_EVT_TASK_STACK_DEPTH 256
#endif

static void evt_handler_wrapper(void (*handler)(void))
{
    assert(handler != NULL);
    handler();

    vTaskDelete(NULL);
}

void rtos_start_evt_task(void (*handler)(void))
{
    if (!handler) {
        return;
    }

    xTaskCreate((void *)evt_handler_wrapper, "evt", WL80211_EVT_TASK_STACK_DEPTH, handler, 20, NULL);
}
#endif

/**
****************************************************************************************
* @brief Post event
****************************************************************************************
*/
void wl80211_post_event(int code1, int code2)
{
    async_post_event(EV_WL80211, code1, code2);
}

void wl80211_post_event_with_mac(int code1, int code2, const uint8_t mac[6])
{
    async_post_event_with_mac(EV_WL80211, code1, code2, mac);
}

// platform feature set index
int platform_feature_index(void)
{
#if defined(BL618DG)
    return 0;
#elif defined(BL616CL) || defined(BL616)
    return 1;
#endif
}

int platform_get_mac(uint8_t vif_type, uint8_t mac[6])
{
    (void)vif_type;
    return mfg_media_read_macaddr_with_lock((uint8_t *)mac, 1);
}

/*
 ****************************************************************************************
 * WRAM MEMORY ALLOCATION FUNCTIONS
 ****************************************************************************************
 */

/* The total memory size tracking (always active for diagnostics) */
static size_t g_wl80211_wram_mem_size_malloced;
static size_t g_wl80211_wram_mem_size_freed;

static size_t wl80211_wram_mem_size_usage_snapshot(void)
{
    size_t usage;
    uintptr_t flags = bflb_irq_save();
    usage = g_wl80211_wram_mem_size_malloced - g_wl80211_wram_mem_size_freed;
    bflb_irq_restore(flags);
    return usage;
}
static void wl80211_wram_mem_size_add_malloced(size_t size)
{
    uintptr_t flags = bflb_irq_save();
    g_wl80211_wram_mem_size_malloced += size;
    bflb_irq_restore(flags);
}
static void wl80211_wram_mem_size_add_freed(size_t size)
{
    uintptr_t flags = bflb_irq_save();
    g_wl80211_wram_mem_size_freed += size;
    bflb_irq_restore(flags);
}

/* The total memory count tracking (always active for diagnostics) */
static size_t g_wl80211_wram_mem_cnt_malloced;
static size_t g_wl80211_wram_mem_cnt_freed;

static size_t wl80211_wram_mem_cnt_usage_snapshot(void)
{
    size_t usage;
    uintptr_t flags = bflb_irq_save();
    usage = g_wl80211_wram_mem_cnt_malloced - g_wl80211_wram_mem_cnt_freed;
    bflb_irq_restore(flags);
    return usage;
}
static void wl80211_wram_mem_cnt_add_malloced(void)
{
    uintptr_t flags = bflb_irq_save();
    g_wl80211_wram_mem_cnt_malloced += 1;
    bflb_irq_restore(flags);
}
static void wl80211_wram_mem_cnt_add_freed(void)
{
    uintptr_t flags = bflb_irq_save();
    g_wl80211_wram_mem_cnt_freed += 1;
    bflb_irq_restore(flags);
}

/**
 * @brief Allocate memory in WRAM region (WiFi RAM)
 *
 * This function allocates memory from the WiFi RAM (WRAM) region.
 * It also tracks the total allocated memory size and count, and enforces limits if configured.
 *
 * @param[in] size Size of memory to allocate in bytes
 * @return Pointer to allocated memory, or NULL on failure
 *
 * @note Memory allocated by this function MUST be freed using wl80211_platform_free_wram()
 */
void *wl80211_platform_malloc_wram(size_t size)
{
    /* Check memory size limit */
#if CONFIG_WL80211_WRAM_MEM_SIZE_LIMIT
    if (wl80211_wram_mem_size_usage_snapshot() + size > CONFIG_WL80211_WRAM_MEM_SIZE_LIMIT) {
        return NULL;
    }
#endif
    /* Check memory count limit */
#if CONFIG_WL80211_WRAM_MEM_CNT_LIMIT
    if (wl80211_wram_mem_cnt_usage_snapshot() + 1 > CONFIG_WL80211_WRAM_MEM_CNT_LIMIT) {
        return NULL;
    }
#endif

    void *ptr = kmalloc(size, MM_FLAG_HEAP_WRAM_0);
    if (!ptr) {
        return NULL;
    }

    /* Update memory usage size */
    wl80211_wram_mem_size_add_malloced(kmalloc_size(ptr));
    /* Update memory usage count */
    wl80211_wram_mem_cnt_add_malloced();

    return ptr;
}

/**
 * @brief Free memory from WRAM region
 *
 * Frees memory that was allocated by wl80211_platform_malloc_wram().
 *
 * @param[in] ptr Pointer to memory to free
 */
void wl80211_platform_free_wram(void *ptr)
{
    if (!ptr) {
        return;
    }

    /* Update memory freed size */
    wl80211_wram_mem_size_add_freed(kmalloc_size(ptr));
    /* Update memory freed count */
    wl80211_wram_mem_cnt_add_freed();

    kfree(ptr);
}

/** Get current WRAM memory size usage
 *
 * @return Current allocated memory size in bytes
 */
size_t wl80211_platform_get_wram_mem_size_usage(void)
{
    return wl80211_wram_mem_size_usage_snapshot();
}

/** Get current WRAM memory count usage
 *
 * @return Current allocated memory count
 */
size_t wl80211_platform_get_wram_mem_cnt_usage(void)
{
    return wl80211_wram_mem_cnt_usage_snapshot();
}

/** * @brief Allocate memory in WRAM region without limit
 *
 * This function allocates memory from the WiFi RAM (WRAM) region without enforcing any limits.
 * It is intended for use cases where the caller needs to bypass the standard memory usage tracking.
 * For example, when sending the Wi-Fi management frames
 *
 * @param[in] size Size of memory to allocate in bytes
 * @return Pointer to allocated memory, or NULL on failure
 *
 * @note Memory allocated by this function MUST be freed using wl80211_platform_free_wram_nolimit()
 */
void *wl80211_platform_malloc_wram_nolimit(size_t size)
{
    void *ptr = NULL;
    ptr = kmalloc(size, MM_FLAG_HEAP_WRAM_0);
    if (!ptr) {
        return NULL;
    }
    wl80211_wram_mem_size_add_malloced(kmalloc_size(ptr));
    wl80211_wram_mem_cnt_add_malloced();
    return ptr;
}

/** * @brief Free memory allocated from WRAM region without limit
 *
 * Frees memory that was allocated by wl80211_platform_malloc_wram_nolimit().
 *
 * @param[in] ptr Pointer to memory to free
 */
void wl80211_platform_free_wram_nolimit(void *ptr)
{
    if (!ptr) {
        return;
    }
    wl80211_wram_mem_size_add_freed(kmalloc_size(ptr));
    wl80211_wram_mem_cnt_add_freed();
    kfree(ptr);
}

/*
 ****************************************************************************************
 * PRINTF FUNCTION
 ****************************************************************************************
 */

int wl80211_printf(const char *fmt, ...)
{
    va_list args;
    int ret;
    va_start(args, fmt);
    ret = vprintf(fmt, args);
    va_end(args);

    return ret;
}

/*
 ****************************************************************************************
 * CLI COMMAND REGISTRATION (Platform-Specific)
 ****************************************************************************************
 */

#if defined(CONFIG_SHELL) && defined(COMPAT_WIFI_MGMR)
#include "shell.h"

/* Forward declarations of CLI command functions from wifi_mgmr_cli.c */
extern int wifi_connect_cmd(int argc, char **argv);
extern int wifi_disconnect_cmd(int argc, char **argv);
extern void wifi_scan_cmd(int argc, char **argv);
extern void wifi_info_cmd(int argc, char **argv);
extern void wifi_sta_autoconnect_enable_cmd(int argc, char **argv);
extern void wifi_sta_autoconnect_disable_cmd(int argc, char **argv);
extern void wifi_country_code_get_cmd(int argc, char **argv);
extern void wifi_country_code_set_cmd(int argc, char **argv);
extern void wifi_ap_start_cmd(int argc, char **argv);
extern void wifi_ap_stop_cmd(int argc, char **argv);
extern void wifi_sta_list_cmd(int argc, char **argv);
extern void wifi_ap_deauth_sta_cmd(int argc, char **argv);
extern void wifi_ap_set_max_sta_cmd(int argc, char **argv);
extern void wifi_sta_ps_enter_cmd(int argc, char **argv);
extern void wifi_sta_ps_exit_cmd(int argc, char **argv);
extern void wifi_sta_info_cmd(int argc, char **argv);
extern void set_ipv4_cmd(int argc, char **argv);
extern void wifi_keyram_cmd(int argc, char **argv);
extern void wifi_ap_set_max_idle_time_cmd(int argc, char **argv);
extern void netstat_cmd(int argc, char **argv);

/* CLI command exports - automatically registered when shell component is enabled */
SHELL_CMD_EXPORT_ALIAS(wifi_connect_cmd, wifi_sta_connect, wifi station connect);
SHELL_CMD_EXPORT_ALIAS(wifi_disconnect_cmd, wifi_sta_disconnect, wifi station disconnect);
SHELL_CMD_EXPORT_ALIAS(wifi_scan_cmd, wifi_scan, wifi scan);
SHELL_CMD_EXPORT_ALIAS(wifi_info_cmd, wifi_info, wifi info);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_autoconnect_enable_cmd, wifi_sta_autoconnect_enable, wifi sta enable autoconnect);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_autoconnect_disable_cmd, wifi_sta_autoconnect_disable, wifi sta disable autoconnect);
SHELL_CMD_EXPORT_ALIAS(wifi_country_code_get_cmd, wifi_country_code_get, wifi get country code);
SHELL_CMD_EXPORT_ALIAS(wifi_country_code_set_cmd, wifi_country_code_set, wifi set country code);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_start_cmd, wifi_ap_start, wifi ap start);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_stop_cmd, wifi_ap_stop, wifi ap stop);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_list_cmd, wifi_sta_list, wifi ap sta list);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_deauth_sta_cmd, wifi_ap_deauth_sta, wifi ap deauth sta);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_set_max_sta_cmd, wifi_ap_max_sta, config AP max sta);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_ps_enter_cmd, wifi_sta_ps_enter, wifi sta enter ps mode);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_ps_exit_cmd, wifi_sta_ps_exit, wifi sta exit ps mode);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_info_cmd, wifi_sta_info, show wifi sta info);
SHELL_CMD_EXPORT_ALIAS(set_ipv4_cmd, set_ipv4, set sta netif static ipv4);
SHELL_CMD_EXPORT_ALIAS(wifi_keyram_cmd, wifi_keyram, show keyram);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_set_max_idle_time_cmd, wifi_ap_set_max_idle_time, wifi ap set max idle time);
SHELL_CMD_EXPORT_ALIAS(netstat_cmd, netstat, dump TCP / UDP PCB table with states and RX / TX queue sizes.);

#endif /* CONFIG_SHELL */
