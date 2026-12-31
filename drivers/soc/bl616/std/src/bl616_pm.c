#include "bl616_pm.h"
#include "bflb_flash.h"
#include "bl616_clock.h"
#include "bflb_rtc.h"
#include "bl616_glb.h"
#include "bl616_hbn.h"
#include "bl616_pds.h"
#include "ef_data_reg.h"
#include <stdio.h>
#include "sysinit.h"

/* SDK boolean options are defined when enabled and undefined when disabled. */
#if defined(CONFIG_PSRAM_RETENTION) && !defined(CONFIG_PSRAM)
#error "CONFIG_PSRAM_RETENTION requires CONFIG_PSRAM; enable PSRAM or disable retention."
#endif

#ifndef PM_PDS_GPIO_KEEP_EN
#define PM_PDS_GPIO_KEEP_EN 0
#endif

#ifndef PM_HBN_GPIO_KEEP_EN
#define PM_HBN_GPIO_KEEP_EN 0
#endif

#ifndef PM_PDS_FLASH_POWER_OFF
#define PM_PDS_FLASH_POWER_OFF 1
#endif

#ifndef PM_PDS_PLL_POWER_OFF
#define PM_PDS_PLL_POWER_OFF 1
#endif

#ifndef PM_PDS_RF_POWER_OFF
#define PM_PDS_RF_POWER_OFF 1
#endif

#ifndef PM_PDS_LDO_LEVEL_DEFAULT
#define PM_PDS_LDO_LEVEL_DEFAULT HBN_LDO_LEVEL_1P10V
#endif

#ifndef PM_HBN_FLASH_POWER_OFF
#define PM_HBN_FLASH_POWER_OFF 1
#endif

#ifndef PM_HBN_LDO_LEVEL_DEFAULT
#define PM_HBN_LDO_LEVEL_DEFAULT HBN_LDO_LEVEL_1P10V
#endif

#ifndef PM_PDS_LDO18IO_POWER_DOWN
#define PM_PDS_LDO18IO_POWER_DOWN  0
#endif

/* Cache Way Disable, will get from l1c register */
uint8_t cacheWayDisable = 0;

/* PSRAM IO Configuration, will get from glb register */
uint32_t psramIoCfg = 0;

/* Flash offset value, will get from sf_ctrl register */
uint32_t flash_offset = 0;

spi_flash_cfg_type *flash_cfg;

static PDS_DEFAULT_LV_CFG_Type ATTR_TCM_CONST_SECTION pdsCfgLevel1 = {
    .pdsCtl = {
        .pdsStart = 1,
        .sleepForever = 0,
        .xtalForceOff = 0,
        .saveWiFiState = 0,
        .ldo11Off = 1,
        .bgSysOff = 1,
        .ctrlGpioIePuPd = 0,
        .dcdc18Off = 1,
        .clkOff = 1,
        .memStby = 1,
        .glbRstProtect = 0,
        .isolation = 1,
        .waitXtalRdy = 0,
        .pdsPwrOff = 1,
        .xtalOff = 1,
        .socEnbForceOn = 0,
        .pdsRstSocEn = 0,
        .pdsRC32mOn = 0,
        .pdsDcdc11VselEn = 0,
        .usbpllOff = 1,
        .aupllOff = 1,
        .wifipllOff = 1,
        .pdsDcdc11Vsel = 0x8,
        .pdsCtlRfSel = 3,
        .pdsUseTbttSlp = 0,
        .pdsGpioIsoMod = 0,
    },
    .pdsCtl2 = {
        .forceCpuPwrOff = 0,
        .forceWbPwrOff = 0,
        .forceUsbPwrOff = 0,
        .forceCpuIso = 0,
        .forceWbIso = 0,
        .forceUsbIso = 0,
        .forceCpuPdsRst = 0,
        .forceWbPdsRst = 0,
        .forceUsbPdsRst = 0,
        .forceCpuMemStby = 0,
        .forceWbMemStby = 0,
        .forceUsbMemStby = 0,
        .forceCpuGateClk = 0,
        .forceWbGateClk = 0,
        .forceUsbGateClk = 0,
    },
    .pdsCtl3 = {
        .forceMiscPwrOff = 0,
        .forceMiscIsoEn = 0,
        .forceMiscPdsRst = 0,
        .forceMiscMemStby = 0,
        .forceMiscGateClk = 0,
        .cpuIsoEn = 0,
        .wbIsoEn = 1,
        .usbIsoEn = 0,
        .miscIsoEn = 0,
    },
    .pdsCtl4 = {
        .cpuPwrOff = 0,
        .cpuRst = 0,
        .cpuMemStby = 0,
        .cpuGateClk = 0,
        .wbPwrOff = 1,
        .wbRst = 1,
        .wbMemStby = 0,
        .wbGateClk = 0,
        .usbPwrOff = 0,
        .usbRst = 0,
        .usbMemStby = 0,
        .usbGateClk = 0,
        .miscPwrOff = 0,
        .miscRst = 0,
        .miscMemStby = 0,
        .miscGateClk = 0,
    },
    .pdsCtl5 = {
        .cpuWfiMask = 0,
        .pdsPadOdEn = 0,
        .ctrlUsb33 = 0,
        .ldo18ioOff = 1,
        .pdsGpioKeep = 0,
    }
};
static PDS_DEFAULT_LV_CFG_Type ATTR_TCM_CONST_SECTION pdsCfgLevel2 = {
    .pdsCtl = {
        .pdsStart = 1,
        .sleepForever = 0,
        .xtalForceOff = 0,
        .saveWiFiState = 0,
        .ldo11Off = 1,
        .bgSysOff = 1,
        .ctrlGpioIePuPd = 0,
        .dcdc18Off = 1,
        .clkOff = 1,
        .memStby = 1,
        .glbRstProtect = 0,
        .isolation = 1,
        .waitXtalRdy = 0,
        .pdsPwrOff = 1,
        .xtalOff = 1,
        .socEnbForceOn = 0,
        .pdsRstSocEn = 0,
        .pdsRC32mOn = 0,
        .pdsDcdc11VselEn = 0,
        .usbpllOff = 1,
        .aupllOff = 1,
        .wifipllOff = 1,
        .pdsDcdc11Vsel = 0x8,
        .pdsCtlRfSel = 3,
        .pdsUseTbttSlp = 0,
        .pdsGpioIsoMod = 0,
    },
    .pdsCtl2 = {
        .forceCpuPwrOff = 0,
        .forceWbPwrOff = 0,
        .forceUsbPwrOff = 0,
        .forceCpuIso = 0,
        .forceWbIso = 0,
        .forceUsbIso = 0,
        .forceCpuPdsRst = 0,
        .forceWbPdsRst = 0,
        .forceUsbPdsRst = 0,
        .forceCpuMemStby = 0,
        .forceWbMemStby = 0,
        .forceUsbMemStby = 0,
        .forceCpuGateClk = 0,
        .forceWbGateClk = 0,
        .forceUsbGateClk = 0,
    },
    .pdsCtl3 = {
        .forceMiscPwrOff = 0,
        .forceMiscIsoEn = 0,
        .forceMiscPdsRst = 0,
        .forceMiscMemStby = 0,
        .forceMiscGateClk = 0,
        .cpuIsoEn = 1,
        .wbIsoEn = 0,
        .usbIsoEn = 0,
        .miscIsoEn = 0,
    },
    .pdsCtl4 = {
        .cpuPwrOff = 1,
        .cpuRst = 1,
        .cpuMemStby = 0,
        .cpuGateClk = 0,
        .wbPwrOff = 0,
        .wbRst = 0,
        .wbMemStby = 0,
        .wbGateClk = 0,
        .usbPwrOff = 0,
        .usbRst = 0,
        .usbMemStby = 0,
        .usbGateClk = 0,
        .miscPwrOff = 0,
        .miscRst = 0,
        .miscMemStby = 0,
        .miscGateClk = 0,
    },
    .pdsCtl5 = {
        .cpuWfiMask = 0,
        .pdsPadOdEn = 0,
        .ctrlUsb33 = 1,
        .ldo18ioOff = 1,
        .pdsGpioKeep = 0,
    }
};

