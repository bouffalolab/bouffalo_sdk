#ifndef OT_SPINEL_UART_BFLB_HPP
#define OT_SPINEL_UART_BFLB_HPP

#include <stdint.h>

#include <FreeRTOS.h>
#include <semphr.h>

#include "lib/hdlc/hdlc.hpp"
#include "lib/spinel/spinel_interface.hpp"

#include <ot_rcp_host.h>

namespace ot {
namespace Bflb {

/* HDLC-framed spinel over UART with RX and TX on DMA. */
class SpinelUart : public Spinel::SpinelInterface
{
public:
    SpinelUart(void);

    void SetConfig(const ot_rcp_host_config_t &aConfig) { mConfig = aConfig; }

    otError Init(ReceiveFrameCallback aCallback, void *aCallbackContext, RxFrameBuffer &aFrameBuffer) override;
    void    Deinit(void) override;
    otError SendFrame(const uint8_t *aFrame, uint16_t aLength) override;
    otError WaitForFrame(uint64_t aTimeoutUs) override;
    void    UpdateFdSet(void *aMainloopContext) override { OT_UNUSED_VARIABLE(aMainloopContext); }
    void    Process(const void *aContext) override;
    uint32_t GetBusSpeed(void) const override { return mConfig.baudrate; }
    otError  HardwareReset(void) override;
    const otRcpInterfaceMetrics *GetRcpInterfaceMetrics(void) const override { return &mInterfaceMetrics; }

    /* Brings up the link hardware. Safe to call more than once. */
    otError InitHardware(void);

    /* Restarts the co-processor and watches the link for its start-up notification; false if
     * nothing came within the probe attempts. */
    bool Probe(void);

    /* Drives the co-processor chip enable. */
    void HoldInReset(bool aHold);

    /* Interrupt-context entry points. */
    void OnRxActivity(void);
    void OnTxDone(void);
    void OnRxBytes(const uint8_t *aData, uint32_t aLength);

private:
    static void HandleHdlcFrame(void *aContext, otError aError);
    void        HandleHdlcFrame(otError aError);
    void        DrainRxRing(void);
    otError     Write(const uint8_t *aFrame, uint16_t aLength);
    bool        ProbeAfterReset(uint32_t aWindowMs);
    otError     PulseReset(void);
    otError     SendReset(void);
    void        InitGpio(void);
    void        InitUart(void);
    void        InitDma(void);
    uint32_t    RxRingLength(void) const;

    ot_rcp_host_config_t  mConfig;
    ReceiveFrameCallback  mReceiveFrameCallback;
    void                 *mReceiveFrameContext;
    RxFrameBuffer        *mReceiveFrameBuffer;
    Hdlc::Decoder         mHdlcDecoder;
    otRcpInterfaceMetrics mInterfaceMetrics;

    SemaphoreHandle_t mRxSem;
    SemaphoreHandle_t mTxSem;
    bool              mHardwareReady;
    bool              mInitialized;

    /* Single producer (ISR), single consumer (holder of the OpenThread lock). */
    volatile uint32_t mRxHead;
    volatile uint32_t mRxTail;
    volatile uint32_t mRxOverflowBytes;
};

} // namespace Bflb
} // namespace ot

#endif // OT_SPINEL_UART_BFLB_HPP
