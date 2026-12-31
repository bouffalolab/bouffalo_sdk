
#if __has_include("board_overlay.h")
/* Use board_overlay.c instead of this file */
#else

#include "bflb_gpio.h"
#include "bflb_clock.h"
#include "bflb_rtc.h"
#include "bflb_flash.h"
#ifdef CONFIG_BFLB_MTD
#include "bflb_mtd.h"
#include "bflb_boot2.h"
#endif
#include "bflb_sec_mutex.h"
#include "bflb_sf_ctrl.h"
#include "bflb_acomp.h"
#include "bflb_efuse.h"
#include "board.h"
#include "bflb_build_info.h"
#include "sysinit.h"
#include "bl618dg_tzc_sec.h"
#include "bl618dg_psram.h"
#include "bl618dg_glb.h"
#include "board_flash_psram.h"
#include "bl618dg_pm.h"

#include "mm.h"
#if defined(CONFIG_PSRAM) || defined(CONFIG_PSRAM_XIP)
#include "psram_heap_init.h"
#endif

#ifdef CONFIG_BSP_CONSOLE_USB_CDC
#include "usb_console.h"
#elif defined(CONFIG_CONSOLE_WO)
#include "bflb_wo.h"
#else
#include "bflb_uart.h"
#endif

extern void log_start(void);

static struct bflb_device_s *button_gpio;

__WEAK int board_button_gpio_init(void)
{
    if (button_gpio == NULL) {
        button_gpio = bflb_device_get_by_name("gpio");
    }
    if (button_gpio == NULL) {
        return -ENODEV;
    }
    bflb_gpio_init(button_gpio, GPIO_PIN_33,
                   GPIO_INPUT | GPIO_PULLDOWN | GPIO_SMT_EN);
    return 0;
}

__WEAK uint32_t board_button_pressed(void)
{
    return button_gpio != NULL && bflb_gpio_read(button_gpio, GPIO_PIN_33);
}

extern uint32_t __HeapBase;
extern uint32_t __HeapLimit;
extern uint8_t _heap_wifi_start;
extern uint8_t _heap_wifi_size;
static const uint32_t any_alloc_order[] = {
    MM_HEAP_OCRAM_0,
    MM_HEAP_PSRAM_0,
    MM_HEAP_WRAM_0,
};

#if (defined(CONFIG_LUA) || defined(CONFIG_BFLB_LOG) || defined(CONFIG_FATFS))
static struct bflb_device_s *rtc;
#endif

static void __attribute__((unused)) system_bod_init(void)
{
    uint8_t enableBod = 1;
    /*0:BOD will trigger interrupt,1:trigger reset*/
    uint8_t enableBodInt = 0;
    /* 0:2.2v,1:2.3v,2:2.4v....7:2.9v */
    uint8_t bodThreshold = 2;

    AON_Set_BOD_Config(enableBod, bodThreshold, enableBodInt);
}

static void __attribute__((unused)) system_bod_isr(int irq, void *arg)
{
    printf("BOD interrupt occurred!\n");
    while (1) {
        ;
    }
}

static void ATTR_CLOCK_SECTION __attribute__((noinline, unused)) system_clock_init(void)
{
    if (GLB_CORE_ID_AP == GLB_Get_Core_Type()) {
        /* wifipll/cpupll */
        GLB_Power_On_XTAL_And_PLL_CLK(GLB_XTAL_40M, GLB_PLL_WIFIPLL | GLB_PLL_CPUPLL);
        GLB_Set_MCU_System_CLK(GLB_MCU_SYS_CLK_CPUPLL_DIV1);
        HBN_Set_MCU_XCLK_Sel(HBN_MCU_XCLK_XTAL);
        GLB_Set_WL_MCU_System_CLK(GLB_WL_MCU_SYS_CLK_WIFIPLL_DIV2, 0, 1);
        GLB_Set_WL_XCLK_Sel(GLB_WL_MCU_XCLK_XTAL);
        /* RC32M=32M */
        AON_Set_RC32M_Speed_As_8M(0);

        CPU_Set_MTimer_CLK(ENABLE, BL_MTIMER_SOURCE_CLOCK_MCU_XCLK,
                           Clock_System_Clock_Get(BL_SYSTEM_CLOCK_XCLK) / 1000000 - 1);

        /* enable wifi clock */
        GLB_Set_WIFIPLL_Fine_Tune();
        GLB_PER_Clock_UnGate(GLB_AHB_CLOCK_WIFI_PHY | GLB_AHB_CLOCK_WIFI_MAC_PHY |
                             GLB_AHB_CLOCK_WIFI_PLATFORM);
    } else if (GLB_CORE_ID_NP == GLB_Get_Core_Type()) {
        CPU_Set_MTimer_CLK(ENABLE, BL_MTIMER_SOURCE_CLOCK_MCU_XCLK,
                           Clock_System_Clock_Get(BL_SYSTEM_CLOCK_WL_XCLK) / 1000000 - 1);
    }
}

enum bflb_rtc_32k_clk_type board_get_rtc_32k_clk_type(void)
{
    return BFLB_RTC_32K_CLK_RC;
}