static PDS_DEFAULT_LV_CFG_Type ATTR_TCM_CONST_SECTION pdsCfgLevel3 = {
    .pdsCtl = {
        .pdsStart = 1,
        .sleepForever = 0,
        .xtalForceOff = 0,
        .saveWiFiState = 0,
        .ldo11Off = 1,
        .bgSysOff = 1,
        .ctrlGpioIePuPd = 0,
        .dcdc18Off = 1,
        .clkOff = 1,
        .memStby = 1,
        .glbRstProtect = 0,
        .isolation = 1,
        .waitXtalRdy = 1,
        .pdsPwrOff = 1,
        .xtalOff = 1,
        .socEnbForceOn = 0,
        .pdsRstSocEn = 0,
        .pdsRC32mOn = 0,
        .pdsDcdc11VselEn = 0,
        .usbpllOff = 1,
        .aupllOff = 1,
        .wifipllOff = 1,
        .pdsDcdc11Vsel = 0x8,
        .pdsCtlRfSel = 3,
        .pdsUseTbttSlp = 0,
        .pdsGpioIsoMod = 0,
    },
    .pdsCtl2 = {
        .forceCpuPwrOff = 0,
        .forceWbPwrOff = 0,
        .forceUsbPwrOff = 0,
        .forceCpuIso = 0,
        .forceWbIso = 0,
        .forceUsbIso = 0,
        .forceCpuPdsRst = 0,
        .forceWbPdsRst = 0,
        .forceUsbPdsRst = 0,
        .forceCpuMemStby = 0,
        .forceWbMemStby = 0,
        .forceUsbMemStby = 0,
        .forceCpuGateClk = 0,
        .forceWbGateClk = 0,
        .forceUsbGateClk = 0,
    },
    .pdsCtl3 = {
        .forceMiscPwrOff = 0,
        .forceMiscIsoEn = 0,
        .forceMiscPdsRst = 0,
        .forceMiscMemStby = 0,
        .forceMiscGateClk = 0,
        .cpuIsoEn = 1,
        .wbIsoEn = 1,
        .usbIsoEn = 0,
        .miscIsoEn = 0,
    },
    .pdsCtl4 = {
        .cpuPwrOff = 1,
        .cpuRst = 1,
        .cpuMemStby = 0,
        .cpuGateClk = 0,
        .wbPwrOff = 1,
        .wbRst = 1,
        .wbMemStby = 0,
        .wbGateClk = 0,
        .usbPwrOff = 0,
        .usbRst = 0,
        .usbMemStby = 0,
        .usbGateClk = 0,
        .miscPwrOff = 0,
        .miscRst = 0,
        .miscMemStby = 0,
        .miscGateClk = 0,
    },
    .pdsCtl5 = {
        .cpuWfiMask = 0,
        .pdsPadOdEn = 0,
        .ctrlUsb33 = 1,
        .ldo18ioOff = 1,
        .pdsGpioKeep = 0,
    }
};

