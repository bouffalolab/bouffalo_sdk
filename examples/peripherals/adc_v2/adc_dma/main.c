#include "bflb_adc_v2.h"
#include "bflb_mtimer.h"
#include "dma_mgr.h"
#include "board.h"

struct bflb_adc_channel_s chan[] = {
    {.pos_chan = ADC_EXTERNAL_CHANNEL_0, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO0 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_1, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO1 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_2, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO2 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_3, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO3 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_4, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO4 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_5, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO5 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_0, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO0 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_1, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO1 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_2, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO2 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_3, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO3 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_4, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO4 -> GND */
    {.pos_chan = ADC_EXTERNAL_CHANNEL_5, .neg_chan = ADC_EXTERNAL_CHANNEL_NULL,}, /* GPIO5 -> GND */
};

struct bflb_device_s *dma;
static dma_mgr_periph_info_t dma_info;
struct bflb_device_s *adc;
__attribute__((aligned(32))) uint32_t raw_data[12];
struct bflb_adc_result_s result;
volatile int dma_tc_flag = 0;
struct bflb_dma_channel_lli_pool_s lli[1]; /* max trasnfer size 4064 * 1 */

void dma_isr(void *arg)
{
    dma_tc_flag++;
    printf("dma isr\r\n");
}

int main(void)
{
    board_adc_gpio_init();

    adc = bflb_device_get_by_name(BFLB_NAME_ADC_V2_0);
    printf("adc = 0x%08lX\r\n", adc);

    struct bflb_adc_config_s cfg;
    cfg.scan_conv_mode = true;
    cfg.continuous_conv_mode = false;
    cfg.differential_mode = false;
    cfg.resolution = ADC_RESOLUTION_14B;
    cfg.vref = ADC_VREF_INTERNAL_1P25;

    if (bflb_adc_init(adc, &cfg) < 0) {
        printf("Failed to initialize ADC\r\n");
        return -1;
    }
    bflb_adc_channel_config_external(adc, chan, sizeof(chan) / sizeof(chan[0]));
    bflb_adc_feature_control(adc, ADC_CMD_SET_THRE_DMA_REGULAR, ADC_THRE_FOR_DMA_4);
    bflb_adc_link_rxdma(adc, true);

    const dma_mgr_request_t request_dma = { .periph = adc, .event = DMA_MGR_EVENT_RX };
    int ret_dma = dma_mgr_request(&request_dma, &dma);
    if (ret_dma == 0) {
        ret_dma = dma_mgr_get_periph_info(dma, &dma_info);
        if (ret_dma < 0) {
            (void)dma_mgr_release(dma);
            dma = NULL;
        }
    }
    if (ret_dma < 0) {
        printf("DMA allocation failed: %d\r\n", ret_dma);
        return ret_dma;
    }
    struct bflb_dma_channel_config_s config;
    config.direction = DMA_PERIPH_TO_MEMORY;
    config.dst_req = DMA_REQUEST_NONE;
    config.src_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    config.dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    config.src_burst_count = DMA_BURST_INCR4;
    config.dst_burst_count = DMA_BURST_INCR4;
    config.src_width = DMA_DATA_WIDTH_32BIT;
    config.dst_width = DMA_DATA_WIDTH_32BIT;
    config.src_req = dma_info.request_id;
    bflb_dma_channel_init(dma, &config);
    bflb_dma_channel_irq_attach(dma, dma_isr, NULL);
    struct bflb_dma_channel_lli_transfer_s transfers[1];
    transfers[0].src_addr = (uint32_t)dma_info.fifo_addr;
    transfers[0].dst_addr = (uint32_t)raw_data;
    transfers[0].nbytes = sizeof(raw_data);
    bflb_dma_channel_lli_reload(dma, lli, 1, transfers, 1);
    bflb_dma_channel_start(dma);

    bflb_adc_start_conversion(adc);
    while (dma_tc_flag == 0);
    bflb_adc_stop_conversion(adc);
    bflb_dma_channel_stop(dma);
    int dma_release_ret = dma_mgr_release_timeout(dma, 100000U);
    if (dma_release_ret < 0) {
        printf("DMA release failed: %d\r\n", dma_release_ret);
        return dma_release_ret;
    }
    dma = NULL;

    bflb_l1c_dcache_invalidate_range(raw_data, sizeof(raw_data));
    for (int i = 0; i < sizeof(chan) / sizeof(chan[0]); i++) {
        bflb_adc_parse_result(adc, &raw_data[i], &result, 1);
        printf("raw_data = 0x%08lX, pos=%d, neg=%d, millivolt=%d\r\n", raw_data, result.pos_chan, result.neg_chan, result.millivolt);
    }
    printf("ADC scan mode by dma test complete\r\n");

    while (1) {
        bflb_mtimer_delay_ms(1000);
    }
}
