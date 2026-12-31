#include "FreeRTOS.h"
#include "task.h"
#include <stdint.h>
#include <stdio.h>

#include "bl_lp.h"
#include "tickless.h"
#include "tickless_debug.h"

#if defined(BL616)
#include "bl616.h"
#include "bl616_clock.h"
#elif defined(BL616CL)
#include "bl616cl.h"
#include "bl616cl_clock.h"
#elif defined(BL602P)
#include "bl602p.h"
#include "bl602p_clock.h"
#elif defined(BL618DG)
#include "bl618dg.h"
#include "bl618dg_clock.h"
#if defined(TICKLESS_BLE_LPFW)
#include "bluetooth.h"
#include "bl618dg_pds.h"
#include "btble_lib_api.h"
#include "btblecontroller_port.h"
#include "bl618dg_ble_directed.h"

#ifndef LPFW_BLE_MIN_PDS_US
#define LPFW_BLE_MIN_PDS_US 12000U
#endif
#endif
#endif

#include "bflb_rtc.h"
#include "bflb_mtimer.h"
#include "bflb_irq.h"

#include "wifi_mgmr_ext.h"
#include "macsw.h"

extern int macswl_ps_sleep_common_check(void);
extern int macswl_ps_sleep_check(void);
extern int macswl_connected_enter_ops(void);
extern void macswl_regs_save_ops(void);

static int enable_tickless = 0;

int pds_wakeup_overhead = 0;
static uint64_t ulLowPowerTimeEnterFunction;
static uint64_t ulLowPowerTimeAfterSleep;

int debug_abort_tickless = 0;

static inline TickType_t rtc_diff_to_tick(uint64_t before, uint64_t after)
{
    return ((after - before) * 1000 / 32768);
}

#define HW2CPU(ptr) ((void *)(((uint32_t)(ptr))))

static bool tickless_ringbuffer_is_empty(void)
{
    return *(volatile uint32_t *)(HW2CPU(0x24B081D0)) == *(volatile uint32_t *)(HW2CPU(0x24B081D4));
}

#ifdef TICKLESS_DEBUG
const char *wake_task_name = NULL;
TickType_t wake_next_tick = 0;
void tickless_debug_who_wake_me(const char *name, TickType_t ticks)
{
    wake_task_name = name;
    wake_next_tick = ticks;
}
#endif

int tickless_enter(void)
{
    enable_tickless = 1;
    return 0;
}

int tickless_exit(void)
{
    enable_tickless = 0;
    return 0;
}

void lp_hook_pre_user(void *env)
{
    (void)env;

    bl_lp_call_user_pre_enter();
}

void lp_hook_pre_sys(void *env)
{
    (void)env;
    bl_lp_call_sys_pre_enter();
}

/* wakeup schdule */
void lp_hook_post_sys(iot2lp_para_t *param)
{
    bl_lp_call_sys_after_exit();
    bflb_irq_enable(7);
}

static bool check_system_ready_for_LowPower(uint32_t connected)
{
    /* common wifi status, which will prevent sleep, mainly TX/RX */
    if (macswl_ps_sleep_common_check() != 0) {
        tickless_debugf("Sleep Abort!, macswl ps sleep common check\r\n");
        return false;
    }

    if (!tickless_ringbuffer_is_empty()) {
        tickless_debugf("Sleep Abort! ringbuffer is not empty\r\n");
        return false;
    }

    if (connected) {
        /* 32k clock and trim check */
        if (bl_lp_get_32k_clock_ready() == 0 || bl_lp_get_32k_trim_ready() == 0) {
            tickless_debugf("Sleep Abort!, lpfw 32k_trim not ready!\r\n");
            return false;
        }

        if (bl_lp_get_bcn_delay_ready() == 0) {
            tickless_debugf("Sleep Abort!, bcn offset calculate not ready!\r\n");
            return false;
        }

        if (bl_pm_event_get() || (xTaskGetHandle("CONNECT") != NULL)) {
            tickless_debugf("Sleep Abort! %d", __LINE__);
            return false;
        }

        /* check wifi PS state */
        if (macswl_ps_sleep_check() != 0) {
            tickless_debugf("Sleep Abort! ps_sleep_check %d", __LINE__);
            return false;
        }

        macswl_connected_enter_ops();
        if (bl_pm_wifi_config_get(&lpfw_cfg) != 0) {
            tickless_debugf("Sleep Abort! wifi_config %d", __LINE__);
            return false;
        }

#if defined(BL616)
        if (bl_lp_fw_enter_check_allow() == 0) {
            tickless_debugf("Sleep Abort! bcn_dtim check %d", __LINE__);
            return false;
        }
#endif
    } else {
        /* 32k clock check */
        if (bl_lp_get_32k_clock_ready() == 0) {
            tickless_debugf("Sleep Abort!, lpfw 32k_clock not ready!\r\n");
            return false;
        }
    }

    tickless_debugf("Next wake: %s, next tick:%ld, current tick:%ld", wake_task_name, wake_next_tick,
                    xTaskGetTickCount());

    if (bl_pm_event_get() || (xTaskGetHandle("CONNECT") != NULL)) {
        tickless_debugf("Sleep Abort! %d", __LINE__);
        return false;
    }

    return true;
}

