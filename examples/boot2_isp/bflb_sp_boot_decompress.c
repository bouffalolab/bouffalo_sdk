/**
  ******************************************************************************
  * @file    bflb_sp_boot_decompress.c
  * @version V1.2
  * @date
  * @brief   This file is the peripheral case c file
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; COPYRIGHT(c) 2018 Bouffalo Lab</center></h2>
  *
  * Redistribution and use in source and binary forms, with or without modification,
  * are permitted provided that the following conditions are met:
  *   1. Redistributions of source code must retain the above copyright notice,
  *      this list of conditions and the following disclaimer.
  *   2. Redistributions in binary form must reproduce the above copyright notice,
  *      this list of conditions and the following disclaimer in the documentation
  *      and/or other materials provided with the distribution.
  *   3. Neither the name of Bouffalo Lab nor the names of its contributors
  *      may be used to endorse or promote products derived from this software
  *      without specific prior written permission.
  *
  * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
  * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
  * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
  * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
  * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
  * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
  * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
  * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
  *
  ******************************************************************************
  */

#include "xz.h"
#include "bflb_sp_bootinfo.h"
#include "bflb_sp_common.h"
#include "bflb_sp_media_boot.h"
#include "xz_config.h"
#include "partition.h"
#include "bflb_flash.h"
#include "bflb_mtimer.h"

#define BFLB_BOOT2_XZ_WRITE_BUF_SIZE 4 * 1024
#define BFLB_BOOT2_XZ_READ_BUF_SIZE  4 * 1024
#define BFLB_BOOT2_XZ_MAX_DEST       (BFLB_SP_BOOT2_CPU_GROUP_MAX + 1)

/* Retain the requested firmware target and the default group targets across retries. */
static uint32_t xz_modified_dest[BFLB_BOOT2_XZ_MAX_DEST];

