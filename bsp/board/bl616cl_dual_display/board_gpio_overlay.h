/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BL616CL_DUAL_DISPLAY_BOARD_GPIO_OVERLAY_H
#define BL616CL_DUAL_DISPLAY_BOARD_GPIO_OVERLAY_H

#if defined(CONFIG_DUAL_DISPLAY_1_SPI_DEV) || defined(CONFIG_DUAL_DISPLAY_2_SPI_DEV)
void board_display_spi0_gpio_init(void);
void board_display_spi0_gpio_deinit(void);
void board_display_spi1_gpio_init(void);
void board_display_spi1_gpio_deinit(void);
#endif

/* Each display uses the D/C pin and GPIO callbacks of its SPI controller. */
#if defined(CONFIG_DUAL_DISPLAY_1_USE_SPI0)
#define BOARD_DISPLAY_1_SPI_DC_PIN      CONFIG_DUAL_DISPLAY_SPI0_DC_PIN
#define BOARD_DISPLAY_1_SPI_GPIO_INIT   board_display_spi0_gpio_init
#define BOARD_DISPLAY_1_SPI_GPIO_DEINIT board_display_spi0_gpio_deinit
#elif defined(CONFIG_DUAL_DISPLAY_1_USE_SPI1)
#define BOARD_DISPLAY_1_SPI_DC_PIN      CONFIG_DUAL_DISPLAY_SPI1_DC_PIN
#define BOARD_DISPLAY_1_SPI_GPIO_INIT   board_display_spi1_gpio_init
#define BOARD_DISPLAY_1_SPI_GPIO_DEINIT board_display_spi1_gpio_deinit
#endif

#if defined(CONFIG_DUAL_DISPLAY_2_USE_SPI0)
#define BOARD_DISPLAY_2_SPI_DC_PIN      CONFIG_DUAL_DISPLAY_SPI0_DC_PIN
#define BOARD_DISPLAY_2_SPI_GPIO_INIT   board_display_spi0_gpio_init
#define BOARD_DISPLAY_2_SPI_GPIO_DEINIT board_display_spi0_gpio_deinit
#elif defined(CONFIG_DUAL_DISPLAY_2_USE_SPI1)
#define BOARD_DISPLAY_2_SPI_DC_PIN      CONFIG_DUAL_DISPLAY_SPI1_DC_PIN
#define BOARD_DISPLAY_2_SPI_GPIO_INIT   board_display_spi1_gpio_init
#define BOARD_DISPLAY_2_SPI_GPIO_DEINIT board_display_spi1_gpio_deinit
#endif

#endif
