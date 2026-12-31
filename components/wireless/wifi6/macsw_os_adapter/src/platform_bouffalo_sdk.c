#include <assert.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform_al.h"
#include "async_event.h"
#include "wifi_mgmr_ext.h"
#include "wifi6_chip.h"

#ifdef WIFI6_MFG_MEDIA_HEADER
#include WIFI6_MFG_MEDIA_HEADER
#endif

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "lwip/tcpip.h"
#include "sysinit.h"

/* Real startup entry points provided by the firmware and FHOST components. */
void _wifi_task_create(void);
int _fhost_init(void);
int _wifi_mgmr_task_start(void);

/* Chip-specific RF bring-up, provided by the linked platform_chip_xxxx.c. */
extern int platform_chip_rf_init(void);

#define DBG_TAG "WIFI_INIT"
#include "log.h"

#include "macsw.h"

/* Read the application configuration in the SDK build. */
int platform_get_he_mcs(void)
{
#ifdef CONFIG_WIFI_HE_MCS_MAX
#if CONFIG_WIFI_HE_MCS_MAX < 0 || CONFIG_WIFI_HE_MCS_MAX > 2
#error "Invalid CONFIG_WIFI_HE_MCS_MAX"
#endif
    return CONFIG_WIFI_HE_MCS_MAX;
#else
    return -1;
#endif
}

#ifndef CONFIG_WIFI_BW_MAX_2G4
#define CONFIG_WIFI_BW_MAX_2G4 (WIFI6_DEFAULT_BW40 ? 40 : 20)
#endif
#ifndef CONFIG_WIFI_BW_MAX_5G
#define CONFIG_WIFI_BW_MAX_5G (WIFI6_HAS_5G ? 40 : 20)
#endif
#if CONFIG_WIFI_BW_MAX_2G4 != 20 && (CONFIG_WIFI_BW_MAX_2G4 != 40 || !WIFI6_HAS_BW40)
#error "Invalid CONFIG_WIFI_BW_MAX_2G4"
#endif
#if CONFIG_WIFI_BW_MAX_5G != 20 && (!WIFI6_HAS_5G || (CONFIG_WIFI_BW_MAX_5G != 40 && CONFIG_WIFI_BW_MAX_5G != 80))
#error "Invalid CONFIG_WIFI_BW_MAX_5G"
#endif

int platform_get_wifi_bw_caps(void)
{
    const uint8_t he_2g4 = CONFIG_WIFI_BW_MAX_2G4 == 40 ? PHY_CHNL_BW_40 : PHY_CHNL_BW_20;
    const uint8_t he_5g = CONFIG_WIFI_BW_MAX_5G == 80 ? PHY_CHNL_BW_80 :
                          CONFIG_WIFI_BW_MAX_5G == 40 ? PHY_CHNL_BW_40 : PHY_CHNL_BW_20;
#if defined(CONFIG_WIFI_HT40_2G4)
    const bool ht40_2g4 = CONFIG_WIFI_HT40_2G4;
#else
    const bool ht40_2g4 = he_2g4 == PHY_CHNL_BW_40;
#endif
#if defined(CONFIG_WIFI_HT40_5G)
    const bool ht40_5g = CONFIG_WIFI_HT40_5G;
#else
    const bool ht40_5g = he_5g >= PHY_CHNL_BW_40;
#endif
#ifndef CONFIG_WIFI_VHT_BW_MAX_5G
#define CONFIG_WIFI_VHT_BW_MAX_5G CONFIG_WIFI_BW_MAX_5G
#endif
#if CONFIG_WIFI_VHT_BW_MAX_5G != 20 && (!WIFI6_HAS_5G || (CONFIG_WIFI_VHT_BW_MAX_5G != 40 && CONFIG_WIFI_VHT_BW_MAX_5G != 80))
#error "Invalid CONFIG_WIFI_VHT_BW_MAX_5G"
#endif
#if defined(CONFIG_WIFI_HT40_5G) && CONFIG_WIFI_HT40_5G == 0 && \
    (CONFIG_WIFI_VHT_BW_MAX_5G == 80 || CONFIG_WIFI_BW_MAX_5G == 80)
#error "5 GHz 80 MHz requires 5 GHz HT40"
#endif
    const uint8_t vht_5g = CONFIG_WIFI_VHT_BW_MAX_5G == 80 ? PHY_CHNL_BW_80 :
                           CONFIG_WIFI_VHT_BW_MAX_5G == 40 ? PHY_CHNL_BW_40 : PHY_CHNL_BW_20;

    return (ht40_2g4 << MACSW_WIFI_CAPS_HT_2G4_SHIFT) |
           (he_2g4 << MACSW_WIFI_CAPS_HE_2G4_SHIFT) |
           (ht40_5g << MACSW_WIFI_CAPS_HT_5G_SHIFT) |
           (vht_5g << MACSW_WIFI_CAPS_VHT_5G_SHIFT) |
           (he_5g << MACSW_WIFI_CAPS_HE_5G_SHIFT);
}

