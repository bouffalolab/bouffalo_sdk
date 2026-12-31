#ifndef BL616CL_LINK_BOARD_GPIO_OVERLAY_H
#define BL616CL_LINK_BOARD_GPIO_OVERLAY_H

#include "bflb_gpio.h"

void board_uartx_gpio_init(void);
void board_spi0_gpio_init(void);
void board_emac_rmii_gpio_init(uint8_t port);
void board_emac_mdio_gpio_init(uint8_t port);
void board_sdh_gpio_init(void);
void board_sdio_gpio_init(void);
void board_sdio_gpio_deinit(void);

#define BOARD_USB_VIA_GPIO
void board_usb_gpio_init(void);

#endif
