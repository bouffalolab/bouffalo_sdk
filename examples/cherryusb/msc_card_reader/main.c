/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_media.h"
#include "app_sd_monitor.h"
#include "app_usb_msc.h"
#include "bflb_uart.h"
#include "board.h"
#include "shell.h"
#include "usbd_core.h"

#include "FreeRTOS.h"
#include "task.h"

#define DBG_TAG "MAIN"
#include "log.h"

static void card_reader_start_task(void *argument)
{
    struct bflb_device_s *uart0;

    (void)argument;
    uart0 = bflb_device_get_by_name("uart0");
    shell_init_with_task(uart0);

    if (app_media_init() < 0) {
        LOG_E("failed to initialize MSC media\r\n");
        vTaskDelete(NULL);
        return;
    }
    if (app_usb_msc_init() < 0) {
        LOG_E("failed to initialize USB MSC\r\n");
        vTaskDelete(NULL);
        return;
    }
    if (app_sd_monitor_init() < 0) {
        LOG_E("failed to start SD monitor\r\n");
        vTaskDelete(NULL);
        return;
    }

    LOG_I("MSC card reader ready, storage backend is physical SD\r\n");
    vTaskDelete(NULL);
}

int main(void)
{
    board_sdh_gpio_init();

    LOG_I("CherryUSB MSC card reader, CherryUSB version: %s (0x%X)\r\n",
          CHERRYUSB_VERSION_STR, CHERRYUSB_VERSION);

#if defined(BOARD_USB_VIA_GPIO)
    board_usb_gpio_init();
#endif

    if (xTaskCreate(card_reader_start_task, "msc_start", 1024, NULL,
                    configMAX_PRIORITIES - 1, NULL) != pdPASS) {
        LOG_E("failed to create startup task\r\n");
        return -1;
    }

    return 0;
}
