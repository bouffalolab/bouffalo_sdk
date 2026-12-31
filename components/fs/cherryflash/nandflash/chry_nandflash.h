/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CHRY_NANDFLASH_H
#define CHRY_NANDFLASH_H

#include "chry_spi.h"
#include "devices/nand_chip_param.h"

typedef struct chry_nandflash {
    struct chry_spi_host *host;
    const nand_chip_param_t *chip;
    uint16_t cs_pin;
    uint32_t freq;
    uint8_t read_opcode;
    uint8_t read_address_lines;
    uint8_t read_lines;
    uint8_t read_dummy_bytes;
    uint8_t program_opcode;
    uint8_t program_address_lines;
    uint8_t program_lines;
} chry_nandflash_t;

#ifdef __cplusplus
extern "C" {
#endif

int chry_nandflash_init(chry_nandflash_t *nandflash,
                        struct chry_spi_host *host,
                        uint16_t cs_pin,
                        uint32_t freq);
int chry_nandflash_erase(chry_nandflash_t *nandflash, uint32_t block);
int chry_nandflash_read(chry_nandflash_t *nandflash,
                        uint32_t block,
                        uint32_t page,
                        uint32_t column,
                        uint8_t *buf,
                        uint32_t len);
int chry_nandflash_write(chry_nandflash_t *nandflash,
                         uint32_t block,
                         uint32_t page,
                         uint32_t column,
                         const uint8_t *buf,
                         uint32_t len);

/* Device ECC callbacks may read extended status registers. */
int chry_nandflash_get_feature(chry_nandflash_t *nandflash, uint8_t address, uint8_t *value);
/* Return a physical writable spare region; RANGE marks the end. */
int chry_nandflash_spare_get_user(chry_nandflash_t *nandflash, uint32_t section,
                                  nand_spare_region_t *region);
#ifdef __cplusplus
}
#endif

#endif /* CHRY_NANDFLASH_H */