#ifndef CONFIG_LPAPP
static void __attribute__((unused)) peripheral_clock_init(void)
{
    if (GLB_CORE_ID_AP == GLB_Get_Core_Type()) {
        PERIPHERAL_CLOCK_ADC_DAC_ENABLE();
        PERIPHERAL_CLOCK_SEC_ENABLE();
        PERIPHERAL_CLOCK_DMA0_ENABLE();
        PERIPHERAL_CLOCK_UART0_ENABLE();
        PERIPHERAL_CLOCK_UART1_ENABLE();
        PERIPHERAL_CLOCK_SPI0_2_ENABLE();
        PERIPHERAL_CLOCK_SPI3_ENABLE();
        PERIPHERAL_CLOCK_I2C0_ENABLE();
        PERIPHERAL_CLOCK_PWM0_ENABLE();
        PERIPHERAL_CLOCK_TIMER0_1_WDG_ENABLE();
        PERIPHERAL_CLOCK_IR_ENABLE();
        PERIPHERAL_CLOCK_I2S_ENABLE();
        PERIPHERAL_CLOCK_USB_ENABLE();
        PERIPHERAL_CLOCK_CAN_ENABLE();
        PERIPHERAL_CLOCK_CKS_ENABLE();

        GLB_Set_UART_CLK(ENABLE, HBN_UART_CLK_XCLK, 0);

        GLB_Set_SPI0_2_CLK(ENABLE, GLB_SPI_CLK_WIFIPLL_160M, 0);
        GLB_Set_SPI3_CLK(ENABLE, GLB_SPI3_CLK_WIFIPLL_160M, 0);
        GLB_Set_DBI_CLK(ENABLE, GLB_DBI_CLK_MCU_MUXPLL_160M, 0);
        GLB_Set_I2C_CLK(ENABLE, GLB_I2C_CLK_XCLK, 0);
        GLB_Set_ADC_CLK(ENABLE, GLB_ADC_CLK_XCLK, 1);
        GLB_Set_DIG_CLK_Sel(GLB_DIG_CLK_XCLK);
        GLB_Set_DIG_512K_CLK(ENABLE, ENABLE, 0x4E);
        GLB_Set_PWM1_IO_Sel(GLB_PWM1_IO_SINGLE_END);
        GLB_Set_IR_CLK(ENABLE, GLB_IR_CLK_SRC_XCLK, bflb_clk_get_system_clock(BFLB_SYSTEM_XCLK) / 2000000 - 1);
        GLB_Set_CAM_REF_CLK(ENABLE, GLB_CAM_REF_CLK_WIFIPLL_96M, 3);
        GLB_Set_CAM_CLK(ENABLE, GLB_CAM_CLK_BCLK, 0);
        GLB_Set_Display_CLK(ENABLE, GLB_DP_CLK_WIFIPLL_96M, 3);
        GLB_Set_Audio_AUTO_CLK(DISABLE);
        // GLB_Set_Audio_ADC_CLK(ENABLE, 2);
        GLB_Set_PKA_CLK_Sel(GLB_PKA_CLK_WIFIPLL_320M);
        GLB_Swap_MCU_SPI_0_MOSI_With_MISO(0);
        GLB_Swap_MCU_SPI_1_MOSI_With_MISO(0);
    }
}

#else

static void peripheral_clock_init_lp(void)
{
    uint32_t tmpVal = 0;

    /* clk gate,except DMA&CPU&UART0&SF&EMI&WIFI&EFUSE */
    tmpVal = 0;
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_M_CPU, 1); // ungate cpu
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_M_DMA, 1); // ungate dma
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_M_SEC, 1); // ungate sec
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_M_SDU, 1); // ungate sdu
    BL_WR_REG(GLB_BASE, GLB_CGEN_CFG0, tmpVal);

    tmpVal = 0;
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_RSVD0, 1);   // ungate dma and gpio set&clr register's bclk
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EF_CTRL, 1); // ungate ef_ctrl
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_SF_CTRL, 1); // ungate sf_ctrl
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_DMA, 1);     // ungate dma
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_UART0, 1);  // ungate uart0
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_UART1, 1);  // ungate uart1
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_SEC_ENG, 1); // ungate sev_eng

    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_UART2, 1); // ungate uart2
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_I2C1, 1); // ungate i2c1
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_DBI, 1); // ungate dbi
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_CKS, 1); // ungate cks
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_IR, 1); // ungate ir
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_TIMER, 1); // ungate timer
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_PWM, 1); // ungate pwm
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_I2C, 1); // ungate i2c
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_SPI, 1); // ungate spi
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_TZ, 1); // ungate tz
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_SEC_DBG, 1); // ungate sec_dbg
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_GPIP, 1); // ungate gpip
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_RF_TOP, 1); // ungate rf_top
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_RSVD12, 1); // ungate audio
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1A_RSVD11, 1); // ungate i2s
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_RSVD13, 1); // ungate sdu&usb

    BL_WR_REG(GLB_BASE, GLB_CGEN_CFG1, tmpVal);

    tmpVal = 0;
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S2_WIFI, 1);         // ungate wifi
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_EMI_MISC, 1); // ungate emi_misc

#ifdef CONFIG_BSP_SDH_SD
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_SDH, 1);      // ungate sdh for MSC after wakeup
#endif

    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_DMA2, 1); // ungate dma2
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_EMAC, 1); // ungate emac
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_SDH, 1); // ungate sdh
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_AUDIO, 1); // ungate audio
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_MIX2, 1); // ungate mix2
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_USB, 1); // ungate usb
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_PSRAM_CTRL, 1); // ungate psram_ctrl
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S1_EXT_PSRAM0_CTRL, 1); // ungate psram0_ctrl
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S3_M1542, 1); // ungate m1542
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S3_M154, 1); // ungate m154
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S3_BT_BLE2, 1); // ungate bt_ble2
    // tmpVal = BL_SET_REG_BITS_VAL(tmpVal, GLB_CGEN_S3_BT_BLE, 1); // ungate bt_ble

    BL_WR_REG(GLB_BASE, GLB_CGEN_CFG2, tmpVal);

    GLB_Set_UART_CLK(ENABLE, HBN_UART_CLK_XCLK, 0);

