#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "mm.h"

#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>

#include "bl_fw_api.h"
#include "wifi_mgmr_ext.h"
#include "wifi_mgmr.h"

#include "bflb_irq.h"
#include "bflb_mtimer.h"
#include "board.h"
#include "bl_lp.h"
#if defined(BL618DG)
#include "bl618dg_pm.h"
#include "bl618dg_glb.h"
#include "bl618dg_hbn.h"
#else
#include "bl616_pm.h"
#include "bl616_glb.h"
#include "bl616_glb_gpio.h"
#include "bl616_hbn.h"
#endif
#include "bflb_uart.h"
#include "bflb_gpio.h"
#include "bflb_clock.h"
#include "bflb_rtc.h"
#include "shell.h"
#include "pm_manager.h"
#include "pm_helper_cli.h"

#if defined(BL618DG) && defined(CFG_BLE_ENABLE) && defined(CONFIG_BLE_PDS)
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "queue.h"
#include "semphr.h"
#include "bluetooth.h"
#include "conn.h"
#include "btble_lib_api.h"
#include "bl618dg_ble_directed.h"
#include "tickless_hook.h"

#define DIR_APP_SCHEDULE_LEAD_US 5000U
#define DIR_APP_WAKE_LEAD_US     (2U * DIR_APP_SCHEDULE_LEAD_US)
#define DIR_APP_MAX_LATE_US      20000U

/* The queue orders user operations. Notifications only wake this task; the
 * controller status and correlated completion slot retain the actual result. */
enum { DIR_START, DIR_STOP, DIR_PREPARE };
typedef struct {
    uint32_t seq, generation, period_us, window_us;
    uint8_t op;
    bt_addr_le_t peer;
    SemaphoreHandle_t done;
    int *result;
} directed_command_t;
static QueueHandle_t directed_queue;
static TaskHandle_t directed_task_handle;
static uint32_t directed_seq, directed_generation, directed_missed;
static volatile uint32_t directed_ack_seq;
static volatile uint32_t directed_skipped;
static volatile int directed_ack_result, directed_fault;
static struct bt_conn *directed_conn;
static struct tickless_ble_schedule directed_schedule;
static uint32_t directed_prepared_generation;
static volatile uint32_t directed_sleep_generation;

static uint64_t directed_rtc_us(void)
{
    uint64_t count;
    HBN_Get_RTC_Timer_Val((uint32_t *)&count, (uint32_t *)&count + 1);
    return BL_PDS_CNT_TO_US(count);
}

static uint32_t directed_next_seq(void)
{
    uint32_t seq;
    taskENTER_CRITICAL();
    if (++directed_seq == 0U) ++directed_seq;
    seq = directed_seq;
    taskEXIT_CRITICAL();
    return seq;
}

static void directed_notify(uint32_t generation, uint32_t seq, int result, void *arg)
{
    BaseType_t wake = pdFALSE;
    uintptr_t flags = bflb_irq_save();
    (void)arg;
    if (generation == directed_generation) {
        if (seq) {
            directed_ack_result = result;
            directed_ack_seq = seq;
        } else if (result == BTBLE_DIR_WINDOW_SKIPPED) {
            directed_skipped++;
        } else if (result < 0) {
            /* The controller quarantines the activity. Report the LPFW cause to the application. */
            const lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;
            if (result == BTBLE_DIR_HW_UNCERTAIN && ble && ble->directed_generation == generation &&
                ble->directed_hw_uncertain && ble->directed_result < 0) {
                result = ble->directed_result;
            }
            directed_fault = result;
        }
        /* This port's FromISR API does not mask IRQs itself. Also use it for
         * PM's scheduler-suspended path so readiness is deferred until resume. */
        xTaskNotifyFromISR(directed_task_handle, 1U, eSetBits, &wake);
    }
    bflb_irq_restore(flags);
    if (xPortIsInsideInterrupt()) {
        portYIELD_FROM_ISR(wake);
    } else if (wake && (flags & 8U)) {
        /* portYIELD_FROM_ISR directly changes pxCurrentTCB on this port and
         * cannot be called from controller task context. Use an actual trap. */
        taskYIELD();
    }
}

