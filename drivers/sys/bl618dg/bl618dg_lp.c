#include "bl_lp_internal.h"
#if defined(BL618DG) && !defined(CPU_MODEL_A0)
#include "bflb_irq.h"
#endif
#include "bflb_l1c.h"
#include "hardware/glb_reg.h"
#if defined(CONFIG_BLUETOOTH) && !defined(CONFIG_BT_CONTROLLER_DISABLE)
#include "btblecontroller_port.h"
#endif

static ATTR_NOCACHE_RAM_SECTION struct bl_lp_info_s lp_info_struct = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_wifi_para_t wifi_param = { 0 };
ATTR_NOCACHE_RAM_SECTION lp_fw_wakeup_source_t wakeup_source = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_wakeup_reason_t wakeup_reason = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_mtimer_t mtimer_info = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_rc32k_trim_t rc32k_trim = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_bcn_delay_t beacon_delay_info = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_bcn_loss_t beacon_loss_info = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_jtag_t lp_fw_jtag_parameter = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_uart_t lp_fw_uart_cfg = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_clock_t lp_fw_clock_cfg = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_ble_para_t lp_fw_ble_parameter = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_spdt_para_t lp_fw_spdt_parameter = { 0 };
static ATTR_NOCACHE_RAM_SECTION lp_fw_wake_plan_t wake_plan = { 0 };

#if (BL_LP_TIME_DEBUG)
static ATTR_NOCACHE_RAM_SECTION lp_fw_time_debug_t time_debug_buff[TIME_DEBUG_NUM_MAX] = { 0 };
#endif

static uint64_t g_rtc_timestamp_before_sleep_us = 0;    /* rtc 1 */
static uint64_t g_rtc_timestamp_after_sleep_us = 0;     /* rtc 2 */
static uint64_t g_mtimer_timestamp_before_sleep_us = 0; /* mtime 1 */
static uint64_t g_mtimer_timestamp_after_sleep_us = 0;  /* mtime 2 */
static uint64_t g_virtual_timestamp_base_us = 0;        /* virtual time base */

ATTR_TCM_CONST_SECTION iot2lp_para_t *const iot2lp_para = (iot2lp_para_t *)IOT2LP_PARA_ADDR;

bl_lp_fw_cfg_t lpfw_cfg = {
    .tim_wakeup_en = 1,
    .rtc_timeout_us = (60 * 1000 * 1000),
    .dtim_origin = 10,
    .dtim_num = 0,
};

void bl_lp_sched_publish(uint32_t id,uint32_t lead_us, uint32_t window_us, uint64_t target_at)
{
    lp_fw_rtc_sched_t *sched = NULL;

    if (id == 1) {
        sched = &iot2lp_para->wake_sched.wifi_sched;
    } else if (id == 2) {
        sched = &iot2lp_para->wake_sched.ble_sched;
    } else {
        sched = &iot2lp_para->wake_sched.wifi_sched;
    }

    sched->flags = 0U;
    sched->target_rtc_us = target_at;
    sched->wake_lead_us = lead_us;
    sched->window_max_us = window_us;
    sched->flags = LPFW_RTC_SCHED_VALID;
}

uint8_t lp_fw_wake_plan_capability_get(const uint8_t wifi_channel, const uint8_t dfe_mode)
{
    if (dfe_mode == 0 && wifi_channel >= 32) {
        return 1;
    }

    return 0U;
}

/* Build one sleep-time decision from the two retained wireless schedules. */
ATTR_TCM_CONST_SECTION int lp_fw_wake_plan_build(const lp_fw_wake_sched_t *sched, uint8_t capability_flags,
                                                 lp_fw_wake_plan_t *plan)
{
    const lp_fw_rtc_sched_t *wifi_sched = &sched->wifi_sched;
    const lp_fw_rtc_sched_t *ble_sched = &sched->ble_sched;
    uint64_t wake_rtc_us = 0U;
    lpfw_event_mask_t event_mask = LPFW_EVENT_NONE;
    uint64_t wifi_target = 0U;
    uint64_t wifi_open = 0U;
    uint64_t wifi_end = 0U;

    uint64_t ble_target = 0U;
    uint64_t ble_open = 0U;
    uint64_t ble_end = 0U;

    int wifi_valid = 0;
    int ble_valid = 0;

    plan->wake_rtc_us = 0U;
    plan->event_mask = LPFW_EVENT_NONE;

    if ((wifi_sched->flags & LPFW_RTC_SCHED_VALID) != 0U) {
        wifi_target = wifi_sched->target_rtc_us;
        wifi_open = wifi_target - wifi_sched->wake_lead_us;
        wifi_end = wifi_target + wifi_sched->window_max_us;
        wifi_valid = 1;
    }

    if ((ble_sched->flags & LPFW_RTC_SCHED_VALID) != 0U) {
        ble_target = ble_sched->target_rtc_us;
        ble_open = ble_target - ble_sched->wake_lead_us;
        ble_end = ble_target + ble_sched->window_max_us;
        ble_valid = 1;
    }

    if (!wifi_valid && !ble_valid) {
        return -1;
    }

    if (wifi_valid && ble_valid && capability_flags != 0U) {
        uint64_t ble_init_deadline = ble_target - BL_LP_BLE_PDS_EARLY_US;
        uint64_t extra = (uint64_t)ble_sched->wake_lead_us + LP_FW_DISPATCH_INIT_SWITCH_GUARD_US;
        int init_overlap = wifi_open < ble_init_deadline && ble_open < wifi_open;
        int active_overlap = wifi_open < ble_end && ble_target < wifi_end;
        int execution_overlap = wifi_open < ble_end && ble_target <= wifi_end + 2000U;

        if ((init_overlap || active_overlap) && execution_overlap && wifi_open > extra) {
            uint64_t wifi_after_ble = wifi_open - extra;
            uint64_t joint_wake = ble_open < wifi_after_ble ? ble_open : wifi_after_ble;
            uint64_t joint_target = wifi_target < ble_target ? wifi_target : ble_target;

            if (joint_wake != 0U && joint_wake <= joint_target) {
                event_mask = LPFW_EVENT_WIFI_RX | LPFW_EVENT_BLE_ADV;
                wake_rtc_us = joint_wake;
            }
        }
    }

    if (event_mask == LPFW_EVENT_NONE) {
        if (wifi_valid && (!ble_valid || wifi_target <= ble_target)) {
            event_mask = LPFW_EVENT_WIFI_RX;
            wake_rtc_us = wifi_open;
        } else {
            event_mask = LPFW_EVENT_BLE_ADV;
            wake_rtc_us = ble_open;
        }
    }

    /* The APP return deadline applies even when Wi-Fi has the earlier event target. */
    if (ble_valid && (ble_sched->flags & LPFW_RTC_SCHED_APP_RETURN) && ble_open < wake_rtc_us) {
        wake_rtc_us = ble_open;
    }

    plan->wake_rtc_us = wake_rtc_us - sched->mcu_init_lead_us;
    plan->event_mask = event_mask;

    return 0;
}

static uintptr_t bl618dg_lpfw_ram_addr(void)
{
#if defined(BL618DG) && !defined(CPU_MODEL_A0)
    return ((uintptr_t)__lpfw_share_start__ & 0x0FFFFFFF) | 0xA0000000;
#else
    return ((uintptr_t)__lpfw_share_start__ & 0x0FFFFFFF) | 0x60000000;
#endif
}

#if defined(BL618DG) && !defined(CPU_MODEL_A0)
static void ATTR_TCM_SECTION bl_lp_all_irq_disable(void)
{
    for (int i = 0; i < IRQn_LAST; i++) {
        bflb_irq_disable(i);
    }
}

#endif

