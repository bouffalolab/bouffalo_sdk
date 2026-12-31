/* SPDX-License-Identifier: Apache-2.0 */
#include "board_gpio.h"

#if defined(CONFIG_DUAL_DISPLAY_1_USE_SPI0) || defined(CONFIG_DUAL_DISPLAY_2_USE_SPI0)
void board_display_spi0_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* SPI0 SCK=GPIO17, MOSI=GPIO15. The display driver controls D/C and CS as GPIOs. */
    bflb_gpio_init(gpio, GPIO_PIN_17, GPIO_FUNC_SPI0 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_15, GPIO_FUNC_SPI0 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
}

void board_display_spi0_gpio_deinit(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    bflb_gpio_deinit(gpio, GPIO_PIN_17);
    bflb_gpio_deinit(gpio, GPIO_PIN_15);
}
#endif

#if defined(CONFIG_DUAL_DISPLAY_1_USE_SPI1) || defined(CONFIG_DUAL_DISPLAY_2_USE_SPI1)
void board_display_spi1_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* SPI1 SCK=GPIO25, MOSI=GPIO23. D/C and CS remain software GPIOs. */
    bflb_gpio_init(gpio, GPIO_PIN_25, GPIO_FUNC_SPI1 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_23, GPIO_FUNC_SPI1 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
}

void board_display_spi1_gpio_deinit(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    bflb_gpio_deinit(gpio, GPIO_PIN_25);
    bflb_gpio_deinit(gpio, GPIO_PIN_23);
}
#endif

#if defined(CONFIG_DUAL_DISPLAY_1_DBI) || defined(CONFIG_DUAL_DISPLAY_2_DBI)
void board_display_dbi_c4_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* DBI Type C 4-wire SDA=GPIO24, D/C=GPIO25, SCL=GPIO26. CS remains a GPIO. */
    bflb_gpio_init(gpio, GPIO_PIN_24, GPIO_FUNC_DBI_C | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_25, GPIO_FUNC_DBI_C | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_26, GPIO_FUNC_DBI_C | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
}

void board_display_dbi_c4_gpio_deinit(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    bflb_gpio_deinit(gpio, GPIO_PIN_24);
    bflb_gpio_deinit(gpio, GPIO_PIN_25);
    bflb_gpio_deinit(gpio, GPIO_PIN_26);
}
#endif