static PDS_DEFAULT_LV_CFG_Type ATTR_TCM_CONST_SECTION pdsCfgLevel7 = {
    .pdsCtl = {
        .pdsStart = 1,
        .sleepForever = 0,
        .xtalForceOff = 0,
        .saveWiFiState = 0,
        .ldo11Off = 1,
        .bgSysOff = 1,
        .ctrlGpioIePuPd = 0,
        .dcdc18Off = 1,
        .clkOff = 1,
        .memStby = 1,
        .glbRstProtect = 0,
        .isolation = 1,
        .waitXtalRdy = 1,
        .pdsPwrOff = 1,
        .xtalOff = 1,
        .socEnbForceOn = 0,
        .pdsRstSocEn = 0,
        .pdsRC32mOn = 0,
        .pdsDcdc11VselEn = 0,
        .usbpllOff = 1,
        .aupllOff = 1,
        .wifipllOff = 1,
        .pdsDcdc11Vsel = 0x8,
        .pdsCtlRfSel = 3,
        .pdsUseTbttSlp = 0,
        .pdsGpioIsoMod = 0,
    },
    .pdsCtl2 = {
        .forceCpuPwrOff = 0,
        .forceWbPwrOff = 0,
        .forceUsbPwrOff = 0,
        .forceCpuIso = 0,
        .forceWbIso = 0,
        .forceUsbIso = 0,
        .forceCpuPdsRst = 0,
        .forceWbPdsRst = 0,
        .forceUsbPdsRst = 0,
        .forceCpuMemStby = 0,
        .forceWbMemStby = 0,
        .forceUsbMemStby = 0,
        .forceCpuGateClk = 0,
        .forceWbGateClk = 0,
        .forceUsbGateClk = 0,
    },
    .pdsCtl3 = {
        .forceMiscPwrOff = 0,
        .forceMiscIsoEn = 0,
        .forceMiscPdsRst = 0,
        .forceMiscMemStby = 0,
        .forceMiscGateClk = 0,
        .cpuIsoEn = 1,
        .wbIsoEn = 1,
        .usbIsoEn = 1,
        .miscIsoEn = 0,
    },
    .pdsCtl4 = {
        .cpuPwrOff = 1,
        .cpuRst = 1,
        .cpuMemStby = 0,
        .cpuGateClk = 0,
        .wbPwrOff = 1,
        .wbRst = 1,
        .wbMemStby = 0,
        .wbGateClk = 0,
        .usbPwrOff = 1,
        .usbRst = 1,
        .usbMemStby = 0,
        .usbGateClk = 0,
        .miscPwrOff = 0,
        .miscRst = 0,
        .miscMemStby = 0,
        .miscGateClk = 0,
    },
    .pdsCtl5 = {
        .cpuWfiMask = 0,
        .pdsPadOdEn = 0,
        .ctrlUsb33 = 1,
        .ldo18ioOff = 1,
        .pdsGpioKeep = 0,
    }
};

static PDS_DEFAULT_LV_CFG_Type ATTR_TCM_CONST_SECTION pdsCfgLevel15 = {
    .pdsCtl = {
        .pdsStart = 1,
        .sleepForever = 0,
        .xtalForceOff = 0,
        .saveWiFiState = 0,
        .ldo11Off = 1,
        .bgSysOff = 1,
        .ctrlGpioIePuPd = 0,
        .dcdc18Off = 1,
        .clkOff = 1,
        .memStby = 1,
        .glbRstProtect = 0,
        .isolation = 1,
        .waitXtalRdy = 1,
        .pdsPwrOff = 1,
        .xtalOff = 1,
        .socEnbForceOn = 1,
        .pdsRstSocEn = 1,
        .pdsRC32mOn = 0,
        .pdsDcdc11VselEn = 0,
        .usbpllOff = 1,
        .aupllOff = 1,
        .wifipllOff = 1,
        .pdsDcdc11Vsel = 0x8,
        .pdsCtlRfSel = 3,
        .pdsUseTbttSlp = 0,
        .pdsGpioIsoMod = 0,
    },
    .pdsCtl2 = {
        .forceCpuPwrOff = 0,
        .forceWbPwrOff = 0,
        .forceUsbPwrOff = 0,
        .forceCpuIso = 0,
        .forceWbIso = 0,
        .forceUsbIso = 0,
        .forceCpuPdsRst = 0,
        .forceWbPdsRst = 0,
        .forceUsbPdsRst = 0,
        .forceCpuMemStby = 0,
        .forceWbMemStby = 0,
        .forceUsbMemStby = 0,
        .forceCpuGateClk = 0,
        .forceWbGateClk = 0,
        .forceUsbGateClk = 0,
    },
    .pdsCtl3 = {
        .forceMiscPwrOff = 0,
        .forceMiscIsoEn = 0,
        .forceMiscPdsRst = 0,
        .forceMiscMemStby = 0,
        .forceMiscGateClk = 0,
        .cpuIsoEn = 1,
        .wbIsoEn = 1,
        .usbIsoEn = 1,
        .miscIsoEn = 1,
    },
    .pdsCtl4 = {
        .cpuPwrOff = 1,
        .cpuRst = 1,
        .cpuMemStby = 0,
        .cpuGateClk = 0,
        .wbPwrOff = 1,
        .wbRst = 1,
        .wbMemStby = 0,
        .wbGateClk = 0,
        .usbPwrOff = 1,
        .usbRst = 1,
        .usbMemStby = 0,
        .usbGateClk = 0,
        .miscPwrOff = 1,
        .miscRst = 1,
        .miscMemStby = 0,
        .miscGateClk = 0,
    },
    .pdsCtl5 = {
        .cpuWfiMask = 0,
        .pdsPadOdEn = 0,
        .ctrlUsb33 = 1,
        .ldo18ioOff = 1,
        .pdsGpioKeep = 0,
    }
};
/******************************************************************************
 * @brief  set power down sleep VDDCORE gpio interrupt mask
 *
 * @param  None
 *
 * @return SUCCESS or ERROR
 *
 *******************************************************************************/
static BL_Err_Type ATTR_TCM_SECTION pm_clr_pds_gpio_int(void)
{
    uint32_t tmpVal = 0;
    tmpVal = BL_RD_REG(PDS_BASE, PDS_GPIO_INT);
    // PDS_GPIO_INT_SET_1_GPIO0_GPIO7:
    tmpVal = BL_CLR_REG_BIT(tmpVal, PDS_GPIO_SET1_INT_CLR);
    // PDS_GPIO_INT_SET_2_GPIO8_16_GPIO22:
    tmpVal = BL_CLR_REG_BIT(tmpVal, PDS_GPIO_SET2_INT_CLR);
    // PDS_GPIO_INT_SET_3_GPIO23_GPIO30:
    tmpVal = BL_CLR_REG_BIT(tmpVal, PDS_GPIO_SET3_INT_CLR);
    // PDS_GPIO_INT_SET_4_GPIO31_GPIO38:
    tmpVal = BL_CLR_REG_BIT(tmpVal, PDS_GPIO_SET4_INT_CLR);

    BL_WR_REG(PDS_BASE, PDS_GPIO_INT, tmpVal);
    return SUCCESS;
}

/******************************************************************************
 * @brief  Power on the power powered down in PDS0
 *
 * @param  delay: None
 *
 * @return SUCCESS or ERROR
 *
 *******************************************************************************/