#include <bflb_efuse.h>
#include <bflb_sec_trng.h>
#include "mm.h"

#ifdef CONFIG_LPAPP
#include "bl_lp.h"
#endif

#ifdef CONFIG_MACSW_P2P
typedef char
    wifi_mgmr_p2p_event_header_size_check[(sizeof(wifi_mgmr_async_event_t) == sizeof(struct async_input_event)) ? 1 :
                                                                                                                  -1];
#endif

/**
 ****************************************************************************************
 * @brief Get MAC Address
 *
 * @param[out] mac Buffer of hold mac address.
 * @return 0 on success and OTHERS if error occurred.
 ****************************************************************************************
 */

int platform_get_mac(uint8_t *mac)
{
    if (0 == mfg_media_read_macaddr_with_lock(mac, 1)) {
        return 0;
    }
    return -1;
}

int platform_get_random(unsigned char *buf, size_t len)
{
    int ret;

    taskENTER_CRITICAL();
    ret = bflb_trng_readlen(buf, len);
    taskEXIT_CRITICAL();
    return ret;
}

/**
****************************************************************************************
* @brief Wrapper of platform malloc/free
****************************************************************************************
*/
void *rtos_malloc(uint32_t size)
{
    void *ptr;

    ptr = kmalloc(size, 0);
    if (NULL == ptr) {
        abort();
    }
    return ptr;
}

void *rtos_calloc(uint32_t nb_elt, uint32_t size)
{
    void *ptr;

    ptr = kmalloc(nb_elt * size, MM_FLAG_PROP_ZERO);
    if (NULL == ptr) {
        abort();
    }
    return ptr;
}

void rtos_free(void *ptr)
{
    kfree(ptr);
}

void *platform_malloc(uint32_t size)
{
    void *ret = kmalloc(size, 0);
    // TODO sleep and retry able
    if (ret == NULL) {
        abort();
    }
    return ret;
}

void platform_free(void *mem_ptr)
{
    kfree(mem_ptr);
}

/* async event handler */
static void async_event_handler(void *arg1, uint32_t arg2)
{
    /* XXX: Prevents blocking operations in the Timer context. */
    vTaskSuspendAll();
    async_event_loop();
    xTaskResumeAll();
}

static void async_event_loop_wake(void)
{
    BaseType_t xReturn;
    TickType_t wait = portMAX_DELAY;

    if (xTimerGetTimerDaemonTaskHandle() == xTaskGetCurrentTaskHandle()) {
        wait = 0;
    }

    xReturn = xTimerPendFunctionCall(async_event_handler, (void *)NULL, 0, wait);
    configASSERT(xReturn == pdPASS);
}

static bool wifi_firmware_ready;
static bool wifi_manager_ready;

bool wifi_mgmr_is_ready(void)
{
    return __atomic_load_n(&wifi_manager_ready, __ATOMIC_ACQUIRE);
}

static void wifi_startup_event_handler(async_input_event_t event, void *priv)
{
    (void)priv;

    if (event->code == CODE_WIFI_ON_INIT_DONE_SYS) {
        __atomic_store_n(&wifi_firmware_ready, true, __ATOMIC_RELEASE);
    }
    if (event->code == CODE_WIFI_ON_MGMR_DONE_SYS) {
        __atomic_store_n(&wifi_manager_ready, true, __ATOMIC_RELEASE);
    }
}

static void wifi_startup_events(const void *arg)
{
    (void)arg;
    /* The async event loop must be ready before the synchronous Wi-Fi
     * bring-up and the application main(). */
    async_event_init(async_event_loop_wake);
    if (async_register_event_filter(EV_WIFI, wifi_startup_event_handler, NULL) != 0) {
        abort();
    }
}
SYSINIT(wifi_events, SI_SUB_EVENTS, SI_ORDER_FIRST, wifi_startup_events, NULL);

static void wifi_startup_rf_init(const void *arg)
{
    (void)arg;
    /* Chip-specific RF bring-up lives in platform_chip_xxxx.c. */
    if (platform_chip_rf_init() != 0) {
        abort();
    }
}
/* WIRELESS/FIRST sorts by name: board_rf_prepare, rfparam, wifi_start. */
SYSINIT(board_rf_prepare, SI_SUB_WIRELESS, SI_ORDER_FIRST, wifi_startup_rf_init, NULL);

