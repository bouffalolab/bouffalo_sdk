/*
 * Copyright (c) 2022, sakumisu
 * Copyright (c) 2024, zhihong chen
 *
 * Copyright (c) 2026, Bouffalo Lab
 *
 * Application MSC class derived from CherryUSB. The CherryUSB repository
 * remains unchanged; BOT, media tracking and ping-pong buffers live here.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef APP_MSC_DYNAMIC_MEDIA_H
#define APP_MSC_DYNAMIC_MEDIA_H

#include "usb_msc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Init msc interface driver */
struct usbd_interface *app_msc_init_intf(uint8_t busid, struct usbd_interface *intf,
                                          const uint8_t out_ep,
                                          const uint8_t in_ep);

/* True when no BOT command or storage worker operation is in progress. */
bool app_msc_is_idle(uint8_t busid);

#ifdef __cplusplus
}
#endif

#endif /* APP_MSC_DYNAMIC_MEDIA_H */
