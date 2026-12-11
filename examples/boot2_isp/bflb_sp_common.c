/**
  ******************************************************************************
  * @file    bflb_sp_common.c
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

#include "stdio.h"
#include "stdint.h"
#include "string.h"
#include "bflb_sp_port.h"
#include "bflb_sp_bootinfo.h"
#include "bflb_sp_common.h"
#include "bflb_sp_media_boot.h"
#include "bflb_flash.h"
#include "bflb_eflash_loader.h"
#include "bflb_sec_trng.h"
#include "bflb_uart.h"
#include "bflb_sflash.h"
#if defined(CHIP_BL616CL)
#include "bl616cl_glb.h"
#elif defined(CHIP_BL602P)
#include "bl602p_glb.h"
#endif

ATTR_NOCACHE_NOINIT_RAM_SECTION uint8_t g_malloc_buf[BFLB_BOOT2_XZ_MALLOC_BUF_SIZE];

int bflb_sp_boot2_erase_range_aligned(uint32_t address, uint32_t length)
{
    uint8_t *cfg_data;
    uint32_t cfg_len;
    uint32_t sector_size;

    bflb_flash_get_cfg(&cfg_data, &cfg_len);
    if (cfg_data == NULL || cfg_len < sizeof(spi_flash_cfg_type)) {
        return 0;
    }
    sector_size = ((const spi_flash_cfg_type *)cfg_data)->sector_size * 1024u;
    return sector_size != 0 && address % sector_size == 0 && length != 0 && length % sector_size == 0;
}

#if defined(CHIP_BL616CL) || defined(CHIP_BL602P)
#define BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR    (0xE000U)
#define BFLB_BOOT2_FLASH_WRITE_PROTECT_MAX_SIZE      (0x1000000U)
#define BFLB_BOOT2_FLASH_WRITE_PROTECT_ADDR_UNIT     (0x100U)
/* Keep 32/64 KB erase blocks that overlap boot2 outside the whitelist. */
#define BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR      (0x10000U)

static int ATTR_TCM_SECTION bflb_sp_boot2_enable_flash_write_protect(void)
{
    uint8_t *flash_cfg_data;
    const spi_flash_cfg_type *flash_cfg;
    uint32_t flash_cfg_len;
    uint32_t flash_size;
    uint32_t flash_end;
    uint8_t io_mode;
    uint8_t program_cmd;

    bflb_flash_get_cfg(&flash_cfg_data, &flash_cfg_len);
    flash_cfg = (const spi_flash_cfg_type *)flash_cfg_data;

    /* Match the command selection in bflb_sflash_program(). */
    io_mode = flash_cfg->io_mode & 0x0f;
    if (io_mode == SF_CTRL_NIO_MODE || io_mode == SF_CTRL_DO_MODE || io_mode == SF_CTRL_DIO_MODE) {
        program_cmd = flash_cfg->page_program_cmd;
    } else if (io_mode == SF_CTRL_QO_MODE || io_mode == SF_CTRL_QIO_MODE) {
        program_cmd = flash_cfg->qpage_program_cmd;
    } else {
        return -1;
    }

    if (flash_cfg->sector_erase_cmd == 0 || flash_cfg->sector_erase_cmd == BFLB_SPIFLASH_CMD_INVALID ||
        flash_cfg->blk32_erase_cmd == 0 || flash_cfg->blk32_erase_cmd == BFLB_SPIFLASH_CMD_INVALID ||
        flash_cfg->blk64_erase_cmd == 0 || flash_cfg->blk64_erase_cmd == BFLB_SPIFLASH_CMD_INVALID ||
        program_cmd == 0 || program_cmd == BFLB_SPIFLASH_CMD_INVALID) {
        return -1;
    }

    flash_size = bflb_flash_get_size();
    if (flash_size <= BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR) {
        return -1;
    }
    /* Cap the range at 16 MB; the END field is an exclusive boundary. */
    flash_end = flash_size > BFLB_BOOT2_FLASH_WRITE_PROTECT_MAX_SIZE
                    ? BFLB_BOOT2_FLASH_WRITE_PROTECT_MAX_SIZE
                    : flash_size;
    /* 0x10000 does not fit in the 16-bit END field; leave the last unit protected. */
    if (flash_end == BFLB_BOOT2_FLASH_WRITE_PROTECT_MAX_SIZE) {
        flash_end -= BFLB_BOOT2_FLASH_WRITE_PROTECT_ADDR_UNIT;
    }

    /* Protect the first 56 KB (boot2); allow updates to both partition tables. */
    GLB_SF_Write_Protect_Set(0, flash_cfg->sector_erase_cmd, BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR,
                             flash_end - BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR);
    GLB_SF_Write_Protect_Set(1, flash_cfg->blk32_erase_cmd, BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR,
                             flash_end - BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR);
    GLB_SF_Write_Protect_Set(2, flash_cfg->blk64_erase_cmd, BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR,
                             flash_end - BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR);
    GLB_SF_Write_Protect_Set(3, program_cmd, BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR,
                             flash_end - BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR);

    GLB_SF_Write_Protect_Enable();
    BOOT2_MSG_DBG("SF write protect: erase=%x/%x/%x, program=%x, iomode=%x\r\n",
                  flash_cfg->sector_erase_cmd, flash_cfg->blk32_erase_cmd,
                  flash_cfg->blk64_erase_cmd, program_cmd, io_mode);
    BOOT2_MSG_DBG("SF write protect: sector/program [%x, %x), block [%x, %x)\r\n",
                  BFLB_BOOT2_FLASH_WRITE_PROTECT_START_ADDR, flash_end,
                  BFLB_BOOT2_FLASH_BLOCK_ERASE_START_ADDR, flash_end);
    return 0;
}
#endif

