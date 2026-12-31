#ifndef _BOARD_GPIO_H_
#define _BOARD_GPIO_H_

#include <stdint.h>

#include "bflb_gpio.h"

/** @brief Board-specific low-power GPIO wakeup configuration. */
struct board_lp_gpio_wakeup_config_s {
    uint64_t io_ie;                          /*!< GPIO input-enable mask */
    uint64_t io_pu;                          /*!< GPIO pull-up mask */
    uint64_t io_pd;                          /*!< GPIO pull-down mask */
    uint8_t io_0_36_trig_mode[GPIO_PIN_MAX]; /*!< Per-GPIO trigger mode */
    uint64_t io_wakeup_unmask;               /*!< GPIO wakeup-enable mask */
};

/** @brief Return the board-specific low-power GPIO wakeup configuration. */
const struct board_lp_gpio_wakeup_config_s *board_lp_gpio_wakeup_config_get(void);

#if defined(CONFIG_BSP_LED_MATRIX)
#include "bflb_led_matrix.h"

/** @brief Return the board-specific LED matrix wiring configuration. */
const led_matrix_gpio_config_t *board_led_matrix_gpio_config_get(void);
#endif

#if __has_include("board_gpio_overlay.h")
#include "board_gpio_overlay.h"
#else

void board_uartx_gpio_init(void);
void board_i2c0_gpio_init(void);
void board_spi0_gpio_init(void);
void board_pwm_gpio_init(void);
void board_adc_gpio_init(void);
void board_dac_gpio_init(void);
void board_sdh_gpio_init(void);
void board_sdio_gpio_init(void);
void board_sdio_gpio_deinit(void);
void board_ir_gpio_init(void);
void board_i2s_gpio_init(void);
void board_timer_gpio_init(void);

#define BOARD_USB_VIA_GPIO
void board_usb_gpio_init(void);

void board_audio_pll_config_for_rate(unsigned int samplerate_hz);
void board_i2s_codec_gpio_init(void);

#endif

void board_display_spi_gpio_init(void);
void board_display_spi_gpio_deinit(void);

#endif /* _BOARD_GPIO_H_ */
