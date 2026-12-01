#include "bflb_mtimer.h"
#include "bflb_i2c.h"
#include "dma_mgr.h"
#include "board.h"

#define EEPROM_TRANSFER_LENGTH 32
#define EEPROM_SELECT_PAGE0    (0 << 5)

struct bflb_device_s *i2c0;
struct bflb_device_s *dma_tx;
static dma_mgr_periph_info_t dma_tx_info;
struct bflb_device_s *dma_rx;
static dma_mgr_periph_info_t dma_rx_info;

static ATTR_NOCACHE_NOINIT_RAM_SECTION uint32_t send_buffer[8];
static ATTR_NOCACHE_NOINIT_RAM_SECTION uint32_t receive_buffer[8];
static volatile uint32_t dma_tc_flag0 = 0;
static volatile uint32_t dma_tc_flag1 = 0;

struct bflb_dma_channel_lli_pool_s tx_llipool[20]; /* max trasnfer size 4064 * 20 */

void dma_tx_isr(void *arg)
{
    dma_tc_flag0++;
    printf("Send done\r\n");
}

void dma_rx_isr(void *arg)
{
    dma_tc_flag1++;
    printf("Receive done\r\n");
}

int main(void)
{
    struct bflb_i2c_msg_s msgs[2];
    uint8_t subaddr[2] = { 0x00, EEPROM_SELECT_PAGE0};

    board_i2c0_gpio_init();

    /* Send and receive buffer init */
    for (size_t i = 0; i < 32; i++) {
        ((uint8_t *)send_buffer)[i] = i;
        ((uint8_t *)receive_buffer)[i] = 0;
    }

    i2c0 = bflb_device_get_by_name("i2c0");

    bflb_i2c_init(i2c0, 400000);
    bflb_i2c_link_txdma(i2c0, true);
    bflb_i2c_link_rxdma(i2c0, true);

    /* Write page 0 */
    const dma_mgr_request_t request_dma_tx = { .periph = i2c0, .event = DMA_MGR_EVENT_TX };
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

    struct bflb_dma_channel_config_s tx_config;

    tx_config.direction = DMA_MEMORY_TO_PERIPH;
    tx_config.src_req = DMA_REQUEST_NONE;
    tx_config.src_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    tx_config.dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    tx_config.src_burst_count = DMA_BURST_INCR1;
    tx_config.dst_burst_count = DMA_BURST_INCR1;
    tx_config.src_width = DMA_DATA_WIDTH_32BIT;
    tx_config.dst_width = DMA_DATA_WIDTH_32BIT;
    tx_config.dst_req = dma_tx_info.request_id;
    bflb_dma_channel_init(dma_tx, &tx_config);

    bflb_dma_channel_irq_attach(dma_tx, dma_tx_isr, NULL);

#if defined(BL616CL)
    struct bflb_dma_channel_lli_transfer_s tx_transfers[2];
    tx_transfers[0].src_addr = (uint32_t)subaddr;
    tx_transfers[0].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[0].nbytes = 4;

    tx_transfers[1].src_addr = (uint32_t)send_buffer;
    tx_transfers[1].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[1].nbytes = 32;
    bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 20, tx_transfers, 2);
#else
    struct bflb_dma_channel_lli_transfer_s tx_transfers[1];
    tx_transfers[0].src_addr = (uint32_t)send_buffer;
    tx_transfers[0].dst_addr = (uint32_t)dma_tx_info.fifo_addr;
    tx_transfers[0].nbytes = 32;
    bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 20, tx_transfers, 1);
#endif

    msgs[0].addr = 0x50;
    msgs[0].flags = I2C_M_NOSTOP;
#if defined(BL616CL)
    msgs[0].buffer = NULL;
#else
    msgs[0].buffer = subaddr;
#endif
    msgs[0].length = 2;

    msgs[1].addr = 0x50;
    msgs[1].flags = I2C_M_DMA;
    msgs[1].buffer = NULL;
    msgs[1].length = 32;
    bflb_i2c_transfer(i2c0, msgs, 2);

    bflb_dma_channel_start(dma_tx);

    while (dma_tc_flag0 == 0) {
    }
    while ((bflb_i2c_get_intstatus(i2c0) & I2C_INTSTS_END) == 0) {
    }
    bflb_i2c_deinit(i2c0);

    printf("write over\r\n");
    bflb_mtimer_delay_ms(100);

    /* Read page 0 */
    const dma_mgr_request_t request_dma_rx = { .periph = i2c0, .event = DMA_MGR_EVENT_RX };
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

    struct bflb_dma_channel_config_s rx_config;

    rx_config.direction = DMA_PERIPH_TO_MEMORY;
    rx_config.dst_req = DMA_REQUEST_NONE;
    rx_config.src_addr_inc = DMA_ADDR_INCREMENT_DISABLE;
    rx_config.dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE;
    rx_config.src_burst_count = DMA_BURST_INCR1;
    rx_config.dst_burst_count = DMA_BURST_INCR1;
    rx_config.src_width = DMA_DATA_WIDTH_32BIT;
    rx_config.dst_width = DMA_DATA_WIDTH_32BIT;
    rx_config.src_req = dma_rx_info.request_id;
    bflb_dma_channel_init(dma_rx, &rx_config);

    bflb_dma_channel_irq_attach(dma_rx, dma_rx_isr, NULL);

    struct bflb_dma_channel_lli_pool_s rx_llipool[20];
    struct bflb_dma_channel_lli_transfer_s rx_transfers[1];
    rx_transfers[0].src_addr = (uint32_t)dma_rx_info.fifo_addr;
    rx_transfers[0].dst_addr = (uint32_t)receive_buffer;
    rx_transfers[0].nbytes = 32;

#if defined(BL616CL)
    bflb_dma_channel_lli_reload(dma_tx, tx_llipool, 20, tx_transfers, 1);
#endif
    bflb_dma_channel_lli_reload(dma_rx, rx_llipool, 20, rx_transfers, 1);

    msgs[1].addr = 0x50;
    msgs[1].flags = I2C_M_DMA | I2C_M_READ;
    msgs[1].buffer = NULL;
    msgs[1].length = 32;
    bflb_i2c_transfer(i2c0, msgs, 2);

#if defined(BL616CL)
    bflb_dma_channel_start(dma_tx);
#endif
    bflb_dma_channel_start(dma_rx);

    while (dma_tc_flag1 == 0) {
    }
    while ((bflb_i2c_get_intstatus(i2c0) & I2C_INTSTS_END) == 0) {
    }
    bflb_i2c_deinit(i2c0);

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

    printf("read over\r\n");

    /* Check read data */
    for (uint8_t i = 0; i < 32; i++) {
        if (((uint8_t *)send_buffer)[i] != ((uint8_t *)receive_buffer)[i]) {
            printf("check fail, %d write: %02x, read: %02x\r\n", i, ((uint8_t *)send_buffer)[i], ((uint8_t *)receive_buffer)[i]);
        }
    }
    printf("check over\r\n");
    printf("end\r\n");

    while(1){
    }
}
