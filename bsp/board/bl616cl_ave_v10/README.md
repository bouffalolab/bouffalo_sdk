# BL616CL AVE V10 board support

[简体中文](README_CN.md)

Build with `CHIP=bl616cl BOARD=bl616cl_ave_v10`. BL616CL is single-core, so
`CPU_ID` can be omitted. The AVE V10 BSP provides
board-specific GPIO configuration and inherits startup and platform support
from BL616CL DK.

The main controller is BL616CL (U2).

The default PSRAM size is 4 MiB.

- [AVE V10 schematic (revision A0, 5 pages)](BL616CL_ave_v10_2026_8_21.pdf)

## GPIO mapping

The table lists BL616CL GPIO numbers for the board wiring.

| Function | GPIO assignment |
| --- | --- |
| UART0 console | TX 34, RX 35 |
| LCD, 8-bit DBI Type B | CS 0, WR 2, D/C 36, D0–D7 12–19 |
| Camera MCLK | 3, CLKOUT3 |
| DVP synchronization | PCLK 21, HSYNC 22, VSYNC 23 |
| DVP data | D0–D3 26–29, D4–D5 24–25, D6–D7 30–31 |
| Ethernet RMII / MDIO | MDIO 23, MDC 24, TX_EN 25, TXD1 26, TXD0 27, REF_CLK 28, RXD1 29, RXD0 30, RX_DV 31 |
| I2C0 | SDA 11, SCL 20 |
| Audio I2S | BCLK 4, FS 5, DI 6, DO 7 |
| Audio MCLK | 1, CLKOUT1 |
| BOOT / LCD D/C | 36 |
| Native USB | DP 32, DM 33 |
| microSD, 1-bit SDH | CMD 8, CLK 9, DAT0 10 |

### Pinmux by GPIO number

| GPIO | Schematic signal | Board use |
| --- | --- | --- |
| 0 | `DBI_CSn` | U10 LCD chip select, active low |
| 1 | `I2S_MCLK` | Audio codec master clock |
| 2 | `DBI_WRn` | U10 LCD write strobe, active low |
| 3 | `DVP_MCLK3` | Camera master clock |
| 4 | `I2S_BCLK` | Audio bit clock |
| 5 | `I2S_FS` | Audio frame sync |
| 6 | `I2S_DI` | Audio data from ES8388 to BL616CL |
| 7 | `I2S_DO` | Audio data from BL616CL to ES8388 |
| 8 | `SDIO_CMD` | microSD command |
| 9 | `SDIO_CLK` | microSD clock |
| 10 | `SDIO_DATA0` | microSD data bit 0 |
| 11 | `I2C_SDA0` | Shared I2C0 data |
| 12 | `DBI_DB0` | U10 LCD data bit 0 |
| 13 | `DBI_DB1` | U10 LCD data bit 1 |
| 14 | `DBI_DB2` | U10 LCD data bit 2 |
| 15 | `DBI_DB3` | U10 LCD data bit 3 |
| 16 | `DBI_DB4` | U10 LCD data bit 4 |
| 17 | `DBI_DB5` | U10 LCD data bit 5 |
| 18 | `DBI_DB6` | U10 LCD data bit 6 |
| 19 | `DBI_DB7` | U10 LCD data bit 7 |
| 20 | `I2C_SCL0` | Shared I2C0 clock |
| 21 | `DVP_CLK` | Camera pixel clock |
| 22 | `DVP_HSYNC` | Camera horizontal sync |
| 23 | `GPIO23` | `DVP_VSYNC` / `RMII_MDIO` |
| 24 | `GPIO24` | `DVP_DAT4` / `RMII_MDC` |
| 25 | `GPIO25` | `DVP_DAT5` / `RMII_TX_EN` |
| 26 | `GPIO26` | `DVP_DAT0` / `RMII_TXD1` |
| 27 | `GPIO27` | `DVP_DAT1` / `RMII_TXD0` |
| 28 | `GPIO28` | `DVP_DAT2` / `RMII_REF_CLK` |
| 29 | `GPIO29` | `DVP_DAT3` / `RMII_RXD1` |
| 30 | `GPIO30` | `DVP_DAT6` / `RMII_RXD0` |
| 31 | `GPIO31` | `DVP_DAT7` / `RMII_RX_DV` |
| 32 | `USB_DP` | Native USB D+ on USBC1 |
| 33 | `USB_DM` | Native USB D− on USBC1 |
| 34 | `UART_TX` | BL616CL UART0 TX |
| 35 | `UART_RX` | BL616CL UART0 RX |
| 36 | `BOOT/DBI_DCn` | Boot strap at reset / U10 LCD data-command select |

## Peripheral hardware

| Peripheral | Board hardware or interface |
| --- | --- |
| Debug serial | USBC2 connects to the CH343P USB-to-UART bridge. CN2 also exposes the UART signals. |
| Camera | FPC1 provides an 8-bit DVP bus, I2C0 and MCLK. An RC circuit controls camera reset. |
| Display | U10 provides an 8080-style 8-bit DBI bus with CS, WR and D/C. The bus is write-only. U10 also carries I2C0 and power. |
| Audio | ES8388 codec on I2S and I2C0, IMA2718T421 microphone, NS4150B speaker amplifier and U7 speaker connector. |
| Ethernet | RTL8201F PHY on RMII and HY951180A RJ45 connector (RJ2). |
| Storage | TF-01A microSD socket wired for 1-bit operation (CMD, CLK and DAT0). |
| Power indicator | LED1 is wired to the 3.3 V rail. |

When choosing another camera or panel, check the connector pinout, supply and
signal voltages, and the SDK driver and initialization settings for that model.

## Application configuration

Enable the options you need in the application's `defconfig`.

| Feature | Options |
| --- | --- |
| DVP camera | `CONFIG_BSP_IMAGE_SENSOR=y` |
| Display framework | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| Audio codec (ES8388) | `CONFIG_BSP_AUDIO_CODEC=y` |
| Audio player | `CONFIG_FREERTOS=y`, `CONFIG_BSP_AUDIO_CODEC=y`, `CONFIG_MULTIMEDIA=y`, `CONFIG_BSP_AUDIO_PLAYER=y` |
| Ethernet PHY | `CONFIG_BSP_ETH_PHY=y` |
| SD card | `CONFIG_BSP_SDH_SD=y` |
| FatFs on SD card | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

## Pin multiplexing

- **DVP and RMII.** GPIO23–31 go through TPI3A412ZHEX analog switches controlled by H1
  (`STATUS_SW`). DVP and RMII are mutually exclusive. The BSP configures
  the SoC pin functions and H1 selects the physical route.
- **Shared I2C0.** I2C0 on GPIO11 and GPIO20 is shared by the camera, ES8388 and U10.
  Check device addresses and signal levels when attaching another device.
- **BOOT and LCD D/C.** GPIO36 selects the boot mode at reset and serves as the LCD D/C output
  at runtime. An attached display must leave the boot strap level under
  board control during reset.

## Usage notes

- **H1.** Short pins 1–2 for DVP or pins 2–3 for RMII.
- **H2.** With power off, short pins 1–2 for 1.2 V or pins 2–3 for 1.8 V according to the camera module's core supply requirement.
- **Manual download mode.** Hold SW1, tap SW2, then release SW1.