BL_Err_Type ATTR_TCM_SECTION AON_Set_LDO11_SOC_Sstart_Delay(uint8_t delay)
{
    uint32_t tmpVal = 0;

    CHECK_PARAM((delay <= 0x3));

    /* config ldo11soc_sstart_delay_aon */
    tmpVal = BL_RD_REG(AON_BASE, AON_DCDC_TOP_0);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, AON_DCDC_SSTART_TIME_AON, delay);
    BL_WR_REG(AON_BASE, AON_DCDC_TOP_0, tmpVal);

    return SUCCESS;
}

BL_Err_Type pm_pds_wakeup_src_en(uint32_t WakeupType)
{
    if ((WakeupType < PDS_WAKEUP_BY_PDS_TIMER_EN_POS) || (WakeupType > PDS_WAKEUP_BY_WIFI_TBTT_IRQ_EN_POS)) {
        return INVALID;
    }

    uint32_t tmpVal = 0;

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal |= ((uint32_t)1 << WakeupType);
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);

    return SUCCESS;
}

BL_Sts_Type pm_pds_get_wakeup_src(uint32_t WakeupType)
{
    if ((WakeupType < PDS_WAKEUP_BY_PDS_TIMER_EN_POS) || (WakeupType > PDS_WAKEUP_BY_WIFI_TBTT_IRQ_EN_POS)) {
        return INVALID;
    }

    uint32_t tmpVal = 0;

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal = BL_GET_REG_BITS_VAL(tmpVal, PDS_RO_PDS_WAKEUP_EVENT);
    tmpVal &= ((uint32_t)1 << (WakeupType - PDS_WAKEUP_BY_PDS_TIMER_EN_POS));

    return tmpVal ? SET : RESET;
}

void pm_pds_mask_all_wakeup_src(void)
{
    uint32_t tmpVal;

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal = BL_CLR_REG_BIT(tmpVal, PDS_CR_PDS_WAKEUP_SRC_EN);
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal = BL_SET_REG_BIT(tmpVal, PDS_CR_PDS_RF_DONE_INT_MASK);
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal = BL_SET_REG_BIT(tmpVal, PDS_CR_PDS_WIFI_TBTT_SLEEP_IRQ_MASK);
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    tmpVal = BL_SET_REG_BIT(tmpVal, PDS_CR_PDS_WIFI_TBTT_WAKEUP_IRQ_MASK);
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);
}

static void pm_pds_intc_clr(void)
{
    pm_clr_pds_gpio_int();
    PDS_IntClear();
}

/**
 * @brief power management in pds(power down sleep) mode
 *
 * cpu's behavior after wakeup depend on psd level,see flow table if cpu off ,
 * cpu will reset after wakeup
 *
 *    PD_CORE   PD_CORE_MISC_DIG    PD_CORE_MISC_ANA   PD_CORE_CPU PD_BZ PD_USB
 *PDS0    ON           ON                   ON            ON        ON      ON
 *PDS1    ON           ON                   ON            ON        ON      OFF
 *PDS2    ON           ON                   ON            ON        OFF     ON
 *PDS3    ON           ON                   ON            ON        OFF     OFF
 *PDS4    ON           ON                   ON            OFF       ON      ON
 *PDS5    ON           ON                   ON            OFF       ON      OFF
 *PDS6    ON           ON                   ON            OFF       OFF     ON
 *PDS7    ON           ON                   ON            OFF       OFF     OFF
 */
void ATTR_TCM_SECTION pm_pds_mode_enter(enum pm_pds_sleep_level pds_level,
                                        uint32_t sleep_time)
{
    PDS_DEFAULT_LV_CFG_Type *pPdsCfg = NULL;
    uint32_t tmpVal;
    uint32_t pds_ram[4];
    PDS_RAM_CFG_Type pds_ram_ctrl = { (PDS_CTRL_RAM1_Type *)&pds_ram[0], (PDS_CTRL_RAM2_Type *)&pds_ram[1],
                                      (PDS_CTRL_RAM3_Type *)&pds_ram[2], (PDS_CTRL_RAM4_Type *)&pds_ram[3] };
    uint8_t xtal_type = 0;

    if ((sleep_time != 0) && (sleep_time <= PDS_WARMUP_LATENCY_CNT)) {
        return;
    }

    /* Save and restore the caller's global interrupt state instead of
     * force-enabling MIE on return: the tickless LPFW handoff enters from a
     * critical section and must stay blocked until the reset entry is ready. */
    uintptr_t irq_flag = bflb_irq_save();

    /* Must Disable ADC, Otherwise, the current increase 1mA  */
    /* adc disable */
    tmpVal = BL_RD_REG(AON_BASE, AON_GPADC_REG_CMD);
    tmpVal = BL_CLR_REG_BIT(tmpVal, AON_GPADC_GLOBAL_EN);
    BL_WR_REG(AON_BASE, AON_GPADC_REG_CMD, tmpVal);

    /* get xtal type */
    HBN_Get_Xtal_Type(&xtal_type);

    /* pm_pds_mode_enter not change ldo's value */
    // HBN_Set_Ldo11_Rt_Vout(PM_PDS_LDO_LEVEL_DEFAULT);

    /* if HBN irq isn't 0 and not clear HBN irq, will wakeup at once */
    /* clear HBN irq*/
    // BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0xffffffff);
    // BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0);

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);

    if (sleep_time)
        tmpVal |= (1 << 10); // unmask pds sleep time wakeup
    BL_WR_REG(PDS_BASE, PDS_INT, tmpVal);

    /* clear all interrupt status */
    pm_pds_intc_clr();

    /* enable PDS interrupt to wakeup CPU (PDS1:CPU not powerdown, CPU __WFI)*/
    /* if enter pds1, please User call pm_pds_irq_register function before pm_pds_mode_enter */
    // pm_pds_irq_register();
    /***********************************************************/

    switch (pds_level) {
        case PM_PDS_LEVEL_1:
            pPdsCfg = &pdsCfgLevel1;
            break;
        case PM_PDS_LEVEL_2:
            pPdsCfg = &pdsCfgLevel2;
            break;
        case PM_PDS_LEVEL_3:
            pPdsCfg = &pdsCfgLevel3;
            break;
        case PM_PDS_LEVEL_7:
            pPdsCfg = &pdsCfgLevel7;
            break;
        case PM_PDS_LEVEL_15:
            pPdsCfg = &pdsCfgLevel15;
            break;
        default:
            return;
    }