#define CHECK_IOT2LP_POINTER(field)                       \
    if (para->field == NULL) {                            \
        BL_LP_LOG("iot2lp_para->" #field " is NULL\r\n"); \
        return -1;                                        \
    }

static int bl_lp_check_iot2lp_para_pointers(iot2lp_para_t *para)
{
    if (para == NULL) {
        BL_LP_LOG("iot2lp_para is NULL\r\n");
        return -1;
    }

    /* Check critical pointer variables in iot2lp_para */
    CHECK_IOT2LP_POINTER(wifi_parameter);
    CHECK_IOT2LP_POINTER(bcn_delay_info);
    CHECK_IOT2LP_POINTER(bcn_loss_info);
    CHECK_IOT2LP_POINTER(rc32k_trim_parameter);
    CHECK_IOT2LP_POINTER(mtimer_parameter);
    CHECK_IOT2LP_POINTER(lp_info);
    CHECK_IOT2LP_POINTER(flash_parameter);
    CHECK_IOT2LP_POINTER(sec_cfg);
    CHECK_IOT2LP_POINTER(tzc_cfg);
    CHECK_IOT2LP_POINTER(jtag_parameter);
    CHECK_IOT2LP_POINTER(uart_config);
    CHECK_IOT2LP_POINTER(clock_config);
    CHECK_IOT2LP_POINTER(wakeup_source_parameter);
    CHECK_IOT2LP_POINTER(wakeup_reason_info);
    CHECK_IOT2LP_POINTER(wake_plan);

#if (BL_LP_TIME_DEBUG)
    CHECK_IOT2LP_POINTER(time_debug);
#endif
    return 0;
}

void bl_lp_wifi_param_update(bl_lp_fw_cfg_t *bl_lp_fw_cfg)
{
    iot2lp_para->wifi_parameter->wifi_rx_buff = (uint8_t *)((uintptr_t)bl_lp_fw_cfg->wifi_rx_buff & 0x2FFFFFFF);

    if (bl_lp_fw_cfg->tim_wakeup_en) {
        iot2lp_para->wifi_parameter->buf_addr = bl_lp_fw_cfg->buf_addr;
        iot2lp_para->wifi_parameter->pack_env = bl_lp_fw_cfg->pack_env;
        iot2lp_para->wifi_parameter->tim_wakeup_en = 1;
        memcpy(iot2lp_para->wifi_parameter->bssid, bl_lp_fw_cfg->bssid, 6);
        memcpy(iot2lp_para->wifi_parameter->local_mac, bl_lp_fw_cfg->mac, 6);
        iot2lp_para->wifi_parameter->ap_channel = bl_lp_fw_cfg->channel;
        iot2lp_para->wifi_parameter->aid = bl_lp_fw_cfg->aid;
        iot2lp_para->wifi_parameter->bcn_target_level = bl_lp_fw_cfg->rssi;

        /* lpfw rx timeout */
        iot2lp_para->mtimer_parameter->mtimer_timeout_en = 1;
        iot2lp_para->mtimer_parameter->mtimer_timeout_mini_us = bl_lp_fw_cfg->mtimer_timeout_mini_us;
        iot2lp_para->mtimer_parameter->mtimer_timeout_max_us = bl_lp_fw_cfg->mtimer_timeout_max_us;

        /* take rc32k error rate as default */
        if (!BL_GET_REG_BITS_VAL(BL_RD_REG(HBN_BASE, HBN_GLB), HBN_F32K_SEL)) {
            /* rc32k 1500-ppm */
            iot2lp_para->rtc32k_jitter_error_ppm = 600;
        } else {
            /* xtal 500-ppm */
            iot2lp_para->rtc32k_jitter_error_ppm = 400;
        }

        /* tim interval */
        if (bl_lp_fw_cfg->dtim_num != 0) {
            iot2lp_para->wifi_parameter->dtim_num = bl_lp_fw_cfg->dtim_num;
        } else {
            iot2lp_para->wifi_parameter->dtim_num = 10;
        }
        iot2lp_para->wifi_parameter->bcmc_dtim_mode = bl_lp_fw_cfg->bcmc_dtim_mode;

    } else {
        iot2lp_para->wifi_parameter->tim_wakeup_en = 0;
    }
}

#if defined(CONFIG_LPFW_CUSTOM_RX)
int bl_lp_custom_rx_config_set(lp_fw_custom_rx_cfg_t *cfg)
{
    if (cfg != NULL && !lp_fw_custom_rx_cfg_is_valid(cfg)) {
        return -1;
    }

    iot2lp_para->custom_rx_parameter = cfg;

    return 0;
}

lp_fw_custom_rx_cfg_t *bl_lp_custom_rx_config_get(void)
{
    return iot2lp_para->custom_rx_parameter;
}
#endif

#if 0
static void bl_lp_print_wifi_param(void)
{
    if (iot2lp_para && iot2lp_para->wifi_parameter) {
        lp_fw_wifi_para_t *b_wifi_param = iot2lp_para->wifi_parameter;

        BL_LP_LOG("=== WiFi Param Content Before PDS ===\r\n");
        BL_LP_LOG("wifi_param: %x\r\n", b_wifi_param);

        BL_LP_LOG("ap_channel: %u\r\n", b_wifi_param->ap_channel);
        BL_LP_LOG("tim_wakeup_en: %u\r\n", b_wifi_param->tim_wakeup_en);
        BL_LP_LOG("aid: %u\r\n", b_wifi_param->aid);
        BL_LP_LOG("bssid: %02X:%02X:%02X:%02X:%02X:%02X\r\n", b_wifi_param->bssid[0], b_wifi_param->bssid[1],
                  b_wifi_param->bssid[2], b_wifi_param->bssid[3], b_wifi_param->bssid[4], b_wifi_param->bssid[5]);
        BL_LP_LOG("local_mac: %02X:%02X:%02X:%02X:%02X:%02X\r\n", b_wifi_param->local_mac[0],
                  b_wifi_param->local_mac[1], b_wifi_param->local_mac[2], b_wifi_param->local_mac[3],
                  b_wifi_param->local_mac[4], b_wifi_param->local_mac[5]);
        BL_LP_LOG("bcmc_dtim_mode: %u\r\n", b_wifi_param->bcmc_dtim_mode);
        BL_LP_LOG("last_beacon_dtim_count: %u\r\n", b_wifi_param->last_beacon_dtim_count);
        BL_LP_LOG("beacon_dtim_period: %u\r\n", b_wifi_param->beacon_dtim_period);
        BL_LP_LOG("bcn_target_level: %d\r\n", b_wifi_param->bcn_target_level);
        BL_LP_LOG("dtim_num: %u\r\n", b_wifi_param->dtim_num);
        BL_LP_LOG("beacon_leg_rate: %u\r\n", b_wifi_param->beacon_leg_rate);
        BL_LP_LOG("beacon_interval_tu: %u\r\n", b_wifi_param->beacon_interval_tu);
        BL_LP_LOG("wifi_rx_buff: 0x%08X\r\n", (unsigned int)b_wifi_param->wifi_rx_buff);
        BL_LP_LOG("buf_addr: 0x%08X\r\n", b_wifi_param->buf_addr);
        BL_LP_LOG("pack_env: 0x%08X\r\n", b_wifi_param->pack_env);
        BL_LP_LOG("==========================================\r\n");
    } else {
        BL_LP_LOG("WiFi param is NULL before PDS\r\n");
    }
}
#endif

void lp_fw_save_cpu_para(uint32_t save_addr)
{
    __asm__ __volatile__("sw      x0, 0(a0)\n\t"
                         "sw      x1, 4(a0)\n\t"
                         "sw      x2, 8(a0)\n\t"
                         "sw      x3, 12(a0)\n\t"
                         "sw      x4, 16(a0)\n\t"
                         "sw      x5, 20(a0)\n\t"
                         "sw      x6, 24(a0)\n\t"
                         "sw      x7, 28(a0)\n\t"
                         "sw      x8, 32(a0)\n\t"
                         "sw      x9, 36(a0)\n\t"
                         "sw      x10, 40(a0)\n\t"
                         "sw      x11, 44(a0)\n\t"
                         "sw      x12, 48(a0)\n\t"
                         "sw      x13, 52(a0)\n\t"
                         "sw      x14, 56(a0)\n\t"
                         "sw      x15, 60(a0)\n\t"
                         "sw      x16, 64(a0)\n\t"
                         "sw      x17, 68(a0)\n\t"
                         "sw      x18, 72(a0)\n\t"
                         "sw      x19, 76(a0)\n\t"
                         "sw      x20, 80(a0)\n\t"
                         "sw      x21, 84(a0)\n\t"
                         "sw      x22, 88(a0)\n\t"
                         "sw      x23, 92(a0)\n\t"
                         "sw      x24, 96(a0)\n\t"
                         "sw      x25, 100(a0)\n\t"
                         "sw      x26, 104(a0)\n\t"
                         "sw      x27, 108(a0)\n\t"
                         "sw      x28, 112(a0)\n\t"
                         "sw      x29, 116(a0)\n\t"
                         "sw      x30, 120(a0)\n\t"
                         "sw      x31, 124(a0)\n\t");
}

void ATTR_TCM_SECTION __attribute__((aligned(16))) lp_fw_restore_cpu_para(uint32_t save_addr)
{
    __asm__ __volatile__("lw      x0, 0(a0)\n\t"
                         "lw      x1, 4(a0)\n\t"
                         "lw      x2, 8(a0)\n\t"
                         "lw      x3, 12(a0)\n\t"
                         "lw      x4, 16(a0)\n\t"
                         "lw      x5, 20(a0)\n\t"
                         "lw      x6, 24(a0)\n\t"
                         "lw      x7, 28(a0)\n\t"
                         "lw      x8, 32(a0)\n\t"
                         "lw      x9, 36(a0)\n\t"
                         "lw      x10, 40(a0)\n\t"
                         "lw      x11, 44(a0)\n\t"
                         "lw      x12, 48(a0)\n\t"
                         "lw      x13, 52(a0)\n\t"
                         "lw      x14, 56(a0)\n\t"
                         "lw      x15, 60(a0)\n\t"
                         "lw      x16, 64(a0)\n\t"
                         "lw      x17, 68(a0)\n\t"
                         "lw      x18, 72(a0)\n\t"
                         "lw      x19, 76(a0)\n\t"
                         "lw      x20, 80(a0)\n\t"
                         "lw      x21, 84(a0)\n\t"
                         "lw      x22, 88(a0)\n\t"
                         "lw      x23, 92(a0)\n\t"
                         "lw      x24, 96(a0)\n\t"
                         "lw      x25, 100(a0)\n\t"
                         "lw      x26, 104(a0)\n\t"
                         "lw      x27, 108(a0)\n\t"
                         "lw      x28, 112(a0)\n\t"
                         "lw      x29, 116(a0)\n\t"
                         "lw      x30, 120(a0)\n\t"
                         "lw      x31, 124(a0)\n\t"
#if defined(CONFIG_FREERTOS)
                         "la      a0, freertos_risc_v_trap_handler\n\t"
#else
                         "la      a0, default_trap_handler\n\t"
#endif
                         "ori     a0, a0, 3\n\t"
                         "csrw    mtvec, a0\n\t");
}

static void rtc_wakeup_init(uint64_t rtc_wakeup_cmp_cnt, uint64_t sleep_us)
{
    uint32_t tmpVal;
    uint64_t rtc_cnt;

    if (sleep_us == 0) {
        return;
    }

    if (rtc_wakeup_cmp_cnt == 0) {
        /* Tigger RTC val latch  */
        tmpVal = BL_RD_REG(HBN_BASE, HBN_RTC_TIME_H);
        tmpVal = BL_SET_REG_BIT(tmpVal, HBN_RTC_TIME_LATCH);
        BL_WR_REG(HBN_BASE, HBN_RTC_TIME_H, tmpVal);
        tmpVal = BL_CLR_REG_BIT(tmpVal, HBN_RTC_TIME_LATCH);
        BL_WR_REG(HBN_BASE, HBN_RTC_TIME_H, tmpVal);

        /* Read RTC cnt */
        rtc_cnt = (BL_RD_REG(HBN_BASE, HBN_RTC_TIME_H));
        rtc_cnt <<= 32;
        rtc_cnt |= BL_RD_REG(HBN_BASE, HBN_RTC_TIME_L);

        /* calculate RTC Comp cnt */
        rtc_cnt += BL_US_TO_PDS_CNT(sleep_us);
    } else {
        rtc_cnt = rtc_wakeup_cmp_cnt;
    }

    // iot2lp_para = (iot2lp_para_t *)IOT2LP_PARA_ADDR;
    wakeup_source.rtc_wakeup_cnt = rtc_cnt;
    wakeup_source.rtc_wakeup_en = 1;

    HBN_Set_RTC_Timer(HBN_RTC_INT_DELAY_0T, (uint32_t)rtc_cnt, (uint32_t)(rtc_cnt >> 32), HBN_RTC_COMP_BIT0_39);
}

/* active_app */
void bl_lp_time_info_update_app(struct bl_lp_info_s *lp_info)
{
    uint64_t now_rtc_cnt, diff_rtc_cnt;
    HBN_Get_RTC_Timer_Val((uint32_t *)&now_rtc_cnt, (uint32_t *)&now_rtc_cnt + 1);
    diff_rtc_cnt = now_rtc_cnt - lp_info->time_record_start_rtc_cnt;

    lp_info->time_record_start_rtc_cnt = now_rtc_cnt;
    lp_info->time_total_rtc_cnt += diff_rtc_cnt;

    lp_info->time_active_app_rtc_cnt += diff_rtc_cnt;
}

/* sleep_pds */
void bl_lp_time_info_update_pds(struct bl_lp_info_s *lp_info)
{
    uint64_t now_rtc_cnt, diff_rtc_cnt;
    HBN_Get_RTC_Timer_Val((uint32_t *)&now_rtc_cnt, (uint32_t *)&now_rtc_cnt + 1);
    diff_rtc_cnt = now_rtc_cnt - lp_info->time_record_start_rtc_cnt;

    lp_info->time_record_start_rtc_cnt = now_rtc_cnt;
    lp_info->time_total_rtc_cnt += diff_rtc_cnt;

    lp_info->time_sleep_pds_rtc_cnt += diff_rtc_cnt;
}

/* active_lpfw */
void bl_lp_time_info_update_lpfw(struct bl_lp_info_s *lp_info)
{
    uint64_t now_rtc_cnt, diff_rtc_cnt;
    HBN_Get_RTC_Timer_Val((uint32_t *)&now_rtc_cnt, (uint32_t *)&now_rtc_cnt + 1);
    diff_rtc_cnt = now_rtc_cnt - lp_info->time_record_start_rtc_cnt;

    lp_info->time_record_start_rtc_cnt = now_rtc_cnt;
    lp_info->time_total_rtc_cnt += diff_rtc_cnt;

    lp_info->time_active_lpfw_rtc_cnt += diff_rtc_cnt;
}

void bl_lp_info_get(bl_lp_info_t *lp_info)
{
    struct bl_lp_info_s *lp_info_s = NULL;

    lp_info_s = iot2lp_para->lp_info;

    /* lpfw wakeup cnt */
    lp_info->lpfw_wakeup_cnt = iot2lp_para->lpfw_wakeup_cnt;

    /* bcn loss info */
    lp_info->lpfw_recv_cnt = lp_info_s->bcn_lpfw_recv_cnt;
    lp_info->lpfw_loss_cnt = lp_info_s->bcn_lpfw_loss_cnt;
    lp_info->ble_lpfw_adv_success_cnt = lp_info_s->ble_lpfw_adv_success_cnt;
    lp_info->ble_lpfw_adv_loss_cnt = lp_info_s->ble_lpfw_adv_loss_cnt;

    /* update active_app time */
    bl_lp_time_info_update_app(lp_info_s);

    /* time info */
    lp_info->time_total_us = BL_PDS_CNT_TO_US(lp_info_s->time_total_rtc_cnt);
    lp_info->sleep_pds_us = BL_PDS_CNT_TO_US(lp_info_s->time_sleep_pds_rtc_cnt);
    lp_info->active_lpfw_us = BL_PDS_CNT_TO_US(lp_info_s->time_active_lpfw_rtc_cnt);
    lp_info->active_app_us = BL_PDS_CNT_TO_US(lp_info_s->time_active_app_rtc_cnt);
}

void bl_lp_info_clear(struct bl_lp_info_s *lp_info)
{
    /* bcn */
    lp_info->bcn_lpfw_recv_cnt = 0;
    lp_info->bcn_lpfw_loss_cnt = 0;
    lp_info->ble_lpfw_adv_success_cnt = 0;
    lp_info->ble_lpfw_adv_loss_cnt = 0;

    /* time */
    uint64_t rtc_cnt_now;
    HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_cnt_now, (uint32_t *)&rtc_cnt_now + 1);
    lp_info->time_total_rtc_cnt = 0;
    lp_info->time_sleep_pds_rtc_cnt = 0;
    lp_info->time_active_lpfw_rtc_cnt = 0;
    lp_info->time_active_app_rtc_cnt = 0;
    lp_info->time_record_start_rtc_cnt = rtc_cnt_now;
}

