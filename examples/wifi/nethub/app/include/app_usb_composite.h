#ifndef APP_USB_COMPOSITE_H
#define APP_USB_COMPOSITE_H

#include <stdbool.h>

int app_usb_composite_configure(void);
int app_usb_composite_start(void);
int app_usb_composite_stop(void);

#ifdef CONFIG_NETHUB_USB_MSC
bool app_usb_composite_msc_idle(void);
#endif

#endif