#if defined(TICKLESS_BLE_LPFW)
static tickless_ble_directed_t directed_ctx;

tickless_ble_directed_t *tickless_ble_directed_get(void)
{
    return &directed_ctx;
}

static bool directed_allow_sleep(void)
{
    btble_controller_directed_status_t status;

    if (directed_ctx.task_handle == NULL) {
        return true;
    }
    btble_controller_directed_status_get(&status);
    if (status.owner == BTBLE_DIR_OFF || status.state == BTBLE_DIR_CONNECTED) {
        return true;
    }
    if (status.owner == BTBLE_DIR_PREPARED && status.state == BTBLE_DIR_IDLE) {
        return directed_ctx.prepared_generation == status.generation;
    }
    /* Idle may run during an APP window but miss the gap after it. Keep the
     * request pending so the task can prepare when the window completes. */
    if (status.owner == BTBLE_DIR_APP && directed_ctx.sleep_generation != status.generation) {
        BaseType_t wake = pdFALSE;
        directed_ctx.sleep_generation = status.generation;
        xTaskNotifyFromISR(directed_ctx.task_handle, 1U, eSetBits, &wake);
    }
    return false;
}

static void directed_resume(const lp_fw_ble_para_t *ble)
{
    if (directed_ctx.prepared_generation && ble->directed_generation == directed_ctx.prepared_generation) {
        directed_ctx.next_rtc_us = ble->directed_next_rtc_us;
        directed_ctx.missed = ble->directed_missed;
    }
}

/* -1 keeps the state defaults; an explicit setting survives sleep and state changes. */
static volatile int8_t ble_rc32k_trigger_override = -1;

int bl_lp_ble_rc32k_trigger_set(uint8_t enable)
{
    if (enable > 1U) {
        return -1;
    }

    ble_rc32k_trigger_override = (int8_t)enable;
    return 0;
}

static void bl_lp_ble_parameter_invalidate(void)
{
    iot2lp_para_t *lp = (iot2lp_para_t *)IOT2LP_PARA_ADDR;
    lp_fw_ble_para_t *ble;

    if (lp == NULL || lp->ble_parameter == NULL) {
        return;
    }

    ble = lp->ble_parameter;
    ble->magic = 0U;
    ble->directed_generation = 0U;
    ble->directed_owner = BTBLE_DIR_OFF;
    ble->directed_active = 0U;
    ble->directed_hw_uncertain = 0U;
    ble->conn_ind_rx_desc_off = 0U;
    ble->sleep_duration = 0U;
    ble->ble_activity_state = LP_FW_BLE_ST_NONE;
    ble->wakeup_app = 0U;
    ble->rc32k_trigger_en = 0U;
    ble->lpfw_ble_awake = 0U;
}


