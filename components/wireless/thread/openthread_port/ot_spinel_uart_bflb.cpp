#include "ot_spinel_uart_bflb.hpp"

#include <string.h>

#include <task.h>

extern "C" {
#include <bflb_clock.h>
#include <bflb_core.h>
#include <bflb_dma.h>
#include <bflb_gpio.h>
#include <bflb_uart.h>
#include <hardware/uart_reg.h>
}

#include <openthread/logging.h>
#include <openthread_port.h>

#include "common/code_utils.hpp"
#include "lib/spinel/multi_frame_buffer.hpp"

/* About 20 ms of a full-rate 2 Mbaud link. */
#ifndef OT_SPINEL_UART_DMA_BUF_SIZE
#define OT_SPINEL_UART_DMA_BUF_SIZE 4096
#endif

#ifndef OT_SPINEL_UART_RX_RING_SIZE
#define OT_SPINEL_UART_RX_RING_SIZE 4096
#endif

/* HDLC doubles the worst case; the largest host->RCP spinel frame is one MAC frame. */
#ifndef OT_SPINEL_UART_TX_BUF_SIZE
#define OT_SPINEL_UART_TX_BUF_SIZE 1024
#endif

#define OT_SPINEL_UART_TX_TIMEOUT_MS 1000
#define OT_SPINEL_UART_RESET_PULSE_MS 10
#define OT_SPINEL_UART_RESET_SETTLE_MS 5
#define OT_SPINEL_UART_HDLC_FLAG 0x7E
#define OT_SPINEL_UART_PROBE_INTERVAL_MS 200
#define OT_SPINEL_UART_PROBE_ATTEMPTS 3
#define OT_SPINEL_UART_PROBE_WINDOW_MS 1500

/* The ISR only sees ring space freed once mRxTail moves, so long runs are decoded in slices. */
#define OT_SPINEL_UART_DECODE_CHUNK 256

static uint8_t ATTR_NOCACHE_NOINIT_RAM_SECTION sDmaRxBuf[OT_SPINEL_UART_DMA_BUF_SIZE];
static uint8_t ATTR_NOCACHE_NOINIT_RAM_SECTION sDmaTxBuf[OT_SPINEL_UART_TX_BUF_SIZE];
static uint8_t                                 sRxRing[OT_SPINEL_UART_RX_RING_SIZE];

/* Static: the OpenThread lock serializes senders, and they run on small stacks. */
static ot::Spinel::FrameBuffer<OT_SPINEL_UART_TX_BUF_SIZE> sTxEncoderBuffer;

static struct bflb_rx_cycle_dma                 sRxCycleDma;
static struct bflb_dma_channel_lli_pool_s       sRxLliPool[20];
static struct bflb_dma_channel_lli_pool_s       sTxLliPool[20];

static struct bflb_device_s *sUart;
static struct bflb_device_s *sDmaRx;
static struct bflb_device_s *sDmaTx;

static ot::Bflb::SpinelUart *sInstance;

static void SpinelRxDmaCopy(uint8_t *aData, uint32_t aLength) { sInstance->OnRxBytes(aData, aLength); }

static void SpinelUartIsr(int aIrq, void *aArg)
{
    OT_UNUSED_VARIABLE(aIrq);
    OT_UNUSED_VARIABLE(aArg);

    uint32_t status = bflb_uart_get_intstatus(sUart);

    if (status & UART_INTSTS_RTO)
    {
        bflb_uart_int_clear(sUart, UART_INTCLR_RTO);
        bflb_rx_cycle_dma_process(&sRxCycleDma, 0);
        sInstance->OnRxActivity();
    }
}

static void SpinelDmaRxIsr(void *aArg)
{
    OT_UNUSED_VARIABLE(aArg);

    bflb_rx_cycle_dma_process(&sRxCycleDma, 1);
    sInstance->OnRxActivity();
}

static void SpinelDmaTxIsr(void *aArg)
{
    OT_UNUSED_VARIABLE(aArg);

    sInstance->OnTxDone();
}