static void directed_command_complete(directed_command_t *command, int result)
{
    if (command->done) {
        *command->result = result;
        xSemaphoreGive(command->done);
    } else if (result < 0) {
        printf("directed prepare seq=%lu failed: %d\r\n", (unsigned long)command->seq, result);
    }
}

static int directed_controller_request(uint8_t op, uint32_t seq, uint64_t next)
{
    btble_controller_directed_request_t request = {
        .op = op, .seq = seq, .generation = directed_generation,
        .missed = directed_missed, .done = directed_notify,
    };
    if (op == BTBLE_DIR_WINDOW || op == BTBLE_DIR_PREPARE) {
        uint64_t rtc = directed_rtc_us();
        uint32_t hs;
        uint16_t hus;
        btble_controller_directed_time_get(&hs, &hus);
        if (bl_dir_target(next, rtc, hs, hus,
                          iot2lp_para->rc32k_trim_parameter->rtc32k_error_ppm,
                          &request.hs, &request.hus)) return -ERANGE;
    }
    return btble_controller_directed_request(&request) ? -EBUSY : 0;
}

static void directed_host_finish(bool connected)
{
    struct bt_conn *conn = directed_conn;
    directed_conn = NULL;
    if (connected) {
        pm_disable_tickless();
        directed_sleep_generation = 0;
    }
    if (conn) {
        if (!connected) {
            /* HCI disable already completed. Cancel the Host's pending link. */
            (void)bt_conn_disconnect(conn, BT_HCI_ERR_LOCALHOST_TERM_CONN);
        }
        bt_conn_unref(conn);
    }
}

static int directed_host_stop(void)
{
    int ret = bt_le_adv_stop();
    btble_controller_directed_status_t status;
    btble_controller_directed_status_get(&status);
    if (status.state == BTBLE_DIR_CONNECTED || (!ret && !status.owner)) {
        directed_host_finish(status.state == BTBLE_DIR_CONNECTED);
        return status.state == BTBLE_DIR_CONNECTED ? BTBLE_DIR_CONNECTED_RESULT : 0;
    }
    return ret ? ret : -EBUSY;
}

static int directed_host_start(const directed_command_t *command)
{
    struct bt_conn *existing = bt_conn_lookup_addr_le(BT_ID_DEFAULT, &command->peer);
    if (existing) {
        bt_conn_unref(existing);
        return -EBUSY;
    }

    int ret = btble_controller_directed_arm(command->generation, command->window_us,
                                command->peer.a.val, command->peer.type);
    if (ret) {
        return -EBUSY;
    }
    directed_conn = bt_conn_create_slave_le(&command->peer, BT_LE_ADV_CONN_DIR);
    btble_controller_directed_disarm(command->generation);

    btble_controller_directed_status_t status;
    btble_controller_directed_status_get(&status);
    if (directed_conn && status.owner == BTBLE_DIR_APP &&
        status.generation == command->generation) {
        return 0;
    }
    if (directed_conn) {
        (void)bt_le_adv_stop();
    } else {
        /* The legacy Host can retain its pending reference after enable fails. */
        directed_conn = bt_conn_lookup_addr_le(BT_ID_DEFAULT, &command->peer);
    }
    directed_host_finish(false);
    return -EIO;
}

static bool directed_get_sleep_schedule(uint32_t generation, struct tickless_ble_schedule *schedule)
{
    if (generation != directed_prepared_generation) {
        return false;
    }
    *schedule = directed_schedule;
    return true;
}

static bool directed_resume(void *arg)
{
    const lp_fw_ble_para_t *ble = iot2lp_para->ble_parameter;
    (void)arg;
    if (directed_prepared_generation && ble->directed_generation == directed_prepared_generation) {
        directed_schedule.next_rtc_us = ble->directed_next_rtc_us;
        directed_missed = ble->directed_missed;
    }
    return true;
}

static TickType_t directed_wait_ticks(uint64_t us)
{
    uint64_t ticks = (us * configTICK_RATE_HZ + 999999U) / 1000000U;
    if (!ticks) ticks = 1;
    return ticks >= portMAX_DELAY ? portMAX_DELAY - 1U : (TickType_t)ticks;
}

