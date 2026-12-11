#include "dma_mgr_internal.h"
#include "bflb_clock.h"
#include "hardware/glb_reg.h"
#include "hardware/dma_reg.h"

#if defined(BL602)
#include "bl602_memorymap.h"
#elif defined(BL702)
#include "bl702_memorymap.h"
#elif defined(BL702L)
#include "bl702l_memorymap.h"
#elif defined(BL616)
#include "bl616_memorymap.h"
#elif defined(BL616CL)
#include "bl616cl_memorymap.h"
#elif defined(BL602P)
#include "bl602p_memorymap.h"
#elif defined(BL618DG)
#include "bl618dg_memorymap.h"
#include "hardware/mini_misc_reg.h"
#endif

#if defined(BL616) && !defined(DMA_REQUEST_I2C1_RX)
#define DMA_REQUEST_I2C1_RX 0x0eU
#define DMA_REQUEST_I2C1_TX 0x0fU
#define DMA_ADDR_I2C1_RDR   (I2C1_BASE + 0x8cU)
#define DMA_ADDR_I2C1_TDR   (I2C1_BASE + 0x88U)
#endif

#if defined(BL618DG)
#ifndef CONFIG_DMA_MAIN_OWNER
#define CONFIG_DMA_MAIN_OWNER 0
#endif
#ifndef CONFIG_DMA_LP_OWNER
#define CONFIG_DMA_LP_OWNER 2
#endif
#if CONFIG_DMA_MAIN_OWNER < 0 || CONFIG_DMA_MAIN_OWNER > 2 || CONFIG_DMA_LP_OWNER < 0 || CONFIG_DMA_LP_OWNER > 2
#error Invalid DMA firmware owner (0: AP, 1: NP, 2: LP)
#endif
#endif

#ifndef CONFIG_DMA0_RESERVED_CHANNELS
#define CONFIG_DMA0_RESERVED_CHANNELS 0
#endif
#ifndef CONFIG_DMA1_RESERVED_CHANNELS
#define CONFIG_DMA1_RESERVED_CHANNELS 0
#endif
#ifndef CONFIG_DMA2_RESERVED_CHANNELS
#define CONFIG_DMA2_RESERVED_CHANNELS 0
#endif

#define CHANNEL(dma, ch, burst) { "dma" #dma "_ch" #ch, dma, ch, burst }

const struct dma_mgr_channel_desc dma_mgr_channels[DMA_MGR_CHANNEL_COUNT] = {
#if defined(BL616CL) || defined(BL602P)
    CHANNEL(0, 0, 64),  CHANNEL(0, 1, 64),  CHANNEL(0, 2, 32), CHANNEL(0, 3, 32),
#else
    CHANNEL(0, 0, 16),
    CHANNEL(0, 1, 16),
    CHANNEL(0, 2, 16),
    CHANNEL(0, 3, 16),
#endif
#if !defined(BL602) && !defined(BL616) && !defined(BL702L)
    CHANNEL(0, 4, 16),  CHANNEL(0, 5, 16),  CHANNEL(0, 6, 16), CHANNEL(0, 7, 16),
#endif
#if defined(BL618DG)
    CHANNEL(1, 0, 128), CHANNEL(1, 1, 128), CHANNEL(1, 2, 16), CHANNEL(1, 3, 16), CHANNEL(1, 4, 16), CHANNEL(1, 5, 16),
    CHANNEL(1, 6, 16),  CHANNEL(1, 7, 16),  CHANNEL(2, 0, 16), CHANNEL(2, 1, 16), CHANNEL(2, 2, 16), CHANNEL(2, 3, 16),
#endif
};

#if defined(BL618DG)
#define MAIN_DMA_MASK 0x03U
#else
#define MAIN_DMA_MASK 0x01U
#endif

#if defined(SPI0_BASE)
#define DMA_SPI0_BASE SPI0_BASE
#else
#define DMA_SPI0_BASE SPI_BASE
#endif
#if defined(I2C0_BASE)
#define DMA_I2C0_BASE I2C0_BASE
#else
#define DMA_I2C0_BASE I2C_BASE
#endif
#if defined(BL616CL) || defined(BL602P)
#define DMA_ADC0_BASE GLB_BASE
#elif defined(BL702L)
#define DMA_ADC0_BASE (GLB_BASE - 0x400U)
#else
#define DMA_ADC0_BASE AON_BASE
#endif