int bl_lp_prepare_ble_parameter_before_sleep(void)
{
    iot2lp_para_t *lp = (iot2lp_para_t *)IOT2LP_PARA_ADDR;
    const btble_controller_lp_fw_info_t *info;
    lp_fw_ble_para_t *ble;
    btblecontroller_lp_rx_ppm_state_t rx_ppm_state;
    bool rx_ppm_state_valid = false;
    int8_t rc32k_trigger_override;

    if (lp == NULL || lp->ble_parameter == NULL) {
        tickless_debugf("[BLE_LP][para] ble_parameter is NULL");
        return -1;
    }

    ble = lp->ble_parameter;
    bl_lp_ble_parameter_invalidate();

    info = btble_controller_get_lp_fw_info();
    if (info == NULL) {
        tickless_debugf("[BLE_LP][para] controller info is NULL");
        return -2;
    }

    if (info->state != BTBLE_ST_ADV && info->state != BTBLE_ST_CONN) {
        tickless_debugf("[BLE_LP][para] unsupported controller state=%u", info->state);
        return -3;
    }

    bool directed_adv = info->state == BTBLE_ST_ADV && info->adv.directed.generation != 0U;
    if (!info->is_arbTarget && !directed_adv) {
        tickless_debugf("[BLE_LP][para] controller deadline is not an arbiter target");
        return -4;
    }

    if (info->state == BTBLE_ST_CONN &&
        !btblecontroller_lp_rx_ppm_ready(info->con.link_id, info->con.interval, info->con.rx_rate)) {
        return -7;
    }
    if (info->state == BTBLE_ST_CONN &&
        !btblecontroller_lp_rx_ppm_state_export(info->con.link_id, info->con.interval,
                                                info->con.rx_rate, &rx_ppm_state)) {
        return -7;
    }
    rx_ppm_state_valid = info->state == BTBLE_ST_CONN;

    if (info->saved_blecore == NULL || info->saved_ipcore == NULL ||
        (((uintptr_t)info->saved_blecore | (uintptr_t)info->saved_ipcore) & 0x3U) != 0U ||
        info->saved_blecore_count < LP_FW_BLECORE_REG_SAVE_COUNT ||
        info->saved_ipcore_count < LP_FW_IPCORE_REG_SAVE_COUNT) {
        tickless_debugf("[BLE_LP][para] invalid snapshot ble=%p/%u ip=%p/%u", (const void *)info->saved_blecore,
                        info->saved_blecore_count, (const void *)info->saved_ipcore, info->saved_ipcore_count);
        return -5;
    }

    rc32k_trigger_override = ble_rc32k_trigger_override;
    ble->rc32k_trigger_en = 0U; /* info->state == BTBLE_ST_CONN ? 1U : 0U;*/
    if (rc32k_trigger_override >= 0) {
        ble->rc32k_trigger_en = (uint8_t)rc32k_trigger_override;
    }
    ble->rc_calibration = info->rc_calibration;
    /* A parked directed round is owned by LPFW until its controller event
     * completes.  The generic controller flag requests an APP return for
     * states that LPFW cannot service; applying it to directed advertising
     * would make lpfw_main() jump back immediately and skip the window. */
    ble->wakeup_app     = directed_adv ? 0U : info->wakeup_app;
    if (info->state == BTBLE_ST_CONN) {
        const btble_controller_lp_fw_con_info_t *c = &info->con;
        ble->ble_activity_state = LP_FW_BLE_ST_CONN;
        ble->version            = LP_FW_BLE_PARA_VERSION;
        ble->cs_off             = c->cs_off;
        ble->rx_desc_off        = info->rx_desc_off;
        ble->rx_data_off        = info->rx_data_off;
        ble->rx_data_len        = info->rx_data_len;
        ble->saved_blecore_addr = (uint32_t)(uintptr_t)info->saved_blecore;
        ble->saved_ipcore_addr  = (uint32_t)(uintptr_t)info->saved_ipcore;
        ble->saved_blecore_count = info->saved_blecore_count;
        ble->saved_ipcore_count  = info->saved_ipcore_count;
        ble->dfe_mode     = (uint8_t)(((*(volatile uint32_t *)0x20004640u) >> 28) & 7u);
        ble->con_interval        = c->interval;
        ble->con_latency         = c->latency;
        ble->con_latency_applied = c->latency_applied;
        ble->con_evt_cnt         = c->evt_cnt;
        ble->con_evt_inc         = c->evt_inc;
        ble->con_master_sca      = c->master_sca;
        ble->con_local_drift     = c->local_drift;
        ble->con_last_cs_ch_idx  = c->last_cs_ch_idx;
        ble->con_prog_hus        = c->prog_hus;
        ble->con_prog_hs         = c->prog_hs;
        ble->con_next_ts         = c->next_ts;
        ble->con_next_bit_off    = c->next_bit_off;
        ble->con_sync_win_hus    = c->sync_win_size;
        ble->con_last_sync_ts    = c->last_sync_ts;
        ble->con_last_sync_bit_off = c->last_sync_bit_off;
        ble->con_last_crc_ok_ts  = c->last_crc_ok_ts;
        ble->con_timeout_hs      = c->timeout;
        ble->con_duration_min_hus = c->duration_min;
        ble->con_rx_rate         = c->rx_rate;
        ble->con_hop_sel_1       = c->hop_sel_1;
        ble->con_hop_inc         = c->hop_inc;
        ble->con_prio            = c->current_prio;
        ble->con_state           = BTBLE_LPFW_CON_STATE_WAIT_NEXT_PROG;
        ble->con_proged_in_lpfw   = 0U;
        ble->con_rx_first_err    = 0U;
        ble->con_rx_anchor_valid = 0U;
        ble->con_early_us        = 0U;
        ble->con_wake_cause      = 0U;
        ble->con_out_next_ts     = 0U;
        ble->con_out_rx_desc_off = 0U;
        ble->con_events_run      = 0U;
        ble->con_events_synced   = 0U;
        ble->con_last_rxstat     = 0U;
        ble->con_last_rxphce     = 0U;
        /* Preserve RX ppm history across APP/LPFW handoffs. */
        memset(ble->con_dbg, 0, sizeof(ble->con_dbg));
        memset(ble->con_elog, 0, sizeof(ble->con_elog));
        ble->con_sync_evt_cnt    = c->last_sync_evt_cnt;
        ble->con_anchor_ts       = c->anchor_ts;
        ble->con_retry_max       = 4U;
        ble->con_retries         = 0U;
        ble->con_rsvd1           = 0U;
        ble->con_chmap_instant   = c->instant;
        ble->con_chmap_pending   = c->instant_type == 2U && !c->instant_done;
        ble->con_chmap_rsvd      = 0U;
        ble->con_chmap_accept    = c->chmap_accept;
        ble->con_rx_encrypted    = c->encrypted;
        ble->con_chmap_received  = 0U;
        ble->con_chmap_applied   = 0U;
        memset(ble->con_chmap_current, 0, sizeof(ble->con_chmap_current));
        memcpy(ble->con_chmap_expected, c->pending_chmap, sizeof(ble->con_chmap_expected));
        if (rx_ppm_state_valid) {
            ble->con_rx_ppm_rtc_hus = rx_ppm_state.rtc_hus;
            ble->con_rx_ppm_evt_cnt = rx_ppm_state.evt_cnt;
            ble->con_rx_ppm_interval = rx_ppm_state.interval;
            ble->con_rx_ppm_rate = rx_ppm_state.rate;
            ble->con_rx_ppm_valid = rx_ppm_state.valid;
            ble->con_rx_ppm = rx_ppm_state.ppm;
        }
        ble->magic = LP_FW_BLE_PARA_MAGIC;
        return 0;
    }


    if (info->adv.adv_pdu_len < 6U) {
        tickless_debugf("[BLE_LP][para] invalid advertising PDU length=%u", info->adv.adv_pdu_len);
        return -6;
    }

    const btble_controller_directed_status_t *directed = &info->adv.directed;
    if (directed->generation) {
        if (directed->owner != BTBLE_DIR_PREPARED || directed->state != BTBLE_DIR_IDLE ||
            directed_ctx.prepared_generation != directed->generation || directed_ctx.window_us != directed->window_us ||
            !bl_dir_config_valid(directed_ctx.period_us, directed_ctx.window_us)) {
            return -8;
        }
        ble->directed_generation = directed->generation;
        ble->directed_period_us = directed_ctx.period_us;
        ble->directed_window_us = directed_ctx.window_us;
        ble->directed_next_rtc_us = directed_ctx.next_rtc_us;
        ble->directed_windows = directed->windows;
        ble->directed_missed = directed->missed;
        ble->directed_owner = BTBLE_DIR_PREPARED;
        ble->directed_maintenance_hs = info->adv.maintenance_hs;
        ble->directed_maintenance_hus = info->adv.maintenance_hus;
        ble->directed_maintenance_valid = info->adv.maintenance_valid;
        ble->directed_hw_uncertain = 0U;
        ble->directed_result = 0;
    }
    ble->ble_activity_state = LP_FW_BLE_ST_ADV;
    /* Only APP-owned input fields are reset. LPFW diagnostic output survives. */
    ble->version = LP_FW_BLE_PARA_VERSION;
    ble->cs_off = info->adv.cs_off;
    ble->tx0_off = info->adv.tx0_off;
    ble->tx1_off = info->adv.tx1_off;
    ble->adv_data_off = info->adv.adv_data_off;
    ble->adv_pdu_len = info->adv.adv_pdu_len;
    ble->adv_data_len = (uint8_t)(info->adv.adv_pdu_len - 6U);
    ble->rx_desc_off = info->rx_desc_off;
    ble->rx_data_off = info->rx_data_off;
    ble->rx_data_len = info->rx_data_len;
    ble->adv_interval_min = info->adv.adv_interval;

    // if (info->adv.next_hs > ble->adv_sched_next_hs) {
    ble->adv_sched_next_hs = info->adv.next_hs;
    ble->adv_sched_next_hus = info->adv.next_hus;
    // }
    ble->adv_sched_delta_hs = 0U;
    ble->saved_blecore_addr = (uint32_t)(uintptr_t)info->saved_blecore;
    ble->saved_ipcore_addr = (uint32_t)(uintptr_t)info->saved_ipcore;
    ble->saved_blecore_count = info->saved_blecore_count;
    ble->saved_ipcore_count = info->saved_ipcore_count;
    ble->consecutive_no_adv = 0U;

    ble->dfe_mode = ((*(volatile uint32_t *)0x20004640) >> 28) & 7;

    ble->magic = LP_FW_BLE_PARA_MAGIC;

    tickless_debugf(
        "[BLE_LP][para] cs=0x%04x tx0=0x%04x tx1=0x%04x adv=0x%04x/%u intv=%u rx=0x%04x/0x%04x/%u ble=0x%08lx/%u ip=0x%08lx/%u",
        ble->cs_off, ble->tx0_off, ble->tx1_off, ble->adv_data_off, ble->adv_pdu_len, ble->adv_interval_min,
        ble->rx_desc_off, ble->rx_data_off, ble->rx_data_len, (unsigned long)ble->saved_blecore_addr,
        ble->saved_blecore_count, (unsigned long)ble->saved_ipcore_addr, ble->saved_ipcore_count);

    return 0;
}

