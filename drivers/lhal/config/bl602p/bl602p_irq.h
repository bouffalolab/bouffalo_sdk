#ifndef __BL602P_IRQ_H
#define __BL602P_IRQ_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define BL602P_IRQ_NUM_BASE       16

#define BL602P_IRQ_SSOFT          1
#define BL602P_IRQ_MSOFT          3
#define BL602P_IRQ_STIME          5
#define BL602P_IRQ_MTIME          7
#define BL602P_IRQ_SEXT           9
#define BL602P_IRQ_MEXT           11
#define BL602P_IRQ_CLIC_SOFT_PEND 12
#if (__riscv_xlen == 64)
#define BL602P_IRQ_HPM_OVF 17
#endif

#define BL602P_IRQ_BMX_MCU_BUS_ERR                   (BL602P_IRQ_NUM_BASE + 0)
#define BL602P_IRQ_BMX_MCU_TO                        (BL602P_IRQ_NUM_BASE + 1)
#define BL602P_IRQ_DBI                               (BL602P_IRQ_NUM_BASE + 2)
#define BL602P_IRQ_SDU_SOFT_RST                      (BL602P_IRQ_NUM_BASE + 3)
#define BL602P_IRQ_AUDAC                             (BL602P_IRQ_NUM_BASE + 4)
#define BL602P_IRQ_RF_TOP_INT0                       (BL602P_IRQ_NUM_BASE + 5)
#define BL602P_IRQ_RF_TOP_INT1                       (BL602P_IRQ_NUM_BASE + 6)
#define BL602P_IRQ_SDIO                              (BL602P_IRQ_NUM_BASE + 7)
#define BL602P_IRQ_WIFI_TBTT_SLEEP                   (BL602P_IRQ_NUM_BASE + 8)
#define BL602P_IRQ_SEC_ENG_ID1_SHA_AES_TRNG_PKA_GMAC (BL602P_IRQ_NUM_BASE + 9)
#define BL602P_IRQ_SEC_ENG_ID0_SHA_AES_TRNG_PKA_GMAC (BL602P_IRQ_NUM_BASE + 10)
#define BL602P_IRQ_SEC_ENG_ID1_CDET                  (BL602P_IRQ_NUM_BASE + 11)
#define BL602P_IRQ_SEC_ENG_ID0_CDET                  (BL602P_IRQ_NUM_BASE + 12)
#define BL602P_IRQ_SF_CTRL_ID1                       (BL602P_IRQ_NUM_BASE + 13)
#define BL602P_IRQ_SF_CTRL_ID0                       (BL602P_IRQ_NUM_BASE + 14)
#define BL602P_IRQ_DMA0_ALL                          (BL602P_IRQ_NUM_BASE + 15)
#define BL602P_IRQ_DVP2BUS_INT0                      (BL602P_IRQ_NUM_BASE + 16)
#define BL602P_IRQ_SDH                               (BL602P_IRQ_NUM_BASE + 17)
#define BL602P_IRQ_DVP2BUS_INT1                      (BL602P_IRQ_NUM_BASE + 18)
#define BL602P_IRQ_WIFI_TBTT_WAKEUP                  (BL602P_IRQ_NUM_BASE + 19)
#define BL602P_IRQ_TOUCH_V2                          (BL602P_IRQ_NUM_BASE + 20)
#define BL602P_IRQ_USB                               (BL602P_IRQ_NUM_BASE + 21)
#define BL602P_IRQ_AUADC                             (BL602P_IRQ_NUM_BASE + 22)
#define BL602P_IRQ_MJPEG                             (BL602P_IRQ_NUM_BASE + 23)
#define BL602P_IRQ_EMAC                              (BL602P_IRQ_NUM_BASE + 24)
#define BL602P_IRQ_GPADC_DMA                         (BL602P_IRQ_NUM_BASE + 25)
#define BL602P_IRQ_EFUSE                             (BL602P_IRQ_NUM_BASE + 26)
#define BL602P_IRQ_SPI0                              (BL602P_IRQ_NUM_BASE + 27)
#define BL602P_IRQ_UART0                             (BL602P_IRQ_NUM_BASE + 28)
#define BL602P_IRQ_UART1                             (BL602P_IRQ_NUM_BASE + 29)
#define BL602P_IRQ_RESERVED30                        (BL602P_IRQ_NUM_BASE + 30)
#define BL602P_IRQ_GPIO_DMA                          (BL602P_IRQ_NUM_BASE + 31)
#define BL602P_IRQ_I2C0                              (BL602P_IRQ_NUM_BASE + 32)
#define BL602P_IRQ_PWM                               (BL602P_IRQ_NUM_BASE + 33)
#define BL602P_IRQ_TIMER0                            (BL602P_IRQ_NUM_BASE + 36)
#define BL602P_IRQ_TIMER1                            (BL602P_IRQ_NUM_BASE + 37)
#define BL602P_IRQ_WDG                               (BL602P_IRQ_NUM_BASE + 38)
#define BL602P_IRQ_I2C1                              (BL602P_IRQ_NUM_BASE + 39)
#define BL602P_IRQ_I2S                               (BL602P_IRQ_NUM_BASE + 40)
#define BL602P_IRQ_ANA_OCP_OUT_TO_CPU_0              (BL602P_IRQ_NUM_BASE + 41)
#define BL602P_IRQ_ANA_OCP_OUT_TO_CPU_1              (BL602P_IRQ_NUM_BASE + 42)
#define BL602P_IRQ_XTAL_RDY_SCAN                     (BL602P_IRQ_NUM_BASE + 43)
#define BL602P_IRQ_GPIO_INT0                         (BL602P_IRQ_NUM_BASE + 44)
#define BL602P_IRQ_DM                                (BL602P_IRQ_NUM_BASE + 45)
#define BL602P_IRQ_BT                                (BL602P_IRQ_NUM_BASE + 46)
#define BL602P_IRQ_UART2                             (BL602P_IRQ_NUM_BASE + 47)
#define BL602P_IRQ_SPI1                              (BL602P_IRQ_NUM_BASE + 48)
#define BL602P_IRQ_MJDEC                             (BL602P_IRQ_NUM_BASE + 49)
#define BL602P_IRQ_PDS_WAKEUP                        (BL602P_IRQ_NUM_BASE + 50)
#define BL602P_IRQ_HBN_OUT0                          (BL602P_IRQ_NUM_BASE + 51)
#define BL602P_IRQ_HBN_OUT1                          (BL602P_IRQ_NUM_BASE + 52)
#define BL602P_IRQ_BOD                               (BL602P_IRQ_NUM_BASE + 53)
#define BL602P_IRQ_WIFI                              (BL602P_IRQ_NUM_BASE + 54)
#define BL602P_IRQ_BZ_PHY_INT                        (BL602P_IRQ_NUM_BASE + 55)
#define BL602P_IRQ_BLE                               (BL602P_IRQ_NUM_BASE + 56)
#define BL602P_IRQ_MAC_INT_TIMER                     (BL602P_IRQ_NUM_BASE + 57)
#define BL602P_IRQ_MAC_INT_MISC                      (BL602P_IRQ_NUM_BASE + 58)
#define BL602P_IRQ_MAC_INT_RX_TRIGGER                (BL602P_IRQ_NUM_BASE + 59)
#define BL602P_IRQ_MAC_INT_TX_TRIGGER                (BL602P_IRQ_NUM_BASE + 60)
#define BL602P_IRQ_MAC_INT_GEN                       (BL602P_IRQ_NUM_BASE + 61)
#define BL602P_IRQ_MAC_INT_PROT_TRIGGER              (BL602P_IRQ_NUM_BASE + 62)
#define BL602P_IRQ_WIFI_IPC                          (BL602P_IRQ_NUM_BASE + 63)
#define BL602P_IRQ_EXP_PERI                          (BL602P_IRQ_NUM_BASE + 64)
#define BL602P_IRQ_LTMR_GPIO_LAT                     (BL602P_IRQ_NUM_BASE + 65)
#define BL602P_IRQ_WDT1                              (BL602P_IRQ_NUM_BASE + 66)

#endif
