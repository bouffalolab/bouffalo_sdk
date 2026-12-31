/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_usb_msc.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "usbd_core.h"
#include "app_msc_dynamic_media.h"

#define APP_USB_BUS_ID      0U
#define APP_MSC_IN_EP       0x81U
#define APP_MSC_OUT_EP      0x02U
#define APP_USB_VID         0xFFFFU
#define APP_USB_PID         0xFFFFU
#define APP_USB_MAX_POWER   100U
#define APP_USB_CONFIG_SIZE (9U + MSC_DESCRIPTOR_LEN)

#ifdef CONFIG_USB_HS
#define APP_MSC_MAX_MPS 512U
#else
#define APP_MSC_MAX_MPS 64U
#endif

static const uint8_t device_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0x00, 0x00, 0x00, APP_USB_VID,
                               APP_USB_PID, 0x0200, 0x01)
};

static const uint8_t config_descriptor[] = {
    USB_CONFIG_DESCRIPTOR_INIT(APP_USB_CONFIG_SIZE, 0x01, 0x01,
                               USB_CONFIG_BUS_POWERED, APP_USB_MAX_POWER),
    MSC_DESCRIPTOR_INIT(0x00, APP_MSC_OUT_EP, APP_MSC_IN_EP,
                        APP_MSC_MAX_MPS, 0x02)
};

static const uint8_t device_qualifier_descriptor[] = {
    0x0a,
    USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
    0x00,
    0x02,
    0x00,
    0x00,
    0x00,
    0x40,
    0x00,
    0x00,
};

static const char *string_descriptors[] = {
    (const char[]){ 0x09, 0x04 },
    "Bouffalo Lab",
    "CherryUSB MSC Card Reader",
    "MSC-READER-0001",
};

static const uint8_t *device_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return device_descriptor;
}

static const uint8_t *config_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return config_descriptor;
}

static const uint8_t *device_qualifier_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return device_qualifier_descriptor;
}

static const char *string_descriptor_callback(uint8_t speed, uint8_t index)
{
    (void)speed;
    if (index >= (sizeof(string_descriptors) / sizeof(string_descriptors[0]))) {
        return NULL;
    }
    return string_descriptors[index];
}

static const struct usb_descriptor card_reader_descriptor = {
    .device_descriptor_callback = device_descriptor_callback,
    .config_descriptor_callback = config_descriptor_callback,
    .device_quality_descriptor_callback =
        device_qualifier_descriptor_callback,
    .string_descriptor_callback = string_descriptor_callback,
};

static void app_usb_event_handler(uint8_t busid, uint8_t event)
{
    (void)busid;
    (void)event;
}

int app_usb_msc_init(void)
{
    static struct usbd_interface msc_interface;
    static bool initialized;

    if (initialized) {
        return 0;
    }

    usbd_desc_register(APP_USB_BUS_ID, &card_reader_descriptor);
    usbd_add_interface(
        APP_USB_BUS_ID,
        app_msc_init_intf(APP_USB_BUS_ID, &msc_interface, APP_MSC_OUT_EP,
                           APP_MSC_IN_EP));
    initialized = true;
    return usbd_initialize(APP_USB_BUS_ID, 0, app_usb_event_handler);
}
