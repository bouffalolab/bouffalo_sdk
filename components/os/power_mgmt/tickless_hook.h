#ifndef TICKLESS_HOOK_H
#define TICKLESS_HOOK_H

#include <stdbool.h>

#include "FreeRTOS.h"
#include "bl_lp.h"

struct tickless_ble_schedule {
    uint32_t period_us;
    uint32_t window_us;
    uint64_t next_rtc_us;
};

struct tickless_hooks {
    bool (*allow_enter)(void *arg);
    void *allow_enter_arg;
    bool (*prepare_enter)(void *arg);
    void *prepare_enter_arg;
    bool (*after_resume)(void *arg);
    void *after_resume_arg;
    bool (*ble_schedule)(uint32_t generation, struct tickless_ble_schedule *schedule);
};

int tickless_hooks_register(bool (*allow_enter)(void *arg),
                            void *allow_enter_arg,
                            bool (*prepare_enter)(void *arg),
                            void *prepare_enter_arg,
                            bool (*after_resume)(void *arg),
                            void *after_resume_arg);
void tickless_ble_schedule_register(
    bool (*get)(uint32_t generation, struct tickless_ble_schedule *schedule));
const struct tickless_hooks *tickless_hooks_get(void);

#ifdef TICKLESS_DEBUG
void tickless_debug_who_wake_me(const char *name, TickType_t ticks);
#endif

#endif
