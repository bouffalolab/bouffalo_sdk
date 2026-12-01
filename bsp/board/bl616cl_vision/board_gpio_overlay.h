#ifndef _BOARD_GPIO_OVERLAY_H_
#define _BOARD_GPIO_OVERLAY_H_

#include "bflb_gpio.h"

void board_i2c0_gpio_init(void);
void board_sdh_gpio_init(void);

void board_display_scan_dir_init(void);
void board_display_sim_v2_gpio_init(void);
void board_display_sim_v2_gpio_deinit(void);

#endif
