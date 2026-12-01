#include "bl618dg_clock.h"
#include "bl618dg_pds.h"
#include "bl618dg_hbn.h"
#include "bl618dg_psram.h"
#include "tzc_sec_reg.h"
#if defined(CPU_MODEL_A0)
#include "rv_hart.h"
#include "rv_pmp.h"
#else
#include <nmsis_core.h>
#endif

#include "sysinit.h"
#include "picolibc_port.h"

/* sf_ctrl_2 */
#define SF_CTRL_2_OFFSET       (0x70)
#define SF_CTRL_SF_IF_BK2_MODE (1 << 29U)
#define SF_CTRL_SF_IF_BK2_EN   (1 << 30U)

#ifndef CPU_NP /* for AP */
static void Tzc_Sec_PSRAMB_Access_Set_Not_Lock(uint8_t region, uint32_t startAddr, uint32_t endAddr, uint8_t group)
{
    uint32_t tmpVal = 0;

    tmpVal = BL_RD_REG(TZC_SEC_BASE, TZC_SEC_TZC_PSRAMB_TZSRG_CTRL);
    tmpVal &= (~(3 << (region * 2)));
    tmpVal |= (group << (region * 2));
    BL_WR_REG(TZC_SEC_BASE, TZC_SEC_TZC_PSRAMB_TZSRG_CTRL, tmpVal);

    tmpVal = ((((endAddr >> 10) & 0xffff) - 1) & 0xffff) | (((startAddr >> 10) & 0xffff) << 16);
    BL_WR_WORD(TZC_SEC_BASE + TZC_SEC_TZC_PSRAMB_TZSRG_R0_OFFSET + region * 4, tmpVal);

    /* set enable but not lock */
    tmpVal = BL_RD_REG(TZC_SEC_BASE, TZC_SEC_TZC_PSRAMB_TZSRG_CTRL);
    tmpVal |= 1 << (region + 16);
    //tmpVal |= 1<<(region+24);
    BL_WR_REG(TZC_SEC_BASE, TZC_SEC_TZC_PSRAMB_TZSRG_CTRL, tmpVal);
}
#endif

#if 0
static void Tzc_Sec_ROM_Access_Set_Not_Lock(uint8_t region, uint32_t startAddr, uint32_t length, uint8_t group)
{
    uint32_t tmpVal = 0;
    uint32_t alignEnd = (startAddr + length + 1023) & ~0x3FF;

    /* check the parameter */
    group = group & 0xf;

    tmpVal = BL_RD_REG(TZC_SEC_BASE, TZC_SEC_TZC_ROM_TZSRG_CTRL);
    tmpVal &= (~(0xf << (region * 4)));
    tmpVal |= (group << (region * 4));
    BL_WR_REG(TZC_SEC_BASE, TZC_SEC_TZC_ROM_TZSRG_CTRL, tmpVal);

    tmpVal = (((alignEnd >> 10) & 0xffff) - 1) | (((startAddr >> 10) & 0xffff) << 16);
    BL_WR_WORD(TZC_SEC_BASE + TZC_SEC_TZC_ROM_TZSRG_R0_OFFSET + region * 4, tmpVal);

    /* set enable and lock */
    tmpVal = BL_RD_REG(TZC_SEC_BASE, TZC_SEC_TZC_ROM_TZSRG_CTRL);
    tmpVal |= 1 << (region + 16);
    // tmpVal |= 1 << (region + 24);
    BL_WR_REG(TZC_SEC_BASE, TZC_SEC_TZC_ROM_TZSRG_CTRL, tmpVal);
}
#endif

#if (!defined(CONFIG_PMP_NO_INIT) && !defined(CONFIG_BOOT2))

const pmp_config pmp_entry_tab[] = {
    /* 0x00010000 ~ 0x00020000, size:64K, lp_sys.ram, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x00010000,
        .order = 16, /* 2^16 = 64K */
    },
    /* 0x00080000 ~ 0x00100000, size:512K, lp_sys.peripherals, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x00080000,
        .order = 19, /* 2^19 = 512K */
    },

    /* 0x18000000 ~ 0x18400000, size:4M, CPU IREG, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x18000000,
        .order = 22, /* 2^22 = 4M */
    },

    /* 0x20000000 ~ 0x30000000, size:256M, peripherals/wireless/ram, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x20000000,
        .order = 28, /* 2^28 = 256M */
    },
    /* 0x30000000 ~ 0x34000000, size:64M, flash, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x30000000,
        .order = 26, /* 2^26 = 64M */
    },
