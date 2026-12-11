# BL618DG Sirius board support

[简体中文](README_CN.md)

Build with `CHIP=bl618dg BOARD=bl618dg_sirius`. Set `CPU_ID=ap` for the AP
image or `CPU_ID=np` for the NP image. Use the same `BOARD` for both images.
The Sirius BSP provides board-specific GPIO configuration and inherits startup
and platform support from BL618DG DK.

The main controller is BL618DG (U39).

The default PSRAM size is 16 MiB.

- [Sirius V1.2 board schematic (drawing revision V1.2, 8 pages)](BL618DG_sirius_v1.2_2026_11_29.pdf)

## GPIO mapping

The table lists BL618DG GPIO numbers for the board wiring.

| Function | GPIO assignment |
| --- | --- |
| AP UART0 console | TX 11, RX 42 |
| I2C0 | SDA 12, SCL 13 |
| CAN1 | RX 14, TX 15 |
| DVP data and synchronization | D0–D3 0–3, D4–D7 7–10, HSYNC 4, VSYNC 5, PCLK 6 |
| LCD and touch | Active-high backlight 20, DSI data 23–26, DSI clock 27/28, touch interrupt 19 |
| I2S | FS 29, DI 30, DO 31, BCLK 32 |
| Shared camera and codec MCLK | 48, CLKOUT0 |
| ADC keys and AuPWM | ADC0_CH3 18, AuPWM P 18 and N 19 |
| BOOT, WS2812 and optional reset | 33 |
| Native USB | DP 40, DM 41 |
| UART1 RS485 / I2C2 | RX or SDA 43, TX or SCL 44 |
| SD card, 1-bit | CMD 45, CLK 46, DAT0 47 |

### Pinmux by GPIO number

| GPIO | Schematic signal | Board use |
| --- | --- | --- |
| 0 | `CAM0_DATA0/WAKEUP_KEY` | DVP D0 |
| 1 | `CAM0_DATA1` | DVP D1 |
| 2 | `CAM0_DATA2` | DVP D2 |
| 3 | `CAM0_DATA3` | DVP D3 |
| 4 | `CAM0_HSYNC` | DVP horizontal sync |
| 5 | `CAM0_VSYNC` | DVP vertical sync |
| 6 | `CAM0_CLK` | DVP pixel clock |
| 7 | `CAM0_DATA4` | DVP D4 |
| 8 | `CAM0_DATA5` | DVP D5 |
| 9 | `CAM0_DATA6` | DVP D6 |
| 10 | `CAM0_DATA7` | DVP D7 |
| 11 | `UART0_TXD` | AP console TX |
| 12 | `I2C0_SDA` | Shared I2C0 data |
| 13 | `I2C0_SCL` | Shared I2C0 clock |
| 14 | `CAN1_RX` | CAN1 receive |
| 15 | `CAN1_TX` | CAN1 transmit |
| 16 | — | Connected through R39 to the U39 `RF_SWITCH` pin |
| 17 | `TYPEB_DBI_WRn` | Type-B DBI write strobe |
| 18 | `ADC_Key/AUPWM_P` | ADC0_CH3 buttons SW3–SW6 / AuPWM positive |
| 19 | `TOUCH_INT/AUPWM_N` | Touch interrupt / AuPWM negative |
| 20 | `TYPEB_DBI_DCn_BL` | Type-B DBI D/C / active-high DSI backlight |
| 21 | `TYPEB_DBI_DB0` | Type-B DBI D0 |
| 22 | `TYPEB_DBI_DB1` | Type-B DBI D1 |
| 23 | `DN0` | MIPI DSI DN0 |
| 24 | `DP0` | MIPI DSI DP0 |
| 25 | `DN1` | MIPI DSI DN1 |
| 26 | `DP1` | MIPI DSI DP1 |
| 27 | `CLKN` | MIPI DSI CLKN |
| 28 | `CLKP` | MIPI DSI CLKP |
| 29 | `I2S_FS` | I2S frame sync |
| 30 | `I2S_DI/I2S_RCLK_O` | I2S data into BL618DG in codec mode |
| 31 | `I2S_DO/I2S_RCLK_O` | I2S data out of BL618DG in codec mode |
| 32 | `I2S_BCLK` | I2S bit clock |
| 33 | `WS2812_DBI_TOUCH_RST` | BOOT at reset / WS2812 / optional reset through R132 |
| 34–39 | — | Unconnected on the board schematic |
| 40 | `USB_DP` | Native USB D+ |
| 41 | `USB_DM` | Native USB D− |
| 42 | `UART0_RXD` | AP console RX |
| 43 | `RS485_RX` | UART1 RX / I2C2 SDA alternate function |
| 44 | `RS485_TX` | UART1 TX / I2C2 SCL alternate function |
| 45 | `SDH_CMD/SDIO_CMD` | Card command |
| 46 | `SDH_CLK/SDIO_CLK` | Card clock |
| 47 | `SDH_DATA0/SDIO_DATA0` | Card data D0 (1-bit bus) |
| 48 | `I2S_CAM_MCLK0` | Shared camera and codec MCLK (CLKOUT0) |

## Peripheral hardware

| Peripheral | Board hardware or interface |
| --- | --- |
| Camera | 8-bit DVP, I2C0 and shared MCLK. The BSP includes capture settings for GC2145. |
| LCD and touch | Two-lane MIPI DSI with GPIO backlight control. The default Display profile is EK79007 1024×600. Touch uses I2C0 and GPIO19. |
| Audio | JY6311 DAC and JY6166 ADC on I2S and I2C0. The board also provides an AuPWM route, subject to resistor population. |
| Motion sensors | ICM-42688-P and BMM150 on I2C0. The SDK uses polling for these devices. |
| Debug USB | CH343P USB-to-UART bridge connected to AP UART0. |
| SD card | One-bit SDH/SDIO wiring with CMD, CLK and DAT0. |

For a replacement camera or display, check connector pinout, supply and signal levels, and SDK driver support for the specific module.

## Application configuration

Enable the options you need in the application's `defconfig`.

| Feature | Options |
| --- | --- |
| DVP camera | `CONFIG_BSP_IMAGE_SENSOR=y` |
| Display framework | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| Audio codec | `CONFIG_BSP_AUDIO_CODEC=y` |
| Audio player | `CONFIG_FREERTOS=y`, `CONFIG_BSP_AUDIO_CODEC=y`, `CONFIG_MULTIMEDIA=y`, `CONFIG_BSP_AUDIO_PLAYER=y` |
| SD card | `CONFIG_BSP_SDH_SD=y` |
| FatFs on SD card | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

## Pin multiplexing

- GPIO18/19 are shared by the ADC keys, touch interrupt, and AuPWM according to resistor population.
- GPIO48 provides the shared camera and audio MCLK. Use the board initialization functions to configure the DVP pins before outputting MCLK, including in audio-only applications. Stop audio and capture before reconfiguring the shared clock, then reinitialize capture.
- GPIO20 is shared by DSI backlight and DBI D/C. GPIO33 is sampled as BOOT at reset and can drive WS2812 at runtime.
- GPIO43/44 are shared by UART1 RS485 and I2C2. Selecting I2C2 leaves the RS485 circuitry connected.
- The camera, touch controller, motion sensors, and audio codec share I2C0.

## Usage notes

- With power off, set H2 for the camera core supply. Short pins 1–2 for 1.2 V or pins 2–3 for 1.8 V.
- If R132 is fitted, the display reset line shares GPIO33 with BOOT and WS2812.
- The SD card socket is wired for 1-bit operation. If using SDIO, ensure the driver stays in 1-bit mode.