/****************************************************************************/ /**
 * @brief  Dump data
 *
 * @param  datain: Data pointer to dump
 * @param  len: Data length to dump
 *
 * @return None
 *
*******************************************************************************/
void bflb_sp_dump_data(void *datain, int len)
{
    int i = 0;
    uint8_t *data = (uint8_t *)datain;
    data = data;

    for (i = 0; i < len; i++) {
        if (i % 16 == 0 && i != 0) {
            BOOT2_MSG("\r\n");
        }

        BOOT2_MSG("%x ", data[i]);
    }

    BOOT2_MSG("\r\n");
}

/****************************************************************************/ /**
 * @brief  Media boot pre-jump
 *
 * @param  None
 *
 * @return BL_Err_Type
 *
*******************************************************************************/
int32_t bflb_sp_mediaboot_pre_jump(void)
{
    extern void system_mtimer_clock_reinit(void);

#if defined(CHIP_BL616CL) || defined(CHIP_BL602P)
    if (bflb_sp_boot2_enable_flash_write_protect() != 0) {
        BOOT2_MSG_ERR("SF write protect setup failed\r\n");
        return BFLB_BOOT2_FAIL;
    }
#endif

    /* reinit mtimer clock */
    //system_mtimer_clock_reinit();
    bflb_uart_deinit(uartx);
    /* deinit uart */
    hal_boot2_debug_uart_gpio_deinit();

    /* Sec eng deinit*/
    hal_boot2_reset_sec_eng();

    /* Platform deinit */
    //bflb_platform_deinit();

    /* Jump to entry */
    __disable_irq();
    boot2_wdt_feed();
    boot2_wdt_disable();
    bflb_sp_boot2_jump_entry();
    boot2_wdt_init();
    return BFLB_BOOT2_SUCCESS;
}

/****************************************************************************/ /**
 * @brief  Boot2 exit with error and will stay forever
 *
 * @param  None
 *
 * @return None
 *
*******************************************************************************/
void bflb_sp_boot2_exit(void)
{
    hal_boot2_sboot_finish();

    /* Release other CPUs*/
    bflb_sp_boot2_releae_other_cpu();

    /* Stay here */
    while (1) {
        /* Use soft delay only */
        arch_delay_ms(100);
    }
}

/****************************************************************************/ /**
 * @brief  customer board init post
 *
 * @param  None
 *
 * @return None
 *
*******************************************************************************/
__WEAK void ATTR_TCM_SECTION bflb_sp_boot2_customer_init_on_pt_found_post(void)
{

}