int lp_fw_rf_path_validate(const lp_fw_spdt_para_t *spdt)
{
    if (spdt == NULL || spdt->spdt_enabled > 1U) {
        return -1;
    }
    if (!spdt->spdt_enabled) {
        return 0;
    }
    if (spdt->spdt_gpio_count == 0U || spdt->spdt_gpio_count > 2U) {
        return -1;
    }
    for (unsigned int i = 0; i < 2U; ++i) {
        if (i < spdt->spdt_gpio_count) {
            if (spdt->spdt_gpio[i] >= BL_LP_WAKEUP_IO_MAX_NUM || (i && spdt->spdt_gpio[i] == spdt->spdt_gpio[0])) {
                return -1;
            }
        } else if (spdt->spdt_gpio[i] != LP_FW_SPDT_GPIO_INVALID || spdt->spdt_gpio_cfg[i] != 0U) {
            return -1;
        }
    }
    return 0;
}

int bl_lp_rf_path_set(const uint8_t *spdt_gpio, uint8_t spdt_enabled, uint8_t gpio_count)
{
    lp_fw_spdt_para_t *spdt = iot2lp_para->spdt_parameter;

    if (spdt == NULL || spdt_enabled > 1U) {
        return -1;
    }
    if (spdt_enabled) {
        if (gpio_count == 0U || gpio_count > 2U || spdt_gpio == NULL) {
            return -1;
        }
        for (unsigned int i = 0; i < gpio_count; ++i) {
            if (spdt_gpio[i] >= BL_LP_WAKEUP_IO_MAX_NUM || (i && spdt_gpio[i] == spdt_gpio[0])) {
                return -1;
            }
        }
    } else {
        gpio_count = 0U;
    }
    spdt->spdt_enabled = spdt_enabled;
    spdt->spdt_gpio_count = gpio_count;
    for (unsigned int i = 0; i < 2U; ++i) {
        spdt->spdt_gpio[i] = i < gpio_count ? spdt_gpio[i] : LP_FW_SPDT_GPIO_INVALID;
        spdt->spdt_gpio_cfg[i] = 0U;
        if (i < gpio_count) {
            /* Capture the GPIO configuration prepared by the application. */
            spdt->spdt_gpio_cfg[i] = *(volatile uint32_t *)(GLB_BASE + GLB_GPIO_CFG0_OFFSET + 4U * spdt->spdt_gpio[i]);
        }
    }
    return 0;
}