/* Idle can run during an APP window but fail to run in the gap after it.
 * Remember the request so the task can prepare on the controller's EOF. */
static bool directed_allow_sleep(void *arg)
{
    btble_controller_directed_status_t status;
    BaseType_t wake = pdFALSE;
    (void)arg;
    btble_controller_directed_status_get(&status);
    if (!status.owner || status.state == BTBLE_DIR_CONNECTED) return true;
    if (status.owner == BTBLE_DIR_PREPARED && status.state == BTBLE_DIR_IDLE)
        return directed_prepared_generation == status.generation;
    if (status.owner == BTBLE_DIR_APP && directed_sleep_generation != status.generation) {
        directed_sleep_generation = status.generation;
        xTaskNotifyFromISR(directed_task_handle, 1U, eSetBits, &wake);
    }
    return false;
}

static bool directed_take_command(directed_command_t *command, const btble_controller_directed_status_t *status)
{
    if (xQueueReceive(directed_queue, command, 0) == pdPASS) return true;
    if (directed_fault || status->owner != BTBLE_DIR_APP || status->state != BTBLE_DIR_IDLE ||
        directed_sleep_generation != status->generation ||
        directed_schedule.next_rtc_us <= directed_rtc_us() + BL_DIR_LEAD_US) return false;

    directed_sleep_generation = 0;
    *command = (directed_command_t){
        .op = DIR_PREPARE, .generation = status->generation, .seq = directed_next_seq(),
    };
    return true;
}

