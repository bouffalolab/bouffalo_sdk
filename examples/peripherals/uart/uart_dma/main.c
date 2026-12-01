#include "bflb_mtimer.h"
#include "dma_mgr.h"
#include "bflb_uart.h"
#include "bflb_l1c.h"
#include "board.h"

struct bflb_device_s *uartx;
struct bflb_device_s *dma_tx;
static dma_mgr_periph_info_t dma_tx_info;
struct bflb_device_s *dma_rx;
static dma_mgr_periph_info_t dma_rx_info;

static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t src_buffer[4100];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t src2_buffer[4100];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t src3_buffer[4100];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t receive_buffer[50] = { 0 };

static volatile uint8_t dma_tc_flag0 = 0;
static volatile uint8_t dma_tc_flag1 = 0;
struct bflb_dma_channel_lli_pool_s tx_llipool[20]; /* max trasnfer size 4064 * 20 */
struct bflb_dma_channel_lli_pool_s rx_llipool[20];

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
    memset(src_buffer, 'a', 4100);
    src_buffer[3999] = 'B';
    src_buffer[4095] = 'A';
    src_buffer[4096] = 'B';
    src_buffer[4097] = 'C';
    src_buffer[4098] = 'D';
    src_buffer[4099] = 'E';

    memset(src2_buffer, 'c', 4100);
    memset(src3_buffer, 'd', 4100);
}

int main(void)
{
    board_uartx_gpio_init();
    sram_init();

    uartx = bflb_device_get_by_name(DEFAULT_TEST_UART);

    struct bflb_uart_config_s cfg;

    cfg.baudrate = 2000000;
    cfg.data_bits = UART_DATA_BITS_8;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.parity = UART_PARITY_NONE;
    cfg.flow_ctrl = 0;
    cfg.tx_fifo_threshold = 7;
    cfg.rx_fifo_threshold = 0;
    cfg.bit_order = UART_LSB_FIRST;
    bflb_uart_init(uartx, &cfg);
    bflb_uart_link_txdma(uartx, true);
    bflb_uart_link_rxdma(uartx, true);

    const dma_mgr_request_t request_dma_tx = { .periph = uartx, .event = DMA_MGR_EVENT_TX };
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
    const dma_mgr_request_t request_dma_rx = { .periph = uartx, .event = DMA_MGR_EVENT_RX };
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

    struct bflb_dma_channel_config_s config;

    config.direction = DMA_MEMORY_TO_PERIPH;
    config.src_req = DMA_REQUEST_NONE;
    config.src_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    config.dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    config.src_burst_count = DMA_BURST_INCR1;
    config.dst_burst_count = DMA_BURST_INCR1;
    config.src_width = DMA_DATA_WIDTH_8BIT;
    config.dst_width = DMA_DATA_WIDTH_8BIT;
    config.dst_req = dma_tx_info.request_id;
    bflb_dma_channel_init(dma_tx, &config);

    struct bflb_dma_channel_config_s rxconfig;

    rxconfig.direction = DMA_PERIPH_TO_MEMORY;
    rxconfig.dst_req = DMA_REQUEST_NONE;
    rxconfig.src_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    rxconfig.dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    rxconfig.src_burst_count = DMA_BURST_INCR1;
    rxconfig.dst_burst_count = DMA_BURST_INCR1;
    rxconfig.src_width = DMA_DATA_WIDTH_8BIT;
    rxconfig.dst_width = DMA_DATA_WIDTH_8BIT;
    rxconfig.src_req = dma_rx_info.request_id;
    bflb_dma_channel_init(dma_rx, &rxconfig);

    bflb_dma_channel_irq_attach(dma_tx, dma_tx_isr, NULL);
    bflb_dma_channel_irq_attach(dma_rx, dma_rx_isr, NULL);

    struct bflb_dma_channel_lli_transfer_s tx_transfers[3];

    tx_transfers[0].src_addr = (uint32_t)src_buffer;
    tx_transfers[0].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[0].nbytes = 4100;

    tx_transfers[1].src_addr = (uint32_t)src2_buffer;
    tx_transfers[1].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[1].nbytes = 4100;

    tx_transfers[2].src_addr = (uint32_t)src3_buffer;
    tx_transfers[2].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[2].nbytes = 4100;

    struct bflb_dma_channel_lli_transfer_s rx_transfers[1];
    rx_transfers[0].src_addr = (uint32_t)dma_rx_info.fifo_addr;
    rx_transfers[0].dst_addr = (uint32_t)receive_buffer;
    rx_transfers[0].nbytes = 50;

    bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 20, tx_transfers, 3);
    bflb_dma_channel_lli_reload(dma_rx, rx_llipool, 20, rx_transfers, 1);
    bflb_dma_channel_start(dma_tx);
    bflb_dma_channel_start(dma_rx);

    while (dma_tc_flag0 != 3) {
        bflb_mtimer_delay_ms(1);
    }
    while (dma_tc_flag1 == 0) {
    }
    bflb_uart_link_txdma(uartx, false);
    bflb_uart_link_rxdma(uartx, false);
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

    for (uint8_t i = 0; i < 50; i++) {
        printf("receive data:%02x\r\n", receive_buffer[i]);
    }
    while (1) {
        bflb_mtimer_delay_ms(2000);
    }
}