/****************************************************************************/ /**
 * @brief  Boot2 jump to entry_point
 *
 * @param  None
 *
 * @return None
 *
*******************************************************************************/
void ATTR_TCM_SECTION bflb_sp_boot2_jump_entry(void)
{
    pentry_t pentry;
    int32_t ret;

    hal_boot2_clean_cache();
    hal_boot2_sboot_finish();

    /*Note:enable cache with flash offset, after this, should be no flash directl read,
      If need read, should take flash offset into consideration */
    if (0 != g_efuse_cfg.encrypted[0]) {
        /*for encrypted img, use none-continuos read*/
        ret = hal_boot2_set_cache(0, &g_boot_img_cfg[0]);
    } else {
        /*for unencrypted img, use continuos read*/
        ret = hal_boot2_set_cache(1, &g_boot_img_cfg[0]);
    }

    if (ret != BFLB_BOOT2_SUCCESS) {
        return;
    }

#if BFLB_SP_BOOT2_SUPPORT_SIGN_ENCRYPT
    uint32_t encrypt_region = 0;
    /* Set decryption before read MSP and PC*/
    if (0 != g_efuse_cfg.encrypted[0]) {
#if defined(BL616) || defined(BL618DG) || (defined(BL616CL) || defined(BL602P))
        if (g_efuse_cfg.app_encrypt_type > HAL_APP_ENCRYPT_SAME_AS_BOOT2){
            encrypt_region++;
        }
#endif
        bflb_sp_boot2_set_encrypt(encrypt_region, &g_boot_img_cfg[0]);
        if (BFLB_SP_BOOT2_CPU_GROUP_MAX > 1) {
            encrypt_region++;
            bflb_sp_boot2_set_encrypt(encrypt_region, &g_boot_img_cfg[1]);
        }

#if BFLB_SP_BOOT2_CPU_MAX > 1
        if (hal_boot2_get_feature_flag() == HAL_BOOT2_CP_FLAG) {
            /*co-processor*/
            g_boot_img_cfg[0].cpu_cfg[1].msp_val = g_boot_img_cfg[0].cpu_cfg[0].msp_val;
            g_boot_img_cfg[0].cpu_cfg[1].boot_entry = g_boot_img_cfg[0].cpu_cfg[0].boot_entry;
            g_boot_img_cfg[0].cpu_cfg[1].cache_enable = g_boot_img_cfg[0].cpu_cfg[0].cache_enable;
            g_boot_img_cfg[0].img_valid = 1;
            g_boot_img_cfg[0].cpu_cfg[1].cache_way_dis = 0xf;
        }
#endif
    }
#endif

    for (uint32_t i = 0; i < 3; i++) {
        volatile uint32_t *p = (volatile uint32_t *)(HAL_BOOT2_FLASH_XIP_BASE + BFLB_SP_APP_VERSION_LINK_OFFSET);
        g_anti_rollback_flag[i] = p[i];
    }
    /* check app version */
    if (g_anti_ef_en == 1) {
        if ((g_anti_rollback_flag[0] != BFLB_SP_APP_BFLB_FLAG_PRE) ||
            (g_anti_rollback_flag[1] != BFLB_SP_APP_VERF_FLAG_PRE)) {
            bflb_sp_set_anti_rollback_flag((1 << 24) | (g_anti_rollback_flag[2] & 0xff));
            GLB_SW_POR_Reset();
        }
        if (((g_anti_rollback_flag[2] & 0xff) < g_anti_ef_app_ver) ||
            ((g_anti_rollback_flag[2] & 0xff) > BFLB_SP_APP_VERSION_MAX)) {
            bflb_sp_set_anti_rollback_flag(g_anti_rollback_flag[2] & 0xff);

            GLB_SW_POR_Reset();
        }
    }

    bflb_sp_boot2_customer_init_on_pt_found_post();
    bflb_sp_boot2_releae_other_cpu();

    /* Deal CPU0's entry point */
    for (uint32_t group = 0; group < BFLB_SP_BOOT2_CPU_GROUP_MAX; group++) {
        if (g_boot_img_cfg[group].img_valid && g_boot_img_cfg[group].cpu_cfg[0].config_enable) {
            if (g_boot_img_cfg[group].cpu_cfg[0].halt_cpu == 0) {
                pentry = (pentry_t)g_boot_img_cfg[group].cpu_cfg[0].boot_entry;
                if (pentry) {
                    boot2_recovery_clear();
                    pentry();
                }
            }
        }
    }

    /* If cann't jump stay here */
    while (1) {
        /*use soft delay only */
        arch_delay_ms(100);
    }
}