static void directed_task(void *arg)
{
    directed_command_t command = {0};
    btble_controller_directed_status_t status;
    uint32_t pending = 0, notification;
    uint8_t pending_op = 0;
    uint64_t watchdog = 0;
    uint64_t *next = &directed_schedule.next_rtc_us;
    bool frozen = false;
    bool prepare_retried = false;
    (void)arg;
    for (;;) {
        uintptr_t flags = bflb_irq_save();
        uint32_t skipped = directed_skipped;
        directed_skipped = 0U;
        bflb_irq_restore(flags);
        directed_missed += skipped;
        btble_controller_directed_status_get(&status);
        if (pending && directed_ack_seq == pending) {
            int result = directed_ack_result;
            pending = 0;
            if (result == BTBLE_DIR_CONNECTED_RESULT) directed_host_finish(true);
            if (pending_op == BTBLE_DIR_PREPARE) {
                prepare_retried = false;
                frozen = result == 0;
                directed_prepared_generation = frozen ? status.generation : 0;
            }
            if (pending_op != BTBLE_DIR_WINDOW) directed_command_complete(&command, result);
            if (result < 0) directed_fault = result;
            btble_controller_directed_status_get(&status);
        }
        if (status.state == BTBLE_DIR_CONNECTED && directed_conn) {
            directed_host_finish(true);
            frozen = true;
            btble_controller_directed_status_get(&status);
        }
        /* LLM still reports IDLE until it consumes a queued PREPARE. */
        if (status.state == BTBLE_DIR_CONNECTED ||
            (status.state == BTBLE_DIR_IDLE && !(pending && pending_op == BTBLE_DIR_PREPARE))) watchdog = 0;
        if (watchdog && directed_rtc_us() >= watchdog) {
            if (pending && pending_op == BTBLE_DIR_PREPARE && !prepare_retried &&
                btble_controller_directed_cancel_queued_prepare(status.generation, pending)) {
                /* As for an imminent APP window, defer preparation to the
                 * next idle hook. It rechecks ownership before entering PDS. */
                /* Bound queued messages if the controller stops consuming them. */
                prepare_retried = true;
                pending = 0;
                watchdog = 0;
                directed_sleep_generation = 0;
                directed_command_complete(&command, 0);
                continue;
            }
            if (pending && directed_ack_seq == pending) continue;
            directed_fault = -ETIMEDOUT;
            watchdog = 0;
            if (pending) {
                /* The abort has no confirmed EOF. Keep the request/resources
                 * live for a late completion or reset, but reply only once. */
                if (pending_op != BTBLE_DIR_WINDOW) directed_command_complete(&command, -ETIMEDOUT);
                command.done = NULL;
                pm_disable_tickless();
            }
        }
        if (pending && directed_fault) {
            directed_command_t rejected;
            while (xQueueReceive(directed_queue, &rejected, 0) == pdPASS)
                directed_command_complete(&rejected, directed_fault);
        }
        if (!pending && !status.owner && directed_conn) directed_host_finish(false);
        /* Restore/rollback updates owner and phase before notifying us. */
        if (frozen && status.owner == BTBLE_DIR_APP && status.state == BTBLE_DIR_IDLE && !pending) {
            directed_prepared_generation = 0;
            frozen = false;
        }
        if (!pending && directed_take_command(&command, &status)) {
            int ret = 0;
            if (command.op == DIR_START) {
                if (status.owner || directed_conn) ret = -EBUSY;
                else {
                    prepare_retried = false;
                    directed_generation = command.generation;
                    directed_fault = 0;
                    directed_missed = 0;
                    directed_prepared_generation = 0;
                    directed_sleep_generation = 0;
                    ret = directed_host_start(&command);
                    if (!ret) {
                        directed_schedule.period_us = command.period_us;
                        directed_schedule.window_us = command.window_us;
                        *next = directed_rtc_us() + 2U * BL_DIR_LEAD_US;
                        frozen = false;
                    }
                }
                directed_command_complete(&command, ret);
            } else if (command.generation != status.generation) {
                directed_command_complete(&command, -ESTALE);
            } else if (!status.owner || status.state == BTBLE_DIR_CONNECTED) {
                directed_command_complete(&command, status.state == BTBLE_DIR_CONNECTED ?
                                           BTBLE_DIR_CONNECTED_RESULT : 0);
            } else if (command.op == DIR_STOP) {
                ret = directed_host_stop();
                if (ret >= 0) {
                    directed_prepared_generation = 0;
                    directed_sleep_generation = 0;
                    directed_fault = 0;
                    frozen = true;
                }
                directed_command_complete(&command, ret);
            } else if (status.owner == BTBLE_DIR_PREPARED) {
                directed_command_complete(&command, 0);
            } else if (status.state == BTBLE_DIR_ACTIVE || *next <= directed_rtc_us() + BL_DIR_LEAD_US) {
                /* Let APP finish its current or imminent window before handing off. */
                if (!command.done) directed_sleep_generation = status.generation;
                directed_command_complete(&command, 0);
            } else {
                /* No new APP window may be submitted after accepting prepare. */
                pending_op = BTBLE_DIR_PREPARE;
                ret = directed_controller_request(pending_op, command.seq, *next);
                if (!ret) {
                    pending = command.seq;
                    watchdog = directed_rtc_us() + status.window_us + 20000U;
                } else directed_command_complete(&command, ret);
            }
            continue;
        }
        if (!pending && directed_fault && status.owner == BTBLE_DIR_APP &&
            status.state != BTBLE_DIR_STOPPING) {
            (void)directed_host_stop();
        }
        TickType_t wait = portMAX_DELAY;
        if (!pending && !frozen && !directed_fault && status.owner == BTBLE_DIR_APP &&
            status.state == BTBLE_DIR_IDLE) {
            uint64_t now = directed_rtc_us();
            /* APP may inherit an imminent window after a maintenance wake.
             * Keep the nominal phase and skip only windows too old to run. */
            if (now > *next && now - *next > DIR_APP_MAX_LATE_US) {
                uint64_t elapsed = now - *next - DIR_APP_MAX_LATE_US;
                uint64_t missed = 1U + (elapsed - 1U) / directed_schedule.period_us;
                *next += missed * directed_schedule.period_us;
                directed_missed += missed > UINT32_MAX ? UINT32_MAX : (uint32_t)missed;
            }
            /* Leave the gap after the previous window open for LPFW. */
            if (*next <= now + DIR_APP_WAKE_LEAD_US) {
                uint32_t seq = directed_next_seq();
                if (uxQueueMessagesWaiting(directed_queue)) continue;
                pending_op = BTBLE_DIR_WINDOW;
                uint64_t target = now + DIR_APP_SCHEDULE_LEAD_US;
                if (target < *next) target = *next;
                int ret = directed_controller_request(pending_op, seq, target);
                if (!ret) {
                    pending = seq;
                    watchdog = target + status.window_us + 20000U;
                    *next += directed_schedule.period_us;
                } else directed_fault = ret;
                continue;
            }
            wait = directed_wait_ticks(*next - now - DIR_APP_WAKE_LEAD_US);
        }
        if (watchdog) {
            uint64_t now = directed_rtc_us();
            TickType_t remaining = directed_wait_ticks(watchdog > now ? watchdog - now : 1U);
            if (remaining < wait) wait = remaining;
        }
        xTaskNotifyWait(0U, UINT32_MAX, &notification, wait);
    }
}

