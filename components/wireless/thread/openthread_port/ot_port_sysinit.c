/*
 *    Copyright (c) 2026 Bouffalo Lab
 *
 *    Licensed under the Apache License, Version 2.0 (the "License");
 *    you may not use this file except in compliance with the License.
 *    You may obtain a copy of the License at
 *
 *        http://www.apache.org/licenses/LICENSE-2.0
 *
 *    Unless required by applicable law or agreed to in writing, software
 *    distributed under the License is distributed on an "AS IS" BASIS,
 *    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *    See the License for the specific language governing permissions and
 *    limitations under the License.
 */

/**
 * @file
 *   15.4 radio / OpenThread platform bring-up, owned by SDK SYSINIT (like
 *   the Wi-Fi/RF flow): every OpenThread host starts from the same
 *   initialized radio and platform drivers, including Wi-Fi-less (Thread
 *   only) images where no other SYSINIT record touches the 2.4G radio.
 *
 *   Hosts (CHIP ThreadStackManager, otrStackTask, NCP/RCP) re-init their own
 *   context afterwards; the calls here are idempotent.
 */

#include CHIP_HDR
#include CHIP_GLB_HDR

#include <bflb_irq.h>
#include <bflb_mtimer.h>
#if (defined(BL702) || defined(BL702L)) && defined(CFG_PDS_ENABLE)
#include <bflb_rtc.h>
#endif

#include <lmac154.h>
#include <lmac154_fpt.h>
#include <zb_timer.h>

#include <openthread_port.h>
#include <sysinit.h>

/* RTC-based symbol counter for the BL702 low-power (PDS) flow. */
#if (defined(BL702) || defined(BL702L)) && defined(CFG_PDS_ENABLE)
static uint32_t ot_port_rtc_symbol_counter(void)
{
    const uint32_t kRtcFrequencyBits = 15;
    const uint32_t kRtcCounterMask   = (1UL << kRtcFrequencyBits) - 1;
    const uint32_t kSymbolsPerSecond = 1000000UL >> LMAC154_US_PER_SYMBOL_BITS;

    uint64_t rtcCounter = bflb_rtc_get_time(NULL);
    uint32_t seconds    = (uint32_t)(rtcCounter >> kRtcFrequencyBits);
    uint32_t remainder  = (uint32_t)(rtcCounter & kRtcCounterMask);

    return (seconds * kSymbolsPerSecond) +
        (((remainder * kSymbolsPerSecond) + (1UL << (kRtcFrequencyBits - 1))) >> kRtcFrequencyBits);
}
#endif

static void ot_port_sysinit(const void * arg)
{
    (void) arg;

    /* 15.4 MAC bring-up and the OpenThread radio tuning (enh-ACK wait time,
     * TX retry, frame-pending mode, ...). OPENTHREAD_FTD mirrors the OT
     * library flavor of this build. */
    lmac154_init();
    lmac154_enableCoex();
    lmac154_setStd2015Extra(true);
    lmac154_setTxRetry(0);
    lmac154_fptClear();

    lmac154_setEnhAckWaitTime((LMAC154_AIFS + (6 + 39) * 2 + 20) << LMAC154_US_PER_SYMBOL_BITS);
    lmac154_setRxStateWhenIdle(true);

#if defined(BL702) || defined(BL702L)
    lmac154_setTxRxTransTime(0xA0);
#endif

#if OPENTHREAD_FTD && (defined(BL616) || defined(BL702L))
    lmac154_setFramePendingMode(LMAC154_FPT_ANY);
#endif

#if (defined(BL702) || defined(BL702L)) && defined(CFG_PDS_ENABLE)
    zb_timer_cfg(ot_port_rtc_symbol_counter());
#else
    zb_timer_cfg(bflb_mtimer_get_time_us() >> LMAC154_US_PER_SYMBOL_BITS);
#endif
    lmac154_disableRx();

    bflb_irq_attach(M154_INT_IRQn, (irq_callback) lmac154_getInterruptCallback(), NULL);
    bflb_irq_enable(M154_INT_IRQn);

    /* OpenThread alarm/radio platform drivers. */
    ot_alarmInit();
    ot_radioInit();
}
SYSINIT(ot_port_154, SI_SUB_WIRELESS, SI_ORDER_SECOND, ot_port_sysinit, NULL);
