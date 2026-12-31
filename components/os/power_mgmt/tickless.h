#ifndef TICKLESS_H
#define TICKLESS_H

#include <stdint.h>

#if defined(CFG_BLE_ENABLE) && defined(BL618DG) && defined(CONFIG_BLE_PDS)
#define TICKLESS_BLE_LPFW 1
#endif

#if defined(TICKLESS_BLE_LPFW)
#include "FreeRTOS.h"
#include "task.h"
#endif

int tickless_enter(void);
int tickless_exit(void);
int *tickless_handke_get(void);

#if defined(TICKLESS_BLE_LPFW)
/* The APP task freezes the schedule on PREPARE completion. Tickless updates
 * it for that generation before the scheduler resumes after LPFW. */
typedef struct {
    TaskHandle_t task_handle;
    uint32_t prepared_generation;
    volatile uint32_t sleep_generation;
    uint32_t missed;
    uint32_t period_us;
    uint32_t window_us;
    uint64_t next_rtc_us;
} tickless_ble_directed_t;

tickless_ble_directed_t *tickless_ble_directed_get(void);

/* Override LPFW RC32K triggering (0/1) until reboot, applied at the next sleep hand-off. */
int bl_lp_ble_rc32k_trigger_set(uint8_t enable);
#endif
#endif