static bool ble_lp_controller_wake_publish(uint64_t start_rtc_cnt, uint32_t sleep_cycles)
{
    const lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;
    uint64_t sleep_us = BL_PDS_CNT_TO_US((uint64_t)sleep_cycles);
    uint64_t rtc_sleep_us;
    uint64_t target_rtc_us;
    uint32_t wake_lead_us = BL_LP_BLE_MAINTENANCE_LEAD_US;
    int32_t ppm = 0;

    if (ble->directed_generation) {
        uint64_t rtc_now_cnt = 0U;
        uint64_t rtc_now_us;
        uint64_t target_us = ble->directed_next_rtc_us;
        uint64_t wake_us;
        uint32_t wake_lead_us = BL_DIR_LEAD_US + BL_LP_BLE_MAINTENANCE_LEAD_US +
                                iot2lp_para->wake_sched.mcu_init_lead_us;

        /* A parked directed activity has no native controller deadline.  Use
         * the retained directed phase as the first LPFW wake target instead
         * of the ordinary controller sleep result (which can extend to the
         * APP tick timeout). */
        HBN_Get_RTC_Timer_Val((uint32_t *)&rtc_now_cnt, (uint32_t *)&rtc_now_cnt + 1);
        rtc_now_us = BL_PDS_CNT_TO_US(rtc_now_cnt);
        if (target_us <= rtc_now_us) target_us = rtc_now_us + 1000U;
        sleep_us = target_us - rtc_now_us;
        wake_us = sleep_us > wake_lead_us ? sleep_us - wake_lead_us : 0U;
        rtc_sleep_us = sleep_us;
        target_rtc_us = target_us;
        lpfw_cfg.ble_pds_sleep_us = wake_us > UINT32_MAX ? UINT32_MAX : (uint32_t)wake_us;
        /* LPFW must enter before the directed phase guard so its BLE
         * initialization and exchange-table programming complete before the
         * reserved event. */
        bl_lp_sched_publish(2, BL_DIR_LEAD_US + BL_LP_BLE_MAINTENANCE_LEAD_US,
                            ble->directed_window_us + 10000U, target_rtc_us);
        tickless_debugf("[BLE_LP][directed_handoff] next=%llu now=%llu sleep_us=%llu",
                        (unsigned long long)ble->directed_next_rtc_us,
                        (unsigned long long)rtc_now_us,
                        (unsigned long long)sleep_us);
        return true;
    }

    /* Controller returns nominal 32768-Hz cycles converted from its 40-MHz
     * sleep duration. Only the duration needs RX ppm; the RTC epoch is already
     * in the RTC domain. Advertising keeps its existing nominal conversion. */
    if (ble->ble_activity_state == LP_FW_BLE_ST_CONN && ble->con_rx_ppm_valid &&
        ble->con_rx_ppm > -1000000 && ble->con_rx_ppm < 1000000) {
        ppm = ble->con_rx_ppm;
    }
    rtc_sleep_us = (sleep_us * (uint64_t)(1000000LL + ppm) + 500000U) / 1000000U;
    target_rtc_us = BL_PDS_CNT_TO_US(start_rtc_cnt) + rtc_sleep_us;
    uint64_t now_us = BL_PDS_CNT_TO_US(bflb_rtc_get_time(NULL));
    if (ble->wakeup_app) {
        const uint32_t app_return_lead_us = 9000U;
        const uint32_t entry_guard_us = 2000U;

        wake_lead_us += app_return_lead_us;
        /* Leave time for APP entry work and the minimum hardware PDS interval. */
        if (target_rtc_us <= now_us + wake_lead_us + iot2lp_para->wake_sched.mcu_init_lead_us +
                                 entry_guard_us + BL_PDS_CNT_TO_US(PDS_WARMUP_LATENCY_CNT + 2U)) {
            return false;
        }
    }

    /* Keep short BLE windows in the APP before publishing the LPFW schedule. */
    if (target_rtc_us <= now_us + wake_lead_us + iot2lp_para->wake_sched.mcu_init_lead_us + LPFW_BLE_MIN_PDS_US) {
        return false;
    }

    lpfw_cfg.ble_pds_sleep_us = (uint32_t)sleep_us;
    bl_lp_sched_publish(2, wake_lead_us, 10000, target_rtc_us);
    if (ble->wakeup_app) {
        iot2lp_para->wake_sched.ble_sched.flags |= LPFW_RTC_SCHED_APP_RETURN;
    }
    tickless_debugf("[BLE_LP][handoff_sleep] cycles=%lu ppm=%ld sleep_us=%llu rtc_sleep_us=%llu target_rtc_us=%llu",
                    (unsigned long)sleep_cycles, (long)ppm, (unsigned long long)sleep_us,
                    (unsigned long long)rtc_sleep_us, (unsigned long long)target_rtc_us);
    return true;
}