int bl_lp_fw_init(void)
{
    int ret;

#if defined(CONFIG_BLUETOOTH) && !defined(CONFIG_BT_CONTROLLER_DISABLE)
    btblecontroller_lp_rx_ppm_set_enabled(false);
#endif

    /* Global iot2lp_para pointer is already initialized as const */
    PDS_IntClear();
    PDS_Mask_All_Wakeup_Src();
    HBN_Pin_WakeUp_Mask(0xF);

    ret = bl_lpfw_bin_check();
    if (ret < 0) {
        assert(0);
        return ret;
    }

    /* clean iot2lp_para */
    memset(iot2lp_para, 0, (uint32_t)&iot2lp_para->reset_keep - (uint32_t)iot2lp_para);

    memset(&wake_plan, 0, sizeof(wake_plan));
    iot2lp_para->wake_plan = &wake_plan;
    iot2lp_para->wake_sched.mcu_init_lead_us = 1000U;

#if (BL_LP_TIME_DEBUG)
    memset(time_debug_buff, 0, sizeof(time_debug_buff));
    iot2lp_para->time_debug = time_debug_buff;
#endif

    memset(&wifi_param, 0, sizeof(wifi_param));
    iot2lp_para->wifi_parameter = &wifi_param;

    memset(&wakeup_source, 0, sizeof(wakeup_source));
    iot2lp_para->wakeup_source_parameter = &wakeup_source;

    memset(&wakeup_reason, 0, sizeof(wakeup_reason));
    iot2lp_para->wakeup_reason_info = &wakeup_reason;

    memset(&mtimer_info, 0, sizeof(mtimer_info));
    iot2lp_para->mtimer_parameter = &mtimer_info;

    memset(&rc32k_trim, 0, sizeof(rc32k_trim));
    iot2lp_para->rc32k_trim_parameter = &rc32k_trim;
    bl_lp_rc32k_save_code(HBN_Get_RC32K_R_Code());

    /* rc32k status: not ready */
    iot2lp_para->rc32k_trim_parameter->rc32k_clock_ready = 0;
    iot2lp_para->rc32k_trim_parameter->rc32k_trim_ready = 0;
    iot2lp_para->rc32k_trim_parameter->rc32k_auto_cal_en = 1;

    memset(&beacon_delay_info, 0, sizeof(beacon_delay_info));
    iot2lp_para->bcn_delay_info = &beacon_delay_info;
    static ATTR_NOCACHE_RAM_SECTION int32_t bcn_delay_buff[16] = { 0 };
    iot2lp_para->bcn_delay_info->bcn_delay_sliding_win_buff = bcn_delay_buff;
    iot2lp_para->bcn_delay_info->bcn_delay_sliding_win_size = sizeof(bcn_delay_buff) / sizeof(int32_t);
    iot2lp_para->bcn_delay_info->bcn_delay_sliding_win_point = 0;
    iot2lp_para->bcn_delay_info->bcn_delay_sliding_win_status = 0;

    memset(&beacon_loss_info, 0, sizeof(beacon_loss_info));
    // beacon_loss_info.bcn_loss_cfg_table = bcn_loss_cfg;
    iot2lp_para->bcn_loss_info = &beacon_loss_info;
    // bl_lp_fw_bcn_loss_init();
    iot2lp_para->bcn_loss_info->bcn_loss_level = 0;
    iot2lp_para->bcn_loss_info->continuous_loss_cnt = 0;
    bl_lp_fw_bcn_loss_cfg_dtim_default(10 /*iot2lp_para->wifi_parameter->dtim_num*/);

    memset(&lp_fw_jtag_parameter, 0, sizeof(lp_fw_jtag_parameter));
    lp_fw_jtag_parameter.jtag_en = 0;
    lp_fw_jtag_parameter.jtag_io[0] = 0;
    lp_fw_jtag_parameter.jtag_io[1] = 1;
    lp_fw_jtag_parameter.jtag_io[2] = 2;
    lp_fw_jtag_parameter.jtag_io[3] = 3;
    iot2lp_para->jtag_parameter = &lp_fw_jtag_parameter;

    memset(&lp_fw_uart_cfg, 0, sizeof(lp_fw_uart_cfg));
    lp_fw_uart_cfg.debug_log_en = 0;
    lp_fw_uart_cfg.uart_tx_io = 11;
    lp_fw_uart_cfg.uart_rx_io = 42;
    lp_fw_uart_cfg.baudrate = 2000000;
    iot2lp_para->uart_config = &lp_fw_uart_cfg;

    memset(&lp_fw_clock_cfg, 0, sizeof(lp_fw_clock_cfg));
    lp_fw_clock_cfg.mcu_clk_sel = GLB_MCU_SYS_CLK_TOP_WIFIPLL_320M;
    lp_fw_clock_cfg.hclk_div = 1;
    lp_fw_clock_cfg.bclk_div = 0;
    lp_fw_clock_cfg.xclk_sel = HBN_MCU_XCLK_XTAL;
    iot2lp_para->clock_config = &lp_fw_clock_cfg;

    memset(&lp_fw_ble_parameter, 0, sizeof(lp_fw_ble_parameter));
    lp_fw_ble_parameter.version = LP_FW_BLE_PARA_VERSION;
    lp_fw_ble_parameter.dfe_mode = LP_FW_BLE_DFE_MODE_STANDALONE;
    iot2lp_para->ble_parameter = &lp_fw_ble_parameter;

    memset(&lp_fw_spdt_parameter, 0, sizeof(lp_fw_spdt_parameter));
    /* No GPIO action until a board or application configures the RF path. */
    lp_fw_spdt_parameter.spdt_gpio[0] = LP_FW_SPDT_GPIO_INVALID;
    lp_fw_spdt_parameter.spdt_gpio[1] = LP_FW_SPDT_GPIO_INVALID;
    iot2lp_para->spdt_parameter = &lp_fw_spdt_parameter;

    /* lpfw info */
    memset(&lp_info_struct, 0, sizeof(lp_info_struct));
    iot2lp_para->lp_info = &lp_info_struct;
    bl_lp_info_clear(&lp_info_struct);

    bl_lp_xip_para_save();

#ifndef CONFIG_LPFW_INIT_LOAD
    /* First load */
    ret = bl_lpfw_ram_load();
    if (ret < 0) {
        assert(0);
        return ret;
    }
    ret = bl_lpfw_ram_verify();
    if (ret < 0) {
        assert(0);
        return ret;
    }
#endif

#if defined(CONFIG_BLUETOOTH) && !defined(CONFIG_BT_CONTROLLER_DISABLE)
    /* Collect the first estimate before connection-state PDS requires it. */
    btblecontroller_lp_rx_ppm_set_enabled(true);
#endif
    BL_LP_LOG("[LP] init finish\r\n");
    return 0;
}

