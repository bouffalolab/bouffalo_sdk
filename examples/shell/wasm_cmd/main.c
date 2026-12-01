#include "bflb_uart.h"
#include "shell.h"
#include <FreeRTOS.h>
#include "task.h"
#include "semphr.h"
#include "board.h"

#include "aot_store.h"

extern void shell_init_with_task(struct bflb_device_s *shell);

int main(void)
{
    struct bflb_device_s *uart0;

    configASSERT(configMAX_PRIORITIES > 4);

    uart0 = bflb_device_get_by_name("uart0");
    shell_init_with_task(uart0);
    return 0;
}