/****************************************************************************/ /**
 * @brief  Decompress XZ Firmware
 *
 * @param  srcAddress: Source address on flash
 * @param  src_max_size: Source partition size
 * @param  destAddress: Destination address on flash
 * @param  destMaxSize: Destination flash region size for erase
 * @param  pDestSize: Pointer for output destination firmware size
 * @param  modified_dest: Required for writes; may be NULL when dest_max_size is zero
 *
 * @return Decompress result status
 *
*******************************************************************************/
static int32_t bflb_sp_boot2_fw_decompress(uint32_t src_address, uint32_t src_max_size, uint32_t dest_address,
                                           uint32_t dest_max_size, uint32_t *p_dest_size, uint32_t *modified_dest)
{
    struct xz_buf b;
    struct xz_dec *s;
    enum xz_ret ret;

    int32_t parse_ret;
    int32_t status = BFLB_BOOT2_FAIL;
    uint32_t output_limit = dest_max_size > 0 ? dest_max_size : bflb_flash_get_size();
    boot2_image_config boot_img_cfg;
    FIH_DECLARE(fih_rc, FIH_FAILURE);
    g_boot2_parse_xz_image_status = 0;

    *p_dest_size = 0;
    if (dest_max_size > 0 && modified_dest == NULL) {
        return BFLB_BOOT2_FAIL;
    }

    xz_crc32_init();
    simple_malloc_init(g_malloc_buf, sizeof(g_malloc_buf));

    /*
    * Support up to 32k dictionary. The actually needed memory
    * is allocated once the headers have been parsed.
    */
    s = xz_dec_init(XZ_PREALLOC, 1 << 15);

    if (s == NULL) {
        return BFLB_BOOT2_MEM_ERROR;
    }

    b.in = vmalloc(BFLB_BOOT2_XZ_READ_BUF_SIZE);
    b.in_pos = 0;
    b.in_size = 0;
    b.out = vmalloc(BFLB_BOOT2_XZ_WRITE_BUF_SIZE);
    b.out_pos = 0;
    b.out_size = BFLB_BOOT2_XZ_WRITE_BUF_SIZE;

    if (b.in == NULL || b.out == NULL) {
        status = BFLB_BOOT2_MEM_ERROR;
        goto error;
    }
    if (dest_max_size > 0) {
        *modified_dest = dest_address;
        if (bflb_flash_erase(dest_address, dest_max_size) != SUCCESS) {
            status = BFLB_BOOT2_FLASH_ERASE_ERROR;
            goto error;
        }
    }

    while (1) {
        if (b.in_pos == b.in_size) {
            BOOT2_MSG_DBG("XZ Feeding\r\n");

            uint32_t read_len = src_max_size < BFLB_BOOT2_XZ_READ_BUF_SIZE ? src_max_size : BFLB_BOOT2_XZ_READ_BUF_SIZE;
            if (read_len == 0) {
                status = BFLB_BOOT2_FAIL;
                goto error;
            }
            FIH_CALL(bflb_sp_mediaboot_read, fih_rc, src_address, (uint8_t *)b.in, read_len);
            if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
                status = BFLB_BOOT2_FLASH_READ_ERROR;
                goto error;
            }

            b.in_size = read_len;
            b.in_pos = 0;
            src_address += read_len;
            src_max_size -= read_len;
        }

        ret = xz_dec_run(s, &b);

        if (b.out_pos == BFLB_BOOT2_XZ_WRITE_BUF_SIZE) {
            //if (fwrite(out, 1, b.out_pos, stdout) != b.out_pos) {
            //  msg = "Write error\n";
            //  goto error;
            //}'
            BOOT2_MSG_DBG("XZ outputing\r\n");

            boot2_wdt_feed();

            if (*p_dest_size > output_limit || BFLB_BOOT2_XZ_WRITE_BUF_SIZE > output_limit - *p_dest_size) {
                goto error;
            }
            if (dest_max_size > 0) {
                if (bflb_flash_write(dest_address, b.out, BFLB_BOOT2_XZ_WRITE_BUF_SIZE) != SUCCESS) {
                    status = BFLB_BOOT2_FLASH_WRITE_ERROR;
                    goto error;
                }
            }

            if (dest_max_size == 0) {
                parse_ret = bflb_sp_mediaboot_parse_one_group_xz(&boot_img_cfg, 0, 0, b.out, BFLB_BOOT2_XZ_WRITE_BUF_SIZE, 0);
                if(parse_ret){
                    BOOT2_MSG_DBG("parse err\r\n");
                    goto error;
                }
            }

            dest_address += BFLB_BOOT2_XZ_WRITE_BUF_SIZE;
            *p_dest_size += BFLB_BOOT2_XZ_WRITE_BUF_SIZE;
            b.out_pos = 0;
        }

        if (ret == XZ_OK) {
            continue;
        }

        if (ret != XZ_STREAM_END) {
            switch (ret) {
                case XZ_MEM_ERROR:
                    goto error;

                case XZ_MEMLIMIT_ERROR:
                    goto error;

                case XZ_FORMAT_ERROR:
                    BOOT2_MSG("Not a .xz file\r\n");
                    goto error;

                case XZ_OPTIONS_ERROR:
                    goto error;

                case XZ_DATA_ERROR:
                case XZ_BUF_ERROR:
                    BOOT2_MSG("File is corrupt\r\n");
                    goto error;

                default:
                    BOOT2_MSG("XZ Bug!\r\n");
                    goto error;
            }
        }
        if (b.out_pos == 0) {
            if (dest_max_size == 0) {
                parse_ret = bflb_sp_mediaboot_parse_one_group_xz(&boot_img_cfg, 0, 0, NULL, 0, 1);
                if(parse_ret){
                    BOOT2_MSG_DBG("parse err\r\n");
                    goto error;
                }
            }
        }
        //if (fwrite(out, 1, b.out_pos, stdout) != b.out_pos
        //  || fclose(stdout)) {
        //  msg = "Write error\n";
        //  goto error;
        //}
        if (b.out_pos > 0) {
            if (*p_dest_size > output_limit || b.out_pos > output_limit - *p_dest_size) {
                goto error;
            }
            if (dest_max_size > 0) {
                if (bflb_flash_write(dest_address, b.out, b.out_pos) != SUCCESS) {
                    status = BFLB_BOOT2_FLASH_WRITE_ERROR;
                    goto error;
                }
            }
            if (dest_max_size == 0) {
                parse_ret = bflb_sp_mediaboot_parse_one_group_xz(&boot_img_cfg, 0, 0, b.out, b.out_pos, 1);
                if (parse_ret) {
                    BOOT2_MSG_DBG("parse err\r\n");
                    goto error;
                }
            }

            dest_address += b.out_pos;
            *p_dest_size += b.out_pos;
        }

        xz_dec_end(s);
        return 0;
    }

error:
    xz_dec_end(s);
    return status;
}