void bl_lp_ble_rx_ppm_clear(void)
{
    lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;

    if (ble == NULL) {
        return;
    }

    ble->con_rx_ppm_valid = 0U;
    ble->con_rx_ppm_rtc_hus = 0U;
    ble->con_rx_ppm_evt_cnt = 0U;
    ble->con_rx_ppm_interval = 0U;
    ble->con_rx_ppm_rate = 0U;
    ble->con_rx_ppm = 0;
}

int _bl_lp_init(void)
{
    bl_lp_env_init();

#ifdef CONFIG_POST_BUILDS_CONCAT_WITH_LP_FW
    return bl_lp_fw_init();
#else
    return 0;
#endif
}

static void bl_lp_vtime_before_sleep(void)
{
    uint64_t rtc_cnt, mtimer_cnt;

    HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_cnt, (uint32_t *)&rtc_cnt + 1);
    mtimer_cnt = CPU_Get_MTimer_Counter();

    /* update timestamp */
    g_rtc_timestamp_before_sleep_us = BL_PDS_CNT_TO_US(rtc_cnt);
    g_mtimer_timestamp_before_sleep_us = mtimer_cnt;

    /* update virtual time base */
    g_virtual_timestamp_base_us += g_mtimer_timestamp_before_sleep_us - g_mtimer_timestamp_after_sleep_us;
}

static void bl_lp_vtime_after_sleep(void)
{
    uint64_t rtc_cnt, mtimer_cnt;

    HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_cnt, (uint32_t *)&rtc_cnt + 1);
    mtimer_cnt = CPU_Get_MTimer_Counter();

    /* update timestamp */
    g_rtc_timestamp_after_sleep_us = BL_PDS_CNT_TO_US(rtc_cnt);
    g_mtimer_timestamp_after_sleep_us = mtimer_cnt;

    /* update virtual time base */
    g_virtual_timestamp_base_us += g_rtc_timestamp_after_sleep_us - g_rtc_timestamp_before_sleep_us;
}

uint64_t bl_lp_get_virtual_us(void)
{
    uint64_t mtimer_cnt;

    mtimer_cnt = CPU_Get_MTimer_Counter();

    return (g_virtual_timestamp_base_us + mtimer_cnt - g_mtimer_timestamp_after_sleep_us);
}

#if 0
static void print_lpfw_cfg_content(bl_lp_fw_cfg_t *cfg)
{
    printf("=== LPFW Configuration Content ===\n");
    printf("tim_wakeup_en: %u\n", cfg->tim_wakeup_en);
    printf("lpfw_copy: %u\n", cfg->lpfw_copy);
    printf("lpfw_verify: %u\n", cfg->lpfw_verify);
    printf("channel: %u\n", cfg->channel);
    printf("rssi: %d\n", cfg->rssi);
    printf("bssid: %02X:%02X:%02X:%02X:%02X:%02X\n", cfg->bssid[0], cfg->bssid[1], cfg->bssid[2], cfg->bssid[3],
           cfg->bssid[4], cfg->bssid[5]);
    printf("mac: %02X:%02X:%02X:%02X:%02X:%02X\n", cfg->mac[0], cfg->mac[1], cfg->mac[2], cfg->mac[3], cfg->mac[4],
           cfg->mac[5]);
    printf("bcmc_dtim_mode: %u\n", cfg->bcmc_dtim_mode);
    printf("dtim_num: %u\n", cfg->dtim_num);
    printf("dtim_origin: %u\n", cfg->dtim_origin);
    printf("rsv: %u\n", cfg->rsv);
    printf("mtimer_timeout_mini_us: %u\n", cfg->mtimer_timeout_mini_us);
    printf("mtimer_timeout_max_us: %u\n", cfg->mtimer_timeout_max_us);
    printf("mcu_sts: 0x%08X\n", cfg->mcu_sts);
    printf("aid: %u\n", cfg->aid);
    printf("rtc_wakeup_cmp_cnt: 0x%016llX\n", cfg->rtc_wakeup_cmp_cnt);
    printf("rtc_timeout_us: %llu\n", cfg->rtc_timeout_us);
    printf("wakeup_reason: %d\n", cfg->wakeup_reason);
    printf("lpfw_recv_cnt: %u\n", cfg->lpfw_recv_cnt);
    printf("lpfw_loss_cnt: %u\n", cfg->lpfw_loss_cnt);
    printf("buf_addr: 0x%08X\n", cfg->buf_addr);
    printf("pack_env: 0x%08X\n", cfg->pack_env);
    printf("================================\n");
}
#endif

static uint32_t get_dtim_num(uint32_t period_dtim, uint32_t bcn_past_num, lp_fw_wifi_para_t *wifi_param)
{
    uint32_t dtim_num;
    uint8_t next_dtim_count;

    if (wifi_param->bcmc_dtim_mode) {
        dtim_num = period_dtim * wifi_param->beacon_dtim_period;

        dtim_num = dtim_num - (bcn_past_num % dtim_num);

        next_dtim_count =
            (wifi_param->last_beacon_dtim_count + bcn_past_num + dtim_num) % wifi_param->beacon_dtim_period;
        if (next_dtim_count) {
            if (dtim_num + next_dtim_count > wifi_param->beacon_dtim_period) {
                dtim_num = dtim_num + next_dtim_count - wifi_param->beacon_dtim_period;
            } else {
                dtim_num = dtim_num + next_dtim_count;
            }
        }
    } else {
        dtim_num = period_dtim - (bcn_past_num % period_dtim);
    }

    return dtim_num;
}