#ifdef CONFIG_BSP_USB
    tmpVal = BL_RD_REG(GLB_BASE, GLB_CGEN_CFG1);
    tmpVal = BL_SET_REG_BIT(tmpVal, GLB_CGEN_S1_RSVD13);
    BL_WR_REG(GLB_BASE, GLB_CGEN_CFG1, tmpVal);
    PERIPHERAL_CLOCK_USB_ENABLE();
#endif

    PERIPHERAL_CLOCK_ADC_DAC_ENABLE();
    GLB_Set_ADC_CLK(ENABLE, GLB_ADC_CLK_XCLK, 1);
}
#endif

#if defined(CONFIG_ANTI_ROLLBACK) && !defined(CONFIG_BOOT2)
extern const bflb_verinf_t app_ver;
uint8_t efuse_version = 0xFF;

static void bflb_check_anti_rollback(void)
{
    if (0 != bflb_get_app_version_from_efuse(&efuse_version)) {
        printf("error! can't read app version in efuse\r\n");
        while (1) {}
    } else {
        printf("app version in efuse is: %d\r\n", efuse_version);
    }

    if (app_ver.anti_rollback < efuse_version) {
        printf(
            "app version in application is: %d, less than app version in efuse, the application should not run up\r\n",
            app_ver.anti_rollback);
    } else {
        printf(
            "app version in application is: %d, not less than app version in efuse, the application should run up\r\n",
            app_ver.anti_rollback);
    }

    /* change app version in efuse to app_ver.anti_rollback, default is 0 */
    if (app_ver.anti_rollback > efuse_version) {
        bflb_set_app_version_to_efuse(
            app_ver
                .anti_rollback); //be attention! app version in efuse is incremental(from 0 to 128), and cannot be reduced forever
        printf("update app version in efuse to %d\r\n", app_ver.anti_rollback);

        /* check app version in efuse */
        if (0 != bflb_get_app_version_from_efuse(&efuse_version)) {
            printf("error! can't read app version in efuse\r\n");
            while (1) {}
        } else {
            printf("app version in efuse is: %d\r\n", efuse_version);
        }
    }
}
#endif

void bl_show_log(void)
{
    puts("\r\n");
    puts("  ____               __  __      _       _       _     \r\n");
    puts(" |  _ \\             / _|/ _|    | |     | |     | |    \r\n");
    puts(" | |_) | ___  _   _| |_| |_ __ _| | ___ | | __ _| |__  \r\n");
    puts(" |  _ < / _ \\| | | |  _|  _/ _` | |/ _ \\| |/ _` | '_ \\ \r\n");
    puts(" | |_) | (_) | |_| | | | || (_| | | (_) | | (_| | |_) |\r\n");
    puts(" |____/ \\___/ \\__,_|_| |_| \\__,_|_|\\___/|_|\\__,_|_.__/ \r\n");
    puts("\r\n");
    puts("Build:" BFLB_BUILD_TIME ", " BFLB_BUILD_DATE "\r\n");
    puts("Copyright (c) 2022 Bouffalolab team\r\n");
}

const char *bl_sys_version(const char ***ctx)
{
    extern uint8_t _version_info_section_start;
    extern uint8_t _version_info_section_end;
    const char **const version_section_start = (const char **)&_version_info_section_start;
    const char **const version_section_end = (const char **)&_version_info_section_end;
    const char *version_str;

    //init
    if (NULL == (*ctx)) {
        (*ctx) = version_section_start;
    }
    //check the end
    if (version_section_end == (*ctx)) {
        return NULL;
    }
    version_str = (**ctx);
    *ctx = (*ctx) + 1;
    return version_str;
}

void bl_show_component_version(void)
{
    const char *version_str;
    const char **ctx = NULL;
    bflb_verinf_t version = { 0 };

    puts("Version of used components:\r\n");
    while ((version_str = bl_sys_version(&ctx))) {
        puts("\tVersion: ");
        puts(version_str);
        puts("\r\n");
    }

#ifdef CONFIG_PM
    char *bl_lpfw_bin_get_version_str(void);
    char *lpfw_ver = bl_lpfw_bin_get_version_str();

    puts("\tVersion: component_version_lpfw: ");
    if (lpfw_ver) {
        puts(lpfw_ver);
    } else {
        puts("Not found (NULL)");
    }
    puts("\r\n");
#endif

    if (bflb_sf_ctrl_get_flash_image_offset(0, 0) <= 0x2000) {
        puts("\tBoot2 maybe not exist!\r\n");
    } else {
        puts("\tVersion: ");
        bflb_get_boot2_info_from_flash(&version);
        printf("component_version_boot2: %d.%d.%d\r\n", version.x, version.y, version.z);
    }
}

#ifdef CPU_AP
void bl_show_chipinfo(void)
{
    bflb_efuse_device_info_type device_info;
    bflb_efuse_get_device_info(&device_info);

    printf("======== chip info ========\r\n");
    printf("package          %s\r\n", device_info.package_name);
    printf("flash_info       %s\r\n", device_info.flash_info_name);
    printf("psram_info       %s\r\n", device_info.psram_info_name);
    printf("version          0x%x\r\n", (unsigned int)device_info.version);
}
#endif