#ifdef CONFIG_PSRAM_RETENTION
    pPdsCfg->pdsCtl.bgSysOff = 0;
    pPdsCfg->pdsCtl5.ldo18ioOff = 0;
#endif

#if PM_PDS_FLASH_POWER_OFF
    uint32_t flash_cfg_len;
    uint32_t sf_pin_select = 0;

    /* get sw uasge 0 */
    // EF_Ctrl_Read_Sw_Usage(0, (uint32_t *)&tmpVal);
    tmpVal = BL_RD_REG(EF_DATA_BASE, EF_DATA_EF_SW_USAGE_0);
    /* get flash type */
    sf_pin_select = (tmpVal >> 14) & 0x3f;
    /* get flash config */
    bflb_flash_get_cfg((uint8_t **)&flash_cfg, &flash_cfg_len);

    HBN_Power_Down_Flash(flash_cfg);
    /* Turn Off Flash/PSRAM PAD IE */
    if (sf_pin_select & (1 << 2)) {
        for (uint8_t i = 4; i < 10; i++) {
            *((volatile uint32_t *)(0x200008C4 + i * 4)) = 0;
        }
    } else if (sf_pin_select & (1 << 3)) {
        for (uint8_t i = 10; i < 16; i++) {
            *((volatile uint32_t *)(0x200008C4 + i * 4)) = 0;
        }
    } else {
    }

    /* psram io config */
    // for (uint8_t i = 41; i < 53; i++) {
    //     *((volatile uint32_t *)(0x200008C4 + i * 4)) = 0;
    // }
#endif

#if PM_PDS_LDO18IO_POWER_DOWN
    /* must power down ldo18io, Otherwise, the current is abnormal */
    GLB_Power_Down_Ldo18ioVout();
    arch_delay_ms(30);
#endif

#if PM_PDS_GPIO_KEEP_EN
    pPdsCfg->pdsCtl.pdsGpioIsoMod = 1;
    pPdsCfg->pdsCtl5.pdsGpioKeep = 7;
#endif

#if PM_PDS_PLL_POWER_OFF
    /* MCU CLK SELECT RC32M */
    PDS_Pu_PLL_Enable();
    GLB_Set_MCU_System_CLK(GLB_MCU_SYS_CLK_RC32M);
    GLB_Power_Off_AUPLL();
    GLB_Power_Off_WIFIPLL();
    // AON_Power_Off_XTAL();
#endif

#if PM_PDS_RF_POWER_OFF == 0
    pPdsCfg->pdsCtl.pdsCtlRfSel = 0;
#endif

    if (0 != BL_RD_REG(PDS_BASE, PDS_GPIO_I_SET)) {
        pPdsCfg->pdsCtl.ctrlGpioIePuPd = 1;
    }

    tmpVal = BL_RD_REG(PDS_BASE, PDS_INT);
    /* if enable wakeup trigger by irrx */
    if (BL_IS_REG_BIT_SET(tmpVal, PDS_WAKEUP_BY_IRRX_EN)) {
        /* xclk selecet xtal,xtal can't power off */
        GLB_Set_MCU_System_CLK(GLB_MCU_SYS_CLK_XTAL);
        pPdsCfg->pdsCtl.xtalOff = 0;
        // pPdsCfg->pdsCtl.pdsRC32mOn = 1;
        // pPdsCfg->pdsCtl.clkOff = 0;
    }

    /* config  ldo11soc_sstart_delay_aon =2 , cr_pds_pd_ldo11=0 to speedup
   * ldo11soc_rdy_aon */
    AON_Set_LDO11_SOC_Sstart_Delay(0x2);

    pds_ram[0] = BL_RD_REG(PDS_BASE, PDS_RAM1);
    pds_ram[1] = BL_RD_REG(PDS_BASE, PDS_RAM2);
    pds_ram[2] = BL_RD_REG(PDS_BASE, PDS_RAM3);
    pds_ram[3] = BL_RD_REG(PDS_BASE, PDS_RAM4);

    /* Enable PDS control pd_core Sram Clock */
    pds_ram_ctrl.pds_ram1->ctlRamClk = 1;

    if (pds_level == PM_PDS_LEVEL_15) {
        /* WRAM Sleep */
        pds_ram_ctrl.pds_ram2->wramSlp &= ~0x3ff;
        /* WRAM Retention */
        pds_ram_ctrl.pds_ram2->wramRet |= 0x3ff;

        /* OCRAM Sleep */
        pds_ram_ctrl.pds_ram4->cr_ocram_slp &= ~0xfffff;
        /* OCRAM Retention */
        pds_ram_ctrl.pds_ram3->cr_ocram_ret |= 0xfffff;
    } else {
        /* WRAM Sleep */
        pds_ram_ctrl.pds_ram2->wramSlp &= ~0x3ff;
        /* OCRAM Sleep */
        pds_ram_ctrl.pds_ram4->cr_ocram_slp &= ~0xfffff;
    }

    PDS_RAM_Config(
        (PDS_CTRL_RAM1_Type *)pds_ram_ctrl.pds_ram1, (PDS_CTRL_RAM2_Type *)pds_ram_ctrl.pds_ram2,
        (PDS_CTRL_RAM3_Type *)pds_ram_ctrl.pds_ram3, (PDS_CTRL_RAM4_Type *)pds_ram_ctrl.pds_ram4);

    PDS_Default_Level_Config(pPdsCfg, sleep_time);

    __WFI();

#ifdef CONFIG_PSRAM_RETENTION
    if (pds_level == PM_PDS_LEVEL_1) {
        /* A pending LPFW wakeup enters its retained trampoline with Flash
         * still powered down. LPFW owns clock and XIP recovery. */
        (void)pm_reset_cpu_to_lpfw();
    }
#endif

/******************************* Wakeup Flow *******************************/
#if PM_PDS_PLL_POWER_OFF
    GLB_Power_On_XTAL_And_PLL_CLK(GLB_XTAL_40M, GLB_PLL_WIFIPLL);
    GLB_Set_MCU_System_CLK(GLB_MCU_SYS_CLK_TOP_WIFIPLL_320M);
