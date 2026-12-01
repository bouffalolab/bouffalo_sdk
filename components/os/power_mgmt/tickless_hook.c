#include "tickless_hook.h"

#ifdef TICKLESS_DEBUG
#include "task.h"

void tickless_debug_record_next_wake(const List_t *delayed_tasks)
{
    if (listLIST_IS_EMPTY(delayed_tasks) == pdFALSE) {
        TaskHandle_t task = listGET_OWNER_OF_HEAD_ENTRY(delayed_tasks);
        tickless_debug_who_wake_me(pcTaskGetName(task), listGET_ITEM_VALUE_OF_HEAD_ENTRY(delayed_tasks));
    }
}
#endif

static struct tickless_hooks tickless_hooks;

int tickless_hooks_register(bool (*allow_enter)(void *arg),
                            void *allow_enter_arg,
                            bool (*prepare_enter)(void *arg),
                            void *prepare_enter_arg,
                            bool (*after_resume)(void *arg),
                            void *after_resume_arg)
{
    tickless_hooks.allow_enter = allow_enter;
    tickless_hooks.allow_enter_arg = allow_enter_arg;
    tickless_hooks.prepare_enter = prepare_enter;
    tickless_hooks.prepare_enter_arg = prepare_enter_arg;
    tickless_hooks.after_resume = after_resume;
    tickless_hooks.after_resume_arg = after_resume_arg;

    return 0;
}

void tickless_ble_schedule_register(
    bool (*get)(uint32_t generation, struct tickless_ble_schedule *schedule))
{
    tickless_hooks.ble_schedule = get;
}

const struct tickless_hooks *tickless_hooks_get(void)
{
    return &tickless_hooks;
}
