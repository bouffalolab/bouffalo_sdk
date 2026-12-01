#include "FreeRTOS.h"
#include "task.h"
#include "board.h"

#if defined(BL616)
#include "rfparam_adapter.h"
#endif
#include "lmac154.h"

#if ( configUSE_TICK_HOOK != 0 )
void vApplicationTickHook( void )
{
    lmac154_monitor(10000);
}
#endif

int main(void)
{
    configASSERT((configMAX_PRIORITIES > 4));

    extern void lmac154_example_task(void *pvParameters);

    puts("[OS] Starting lmac154 example task...\r\n");
    xTaskCreate(lmac154_example_task, (char *)"lmac154", 512, NULL, configMAX_PRIORITIES - 1, NULL);
    return 0;
}
