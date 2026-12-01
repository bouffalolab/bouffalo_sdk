/* BL616CL Vision GPIO assignments. */
#include "board_gpio.h"
#include "bflb_mtimer.h"
#if defined(CONFIG_BSP_BOARD_DISPLAY_SPI_RGB_SWITCH)
#include "sysinit.h"
#endif

void board_i2c0_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* I2C0 SDA=GPIO11, SCL=GPIO20. */
    bflb_gpio_init(gpio, GPIO_PIN_11, GPIO_FUNC_I2C0 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_20, GPIO_FUNC_I2C0 | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
}

void board_sdh_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* SDH CMD=GPIO8, CLK=GPIO9, DAT0=GPIO10. */
    bflb_gpio_init(gpio, GPIO_PIN_8, GPIO_FUNC_SDH | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_9, GPIO_FUNC_SDH | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_init(gpio, GPIO_PIN_10, GPIO_FUNC_SDH | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
}

#if defined(CONFIG_BSP_BOARD_DISPLAY_SPI_RGB_SWITCH)
static void board_display_switch_pin_sysinit(const void *arg)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    (void)arg;
    /* Drive the switch pin high to select SPI. */
    bflb_gpio_set(gpio, GPIO_PIN_36);
    bflb_gpio_init(gpio, GPIO_PIN_36, GPIO_OUTPUT | GPIO_FLOAT | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_set(gpio, GPIO_PIN_36);
}
SYSINIT(board_vision_display_switch_pin, SI_SUB_APP, SI_ORDER_FIRST, board_display_switch_pin_sysinit, NULL);

static void board_display_select_rgb(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* Select RGB and allow the switch to settle before scanout. */
    bflb_gpio_reset(gpio, GPIO_PIN_36);
    bflb_mtimer_delay_us(1);
}
#endif

void board_display_scan_dir_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    /* Drive both scan direction inputs high. */
    bflb_gpio_init(gpio, GPIO_PIN_21, GPIO_OUTPUT | GPIO_INPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_0);
    bflb_gpio_init(gpio, GPIO_PIN_19, GPIO_OUTPUT | GPIO_INPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_0);
    bflb_gpio_set(gpio, GPIO_PIN_21);
    bflb_gpio_set(gpio, GPIO_PIN_19);
}

#if defined(CONFIG_DISPLAY_DEFAULT_TYPE_VIDEO) && defined(CONFIG_DISPLAY_SCANOUT_SIM_V2)
#define DISPLAY_SIM_V2_GPIO_MODE ((27 << GPIO_FUNC_SHIFT) | GPIO_ALTERNATE | GPIO_PULLDOWN | GPIO_SMT_EN | GPIO_DRV_1)

static const uint8_t display_sim_v2_pins[] = {
    /* PCLK, DE, HSYNC, VSYNC. */
    GPIO_PIN_28, GPIO_PIN_29, GPIO_PIN_30, GPIO_PIN_31,
#if defined(CONFIG_DISPLAY_DEFAULT_VIDEO_SRGB_480X272)
    GPIO_PIN_0, GPIO_PIN_1, GPIO_PIN_2, GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_5, GPIO_PIN_6, GPIO_PIN_7,
#elif defined(CONFIG_DISPLAY_DEFAULT_VIDEO_FORMAT_RGB565)
    GPIO_PIN_23, GPIO_PIN_24, GPIO_PIN_25, GPIO_PIN_26, GPIO_PIN_27,
    GPIO_PIN_13, GPIO_PIN_14, GPIO_PIN_15, GPIO_PIN_16, GPIO_PIN_17, GPIO_PIN_18,
    GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_5, GPIO_PIN_6, GPIO_PIN_7,
#else
    GPIO_PIN_20, GPIO_PIN_21, GPIO_PIN_22, GPIO_PIN_23, GPIO_PIN_24, GPIO_PIN_25, GPIO_PIN_26, GPIO_PIN_27,
    GPIO_PIN_11, GPIO_PIN_12, GPIO_PIN_13, GPIO_PIN_14, GPIO_PIN_15, GPIO_PIN_16, GPIO_PIN_17, GPIO_PIN_18,
    GPIO_PIN_0, GPIO_PIN_1, GPIO_PIN_2, GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_5, GPIO_PIN_6, GPIO_PIN_7,
#endif
};

void board_display_sim_v2_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

#if defined(CONFIG_BSP_BOARD_DISPLAY_SPI_RGB_SWITCH)
    board_display_select_rgb();
#endif
#if defined(CONFIG_BSP_BOARD_DISPLAY_SCAN_DIR)
    board_display_scan_dir_init();
#endif
    for (unsigned int i = 0; i < sizeof(display_sim_v2_pins) / sizeof(display_sim_v2_pins[0]); i++) {
        bflb_gpio_init(gpio, display_sim_v2_pins[i], DISPLAY_SIM_V2_GPIO_MODE);
    }
}

void board_display_sim_v2_gpio_deinit(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    for (unsigned int i = 0; i < sizeof(display_sim_v2_pins) / sizeof(display_sim_v2_pins[0]); i++) {
        bflb_gpio_init(gpio, display_sim_v2_pins[i], GPIO_INPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_0);
    }
#if defined(CONFIG_BSP_BOARD_DISPLAY_SPI_RGB_SWITCH)
    bflb_gpio_set(gpio, GPIO_PIN_36);
#endif
}
#endif
