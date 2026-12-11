#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include "macsw.h"

#include "FreeRTOS.h"
#include "task.h"

#include "wl_api.h"

#if MACSW_TWT && defined(CFG_WIFI_TWT_PDS15_ENABLE)
#include <bflb_rtc.h>

#define MACSW_PLATFORM_PDS_CNT_TO_US(cnt) ((uint64_t)(cnt) * 15625 / 512)
#endif

#ifdef CONFIG_LPAPP
#include "bl_lp.h"
static volatile iot2lp_para_t *piot2lp_para = (iot2lp_para_t *)IOT2LP_PARA_ADDR;

#if defined(BL616)
#include "bl616_hbn.h"
#elif defined(BL616CL)
#include "bl616cl_hbn.h"
#elif defined(BL618DG)
#include "bl618dg_hbn.h"
#endif

extern int32_t lpfw_calculate_beacon_delay(lp_fw_bcn_delay_t *p_bcn_delay, uint64_t beacon_timestamp_us,
                                           uint64_t rtc_timestamp_us, uint32_t mode);
extern int bl_lp_beacon_interval_update(uint16_t beacon_interval_tu);
extern int bl_lp_beacon_tim_update(uint8_t *tim, uint8_t mode);
extern int lpfw_recal_rc32k(lp_fw_rc32k_trim_t *p_rc32k_trim_param, uint64_t beacon_timestamp_now_us,
                            uint64_t rtc_timestamp_now_us, uint32_t mode, int clock_ready_check);

#define MACSW_MAC_TSF_TIMER_LO_ADDR 0x24B080A4
#define REG_PL_RD(addr)             (*(volatile uint32_t *)(addr))
#define MAC_TSF_TIMER_LOW           REG_PL_RD(MACSW_MAC_TSF_TIMER_LO_ADDR)
#endif

#define DBG_TAG              "MACSW"

_Static_assert(CONFIG_WIFI_VERBOSITY_DEFAULT >= WIFI_DIAG_FATAL &&
               CONFIG_WIFI_VERBOSITY_DEFAULT <= WIFI_DIAG_OFF,
               "Invalid Wi-Fi verbosity default");

static volatile uint8_t g_wifi_verbosity = CONFIG_WIFI_VERBOSITY_DEFAULT;

int wifi_verbosity_set(int level)
{
    if (level < WIFI_DIAG_FATAL || level > WIFI_DIAG_OFF) {
        return -1;
    }
    g_wifi_verbosity = (uint8_t)level;
    return 0;
}

int wifi_verbosity_get(void)
{
    return g_wifi_verbosity;
}

bool wifi_verbosity_enabled(uint8_t severity)
{
#if defined(CONFIG_MACSW_LOG_NO_PRINT) || defined(CONFIG_LOG_DISABLE)
    (void)severity;
    return false;
#else
    uint8_t threshold = g_wifi_verbosity;

    return severity <= WIFI_DIAG_TRACE && threshold != WIFI_DIAG_OFF &&
           severity <= threshold;
#endif
}

#if MACSW_TWT && defined(CFG_WIFI_TWT_PDS15_ENABLE)
int macsw_platform_get_time_us(uint64_t *time_us)
{
    if (!time_us) {
        return -1;
    }

    *time_us = MACSW_PLATFORM_PDS_CNT_TO_US(bflb_rtc_get_time(NULL));
    return 0;
}
#endif

/**
 * WiFi MACSW RTOS porting implemention
 */

/// Stack size of the WIFI task
#define WIFI_TASK_STACK_SIZE 1324

/// Handle of the WiFi task
static TaskHandle_t wifi_task_handle;

/* Main wifi stack entry point */
extern void wifi_main(void *param);

#if IS_ENABLED(CONFIG_COMPAT_V2)
void __attribute__((deprecated("handled by SYSINIT; will be removed in Bouffalo SDK v3"))) wifi_task_create(void)
{
    printf("[W] deprecated: %s() is handled by SYSINIT, will be removed in Bouffalo SDK v3\r\n", __func__);
}

#endif /* IS_ENABLED(CONFIG_COMPAT_V2) */
void _wifi_task_create(void)
{
    BaseType_t res;

    res = xTaskCreate(wifi_main, "wifi fw", WIFI_TASK_STACK_SIZE, NULL, 27, &wifi_task_handle);

    configASSERT(res == pdTRUE);
}

