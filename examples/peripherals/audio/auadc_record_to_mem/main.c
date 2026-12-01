#include "bflb_auadc.h"
#include "bflb_gpio.h"
#include "dma_mgr.h"
#include "board.h"

#define AUADC_SAMPLING_NUM (48 * 1024)

static __attribute((aligned(32))) uint16_t record_buff[AUADC_SAMPLING_NUM];
static struct bflb_dma_channel_lli_pool_s lli_pool[20];

/* audio adc config */
struct bflb_auadc_init_config_s auadc_init_cfg = {
    .sampling_rate = AUADC_SAMPLING_RATE_48K,
#ifdef CONFIG_AUDIO_MIC_PDM_MODE
    .input_mode = AUADC_INPUT_MODE_PDM_L,
#else
    .input_mode = AUADC_INPUT_MODE_ADC,
#endif
    .data_format = AUADC_DATA_FORMAT_16BIT,
    .fifo_threshold = 3,
};

/* audio adc analog config */
#ifndef CONFIG_AUDIO_MIC_PDM_MODE
struct bflb_auadc_adc_init_config_s auadc_analog_init_cfg = {
    .auadc_analog_en = true,
    .adc_mode = AUADC_ADC_MODE_AUDIO,
    .adc_pga_mode = AUADC_ADC_PGA_MODE_AC_DIFFER,
    .adc_pga_posi_ch = AUADC_ADC_ANALOG_CH_4,
    .adc_pga_nega_ch = AUADC_ADC_ANALOG_CH_7,
    .adc_pga_gain = 30,
};
#endif

struct bflb_device_s *auadc_hd;
struct bflb_device_s *auadc_dma_hd;
static dma_mgr_periph_info_t auadc_dma_hd_info;

void audio_dma_callback(void *arg)
{
    bflb_l1c_dcache_invalidate_range(record_buff, sizeof(record_buff));
    printf("auadc record end\r\n");
}

void auadc_init(void)
{
    /* auadc init */
    auadc_hd = bflb_device_get_by_name("auadc");
    bflb_auadc_init(auadc_hd, &auadc_init_cfg);
#ifndef CONFIG_AUDIO_MIC_PDM_MODE
    bflb_auadc_adc_init(auadc_hd, &auadc_analog_init_cfg);
#endif
    /* set volume */
    bflb_auadc_feature_control(auadc_hd, AUADC_CMD_SET_VOLUME_VAL, (size_t)(0));
    /* auadc enable dma */
    bflb_auadc_link_rxdma(auadc_hd, true);
}

int auadc_dma_init(void)
{
    struct bflb_dma_channel_lli_transfer_s transfers[1];
    struct bflb_dma_channel_config_s auadc_dma_cfg;

    auadc_dma_cfg.direction = DMA_PERIPH_TO_MEMORY;
    auadc_dma_cfg.dst_req = DMA_REQUEST_NONE;
    auadc_dma_cfg.src_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    auadc_dma_cfg.dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    auadc_dma_cfg.src_burst_count = DMA_BURST_INCR4;
    auadc_dma_cfg.dst_burst_count = DMA_BURST_INCR4;
    auadc_dma_cfg.src_width = DMA_DATA_WIDTH_16BIT;
    auadc_dma_cfg.dst_width = DMA_DATA_WIDTH_16BIT;

    const dma_mgr_request_t request_auadc_dma_hd = { .periph = auadc_hd, .event = DMA_MGR_EVENT_RX };
    int ret_auadc_dma_hd = dma_mgr_request(&request_auadc_dma_hd, &auadc_dma_hd);
    if (ret_auadc_dma_hd == 0) {
        ret_auadc_dma_hd = dma_mgr_get_periph_info(auadc_dma_hd, &auadc_dma_hd_info);
        if (ret_auadc_dma_hd < 0) {
            (void)dma_mgr_release(auadc_dma_hd);
            auadc_dma_hd = NULL;
        }
    }
    if (ret_auadc_dma_hd < 0) {
        printf("DMA allocation failed: %d\r\n", ret_auadc_dma_hd);
        return ret_auadc_dma_hd;
    }
    auadc_dma_cfg.src_req = auadc_dma_hd_info.request_id;
    bflb_dma_channel_init(auadc_dma_hd, &auadc_dma_cfg);
    bflb_dma_channel_irq_attach(auadc_dma_hd, audio_dma_callback, NULL);

    transfers[0].src_addr = (uint32_t)auadc_dma_hd_info.fifo_addr;
    transfers[0].dst_addr = (uint32_t)record_buff;
    transfers[0].nbytes = sizeof(record_buff);

    bflb_dma_channel_lli_reload(auadc_dma_hd, lli_pool, 20, transfers, 1);
    return 0;
}

int main(void)
{
    /* board init */
    printf("auadc record to mem start \r\n");

    /* gpio init */
    board_auadc_gpio_init();

    /* auadc init */
    auadc_init();

    /* dma init and start */
    int ret = auadc_dma_init();
    if (ret < 0) {
        return ret;
    }
    bflb_dma_channel_start(auadc_dma_hd);

    /* auadc start */
    bflb_auadc_feature_control(auadc_hd, AUADC_CMD_RECORD_START, 0);

    printf("Wait for dma to complete... \r\n");

    while (bflb_dma_channel_isbusy(auadc_dma_hd)) {}
    bflb_auadc_feature_control(auadc_hd, AUADC_CMD_RECORD_STOP, 0);
    ret = dma_mgr_release_timeout(auadc_dma_hd, 100000U);
    if (ret < 0) {
        printf("DMA release failed: %d\r\n", ret);
        return ret;
    }
    auadc_dma_hd = NULL;

    while (1) {
        bflb_mtimer_delay_ms(100);
    }
}