#ifdef CONFIG_PSRAM
    /* 0x38000000 ~ 0x3A000000, size:32M, psram, device */
    {
        .protection = PMP_L | PMP_R | PMP_W,
        .base_addr = 0x38000000,
        .order = 25, /* 2^25 = 32M */
    },
#endif

    /* 0x40010000 ~ 0x40020000, size:64K, lp_sys.ram, non-cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0x40010000,
        .order = 16, /* 2^16 = 64K */
    },
    /* 0x60000000 ~ 0x62000000, size:32M, rom/ocram/wram, non-cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0x60000000,
        .order = 25, /* 2^25 = 32M */
    },
    /* 0x70000000 ~ 0x74000000, size:64M, flash, non-cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0x70000000,
        .order = 26, /* 2^26 = 64M */
    },
#ifdef CONFIG_PSRAM
    /* 0x78000000 ~ 0x7A000000, size:32M, psram, non-cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0x78000000,
        .order = 25, /* 2^25 = 32M */
    },
#endif

    /* 0x80010000 ~ 0x80020000, size:64K, lp_sys.ram, cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0x80010000,
        .order = 16, /* 2^16 = 64K */
    },
    /* 0xA0000000 ~ 0xA2000000, size:32M, rom/ocram/wram, cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0xA0000000,
        .order = 25, /* 2^25 = 32M */
    },
    /* 0xB0000000 ~ 0xB4000000, size:64M, flash, cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0xB0000000,
        .order = 26, /* 2^26 = 64M */
    },
#ifdef CONFIG_PSRAM
    /* 0xB8000000 ~ 0xBA000000, size:32M, psram, cacheable */
    {
        .protection = PMP_L | PMP_R | PMP_W | PMP_X,
        .base_addr = 0xB8000000,
        .order = 25, /* 2^25 = 32M */
    },
#endif

    /* 0xF000000 ~ 0xF0001000, size:4K Byte, CPU ID, cacheable */
    {
        .protection = PMP_L | PMP_R,
        .base_addr = 0xF0000000,
        .order = 12, /* 2^12 = 4K */
    },

    /* base:0x00000000, size:4G, All remaining address Spaces */
    {
        .protection = PMP_L,
        .base_addr = 0x00000000,
        .order = 32, /* 2^32 = 4G */
    },
};

static void pmp_init(void)
{
    uint8_t pmp_entry_num = sizeof(pmp_entry_tab) / sizeof(pmp_entry_tab[0]);

    for (int i = __PMP_ENTRY_NUM - pmp_entry_num; i < __PMP_ENTRY_NUM; i++) {
        __set_PMPENTRYx(i, &pmp_entry_tab[i - (__PMP_ENTRY_NUM - pmp_entry_num)]);
    }
}
#endif /* (!defined(CONFIG_PMP_NO_INIT) && !defined(CONFIG_BOOT2)) */

#ifndef CPU_NP /* for AP */
static void flash_bank2_access_init(void)
{
    uint32_t reg_base = 0;
    uint32_t regval = 0;
    reg_base = BFLB_SF_CTRL_BASE;
    regval = getreg32(reg_base + SF_CTRL_2_OFFSET);
    regval |= SF_CTRL_SF_IF_BK2_EN;
    regval |= SF_CTRL_SF_IF_BK2_MODE;
    putreg32(regval, reg_base + SF_CTRL_2_OFFSET);
}
#endif

static void __cpu_pre_init(void)
{
    uint32_t i = 0;

#if (!defined(CONFIG_PMP_NO_INIT) && !defined(CONFIG_BOOT2))
    pmp_init();
#endif

    /* get interrupt level from info */
    __ECLIC_SetCfgNlbits(__ECLIC_GetInfoCtlbits());

    /* Every interrupt should be clear by software*/
    for (i = 0; i < IRQn_LAST; i++) {
        __ECLIC_DisableIRQ(i);
        __ECLIC_ClearPendingIRQ(i);
#ifdef CONFIG_IRQ_USE_VECTOR
        __ECLIC_SetShvIRQ(i, 1); /* use vector interrupt */
#else
        __ECLIC_SetShvIRQ(i, 0); /* use no vector interrupt */
#endif
    }

    /* tspend interrupt will be clear auto*/
    /* tspend use positive interrupt */
#ifdef CONFIG_IRQ_USE_VECTOR
    __ECLIC_SetShvIRQ(MSOFT_IRQn, 1);
    __ECLIC_SetTrigIRQ(MSOFT_IRQn, 1);
    //__ECLIC_SetShvIRQ(SDU_SOFT_RST_IRQn, 1);
    //__ECLIC_SetTrigIRQ(SDU_SOFT_RST_IRQn, 1);
#else
    __ECLIC_SetShvIRQ(MSOFT_IRQn, 0);
    __ECLIC_SetTrigIRQ(MSOFT_IRQn, 1);
    //__ECLIC_SetShvIRQ(SDU_SOFT_RST_IRQn, 0);
    //__ECLIC_SetTrigIRQ(SDU_SOFT_RST_IRQn, 1);
#endif
    EnableICache();
    EnableDCache();
}