#ifndef WIFI6_WIFI_STARTUP_PRIORITY
#define WIFI6_WIFI_STARTUP_PRIORITY 10
#endif
#ifndef WIFI6_FHOST_INIT_DELAY_MS
#define WIFI6_FHOST_INIT_DELAY_MS 300
#endif
#ifndef WIFI6_APP_EVENTS_PRIORITY
#define WIFI6_APP_EVENTS_PRIORITY 1
#endif

/* FHOST uses the same startup scheme as WL80211: the SYSINIT continuation task
 * runs at configMAX_PRIORITIES - 1, above the Wi-Fi firmware task (27), so it
 * is temporarily lowered before _wifi_task_create() to let the firmware finish
 * macswl_init()/ke_init() before the host sends the first KE message. Unlike
 * WL80211, the FHOST control task and the manager task are asynchronous, so the
 * internal _SYS readiness events are still used to wait for those two stages. */
#if !defined(INCLUDE_vTaskPrioritySet) || (INCLUDE_vTaskPrioritySet != 1)
#error "FHOST SYSINIT bring-up requires INCLUDE_vTaskPrioritySet = 1 in FreeRTOSConfig.h"
#endif

static void wifi_startup_sysinit(const void *arg)
{
    (void)arg;

    /* Runs synchronously before the application main(); the async event loop is
     * already initialized (SI_SUB_EVENTS). */

    /* The continuation task runs at configMAX_PRIORITIES - 1, above the Wi-Fi
     * firmware task (27). Lower it so the firmware preempts the SYSINIT task
     * right after _wifi_task_create() and finishes macswl_init()/ke_init()
     * before the host starts fhost/manager communication. */
    vTaskPrioritySet(NULL, WIFI6_WIFI_STARTUP_PRIORITY);

    LOG_I("Starting wifi ...\r\n");
    _wifi_task_create();
    /* The SDK owns TCP/IP initialization; WIRELESS runs before SI_SUB_APP. */
    _tcpip_init(NULL, NULL);

    /* Give the firmware task time to finish its early MACSW init before fhost
     * opens the control channel. */
    vTaskDelay(pdMS_TO_TICKS(WIFI6_FHOST_INIT_DELAY_MS));

    if (_fhost_init() != 0) {
        abort();
    }

    while (!__atomic_load_n(&wifi_firmware_ready, __ATOMIC_ACQUIRE)) {
        vTaskDelay(1);
    }
    /* Manager initialization must stay outside the async event dispatcher. */
    if (_wifi_mgmr_task_start() != 0) {
        abort();
    }
    /* Wait for the manager so main() sees a fully initialized Wi-Fi stack. */
    while (!wifi_mgmr_is_ready()) {
        vTaskDelay(1);
    }

    /* Back to the priority used by sysinit_freertos.c for the continuation
     * task; the remaining WIRELESS/NET/APP records must not be preempted by
     * application tasks. */
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1);
}
SYSINIT(wifi_start, SI_SUB_WIRELESS, SI_ORDER_FIRST, wifi_startup_sysinit, NULL);

/* Application-facing compatibility events. This record runs after the APP
 * main() record (SI_SUB_APP/MIDDLE), so application filters and tasks created
 * by main() exist. The SYSINIT task is temporarily lowered to let application
 * tasks run while the events are queued, then restored for the remaining
 * records. The events stay isolated from the internal CODE_WIFI_ON_*_SYS
 * events. */
static void wifi_app_events(const void *arg)
{
    (void)arg;

    vTaskPrioritySet(NULL, WIFI6_APP_EVENTS_PRIORITY);
    if (async_post_event(EV_WIFI, CODE_WIFI_ON_INIT_DONE, 0) != 0 ||
        async_post_event(EV_WIFI, CODE_WIFI_ON_MGMR_DONE, 0) != 0) {
        abort();
    }
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1);
}
SYSINIT(wifi_app_events, SI_SUB_APP, SI_ORDER_LAST, wifi_app_events, NULL);

/**
****************************************************************************************
* @brief Post Event to upper layer
*
* @param[in] catalogue Type of event.
* @param[in] code Code of event.
****************************************************************************************
*/

void platform_post_event(int catalogue, int code1, int code2)
{
    async_event_init(async_event_loop_wake);
    async_post_event(EV_WIFI, code1, code2);
}

#ifdef CONFIG_MACSW_P2P
void platform_post_wifi_p2p_event(wifi_mgmr_p2p_event_t *event)
{
    async_event_init(async_event_loop_wake);
    if (async_post_general_event((async_input_event_t)event)) {
        async_post_event(EV_WIFI, event->event.code, event->event.value);
    }
}
#endif /* CONFIG_MACSW_P2P */

#ifdef CFG_LPM
uint8_t platform_get_chip_version(void)
{
    bflb_efuse_device_info_type device_info;

    bflb_efuse_get_device_info(&device_info);
    return device_info.version;
}
#endif