namespace ot {
namespace Bflb {

SpinelUart::SpinelUart(void)
    : mConfig()
    , mReceiveFrameCallback(nullptr)
    , mReceiveFrameContext(nullptr)
    , mReceiveFrameBuffer(nullptr)
    , mHdlcDecoder()
    , mRxSem(nullptr)
    , mTxSem(nullptr)
    , mHardwareReady(false)
    , mInitialized(false)
    , mRxHead(0)
    , mRxTail(0)
    , mRxOverflowBytes(0)
{
    memset(&mInterfaceMetrics, 0, sizeof(mInterfaceMetrics));
    mInterfaceMetrics.mRcpInterfaceType = kSpinelInterfaceTypeHdlc;
}

uint32_t SpinelUart::RxRingLength(void) const
{
    return (mRxHead - mRxTail) % OT_SPINEL_UART_RX_RING_SIZE;
}

void SpinelUart::OnRxBytes(const uint8_t *aData, uint32_t aLength)
{
    uint32_t head = mRxHead;

    for (uint32_t i = 0; i < aLength; i++)
    {
        uint32_t next = (head + 1) % OT_SPINEL_UART_RX_RING_SIZE;

        if (next == mRxTail)
        {
            /* The dropped tail fails the HDLC FCS and is counted as a garbage frame. */
            mRxOverflowBytes = mRxOverflowBytes + (aLength - i);
            break;
        }

        sRxRing[head] = aData[i];
        head          = next;
    }

    mRxHead = head;
}

void SpinelUart::OnRxActivity(void)
{
    BaseType_t woken = pdFALSE;

    xSemaphoreGiveFromISR(mRxSem, &woken);
    otrNotifyEvent(OT_SYSTEM_EVENT_RADIO_RX_DONE);
    portYIELD_FROM_ISR(woken);
}

void SpinelUart::OnTxDone(void)
{
    BaseType_t woken = pdFALSE;

    xSemaphoreGiveFromISR(mTxSem, &woken);
    portYIELD_FROM_ISR(woken);
}

void SpinelUart::InitGpio(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    bflb_gpio_uart_init(gpio, mConfig.tx_pin, GPIO_UART_FUNC_UART0_TX + 4 * sUart->idx);
    bflb_gpio_uart_init(gpio, mConfig.rx_pin, GPIO_UART_FUNC_UART0_RX + 4 * sUart->idx);

    if (mConfig.cts_pin != OT_RCP_HOST_GPIO_NONE)
    {
        bflb_gpio_uart_init(gpio, mConfig.cts_pin, GPIO_UART_FUNC_UART0_CTS + 4 * sUart->idx);
    }

    if (mConfig.rts_pin != OT_RCP_HOST_GPIO_NONE)
    {
        bflb_gpio_uart_init(gpio, mConfig.rts_pin, GPIO_UART_FUNC_UART0_RTS + 4 * sUart->idx);
    }

    if (mConfig.boot_pin != OT_RCP_HOST_GPIO_NONE)
    {
        /* Bootstrap low: the co-processor runs its flash image on every reset. */
        bflb_gpio_init(gpio, mConfig.boot_pin, GPIO_OUTPUT | GPIO_PULLDOWN | GPIO_SMT_EN | GPIO_DRV_1);
        bflb_gpio_reset(gpio, mConfig.boot_pin);
    }

    if (mConfig.reset_pin != OT_RCP_HOST_GPIO_NONE)
    {
        bflb_gpio_init(gpio, mConfig.reset_pin, GPIO_OUTPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
        bflb_gpio_set(gpio, mConfig.reset_pin);
    }
}

void SpinelUart::InitUart(void)
{
    struct bflb_uart_config_s cfg;

    memset(&cfg, 0, sizeof(cfg));
    cfg.baudrate          = mConfig.baudrate;
    cfg.data_bits         = UART_DATA_BITS_8;
    cfg.stop_bits         = UART_STOP_BITS_1;
    cfg.parity            = UART_PARITY_NONE;
    cfg.bit_order         = UART_LSB_FIRST;
    cfg.flow_ctrl         = 0;
    cfg.tx_fifo_threshold = 0;
    cfg.rx_fifo_threshold = 0;

    if (mConfig.cts_pin != OT_RCP_HOST_GPIO_NONE)
    {
        cfg.flow_ctrl |= UART_FLOWCTRL_CTS;
    }

    if (mConfig.rts_pin != OT_RCP_HOST_GPIO_NONE)
    {
        cfg.flow_ctrl |= UART_FLOWCTRL_RTS;
    }

    bflb_uart_init(sUart, &cfg);
    bflb_uart_feature_control(sUart, UART_CMD_SET_RTO_VALUE, 0x80);
    bflb_uart_link_txdma(sUart, true);
    bflb_uart_link_rxdma(sUart, true);
}

void SpinelUart::InitDma(void)
{
    struct bflb_dma_channel_config_s cfg;

    PERIPHERAL_CLOCK_DMA0_ENABLE();

    memset(&cfg, 0, sizeof(cfg));
    cfg.direction       = DMA_PERIPH_TO_MEMORY;
    cfg.src_req         = DMA_REQUEST_UART0_RX + 2 * sUart->idx;
    cfg.dst_req         = DMA_REQUEST_NONE;
    cfg.src_addr_inc    = DMA_ADDR_INCREMENT_DISABLE;
    cfg.dst_addr_inc    = DMA_ADDR_INCREMENT_ENABLE;
    cfg.src_burst_count = DMA_BURST_INCR1;
    cfg.dst_burst_count = DMA_BURST_INCR1;
    cfg.src_width       = DMA_DATA_WIDTH_8BIT;
    cfg.dst_width       = DMA_DATA_WIDTH_8BIT;
    bflb_dma_channel_init(sDmaRx, &cfg);
    bflb_dma_channel_irq_attach(sDmaRx, SpinelDmaRxIsr, nullptr);
    bflb_rx_cycle_dma_init(&sRxCycleDma, sDmaRx, sRxLliPool, OT_ARRAY_LENGTH(sRxLliPool),
                           sUart->reg_base + UART_FIFO_RDATA_OFFSET, sDmaRxBuf, sizeof(sDmaRxBuf), SpinelRxDmaCopy);
    bflb_dma_channel_start(sDmaRx);

    memset(&cfg, 0, sizeof(cfg));
    cfg.direction       = DMA_MEMORY_TO_PERIPH;
    cfg.src_req         = DMA_REQUEST_NONE;
    cfg.dst_req         = DMA_REQUEST_UART0_TX + 2 * sUart->idx;
    cfg.src_addr_inc    = DMA_ADDR_INCREMENT_ENABLE;
    cfg.dst_addr_inc    = DMA_ADDR_INCREMENT_DISABLE;
    cfg.src_burst_count = DMA_BURST_INCR1;
    cfg.dst_burst_count = DMA_BURST_INCR1;
    cfg.src_width       = DMA_DATA_WIDTH_8BIT;
    cfg.dst_width       = DMA_DATA_WIDTH_8BIT;
    bflb_dma_channel_init(sDmaTx, &cfg);
    bflb_dma_channel_irq_attach(sDmaTx, SpinelDmaTxIsr, nullptr);
}

otError SpinelUart::InitHardware(void)
{
    otError error = OT_ERROR_NONE;

    VerifyOrExit(!mHardwareReady);
    VerifyOrExit(mConfig.uart_name != nullptr && mConfig.dma_rx_name != nullptr && mConfig.dma_tx_name != nullptr,
                 error = OT_ERROR_INVALID_ARGS);

    sInstance = this;
    sUart     = bflb_device_get_by_name(mConfig.uart_name);
    sDmaRx    = bflb_device_get_by_name(mConfig.dma_rx_name);
    sDmaTx    = bflb_device_get_by_name(mConfig.dma_tx_name);
    VerifyOrExit(sUart != nullptr && sDmaRx != nullptr && sDmaTx != nullptr, error = OT_ERROR_FAILED);

    mRxSem = xSemaphoreCreateBinary();
    mTxSem = xSemaphoreCreateBinary();
    VerifyOrExit(mRxSem != nullptr && mTxSem != nullptr, error = OT_ERROR_NO_BUFS);

    InitGpio();
    InitUart();
    InitDma();

    /* Last: the ISR services the RX DMA, and a co-processor left running may already be sending. */
    bflb_irq_attach(sUart->irq_num, SpinelUartIsr, nullptr);
    bflb_irq_enable(sUart->irq_num);

    mHardwareReady = true;

exit:
    return error;
}

otError SpinelUart::Init(ReceiveFrameCallback aCallback, void *aCallbackContext, RxFrameBuffer &aFrameBuffer)
{
    otError error = OT_ERROR_NONE;

    VerifyOrExit(!mInitialized, error = OT_ERROR_ALREADY);
    SuccessOrExit(error = InitHardware());

    mHdlcDecoder.Init(aFrameBuffer, HandleHdlcFrame, this);
    mReceiveFrameCallback = aCallback;
    mReceiveFrameContext  = aCallbackContext;
    mReceiveFrameBuffer   = &aFrameBuffer;
    mRxTail               = mRxHead;
    mInitialized          = true;

exit:
    return error;
}

void SpinelUart::Deinit(void)
{
    mReceiveFrameCallback = nullptr;
    mReceiveFrameContext  = nullptr;
    mReceiveFrameBuffer   = nullptr;
    mInitialized          = false;
}

/* Asks the co-processor to restart its stack. */
otError SpinelUart::SendReset(void)
{
    static const uint8_t kSpinelReset[] = {SPINEL_HEADER_FLAG | SPINEL_HEADER_IID_0, SPINEL_CMD_RESET, SPINEL_RESET_STACK};

    otError       error;
    Hdlc::Encoder hdlcEncoder(sTxEncoderBuffer);

    sTxEncoderBuffer.Clear();
    SuccessOrExit(error = hdlcEncoder.BeginFrame());
    SuccessOrExit(error = hdlcEncoder.Encode(kSpinelReset, sizeof(kSpinelReset)));
    SuccessOrExit(error = hdlcEncoder.EndFrame());
    error = Write(sTxEncoderBuffer.GetFrame(), sTxEncoderBuffer.GetLength());

exit:
    return error;
}

bool SpinelUart::ProbeAfterReset(uint32_t aWindowMs)
{
    bool       found = false;
    otError    error;
    TickType_t start;

    SuccessOrExit(InitHardware());
    /* Without a reset line (NOT_IMPLEMENTED) the spinel reset request below restarts the co-processor. */
    error = PulseReset();
    VerifyOrExit(error == OT_ERROR_NONE || error == OT_ERROR_NOT_IMPLEMENTED);

    start = xTaskGetTickCount();

    /* The boot notification normally ends this; the reset request covers it being lost. */
    for (;;)
    {
        xSemaphoreTake(mRxSem, pdMS_TO_TICKS(OT_SPINEL_UART_PROBE_INTERVAL_MS));

        while (RxRingLength() != 0)
        {
            found   = found || (sRxRing[mRxTail] == OT_SPINEL_UART_HDLC_FLAG);
            mRxTail = (mRxTail + 1) % OT_SPINEL_UART_RX_RING_SIZE;
        }

        VerifyOrExit(!found && (xTaskGetTickCount() - start) < pdMS_TO_TICKS(aWindowMs));
        SuccessOrExit(SendReset());
    }

exit:
    return found;
}

bool SpinelUart::Probe(void)
{
    for (int attempt = 0; attempt < OT_SPINEL_UART_PROBE_ATTEMPTS; attempt++)
    {
        if (ProbeAfterReset(OT_SPINEL_UART_PROBE_WINDOW_MS))
        {
            return true;
        }
    }

    return false;
}

void SpinelUart::HoldInReset(bool aHold)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    VerifyOrExit(mConfig.reset_pin != OT_RCP_HOST_GPIO_NONE);

    if (aHold)
    {
        bflb_gpio_reset(gpio, mConfig.reset_pin);
    }
    else
    {
        bflb_gpio_set(gpio, mConfig.reset_pin);
    }

exit:
    return;
}

/* OpenThread calls this after the co-processor did not answer a software reset, and exits if
 * the co-processor is not back when it returns: probe until it answers, as at start-up. */
otError SpinelUart::HardwareReset(void)
{
    while (!Probe())
    {
        ot_rcpHostNoResponse();
    }

    /* The probe used up the start-up notification; the driver waits for a new one. */
    mRxTail = mRxHead;
    if (mInitialized)
    {
        mHdlcDecoder.Reset();
    }

    return SendReset();
}

otError SpinelUart::PulseReset(void)
{
    otError error = OT_ERROR_NONE;

    VerifyOrExit(mConfig.reset_pin != OT_RCP_HOST_GPIO_NONE, error = OT_ERROR_NOT_IMPLEMENTED);

    HoldInReset(true);
    vTaskDelay(pdMS_TO_TICKS(OT_SPINEL_UART_RESET_PULSE_MS));

    /* Nothing received before the reset can be part of a frame to come. */
    mRxTail = mRxHead;
    if (mInitialized)
    {
        mHdlcDecoder.Reset();
    }

    HoldInReset(false);
    vTaskDelay(pdMS_TO_TICKS(OT_SPINEL_UART_RESET_SETTLE_MS));

exit:
    return error;
}

otError SpinelUart::Write(const uint8_t *aFrame, uint16_t aLength)
{
    otError error = OT_ERROR_NONE;

    struct bflb_dma_channel_lli_transfer_s transfer;

    /* Not mInitialized: the probe transmits before the spinel driver's Init(). */
    VerifyOrExit(mHardwareReady, error = OT_ERROR_INVALID_STATE);
    VerifyOrExit(aLength <= sizeof(sDmaTxBuf), error = OT_ERROR_NO_BUFS);

    memcpy(sDmaTxBuf, aFrame, aLength);

    transfer.src_addr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(sDmaTxBuf));
    transfer.dst_addr = sUart->reg_base + UART_FIFO_WDATA_OFFSET;
    transfer.nbytes   = aLength;