void bflb_show_trim_info(void)
{
    struct bflb_device_s *efuse_dev;
    bflb_ef_ctrl_com_trim_t trim;
    const char *trim_list[] = {
        "auadc_gain_ext",
        "auadc_offset",
        "usb20",
        "dcdc12_vout",
        "rc32k",
        "rcal_iptat",
        "gpadc2_offset",
        "psram_trim",
        "ldo09",
        "ldo08",
        "ldo18",
        "rc32m",
        "tsen",
        "gpadc_gain",
        "gpadc_vref",
        "gpadc_offset",
        "gpadc2_gain",
        "gpadc2_vref",
        "rcal_icx",
        "auadc_gain_int"
    };

    efuse_dev = bflb_device_get_by_name("ef_ctrl");
    if (NULL == efuse_dev) {
        printf("efuse device driver not found!\r\n");
        while (1)
            ;
    }

    for (int i = 0; i < sizeof(trim_list) / sizeof(trim_list[0]); i++) {
        bflb_ef_ctrl_read_common_trim(NULL, (char*)trim_list[i], &trim, 1);
        if (trim.en) {
            if (trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
                printf("trim %s value=%d!\r\n", trim_list[i], trim.value);
            } else {
                printf("trim %s parity error!\r\n", trim_list[i]);
            }
        } else {
            printf("trim %s not done!\r\n", trim_list[i]);
        }
    }
}

#if defined(CONFIG_BSP_CONSOLE_USB_CDC)
/* USB console is initialized after interrupts are restored. */
#elif defined(CONFIG_CONSOLE_WO)
extern void bflb_wo_set_console(struct bflb_device_s *dev);
static void __attribute__((unused)) console_init()
{
    struct bflb_device_s *wo;

    wo = bflb_device_get_by_name("wo");
    bflb_wo_uart_init(wo, CONFIG_CONSOLE_UART_BAUDRATE, GPIO_PIN_11);
    bflb_wo_set_console(wo);
}

#else

extern void bflb_uart_set_console(struct bflb_device_s *dev);

static void __attribute__((unused)) console_init()
{
    struct bflb_device_s *uart;

#if defined(CPU_AP)
    board_ap_console_gpio_init();
#elif defined(CPU_NP)
    board_np_console_gpio_init();
#elif defined(CPU_LP)
    board_lp_console_gpio_init();
#endif

    struct bflb_uart_config_s cfg = { 0 };
    cfg.baudrate = CONFIG_CONSOLE_UART_BAUDRATE;
    cfg.data_bits = UART_DATA_BITS_8;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.parity = UART_PARITY_NONE;
    cfg.flow_ctrl = 0;
    cfg.tx_fifo_threshold = 7;
    cfg.rx_fifo_threshold = 7;

#if defined(CPU_AP)
    uart = bflb_device_get_by_name("uart0");
#elif defined(CPU_NP)
    uart = bflb_device_get_by_name("uart1");
#elif defined(CPU_LP)
    uart = bflb_device_get_by_name("uart3");
#endif

    bflb_uart_init(uart, &cfg);
    bflb_uart_set_console(uart);
}

#endif

#ifdef CONFIG_LPAPP
void board_recovery(void)
{
#ifdef CONF_PSRAM_RESTORE
    board_psram_x8_init();
#endif

    system_clock_init();
    peripheral_clock_init_lp();
    console_init();
}
#endif

void np_board_main(void)
{
    uint32_t cycle_delta = 0;
    uint32_t cycle_l = 0;
    uint32_t cycle_h = 0;

    /* set mtimer clock */
    CPU_Set_MTimer_CLK(ENABLE, BL_MTIMER_SOURCE_CLOCK_MCU_XCLK,
                       Clock_System_Clock_Get(BL_SYSTEM_CLOCK_WL_XCLK) / 1000000 - 1);

    printf("NP boot up\r\n");
    __WFI();
#if 0
#eut.dev_write_str(AON_DTEN_RC32M, 1)
#eut.dev_write(GLB_DBG_CFG0, 0x00004000)
#eut.dev_write(GLB_DBG_CFG1, 0x00004000)
#eut.dev_write(GLB_DBG_CFG2, 0x00004000)
#eut.dev_write(GLB_DBG_CFG3, 0x00004000)
#eut.dev_write(GLB_DBG_CFG4, 0x00000001)
#eut.dev_write(GLB_GPIO_CFG12, 0x00400f02)
#endif
    *(volatile uint32_t *)(0x2008F844) |= (1 << 27);
    *(volatile uint32_t *)(0x200002E0) = 0x00004000;
    *(volatile uint32_t *)(0x200002E4) = 0x00004000;
    *(volatile uint32_t *)(0x200002E8) = 0x00004000;
    *(volatile uint32_t *)(0x200002EC) = 0x00004000;
    *(volatile uint32_t *)(0x200002F0) = 0x00000001;
    *(volatile uint32_t *)(0x200008F4) = 0x00400f02;

    while (1) {
        *(volatile uint32_t *)(0x20010088) = 0x41;
        *(volatile uint32_t *)(0x20010088) = 0x41;
        printf("0x24001014(mtimer clock cfg):%08x\r\n", *(volatile uint32_t *)(0x24001014));
        printf("0x24000000(wl cpu clock cfg):%08x\r\n", *(volatile uint32_t *)(0x24000000));
        printf("0x24000004(wl cpu divid cfg):%08x\r\n", *(volatile uint32_t *)(0x24000004));
        printf("mtimer current counter:%lld\r\n", bflb_mtimer_get_time_us());
#if defined(CPU_LP)
        cycle_l = __get_MCYCLE();
        cycle_h = __get_MCYCLEH();
#else
        cycle_l = __RV_CSR_READ(CSR_MCYCLE);
        cycle_h = __RV_CSR_READ(CSR_MCYCLEH);
#endif

        printf("MCYCLE:%08x\r\n", cycle_l);
        printf("MCYCLEH:%08x\r\n", cycle_h);
        printf("Delata:%08x\r\n", cycle_l - cycle_delta);
        cycle_delta = cycle_l;
        printf("Core ID:%08x\r\n", GLB_Get_Core_Type());

        bflb_mtimer_delay_ms(100);
    }

    __WFI();
}

