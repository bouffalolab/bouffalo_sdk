/*
 * Copyright (c) 2026, sakumisu
 * SPDX-License-Identifier: Apache-2.0
 */
#include "chry_norflash.h"
#include "norflash_sfdp_def.h"

#define CHRY_NORFLASH_SFDP_HZ   (10000000U)
#define CHRY_NORFLASH_READY_US  (120000000U)
#define CHRY_NORFLASH_MARGIN_US (1000U)

static int chry_norflash_transfer(chry_norflash_t *flash, uint8_t opcode,
                             uint32_t address, uint8_t address_bytes, uint8_t address_lines,
                             uint8_t dummy_bytes, uint8_t lines,
                             const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    struct chry_spi_request req;
    memset(&req, 0, sizeof(req));
    req.cs_pin = flash->cs_pin;
    req.freq = flash->freq;
    req.cmd_phase.cmd = opcode;
    req.cmd_phase.cmd_mode = CHRY_SPI_CMDMODE_1LINES;
    req.addr_phase.addr = address;
    req.addr_phase.addr_size = address_bytes;
    req.addr_phase.addr_mode = address_bytes ? address_lines : CHRY_SPI_ADDRMODE_NONE;
    req.dummy_phase.dummy_bytes = dummy_bytes;
    req.data_phase.direction = rx ? CHRY_SPI_DATA_READ : CHRY_SPI_DATA_WRITE;
    req.data_phase.data_mode = len ? lines : CHRY_SPI_DATAMODE_NONE;
    req.data_phase.buf = rx ? rx : (uint8_t *)tx;
    req.data_phase.len = len;
    return chry_spi_transfer(flash->host, &req);
}

static int chry_norflash_command(chry_norflash_t *flash, uint8_t opcode,
                            uint32_t address, uint8_t address_bytes,
                            uint8_t dummy_bytes, uint8_t lines,
                            const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    return chry_norflash_transfer(flash, opcode, address, address_bytes, CHRY_SPI_ADDRMODE_1LINES,
                             dummy_bytes, lines, tx, rx, len);
}

static int chry_norflash_wait_ready(chry_norflash_t *flash, uint32_t timeout_us)
{
    uint32_t start = chry_spi_get_time_us();
    uint8_t status;
    int ret;
    do {
        ret = chry_norflash_read_status_register(flash, flash->busy_opcode, &status);
        if (ret != 0) {
            return ret;
        }
        if (flash->busy_opcode == NORFLASH_CMD_READ_FLAG_STATUS_REG ?
                (status & 0x80U) != 0U :
                (status & NORFLASH_STATUS_BUSY) == 0U) {
            return 0;
        }
    } while ((uint32_t)(chry_spi_get_time_us() - start) < timeout_us);
    return -CHRY_SPI_ERR_TIMEOUT;
}

