/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BFLB_HOGP_H
#define BFLB_HOGP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct bt_conn;

#define HOGP_KEY_COUNT             6
#define HOGP_MOUSE_BUTTON_MASK     0x07
#define HOGP_CONSUMER_USAGE_MAX    0x0fff

/*
 * Call after each successful host enable and before advertising. Repeated
 * calls restore the connection callbacks if the host was restarted.
 * The application provides the Device Information Service and its PnP ID.
 * Serialize registration, unregistration, and host enable/disable.
 * Stop advertising, disconnect all HID peers, and finish outstanding report
 * calls before unregistering. Re-registration returns -EADDRINUSE if another
 * service has claimed any of the previous HIDS handles.
 */
int hogp_register(void);
int hogp_unregister(void);

/* The caller must hold a connection reference while sending a report. */
int hogp_send_keyboard(struct bt_conn *conn, uint8_t modifiers,
                       const uint8_t keys[HOGP_KEY_COUNT]);
int hogp_send_mouse(struct bt_conn *conn, uint8_t buttons, int8_t x, int8_t y,
                    int8_t wheel);
int hogp_send_consumer(struct bt_conn *conn, uint16_t usage);

#ifdef __cplusplus
}
#endif
#endif