#define MAIN_ROUTE(periph, type, base, event, request, fifo)                      \
    { DMA_MGR_PERIPH_##periph, base,      fifo,          BFLB_DEVICE_TYPE_##type, \
      DMA_MGR_EVENT_##event,   UINT8_MAX, MAIN_DMA_MASK, request }
#define LP_ROUTE(periph, type, base, event, request, fifo) \
    { DMA_MGR_PERIPH_##periph, base, fifo, BFLB_DEVICE_TYPE_##type, DMA_MGR_EVENT_##event, UINT8_MAX, 0x04U, request }

const struct dma_mgr_route_desc dma_mgr_routes[] = {
    MAIN_ROUTE(UART0_RX, UART, UART0_BASE, RX, DMA_REQUEST_UART0_RX, DMA_ADDR_UART0_RDR),
    MAIN_ROUTE(UART0_TX, UART, UART0_BASE, TX, DMA_REQUEST_UART0_TX, DMA_ADDR_UART0_TDR),
#ifdef DMA_REQUEST_UART1_RX
    MAIN_ROUTE(UART1_RX, UART, UART1_BASE, RX, DMA_REQUEST_UART1_RX, DMA_ADDR_UART1_RDR),
    MAIN_ROUTE(UART1_TX, UART, UART1_BASE, TX, DMA_REQUEST_UART1_TX, DMA_ADDR_UART1_TDR),
#endif
#ifdef DMA_REQUEST_UART2_RX
    MAIN_ROUTE(UART2_RX, UART, UART2_BASE, RX, DMA_REQUEST_UART2_RX, DMA_ADDR_UART2_RDR),
    MAIN_ROUTE(UART2_TX, UART, UART2_BASE, TX, DMA_REQUEST_UART2_TX, DMA_ADDR_UART2_TDR),
#endif
    MAIN_ROUTE(I2C0_RX, I2C, DMA_I2C0_BASE, RX, DMA_REQUEST_I2C0_RX, DMA_ADDR_I2C0_RDR),
    MAIN_ROUTE(I2C0_TX, I2C, DMA_I2C0_BASE, TX, DMA_REQUEST_I2C0_TX, DMA_ADDR_I2C0_TDR),
#ifdef DMA_REQUEST_I2C1_RX
    MAIN_ROUTE(I2C1_RX, I2C, I2C1_BASE, RX, DMA_REQUEST_I2C1_RX, DMA_ADDR_I2C1_RDR),
    MAIN_ROUTE(I2C1_TX, I2C, I2C1_BASE, TX, DMA_REQUEST_I2C1_TX, DMA_ADDR_I2C1_TDR),
#endif
    MAIN_ROUTE(SPI0_RX, SPI, DMA_SPI0_BASE, RX, DMA_REQUEST_SPI0_RX, DMA_ADDR_SPI0_RDR),
    MAIN_ROUTE(SPI0_TX, SPI, DMA_SPI0_BASE, TX, DMA_REQUEST_SPI0_TX, DMA_ADDR_SPI0_TDR),
#ifdef DMA_REQUEST_SPI1_RX
    MAIN_ROUTE(SPI1_RX, SPI, SPI1_BASE, RX, DMA_REQUEST_SPI1_RX, DMA_ADDR_SPI1_RDR),
    MAIN_ROUTE(SPI1_TX, SPI, SPI1_BASE, TX, DMA_REQUEST_SPI1_TX, DMA_ADDR_SPI1_TDR),
#endif
#ifdef DMA_REQUEST_SPI2_RX
    MAIN_ROUTE(SPI2_RX, SPI, SPI2_BASE, RX, DMA_REQUEST_SPI2_RX, DMA_ADDR_SPI2_RDR),
    MAIN_ROUTE(SPI2_TX, SPI, SPI2_BASE, TX, DMA_REQUEST_SPI2_TX, DMA_ADDR_SPI2_TDR),
#endif
#if defined(DMA_REQUEST_I2S_RX) && !defined(BL602)
    MAIN_ROUTE(I2S0_RX, I2S, I2S_BASE, RX, DMA_REQUEST_I2S_RX, DMA_ADDR_I2S_RDR),
    MAIN_ROUTE(I2S0_TX, I2S, I2S_BASE, TX, DMA_REQUEST_I2S_TX, DMA_ADDR_I2S_TDR),
#endif
#ifdef DMA_REQUEST_ADC
    MAIN_ROUTE(ADC0_RX, ADC, DMA_ADC0_BASE, RX, DMA_REQUEST_ADC, DMA_ADDR_ADC_RDR),
#else
    MAIN_ROUTE(ADC0_RX, ADC, DMA_ADC0_BASE, RX, DMA_REQUEST_ADC0, DMA_ADDR_ADC0_RDR),
    MAIN_ROUTE(ADC1_RX, ADC, (AON_BASE + 0x038U), RX, DMA_REQUEST_ADC1, DMA_ADDR_ADC1_RDR),
#endif
#ifdef DMA_REQUEST_ADC_INJECT
    MAIN_ROUTE(ADC0_INJECT_RX, ADC, DMA_ADC0_BASE, RX_INJECT, DMA_REQUEST_ADC_INJECT, DMA_ADDR_ADC_INJECT_RDR),
#endif
#ifdef DMA_REQUEST_DAC
    MAIN_ROUTE(DAC0_TX, DAC, GLB_BASE, TX, DMA_REQUEST_DAC, DMA_ADDR_DAC_TDR),
#endif
#ifdef DMA_REQUEST_AUADC_RX
    MAIN_ROUTE(AUADC0_RX, AUDIOADC, AUADC_BASE, RX, DMA_REQUEST_AUADC_RX, DMA_ADDR_AUADC_RDR),
#endif
#ifdef DMA_REQUEST_AUDAC_TX
    MAIN_ROUTE(AUDAC0_TX, AUDIODAC, AUDAC_BASE, TX, DMA_REQUEST_AUDAC_TX, DMA_ADDR_AUDAC_TDR),
#endif
#ifdef DMA_REQUEST_DBI_TX
    MAIN_ROUTE(DBI0_TX, DBI, DBI_BASE, TX, DMA_REQUEST_DBI_TX, DMA_ADDR_DBI_TDR),
#endif
#ifdef DMA_REQUEST_DSI_RX
    MAIN_ROUTE(DSI0_RX, DSI, DSI_BASE, RX, DMA_REQUEST_DSI_RX, (DSI_BASE + 0x6cU)),
    MAIN_ROUTE(DSI0_TX, DSI, DSI_BASE, TX, DMA_REQUEST_DSI_TX, (DSI_BASE + 0x68U)),
#endif
#ifdef DMA_REQUEST_WO
    MAIN_ROUTE(WO0_TX, WO, GLB_BASE, TX, DMA_REQUEST_WO, DMA_ADDR_WO_TDR),
#endif
#ifdef DMA_REQUEST_IR_TX
    MAIN_ROUTE(IR0_TX, IR, IR_BASE, TX, DMA_REQUEST_IR_TX, DMA_ADDR_IR_TDR),
#endif
#ifdef DMA_REQUEST_TIMER0
    { DMA_MGR_PERIPH_TIMER0, TIMER_BASE, 0, BFLB_DEVICE_TYPE_TIMER, DMA_MGR_EVENT_TRIGGER, 0, MAIN_DMA_MASK,
      DMA_REQUEST_TIMER0 },
    { DMA_MGR_PERIPH_TIMER1, TIMER_BASE, 0, BFLB_DEVICE_TYPE_TIMER, DMA_MGR_EVENT_TRIGGER, 1, MAIN_DMA_MASK,
      DMA_REQUEST_TIMER1 },
#endif
#if defined(BL618DG)
    LP_ROUTE(I2C2_RX, I2C, I2C2_BASE, RX, DMA2_REQUEST_I2C2_RX, DMA2_ADDR_I2C2_RDR),
    LP_ROUTE(I2C2_TX, I2C, I2C2_BASE, TX, DMA2_REQUEST_I2C2_TX, DMA2_ADDR_I2C2_TDR),
    LP_ROUTE(UART3_RX, UART, UART3_BASE, RX, DMA2_REQUEST_UART3_RX, DMA2_ADDR_UART3_RDR),
    LP_ROUTE(UART3_TX, UART, UART3_BASE, TX, DMA2_REQUEST_UART3_TX, DMA2_ADDR_UART3_TDR),
#ifdef DMA2_REQUEST_SPI3_RX
    LP_ROUTE(SPI3_RX, SPI, SPI3_BASE, RX, DMA2_REQUEST_SPI3_RX, DMA2_ADDR_SPI3_RDR),
    LP_ROUTE(SPI3_TX, SPI, SPI3_BASE, TX, DMA2_REQUEST_SPI3_TX, DMA2_ADDR_SPI3_TDR),
#endif
#endif
};

const uint32_t dma_mgr_route_count = sizeof(dma_mgr_routes) / sizeof(dma_mgr_routes[0]);

bool dma_mgr_platform_owned(uint8_t instance)
{
#if defined(BL618DG)
#if defined(CPU_AP)
    const uint8_t core = 0;
#elif defined(CPU_NP)
    const uint8_t core = 1;
#elif defined(CPU_LP)
    const uint8_t core = 2;
#else
#error BL618DG DMA allocation requires CPU_AP, CPU_NP or CPU_LP
#endif
    return core == (instance == 2 ? CONFIG_DMA_LP_OWNER : CONFIG_DMA_MAIN_OWNER);
#else
    return instance == 0;
#endif
}

bool dma_mgr_platform_reserved(uint8_t instance, uint8_t channel)
{
    static const uint32_t masks[] = {
        CONFIG_DMA0_RESERVED_CHANNELS,
#if defined(BL618DG)
        CONFIG_DMA1_RESERVED_CHANNELS,
        CONFIG_DMA2_RESERVED_CHANNELS,
#endif
    };
    return (masks[instance] & (1U << channel)) != 0;
}

void dma_mgr_platform_clock_enable(uint8_t instance, uint8_t channel)
{
    uint32_t address;
    uint32_t bit = 1U << (GLB_DMA_CLK_EN_POS + channel);

#if defined(BL618DG)
    if (instance == 2) {
        address = MINI_MISC + MINI_MISC_MINI_MODULE_0_OFFSET;
        bit = 1U << (MINI_MISC_CR_DMA_CLK_EN_POS + channel);
    } else {
        PERIPHERAL_CLOCK_DMA0_ENABLE();
        if (instance == 1) {
            /* The legacy GLB register calls the second main DMA EXT_DMA2. */
            address = BFLB_GLB_CGEN2_BASE;
            putreg32(getreg32(address) | GLB_CGEN_S1_EXT_DMA2_MSK, address);
        }
        address = GLB_BASE + (instance == 0 ? GLB_DMA_CFG0_OFFSET : GLB_DMA_CFG1_OFFSET);
    }
#else
    (void)instance;
    PERIPHERAL_CLOCK_DMA0_ENABLE();
#if defined(BL602) || defined(BL702) || defined(BL702L)
    address = GLB_BASE + GLB_CLK_CFG2_OFFSET;
#else
    address = GLB_BASE + GLB_DMA_CFG0_OFFSET;
#endif
#endif
    putreg32(getreg32(address) | bit, address);
}

uint32_t dma_mgr_platform_prepare(const struct dma_mgr_channel_desc *channel, const struct dma_mgr_route_desc *route)
{
    dma_mgr_platform_clock_enable(channel->instance, channel->channel);
#if defined(BL618DG)
    if (route && channel->instance < 2) {
        uint32_t address = GLB_BASE + GLB_DMA_CFG2_OFFSET;
        uint32_t bit = 1U << route->request_id;
        uint32_t value = getreg32(address);
        putreg32(channel->instance == 1 ? value | bit : value & ~bit, address);
        return value & bit;
    }
#else
    (void)route;
#endif
    return 0;
}

void dma_mgr_platform_restore(const struct dma_mgr_route_desc *route, uint32_t saved)
{
#if defined(BL618DG)
    if (route && (route->instance_mask & MAIN_DMA_MASK)) {
        uint32_t address = GLB_BASE + GLB_DMA_CFG2_OFFSET;
        uint32_t bit = 1U << route->request_id;

        putreg32((getreg32(address) & ~bit) | saved, address);
    }
#else
    (void)route;
    (void)saved;
#endif
}

static void dma_idle_callback(void *arg)
{
    (void)arg;
}

bool dma_mgr_platform_active(struct bflb_device_s *device)
{
    return (getreg32(device->reg_base + DMA_CxCONFIG_OFFSET) & (DMA_E | DMA_A)) != 0;
}

void dma_mgr_platform_reset_idle(struct bflb_device_s *device)
{
    uint32_t base = device->reg_base - 0x100U * (device->sub_idx + 1U);

    /* The legacy ISR invokes callbacks without checking for NULL. */
    bflb_dma_channel_irq_attach(device, dma_idle_callback, NULL);
    putreg32(DMA_ITC | DMA_IE, device->reg_base + DMA_CxCONFIG_OFFSET);
    putreg32(0, device->reg_base + DMA_CxCONTROL_OFFSET);
    putreg32(0, device->reg_base + DMA_CxSRCADDR_OFFSET);
    putreg32(0, device->reg_base + DMA_CxDSTADDR_OFFSET);
    putreg32(0, device->reg_base + DMA_CxLLI_OFFSET);
    putreg32(1U << device->sub_idx, base + DMA_INTTCCLEAR_OFFSET);
    putreg32(1U << device->sub_idx, base + DMA_INTERRCLR_OFFSET);
    device->user_data = NULL;
}
