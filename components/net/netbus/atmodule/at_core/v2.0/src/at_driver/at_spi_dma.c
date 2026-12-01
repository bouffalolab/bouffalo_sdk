/* Private to the BL616DK AT driver with DMA0 channels 2 and 3 reserved. */
#include "at_spi_dma.h"
#include "bflb_dma.h"
#include "bflb_mtimer.h"
#include "bflb_spi.h"
#include "hardware/bl616.h"
#include "hardware/dma_reg.h"
#include "FreeRTOS.h"
#include "task.h"

/* 2 command bytes and 8 address bytes precede the payload. */
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t spi_dma_tx[AT_SPI_DMA_MAX_PAYLOAD + 10];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t spi_dma_rx[AT_SPI_DMA_MAX_PAYLOAD + 10];
static ATTR_NOCACHE_NOINIT_RAM_SECTION struct bflb_dma_channel_lli_pool_s spi_lli[2][2];
static struct bflb_device_s *spi_tx_dma, *spi_rx_dma;

bool at_spi_dma_open(unsigned mode)
{
    struct bflb_device_s *a = bflb_device_get_by_name("dma0_ch2");
    struct bflb_device_s *b = bflb_device_get_by_name("dma0_ch3");
    if (!a || !b || bflb_dma_channel_isbusy(a) || bflb_dma_channel_isbusy(b)) return false;
    spi_tx_dma = mode == 1 ? a : b;
    spi_rx_dma = mode == 1 ? b : a;
    return true;
}

static void spi_dma_stop(struct bflb_device_s *spi)
{
    bflb_spi_link_txdma(spi, false);
    bflb_spi_link_rxdma(spi, false);
    bflb_dma_channel_stop(spi_tx_dma);
    bflb_dma_channel_stop(spi_rx_dma);
    bflb_spi_feature_control(spi, SPI_CMD_CLEAR_TX_FIFO, 0);
    bflb_spi_feature_control(spi, SPI_CMD_CLEAR_RX_FIFO, 0);
}

void at_spi_dma_close(struct bflb_device_s *spi)
{
    if (!spi_tx_dma) return;
    spi_dma_stop(spi);
    bflb_dma_channel_deinit(spi_tx_dma);
    bflb_dma_channel_deinit(spi_rx_dma);
    spi_tx_dma = NULL;
    spi_rx_dma = NULL;
}

bool at_spi_dma_get_buffers(uint8_t **tx, uint8_t **rx)
{
    if (!spi_tx_dma) return false;
    *tx = spi_dma_tx;
    *rx = spi_dma_rx;
    return true;
}

int at_spi_dma_exchange(struct bflb_device_s *spi, unsigned n)
{
    const struct bflb_dma_channel_config_s tx = {
        .direction = DMA_MEMORY_TO_PERIPH, .src_req = DMA_REQUEST_NONE,
        .dst_req = DMA_REQUEST_SPI0_TX, .src_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_width = DMA_DATA_WIDTH_8BIT, .dst_width = DMA_DATA_WIDTH_8BIT,
    };
    const struct bflb_dma_channel_config_s rx = {
        .direction = DMA_PERIPH_TO_MEMORY, .src_req = DMA_REQUEST_SPI0_RX,
        .dst_req = DMA_REQUEST_NONE, .dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_width = DMA_DATA_WIDTH_8BIT, .dst_width = DMA_DATA_WIDTH_8BIT,
    };
    struct bflb_dma_channel_lli_transfer_s tx_transfer = {
        .src_addr = (uintptr_t)spi_dma_tx, .dst_addr = DMA_ADDR_SPI0_TDR, .nbytes = n,
    };
    struct bflb_dma_channel_lli_transfer_s rx_transfer = {
        .src_addr = DMA_ADDR_SPI0_RDR, .dst_addr = (uintptr_t)spi_dma_rx, .nbytes = n,
    };
    bflb_dma_channel_init(spi_tx_dma, &tx);
    bflb_dma_channel_init(spi_rx_dma, &rx);
    if (bflb_dma_channel_lli_reload(spi_tx_dma, spi_lli[0], 2, &tx_transfer, 1) < 0 ||
        bflb_dma_channel_lli_reload(spi_rx_dma, spi_lli[1], 2, &rx_transfer, 1) < 0) return -1;

    /* Poll only our raw status bits and leave the shared IRQ handler untouched. */
    bflb_dma_channel_tcint_mask(spi_tx_dma, true);
    bflb_dma_channel_tcint_mask(spi_rx_dma, true);
    const uint32_t channels = (1u << 2) | (1u << 3);
    bflb_spi_link_rxdma(spi, true);
    bflb_dma_channel_start(spi_rx_dma);
    bflb_dma_channel_start(spi_tx_dma);
    bflb_spi_link_txdma(spi, true);
    uint64_t start = bflb_mtimer_get_time_ms();
    int ret = -1;
    while (bflb_mtimer_get_time_ms() - start < 2000) {
        if (getreg32(DMA_BASE + DMA_RAWINTERRORSTATUS_OFFSET) & channels) break;
        if ((getreg32(DMA_BASE + DMA_RAWINTTCSTATUS_OFFSET) & channels) == channels &&
            !bflb_spi_isbusy(spi)) {
            ret = bflb_spi_feature_control(spi, SPI_CMD_READ_FIFO_ERROR_FLAG, 0) ? -1 : 0;
            break;
        }
        vTaskDelay(1);
    }
    spi_dma_stop(spi);
    return ret;
}