#ifdef CONFIG_HIGH_ISR_STACK
void bflb_wfa_init(void)
{
    extern void interrupt1_handler(void);
    bflb_irq_attach(MAC_INT_PROT_TRIGGER_IRQn, (irq_callback)interrupt1_handler, NULL);
    bflb_irq_enable(MAC_INT_PROT_TRIGGER_IRQn);
    bflb_irq_set_priority(MAC_INT_PROT_TRIGGER_IRQn, 2, 2);
}
#endif

void ram_heap_init(void)
{
    size_t heap_len;

    /* ram heap init */
    if (mem_manager_init() != 0) {
        __builtin_trap();
    }

    /* ocram heap init */
    heap_len = ((size_t)&__HeapLimit - (size_t)&__HeapBase);
    if (mm_register_heap(MM_HEAP_OCRAM_0, "OCRAM", MM_ALLOCATOR_TLSF, &__HeapBase, heap_len) == NULL) {
        printf("warning: OCRAM heap registration failed (%u bytes)\r\n", (unsigned int)heap_len);
    }

#if !defined(CPU_LP)
    /* This absolute linker symbol may be zero; retain the runtime check. */
    volatile uintptr_t wram_heap_len = (uintptr_t)&_heap_wifi_size;
    if (wram_heap_len != 0) {
        if (mm_register_heap(MM_HEAP_WRAM_0, "WRAM", MM_ALLOCATOR_TLSF, &_heap_wifi_start, wram_heap_len) == NULL) {
            printf("warning: WRAM heap registration failed (%u bytes)\r\n", (unsigned int)wram_heap_len);
        }
    }
#endif

#ifndef CPU_LP
#ifdef CONFIG_PSRAM
#if defined(CPU_AP)
    /* psram init */
    if (board_psram_x8_init() != SUCCESS) {
        puts("psram init fail !!!\r\n");
        __builtin_trap();
    }
#endif
#endif

    /* ram info dump */
    printf("dynamic memory init success\r\n"
           "  ocram heap size: %d Kbyte \r\n",
           ((size_t)&__HeapLimit - (size_t)&__HeapBase) / 1024);
#endif

}

#ifndef CPU_LP
/* Carries the original AP/NP IRQ boundary across its registered steps. */
static uintptr_t board_irq_flags;

static void board_sysinit_prepare(const void *arg)
{
    (void)arg;
    board_irq_flags = bflb_irq_save();
#if defined(CPU_AP) && !defined(CONFIG_BOARD_FLASH_INIT_SKIP)
    if (bflb_flash_init() != 0) {
        __builtin_trap();
    }
#ifndef CONFIG_BOARD_FLASH_LOW_SPEED
    board_set_flash_80m();
#endif
#endif
}
SYSINIT(board_prepare, SI_SUB_HW, SI_ORDER_FIRST, board_sysinit_prepare, NULL);
#endif

static void board_clock_init(const void *arg)
{
    (void)arg;
#ifdef CPU_LP
    CPU_Set_MTimer_CLK(ENABLE, BL_MTIMER_SOURCE_CLOCK_MCU_XCLK,
                       Clock_System_Clock_Get(BL_SYSTEM_CLOCK_MINI_XCLK) / 1000000 - 1);
#else
    system_clock_init();
#ifdef CPU_AP
    bflb_rtc_init(NULL, board_get_rtc_32k_clk_type());
#ifndef CONFIG_LPAPP
    peripheral_clock_init();
#else
    peripheral_clock_init_lp();
#endif
#else
    peripheral_clock_init();
#endif
#endif
}
SYSINIT(board_clock, SI_SUB_CLOCK, SI_ORDER_FIRST, board_clock_init, NULL);

static void board_irq_init(const void *arg)
{
    (void)arg;
    bflb_irq_initialize();
#if defined(CONFIG_WIFI6) && !defined(CPU_LP)
    extern void interrupt0_handler(void);
    bflb_irq_attach(WIFI_IRQn, (irq_callback)interrupt0_handler, NULL);
    bflb_irq_enable(WIFI_IRQn);
#endif
#if defined(CONFIG_HIGH_ISR_STACK) && defined(CPU_AP)
    bflb_wfa_init();
#endif
}
SYSINIT(board_irq, SI_SUB_INTR, SI_ORDER_FIRST, board_irq_init, NULL);

static void board_console_init(const void *arg)
{
    (void)arg;
#ifdef CPU_AP
    /* Release GPIO33 left by boot2 UART TX log to free UART SIG9. */
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");
    bflb_gpio_deinit(gpio, GPIO_PIN_33);
#endif
#ifndef CONFIG_BSP_CONSOLE_USB_CDC
    console_init();
#endif
#ifdef CPU_AP
    bflb_irq_attach(BOD_IRQn, system_bod_isr, NULL);
    bflb_irq_enable(BOD_IRQn);
    system_bod_init();
#endif
}
SYSINIT(board_console, SI_SUB_DRIVERS, SI_ORDER_FIRST, board_console_init, NULL);

