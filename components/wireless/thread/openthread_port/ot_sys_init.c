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
 *   OpenThread radio/platform bring-up, owned by SDK SYSINIT (like
 *   the Wi-Fi/RF flow): every OpenThread host starts from the same
 *   initialized radio and platform drivers, including Wi-Fi-less (Thread
 *   only) images where no other SYSINIT record touches the 2.4G radio.
 *
 *   Hosts (CHIP ThreadStackManager, otrStackTask, NCP/RCP) re-init their own
 *   context afterwards; the calls here are idempotent.
 */

#include <openthread_port.h>
#include "ot_host.h"
#include <sysinit.h>

#if defined(__has_include)
#if __has_include("ot_host_config.h")
#include "ot_host_config.h"
#endif
#endif

#ifndef OT_HOST_UART_NAME
#define OT_HOST_UART_NAME "uart1"
#endif
#ifndef OT_HOST_DMA_RX_NAME
#define OT_HOST_DMA_RX_NAME "dma0_ch4"
#endif
#ifndef OT_HOST_DMA_TX_NAME
#define OT_HOST_DMA_TX_NAME "dma0_ch5"
#endif
#ifndef OT_HOST_UART_BAUDRATE
#define OT_HOST_UART_BAUDRATE 460800
#endif
#ifndef OT_HOST_UART_RTS_PIN
#define OT_HOST_UART_RTS_PIN OT_RCP_HOST_GPIO_NONE
#endif
#ifndef OT_HOST_UART_CTS_PIN
#define OT_HOST_UART_CTS_PIN OT_RCP_HOST_GPIO_NONE
#endif
#ifndef OT_HOST_RCP_RESET_PIN
#define OT_HOST_RCP_RESET_PIN OT_RCP_HOST_GPIO_NONE
#endif
#ifndef OT_HOST_RCP_BOOT_PIN
#define OT_HOST_RCP_BOOT_PIN OT_RCP_HOST_GPIO_NONE
#endif

#if defined(CONFIG_OT_HOST) && CONFIG_OT_HOST
#ifndef OT_HOST_UART_TX_PIN
#if defined(BL616)
#define OT_HOST_UART_TX_PIN 23
#elif defined(BL616CL)
#define OT_HOST_UART_TX_PIN 24
#elif defined(BL618DG)
#define OT_HOST_UART_TX_PIN 20
#else
#error "Define OT_HOST_UART_TX_PIN in ot_host_config.h for this platform."
#endif
#endif

#ifndef OT_HOST_UART_RX_PIN
#if defined(BL616)
#define OT_HOST_UART_RX_PIN 24
#elif defined(BL616CL)
#define OT_HOST_UART_RX_PIN 25
#elif defined(BL618DG)
#define OT_HOST_UART_RX_PIN 21
#else
#error "Define OT_HOST_UART_RX_PIN in ot_host_config.h for this platform."
#endif
#endif
#endif

#include CHIP_HDR
#include CHIP_GLB_HDR

#include <bflb_irq.h>
#include <bflb_rtc.h>

#if defined(CONFIG_OT_HOST) && CONFIG_OT_HOST

static void ot_sysinit(const void * arg)
{
    (void) arg;

#if defined(CONFIG_OTBR_WIFI_ONLY_TEST) && CONFIG_OTBR_WIFI_ONLY_TEST
    /* Isolate the OTBR Wi-Fi flow without initializing the Thread radio. */
    return;
#endif

    const ot_rcp_host_config_t config = {
        .uart_name   = OT_HOST_UART_NAME,
        .dma_rx_name = OT_HOST_DMA_RX_NAME,
        .dma_tx_name = OT_HOST_DMA_TX_NAME,
        .baudrate    = OT_HOST_UART_BAUDRATE,
        .tx_pin      = OT_HOST_UART_TX_PIN,
        .rx_pin      = OT_HOST_UART_RX_PIN,
        .rts_pin     = OT_HOST_UART_RTS_PIN,
        .cts_pin     = OT_HOST_UART_CTS_PIN,
        .reset_pin   = OT_HOST_RCP_RESET_PIN,
        .boot_pin    = OT_HOST_RCP_BOOT_PIN,
    };

    ot_rcpHostSetConfig(&config);

    ot_alarmInit();
    ot_radioInit();
}

#else

#include <lmac154.h>
#include <lmac154_fpt.h>
#include <zb_timer.h>

/* Convert the board RTC's nominal 32.768 kHz counter to 802.15.4 symbols. */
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

static void ot_sysinit(const void * arg)
{
    (void) arg;

#if defined(CONFIG_OTBR_WIFI_ONLY_TEST) && CONFIG_OTBR_WIFI_ONLY_TEST
    /* Isolate the OTBR Wi-Fi flow without initializing the Thread radio. */
    return;
#endif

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

#if defined(BL616) || defined(BL702L) || defined (BL618DG)
    lmac154_setFramePendingMode(LMAC154_FPT_ANY);
#endif

    zb_timer_cfg(ot_port_rtc_symbol_counter());

    lmac154_disableRx();

#if defined(CONFIG_LMAC154) && CONFIG_LMAC154 && (!defined(CONFIG_SUBG) || !CONFIG_SUBG)
    bflb_irq_attach(M154_INT_IRQn, (irq_callback) lmac154_getInterruptCallback(), NULL);
    bflb_irq_enable(M154_INT_IRQn);
#endif

    ot_alarmInit();
    ot_radioInit();
}
#endif

SYSINIT(ot_radio, SI_SUB_WIRELESS, SI_ORDER_SECOND, ot_sysinit, NULL);