#endif

#if PM_PDS_FLASH_POWER_OFF
    if (pds_level < PM_PDS_LEVEL_2) {
        /* Init flash gpio */
        bflb_sf_cfg_init_flash_gpio((uint8_t)sf_pin_select, 1);

        bflb_sf_ctrl_set_owner(SF_CTRL_OWNER_SAHB);
        bflb_sflash_restore_from_powerdown(flash_cfg, 0, SF_CTRL_FLASH_BANK0);
    }
#endif

    /* Restore the caller's global interrupt state instead of force-enabling
     * MIE: the tickless LPFW handoff returns from WFI inside a critical
     * section and must stay blocked until the reset entry is ready. */
    bflb_irq_restore(irq_flag);

    /*************************************************************************/
}

/**
 * @brief
 *
 * power management in hbn(hibernation) mode
 * cpu will reset after wakeup
 *
 * HBN_LEVEL PD_AON PD_AON_HBNRTC PD_AON_HBNCORE PD_CORE&...
 * HBN0        ON       ON            ON            OFF
 * HBN1        ON       ON            OFF           OFF
 * HBN2        ON       OFF           OFF           OFF
 *
 * @param hbn_level
 */
ATTR_TCM_SECTION void pm_hbn_mode_enter(enum pm_hbn_sleep_level hbn_level,
                                        uint64_t sleep_time)
{
    uint32_t tmpVal;

    /* To make it simple and safe*/
    __ASM volatile("csrc mstatus, 8");

    /* Must Disable ADC, Otherwise, the current increase 1mA  */
    /* adc disable */
    tmpVal = BL_RD_REG(AON_BASE, AON_GPADC_REG_CMD);
    tmpVal = BL_CLR_REG_BIT(tmpVal, AON_GPADC_GLOBAL_EN);
    BL_WR_REG(AON_BASE, AON_GPADC_REG_CMD, tmpVal);

    bflb_irq_clear_pending(HBN_OUT0_IRQn);
    bflb_irq_clear_pending(HBN_OUT1_IRQn);

    BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0xffffffff);
    BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0);

    if (sleep_time) {
        struct bflb_device_s *rtc_dev = NULL;
        bflb_rtc_set_time(rtc_dev,sleep_time); // sleep time,unit is cycle
    } else {
        /* clear RTC timer interrupt */
        HBN_Clear_RTC_INT();
        /* commpare value set max value */
        HBN_Set_RTC_Timer(0,0xFFFFFFFF,0xFF,0);
    }

    if (hbn_level >= PM_HBN_LEVEL_2) {
        HBN_32K_Sel(0);
        /* In HBN2 mode, xtal32k must be turned off, otherwise, the current will be high.  */
        HBN_Power_Off_Xtal_32K();
        HBN_Power_Off_RC32K();
    } else {
        HBN_Keep_On_RC32K();
    }

    /* MCU CLK SELECT RC32M */
    GLB_Set_MCU_System_CLK(GLB_MCU_SYS_CLK_RC32M);

#if PM_HBN_FLASH_POWER_OFF
    uint32_t flash_cfg_len;

    /* get flash config */
    bflb_flash_get_cfg((uint8_t **)&flash_cfg, &flash_cfg_len);

    HBN_Power_Down_Flash(flash_cfg);
#endif

    /* HBN mode LDO level */
    tmpVal = BL_RD_REG(HBN_BASE, HBN_CTL);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, HBN_LDO11_AON_VOUT_SEL, PM_HBN_LDO_LEVEL_DEFAULT);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, HBN_LDO11_RT_VOUT_SEL, PM_HBN_LDO_LEVEL_DEFAULT);
    BL_WR_REG(HBN_BASE, HBN_CTL, tmpVal);

    /* Set HBN flag */
    BL_WR_REG(HBN_BASE, HBN_RSV0, HBN_STATUS_ENTER_FLAG);

    tmpVal = BL_RD_REG(HBN_BASE, HBN_CTL);

    /* Set HBN level, (HBN_PWRDN_HBN_RAM not use) */
    switch (hbn_level) {
        case PM_HBN_LEVEL_0:
            tmpVal = BL_CLR_REG_BIT(tmpVal, HBN_PWRDN_HBN_CORE);
            tmpVal = BL_CLR_REG_BIT(tmpVal, HBN_PWRDN_HBN_RTC);
            break;
        case PM_HBN_LEVEL_1:
            tmpVal = BL_SET_REG_BIT(tmpVal, HBN_PWRDN_HBN_CORE);
            tmpVal = BL_CLR_REG_BIT(tmpVal, HBN_PWRDN_HBN_RTC);
            break;
        case PM_HBN_LEVEL_2:
            tmpVal = BL_SET_REG_BIT(tmpVal, HBN_PWRDN_HBN_CORE);
            tmpVal = BL_SET_REG_BIT(tmpVal, HBN_PWRDN_HBN_RTC);
            break;
    }

    /* Set power on option:0 for por reset twice for robust 1 for reset only once*/
    tmpVal = BL_CLR_REG_BIT(tmpVal, HBN_PWR_ON_OPTION);
    BL_WR_REG(HBN_BASE, HBN_CTL, tmpVal);

    BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0xffffffff);
    BL_WR_REG(HBN_BASE, HBN_IRQ_CLR, 0);

    /* Enable HBN mode */
    tmpVal = BL_SET_REG_BIT(tmpVal, HBN_MODE);
    BL_WR_REG(HBN_BASE, HBN_CTL, tmpVal);

    while (1) {
        arch_delay_ms(100);
        GLB_SW_POR_Reset();
    }
}

void pm_set_wakeup_callback(void (*wakeup_callback)(void))
{
    BL_WR_REG(HBN_BASE, HBN_RSV1, (uint32_t)wakeup_callback);
    /* Set HBN flag */
    BL_WR_REG(HBN_BASE, HBN_RSV0, HBN_STATUS_ENTER_FLAG);
}

/* Tickless PDS1 helpers. Always compiled: these are plain driver APIs, the
 * sleep-policy switch belongs to the callers, not to the soc layer. */