static void board_heap_init(const void *arg)
{
    (void)arg;
    ram_heap_init();
#if !defined(CPU_LP) && (defined(CONFIG_PSRAM) || defined(CONFIG_PSRAM_XIP))
    ram_psram_heap_init();
#endif
    if (mm_heap_set_any_alloc_order(any_alloc_order, sizeof(any_alloc_order) / sizeof(any_alloc_order[0])) != 0) {
        __builtin_trap();
    }
    if (kfree_size(0) == 0) {
        puts("heap init failed: no usable memory\r\n");
        __builtin_trap();
    }
}
SYSINIT(board_heap, SI_SUB_DRIVERS, SI_ORDER_SECOND, board_heap_init, NULL);

static void board_services_init(const void *arg)
{
    (void)arg;
#ifndef CONFIG_BOARD_SHOW_LOG_DISABLE
    bl_show_log();
#endif
#ifdef CPU_AP
    uint32_t xtal_value = 0;
    bl_show_component_version();
    bflb_show_trim_info();
#if defined(CONFIG_ANTI_ROLLBACK) && !defined(CONFIG_BOOT2)
    bflb_check_anti_rollback();
#endif
    bl_show_chipinfo();
    bl_show_flashinfo();
    putreg32(0xffffffff, GLB_BASE + GLB_CGEN_CFG1_OFFSET);
    putreg32(0xffffffff, GLB_BASE + GLB_CGEN_CFG2_OFFSET);
#endif
    printf("uart  sig1:%08x, sig2:%08x\r\n", getreg32(GLB_BASE + GLB_UART_CFG1_OFFSET),
           getreg32(GLB_BASE + GLB_UART_CFG2_OFFSET));
    printf("clock gen1:%08x, gen2:%08x\r\n", getreg32(GLB_BASE + GLB_CGEN_CFG1_OFFSET),
           getreg32(GLB_BASE + GLB_CGEN_CFG2_OFFSET));
#ifdef CPU_AP
    HBN_Get_Xtal_Value(&xtal_value);
    printf("xtal:%dHz(%s)\r\n", xtal_value,
           ((getreg32(AON_BASE + AON_XTAL_CFG_OFFSET) >> 3) & 0x01) ? "oscillator" : "crystal");
#endif
    log_start();
#if defined(CPU_AP) && (defined(CONFIG_LUA) || defined(CONFIG_BFLB_LOG) || defined(CONFIG_FATFS))
    rtc = bflb_device_get_by_name("rtc");
#endif
#ifndef CPU_LP
    bflb_sec_mutex_init();
#endif
}
SYSINIT(board_services, SI_SUB_DRIVERS, SI_ORDER_THIRD, board_services_init, NULL);

#ifdef CPU_AP
static void board_secondary_init(const void *arg)
{
    (void)arg;
    /* MTD runs at DRIVERS/FOURTH before either secondary core is released. */
#ifdef CONFIG_DUALCORE_NP_ENABLE
    boot_up_np();
#endif
    boot_up_lp(0x10000);
}
SYSINIT(board_secondary, SI_SUB_DRIVERS, SI_ORDER_FIFTH, board_secondary_init, NULL);
#endif

static void board_sysinit_finish(const void *arg)
{
    (void)arg;
#ifndef CPU_LP
    bflb_irq_restore(board_irq_flags);
#endif
#ifdef CONFIG_BSP_CONSOLE_USB_CDC
    usb_console_init();
#endif
#if defined(CPU_AP) && !defined(CONFIG_BOARD_FLASH_INIT_SKIP) && !defined(CONFIG_BOARD_FLASH_LOW_SPEED)
    uint32_t flash_clock = bflb_clk_get_peripheral_clock(BFLB_DEVICE_TYPE_FLASH, 0);
    if (flash_clock < 80000000U) {
        printf("\033[1;31m[WARN] Flash clock did not reach 80 MHz (configured: %u MHz)\033[0m\r\n",
               (unsigned int)(flash_clock / 1000000U));
    }
#endif
#ifndef CPU_LP
    printf("board init done\r\n");
    printf("===========================\r\n");
#endif
}
#ifdef CPU_AP
SYSINIT(board_finish, SI_SUB_DRIVERS, SI_ORDER_MIDDLE, board_sysinit_finish, NULL);
#else
SYSINIT(board_finish, SI_SUB_DRIVERS, SI_ORDER_FOURTH, board_sysinit_finish, NULL);
#endif

#if IS_ENABLED(CONFIG_COMPAT_V2)
void board_init(void)
{
    printf("[W] deprecated: %s() is handled by SYSINIT, will be removed in Bouffalo SDK v3\r\n", __func__);
}

#endif /* IS_ENABLED(CONFIG_COMPAT_V2) */
#ifdef CONFIG_BFLB_LOG
__attribute__((weak)) uint64_t bflb_log_clock(void)
{
    return bflb_mtimer_get_time_us();
}

__attribute__((weak)) uint32_t bflb_log_time(void)
{
    return BFLB_RTC_TIME2SEC(bflb_rtc_get_time(rtc));
}

__attribute__((weak)) char *bflb_log_thread(void)
{
    return "";
}
#endif

#ifdef CONFIG_LUA
__attribute__((weak)) clock_t luaport_clock(void)
{
    return (clock_t)bflb_mtimer_get_time_us();
}

__attribute__((weak)) time_t luaport_time(time_t *seconds)
{
    time_t t = (time_t)BFLB_RTC_TIME2SEC(bflb_rtc_get_time(rtc));
    if (seconds != NULL) {
        *seconds = t;
    }

    return t;
}
#endif

