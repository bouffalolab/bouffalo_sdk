#ifndef _BOARD_H
#define _BOARD_H

#include <stdint.h>

#if __has_include("board_overlay.h")
#include "board_overlay.h"
#else

#include "bflb_rtc.h"
#include "board_gpio.h"
#include "board_flash_psram.h"

/* Compatibility entry point; board startup is handled by SYSINIT. */
#if IS_ENABLED(CONFIG_COMPAT_V2)
void board_init(void) __attribute__((deprecated("handled by SYSINIT; will be removed in Bouffalo SDK v3")));
#endif /* IS_ENABLED(CONFIG_COMPAT_V2) */

/* Optional hardware hooks around the default board startup. */
void board_early_init(void);
void board_late_init(void);

/* Initialize the BOOT GPIO as an active-high input; return 0 or a negative error. */
int board_button_gpio_init(void);
/* Pressed-button bitmap; each bit identifies a board-defined button.
 * Zero means none pressed or not initialized. Applications define the
 * actions for each bit and handle debounce. */
uint32_t board_button_pressed(void);

enum bflb_rtc_32k_clk_type board_get_rtc_32k_clk_type(void);

void board_acomp_init(void);

#ifdef CPU_AP
void boot_up_np(void);
void boot_up_lp(uint32_t address);
#endif

#define APP_PWM_TRI_CH_U  (PWM_CH0)
#define APP_PWM_TRI_CH_V  (PWM_CH1)
#define APP_PWM_TRI_CH_W  (PWM_CH2)
#define APP_PWM_PIN_U_H   (GPIO_PIN_0)
#define APP_PWM_PIN_U_L   (GPIO_PIN_1)
#define APP_PWM_PIN_V_H   (GPIO_PIN_2)
#define APP_PWM_PIN_V_L   (GPIO_PIN_3)
#define APP_PWM_PIN_W_H   (GPIO_PIN_4)
#define APP_PWM_PIN_W_L   (GPIO_PIN_5)
#define APP_HALL_PIN_U    (GPIO_PIN_12)
#define APP_HALL_PIN_V    (GPIO_PIN_14)
#define APP_HALL_PIN_W    (GPIO_PIN_15)
#define APP_KEY_0         (GPIO_PIN_29)
#define APP_KEY_1         (GPIO_PIN_30)
#define APP_KEY_2         (GPIO_PIN_31)
#define APP_CURRENT_CH_U  (ADC_CHANNEL_0)
#define APP_CURRENT_CH_V  (ADC_CHANNEL_1)
#define APP_CURRENT_CH_W  (ADC_CHANNEL_2)
#define APP_CURRENT_PIN_U (GPIO_PIN_11)
#define APP_CURRENT_PIN_V (GPIO_PIN_13)
#define APP_CURRENT_PIN_W (GPIO_PIN_16)
#define APP_TEST_PIN      (GPIO_PIN_32)

#define DEFAULT_ACOMP_VREF_1V65          33

#define DEFAULT_TEST_UART                "uart1"
#define DEFAULT_TEST_UART_DMA_TX_REQUEST DMA_REQUEST_UART1_TX
#define DEFAULT_TEST_UART_DMA_RX_REQUEST DMA_REQUEST_UART1_RX
#define DEFAULT_TEST_UART_DMA_TDR        DMA_ADDR_UART1_TDR
#define DEFAULT_TEST_UART_DMA_RDR        DMA_ADDR_UART1_RDR
#ifdef CONFIG_LPAPP
void board_recovery(void);
void cmd_io_test(char *buf, int len, int argc, char **argv);
void cmd_acomp_test(char *buf, int len, int argc, char **argv);
#endif
#endif

#endif
