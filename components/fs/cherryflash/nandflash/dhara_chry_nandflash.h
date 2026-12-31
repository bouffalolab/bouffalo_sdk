/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef DHARA_CHRY_NANDFLASH_H
#define DHARA_CHRY_NANDFLASH_H

#include "chry_nandflash.h"

#ifdef __cplusplus
extern "C" {
#endif

#include "dhara/map.h"

typedef struct dhara_chry_nandflash {
    struct dhara_nand nand; /* Must be first for the Dhara callbacks. */
    chry_nandflash_t *nandflash;
    uint32_t start_block;
    uint8_t *page_buffer;
    uint32_t tag_offset;
    int io_error;
} dhara_chry_nandflash_t;

/* Supply a DMA-safe page + spare buffer separate from the Dhara map buffer.
 * Serialize access. Check io_error even after resume: some Dhara callbacks
 * cannot return an error. After a transport fault, reinitialize and resume.
 */
int dhara_chry_nandflash_init(dhara_chry_nandflash_t *port, chry_nandflash_t *nandflash,
                              uint32_t start_block, uint32_t block_count,
                              uint8_t *page_buffer, uint32_t buffer_size);

#ifdef __cplusplus
}
#endif

#endif