#if defined(CONFIG_LPFW_CUSTOM_RX)
static uint32_t ATTR_TCM_SECTION bl_lp_custom_rx_sleep_us(lp_fw_custom_rx_cfg_t *cfg, uint64_t rtc_cnt)
{
    uint64_t sleep_cnt;
    uint64_t sleep_us;

    if (cfg->next_wakeup_rtc_cnt == 0u || cfg->next_wakeup_rtc_cnt <= rtc_cnt) {
        sleep_cnt = PDS_WARMUP_LATENCY_CNT + 2u;
    } else {
        sleep_cnt = cfg->next_wakeup_rtc_cnt - rtc_cnt;
        if (sleep_cnt <= PDS_WARMUP_LATENCY_CNT + 1u) {
            sleep_cnt = PDS_WARMUP_LATENCY_CNT + 2u;
        }
    }

    if (sleep_cnt > UINT32_MAX) {
        sleep_cnt = UINT32_MAX;
    }

    sleep_us = BL_PDS_CNT_TO_US(sleep_cnt);
    return sleep_us > UINT32_MAX ? UINT32_MAX : (uint32_t)sleep_us;
}
#endif

int ATTR_TCM_SECTION bl_lp_fw_enter(bl_lp_fw_cfg_t *bl_lp_fw_cfg)
{
    uint64_t enter_us;
    uint64_t rtc_sleep_us, rtc_wakeup_cmp_cnt;
    uint32_t dtim_num, bcn_past_num, beacon_interval_us;
    uint64_t last_beacon_rtc_us;
    uint64_t rtc_cnt, rtc_now_us;
    uint32_t pds_sleep_us;
    uint32_t period_dtim;
    uint32_t bcn_loss_level;
    uint32_t total_error_us = 0;
    int32_t rtc32k_error_us;
    uint64_t selected_wake_rtc_us = 0;
    uint32_t pds_hw_sleep_us;
    bool pds_timer_enabled;

#if defined(CONFIG_LPFW_CUSTOM_RX)
    bool custom_rx_enabled;
#endif

    lp_fw_bcn_loss_level_t *bcn_loss_cfg = NULL;

    if (bl_lp_fw_cfg == NULL || (bl_lp_fw_cfg->tim_wakeup_en && bl_lp_fw_cfg->wifi_rx_buff == NULL)) {
        return -1;
    }
#if defined(CONFIG_LPFW_CUSTOM_RX)
    if (bl_lp_fw_cfg->wifi_rx_buff == NULL && lp_fw_custom_rx_cfg_is_valid(iot2lp_para->custom_rx_parameter)) {
        return -1;
    }
#endif

    /* RF parameters and GPIO snapshots were prepared before sleep. Validate
     * them before changing wakeup hardware. */
    lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;
    if (ble == NULL || ble->version != LP_FW_BLE_PARA_VERSION) {
        return -1;
    }
    const lp_fw_spdt_para_t *spdt = iot2lp_para->spdt_parameter;
    if (lp_fw_rf_path_validate(spdt) != 0 ||
        (ble->dfe_mode != LP_FW_BLE_DFE_MODE_STANDALONE && ble->dfe_mode != LP_FW_BLE_DFE_MODE_COMBO)) {
        return -1;
    }
    enter_us = bflb_mtimer_get_time_us();


    bl_lp_debug_record_time(iot2lp_para, "bl_lp_fw_enter");

    // print_lpfw_cfg_content(bl_lp_fw_cfg);

    /* clean wakeup reason */
    memset(&wakeup_reason, 0, sizeof(wakeup_reason));
    iot2lp_para->wakeup_reason_info = &wakeup_reason;

    /* clean wakeup source */
    iot2lp_para->wakeup_source_parameter->rtc_wakeup_en = 0;
    iot2lp_para->wakeup_source_parameter->rtc_wakeup_cnt = 0;

    LP_HOOK(pre_user, bl_lp_fw_cfg);

    __disable_irq();
#if defined(BL618DG) && !defined(CPU_MODEL_A0)
    bl_lp_all_irq_disable();
#endif

    HBN_Pin_WakeUp_Mask(0xFF);

    /*
     * After this point, do not modify io_wakeup_parameter or reconfigure
     * HBN/PDS IO wakeup settings before PDS entry. IO wakeup is armed here
     * before the long LPFW RAM load/verify window so IO events can be latched
     * while APP/GLB interrupts are disabled.
     */
    bl618dg_lp_io_wakeup_prepare();
    bl618dg_lp_keyscan_wakeup_prepare();

    LP_HOOK(pre_sys, bl_lp_fw_cfg);

    if (bl_lp_fw_cfg->lpfw_copy) {
        bl_lpfw_ram_load();
    }

    if (bl_lp_fw_cfg->lpfw_verify) {
        /* ensure integrity of lpfw  */
        if (bl_lpfw_ram_verify() < 0) {
            assert(0);
        }
    }

    bl_lp_wifi_param_update(bl_lp_fw_cfg);

    /* ready sleep*/
    iot2lp_para->wakeup_flag = 0;
    iot2lp_para->pattern = 0xAA5555AA;
    iot2lp_para->app_entry = (uintptr_t)lp_fw_restore_cpu_para;
    iot2lp_para->args[0] = GET_OFFSET(iot2lp_para_t, cpu_regs) + IOT2LP_PARA_ADDR;
    iot2lp_para->wakeup_reason_info->wakeup_reason = LPFW_WAKEUP_UNKOWN;
    iot2lp_para->lpfw_wakeup_cnt = 0;

    /* cacheable */
    pm_set_wakeup_callback((void (*)(void))bl618dg_lpfw_ram_addr());

    LP_HOOK(pre_sleep, iot2lp_para);

    /* app to sleep_pds, update time_info */
    bl_lp_time_info_update_app(iot2lp_para->lp_info);

    bl_lp_vtime_before_sleep();

    bflb_l1c_dcache_clean_all();

    /* Gets the current rtc time */
    HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_cnt, (uint32_t *)&rtc_cnt + 1);
    rtc_now_us = BL_PDS_CNT_TO_US(rtc_cnt);

    rtc_wakeup_cmp_cnt = bl_lp_fw_cfg->rtc_wakeup_cmp_cnt;
    rtc_sleep_us = bl_lp_fw_cfg->rtc_timeout_us;
    pds_timer_enabled = bl_lp_fw_cfg->tim_wakeup_en != 0u;

#if defined(CONFIG_LPFW_CUSTOM_RX)
    custom_rx_enabled = !bl_lp_fw_cfg->tim_wakeup_en &&
                        lp_fw_custom_rx_cfg_is_valid(iot2lp_para->custom_rx_parameter);
    pds_timer_enabled = pds_timer_enabled || custom_rx_enabled;