/****************************************************************************/ /**
 * @brief  Update decompressed firmware to flash according to XZ firmware
 *
 * @param  activeID: Active partition table ID
 * @param  ptStuff: Pointer of partition table stuff
 * @param  ptEntry: Pointer of active entry
 *
 * @return XZ firmware update result status
 *
*******************************************************************************/
int32_t bflb_sp_boot2_update_fw(pt_table_id_type active_id, pt_table_stuff_config *pt_stuff, pt_table_entry_config *pt_entry)
{
    uint8_t active_index = pt_entry->active_index & 0x01;
    uint8_t target_index = !active_index;
    uint32_t flash_size = bflb_flash_get_size();
    uint32_t src_address = pt_entry->start_address[active_index];
    uint32_t src_max_size = pt_entry->max_len[active_index];
    uint32_t dest_address = pt_entry->start_address[target_index];
    uint32_t dest_max_size = pt_entry->max_len[target_index];
    uint32_t new_fw_len;
    uint32_t *modified_dest = NULL;
    int32_t ret;

    if (pt_entry->active_index > 3 || src_address < BFLB_PT_TABLE1_ADDRESS + 0x1000 ||
        dest_address < BFLB_PT_TABLE1_ADDRESS + 0x1000 || src_address >= flash_size || src_max_size == 0 ||
        src_max_size > flash_size - src_address || dest_address >= flash_size || dest_max_size == 0 ||
        dest_max_size > flash_size - dest_address || !bflb_sp_boot2_erase_range_aligned(dest_address, dest_max_size) ||
        (src_address < dest_address + dest_max_size && dest_address < src_address + src_max_size)) {
        return BFLB_BOOT2_FAIL;
    }

    for (uint32_t i = 0; i < BFLB_BOOT2_XZ_MAX_DEST; i++) {
        if (xz_modified_dest[i] == dest_address) {
            modified_dest = &xz_modified_dest[i];
            break;
        }
        if (xz_modified_dest[i] == 0) {
            modified_dest = &xz_modified_dest[i];
        }
    }
    if (modified_dest == NULL) {
        return BFLB_BOOT2_FAIL;
    }

    BOOT2_MSG_DBG("try to decomp,xz s addr %x,d addr %x\r\n", src_address, dest_address);

    /* Try to check Image integrity: try to decompress */
    for (uint32_t attempt = 0; attempt < BFLB_BOOT2_FW_MAX_ATTEMPTS; attempt++) {
        if (attempt != 0) {
            boot2_wdt_feed();
            bflb_mtimer_delay_ms(100);
        }
        ret = bflb_sp_boot2_fw_decompress(src_address, src_max_size, dest_address, 0, &new_fw_len, NULL);
        if (ret == BFLB_BOOT2_SUCCESS || ret == BFLB_BOOT2_FLASH_READ_ERROR || ret == BFLB_BOOT2_MEM_ERROR) {
            break;
        }
    }
    if (ret != BFLB_BOOT2_SUCCESS) {
        if (ret == BFLB_BOOT2_FLASH_READ_ERROR || ret == BFLB_BOOT2_MEM_ERROR) {
            return ret;
        }
        if (*modified_dest != 0) {
            return BFLB_BOOT2_FAIL;
        }
#ifdef BFLB_SP_BOOT2_ROLLBACK
        /* Decompress fail, try to rollback to old one */
        pt_entry->active_index = !(active_index & 0x01);
        pt_entry->age++;
        /* decompress fail must be use origin age flag */
        pt_entry->age = ((pt_entry->age & 0x00FFFFFF) | (g_no_active_fw_age & 0xff000000));
        ret = pt_table_update_entry((pt_table_id_type)(!active_id), pt_stuff, pt_entry);

        if (ret != PT_ERROR_SUCCESS) {
            return BFLB_BOOT2_FAIL;
        }
#endif
        return BFLB_BOOT2_SUCCESS;
    }

    BOOT2_MSG_DBG("get new fw len %d\r\n", new_fw_len);

    if (new_fw_len > pt_entry->max_len[!(active_index & 0x01)]) {
        BOOT2_MSG_DBG("Img is too large,%d->%d\r\n", new_fw_len, pt_entry->max_len[!(active_index & 0x01)]);
        if (*modified_dest != 0) {
            return BFLB_BOOT2_FAIL;
        }
#ifdef BFLB_SP_BOOT2_ROLLBACK
        /* Decompress fail, try to rollback to old one */
        pt_entry->active_index = !(active_index & 0x01);
        pt_entry->age++;
        /* decompress fail must be use origin age flag */
        pt_entry->age = ((pt_entry->age & 0x00FFFFFF) | (g_no_active_fw_age & 0xff000000));

        ret = pt_table_update_entry((pt_table_id_type)(!active_id), pt_stuff, pt_entry);

        if (ret != PT_ERROR_SUCCESS) {
            return BFLB_BOOT2_FAIL;
        }
#endif
        return BFLB_BOOT2_SUCCESS;
    }

    /* Do decompress */
    ret =
        bflb_sp_boot2_fw_decompress(src_address, src_max_size, dest_address, dest_max_size, &new_fw_len, modified_dest);
    if (BFLB_BOOT2_SUCCESS == ret) {
        pt_entry->active_index = !(active_index & 0x01);
        pt_entry->len = new_fw_len;
        /* use active age */
        pt_entry->age++;
        ret = pt_table_update_entry((pt_table_id_type)(!active_id), pt_stuff, pt_entry);

        if (ret != PT_ERROR_SUCCESS) {
            return BFLB_BOOT2_FAIL;
        }
    } else {
        BOOT2_MSG_DBG("XZ Decomp fail\r\n");
        return ret;
    }

    BOOT2_MSG_DBG("get new fw len %d\r\n", new_fw_len);
    return BFLB_BOOT2_SUCCESS;
}

/****************************************************************************/ /**
 * @brief  Check if buffer is XZ header
 *
 * @param  buffer: Buffer of firmware
 *
 * @return 1 for XZ firmware and 0 for not
 *
*******************************************************************************/
int bflb_sp_boot2_verify_xz_header(uint8_t *buffer)
{
    const uint8_t xz_header[6] = { 0xFD, '7', 'z', 'X', 'Z', 0x00 };

    //const uint8_t xz_header[6] = { 0x42, 0x46, 0x4e, 0x50, 0x01, 0x00 };
    if (buffer) {
        if (!memcmp(buffer, xz_header, 6)) {
            return 1;
        }
    }

    return 0;
}