static int chry_norflash_write_enable(chry_norflash_t *flash)
{
    uint8_t status;
    int ret = chry_norflash_command(flash, NORFLASH_CMD_WRITE_ENABLE, 0U, CHRY_SPI_ADDRSIZE_NONE,
                                   0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_read_status_register(flash, NORFLASH_CMD_READ_STATUS_REG1, &status);
    if (ret != 0) {
        return ret;
    }
    return (status & NORFLASH_STATUS_WEL) ? 0 : -CHRY_SPI_ERR_IO;
}

static int chry_norflash_sfdp_read(chry_norflash_t *flash, uint32_t address, uint8_t *buf, uint32_t len)
{
    if (address > 0xFFFFFFU || len > 0x1000000U - address) {
        return -CHRY_SPI_ERR_RANGE;
    }
    return chry_norflash_command(flash, NORFLASH_CMD_READ_SFDP, address, CHRY_SPI_ADDRSIZE_24BITS, 1U,
                            CHRY_SPI_DATAMODE_1LINES, NULL, buf, len);
}

static int chry_norflash_sector_map(chry_norflash_t *flash, uint8_t *erase_mask)
{
    chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    const norflash_sfdp_parameter_header_t *table = &sfdp->sector_map_header;
    uint32_t regions, i, j;
    uint32_t total = 0U;
    int ret;
    if (table->dword1.length_dwords == 0U) {
        return 0;
    }
    ret = chry_norflash_sfdp_read(flash, table->dword2.table_pointer,
                             (uint8_t *)&sfdp->sector_map, sizeof(sfdp->sector_map));
    if (ret != 0) {
        return ret;
    }
    if (sfdp->sector_map.dword1.descriptor_type != NORFLASH_SFDP_SECTOR_MAP_DESCRIPTOR_MAP ||
        !sfdp->sector_map.dword1.sequence_end || sfdp->sector_map.dword1.configuration_id != 0U) {
        printf("[norflash] dynamic sector maps are unsupported\n");
        return -CHRY_SPI_ERR_INVAL;
    }
    regions = sfdp->sector_map.dword1.region_count_minus_one + 1U;
    if (regions + 1U > table->dword1.length_dwords) {
        return -CHRY_SPI_ERR_INVAL;
    }
    ret = chry_norflash_sfdp_read(flash, table->dword2.table_pointer + sizeof(sfdp->sector_map),
                             (uint8_t *)sfdp->regions, regions * sizeof(sfdp->regions[0]));
    if (ret != 0) {
        return ret;
    }
    for (i = 0U; i < regions; i++) {
        const norflash_sfdp_sector_map_region_t *region = &sfdp->regions[i];
        uint32_t units = region->dword1.size_256bytes_minus_one + 1U;
        uint32_t size;
        if (units > UINT32_MAX / NORFLASH_SFDP_SECTOR_MAP_REGION_SIZE_UNIT) {
            return -CHRY_SPI_ERR_RANGE;
        }
        size = units * NORFLASH_SFDP_SECTOR_MAP_REGION_SIZE_UNIT;
        if (size > flash->size - total) {
            return -CHRY_SPI_ERR_INVAL;
        }
        uint8_t supported = (uint8_t)(region->dword1.support_erase_type1 |
                                      (region->dword1.support_erase_type2 << 1) |
                                      (region->dword1.support_erase_type3 << 2) |
                                      (region->dword1.support_erase_type4 << 3));
        *erase_mask &= supported;
        for (j = 0U; j < 4U; j++) {
            uint32_t erase_size = flash->erase_types[j].size;
            if (erase_size && (total % erase_size || size % erase_size)) {
                *erase_mask &= (uint8_t) ~(1U << j);
            }
        }
        total += size;
    }
    return total == flash->size ? 0 : -CHRY_SPI_ERR_INVAL;
}

static int chry_norflash_status_write_enable(chry_norflash_t *flash, uint8_t opcode)
{
    const chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    bool volatile_enable = false;

    if (opcode == NORFLASH_CMD_WRITE_STATUS_REG1) {
        if (sfdp->bfpt_header.dword1.length_dwords >= 16U) {
            uint32_t methods = sfdp->bfpt.dword16.status_register_write_enable_methods;
            if ((methods & 0x13U) == 0U) {
                if ((methods & 0x0CU) == 0U) {
                    printf("[norflash] unsupported status register write-enable method\n");
                    return -CHRY_SPI_ERR_INVAL;
                }
                volatile_enable = true;
            }
        } else {
            volatile_enable = sfdp->bfpt.dword1.volatile_status_block_protect &&
                              !sfdp->bfpt.dword1.volatile_status_write_enable_opcode;
        }
    }
    if (volatile_enable) {
        return chry_norflash_command(flash, NORFLASH_CMD_VOLATILE_STATUS_WRITE_ENABLE,
                                0U, CHRY_SPI_ADDRSIZE_NONE, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    }
    return chry_norflash_write_enable(flash);
}

static int chry_norflash_quad_enable(chry_norflash_t *flash, uint8_t qer)
{
    uint8_t values[2] = { 0 };
    uint8_t read_opcode, write_opcode, mask, verify;
    uint8_t index = 0U;
    uint32_t len = 1U;
    int ret;

    read_opcode = NORFLASH_CMD_READ_STATUS_REG2;
    write_opcode = NORFLASH_CMD_WRITE_STATUS_REG1;
    mask = 0x02U;
    switch (qer) {
        case NORFLASH_SFDP_QER_NONE:
            return 0;
        case NORFLASH_SFDP_QER_SR1_BIT6:
            read_opcode = NORFLASH_CMD_READ_STATUS_REG1;
            mask = 0x40U;
            break;
        case NORFLASH_SFDP_QER_SR2_BIT7:
            read_opcode = NORFLASH_CMD_READ_STATUS_REG2_ALT;
            write_opcode = NORFLASH_CMD_WRITE_STATUS_REG2_ALT;
            mask = 0x80U;
            break;
        case NORFLASH_SFDP_QER_SR2_BIT1_CLEAR_ON_1BYTE_WRITE:
        case NORFLASH_SFDP_QER_SR2_BIT1_PRESERVE_ON_1BYTE_WRITE:
        case NORFLASH_SFDP_QER_SR2_BIT1:
            index = 1U;
            len = 2U;
            break;
        case NORFLASH_SFDP_QER_SR2_BIT1_WRITE_REG2:
            write_opcode = NORFLASH_CMD_WRITE_STATUS_REG2;
            break;
        default:
            return -CHRY_SPI_ERR_INVAL;
    }
    ret = chry_norflash_read_status_register(flash, read_opcode, &values[index]);
    if (ret != 0 || (values[index] & mask) != 0U) {
        return ret;
    }
    if (len == 2U) {
        ret = chry_norflash_read_status_register(flash, NORFLASH_CMD_READ_STATUS_REG1, &values[0]);
        if (ret != 0) {
            return ret;
        }
    }
    values[index] |= mask;
    ret = chry_norflash_write_status_register(flash, write_opcode, values, len);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_read_status_register(flash, read_opcode, &verify);
    if (ret != 0) {
        return ret;
    }
    return (verify & mask) != 0U ? 0 : -CHRY_SPI_ERR_IO;
}

static int chry_norflash_erase_parameter(chry_norflash_t *flash, uint32_t index,
                                    uint32_t exponent, uint32_t opcode,
                                    uint32_t time_count, uint32_t time_unit,
                                    uint8_t *erase_mask)
{
    static const uint32_t units[4] = { 1000U, 16000U, 128000U, 1000000U };
    const chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    chry_norflash_erase_type_t *type = &flash->erase_types[index];
    if (exponent == 0U) {
        return 0;
    }
    if (exponent >= 32U || opcode == 0U || opcode == 0xFFU) {
        return -CHRY_SPI_ERR_INVAL;
    }
    type->size = 1U << exponent;
    type->opcode = (uint8_t)opcode;
    type->max_us = CHRY_NORFLASH_READY_US;
    if (sfdp->bfpt_header.dword1.length_dwords >= 10U) {
        type->max_us = (time_count + 1U) * units[time_unit] *
                       2U * (sfdp->bfpt.dword10.erase_time_multiplier + 1U);
    }
    if (type->size <= flash->size && flash->size % type->size == 0U) {
        *erase_mask |= (uint8_t)(1U << index);
    }
    return 0;
}

static bool chry_norflash_set_read(chry_norflash_t *flash, uint8_t opcode,
                              uint8_t address_lines, uint8_t data_lines,
                              uint32_t mode_clocks, uint32_t dummy_clocks)
{
    uint32_t dummy_bits = (mode_clocks + dummy_clocks) * address_lines;
    if (opcode == 0U || opcode == 0xFFU || dummy_bits % 8U != 0U) {
        return false;
    }
    flash->read_opcode = opcode;
    flash->read_address_lines = address_lines;
    flash->read_lines = data_lines;
    flash->read_dummy_bytes = (uint8_t)(dummy_bits / 8U);
    return true;
}

static int chry_norflash_read_sfdp(chry_norflash_t *flash)
{
    chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    norflash_sfdp_bfpt_t *bfpt = &sfdp->bfpt;
    norflash_sfdp_4byte_instruction_table_t *bait = &sfdp->instruction_4byte;
    uint32_t i, count, length;
    int ret;

    ret = chry_norflash_sfdp_read(flash, NORFLASH_SFDP_HEADER_ADDRESS,
                             (uint8_t *)&sfdp->header, sizeof(sfdp->header));
    if (ret != 0) {
        return ret;
    }
    if (sfdp->header.dword1.signature != NORFLASH_SFDP_SIGNATURE ||
        sfdp->header.dword2.major_revision != NORFLASH_SFDP_MAJOR_REVISION ||
        sfdp->header.dword2.parameter_header_count_minus_one == NORFLASH_SFDP_NPH_RESERVED ||
        sfdp->header.dword2.access_protocol != NORFLASH_SFDP_ACCESS_PROTOCOL) {
        printf("[norflash] missing/unsupported SFDP header\n");
        return -CHRY_SPI_ERR_INVAL;
    }

    count = sfdp->header.dword2.parameter_header_count_minus_one + 1U;
    printf("[norflash] SFDP %u.%u, %u parameter headers\n",
           (unsigned)sfdp->header.dword2.major_revision,
           (unsigned)sfdp->header.dword2.minor_revision, (unsigned int)count);

    for (i = 0U; i < count; i++) {
        norflash_sfdp_parameter_header_t header;
        norflash_sfdp_parameter_header_t *selected = NULL;
        uint16_t id;
        ret = chry_norflash_sfdp_read(flash, NORFLASH_SFDP_PARAMETER_HEADER_ADDRESS + i * (uint32_t)sizeof(header),
                                 (uint8_t *)&header, sizeof(header));
        if (ret != 0) {
            return ret;
        }
        id = (uint16_t)(header.dword1.parameter_id_lsb | (header.dword2.parameter_id_msb << 8));
        printf("[norflash]   parameter %04X: rev %u.%u, %u DWORDs, offset 0x%06X\n",
               (unsigned)id, (unsigned)header.dword1.major_revision,
               (unsigned)header.dword1.minor_revision, (unsigned)header.dword1.length_dwords,
               (unsigned int)header.dword2.table_pointer);
        if (id == NORFLASH_SFDP_PARAMETER_ID_BFPT) {
            selected = &sfdp->bfpt_header;
        } else if (id == NORFLASH_SFDP_PARAMETER_ID_4BYTE_INSTRUCTION) {
            selected = &sfdp->instruction_4byte_header;
        } else if (id == NORFLASH_SFDP_PARAMETER_ID_SECTOR_MAP) {
            selected = &sfdp->sector_map_header;
            if (header.dword1.major_revision != 1U || header.dword1.length_dwords == 0U) {
                return -CHRY_SPI_ERR_INVAL;
            }
        }
        if (selected && header.dword1.major_revision == 1U && header.dword1.length_dwords != 0U &&
            (selected->dword1.length_dwords == 0U ||
             header.dword1.minor_revision > selected->dword1.minor_revision ||
             (header.dword1.minor_revision == selected->dword1.minor_revision &&
              header.dword1.length_dwords > selected->dword1.length_dwords))) {
            if ((header.dword2.table_pointer & 3U) ||
                header.dword1.length_dwords * 4U > 0x1000000U - header.dword2.table_pointer) {
                return -CHRY_SPI_ERR_INVAL;
            }
            *selected = header;
        }
    }

    if (sfdp->bfpt_header.dword1.length_dwords < NORFLASH_SFDP_BFPT_DWORDS_JESD216) {
        return -CHRY_SPI_ERR_INVAL;
    }

    length = sfdp->bfpt_header.dword1.length_dwords * 4U;
    if (length > sizeof(*bfpt)) {
        length = sizeof(*bfpt);
    }

    ret = chry_norflash_sfdp_read(flash, sfdp->bfpt_header.dword2.table_pointer, (uint8_t *)bfpt, length);
    if (ret != 0) {
        return ret;
    }

    /* Retain 4BAIT even when three-byte addresses suffice. */
    if (sfdp->instruction_4byte_header.dword1.length_dwords >= 2U) {
        ret = chry_norflash_sfdp_read(flash, sfdp->instruction_4byte_header.dword2.table_pointer,
                                 (uint8_t *)bait, sizeof(*bait));
        if (ret != 0) {
            return ret;
        }
    }

    return 0;
}

static int chry_norflash_parse_geometry(chry_norflash_t *flash)
{
    const chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    const norflash_sfdp_bfpt_t *bfpt = &sfdp->bfpt;
    uint32_t bits;
    uint32_t i, minimum = UINT32_MAX, maximum = 0U;
    uint8_t address_mode, erase_mask = 0U;
    int ret;

    if (bfpt->dword2.density_is_exponent) {
        /* Convert the bit exponent to bytes before shifting; reject 4 GiB+. */
        if (bfpt->dword2.density < 3U || bfpt->dword2.density > 34U) {
            return -CHRY_SPI_ERR_RANGE;
        }
        flash->size = 1U << (bfpt->dword2.density - 3U);
    } else {
        bits = bfpt->dword2.density + 1U;
        if (bits < 8U || (bits & 7U)) {
            return -CHRY_SPI_ERR_INVAL;
        }
        flash->size = bits / 8U;
    }

    address_mode = (uint8_t)bfpt->dword1.address_bytes;
    if (address_mode == 3U || (address_mode == NORFLASH_SFDP_ADDRESS_3BYTE_ONLY && flash->size > 0x1000000U)) {
        return -CHRY_SPI_ERR_INVAL;
    }

    flash->address_bytes = (address_mode == NORFLASH_SFDP_ADDRESS_4BYTE_ONLY || flash->size > 0x1000000U) ? 4U : 3U;
    /* Legacy BFPT has no page-size field; byte programs remain safe. */
    flash->page_size = sfdp->bfpt_header.dword1.length_dwords >= 11U ?
                           1U << bfpt->dword11.page_size_exponent :
                           1U;

    ret = chry_norflash_erase_parameter(flash, 0U, bfpt->dword8.erase_type1_size_exponent,
                                   bfpt->dword8.erase_type1_opcode, bfpt->dword10.erase_type1_time_count,
                                   bfpt->dword10.erase_type1_time_unit, &erase_mask);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_erase_parameter(flash, 1U, bfpt->dword8.erase_type2_size_exponent,
                                   bfpt->dword8.erase_type2_opcode, bfpt->dword10.erase_type2_time_count,
                                   bfpt->dword10.erase_type2_time_unit, &erase_mask);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_erase_parameter(flash, 2U, bfpt->dword9.erase_type3_size_exponent,
                                   bfpt->dword9.erase_type3_opcode, bfpt->dword10.erase_type3_time_count,
                                   bfpt->dword10.erase_type3_time_unit, &erase_mask);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_erase_parameter(flash, 3U, bfpt->dword9.erase_type4_size_exponent,
                                   bfpt->dword9.erase_type4_opcode, bfpt->dword10.erase_type4_time_count,
                                   bfpt->dword10.erase_type4_time_unit, &erase_mask);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_sector_map(flash, &erase_mask);
    if (ret != 0) {
        return ret;
    }

    for (i = 0U; i < 4U; i++) {
        uint32_t size = flash->erase_types[i].size;
        if ((erase_mask & (1U << i)) == 0U) {
            continue;
        }
        if (size < minimum) {
            minimum = size;
            flash->erase_type = (uint8_t)i;
        }
        if (size > maximum) {
            maximum = size;
            flash->block_erase_type = (uint8_t)i;
        }
    }
    if (maximum == 0U) {
        return -CHRY_SPI_ERR_INVAL;
    }
    flash->sector_size = minimum;
    flash->total_sectors = (uint32_t)(flash->size / minimum);
    flash->block_size = maximum;
    return 0;
}

static void chry_norflash_parse_erase(chry_norflash_t *flash)
{
    const norflash_sfdp_4byte_instruction_table_t *bait = &flash->sfdp.instruction_4byte;
    if (flash->address_bytes == 4U) {
        uint8_t supported = (uint8_t)(bait->dword1.support_erase_type1 |
                                      (bait->dword1.support_erase_type2 << 1) |
                                      (bait->dword1.support_erase_type3 << 2) |
                                      (bait->dword1.support_erase_type4 << 3));
        uint8_t opcodes[4] = {
            (uint8_t)bait->dword2.erase_type1_opcode, (uint8_t)bait->dword2.erase_type2_opcode,
            (uint8_t)bait->dword2.erase_type3_opcode, (uint8_t)bait->dword2.erase_type4_opcode
        };
        for (uint32_t i = 0U; i < 4U; i++) {
            if ((supported & (1U << i)) && opcodes[i] != 0U && opcodes[i] != 0xFFU) {
                flash->erase_types[i].opcode = opcodes[i];
            }
        }
    }
    flash->erase_opcode = flash->erase_types[flash->erase_type].opcode;
    flash->block_erase_opcode = flash->erase_types[flash->block_erase_type].opcode;
}

static void chry_norflash_parse_program(chry_norflash_t *flash, uint8_t qer)
{
    const chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    const norflash_sfdp_bfpt_t *bfpt = &sfdp->bfpt;
    const norflash_sfdp_4byte_instruction_table_t *bait = &flash->sfdp.instruction_4byte;
    flash->program_max_us = 1000000U;

    if (sfdp->bfpt_header.dword1.length_dwords >= 11U) {
        uint32_t typical = (bfpt->dword11.page_program_time_count + 1U) *
                           (bfpt->dword11.page_program_time_unit ? 64U : 8U);
        uint32_t byte_time = (bfpt->dword11.first_byte_program_time_count + 1U) *
                             (bfpt->dword11.first_byte_program_time_unit ? 8U : 1U);
        uint32_t additional = (bfpt->dword11.additional_byte_program_time_count + 1U) *
                              (bfpt->dword11.additional_byte_program_time_unit ? 8U : 1U);
        byte_time += (flash->page_size - 1U) * additional;
        if (byte_time > typical) {
            typical = byte_time;
        }
        flash->program_max_us = typical * 2U * (bfpt->dword11.program_time_multiplier + 1U);
    }

    flash->program_opcode = flash->address_bytes == 4U && bait->dword1.support_page_program_1_1_1 ? NORFLASH_CMD_PAGE_PROGRAM_1_1_1_4B : NORFLASH_CMD_PAGE_PROGRAM_1_1_1_3B;
    flash->program_address_lines = CHRY_SPI_ADDRMODE_1LINES;
    flash->program_lines = CHRY_SPI_DATAMODE_1LINES;
    if (flash->host->iomode != CHRY_SPI_IOMODE_QUAD ||
        qer > NORFLASH_SFDP_QER_SR2_BIT1_WRITE_REG2) {
        return;
    }
    /* Select the program bus width, then the opcode for the address size. */
    if (bait->dword1.support_page_program_1_4_4) {
        flash->program_opcode = flash->address_bytes == 4U ?
                                    NORFLASH_CMD_PAGE_PROGRAM_1_4_4_4B : NORFLASH_CMD_PAGE_PROGRAM_1_4_4_3B;
        flash->program_address_lines = CHRY_SPI_ADDRMODE_4LINES;
        flash->program_lines = CHRY_SPI_DATAMODE_4LINES;
    } else if (bait->dword1.support_page_program_1_1_4) {
        flash->program_opcode = flash->address_bytes == 4U ?
                                    NORFLASH_CMD_PAGE_PROGRAM_1_1_4_4B : NORFLASH_CMD_PAGE_PROGRAM_1_1_4_3B;
        flash->program_lines = CHRY_SPI_DATAMODE_4LINES;
    }
}

static void chry_norflash_parse_read(chry_norflash_t *flash, uint8_t qer)
{
    const norflash_sfdp_bfpt_t *bfpt = &flash->sfdp.bfpt;
    const norflash_sfdp_4byte_instruction_table_t *bait = &flash->sfdp.instruction_4byte;

    flash->read_opcode = NORFLASH_CMD_FAST_READ_1_1_1_3B;
    if (flash->address_bytes == 4U) {
        if (bait->dword1.support_fast_read_1_1_1) {
            flash->read_opcode = NORFLASH_CMD_FAST_READ_1_1_1_4B;
        } else if (bait->dword1.support_read_1_1_1) {
            flash->read_opcode = NORFLASH_CMD_READ_1_1_1_4B;
        }
    }
    flash->read_address_lines = CHRY_SPI_ADDRMODE_1LINES;
    flash->read_lines = CHRY_SPI_DATAMODE_1LINES;
    flash->read_dummy_bytes = (uint8_t)(flash->read_opcode == NORFLASH_CMD_READ_1_1_1_4B ? 0U : 1U);

    if (flash->host->iomode == CHRY_SPI_IOMODE_QUAD && qer <= NORFLASH_SFDP_QER_SR2_BIT1_WRITE_REG2) {
        if (bfpt->dword1.support_fast_read_1_4_4 &&
            chry_norflash_set_read(flash, flash->address_bytes == 4U && bait->dword1.support_fast_read_1_4_4 ? NORFLASH_CMD_FAST_READ_1_4_4_4B : (uint8_t)bfpt->dword3.opcode_1_4_4,
                              CHRY_SPI_ADDRMODE_4LINES, CHRY_SPI_DATAMODE_4LINES,
                              bfpt->dword3.mode_clocks_1_4_4, bfpt->dword3.dummy_clocks_1_4_4)) {
            return;
        }
        if (bfpt->dword1.support_fast_read_1_1_4 &&
            chry_norflash_set_read(flash, flash->address_bytes == 4U && bait->dword1.support_fast_read_1_1_4 ? NORFLASH_CMD_FAST_READ_1_1_4_4B : (uint8_t)bfpt->dword3.opcode_1_1_4,
                              CHRY_SPI_ADDRMODE_1LINES, CHRY_SPI_DATAMODE_4LINES,
                              bfpt->dword3.mode_clocks_1_1_4, bfpt->dword3.dummy_clocks_1_1_4)) {
            return;
        }
    } else if (flash->host->iomode == CHRY_SPI_IOMODE_DUAL) {
        if (bfpt->dword1.support_fast_read_1_2_2 &&
            chry_norflash_set_read(flash, flash->address_bytes == 4U && bait->dword1.support_fast_read_1_2_2 ? NORFLASH_CMD_FAST_READ_1_2_2_4B : (uint8_t)bfpt->dword4.opcode_1_2_2,
                              CHRY_SPI_ADDRMODE_2LINES, CHRY_SPI_DATAMODE_2LINES,
                              bfpt->dword4.mode_clocks_1_2_2, bfpt->dword4.dummy_clocks_1_2_2)) {
            return;
        }
        if (bfpt->dword1.support_fast_read_1_1_2 &&
            chry_norflash_set_read(flash, flash->address_bytes == 4U && bait->dword1.support_fast_read_1_1_2 ? NORFLASH_CMD_FAST_READ_1_1_2_4B : (uint8_t)bfpt->dword4.opcode_1_1_2,
                              CHRY_SPI_ADDRMODE_1LINES, CHRY_SPI_DATAMODE_2LINES,
                              bfpt->dword4.mode_clocks_1_1_2, bfpt->dword4.dummy_clocks_1_1_2)) {
            return;
        }
    }
}

static int chry_norflash_configure(chry_norflash_t *flash, uint8_t qer)
{
    const chry_norflash_sfdp_t *sfdp = &flash->sfdp;
    const norflash_sfdp_bfpt_t *bfpt = &sfdp->bfpt;
    bool enter_4byte_mode = false;
    int ret;

    if (flash->address_bytes == 4U && bfpt->dword1.address_bytes != NORFLASH_SFDP_ADDRESS_4BYTE_ONLY) {
        const norflash_sfdp_4byte_instruction_table_t *bait = &sfdp->instruction_4byte;
        uint8_t erase_support = (uint8_t)(bait->dword1.support_erase_type1 |
                                          (bait->dword1.support_erase_type2 << 1) |
                                          (bait->dword1.support_erase_type3 << 2) |
                                          (bait->dword1.support_erase_type4 << 3));
        uint8_t erase_opcodes[4] = {
            (uint8_t)bait->dword2.erase_type1_opcode, (uint8_t)bait->dword2.erase_type2_opcode,
            (uint8_t)bait->dword2.erase_type3_opcode, (uint8_t)bait->dword2.erase_type4_opcode
        };
        bool read_4byte = flash->read_opcode == NORFLASH_CMD_READ_1_1_1_4B ||
                          flash->read_opcode == NORFLASH_CMD_FAST_READ_1_1_1_4B ||
                          flash->read_opcode == NORFLASH_CMD_FAST_READ_1_1_2_4B ||
                          flash->read_opcode == NORFLASH_CMD_FAST_READ_1_2_2_4B ||
                          flash->read_opcode == NORFLASH_CMD_FAST_READ_1_1_4_4B ||
                          flash->read_opcode == NORFLASH_CMD_FAST_READ_1_4_4_4B;
        bool program_4byte = flash->program_opcode == NORFLASH_CMD_PAGE_PROGRAM_1_1_1_4B ||
                             flash->program_opcode == NORFLASH_CMD_PAGE_PROGRAM_1_1_4_4B ||
                             flash->program_opcode == NORFLASH_CMD_PAGE_PROGRAM_1_4_4_4B;
        enter_4byte_mode = !read_4byte || !program_4byte ||
                           (erase_support & (1U << flash->erase_type)) == 0U ||
                           (erase_support & (1U << flash->block_erase_type)) == 0U ||
                           flash->erase_opcode != erase_opcodes[flash->erase_type] ||
                           flash->block_erase_opcode != erase_opcodes[flash->block_erase_type];
        if (enter_4byte_mode && (sfdp->bfpt_header.dword1.length_dwords < 16U ||
                                (bfpt->dword16.enter_4byte_address_methods & 3U) == 0U)) {
            printf("[norflash] unsupported 4-byte address entry method\n");
            return -CHRY_SPI_ERR_INVAL;
        }
    }

    flash->busy_opcode = NORFLASH_CMD_READ_STATUS_REG1;
    if (sfdp->bfpt_header.dword1.length_dwords >= 14U) {
        uint32_t methods = bfpt->dword14.busy_polling_methods;
        if ((methods & 1U) == 0U) {
            if ((methods & 2U) == 0U) {
                printf("[norflash] unsupported busy-polling method\n");
                return -CHRY_SPI_ERR_INVAL;
            }
            flash->busy_opcode = NORFLASH_CMD_READ_FLAG_STATUS_REG;
        }
    }

    ret = chry_norflash_wait_ready(flash, CHRY_NORFLASH_READY_US);
    if (ret != 0) {
        return ret;
    }

    if (flash->read_lines == CHRY_SPI_DATAMODE_4LINES || flash->program_lines == CHRY_SPI_DATAMODE_4LINES) {
        ret = chry_norflash_quad_enable(flash, qer);
        if (ret != 0) {
            return ret;
        }
    }
    if (flash->read_lines != (1U << flash->host->iomode)) {
        printf("[norflash] requested read mode unavailable; using 1-%u-%u\n",
               (unsigned)flash->read_address_lines, (unsigned)flash->read_lines);
    }

    if (enter_4byte_mode) {
        if ((bfpt->dword16.enter_4byte_address_methods & 1U) == 0U) {
            ret = chry_norflash_write_enable(flash);
            if (ret != 0) {
                return ret;
            }
        }
        ret = chry_norflash_command(flash, NORFLASH_CMD_ENTER_4BYTE_ADDRESS_MODE,
                                   0U, CHRY_SPI_ADDRSIZE_NONE, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
        if (ret != 0) {
            return ret;
        }
    }

    return 0;
}

static int chry_norflash_parse_sfdp(chry_norflash_t *flash)
{
    uint8_t qer = 0xFFU;
    int ret;

    ret = chry_norflash_read_sfdp(flash);
    if (ret != 0) {
        return ret;
    }

    ret = chry_norflash_parse_geometry(flash);
    if (ret != 0) {
        return ret;
    }
    if (flash->sfdp.bfpt_header.dword1.length_dwords >= 15U) {
        qer = (uint8_t)flash->sfdp.bfpt.dword15.quad_enable_requirements;
    }

    chry_norflash_parse_erase(flash);
    chry_norflash_parse_program(flash, qer);
    chry_norflash_parse_read(flash, qer);

    return chry_norflash_configure(flash, qer);
}

static int chry_norflash_validate(chry_norflash_t *flash, uint32_t address, const void *buf, uint32_t len)
{
    if (flash == NULL || flash->host == NULL || (buf == NULL && len != 0U)) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (address > flash->size || len > flash->size - address) {
        return -CHRY_SPI_ERR_RANGE;
    }
    return 0;
}

int chry_norflash_init(chry_norflash_t *flash,
                       struct chry_spi_host *host,
                       uint16_t cs_pin,
                       uint32_t freq)
{
    int ret;

    if (flash == NULL || host == NULL || freq == 0U) {
        return -CHRY_SPI_ERR_INVAL;
    }

    memset(flash, 0, sizeof(*flash));
    flash->host = host;
    flash->cs_pin = cs_pin;
    flash->freq = freq < CHRY_NORFLASH_SFDP_HZ ? freq : CHRY_NORFLASH_SFDP_HZ;

    chry_spi_cs_init(host, cs_pin);
    ret = chry_spi_set_frequency(host, flash->freq);
    if (ret != 0) {
        return ret;
    }

    ret = chry_norflash_command(flash, NORFLASH_CMD_READ_JEDEC_ID, 0U, CHRY_SPI_ADDRSIZE_NONE,
                               0U, CHRY_SPI_DATAMODE_1LINES, NULL, flash->id, sizeof(flash->id));
    if (ret != 0) {
        printf("[norflash] read ID failed (%d)\n", ret);
        return ret;
    }

    if (flash->id[0] == 0U || flash->id[0] == 0xFFU || flash->id[0] == 0x7FU) {
        printf("[norflash] no supported device detected, ID %02X %02X %02X\n",
               (unsigned)flash->id[0], (unsigned)flash->id[1], (unsigned)flash->id[2]);
        return -CHRY_SPI_ERR_SUPPORT;
    }
    printf("[norflash] detected JEDEC ID %02X %02X %02X\n",
           (unsigned)flash->id[0], (unsigned)flash->id[1], (unsigned)flash->id[2]);

    ret = chry_norflash_parse_sfdp(flash);
    if (ret != 0) {
        printf("[norflash] SFDP probe failed (%d)\n", ret);
        return ret;
    }
    ret = chry_norflash_command(flash, NORFLASH_CMD_WRITE_DISABLE, 0U, CHRY_SPI_ADDRSIZE_NONE,
                               0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }

    if (freq != flash->freq) {
        ret = chry_spi_set_frequency(host, freq);
        if (ret != 0) {
            return ret;
        }
    }

    flash->freq = freq;

    printf("[norflash] flash size: %u.%03u MB\n",
           (unsigned int)(flash->size / (1024U * 1024U)),
           (unsigned int)((flash->size % (1024U * 1024U)) * 1000U / (1024U * 1024U)));
    printf("[norflash] page size: %u bytes\n", (unsigned int)flash->page_size);
    printf("[norflash] sector size: %u bytes\n", (unsigned int)flash->sector_size);
    printf("[norflash] block size: %u bytes\n", (unsigned int)flash->block_size);
    printf("[norflash] total sectors: %u\n", (unsigned int)flash->total_sectors);
    printf("[norflash] address size: %u bytes\n", (unsigned)flash->address_bytes);
    printf("[norflash] erase opcode: 0x%02X, size: %u bytes\n",
           (unsigned)flash->erase_opcode, (unsigned int)flash->sector_size);
    printf("[norflash] block erase opcode: 0x%02X, size: %u bytes\n",
           (unsigned)flash->block_erase_opcode, (unsigned int)flash->block_size);
    printf("[norflash] program opcode: 0x%02X, mode: 1-%u-%u\n",
           (unsigned)flash->program_opcode, (unsigned)flash->program_address_lines,
           (unsigned)flash->program_lines);
    printf("[norflash] read opcode: 0x%02X, mode: 1-%u-%u, dummy: %u bytes\n",
           (unsigned)flash->read_opcode, (unsigned)flash->read_address_lines,
           (unsigned)flash->read_lines, (unsigned)flash->read_dummy_bytes);
    return 0;
}

int chry_norflash_erase(chry_norflash_t *flash, uint32_t start_address, uint32_t len)
{
    const chry_norflash_erase_type_t *type;

    int ret = chry_norflash_validate(flash, start_address, NULL, 0U);
    if (ret != 0) {
        return ret;
    }

    if (len > flash->size - start_address) {
        return -CHRY_SPI_ERR_RANGE;
    }
    if (start_address % flash->sector_size != 0U || len % flash->sector_size != 0U) {
        return -CHRY_SPI_ERR_INVAL;
    }

    if (len == 0U) {
        return 0;
    }
    while (len != 0U) {
        type = &flash->erase_types[flash->erase_type];
        if (len >= flash->block_size && start_address % flash->block_size == 0U) {
            type = &flash->erase_types[flash->block_erase_type];
        }
        ret = chry_norflash_wait_ready(flash, type->max_us + CHRY_NORFLASH_MARGIN_US);
        if (ret != 0) {
            return ret;
        }
        ret = chry_norflash_write_enable(flash);
        if (ret != 0) {
            return ret;
        }
        ret = chry_norflash_command(flash, type->opcode, start_address,
                               flash->address_bytes, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
        if (ret != 0) {
            return ret;
        }
        ret = chry_norflash_wait_ready(flash, type->max_us + CHRY_NORFLASH_MARGIN_US);
        if (ret != 0) {
            return ret;
        }
        start_address += type->size;
        len -= type->size;
    }
    return 0;
}

int chry_norflash_read(chry_norflash_t *flash, uint32_t address, uint8_t *buf, uint32_t len)
{
    int ret = chry_norflash_validate(flash, address, buf, len);
    if (ret != 0 || len == 0U) {
        return ret;
    }
    ret = chry_norflash_wait_ready(flash, CHRY_NORFLASH_READY_US);
    if (ret != 0) {
        return ret;
    }
    return chry_norflash_transfer(flash, flash->read_opcode, address, flash->address_bytes,
                             flash->read_address_lines, flash->read_dummy_bytes,
                             flash->read_lines, NULL, buf, len);
}

int chry_norflash_write(chry_norflash_t *flash, uint32_t address, const uint8_t *buf, uint32_t len)
{
    uint32_t chunk;

    int ret = chry_norflash_validate(flash, address, buf, len);
    if (ret != 0 || len == 0U) {
        return ret;
    }

    ret = chry_norflash_wait_ready(flash, flash->program_max_us + CHRY_NORFLASH_MARGIN_US);
    if (ret != 0) {
        return ret;
    }

    while (len != 0U) {
        chunk = flash->page_size - address % flash->page_size;
        if (chunk > len) {
            chunk = len;
        }
        ret = chry_norflash_write_enable(flash);
        if (ret != 0) {
            return ret;
        }
        ret = chry_norflash_transfer(flash, flash->program_opcode, address, flash->address_bytes,
                                flash->program_address_lines, 0U, flash->program_lines, buf, NULL, chunk);
        if (ret != 0) {
            return ret;
        }
        ret = chry_norflash_wait_ready(flash, flash->program_max_us + CHRY_NORFLASH_MARGIN_US);
        if (ret != 0) {
            return ret;
        }
        address += chunk;
        buf += chunk;
        len -= chunk;
    }
    return 0;
}

int chry_norflash_read_status_register(chry_norflash_t *flash, uint8_t read_opcode, uint8_t *value)
{
    if (flash == NULL || flash->host == NULL ||
        value == NULL || (read_opcode != NORFLASH_CMD_READ_STATUS_REG1 && read_opcode != NORFLASH_CMD_READ_STATUS_REG2 && read_opcode != NORFLASH_CMD_READ_STATUS_REG2_ALT && read_opcode != NORFLASH_CMD_READ_STATUS_REG3 && read_opcode != NORFLASH_CMD_READ_FLAG_STATUS_REG)) {
        return -CHRY_SPI_ERR_INVAL;
    }
    /* Read remains available while the device is busy, including initialization. */
    return chry_norflash_command(flash, read_opcode, 0U, CHRY_SPI_ADDRSIZE_NONE,
                                0U, CHRY_SPI_DATAMODE_1LINES, NULL, value, sizeof(*value));
}

int chry_norflash_write_status_register(chry_norflash_t *flash,
                                        uint8_t write_opcode,
                                        const uint8_t *buf,
                                        uint32_t len)
{
    int ret;

    if (flash == NULL || flash->host == NULL || buf == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (write_opcode == NORFLASH_CMD_WRITE_STATUS_REG1) {
        if (len != 1U && len != 2U) {
            return -CHRY_SPI_ERR_INVAL;
        }
    } else if (write_opcode == NORFLASH_CMD_WRITE_STATUS_REG2 ||
               write_opcode == NORFLASH_CMD_WRITE_STATUS_REG2_ALT ||
               write_opcode == NORFLASH_CMD_WRITE_STATUS_REG3) {
        if (len != 1U) {
            return -CHRY_SPI_ERR_INVAL;
        }
    } else {
        return -CHRY_SPI_ERR_INVAL;
    }
    ret = chry_norflash_wait_ready(flash, CHRY_NORFLASH_READY_US);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_status_write_enable(flash, write_opcode);
    if (ret != 0) {
        return ret;
    }
    ret = chry_norflash_command(flash, write_opcode, 0U, CHRY_SPI_ADDRSIZE_NONE, 0U, CHRY_SPI_DATAMODE_1LINES,
                           buf, NULL, len);
    if (ret != 0) {
        return ret;
    }
    return chry_norflash_wait_ready(flash, CHRY_NORFLASH_READY_US);
}