void wifi_task_suspend(void)
{
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

void wifi_task_wait_notification(uint32_t timeout_ms)
{
    if (timeout_ms == WIFI_TASK_WAIT_FOREVER) {
        wifi_task_suspend();
        return;
    }

    /* pdMS_TO_TICKS can overflow before division for long waits on RV32. */
    TickType_t ticks = (TickType_t)((uint64_t)timeout_ms * configTICK_RATE_HZ / 1000U);
    if (timeout_ms && !ticks) {
        ticks = 1;
    }
    ulTaskNotifyTake(pdTRUE, ticks);
}

void wifi_task_resume(bool isr)
{
    if (isr) {
        BaseType_t task_woken = pdFALSE;

        vTaskNotifyGiveFromISR(wifi_task_handle, &task_woken);
        portYIELD_FROM_ISR(task_woken);
    } else {
        xTaskNotifyGive(wifi_task_handle);
    }
}

uint32_t wifi_sys_now_ms(bool isr)
{
    if (isr) {
        return xTaskGetTickCountFromISR();
    } else {
        return xTaskGetTickCount();
    }
}

/**
 * WiFi syslog implementation
 */
#undef wifi_syslog
void wifi_syslog(int priority, const char *fmt, ...)
{
#if !defined(CONFIG_MACSW_LOG_NO_PRINT) && !defined(CONFIG_LOG_DISABLE)
    static const struct {
        const char *level;
        const char *color_start;
        const char *color_end;
    } log_config[] = {
        { "E", "\033[0;31m", "\033[0m" }, /* 0: Error - Red */
        { "W", "\033[0;33m", "\033[0m" }, /* 1: Warning - Yellow */
        { "I", "\033[0m", "\033[0m" },    /* 2: Info - Default */
        { "D", "\033[0m", "\033[0m" },    /* 3: Debug - Default */
        { "R", "", "" },                  /* 4: Raw - Default */
    };

    uint8_t severity;

    if (!fmt || priority < 0 || priority > 4) {
        return;
    }

    severity = priority == 4 ? WIFI_DIAG_INFO : (uint8_t)(priority + 1);
    if (priority == 4) {
        /* Only consume the existing D_ encodings, at most two prefix bytes. */
        for (unsigned int i = 0; i < 2; i++) {
            unsigned char prefix = (unsigned char)*fmt;

            if (prefix >= 0x9a && prefix <= 0x9e) {
                severity = (uint8_t)(prefix - 0x9a);
            } else if (prefix < 0x80 || prefix > 0x8c) {
                break;
            }
            fmt++;
        }
    }
    if (!wifi_verbosity_enabled(severity)) {
        return;
    }

    va_list args;
    va_start(args, fmt);

    if (priority == 4) {
        vprintf(fmt, args);
    } else {
        printf("%s[%s][" DBG_TAG "] ", log_config[priority].color_start,
               log_config[priority].level);
        vprintf(fmt, args);
        printf("%s", log_config[priority].color_end);
    }
    va_end(args);
#else
    (void)priority;
    (void)fmt;
#endif
}

#if WL_BB_TPC
void bl_tpc_update_power_table(int8_t *power_table)
{
    struct wl_cfg_t *wl_cfg;

#if defined(WL_API_RMEM_EN) && WL_API_RMEM_EN
    wl_cfg = wl_cfg_get((uint8_t *)WL_API_RMEM_ADDR);
#else
    wl_cfg = wl_cfg_get();
#endif

    memcpy(&wl_cfg->param.pwrtarget, power_table, sizeof(struct wl_param_pwrtarget_t));

    wl_wlan_power_table_update();
}

void bl_tpc_power_table_get(int8_t *power_table)
{
    struct wl_cfg_t *wl_cfg;

#if defined(WL_API_RMEM_EN) && WL_API_RMEM_EN
    wl_cfg = wl_cfg_get((uint8_t *)WL_API_RMEM_ADDR);
#else
    wl_cfg = wl_cfg_get();
#endif

    memcpy(power_table, &wl_cfg->param.pwrtarget, sizeof(struct wl_param_pwrtarget_t));
}
#else

void bl_tpc_update_power_table(int8_t *power_table)
{
    return;
}

void bl_tpc_power_table_get(int8_t *power_table)
{
    return;
}
#endif

#ifdef CONFIG_LPAPP
int8_t hal_macsw_lp_rssi_restore(void)
{
    return piot2lp_para->wifi_parameter->bcn_target_level;
}

int hal_macsw_lp_get_resume_wifi(void)
{
    return bl_lp_get_resume_wifi();
}

void hal_macsw_lp_set_resume_wifi(void)
{
    bl_lp_set_resume_wifi();
}

void hal_macsw_lp_clear_resume_wifi(void)
{
    bl_lp_clear_resume_wifi();
}

int hal_macsw_lp_is_wake_by_traffic(void)
{
    return bl_lp_get_wake_reason() & LPFW_WAKEUP_WIFI;
}

int hal_macsw_lp_is_wake_by_ap_existence_check(void)
{
    return bl_lp_get_wake_reason() & (LPFW_WAKEUP_AP_LOSS | LPFW_WAKEUP_WIFI_SCHED_ABORT);
}

int hal_macsw_lp_is_wake_by_ap_disconnected(void)
{
    return bl_lp_get_wake_reason() & LPFW_WAKEUP_LOSS_CFG_OVER;
}
/**
****************************************************************************************
* @brief hook for receive beacon
****************************************************************************************
*/
static uint8_t _get_leg_rate(uint8_t rate)
{
    // Retrieve the rate values from the RX vector
    // printf("rate:%d\r\n",rate);
    uint8_t leg_rate = 0;

    switch (rate) {
        case 0: //LM_1M:
            leg_rate = 2;
            break;
        case 1: //LM_2M:
            leg_rate = 4;
            break;
        case 2: //LM_5_5M:
            leg_rate = 11;
            break;
        case 3: //LM_11M:
            leg_rate = 22;
            break;
        case 11: //LM_6MBPS:
            leg_rate = 12;
            break;
        case 15: //LM_9MBPS:
            leg_rate = 18;
            break;
        case 10: //LM_12MBPS:
            leg_rate = 24;
            break;
        case 14: //LM_18MBPS:
            leg_rate = 36;
            break;
        case 9: //LM_24MBPS:
            leg_rate = 48;
            break;
        case 13: //LM_36MBPS:
            leg_rate = 72;
            break;
        case 8: //LM_48MBPS:
            leg_rate = 96;
            break;
        case 12: //LM_54MBPS:
            leg_rate = 108;
            break;
        default:
            leg_rate = 2;
            break;
    }
    return leg_rate;
}

void platform_hook_beacon(uint32_t rhd, uint32_t tim, bcn_param_t *param)
{
    uint64_t rtc_cnt, rtc_stamp_us;
    uint64_t beacon_stamp_us;
    int32_t beacon_delay_us;

    (void) beacon_stamp_us;
    (void) beacon_delay_us;

    // struct rx_pbd *pbd = HW2CPU(((struct rx_hd *)rhd)->first_pbd_ptr);
    // struct bcn_frame *bcn = HW2CPU(pbd->datastartptr);
    struct bcn_frame *bcn = (void *)rhd;

    /* FIXME: The method of disabling global interrupts is not appropriate */
    /* disable int */
    int irq_rest;
    asm volatile("csrrci %0, mstatus, %1" : "=r"(irq_rest) : "i"(1UL << 3));
    /* get rtc cnt */
    HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_cnt, (uint32_t *)&rtc_cnt + 1);
    /* get mac time low */
    uint32_t mac_time_now = MAC_TSF_TIMER_LOW;
    /* restore int */
    asm volatile("csrw mstatus, %0" : /* no output */ : "r"(irq_rest));

    /* update bcn rate */
    uint8_t bcn_rate = _get_leg_rate(param->beacon_rate);
    if (iot2lp_para->wifi_parameter) {
        iot2lp_para->wifi_parameter->beacon_leg_rate = bcn_rate;
    } else {
        assert(0);
    }

    /* get rtc timestamp */
    rtc_stamp_us = BL_PDS_CNT_TO_US(rtc_cnt);

    /* get beacon timestamp */
    beacon_stamp_us = bcn->tsf;

    uint32_t rx_delay_us = (param->beacon_len - 32) * 8 * 2 / bcn_rate; /* delay of (rx_start -> rx_end) */
    uint32_t proce_delay_us = (mac_time_now - param->mac_local_tsf_l);  /* delay of (rx_end -> now) */

    /* Compensate for the delay error */
    rtc_stamp_us = rtc_stamp_us - proce_delay_us - rx_delay_us;

    /************** TODO:  rc32k debug info ******************/
#if 0
    // printf("app rc32k recal %d:\r\n", ret);
    printf("bcn len %ld, ", (uint32_t)param->beacon_len);
    printf("bcn rate %ld, ", (uint32_t)bcn_rate);

    printf("bcn tsf %ld, ", (uint32_t)beacon_stamp_us);
    printf("rtc tsf %ld, ", (uint32_t)rtc_stamp_us);
    printf("rx delay %ld, ", rx_delay_us);
    printf("proce delay %ld\r\n", proce_delay_us);
    if (iot2lp_para->last_rc32trim_stamp_valid) {
        printf("rc32k code %ld, ", iot2lp_para->rc32k_fr_ext);
        printf("rc32k ppm %ld, ", iot2lp_para->rtc32k_error_ppm);
        printf("bcn diff %lld, ", beacon_stamp_us - iot2lp_para->last_rc32trim_stamp_beacon_us);
        printf("rtc diff %lld\r\n", rtc_stamp_us - iot2lp_para->last_rc32trim_stamp_rtc_us);
    }
#endif

    /* rc32k recal */
    lpfw_recal_rc32k(iot2lp_para->rc32k_trim_parameter, beacon_stamp_us, rtc_stamp_us, BEACON_STAMP_APP, 1);

    /* calculate_beacon_delay, and update rtc timestamp */
    beacon_delay_us =
        lpfw_calculate_beacon_delay(iot2lp_para->bcn_delay_info, beacon_stamp_us, rtc_stamp_us, BEACON_STAMP_APP);

    /* update beacon interval */
    bl_lp_beacon_interval_update(bcn->bcnint);
    /* update beacon tim */
    bl_lp_beacon_tim_update((uint8_t *)tim, BEACON_STAMP_APP);

    /************** TODO:  beacon loss debug info ******************/
#if 0
    volatile iot2lp_para_t *iot2lp_para = (iot2lp_para_t *)IOT2LP_PARA_ADDR;
    static uint64_t beacon_stamp_last = 0;

    if(beacon_stamp_last == 0){
        printf("APP Frist beacon timestamp %lld\r\n", beacon_stamp_us);
        beacon_stamp_last = beacon_stamp_us;
        return;
    }

    /* interval */
    uint32_t interval = (beacon_stamp_us - beacon_stamp_last + 51200) / 102400;

    /* The number that should be received */
    iot2lp_para->app_recv_cnt += interval;

    /* loss cnt */
    iot2lp_para->app_loss_cnt += interval - 1;

    printf("APP beacon timestamp %lld, ", beacon_stamp_us);
    printf("want receive %ld, loss %ld, ", iot2lp_para->app_recv_cnt, iot2lp_para->app_loss_cnt);
    if (iot2lp_para->app_recv_cnt) {
        printf("loss rate %ld.%ld%%, ", iot2lp_para->app_loss_cnt * 100 / iot2lp_para->app_recv_cnt, (iot2lp_para->app_loss_cnt * 10000 / iot2lp_para->app_recv_cnt) % 100);
    }
    // printf("RSSI %d \r\n", ((struct rx_hd *)rhd)->rx_vec_1.rssi1);
    printf("\r\n");

    beacon_stamp_last = beacon_stamp_us;
#endif

    return;
}