static void __cpu_post_init(void)
{
    /* Bootrom not use dcache,so ignore this flush*/
#ifndef BOOTROM
    MFlushDCache();
    MInvalICache();
#endif

#ifndef CONFIG_FREERTOS
    /* global IRQ enable */
    __enable_irq();
#endif
}

#ifndef CPU_NP /* for AP */
void SystemInit(void)
{
#ifdef CONFIG_USB_DISABLED
    PDS_Turn_Off_USB();
#endif

    /* CPU Prefetching barrier */
    if (BL618DG_PSRAM_INIT_DONE == 0) {
        Tzc_Sec_PSRAMB_Access_Set_Not_Lock(0, 0x0, 64 * 1024 * 1024, 0);
    }
    //Tzc_Sec_ROM_Access_Set_Not_Lock(1, 0x90020000, ((256 * 1024 * 1024) - (128 * 1024)), 0);
    flash_bank2_access_init();

    __cpu_pre_init();

    BL_WR_REG(GLB_BASE, GLB_UART_CFG1, 0xffffffff);
    BL_WR_REG(GLB_BASE, GLB_UART_CFG2, 0x0000ffff);
    /* make all slave unprotected */
    *(volatile uint32_t *)0x2000033C = 0x0;

    /* halt mini cpu as default */
    *(volatile uint32_t *)0x20000548 |= (1 << 3);

    /* clear AP/NP-to-MINI interrupt forwarding status and mask forwarding sources/routes */
    *(volatile uint32_t *)0x20000058 = 0xFFFFFFFF;
    *(volatile uint32_t *)0x2000005C = 0xFFFFFFFF;
    *(volatile uint32_t *)0x20000060 = 0xFFFFFFFF;
    *(volatile uint32_t *)0x20000064 = 0xFFFFFFFF;
    *(volatile uint32_t *)0x20000068 = 0xFFFFFFFF;
    *(volatile uint32_t *)0x2000006C = 0xFFFFFFFF;

    /* disable boot debug pull on GPIO1 after boot is complete */
    uint32_t reg_val = *(volatile uint32_t *)0x2008F014;
    reg_val &= ~(1 << 16);
    *(volatile uint32_t *)0x2008F014 = reg_val;

}

void System_Post_Init(void)
{
    *(volatile uint32_t *)(uintptr_t)0x20000544u |= (1u << 8);
    *(volatile uint32_t *)(uintptr_t)0x20000580u &= ~(1u << 4);

    __cpu_post_init();

    {
        uint32_t reg_val;

        HBN_Trim_RC32K();
        PDS_Trim_RC32M();

        reg_val = *(volatile uint32_t *)0x2008F83C;
        reg_val &= ~0x1F0U;
        reg_val |= 0x170U;
        *(volatile uint32_t *)0x2008F83C = reg_val;

        reg_val = *(volatile uint32_t *)0x2008F82C;
        reg_val &= ~0xF000U;
        reg_val |= 0xC000U;
        *(volatile uint32_t *)0x2008F82C = reg_val;
    }

#ifndef BFLB_BOOT2
    /* Boot2 does not reserve the boot TLS block in its linker script. */
    bflb_picolibc_init_boot_tls();
#endif

    sysinit_run_pre_schedule();
}

void SystemInit_NP(void)
{
    __cpu_pre_init();
    __cpu_post_init();

#ifndef BFLB_BOOT2
    /* The shared AP image boots the NP hart without System_Post_Init(). */
    bflb_picolibc_init_boot_tls();
#endif
}
#else /* for NP */
void SystemInit(void)
{
    __cpu_pre_init();
}

void System_Post_Init(void)
{
    __cpu_post_init();

#ifndef BFLB_BOOT2
    bflb_picolibc_init_boot_tls();
#endif

    sysinit_run_pre_schedule();
}
#endif