void ATTR_TCM_SECTION pm_pds_wakeup_irq_quiesce(void)
{
    CLIC->CLICINT[PDS_WAKEUP_IRQn].IE &= ~CLIC_INTIE_IE_Msk;
    PDS_IntMask(PDS_INT_WAKEUP, MASK);
    CLIC->CLICINT[PDS_WAKEUP_IRQn].IP &= ~CLIC_INTIP_IP_Msk;
}

void ATTR_TCM_SECTION pm_pds_wakeup_irq_ack(void)
{
    pm_pds_wakeup_irq_quiesce();
    PDS_IntClear();
    CLIC->CLICINT[PDS_WAKEUP_IRQn].IP &= ~CLIC_INTIP_IP_Msk;
}

int ATTR_TCM_SECTION pm_reset_cpu_to_lpfw(void)
{
    /* For all revisions, HBN_RSV0 arms this sleep's LPFW handoff and
     * HBN_RSV1 points to the retained trampoline. The BootROM recovery
     * header in later revisions is persistent and protected by TZC. */
    uint32_t callback = BL_RD_REG(HBN_BASE, HBN_RSV1);
    if (BL_RD_REG(HBN_BASE, HBN_RSV0) != HBN_STATUS_ENTER_FLAG || callback != HBN_RAM_BASE) {
        return -1;
    }

    __asm volatile("csrc mstatus, 8");
    pm_pds_wakeup_irq_quiesce();
    bflb_l1c_dcache_clean_all();
    if (GLB_Set_CPU_Reset_Address(GLB_CORE_ID_M0, callback) != SUCCESS) {
        return -2;
    }
    __DSB();
    __ISB();
    GLB_SW_CPU_Reset();
    while (1) {
    }
}

void pm_set_boot2_app_jump_para(uint32_t para)
{
    BL_WR_REG(HBN_BASE, HBN_RSV1, para);
    /* Set APP jump flag */
    BL_WR_REG(HBN_BASE, HBN_RSV0, APP_JUMP_ENTER_FLAG);
}

void pm_hbn_out0_irq_register(void)
{
    bflb_irq_attach(HBN_OUT0_IRQn, (irq_callback)HBN_OUT0_IRQn, NULL);
    bflb_irq_enable(HBN_OUT0_IRQn);
}

void pm_hbn_out1_irq_register(void)
{
    bflb_irq_attach(HBN_OUT1_IRQn, (irq_callback)HBN_OUT1_IRQn, NULL);
    bflb_irq_enable(HBN_OUT1_IRQn);
}

void HBN_OUT0_IRQ(void)
{
    if (SET == HBN_Get_INT_State(HBN_INT_GPIO16)) {
        HBN_Clear_IRQ(HBN_INT_GPIO16);
        pm_irq_callback(PM_HBN_GPIO16_WAKEUP_EVENT);
    } else if (SET == HBN_Get_INT_State(HBN_INT_GPIO17)) {
        HBN_Clear_IRQ(HBN_INT_GPIO17);
        pm_irq_callback(PM_HBN_GPIO17_WAKEUP_EVENT);
    } else if (SET == HBN_Get_INT_State(HBN_INT_GPIO18)) {
        HBN_Clear_IRQ(HBN_INT_GPIO18);
        pm_irq_callback(PM_HBN_GPIO18_WAKEUP_EVENT);
    } else if (SET == HBN_Get_INT_State(HBN_INT_GPIO19)) {
        HBN_Clear_IRQ(HBN_INT_GPIO19);
        pm_irq_callback(PM_HBN_GPIO19_WAKEUP_EVENT);
    } else {
        HBN_Clear_RTC_INT();
        HBN_Clear_IRQ(HBN_INT_RTC);
        pm_irq_callback(PM_HBN_RTC_WAKEUP_EVENT);
    }
}

void ATTR_TCM_SECTION HBN_OUT1_IRQ(void)
{
    /* BOR */
    if (SET == HBN_Get_INT_State(HBN_INT_BOD)) {
        HBN_Clear_IRQ(HBN_INT_BOD);
        pm_irq_callback(PM_HBN_BOD_WAKEUP_EVENT);
    }
    /* ACOMP0 */
    else if (SET == HBN_Get_INT_State(HBN_INT_ACOMP0)) {
        HBN_Clear_IRQ(HBN_INT_ACOMP0);
        pm_irq_callback(PM_HBN_ACOMP0_WAKEUP_EVENT);
    }
    /* ACOMP1 */
    else if (SET == HBN_Get_INT_State(HBN_INT_ACOMP1)) {
        HBN_Clear_IRQ(HBN_INT_ACOMP1);
        pm_irq_callback(PM_HBN_ACOMP1_WAKEUP_EVENT);
    }
}

static uint32_t mtimer_counter0=0;
static uint32_t rtc_counter0=0;

void _pm_rc32k_auto_cal_init(void)
{
    mtimer_counter0=0;
    rtc_counter0=0;
}

#if defined(CONFIG_COMPAT_V2) && CONFIG_COMPAT_V2
void pm_rc32k_auto_cal_init(void)
{
    printf("[W] deprecated: %s() is handled by SYSINIT, will be removed in Bouffalo SDK v3\r\n", __func__);

#if IS_ENABLED(CONFIG_SYSINIT)
    return;
#else
    _pm_rc32k_auto_cal_init();
#endif
}
#endif /* defined(CONFIG_COMPAT_V2) && CONFIG_COMPAT_V2 */

#if IS_ENABLED(CONFIG_SYSINIT)
static void pm_rc32k_auto_cal_sysinit(const void *arg)
{
    (void)arg;
    _pm_rc32k_auto_cal_init();
}
SYSINIT(pm_rc32k_auto_cal, SI_SUB_PRE_SCHED, SI_ORDER_SECOND, pm_rc32k_auto_cal_sysinit, NULL);
#endif

