#include "bflb_adc.h"
#include "bflb_mtimer.h"
#include "dma_mgr.h"
#include "board.h"

struct bflb_device_s *adc;
struct bflb_device_s *dma_channel;
static dma_mgr_periph_info_t dma_channel_info;

#define TEST_ADC_CHANNEL_0  1
#define TEST_ADC_CHANNEL_1  1
#define TEST_ADC_CHANNEL_2  1
#define TEST_ADC_CHANNEL_3  1
#define TEST_ADC_CHANNEL_4  1
#define TEST_ADC_CHANNEL_5  1
#define TEST_ADC_CHANNEL_6  1
#define TEST_ADC_CHANNEL_7  1
#define TEST_ADC_CHANNEL_8  1
#define TEST_ADC_CHANNEL_9  1
#define TEST_ADC_CHANNEL_10 1

#define TEST_ADC_CHANNELS   (TEST_ADC_CHANNEL_0 + \
                           TEST_ADC_CHANNEL_1 +   \
                           TEST_ADC_CHANNEL_2 +   \
                           TEST_ADC_CHANNEL_3 +   \
                           TEST_ADC_CHANNEL_4 +   \
                           TEST_ADC_CHANNEL_5 +   \
                           TEST_ADC_CHANNEL_6 +   \
                           TEST_ADC_CHANNEL_7 +   \
                           TEST_ADC_CHANNEL_8 +   \
                           TEST_ADC_CHANNEL_9 +   \
                           TEST_ADC_CHANNEL_10)

struct bflb_adc_channel_s chan[] = {
#if TEST_ADC_CHANNEL_0
    { .pos_chan = ADC_CHANNEL_0,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_1
    { .pos_chan = ADC_CHANNEL_1,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_2
    { .pos_chan = ADC_CHANNEL_2,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_3
    { .pos_chan = ADC_CHANNEL_3,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_4
    { .pos_chan = ADC_CHANNEL_4,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_5
    { .pos_chan = ADC_CHANNEL_5,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_6
    { .pos_chan = ADC_CHANNEL_6,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_7
    { .pos_chan = ADC_CHANNEL_7,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_8
    { .pos_chan = ADC_CHANNEL_8,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_9
    { .pos_chan = ADC_CHANNEL_9,
      .neg_chan = ADC_CHANNEL_GND },
#endif
#if TEST_ADC_CHANNEL_10
    { .pos_chan = ADC_CHANNEL_10,
      .neg_chan = ADC_CHANNEL_GND },
#endif
};

static volatile uint8_t dma_tc_flag0 = 0;

#define TEST_COUNT (16 + 10) /* must drop 10 counts */

ATTR_NOCACHE_NOINIT_RAM_SECTION uint32_t raw_data[TEST_COUNT];
struct bflb_adc_result_s result[TEST_COUNT];

struct bflb_dma_channel_lli_pool_s lli[1]; /* max trasnfer size 4064 * 1 */

void dma_channel_isr(void *arg)
{
    dma_tc_flag0++;
    printf("tc done\r\n");
}

int main(void)
{
    board_adc_gpio_init();

    adc = bflb_device_get_by_name("adc");

    /* adc clock = XCLK / 2 / 32 */
    struct bflb_adc_config_s cfg;
    cfg.clk_div = ADC_CLK_DIV_32;
    cfg.scan_conv_mode = false; /* do not support scan mode */
    cfg.continuous_conv_mode = true; /* do not support single mode */
    cfg.differential_mode = false;
    cfg.resolution = ADC_RESOLUTION_16B;
    cfg.vref = ADC_VREF_3P2V;

    bflb_adc_init(adc, &cfg);
    bflb_adc_link_rxdma(adc, true);

    const dma_mgr_request_t request_dma_channel = { .periph = adc, .event = DMA_MGR_EVENT_RX };
    int ret_dma_channel = dma_mgr_request(&request_dma_channel, &dma_channel);
    if (ret_dma_channel == 0) {
        ret_dma_channel = dma_mgr_get_periph_info(dma_channel, &dma_channel_info);
        if (ret_dma_channel < 0) {
            (void)dma_mgr_release(dma_channel);
            dma_channel = NULL;
        }
    }
    if (ret_dma_channel < 0) {
        printf("DMA allocation failed: %d\r\n", ret_dma_channel);
        return ret_dma_channel;
    }

    struct bflb_dma_channel_config_s config;

    config.direction = DMA_PERIPH_TO_MEMORY;
    config.dst_req = DMA_REQUEST_NONE;
    config.src_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    config.dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    config.src_burst_count = DMA_BURST_INCR1;
    config.dst_burst_count = DMA_BURST_INCR1;
    config.src_width = DMA_DATA_WIDTH_32BIT;
    config.dst_width = DMA_DATA_WIDTH_32BIT;
    config.src_req = dma_channel_info.request_id;
    bflb_dma_channel_init(dma_channel, &config);

    bflb_dma_channel_irq_attach(dma_channel, dma_channel_isr, NULL);

    for (size_t i = 0; i < TEST_ADC_CHANNELS; i++) {
        struct bflb_dma_channel_lli_transfer_s transfers[1];
        printf("ch :%d\r\n", i);

        bflb_adc_feature_control(adc, ADC_CMD_CLR_FIFO, 0);

        bflb_adc_channel_config(adc, &chan[i], 1);

        dma_tc_flag0 = 0;
        memset(raw_data, 0, sizeof(raw_data));

        transfers[0].src_addr = (uint32_t)dma_channel_info.fifo_addr;
        transfers[0].dst_addr = (uint32_t)raw_data;
        transfers[0].nbytes = sizeof(raw_data);

        bflb_dma_channel_lli_reload(dma_channel, lli, 1, transfers, 1);
        bflb_dma_channel_start(dma_channel);

        bflb_adc_start_conversion(adc);

        while (dma_tc_flag0 != 1) {
            bflb_mtimer_delay_ms(1);
        }

        bflb_adc_stop_conversion(adc);
        bflb_mtimer_delay_ms(10);

        bflb_adc_parse_result(adc, raw_data, result, TEST_COUNT);

        for (size_t j = 10; j < TEST_COUNT; j++) {
            printf("raw data:%08x\r\n", raw_data[j]);
            printf("pos chan %d,%d mv \r\n", result[j].pos_chan, result[j].millivolt);
        }
    }
    bflb_dma_channel_stop(dma_channel);
    int dma_release_ret = dma_mgr_release_timeout(dma_channel, 100000U);
    if (dma_release_ret < 0) {
        printf("DMA release failed: %d\r\n", dma_release_ret);
        return dma_release_ret;
    }
    dma_channel = NULL;

    bflb_adc_deinit(adc);

    while (1) {
    }
}