void platform_hook_prevent_sleep(uint32_t event, uint8_t prevent)
{
    if (prevent) {
        bl_pm_event_bit_set(event);
    } else {
        bl_pm_event_bit_clear(event);
    }
}

/* macsw hook when beacon received */
int macsw_hook_beacon(const char *f, uintptr_t bcn, uint32_t tim, bcn_param_t *beacon_param) {
  (void)f;
  platform_hook_beacon((uintptr_t)bcn, tim, beacon_param);
  return 0;
}

/* macsw hook when disconnected */
int macsw_hook_evt_disconnected(const char *f) {
  (void)f;
  platform_hook_prevent_sleep(PSM_EVENT_DISCONNECT, 1);
  return 0;
}
#else
int8_t hal_macsw_lp_rssi_restore(void)
{
    return -100;
}

int hal_macsw_lp_get_resume_wifi(void)
{
    return 0;
}

void hal_macsw_lp_clear_resume_wifi(void)
{
}

void hal_macsw_lp_set_resume_wifi(void)
{
}

int hal_macsw_lp_is_wake_by_traffic(void)
{
    return 0;
}

int hal_macsw_lp_is_wake_by_ap_existence_check(void)
{
    return 0;
}

int hal_macsw_lp_is_wake_by_ap_disconnected(void)
{
    return 0;
}
#endif