#ifdef CONFIG_FATFS
#include "bflb_timestamp.h"
__attribute__((weak)) uint32_t get_fattime(void)
{
    bflb_timestamp_t tm;

    bflb_timestamp_utc2time(BFLB_RTC_TIME2SEC(bflb_rtc_get_time(rtc)), &tm);

    return ((uint32_t)(tm.year - 1980) << 25) /* Year 2015 */
           | ((uint32_t)tm.mon << 21)         /* Month 1 */
           | ((uint32_t)tm.mday << 16)        /* Mday 1 */
           | ((uint32_t)tm.hour << 11)        /* Hour 0 */
           | ((uint32_t)tm.min << 5)          /* Min 0 */
           | ((uint32_t)tm.sec >> 1);         /* Sec 0 */
}
#endif

#ifdef CONFIG_SHELL
#include "shell.h"
#if defined(CONFIG_IPC) && defined(CONFIG_RPMSG_SERVICE_MODE_MASTER)
#include "bflb_multi_core_sync.h"
#elif defined(CONFIG_IPC) && defined(CONFIG_RPMSG_SERVICE)
#include "flash_ops_rpmsg.h"
#endif

#ifdef CPU_AP
#include <stdlib.h>
#include "bl618dg_aon.h"

static void wdt_cmd(int argc, char **argv)
{
    /* Nominal SDK timeouts for consecutive codes starting at WDG_RESET_TIME_1MS9. */
    static const uint32_t timeout_presets_ms[] = {
        2, 4, 8, 16, 32, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000, 32000, 64000, 128000, 256000, 512000,
    };
    const unsigned long max_timeout_ms =
        timeout_presets_ms[sizeof(timeout_presets_ms) / sizeof(timeout_presets_ms[0]) - 1];
    char *end;
    unsigned long timeout_ms;
    size_t preset = 0;
    uintptr_t irq_state;

    if (argc == 2 && strcmp(argv[1], "feed") == 0) {
        irq_state = bflb_irq_save();
        bool enabled = BL_IS_REG_BIT_SET(BL_RD_REG(AON_BASE, AON_WDT), AON_CR_ANO_WDT_EN);
        if (enabled) {
            AON_Wdg_Kick();
        }
        bflb_irq_restore(irq_state);
        printf("AON WDT %s\r\n", enabled ? "fed" : "is disabled");
        return;
    }

    if (argc != 3 || strcmp(argv[1], "enable") != 0) {
        printf("Usage: wdt enable <timeout_ms> | wdt feed\r\n");
        return;
    }

    timeout_ms = strtoul(argv[2], &end, 10);
    if (argv[2][0] < '0' || argv[2][0] > '9' || *end != '\0' || timeout_ms == 0 || timeout_ms > max_timeout_ms) {
        printf("AON WDT timeout must be 1-%lu ms\r\n", max_timeout_ms);
        return;
    }

    while (timeout_presets_ms[preset] < timeout_ms) {
        preset++;
    }

    irq_state = bflb_irq_save();
    AON_Wdg_Stop();
    if (AON_Wdg_Init(WDG_RESET_TIME_1MS9 + preset) != SUCCESS) {
        bflb_irq_restore(irq_state);
        printf("Failed to configure AON WDT\r\n");
        return;
    }
    AON_Wdg_Start();
    AON_Wdg_Kick();
    bflb_irq_restore(irq_state);
    printf("AON WDT enabled, nominal timeout %lu ms\r\n", (unsigned long)timeout_presets_ms[preset]);
}
SHELL_CMD_EXPORT_ALIAS(wdt_cmd, wdt, enable or feed the AON watchdog);
#endif /* CPU_AP */

static void show_sys_version_cmd(int argc, char **argv)
{
    bl_show_component_version();
}
SHELL_CMD_EXPORT_ALIAS(show_sys_version_cmd, sysver, show sys version);

#if !defined(CPU_LP)
static void reopen_bootrom_log_cmd(int argc, char **argv)
{
    const uint32_t efuse_offset = 0x5c;
    const uint32_t log_mask = 1U << 6;
    struct bflb_device_s *dev = bflb_device_get_by_name("ef_ctrl");
    uint32_t value = 0;
    uintptr_t irq_state;

    if (dev == NULL) {
        printf("Cannot access the eFuse controller.\r\n");
        return;
    }
    printf("WARNING: Enabling BootROM UART log permanently programs eFuse and is IRREVERSIBLE.\r\n");
    if (argc != 2 || strcmp(argv[1], "--force") != 0) {
        printf("Usage: reopen_bootrom_log --force\r\n");
        return;
    }

    /* Protect the read/modify/write and verification sequence from local interrupts. */
    irq_state = bflb_irq_save();
    bflb_ef_ctrl_read_direct(dev, efuse_offset, &value, 1, 1);
    if (value & log_mask) {
        bflb_irq_restore(irq_state);
        printf("BootROM UART log is already enabled; nothing programmed.\r\n");
        return;
    }

    value |= log_mask;
    bflb_ef_ctrl_write_direct(dev, efuse_offset, &value, 1, 1);
    bflb_ef_ctrl_read_direct(dev, efuse_offset, &value, 1, 1);
    bflb_irq_restore(irq_state);

    if (!(value & log_mask)) {
        printf("ERROR: eFuse readback verification failed.\r\n");
        return;
    }
    printf("BootROM UART log enabled and verified. Reset to take effect.\r\n");
}
SHELL_CMD_EXPORT_ALIAS(reopen_bootrom_log_cmd, reopen_bootrom_log, permanently enable BootROM UART log);

extern int bl_sys_reset_por(void);

