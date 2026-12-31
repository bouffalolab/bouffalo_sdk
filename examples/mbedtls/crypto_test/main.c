/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

static void crypto_task(void *argument)
{
    (void)argument;
    vTaskDelay(pdMS_TO_TICKS(1000));
    crypto_test_run();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

int main(void)
{
    int ret = xTaskCreate(crypto_task, "crypto_test", 8192, NULL, configMAX_PRIORITIES - 2, NULL);
    if (ret != pdPASS) {
        printf("CRYPTO {\"type\":\"check\",\"suite\":\"startup\",\"id\":\"task\","
               "\"status\":\"FAIL\",\"actual\":%d,\"expected\":%d}\r\n",
               ret, pdPASS);
        printf("CRYPTO {\"type\":\"summary\",\"status\":\"FAIL\",\"checks\":1,\"failed\":1,"
               "\"skipped\":0,\"metrics\":0}\r\n");
    }
    return 0;
}
