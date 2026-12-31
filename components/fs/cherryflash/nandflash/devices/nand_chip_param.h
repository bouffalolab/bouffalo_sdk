/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef NAND_CHIP_PARAM_H
#define NAND_CHIP_PARAM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAND_CHIP_ID_MAX_LEN (3U)

struct chry_nandflash;

/* Physical byte offset relative to the spare start, not the page start. */
typedef struct nand_spare_region {
    uint16_t offset;
    uint16_t length;
} nand_spare_region_t;

typedef struct nand_chip_param {
    const char *name;

    /* Wire order: manufacturer ID, followed by device ID byte(s). */
    uint8_t id[NAND_CHIP_ID_MAX_LEN];
    uint8_t id_len;

    /* READ_JEDEC_ID: opcode, optional zero address, dummy clocks, then ID.
     * Address and dummy phases are both single-line.
     */
    uint8_t id_address_bytes;
    uint8_t id_dummy_cycles;

    /* Best cache-read commands for dual/quad hosts. Column address is 16 bits.
     * Dummy bytes use the address-phase line width: BBh=2, EBh=4, others=1.
     */
    uint8_t read_dual_opcode;
    uint8_t read_quad_opcode;
    uint8_t read_quad_dummy_bytes;

    uint32_t page_size;

    /* Physical spare size; ECC-owned bytes are not necessarily user-writable. */
    uint16_t spare_size;

    /* Return one host-writable region by section (offset relative to spare).
     * Return 0 on success, -CHRY_SPI_ERR_RANGE after the last section, or
     * -CHRY_SPI_ERR_INVAL for invalid pointers. No region array is stored.
     * Regions may include unprotected metadata and bad-block marker bytes;
     * callers must reserve the latter. See ../../README.md.
     */
    int (*spare_get_user)(const struct nand_chip_param *chip, uint32_t section,
                          nand_spare_region_t *region);
    uint16_t pages_per_block;
    uint32_t block_count;

    /* Runtime bad-block marking policy, separate from factory marker scanning:
     * mark the first bad_marker_pages pages of a block, starting at page 0.
     * Write bad_marker_bytes consecutive bytes at column page_size (spare start).
     */
    uint8_t bad_marker_pages;
    uint8_t bad_marker_bytes;

    /* Main-area bytes per ECC step, excluding metadata/parity bytes. */
    uint16_t ecc_step_size;
    uint8_t ecc_strength;

    /* SPI frequency ceiling under datasheet load/timing conditions. */
    uint32_t max_spi_hz;

    /* B0h: new_value = (old_value & ~configuration_mask) | configuration_value. */
    uint8_t configuration_mask;
    uint8_t configuration_value;

    /* A0h: clear these bits to disable block protection and hardware WP mode. */
    uint8_t protection_mask;

    /* Decode C0h ECC status: 0 = clean, positive = corrected-bit count
     * (or the upper bound of the reported range), negative = error.
     * May read additional feature registers through nandflash.
     */
    int (*ecc_get_status)(struct chry_nandflash *nandflash, uint8_t status);

    /* Original entries use datasheet maxima. Imported entries use conservative
     * software timeout bounds; see ../../README.md.
     */
    uint32_t program_max_us;
    uint32_t erase_max_us;
} nand_chip_param_t;

typedef struct nand_chip_table {
    const nand_chip_param_t *chips;
    uint32_t count;
} nand_chip_table_t;

extern const nand_chip_table_t *const nand_chip_tables[];
extern const uint32_t nand_chip_table_count;

#ifdef __cplusplus
}
#endif

#endif /* NAND_CHIP_PARAM_H */
