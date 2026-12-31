/* Copyright (c) 2026 Bouffalo Lab
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CHRY_SPI_PORT_BFLB_H
#define CHRY_SPI_PORT_BFLB_H

#include "chry_spi.h"
#include "bflb_spi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Supply this context through chry_spi_host.user_data before chry_spi_init().
 * spi/gpio are caller-owned LHAL handles; spi_idx is unused by this port.
 * Configure CLK/MOSI/MISO pinmux before init. CS is an active-low GPIO.
 * A zero initial frequency selects 8 MHz. No DMA alignment is required.
 * Only single-line, MSB-first, 8-bit, mode 0/3 transfers are supported.
 * format/initialized are private state; initialize them to zero.
 *
 * lock/unlock are an optional pair for sharing the SPI controller. They cover
 * frequency selection and one complete CS transaction. Serialize complete
 * NAND/NOR/LevelX calls separately: NAND cache state spans transactions.
 * Init/deinit and host/context changes require exclusive access.
 */
typedef struct {
    struct bflb_device_s *spi;
    struct bflb_device_s *gpio;
    uint32_t frequency;
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    void *lock_ctx;
    uint8_t format;
    bool initialized;
} chry_spi_bflb_port_t;

#ifdef __cplusplus
}
#endif

#endif