    /* A previous timeout may have left a stale completion behind. */
    xSemaphoreTake(mTxSem, 0);

    bflb_dma_channel_lli_reload(sDmaTx, sTxLliPool, OT_ARRAY_LENGTH(sTxLliPool), &transfer, 1);
    bflb_dma_channel_start(sDmaTx);

    /* Bounded: a co-processor holding CTS must never wedge the OpenThread lock holder. */
    if (xSemaphoreTake(mTxSem, pdMS_TO_TICKS(OT_SPINEL_UART_TX_TIMEOUT_MS)) != pdTRUE)
    {
        bflb_dma_channel_stop(sDmaTx);
        otLogWarnPlat("spinel uart tx timeout, %u bytes", aLength);
        ExitNow(error = OT_ERROR_FAILED);
    }

    mInterfaceMetrics.mTxFrameCount++;
    mInterfaceMetrics.mTxFrameByteCount += aLength;

exit:
    return error;
}

otError SpinelUart::SendFrame(const uint8_t *aFrame, uint16_t aLength)
{
    otError       error = OT_ERROR_NONE;
    Hdlc::Encoder hdlcEncoder(sTxEncoderBuffer);

    sTxEncoderBuffer.Clear();

    SuccessOrExit(error = hdlcEncoder.BeginFrame());
    SuccessOrExit(error = hdlcEncoder.Encode(aFrame, aLength));
    SuccessOrExit(error = hdlcEncoder.EndFrame());

    error = Write(sTxEncoderBuffer.GetFrame(), sTxEncoderBuffer.GetLength());

exit:
    if ((error == OT_ERROR_NONE) && IsSpinelResetCommand(aFrame, aLength))
    {
        mHdlcDecoder.Reset();
    }

    return error;
}

void SpinelUart::DrainRxRing(void)
{
    uint32_t head = mRxHead;
    uint32_t tail = mRxTail;

    while (tail != head)
    {
        uint32_t end = (head > tail) ? head : OT_SPINEL_UART_RX_RING_SIZE;

        if (end - tail > OT_SPINEL_UART_DECODE_CHUNK)
        {
            end = tail + OT_SPINEL_UART_DECODE_CHUNK;
        }

        mHdlcDecoder.Decode(&sRxRing[tail], static_cast<uint16_t>(end - tail));
        tail    = end % OT_SPINEL_UART_RX_RING_SIZE;
        mRxTail = tail;
        head    = mRxHead;
    }
}

otError SpinelUart::WaitForFrame(uint64_t aTimeoutUs)
{
    otError    error = OT_ERROR_NONE;
    TickType_t ticks;

    if (RxRingLength() != 0)
    {
        DrainRxRing();
        ExitNow();
    }

    /* Rounded up so a sub-tick wait still blocks instead of spinning. */
    ticks = static_cast<TickType_t>((aTimeoutUs * configTICK_RATE_HZ + 999999) / 1000000);

    if (xSemaphoreTake(mRxSem, ticks) != pdTRUE)
    {
        ExitNow(error = OT_ERROR_RESPONSE_TIMEOUT);
    }

    DrainRxRing();

exit:
    return error;
}

void SpinelUart::Process(const void *aContext)
{
    OT_UNUSED_VARIABLE(aContext);

    DrainRxRing();
}

void SpinelUart::HandleHdlcFrame(void *aContext, otError aError)
{
    static_cast<SpinelUart *>(aContext)->HandleHdlcFrame(aError);
}

void SpinelUart::HandleHdlcFrame(otError aError)
{
    VerifyOrExit((mReceiveFrameCallback != nullptr) && (mReceiveFrameBuffer != nullptr));

    mInterfaceMetrics.mTransferredFrameCount++;

    if (aError == OT_ERROR_NONE)
    {
        mInterfaceMetrics.mRxFrameCount++;
        mInterfaceMetrics.mRxFrameByteCount += mReceiveFrameBuffer->GetLength();
        mInterfaceMetrics.mTransferredValidFrameCount++;
        mReceiveFrameCallback(mReceiveFrameContext);
    }
    else
    {
        mInterfaceMetrics.mTransferredGarbageFrameCount++;
        mReceiveFrameBuffer->DiscardFrame();
        otLogWarnPlat("spinel hdlc frame error: %s", otThreadErrorToString(aError));
    }

exit:
    return;
}

} // namespace Bflb
} // namespace ot