static int directed_submit(directed_command_t *command)
{
    int result;
    directed_command_t queued = *command;
    if (!directed_task_handle) return -ENODEV;
    queued.seq = directed_next_seq();
    queued.done = xSemaphoreCreateBinary();
    queued.result = &result;
    if (!queued.done) return -ENOMEM;
    if (xQueueSend(directed_queue, &queued, 0) != pdPASS) {
        vSemaphoreDelete(queued.done);
        return -EBUSY;
    }
    xTaskNotify(directed_task_handle, 1U, eSetBits);
    /* The stack result/semaphore remain valid through the matching completion. */
    xSemaphoreTake(queued.done, portMAX_DELAY);
    vSemaphoreDelete(queued.done);
    return result;
}

static int directed_prepare_sync(void)
{
    btble_controller_directed_status_t status;
    btble_controller_directed_status_get(&status);
    if (!status.owner || status.state == BTBLE_DIR_CONNECTED) return 0;
    directed_command_t command = { .op = DIR_PREPARE, .generation = status.generation };
    return directed_submit(&command);
}

static void cmd_ble_directed(int argc, char **argv)
{
    directed_command_t command = {0};
    btble_controller_directed_status_t status;
    btble_controller_directed_status_get(&status);
    if (argc == 2 && !strcmp(argv[1], "status")) {
        printf("directed gen=%lu owner=%u state=%u next=%llu windows=%lu missed=%lu fault=%d\r\n",
               (unsigned long)status.generation, status.owner, status.state, (unsigned long long)directed_schedule.next_rtc_us,
               (unsigned long)status.windows, (unsigned long)status.missed, directed_fault);
        return;
    }
    if (argc == 2 && !strcmp(argv[1], "stop")) {
        command.op = DIR_STOP;
        command.generation = status.generation;
    } else if ((argc == 4 || argc == 6) && !strcmp(argv[1], "start")) {
        command.op = DIR_START;
        if (bt_addr_le_from_str(argv[2], argv[3], &command.peer)) goto usage;
        command.period_us = 10000000U;
        command.window_us = 45000U;
        if (argc == 6) {
            char *end;
            unsigned long period = strtoul(argv[4], &end, 10);
            if (*end || period > BL_DIR_MAX_PERIOD_US / 1000U) goto usage;
            command.period_us = period * 1000U;
            unsigned long window = strtoul(argv[5], &end, 10);
            if (*end || window > 1280000U) goto usage;
            command.window_us = window;
        }
        if (!bl_dir_config_valid(command.period_us, command.window_us)) goto usage;
        /* Generation is distinct from operation sequence and never zero. */
        command.generation = directed_next_seq();
    } else goto usage;
    printf("directed result=%d\r\n", directed_submit(&command));
    return;
usage:
    printf("ble_directed start <peer> <public|random> [period_ms window_us] | stop | status\r\n");
}
SHELL_CMD_EXPORT_ALIAS(cmd_ble_directed, ble_directed, periodic directed advertising);
#endif

int pwr_info_clear(void)
{
#if defined(BL618DG)
    if (iot2lp_para->lp_info != NULL) {
        bl_lp_info_clear(iot2lp_para->lp_info);
    }
#else
    bl_lp_info_clear();
#endif

    return 0;
}

#define SLEEP_PDS_US   80
#define ACTIVE_LPFW_US 38000
#define ACTIVE_APP_US  57000

