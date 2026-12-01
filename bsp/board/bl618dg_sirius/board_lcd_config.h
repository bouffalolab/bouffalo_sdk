#ifndef BL618DG_SIRIUS_BOARD_LCD_CONFIG_H
#define BL618DG_SIRIUS_BOARD_LCD_CONFIG_H

/* R132 is open; the panel reset line is not driven by the MCU. */
#define LCD_RESET_EN               0
#define LCD_BACKLIGHT_EN           1
#define LCD_BACKLIGHT_PIN          GPIO_PIN_20
#define LCD_BACKLIGHT_ACTIVE_LEVEL 1

#endif