#if BFLB_SP_FAULT_INJECTION_ENABLE

static int fih_int_validate(fih_ret value)
{
    if (value.val != (value.msk ^ _FIH_MASK_VALUE)) {
        FIH_PANIC;
    }

    return 1;
}

static fih_ret fih_int_encode(int32_t value)
{
    fih_ret ret = FIH_INT_INIT(0);

    ret.val = value;
    ret.msk = value ^ _FIH_MASK_VALUE;

    return ret;
}

int32_t fih_int_decode(fih_ret value)
{
    (void)fih_int_validate(value);
    return value.val;
}

static int fih_int_equal(fih_ret left, fih_ret right)
{
    (void)fih_int_decode(left);
    (void)fih_int_decode(right);

    return ((left.val == right.val) && !(left.val != right.val) &&
            (left.msk == right.msk) && !(left.msk != right.msk));
}

static int fih_int_not_equal(fih_ret left, fih_ret right)
{
    return !fih_int_equal(left, right);
}

fih_ret fih_ret_validate(fih_ret value)
{
    (void)fih_int_validate(value);
    return value;
}

fih_ret fih_ret_encode_status(int32_t ret)
{
    if ((ret == 0) && !(ret != 0)) {
        return FIH_SUCCESS;
    }

    return fih_int_encode(ret);
}

/****************************************************************************/ /**
 * @brief  Get a randomized delay seed from the platform TRNG
 *
 * @return Random 32-bit value, or FIH_NEGATIVE_VALUE when TRNG read fails
 *
 *******************************************************************************/
static uint32_t fih_delay_random(void)
{
    uint32_t delay = FIH_NEGATIVE_VALUE;

    if (bflb_trng_readlen((uint8_t *)&delay, sizeof(delay)) != 0) {
        return FIH_NEGATIVE_VALUE;
    }

    if (delay == FIH_NEGATIVE_VALUE) {
        delay ^= _FIH_MASK_VALUE;
    }

    return delay;
}

/****************************************************************************/ /**
 * @brief  Insert a randomized delay for FIH state checks
 *
 * @param  None
 *
 * @return 1 when the delay loop finishes successfully
 *
 *******************************************************************************/
static int fih_delay(void)
{
    uint32_t i = 0;
    volatile uint32_t delay = FIH_NEGATIVE_VALUE;
    volatile uint32_t counter = 0;

    delay = fih_delay_random();

    if (delay == FIH_NEGATIVE_VALUE) {
        FIH_PANIC;
    }

    delay &= 0xFF;

    for (i = 0; i < delay; i++) {
        counter++;
    }

    if (counter != delay) {
        FIH_PANIC;
    }

    return 1;
}

void fih_call_prepare_ret(fih_ret *slot)
{
    fih_set_encoded(slot, FIH_FAILURE);
    (void)fih_delay();
}

void fih_set_encoded(fih_ret *slot, fih_ret value)
{
    *slot = value;

    if (fih_delay() && fih_int_not_equal(*slot, value)) {
        FIH_PANIC;
    }
}

int fih_eq_encoded(fih_ret left, fih_ret right)
{
    return (fih_int_equal(left, right) &&
            fih_delay() &&
            !fih_int_not_equal(right, left));
}

int fih_not_eq_encoded(fih_ret left, fih_ret right)
{
    return (fih_int_not_equal(left, right) ||
            !fih_delay() ||
            !fih_int_equal(right, left));
}

#else

int32_t fih_int_decode(fih_ret value)
{
    return value;
}

fih_ret fih_ret_encode_status(int32_t ret)
{
    return ret;
}

#endif

/****************************************************************************/ /**
 * @brief  Stop boot flow when FIH state becomes inconsistent
 *
 *******************************************************************************/
void fih_panic_loop(void)
{
    while (1) {
    }
}