uint64_t pwr_info_get(void)
{
    bl_lp_info_t lp_info;
    bl_lp_info_get(&lp_info);

    printf("\r\nVirtual time: %llu us\r\n", bl_lp_get_virtual_us());
    printf("Power info dump:\r\n");
    printf("LPFW try recv bcn: %d, loss %d\r\n", lp_info.lpfw_recv_cnt, lp_info.lpfw_loss_cnt);
#if defined(BL618DG)
    printf("LPFW try ble adv: %u, loss %u\r\n", lp_info.ble_lpfw_adv_success_cnt, lp_info.ble_lpfw_adv_loss_cnt);
#endif
    printf("Total time %lldms\r\n", lp_info.time_total_us / 1000);
    printf("PDS sleep: %lldms\r\n", lp_info.sleep_pds_us / 1000);
    printf("LPFW active: %lldms\r\n", lp_info.active_lpfw_us / 1000);
    printf("APP active: %lldms\r\n", lp_info.active_app_us / 1000);

    uint64_t current = (lp_info.sleep_pds_us * SLEEP_PDS_US + lp_info.active_lpfw_us * ACTIVE_LPFW_US +
                        lp_info.active_app_us * ACTIVE_APP_US) /
                       lp_info.time_total_us;

    printf("Predict current: %llduA\r\n", current);

    return current;
}

static TimerHandle_t wakeup_timer;

static void timerCallback(TimerHandle_t timer)
{
    (void)timer;

    pm_disable_tickless();
#if defined(BL618DG) && defined(CFG_BLE_ENABLE) && defined(CONFIG_BLE_PDS)
    directed_sleep_generation = 0;
#endif
    pwr_info_get();
}

static int wl_ble_tickless_start(void *arg)
{
    (void)arg;
#if defined(BL618DG) && defined(CFG_BLE_ENABLE) && defined(CONFIG_BLE_PDS)
    int ret = directed_prepare_sync();
    if (ret) return ret;
#endif
    return pm_enable_tickless();
}

static int wl_ble_wakeup_timer_start(uint32_t timeout_ms, int broadcast, void *arg)
{
    TickType_t timer_period = pdMS_TO_TICKS(timeout_ms);

    (void)arg;
    if (timer_period == 0U) {
        printf("Wakeup timeout is shorter than one OS tick.\r\n");
        return -1;
    }

    if (wakeup_timer == NULL) {
        wakeup_timer = xTimerCreate("PwrTimer", timer_period, pdFALSE, NULL, timerCallback);
        if (wakeup_timer == NULL) {
            printf("Failed to create wakeup timer.\r\n");
            return -1;
        }
    }

    /* ChangePeriod starts or restarts this persistent one-shot timer. */
    if (xTimerChangePeriod(wakeup_timer, timer_period, portMAX_DELAY) != pdPASS) {
        printf("Failed to start wakeup timer.\r\n");
        return -1;
    }

    enable_multicast_broadcast = broadcast;
    lpfw_cfg.bcmc_dtim_mode = (uint8_t)broadcast;
    if (wl_ble_tickless_start(NULL) != 0) {
        (void)xTimerStop(wakeup_timer, 0);
        return -1;
    }
    pwr_info_clear();
    return 0;
}

int wl_ble_cmd_init(void)
{
    static const pm_helper_cli_cfg_t cfg = {
        .wakeup_timer_cb = wl_ble_wakeup_timer_start,
        .tickless_cb = wl_ble_tickless_start,
        .arp_target = PM_HELPER_CLI_ARP_GATEWAY,
        .arp_period_seconds = 55U,
    };

#if defined(BL618DG) && defined(CFG_BLE_ENABLE) && defined(CONFIG_BLE_PDS)
    directed_queue = xQueueCreate(8, sizeof(directed_command_t));
    if (!directed_queue) return -ENOMEM;
    if (xTaskCreate(directed_task, "ble_directed", 1536, NULL, 12,
                    &directed_task_handle) != pdPASS) {
        vQueueDelete(directed_queue);
        directed_queue = NULL;
        return -ENOMEM;
    }
    btble_controller_directed_callback_set(directed_notify, NULL);
    tickless_hooks_register(directed_allow_sleep, NULL, NULL, NULL, directed_resume, NULL);
    tickless_ble_schedule_register(directed_get_sleep_schedule);
#endif
    return pm_helper_cli_init(&cfg);
}