#endif

    if (bl_lp_fw_cfg->tim_wakeup_en) {
        /* last beacon timestamp */
        last_beacon_rtc_us = iot2lp_para->last_beacon_stamp_rtc_us;
        /* beacon delay */
        last_beacon_rtc_us -= iot2lp_para->bcn_delay_info->last_beacon_delay_us;

        /* get period of dtim */
        if (iot2lp_para->bcn_loss_info->continuous_loss_cnt == 0) {
            period_dtim = iot2lp_para->wifi_parameter->dtim_num;
        } else {
            bcn_loss_level = iot2lp_para->bcn_loss_info->bcn_loss_level;
            bcn_loss_cfg = &(iot2lp_para->bcn_loss_info->bcn_loss_cfg_table[bcn_loss_level]);
            period_dtim = bcn_loss_cfg->dtim_num;
        }

        beacon_interval_us = iot2lp_para->wifi_parameter->beacon_interval_tu * 1024;
        bcn_past_num = (rtc_now_us - last_beacon_rtc_us + PROTECT_BF_MS * 1000) / beacon_interval_us;
        dtim_num = get_dtim_num(period_dtim, bcn_past_num, iot2lp_para->wifi_parameter);

        BL_LP_LOG("period_dtim:%d\r\n", period_dtim);
        BL_LP_LOG("dtim_num:%d\r\n", dtim_num);
        BL_LP_LOG("bcn_past_num:%d\r\n", bcn_past_num);
        BL_LP_LOG("beacon_interval_us:%d\r\n", beacon_interval_us);
        BL_LP_LOG("rc32k code %d\r\n", iot2lp_para->rc32k_trim_parameter->rc32k_fr_ext);
        /* last bcn -> next bcn */
        pds_sleep_us = (dtim_num + bcn_past_num) * beacon_interval_us;

        /* rc32k error compensation (last bcn -> next bcn) */
        rtc32k_error_us =
            (int32_t)((int64_t)pds_sleep_us * iot2lp_para->rc32k_trim_parameter->rtc32k_error_ppm / (1000 * 1000));

        /* now -> next bcn */
        pds_sleep_us = pds_sleep_us - (uint32_t)(rtc_now_us - last_beacon_rtc_us);

        /* rc32k error */
        if (rtc32k_error_us > 0 || pds_sleep_us > (-rtc32k_error_us)) {
            pds_sleep_us += rtc32k_error_us;
        } else {
            pds_sleep_us = 0;
        }

        if (bcn_loss_cfg) {
            if (pds_sleep_us > bcn_loss_cfg->win_extend_start_us) {
                pds_sleep_us -= bcn_loss_cfg->win_extend_start_us;
            } else {
                pds_sleep_us = 0;
            }
        }

        /* Match BL616CL: cover RC32K jitter on the first APP -> LPFW handoff. */
        if (iot2lp_para->last_beacon_stamp_rtc_valid) {
            total_error_us =
                (uint32_t)((int64_t)((rtc_now_us - last_beacon_rtc_us) + pds_sleep_us) *
                           iot2lp_para->rtc32k_jitter_error_ppm / (1000 * 1000));
        } else {
            total_error_us =
                (uint32_t)((int64_t)pds_sleep_us * iot2lp_para->rtc32k_jitter_error_ppm /
                           (1000 * 1000));
        }

        if (total_error_us > 2U * 1000U) {
            total_error_us = 2U * 1000U;
        }

        if (pds_sleep_us > total_error_us) {
            pds_sleep_us -= total_error_us;
        } else {
            pds_sleep_us = 0;
        }

        iot2lp_para->last_sleep_error_us = total_error_us;

        uint64_t target_at;
        target_at = pds_sleep_us + rtc_now_us;
        bl_lp_sched_publish(1,1000, 6000, target_at);

    }
#if defined(CONFIG_LPFW_CUSTOM_RX)
    else if (custom_rx_enabled) {
        pds_sleep_us = bl_lp_custom_rx_sleep_us(iot2lp_para->custom_rx_parameter, rtc_cnt);

        uint64_t wake_at = rtc_now_us + pds_sleep_us;
        bl_lp_sched_publish(1,1000, 6000, wake_at);
    }
#endif
    else {
        pds_sleep_us = 0;
        iot2lp_para->wake_sched.wifi_sched.flags = 0U;
    }

    uint32_t ble_sleep_us = 0;
    if (bl_lp_fw_cfg->ble_wakeup_en) {
        if (iot2lp_para->wake_sched.ble_sched.flags == 0) {

            uint32_t prep_us = (uint32_t)(bflb_mtimer_get_time_us() - enter_us);

            ble_sleep_us = bl_lp_fw_cfg->ble_pds_sleep_us - prep_us;
            rtc32k_error_us =
                    (int32_t)((int64_t)ble_sleep_us * iot2lp_para->rc32k_trim_parameter->rtc32k_error_ppm / (1000 * 1000));

            /* rc32k error */
            if (rtc32k_error_us > 0 || ble_sleep_us > (-rtc32k_error_us)) {
                ble_sleep_us += rtc32k_error_us;
            } else {
                ble_sleep_us = 0;
            }
            bl_lp_sched_publish(2,1000, 10000, ble_sleep_us + rtc_now_us);
        }
    } else {
        iot2lp_para->wake_sched.ble_sched.flags = 0U;
    }

    if ((rtc_wakeup_cmp_cnt == 0) && rtc_sleep_us > ((uint64_t)24 * 60 * 60 * 1000 * 1000)) {
        rtc_sleep_us = ((uint64_t)24 * 60 * 60 * 1000 * 1000);
    }

    lp_fw_wake_plan_build(&iot2lp_para->wake_sched,
                          lp_fw_wake_plan_capability_get(iot2lp_para->wifi_parameter->ap_channel,
                                                         iot2lp_para->ble_parameter->dfe_mode),
                          iot2lp_para->wake_plan);
    BL_LP_LOG("[WAKE_PLAN] ble_flags=0x%lx ble_target=%llu ble_lead=%lu ble_win=%lu plan_mask=0x%x plan_target=%llu now=%llu\\r\\n",
              (unsigned long)iot2lp_para->wake_sched.ble_sched.flags,
              (unsigned long long)iot2lp_para->wake_sched.ble_sched.target_rtc_us,
              (unsigned long)iot2lp_para->wake_sched.ble_sched.wake_lead_us,
              (unsigned long)iot2lp_para->wake_sched.ble_sched.window_max_us,
              iot2lp_para->wake_plan->event_mask,
              (unsigned long long)iot2lp_para->wake_plan->wake_rtc_us,
              (unsigned long long)rtc_now_us);

    /* Back off a relative RTC wakeup that is too close to a periodic PDS timer. */
    if (pds_timer_enabled && rtc_wakeup_cmp_cnt == 0 && rtc_sleep_us) {
        if (((pds_sleep_us >= rtc_sleep_us) && (pds_sleep_us - rtc_sleep_us) < PROTECT_BF_MS * 1000) ||
            ((pds_sleep_us <= rtc_sleep_us) && (rtc_sleep_us - pds_sleep_us) < PROTECT_AF_MS * 1000)) {
            /* Advance the RTC time */
            if (pds_sleep_us > PROTECT_AF_MS * 1000) {
                rtc_sleep_us = pds_sleep_us - PROTECT_AF_MS * 1000;
            } else {
                rtc_sleep_us = 0;
            }
            BL_LP_LOG("---- Advance of rtc ----\r\n");
        }
    }

    bflb_l1c_dcache_clean_all();

    BL_LP_LOG("pds_sleep_us:%ld\r\n", pds_sleep_us);
    // BL_LP_LOG("last_beacon_stamp_rtc_us: %lld\r\n", iot2lp_para->last_beacon_stamp_rtc_us);
    // BL_LP_LOG("stamp_rtc_valid: %ld\r\n", iot2lp_para->last_beacon_stamp_rtc_valid);
    BL_LP_LOG("rtc_wakeup_cmp_cnt:%lld\r\n", rtc_wakeup_cmp_cnt);
    BL_LP_LOG("rtc_sleep_us:%lld\r\n", rtc_sleep_us);
    // BL_LP_LOG("rc32k code %ld\r\n", iot2lp_para->rc32k_trim_parameter->rc32k_fr_ext);
    // BL_LP_LOG("rtc ppm %ld\r\n", iot2lp_para->rc32k_trim_parameter->rtc32k_error_ppm);
    arch_delay_us(500);

    /* Check iot2lp_para pointer variables for valid values */
    if (bl_lp_check_iot2lp_para_pointers(iot2lp_para) != 0) {
        assert(0);
    }

    /* Check buf_addr when bcmc_dtim_mode is enabled */
    if (iot2lp_para->wifi_parameter->bcmc_dtim_mode && iot2lp_para->wifi_parameter->buf_addr == 0) {
        assert(0);
    }

    bl_lp_debug_record_time(iot2lp_para, "lp_fw_save_cpu_para");

    lp_fw_save_cpu_para(GET_OFFSET(iot2lp_para_t, cpu_regs) + IOT2LP_PARA_ADDR);

    if (iot2lp_para->wakeup_flag == 0) {
        /* debug cpu parameter */

        if (rtc_wakeup_cmp_cnt || rtc_sleep_us) {
            /* rtc cfg */
            rtc_wakeup_init(rtc_wakeup_cmp_cnt, rtc_sleep_us);
            /* clear rtc IRQ */
            HBN_Clear_IRQ(HBN_INT_RTC);
            /* enable rtc wakeup source */
            PDS_Set_Wakeup_Src_IntMask(PDS_WAKEUP_BY_HBN_IRQ_OUT, UNMASK);
        } else {
            /* disable rtc comp */
            uint32_t tmpVal;
            tmpVal = BL_RD_REG(HBN_BASE, HBN_CTL);
            tmpVal = tmpVal & 0xfffffff1;
            BL_WR_REG(HBN_BASE, HBN_CTL, tmpVal);
        }

        /* Note: the keyscan (KYD) matrix, the PDS pad settings and the KYD
         * wakeup latch are owned by APP. Only the PDS wakeup source mask is
         * armed here so that LPFW (and its own PDS15 sleep, which does not
         * call PDS_Mask_All_Wakeup_Src()) can be woken up by a key press. */
        PDS_Set_Wakeup_Src_IntMask(PDS_WAKEUP_BY_KEYSCAN,
                                   iot2lp_para->wakeup_source_parameter->kyscan_wakeup_en ? UNMASK : MASK);

        if (pds_timer_enabled || bl_lp_fw_cfg->ble_wakeup_en) {

            uint64_t rtc_before_pds_cnt;
            uint64_t rtc_before_pds_us;

            selected_wake_rtc_us = iot2lp_para->wake_plan->wake_rtc_us;

            HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_before_pds_cnt,
                                  (uint32_t *)&rtc_before_pds_cnt + 1);
            rtc_before_pds_us = BL_PDS_CNT_TO_US(rtc_before_pds_cnt);
            if (selected_wake_rtc_us > rtc_before_pds_us) {
                uint64_t remain_us = selected_wake_rtc_us - rtc_before_pds_us;
                pds_hw_sleep_us = remain_us > UINT32_MAX ? UINT32_MAX : (uint32_t)remain_us;
            } else {
                pds_hw_sleep_us = BL_PDS_CNT_TO_US(PDS_WARMUP_LATENCY_CNT + 2U);
            }

            /* pds15 enter */
            pm_pds_mode_enter(PM_PDS_LEVEL_15, BL_US_TO_PDS_CNT(pds_hw_sleep_us));
        } else {
            /* pds15 enter */
            pm_pds_mode_enter(PM_PDS_LEVEL_15, 0);
        }

        iot2lp_para->wakeup_flag = 1;
        lp_fw_restore_cpu_para(GET_OFFSET(iot2lp_para_t, cpu_regs) + IOT2LP_PARA_ADDR);
    }

