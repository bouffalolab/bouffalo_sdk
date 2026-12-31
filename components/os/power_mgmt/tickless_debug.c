#include "FreeRTOS.h"

#ifdef TICKLESS_DEBUG
#include "task.h"
#include "tickless_debug.h"

void tickless_debug_record_next_wake(const List_t *delayed_tasks)
{
    if (listLIST_IS_EMPTY(delayed_tasks) == pdFALSE) {
        TaskHandle_t task = listGET_OWNER_OF_HEAD_ENTRY(delayed_tasks);
        tickless_debug_who_wake_me(pcTaskGetName(task), listGET_ITEM_VALUE_OF_HEAD_ENTRY(delayed_tasks));
    }
}
#endif
