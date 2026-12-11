#ifndef BOARD_BL618DG_ORION_LCD_CONFIG_H
#define BOARD_BL618DG_ORION_LCD_CONFIG_H

#include "bflb_gpio.h"

#define LCD_RESET_EN               1
#define LCD_RESET_PIN              GPIO_PIN_17
#define LCD_RESET_ACTIVE_LEVEL     0
#define LCD_BACKLIGHT_EN           1
#define LCD_BACKLIGHT_PIN          GPIO_PIN_14
#define LCD_BACKLIGHT_ACTIVE_LEVEL 1

#ifndef LCD_RESET_HOLD_MS
#define LCD_RESET_HOLD_MS          10
#endif

#ifndef LCD_RESET_DELAY
#define LCD_RESET_DELAY            100
#endif

#if defined(LCD_DSI_ST7102_YDP395BT008) && !defined(ST7102_YDP395BT008_TOUCH_RESET_PIN)
#define ST7102_YDP395BT008_TOUCH_RESET_PIN GPIO_PIN_18
#endif

#endif