static void reboot_cmd(int argc, char **argv)
{
    HBN_Set_User_Boot_Config(0);
    if (argc > 1) {
        if (strcmp(argv[1], "uart") == 0) {
            HBN_Set_User_Boot_Config(1);
        }
    }
#if defined(CONFIG_IPC) && defined(CONFIG_RPMSG_SERVICE_MODE_MASTER)
    bflb_sys_reboot_mcs();
#else
#if defined(CONFIG_IPC) && defined(CONFIG_RPMSG_SERVICE)
    int ret = bflb_reboot_rpmsg();

    if (ret == 0) {
        arch_delay_ms(100);
        return;
    }
    printf("RPMsg reboot failed (%d), falling back to POR\r\n", ret);
#endif
    bl_sys_reset_por();
#endif
}
SHELL_CMD_EXPORT_ALIAS(reboot_cmd, reboot, reboot);

#define MFG_CONFIG_REG (0x2008F100)
#define MFG_CONFIG_VAL ("0mfg")

void mfg_config(void)
{
    union _reg_t {
        uint8_t byte[4];
        uint32_t word;
    } mfg = {
        .byte = MFG_CONFIG_VAL,
    };

    *(volatile uint32_t *)(MFG_CONFIG_REG) = mfg.word;
}

static void mfg_cmd(int argc, char **argv)
{
    mfg_config();
    bl_sys_reset_por();
}
SHELL_CMD_EXPORT_ALIAS(mfg_cmd, mfg, mfg);
#endif

#ifdef CONFIG_LPAPP
#include "bl_lp.h"

static void test_io_wakeup_status(uint8_t io_num)
{
    int wakeup_mode;

    wakeup_mode = bl_lp_wakeup_io_get_mode(io_num);

    if (wakeup_mode) {
        /* user can add app process logic */
#if 0
        if(io_num == WAKEUP_BUTTON){
            /* deal a button wakeup event */
        }else if(io_num == WAKEUP_FINGER_INPUT){
            /* deal fingerprint input wake up event */
        }else if(io_num == WAKEUP_USB_INPUT){
            /* deal USB plug in wake up event */
        }
#endif
        printf("GPIO %d wakeup: ", io_num);
        if (wakeup_mode == BL_LP_IO_WAKEUP_MODE_LOW) {
            printf("level low\r\n");
        } else if (wakeup_mode == BL_LP_IO_WAKEUP_MODE_HIGH) {
            printf("level high\r\n");
        } else if (wakeup_mode == BL_LP_IO_WAKEUP_MODE_FALLING) {
            printf("edge falling\r\n");
        } else if (wakeup_mode == BL_LP_IO_WAKEUP_MODE_RISING) {
            printf("edge rising\r\n");
        } else if (wakeup_mode == BL_LP_IO_WAKEUP_MODE_RISING_FALLING) {
            printf("edge falling and rising\r\n");
        } else {
            printf("unkown error: %d\r\n", wakeup_mode);
        }
    }
}

static void test_wakeup_io_callback(uint64_t wake_up_io_bits)
{
    printf("io wakeup bits 0x%llX\r\n", wake_up_io_bits);

    /* wakeup io status dump */
    for (uint8_t i = 0; i < BL_LP_WAKEUP_IO_MAX_NUM; i++) {
        test_io_wakeup_status(i);
    }
}

void cmd_io_test(char *buf, int len, int argc, char **argv)
{
    static lp_gpio_cfg_type lp_wake_io_cfg = {
        /* input enable, use @ref BL_LP_IO_INPUT_EN */
        .io_ie = 0,
        .io_pu = 0,
        .io_pd = 0,

        /* trigger mode */
        .io_0_7_trig_mode = PDS_GPIO_INT_SYNC_FALLING_EDGE,
        .io_8_15_trig_mode = PDS_GPIO_INT_SYNC_HIGH_LEVEL,
        .io_16_23_trig_mode = PDS_GPIO_INT_SYNC_RISING_FALLING_EDGE,
        .io_24_31_trig_mode = PDS_GPIO_INT_SYNC_RISING_EDGE,
        .io_32_39_trig_mode = PDS_GPIO_INT_SYNC_FALLING_EDGE,
        .io_40_47_trig_mode = PDS_GPIO_INT_SYNC_FALLING_EDGE,
        .io_48_52_trig_mode = PDS_GPIO_INT_SYNC_FALLING_EDGE,

        /* wake up unmask */
        .io_wakeup_unmask = 0,
    };

    /* wake up unmask */
    lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 0);  /* gpio 0 */
    lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 1);  /* gpio 1 */
    lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 10); /* gpio 10 */
    // lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 18); /* gpio 18 */
    // lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 19); /* gpio 19 */
    // lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 20); /* gpio 20 */
    lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 31); /* gpio 31 */
    lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 32); /* gpio 32 */
    // lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 33);     /* gpio 33 */
    // lp_wake_io_cfg.io_wakeup_unmask |= ((uint64_t)1 << 34);     /* gpio 34 */

    lp_wake_io_cfg.io_ie = lp_wake_io_cfg.io_wakeup_unmask;
    lp_wake_io_cfg.io_pu |= ((uint64_t)1 << 0) | ((uint64_t)1 << 1) | ((uint64_t)1 << 32);
    lp_wake_io_cfg.io_pd |= ((uint64_t)1 << 10) | ((uint64_t)1 << 31);

    bl_lp_io_wakeup_cfg((void *)&lp_wake_io_cfg);

    /* register io wakeup callback */
    bl_lp_wakeup_io_int_register(test_wakeup_io_callback);
}

SHELL_CMD_EXPORT_ALIAS(cmd_io_test, io_test, cmd io_test);
#endif /* CONFIG_LPAPP */

#endif /* CONFIG_SHELL */

#endif /* __has_include("board_overlay.h") */