#if defined(__riscv_flen)
    __asm__ __volatile__("lw      x0, 0(a0)\n\t"
                         /* FP: initial state */
                         "csrr    t0, mstatus\n\t"
                         "li      t1, ~0x6000\n\t"
                         "and     t0, t0, t1\n\t"
                         "li      t1, 0x2000\n\t"
                         "or      t0, t0, t1\n\t"
                         "csrw    mstatus, t0\n\t");
    /* csrwi   fcsr, 0 */
#endif
#if defined(CPU_MODEL_A0)
    /* enable mxstatus THEADISAEE */
    uint32_t mxstatus = __get_MXSTATUS();
    mxstatus |= (1 << 22);
    /* enable mxstatus MM */
    mxstatus |= (1 << 15);
    __set_MXSTATUS(mxstatus);

    /* get interrupt level from info */
    CLIC->CLICCFG =
        (((CLIC->CLICINFO & CLIC_INFO_CLICINTCTLBITS_Msk) >> CLIC_INFO_CLICINTCTLBITS_Pos) << CLIC_CLICCFG_NLBIT_Pos);

    /* tspend interrupt will be clear auto*/
    /* tspend use positive interrupt */
#ifdef CONFIG_IRQ_USE_VECTOR
    CLIC->CLICINT[MSOFT_IRQn].ATTR = 0x3;
    // CLIC->CLICINT[SDU_SOFT_RST_IRQn].ATTR = 0x3;
#else
    CLIC->CLICINT[MSOFT_IRQn].ATTR = 0x2;
    // CLIC->CLICINT[SDU_SOFT_RST_IRQn].ATTR = 0x2;
#endif

    /* disable mexstatus SPUSHEN and SPSWAPEN for ipush/ipop*/
    uint32_t mexstatus = __get_MEXSTATUS();
    mexstatus &= ~(0x3 << 16);
    __set_MEXSTATUS(mexstatus);
#else
    /* NMI causes map to 0xFFF, shared with mtvec */
    __RV_CSR_SET(CSR_MMISC_CTL, MMISC_CTL_NMI_CAUSE_FFF);
    /* Enable Branch Prediction Unit */
    __RV_CSR_SET(CSR_MMISC_CTL, MMISC_CTL_BPU);
    /* Enable mcycle and minstret counters */
    __RV_CSR_CLEAR(CSR_MCOUNTINHIBIT, 0x5);

    ECLIC_SetCfgNlbits(__ECLIC_GetInfoCtlbits());

    for (int i = 0; i < IRQn_LAST; i++) {
#ifdef CONFIG_IRQ_USE_VECTOR
        ECLIC_SetShvIRQ(i, 1);
#else
        ECLIC_SetShvIRQ(i, 0);
#endif
    }

#ifdef CONFIG_IRQ_USE_VECTOR
    ECLIC_SetShvIRQ(MSOFT_IRQn, 1);
    ECLIC_SetTrigIRQ(MSOFT_IRQn, 1);
#else
    ECLIC_SetShvIRQ(MSOFT_IRQn, 0);
    ECLIC_SetTrigIRQ(MSOFT_IRQn, 1);
#endif
#endif

    bl_lp_vtime_after_sleep();

    if ((iot2lp_para->wakeup_reason_info->wakeup_reason & LPFW_WAKEUP_IO)) {
        for (uint8_t i = HBN_INT_GPIO0; i <= HBN_INT_GPIO7; i++) {
            if (SET == HBN_Get_INT_State(i)) {
                BL_LP_LOG("[E] gpio %d\r\n", i);
                // iot2lp_para->wakeup_reason_info->wakeup_io_bits |= ((uint64_t)1<<i);
                HBN_Clear_IRQ(i);
            }
        }
        for (uint32_t i = 8; i < BL_LP_WAKEUP_IO_MAX_NUM; i++) {
            if (PDS_Get_GPIO_Pad_IntStatus(i)) {
                BL_LP_LOG("[E] gpio %d\r\n", i);
                // iot2lp_para->wakeup_reason_info->wakeup_io_bits |= ((uint64_t)1<<i);
                PDS_Set_GPIO_Pad_IntClr(i);
            }
        }

        bl618dg_lp_soft_irq_trigger();
    }

    bl_lp_debug_record_time(iot2lp_para, "return APP");

    /* clock re-init */

    /* watch-dog disable */

    /* rc32k code restored */
    bl_lp_rc32k_restore_code(iot2lp_para->rc32k_trim_parameter->rc32k_fr_ext);

    bl_lp_debug_record_time(iot2lp_para, "post_sys start");
    LP_HOOK(post_sys, iot2lp_para);
    bl_lp_debug_record_time(iot2lp_para, "post_sys end");

    bl_lp_debug_record_time(iot2lp_para, "bl_lp_fw_enter end");

#if (BL_LP_TIME_DEBUG)
    bl_lp_debug_dump_time(iot2lp_para);
#endif

    return iot2lp_para->wakeup_reason_info->wakeup_reason;
}

int bl_lp_get_wake_reason(void)
{
    return (int)iot2lp_para->wakeup_reason_info->wakeup_reason;
}
