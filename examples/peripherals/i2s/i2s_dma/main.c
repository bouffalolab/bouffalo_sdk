#include "bflb_mtimer.h"
#include "bflb_i2s.h"
#include "dma_mgr.h"
#include "bflb_gpio.h"
#include "board.h"

#include "bflb_clock.h"

#define I2S_CHANMEL_MERGE_ENABLE 1

struct bflb_device_s *i2s0;
struct bflb_device_s *dma_tx;
static dma_mgr_periph_info_t dma_tx_info;
struct bflb_device_s *dma_rx;
static dma_mgr_periph_info_t dma_rx_info;

static ATTR_NOCACHE_NOINIT_RAM_SECTION uint16_t tx_buffer[256] __ALIGNED(4);
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint16_t rx_buffer[256] __ALIGNED(4);

static volatile uint8_t dma_tc_flag0 = 0;
static volatile uint8_t dma_tc_flag1 = 0;
struct bflb_dma_channel_lli_pool_s tx_llipool[1];
struct bflb_dma_channel_lli_pool_s rx_llipool[1];

void dma_tx_isr(void *arg)
{
    dma_tc_flag0++;
    printf("tc done\r\n");
}

void dma_rx_isr(void *arg)
{
    dma_tc_flag1++;
    printf("rx done\r\n");
}

void sram_init()
{
    uint32_t i;

    for (i = 0; i < 256; i++) {
        tx_buffer[i] = i;
        rx_buffer[i] = 0;
    }
}

int main(void)
{
    struct bflb_dma_channel_lli_transfer_s tx_transfers[1];
    struct bflb_dma_channel_lli_transfer_s rx_transfers[1];

    uint32_t num;

    struct bflb_i2s_config_s i2s_cfg = {
        .bclk_freq_hz = 32000 * 16 * 2, /* bclk = Sampling_rate * frame_width * channel_num */
        .role = I2S_ROLE_MASTER,
        .format_mode = I2S_MODE_LEFT_JUSTIFIED,
        .channel_mode = I2S_CHANNEL_MODE_NUM_2,
        .frame_width = I2S_SLOT_WIDTH_16,
        .data_width = I2S_SLOT_WIDTH_16,
        .fs_offset_cycle = 0,

        .tx_fifo_threshold = 0,
        .rx_fifo_threshold = 0,
    };

    struct bflb_dma_channel_config_s tx_config = {
        .direction = DMA_MEMORY_TO_PERIPH,
        .src_req = DMA_REQUEST_NONE,
        .src_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .src_burst_count = DMA_BURST_INCR1,
        .dst_burst_count = DMA_BURST_INCR1,
#if I2S_CHANMEL_MERGE_ENABLE
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
#else
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
#endif
    };

    struct bflb_dma_channel_config_s rx_config = {
        .direction = DMA_PERIPH_TO_MEMORY,
        .dst_req = DMA_REQUEST_NONE,
        .src_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_burst_count = DMA_BURST_INCR1,
        .dst_burst_count = DMA_BURST_INCR1,
#if I2S_CHANMEL_MERGE_ENABLE
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
#else
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
#endif
    };

    sram_init();
    /* gpio init */
    board_i2s_gpio_init();

    i2s0 = bflb_device_get_by_name("i2s0");
    /* i2s init */
    bflb_i2s_init(i2s0, &i2s_cfg);
    /* enable dma */
    bflb_i2s_link_txdma(i2s0, true);
    bflb_i2s_link_rxdma(i2s0, true);

    printf("\n\ri2s dma test\n\r");

    const dma_mgr_request_t request_dma_tx = { .periph = i2s0, .event = DMA_MGR_EVENT_TX };
    int ret_dma_tx = dma_mgr_request(&request_dma_tx, &dma_tx);
    if (ret_dma_tx == 0) {
        ret_dma_tx = dma_mgr_get_periph_info(dma_tx, &dma_tx_info);
        if (ret_dma_tx < 0) {
            (void)dma_mgr_release(dma_tx);
            dma_tx = NULL;
        }
    }
    if (ret_dma_tx < 0) {
        printf("DMA allocation failed: %d\r\n", ret_dma_tx);
        return ret_dma_tx;
    }
    const dma_mgr_request_t request_dma_rx = { .periph = i2s0, .event = DMA_MGR_EVENT_RX };
    int ret_dma_rx = dma_mgr_request(&request_dma_rx, &dma_rx);
    if (ret_dma_rx == 0) {
        ret_dma_rx = dma_mgr_get_periph_info(dma_rx, &dma_rx_info);
        if (ret_dma_rx < 0) {
            (void)dma_mgr_release(dma_rx);
            dma_rx = NULL;
        }
    }
    if (ret_dma_rx < 0) {
        printf("DMA allocation failed: %d\r\n", ret_dma_rx);
        bflb_dma_channel_stop(dma_tx);
        int dma_release_ret = dma_mgr_release_timeout(dma_tx, 100000U);
        if (dma_release_ret < 0) {
            printf("DMA release failed: %d\r\n", dma_release_ret);
            return dma_release_ret;
        }
        dma_tx = NULL;
        return ret_dma_rx;
    }

    tx_config.dst_req = dma_tx_info.request_id;
    bflb_dma_channel_init(dma_tx, &tx_config);
    rx_config.src_req = dma_rx_info.request_id;
    bflb_dma_channel_init(dma_rx, &rx_config);

    bflb_dma_channel_irq_attach(dma_tx, dma_tx_isr, NULL);
    bflb_dma_channel_irq_attach(dma_rx, dma_rx_isr, NULL);

    tx_transfers[0].src_addr = (uint32_t)tx_buffer;
    tx_transfers[0].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[0].nbytes = sizeof(tx_buffer);

    rx_transfers[0].src_addr = (uint32_t)dma_rx_info.fifo_addr;
    rx_transfers[0].dst_addr = (uint32_t)rx_buffer;
    rx_transfers[0].nbytes = sizeof(rx_buffer);

    num = bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 1, tx_transfers, 1);
    bflb_dma_channel_lli_link_head(dma_tx, tx_llipool, num);
    num = bflb_dma_channel_lli_reload(dma_rx, rx_llipool, 1, rx_transfers, 1);
    bflb_dma_channel_lli_link_head(dma_rx, rx_llipool, num);
    bflb_dma_channel_start(dma_tx);
    bflb_dma_channel_start(dma_rx);

#if I2S_CHANMEL_MERGE_ENABLE
    /* enable channel merge */
    bflb_i2s_feature_control(i2s0, I2S_CMD_CHANNEL_LR_MERGE, true);
#endif

    /* enable i2s tx and rx */
    bflb_i2s_feature_control(i2s0, I2S_CMD_ENABLE_CONTROL, I2S_ARG_CMD_MASTER | I2S_ARG_CMD_TX | I2S_ARG_CMD_RX);

    printf("\n\rtest end\n\r");

    while (1) {
    }
}
