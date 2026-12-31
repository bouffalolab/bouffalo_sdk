/*
 * Copyright (c) 2026, sakumisu
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CHRY_NORFLASH_H
#define CHRY_NORFLASH_H

#include "chry_spi.h"
#include "norflash_sfdp_def.h"

/* Retain the selected SFDP tables for inspection after initialization.
 * A static sector-map table has at most 254 regions (255 DWORDs minus header).
 * An optional table is absent when its parameter header length is zero.
 * BFPT data beyond this SDK's structure size is not read.
 */
typedef struct chry_norflash_sfdp {
    norflash_sfdp_header_t header;
    norflash_sfdp_parameter_header_t bfpt_header;
    norflash_sfdp_bfpt_t bfpt;
    norflash_sfdp_parameter_header_t instruction_4byte_header;
    norflash_sfdp_4byte_instruction_table_t instruction_4byte;
    norflash_sfdp_parameter_header_t sector_map_header;
    norflash_sfdp_sector_map_header_t sector_map;
    norflash_sfdp_sector_map_region_t regions[NORFLASH_SFDP_MAX_PARAMETER_DWORDS - 1U];
} chry_norflash_sfdp_t;

typedef struct chry_norflash_erase_type {
    uint32_t size;
    uint32_t max_us;
    uint8_t opcode;
} chry_norflash_erase_type_t;

typedef struct chry_norflash {
    struct chry_spi_host *host;
    chry_norflash_sfdp_t sfdp;
    uint32_t size;
    uint32_t freq;
    uint32_t page_size;
    uint32_t sector_size; /* Smallest erase size usable throughout this device. */
    uint32_t block_size;  /* Largest usable erase size; may equal sector_size. */
    uint32_t total_sectors;
    uint32_t program_max_us;
    chry_norflash_erase_type_t erase_types[4];
    uint16_t cs_pin;
    uint8_t id[3];
    uint8_t address_bytes;
    uint8_t read_opcode;
    uint8_t read_address_lines;
    uint8_t read_lines;
    uint8_t read_dummy_bytes;
    uint8_t program_opcode;
    uint8_t program_address_lines;
    uint8_t program_lines;
    uint8_t erase_opcode;
    uint8_t block_erase_opcode;
    uint8_t busy_opcode;
    uint8_t erase_type;
    uint8_t block_erase_type;
} chry_norflash_t;

#ifdef __cplusplus
extern "C" {
#endif

int chry_norflash_init(chry_norflash_t *norflash,
                       struct chry_spi_host *host,
                       uint16_t cs_pin,
                       uint32_t freq);
int chry_norflash_erase(chry_norflash_t *norflash,
                        uint32_t start_address,
                        uint32_t len);
int chry_norflash_read(chry_norflash_t *norflash,
                       uint32_t address,
                       uint8_t *buf,
                       uint32_t len);
int chry_norflash_write(chry_norflash_t *norflash,
                        uint32_t address,
                        const uint8_t *buf,
                        uint32_t len);

int chry_norflash_read_status_register(chry_norflash_t *norflash,
                                       uint8_t read_opcode,
                                       uint8_t *value);
int chry_norflash_write_status_register(chry_norflash_t *norflash,
                                        uint8_t write_opcode,
                                        const uint8_t *buf,
                                        uint32_t len);
#ifdef __cplusplus
}
#endif
#endif
