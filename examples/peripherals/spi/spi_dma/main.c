#include "bflb_mtimer.h"
#include "bflb_spi.h"
#include "dma_mgr.h"
#include "board.h"

#define SPI_MASTER_CASE 0
#define SPI_SLAVE_CASE  1
#define SPI_CASE_SELECT SPI_MASTER_CASE

struct bflb_device_s *spi0;
struct bflb_device_s *dma_tx;
static dma_mgr_periph_info_t dma_tx_info;
struct bflb_device_s *dma_rx;
static dma_mgr_periph_info_t dma_rx_info;

static ATTR_NOCACHE_NOINIT_RAM_SECTION uint32_t tx_buffer[256];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint32_t rx_buffer[256];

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
        tx_buffer[i] = i * 0x1010101;
        rx_buffer[i] = 0;
    }
}

int main(void)
{
    struct bflb_dma_channel_lli_transfer_s tx_transfers[1];
    struct bflb_dma_channel_lli_transfer_s rx_transfers[1];

    struct bflb_spi_config_s spi_cfg = {
#if (SPI_CASE_SELECT == SPI_MASTER_CASE)
        .freq = 1 * 1000 * 1000,
        .role = SPI_ROLE_MASTER,
#else
        .freq = 32 * 1000 * 1000,
        .role = SPI_ROLE_SLAVE,
#endif
        .mode = SPI_MODE3,
        .data_width = SPI_DATA_WIDTH_32BIT,
        .bit_order = SPI_BIT_MSB,
        .byte_order = SPI_BYTE_LSB,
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
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
    };

    struct bflb_dma_channel_config_s rx_config = {
        .direction = DMA_PERIPH_TO_MEMORY,
        .dst_req = DMA_REQUEST_NONE,
        .src_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_burst_count = DMA_BURST_INCR1,
        .dst_burst_count = DMA_BURST_INCR1,
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
    };

    board_spi0_gpio_init();
    sram_init();

    spi0 = bflb_device_get_by_name("spi0");
    bflb_spi_init(spi0, &spi_cfg);
    bflb_spi_link_txdma(spi0, true);
    bflb_spi_link_rxdma(spi0, true);

    printf("\n\rspi dma test\n\r");

    const dma_mgr_request_t request_dma_tx = { .periph = spi0, .event = DMA_MGR_EVENT_TX };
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
    const dma_mgr_request_t request_dma_rx = { .periph = spi0, .event = DMA_MGR_EVENT_RX };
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
    tx_transfers[0].nbytes = 256 * 4;

    rx_transfers[0].src_addr = (uint32_t)dma_rx_info.fifo_addr;
    rx_transfers[0].dst_addr = (uint32_t)rx_buffer;
    rx_transfers[0].nbytes = 256 * 4;

    bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 1, tx_transfers, 1);
    bflb_dma_channel_lli_reload(dma_rx, rx_llipool, 1, rx_transfers, 1);
    bflb_dma_channel_start(dma_tx);
    bflb_dma_channel_start(dma_rx);

    while (dma_tc_flag0 != 1) {
        bflb_mtimer_delay_ms(1);
    }
    while (dma_tc_flag1 != 1) {
        bflb_mtimer_delay_ms(1);
    }

    bflb_spi_link_txdma(spi0, false);
    bflb_spi_link_rxdma(spi0, false);
    bflb_dma_channel_stop(dma_tx);
    int dma_release_ret = dma_mgr_release_timeout(dma_tx, 100000U);
    if (dma_release_ret < 0) {
        printf("DMA release failed: %d\r\n", dma_release_ret);
        return dma_release_ret;
    }
    dma_tx = NULL;
    bflb_dma_channel_stop(dma_rx);
    dma_release_ret = dma_mgr_release_timeout(dma_rx, 100000U);
    if (dma_release_ret < 0) {
        printf("DMA release failed: %d\r\n", dma_release_ret);
        return dma_release_ret;
    }
    dma_rx = NULL;

    for (uint32_t i = 0; i < 256; i++) {
        if (rx_buffer[i] != tx_buffer[i]) {
            printf("error! index %ld: send 0x%08lX but read 0x%08lX\n\r", i, tx_buffer[i], rx_buffer[i]);
        }
    }

    printf("\n\rtest end\n\r");

    while (1) {
    }
}