static void ble_lp_controller_wake(bool *controller_sleeping)
{
    if (*controller_sleeping) {
        btble_controller_sleep_restore();
        *controller_sleeping = false;
    }
}

static void ble_lp_controller_sleep_abort(bool *controller_sleeping)
{
    ble_lp_controller_wake(controller_sleeping);
    btble_controller_directed_status_t status;
    btble_controller_directed_status_get(&status);
    /* A failed LPFW window stays reserved for controller recovery. */
    if (status.state != BTBLE_DIR_STOPPING &&
        (status.owner == BTBLE_DIR_PREPARED || status.owner == BTBLE_DIR_LP)) {
        /* No LPFW execution took place. Remove the parked reservation before
         * publishing APP ownership; the callback only wakes the blocked task. */
        btble_controller_directed_return(status.generation, status.windows, status.missed, 0);
    }
}

#endif /* TICKLESS_BLE_LPFW */

/* Define the function that is called by portSUPPRESS_TICKS_AND_SLEEP(). */
void vApplicationSleep(TickType_t xExpectedIdleTime)
{
    eSleepModeStatus eSleepStatus;
    int32_t real_rtc_tick = 0;
    int connected, wake_reason;
    bool wifi_connected;
    bool is_ready = true;
#if defined(CFG_BLE_ENABLE) && defined(BL618DG)
    extern uint32_t rw_main_task_hdl;
#endif
#if defined(TICKLESS_BLE_LPFW)
    uint64_t ble_sleep_pre_rtc_cnt = 0U;
    int32_t ble_sleep_pds_timer = 0;
    bool ble_controller_sleeping = false;
#endif
    if (unlikely(!enable_tickless)) {
        __WFI();
        return;
    }

    /* Keep IRQs masked when FreeRTOS APIs enter and exit nested critical sections. */
    taskENTER_CRITICAL();

#if defined(CFG_BLE_ENABLE) && defined(BL618DG) && !defined(CONFIG_BLE_PDS)
    /* An initialized controller cannot hand its activity to LPFW without BLE PDS. */
    if (rw_main_task_hdl != 0) {
        goto sleep_wait;
    }
#endif

    ulLowPowerTimeEnterFunction = bflb_rtc_get_time(NULL);

    /* Ensure it is still ok to enter the sleep mode. */
    eSleepStatus = eTaskConfirmSleepModeStatus();

    if (unlikely(eSleepStatus == eAbortSleep)) {
        /* A task has been moved out of the Blocked state since this macro was
         * executed, or a context siwth is being held pending.  Do not enter a
         * sleep state.  Restart the tick and exit the critical section. */
        /* fixup mtimecmp */
        tickless_debugf("Sleep Abort!, reason: %d", debug_abort_tickless);
        goto sleep_exit;
    }

    /* check wifi connected whether or not */
    connected = wifi_mgmr_sta_get_bssid(lpfw_cfg.bssid);
    wifi_connected = (connected == 0);

    if (wifi_connected) {
        // tickless_debugf("bssid: %02X:%02X:%02X:%02X:%02X:%02X\r\n", lpfw_cfg.bssid[0], lpfw_cfg.bssid[1],
        //                 lpfw_cfg.bssid[2], lpfw_cfg.bssid[3], lpfw_cfg.bssid[4], lpfw_cfg.bssid[5]);
        lpfw_cfg.tim_wakeup_en = 1;
    } else {
        lpfw_cfg.tim_wakeup_en = 0;
    }

    is_ready = check_system_ready_for_LowPower(wifi_connected);
    if (is_ready == false) {
#if defined(TICKLESS_BLE_LPFW)
        ble_lp_controller_sleep_abort(&ble_controller_sleeping);
#endif
        goto sleep_exit;
    }

#if defined(TICKLESS_BLE_LPFW)
    if (!directed_allow_sleep()) {
        /* Let the directed task run immediately if we woke it while the
         * scheduler was suspended. Otherwise wait for an IRQ. */
        if (eTaskConfirmSleepModeStatus() == eAbortSleep) {
            goto sleep_exit;
        }
        goto sleep_wait;
    }

extern void btblecontroller_rc32k_xtal_count_trigger(void);
extern uint16_t btblecontroller_rc32k_xtal_count_wait_result(void);
    lpfw_cfg.ble_wakeup_en = 0U;
    lpfw_cfg.ble_pds_sleep_us = 0U;
    if (likely(rw_main_task_hdl != 0)) {
        uint16_t b_rc32k_trim_result;
        btblecontroller_rc32k_xtal_count_trigger();
        b_rc32k_trim_result = btblecontroller_rc32k_xtal_count_wait_result();
        b_rc32k_trim_result = b_rc32k_trim_result;
        tickless_debugf("[RC32K_K][test] wait_result=%u\r\n", b_rc32k_trim_result);

        HBN_Get_RTC_Timer_Val((uint32_t *)&ble_sleep_pre_rtc_cnt, (uint32_t *)&ble_sleep_pre_rtc_cnt + 1);
        ble_sleep_pds_timer = btble_controller_sleep(0);
        if (ble_sleep_pds_timer < 0) {
            ble_lp_controller_sleep_abort(&ble_controller_sleeping);
            goto sleep_wait;
        }
        ble_controller_sleeping = true;

        if (ble_sleep_pds_timer == 0) {
            btble_controller_directed_status_t status;
            btble_controller_directed_status_get(&status);
            if (status.owner == BTBLE_DIR_PREPARED) {
                ble_lp_controller_sleep_abort(&ble_controller_sleeping);
                goto sleep_exit;
            }
            bl_lp_ble_parameter_invalidate();
            tickless_debugf("BLE has no wakeup deadline");
        } else {
            int ble_para_ret = bl_lp_prepare_ble_parameter_before_sleep();
            if (ble_para_ret != 0) {
                tickless_debugf("[TIME] ble_parameter prepare ret=%d, abort this sleep", ble_para_ret);
                ble_lp_controller_sleep_abort(&ble_controller_sleeping);
                goto sleep_wait;
            }

            if (!ble_lp_controller_wake_publish(ble_sleep_pre_rtc_cnt, (uint32_t)ble_sleep_pds_timer)) {
                ble_lp_controller_sleep_abort(&ble_controller_sleeping);
                goto sleep_wait;
            }
            lpfw_cfg.ble_wakeup_en = 1;
            tickless_debugf("ble sleep duration: %d", lpfw_cfg.ble_pds_sleep_us);
        }
    }
#endif

    if (unlikely(eSleepStatus == eNoTasksWaitingTimeout)) {
        lpfw_cfg.rtc_wakeup_cmp_cnt = 0;
        if (wifi_connected) {
            lpfw_cfg.tim_wakeup_en = 1;
            lpfw_cfg.rtc_timeout_us = 0;
        } else {
            lpfw_cfg.tim_wakeup_en = 0;
            lpfw_cfg.rtc_timeout_us = (60 * 1000 - pds_wakeup_overhead) * 1000;
        }
    } else {
        lpfw_cfg.rtc_wakeup_cmp_cnt = 0;
        lpfw_cfg.rtc_timeout_us = (xExpectedIdleTime - pds_wakeup_overhead) * 1000;
    }


    macswl_regs_save_ops();

    bl_lpfw_ram_load();
    lpfw_cfg.lpfw_copy = 0;
    lpfw_cfg.lpfw_verify = 0;
    lpfw_cfg.rtc_wakeup_cmp_cnt = 0;
    lpfw_cfg.mtimer_timeout_mini_us = 4500;
    lpfw_cfg.mtimer_timeout_max_us = 12000;
    lpfw_cfg.dtim_num = lpfw_cfg.dtim_origin;

#if defined(TICKLESS_BLE_LPFW)
    if (!directed_allow_sleep()) {
        ble_lp_controller_sleep_abort(&ble_controller_sleeping);
        goto sleep_wait;
    }
#endif

    /* Recheck after the early screening in case ringbuffer data arrives during the setup window. */
    if (!tickless_ringbuffer_is_empty()) {
#if defined(TICKLESS_BLE_LPFW)
        ble_lp_controller_sleep_abort(&ble_controller_sleeping);
#endif
        goto sleep_wait;
    }

    lpfw_cfg.wifi_rx_buff = export_get_rx_buffer1_addr();
#if defined(TICKLESS_BLE_LPFW)
    lp_fw_ble_para_t *directed_ble = iot2lp_para->ble_parameter;
    if (directed_ble->directed_generation) {
        if (!lpfw_cfg.ble_wakeup_en ||
            btble_controller_directed_owner_set(BTBLE_DIR_PREPARED, BTBLE_DIR_LP)) {
            ble_lp_controller_sleep_abort(&ble_controller_sleeping);
            goto sleep_exit;
        }
        directed_ble->directed_owner = BTBLE_DIR_LP;
        __asm volatile("fence rw, rw" ::: "memory");
    }
#endif
    int ret = bl_lp_fw_enter(&lpfw_cfg);
    if (ret < 0) {
        tickless_debugf("Sleep Abort! bl_lp_fw_enter ret=%d", ret);
#if defined(TICKLESS_BLE_LPFW)
        ble_lp_controller_sleep_abort(&ble_controller_sleeping);
#endif
        goto sleep_exit;
    }

    ulLowPowerTimeAfterSleep = bflb_rtc_get_time(NULL);
    real_rtc_tick = (int32_t)rtc_diff_to_tick(ulLowPowerTimeEnterFunction, ulLowPowerTimeAfterSleep);
    wake_reason = bl_lp_get_wake_reason();

    if (likely(wake_reason & LPFW_WAKEUP_TIME_OUT)) {
        int32_t real_tick_delta = real_rtc_tick - (lpfw_cfg.rtc_timeout_us / 1000);
        pds_wakeup_overhead = real_tick_delta;
        vTaskStepTick(xExpectedIdleTime);
    } else {
        vTaskStepTick(likely(real_rtc_tick <= xExpectedIdleTime) ? real_rtc_tick : xExpectedIdleTime);
    }

#if defined(TICKLESS_BLE_LPFW)
    lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;
    if (ble->directed_generation) {
        ble_lp_controller_wake(&ble_controller_sleeping);
    }
    if (ble->directed_generation && ble->directed_hw_uncertain) {
        /* LPFW returned without a reliable window completion. Keep resources quarantined and prevent
         * further sleep/programming until controller reset; never fake IDLE. */
        enable_tickless = 0;
        btble_controller_directed_return(ble->directed_generation, ble->directed_windows,
                               ble->directed_missed, BTBLE_DIR_HW_UNCERTAIN);
        printf("BLE directed window failed (%d); controller reset required\r\n", (int)ble->directed_result);
    } else if (ble->directed_generation) {
        int result = ble->ble_activity_state == LP_FW_BLE_ST_RX_CONN_IND ?
                     BTBLE_DIR_CONNECTED_RESULT : ble->directed_result;
        /* Removing the reservation can sample the BLE clock before the next radio deadline. */
        if (!ble->lpfw_ble_awake) {
            btble_controller_directed_request_wakeup();
        }
        btble_controller_directed_return(ble->directed_generation, ble->directed_windows,
                               ble->directed_missed, result);
        ble->directed_owner = BTBLE_DIR_APP;
    }

    /* Bring LPFW's updated sample back before BLE IRQs are restored. */
    if (ble->ble_activity_state == LP_FW_BLE_ST_CONN) {
        const btble_controller_lp_fw_info_t *info = btble_controller_get_lp_fw_info();
        btblecontroller_lp_rx_ppm_state_t rx_ppm_state = {
            .rtc_hus = ble->con_rx_ppm_rtc_hus,
            .evt_cnt = ble->con_rx_ppm_evt_cnt,
            .interval = ble->con_rx_ppm_interval,
            .rate = ble->con_rx_ppm_rate,
            .valid = ble->con_rx_ppm_valid,
            .ppm = ble->con_rx_ppm,
        };

        if (info != NULL && info->state == BTBLE_ST_CONN &&
            info->con.interval == rx_ppm_state.interval && info->con.rx_rate == rx_ppm_state.rate) {
            btblecontroller_lp_rx_ppm_state_import(info->con.link_id, &rx_ppm_state);
        }
    }
    ble_lp_controller_sleep_abort(&ble_controller_sleeping);

    if (!ble->directed_hw_uncertain && (ble->ble_activity_state == LP_FW_BLE_ST_ADV ||
        ble->ble_activity_state == LP_FW_BLE_ST_RX_CONN_IND)) {
        btble_controller_lp_fw_activity_t restore = {
            .state = ble->ble_activity_state,
            .next_hs = ble->adv_sched_next_hs,
            .next_hus = ble->adv_sched_next_hus,
            .conn_ind_rx_desc_addr = ble->conn_ind_rx_desc_off,
            .con_rx_desc_addr = ble->rx_desc_off,
            .sleep_duration = ble->sleep_duration,
            .lpfw_ble_awake = !!ble->lpfw_ble_awake,
        };
        int ret = btble_controller_lp_fw_activity_restore(&restore);
        if (ret != 0) {
            tickless_debugf("[BLE_LP][restore] activity state=%u ret=%d", restore.state, ret);
        }
    }else if (ble->ble_activity_state == LP_FW_BLE_ST_CONN) {
            btble_controller_lp_fw_activity_t restore = {
            .state                 = BTBLE_ST_CONN,
            .con_state             = ble->con_state,
            .next_hs               = 0U,
            .next_hus              = 0U,
            .conn_ind_rx_desc_addr = 0U,
            .con_proged_in_lpfw     = ble->con_proged_in_lpfw,
            .sleep_duration        = ble->sleep_duration,
            .lpfw_ble_awake        = ble->lpfw_ble_awake != 0U,
            .con_wake_cause        = ble->con_wake_cause,
            .con_evt_cnt           = ble->con_evt_cnt,
            .con_evt_inc           = ble->con_evt_inc,
            .con_next_ts           = ble->con_out_next_ts,
            .con_next_bit_off      = ble->con_out_next_bit_off,
            .con_prog_hs           = ble->con_prog_hs,
            .con_prog_hus          = ble->con_prog_hus,
            .con_last_sync_ts      = ble->con_last_sync_ts,
            .con_last_sync_bit_off = ble->con_last_sync_bit_off,
            .last_sync_evt_cnt     = ble->con_sync_evt_cnt,
            .con_anchor_ts         = ble->con_anchor_ts,
            .con_last_crc_ok_ts    = ble->con_last_crc_ok_ts,
            .con_last_cs_ch_idx    = ble->con_last_cs_ch_idx,
            .con_rx_desc_addr      = ble->rx_desc_off,
            .con_chmap_received    = ble->con_chmap_received,
            .con_chmap_applied     = ble->con_chmap_applied,
            .con_chmap_pending     = ble->con_chmap_pending,
            .con_chmap_current     = {ble->con_chmap_current[0],
                                      ble->con_chmap_current[1],
                                      ble->con_chmap_current[2]},
            .con_rx_synced         = ble->con_rx_anchor_valid != 0U,
            .con_rx_first_err      = ble->con_rx_first_err != 0U,
            .con_rx_no_latency     = ble->con_latency_applied == 0U,
            .con_chmap_instant     = ble->con_chmap_instant,
            .con_chmap             = {ble->con_chmap_expected[0],
                                      ble->con_chmap_expected[1],
                                      ble->con_chmap_expected[2]},
        };
        int ret = btble_controller_lp_fw_activity_restore(&restore);
        if (ret != 0) {
            tickless_debugf("[BLE_LP][restore] activity state=%u ret=%d", restore.state, ret);
        }
    }
    directed_resume(ble);
#endif

    if (wake_reason & LPFW_WAKEUP_TIME_OUT) {
        tickless_debugf("wakeup TIMEOUT\r\n");
    } else if (wake_reason & LPFW_WAKEUP_WIFI) {
        tickless_debugf("wakeup WIFI\r\n");
    } else if (wake_reason & LPFW_WAKEUP_WIFI_BROADCAST) {
        tickless_debugf("wakeup BROADCAST\r\n");
    } else if (wake_reason & LPFW_WAKEUP_AP_LOSS) {
        tickless_debugf("wakeup APLOSS\r\n");
    } else if (wake_reason & LPFW_WAKEUP_WIFI_SCHED_ABORT) {
        tickless_debugf("wakeup WIFI_SCHED_ABORT\r\n");
    } else if (wake_reason & LPFW_WAKEUP_IO) {
        tickless_debugf("wakeup IO\r\n");
    } else {
        tickless_debugf("wakeup OTHERS.\r\n");
    }

    tickless_debugf("E:%ld, R:%ld, O:%ld W:0x%lx", xExpectedIdleTime, real_rtc_tick,
                    pds_wakeup_overhead, wake_reason);

    /* resume wifi task must followed by vTaskStepTick */
    bl_pm_resume_wifi(1);

    tickless_debugf("wifi resume done!");

    /* Call user init callback */
    bl_lp_call_user_after_exit();

    bflb_irq_enable(MSOFT_IRQn);
    bflb_irq_enable(WIFI_IRQn);

    goto sleep_exit;

sleep_wait:
    __WFI();
sleep_exit:
    taskEXIT_CRITICAL();
}
