#ifndef BL618DG_MSTAR_BOARD_LCD_CONFIG_H
#define BL618DG_MSTAR_BOARD_LCD_CONFIG_H

/* EK79007 reset wiring on the MStar DSI connector. */
#define LCD_RESET_EN           1
#define LCD_RESET_PIN          GPIO_PIN_2
#define LCD_RESET_ACTIVE_LEVEL 0
#define LCD_RESET_HOLD_MS       10
#define LCD_RESET_DELAY        120
#define LCD_BACKLIGHT_EN       0

#endif