void pm_rc32k_auto_cal(void)
{

    uint32_t mtimer_counter1=0;
    uint32_t rtc_counter1=0;

    uint32_t rtc_low,rtc_high;
    uint32_t delta_time_stamp;
    uint32_t delta_rtc;
    uint32_t t,k;
    uint32_t state;
    uint32_t tmpVal;

    tmpVal = BL_RD_REG(HBN_BASE, HBN_GLB);
    if(BL_GET_REG_BITS_VAL(tmpVal, HBN_F32K_SEL)){
        /* rtc use xtal32k, return */
        return;
    }

    /* disable gloabal irq */
    state=bflb_irq_save();

    mtimer_counter1=CPU_Get_MTimer_US()&0xffffffff;
    HBN_Get_RTC_Timer_Val(&rtc_low,&rtc_high);
    rtc_counter1=rtc_low;
    if(mtimer_counter0==0){
        mtimer_counter0=mtimer_counter1;
        rtc_counter0=rtc_counter1;
        bflb_irq_restore(state);
        return;
    }

    if(mtimer_counter1>=mtimer_counter0){
        if(mtimer_counter1-mtimer_counter0>200*1000){
            if(rtc_counter1>rtc_counter0){
                delta_time_stamp=mtimer_counter1-mtimer_counter0;
                delta_rtc=rtc_counter1-rtc_counter0;
                /*change into 100us*/
                t=(delta_time_stamp+50)/100;
                /*change into 32K count*/
                t=t<<15;
                /*change into s*/
                t=t/10000;
                /* we only do cal when the error is less than 3% */
                if(t>delta_rtc){
                    k=t-delta_rtc;
                }else{
                    k=delta_rtc-t;
                }
                if(k*100/t<3){
                    HBN_Recal_RC32K(t,delta_rtc);
                    mtimer_counter0=mtimer_counter1;
                    rtc_counter0=rtc_counter1;
                }else{
                    /* restart */
                    mtimer_counter0=0;
                }
            }else{
                /* restart */
                mtimer_counter0=0;
            }
        }
    }else{
        /* restart */
        mtimer_counter0=0;
    }
    /* restore gloabal irq */
    bflb_irq_restore(state);

}

/******************************************************************************
 * @brief  config ldo_soc & ldo_rt & ldo_aon
 *
 * @param  soc_v:ldo_soc
 * @param  rt_v:ldo_rt
 * @param  aon_v:ldo_aon
 *
 * @return NULL
 *
 *******************************************************************************/
void hal_pm_ldo11_cfg(uint8_t soc_v, uint8_t rt_v, uint8_t aon_v)
{
    uint32_t tmpVal;
    uint8_t soc_v_cur, rt_v_cur, aon_v_cur;

    AON_Output_Float_DCDC18();

    /* get current vol */
    tmpVal = BL_RD_REG(HBN_BASE, HBN_GLB);
    soc_v_cur = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11SOC_VOUT_SEL_AON);
    rt_v_cur  = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_RT_VOUT_SEL);
    aon_v_cur = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_AON_VOUT_SEL);

    while((soc_v_cur != soc_v) || (rt_v_cur != rt_v) || (aon_v_cur != aon_v)) {
        /* soc vol */
        if(soc_v_cur > soc_v){
            soc_v_cur -= 1;
        }else if (soc_v_cur < soc_v){
            soc_v_cur += 1;
        }

        /* rt vol */
        if(rt_v_cur > rt_v){
            rt_v_cur -= 1;
        }else if (rt_v_cur < rt_v){
            rt_v_cur += 1;
        }

        /* aon vol */
        if(aon_v_cur > aon_v){
            aon_v_cur -= 1;
        }else if (aon_v_cur < aon_v){
            aon_v_cur += 1;
        }

        /* write reg */
        tmpVal = BL_SET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11SOC_VOUT_SEL_AON, soc_v_cur);
        tmpVal = BL_SET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_RT_VOUT_SEL, rt_v_cur);
        tmpVal = BL_SET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_AON_VOUT_SEL, aon_v_cur);
        BL_WR_REG(HBN_BASE, HBN_GLB, tmpVal);

        /* delay 1ms */
        arch_delay_ms(1);
    }
}


/******************************************************************************
 * @brief  Get ldo_soc & ldo_rt & ldo_aon
 *
 * @param  soc_v ldo_soc
 * @param  rt_v ldo_rt
 * @param  aon_v ldo_aon
 *
 * @return NULL
 *
 *******************************************************************************/
void hal_pm_ldo11_cfg_get(uint8_t *soc_v, uint8_t *rt_v, uint8_t *aon_v)
{
    uint32_t tmpVal;

    tmpVal = BL_RD_REG(HBN_BASE, HBN_GLB);
    *soc_v = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11SOC_VOUT_SEL_AON);
    *rt_v  = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_RT_VOUT_SEL);
    *aon_v = BL_GET_REG_BITS_VAL(tmpVal, HBN_SW_LDO11_AON_VOUT_SEL);

}

void hal_pm_ldo11_use_ext_dcdc(void)
{
    AON_Output_Float_DCDC18();

    HBN_Set_Ldo11_Rt_Vout(9);
    HBN_Set_Ldo11_Soc_Vout(9);
    arch_delay_ms(1);

    HBN_Set_Ldo11_Rt_Vout(8);
    HBN_Set_Ldo11_Soc_Vout(8);
}
__WEAK void pm_irq_callback(enum pm_event_type event)
{
}

void pm_pds_irq_register(void)
{
    /* Registration only: attach the PDS wake ISR and enable the ECLIC line.
     * Arming (clearing status, unmasking the wake source) belongs to the
     * sleep-entry path, done by pm_pds_mode_enter() for PDS1. */
    bflb_irq_attach(PDS_WAKEUP_IRQn, (irq_callback)PDS_WAKEUP_IRQ, NULL);
    bflb_irq_enable(PDS_WAKEUP_IRQn);
}

void ATTR_TCM_SECTION PDS_WAKEUP_IRQ(void)
{
    /* WAKE INT */
    if (SET == PDS_Get_IntStatus(PDS_INT_WAKEUP)) {
    }
    /* RF DONE */
    else if (SET == PDS_Get_IntStatus(PDS_INT_RF_DONE)) {
    }
    /* WIFI_TBTT_SLEEP */
    else if (SET == PDS_Get_IntStatus(PDS_INT_WIFI_TBTT_SLEEP)) {
    }
    /* WIFI_TBTT_WAKEUP */
    else if (SET == PDS_Get_IntStatus(PDS_INT_WIFI_TBTT_WAKEUP)) {
    } else {
    }

    PDS_IntClear();
}
