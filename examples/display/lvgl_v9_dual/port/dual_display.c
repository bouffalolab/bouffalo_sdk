/* SPDX-License-Identifier: Apache-2.0 */
#include "dual_display.h"
#include "bflb_dma.h"
#include "board_gpio.h"
#include "bus/dbi/display_dbi.h"
#include "bus/spi/display_spi.h"
#include "panel/dcs/display_panel_dcs.h"
#include "panel/display_board_gpio.h"

#if defined(CONFIG_DUAL_DISPLAY_1_DBI) || defined(CONFIG_DUAL_DISPLAY_2_DBI)
static struct bflb_dma_channel_lli_pool_s dbi_lli[CONFIG_DUAL_DISPLAY_LLI_COUNT];
static display_dbi_bus_t dbi = DISPLAY_DBI_BUS(.dma = "auto", .lli = dbi_lli, .lli_count = CONFIG_DUAL_DISPLAY_LLI_COUNT,
                                               .ifaces = DISPLAY_DBI_IFACES({ DISPLAY_IFACE_DBI_C4, board_display_dbi_c4_gpio_init, board_display_dbi_c4_gpio_deinit }));
#endif

#if defined(CONFIG_DUAL_DISPLAY_1_SPI_DEV)
static struct bflb_dma_channel_lli_pool_s display_1_lli[CONFIG_DUAL_DISPLAY_LLI_COUNT];
static display_spi_bus_t display_1_spi =
    DISPLAY_SPI_BUS(.dev = CONFIG_DUAL_DISPLAY_1_SPI_DEV, .dma = "auto", .lli = display_1_lli, .lli_count = CONFIG_DUAL_DISPLAY_LLI_COUNT, .dc = DISPLAY_PIN_HIGH(BOARD_DISPLAY_1_SPI_DC_PIN),
                    .func_init = BOARD_DISPLAY_1_SPI_GPIO_INIT, .func_deinit = BOARD_DISPLAY_1_SPI_GPIO_DEINIT);
#define DISPLAY_1_BUS display_1_spi
#else
#define DISPLAY_1_BUS dbi
#endif

/* One controller owns one bus lock, DMA channel and descriptor pool. */
#if defined(CONFIG_DUAL_DISPLAY_SHARED_SPI)
#define DISPLAY_2_BUS display_1_spi
#elif defined(CONFIG_DUAL_DISPLAY_2_SPI_DEV)
static struct bflb_dma_channel_lli_pool_s display_2_lli[CONFIG_DUAL_DISPLAY_LLI_COUNT];
static display_spi_bus_t display_2_spi =
    DISPLAY_SPI_BUS(.dev = CONFIG_DUAL_DISPLAY_2_SPI_DEV, .dma = "auto", .lli = display_2_lli, .lli_count = CONFIG_DUAL_DISPLAY_LLI_COUNT, .dc = DISPLAY_PIN_HIGH(BOARD_DISPLAY_2_SPI_DC_PIN),
                    .func_init = BOARD_DISPLAY_2_SPI_GPIO_INIT, .func_deinit = BOARD_DISPLAY_2_SPI_GPIO_DEINIT);
#define DISPLAY_2_BUS display_2_spi
#else
#define DISPLAY_2_BUS dbi
#endif

_Static_assert(CONFIG_DUAL_DISPLAY_1_CS_PIN != CONFIG_DUAL_DISPLAY_2_CS_PIN, "Use separate chip selects");

/* Both SPI and DBI drive four-wire panels with separate GPIO chip selects. */
static display_io_t io[] = {
    DISPLAY_IO(&DISPLAY_1_BUS, .cs = DISPLAY_PIN_LOW(CONFIG_DUAL_DISPLAY_1_CS_PIN), .iface = DISPLAY_IFACE_DBI_C4, .freq_hz = CONFIG_DUAL_DISPLAY_FREQ_HZ, .format = DUAL_DISPLAY_FORMAT),
    DISPLAY_IO(&DISPLAY_2_BUS, .cs = DISPLAY_PIN_LOW(CONFIG_DUAL_DISPLAY_2_CS_PIN), .iface = DISPLAY_IFACE_DBI_C4, .freq_hz = CONFIG_DUAL_DISPLAY_FREQ_HZ, .format = DUAL_DISPLAY_FORMAT),
};

static display_board_gpio_t pins[] = {
    { .reset = DISPLAY_PIN_LOW(CONFIG_DUAL_DISPLAY_1_RESET_PIN), .backlight = DISPLAY_PIN_HIGH(CONFIG_DUAL_DISPLAY_1_BACKLIGHT_PIN) },
    { .reset = DISPLAY_PIN_LOW(CONFIG_DUAL_DISPLAY_2_RESET_PIN), .backlight = DISPLAY_PIN_HIGH(CONFIG_DUAL_DISPLAY_2_BACKLIGHT_PIN) },
};

/* The board selects the two SDK module symbols. */
extern const display_dcs_module_t DISPLAY_1_MODULE;
extern const display_dcs_module_t DISPLAY_2_MODULE;
static display_dcs_panel_t panels[] = {
    DISPLAY_DCS_PANEL(&io[0], &DISPLAY_1_MODULE, DISPLAY_BOARD_GPIO(&pins[0])),
    DISPLAY_DCS_PANEL(&io[1], &DISPLAY_2_MODULE, DISPLAY_BOARD_GPIO(&pins[1])),
};
static display_t displays[DUAL_DISPLAY_COUNT] = { DISPLAY_GRAM(&panels[0]), DISPLAY_GRAM(&panels[1]) };

display_t *dual_display_get(unsigned index)
{
    return index < DUAL_DISPLAY_COUNT ? &displays[index] : NULL;
}

int dual_display_deinit(void)
{
    int result = 0;

    for (int i = DUAL_DISPLAY_COUNT - 1; i >= 0; --i) {
        display_t *display = &displays[i];
        int ret = display->state == DISPLAY_STATE_UNINIT ? display_panel_deinit(display->panel) : display_deinit(display);
        if (ret && !result) {
            result = ret;
        }
    }
    return result;
}

int dual_display_init(void)
{
    const display_rotation_t rotation[] = { CONFIG_DUAL_DISPLAY_1_ROTATION, CONFIG_DUAL_DISPLAY_2_ROTATION };
    int cleanup;
    int ret;

#if defined(CONFIG_DUAL_DISPLAY_1_INVERT_OFF)
    static display_dcs_module_t module1;
    display_dcs_module_adjust(&module1, &DISPLAY_1_MODULE, false, false, DISPLAY_DCS_INVERT_OFF);
    panels[0].module = &module1;
#endif
#if defined(CONFIG_DUAL_DISPLAY_2_INVERT_OFF)
    static display_dcs_module_t module2;
    display_dcs_module_adjust(&module2, &DISPLAY_2_MODULE, false, false, DISPLAY_DCS_INVERT_OFF);
    panels[1].module = &module2;
#endif

    /* Deassert both chip selects before sending the first panel command. */
    for (unsigned i = 0; i < DUAL_DISPLAY_COUNT; ++i) {
        display_panel_t *panel = displays[i].panel;

        ret = display_panel_init(panel);
        if (!ret && rotation[i] != DISPLAY_ROTATION_0) {
            ret = display_panel_set_rotation(panel, rotation[i]);
        }
        if (ret) {
            goto fail;
        }
    }
    for (unsigned i = 0; i < DUAL_DISPLAY_COUNT; ++i) {
        ret = display_init(&displays[i]);
        if (ret) {
            goto fail;
        }
    }
    return 0;

fail:
    cleanup = dual_display_deinit();
    return cleanup ? cleanup : ret;
}
