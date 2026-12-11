# BL618DG Orion board support

[简体中文](README_CN.md)

Build with `CHIP=bl618dg BOARD=bl618dg_orion`. Orion supports AP builds
only, so set `CPU_ID=ap`. The Orion BSP
provides board-specific GPIO and audio support and inherits startup
and platform support from BL618DG DK.

The main controller is BL618DG (U23).

The default PSRAM size is 16 MiB.

- [Orion schematic (V1.0, 3 pages)](BL618DG_orion_v1.0_2026_12_10.pdf)

## GPIO mapping

The table lists BL618DG GPIO numbers for the board wiring.

| Function | GPIO assignment |
| --- | --- |
| AP UART0 console | TX 11, RX 42 (QFN68) |
| LED / key | LED_CTRL 12, KEY 13 |
| LCD backlight driver control | 14, active high |
| Touch interrupt / reset | TP_INT 15, TP_RST 18 |
| LCD reset | 17, active low |
| Speaker amplifier enable | PA_CTRL 19, active high |
| I2C0 | SDA 20, SCL 21 |
| DVP data | D0–D3 0–3, D4–D7 7–10 |
| DVP synchronization | HSYNC 4, VSYNC 5, PCLK 6 |
| Camera MCLK | 22, CLKOUT2 |
| MIPI DSI, two data lanes | D0−/D0+ 23/24, D1−/D1+ 25/26, CLK−/CLK+ 27/28 |
| I2S0 | FS 29, DI 30, DO 31, BCLK 32 |
| BOOT / audio MCLK | 33, CLKOUT1 for audio |
| Native USB | DP 40, DM 41 |
| SD card, 4-bit SDH | DAT2 43, DAT3 44, CMD 45, CLK 46, DAT0 47, DAT1 48 |

### Pinmux by GPIO number

| GPIO | Schematic signal | Board use |
| --- | --- | --- |
| 0 | `DVP_D0` | Camera data input |
| 1 | `DVP_D1` | Camera data input |
| 2 | `DVP_D2` | Camera data input |
| 3 | `DVP_D3` | Camera data input |
| 4 | `DVP_HSYNC` | Camera horizontal sync |
| 5 | `DVP_VSYNC` | Camera vertical sync |
| 6 | `DVP_PCLK` | Camera pixel clock input |
| 7 | `DVP_D4` | Camera data input |
| 8 | `DVP_D5` | Camera data input |
| 9 | `DVP_D6` | Camera data input |
| 10 | `DVP_D7` | Camera data input |
| 11 | `DEBUG_TX` | AP UART0 transmit |
| 12 | `LED_CTRL` | LED control on LEDKEY pin 4 |
| 13 | `KEY` | Key signal on LEDKEY pin 3 |
| 14 | `BACKLIGHT` | LCD backlight control, active high |
| 15 | `TP_INT` | Touch interrupt |
| 16 | — | No board function documented |
| 17 | `LCD_RST` | LCD reset, active low |
| 18 | `TP_RST` | Touch reset |
| 19 | `PA_CTRL` | Speaker amplifier enable, active high |
| 20 | `I2C0_SDA` | Shared by the camera, audio codec, and touch controller |
| 21 | `I2C0_SCL` | Shared by the camera, audio codec, and touch controller |
| 22 | `DVP_MCLK` | Camera master clock output (CLKOUT2) |
| 23 | `DSI_DN0` | MIPI DSI D0− |
| 24 | `DSI_DP0` | MIPI DSI D0+ |
| 25 | `DSI_DN1` | MIPI DSI D1− |
| 26 | `DSI_DP1` | MIPI DSI D1+ |
| 27 | `DSI_DNCLK` | MIPI DSI CLK− |
| 28 | `DSI_DPCLK` | MIPI DSI CLK+ |
| 29 | `I2S_LRCK` | I2S0 frame sync (FS) |
| 30 | `I2S_SDOUT` | I2S0 data into BL618DG (DI) |
| 31 | `I2S_SDIN` | I2S0 data out of BL618DG (DO) |
| 32 | `I2S_BCLK` | I2S0 bit clock |
| 33 | `GPIO33/BOOT`, `I2S_MCLK` | Boot mode selection at reset, audio master clock output (CLKOUT1) at runtime |
| 34–39 | — | No board function documented |
| 40 | `GPIO40/USB_DP` | Native USB D+ |
| 41 | `GPIO41/USB_DM` | Native USB D− |
| 42 | `DEBUG_RX` | AP UART0 receive |
| 43 | `SD_DA2` | SDH DAT2 |
| 44 | `SD_DA3` | SDH DAT3 |
| 45 | `SD_CMD` | SDH CMD |
| 46 | `SD_CLK` | SDH CLK |
| 47 | `SD_DA0` | SDH DAT0 |
| 48 | `SD_DA1` | SDH DAT1 |
| 49–52 | — | No board function documented |

## Peripheral hardware

| Peripheral | Board interface or onboard device |
| --- | --- |
| Debug USB | CH347F (U8) on the DEBUG USB Type-C port |
| Camera | 24-pin CamFPC2 connector, 8-bit DVP0, I2C0 control, and MCLK |
| LCD | 30-pin FPC with two-lane MIPI DSI, LCD reset, and LEDA/LEDK backlight connections |
| Touch | I2C0 through the LCD FPC, with TP_INT and TP_RST |
| Audio | JY6311 DAC (U13) and JY6166 ADC (U7), selected by the SDK's JY6316 configuration. NS4150B (U14) drives SPK0 |
| SD card | CARD1 (TF-115-BCP9), 3.3 V |
| Power and backlight | TPS54202DDCR (U1) generates 3.3 V from 5 V. SGM3732YTN6G/TR (U11) supplies the LCD backlight |

When replacing the camera or panel, check the connector pinout, supply and signal voltages, and SDK support for that device.

## Application configuration

Enable the options you need in the application's `defconfig`.

| Feature | Options |
| --- | --- |
| DVP camera | `CONFIG_BSP_IMAGE_SENSOR=y` |
| Display framework | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| Legacy LCD | `CONFIG_BSP_LCD=y` |
| xcodec audio | `CONFIG_FREERTOS=y`, `CONFIG_XCODEC_IO=y` |
| SD card | `CONFIG_BSP_SDH_SD=y` |
| FatFs on SD card | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

For the Display framework, select the profile matching the connected DSI panel. For the legacy YDP395BT008-V1 panel, define `LCD_DSI_ST7102_YDP395BT008` in `lcd_conf_user.h` before including `board_lcd_config.h`. For other panels, select the matching driver. Enable one display framework per application.

## Pin multiplexing

- **BOOT and audio MCLK.** GPIO33 selects the boot mode during reset and carries I2S MCLK after the application initializes audio. Avoid toggling BOOT from the serial tool while audio is running. Follow the reset procedure below to start the application.
- **Shared I2C0.** The camera, audio codec, and touchscreen share I2C0. Each line has a 4.7 kΩ pull-up to 3.3 V. Serialize transfers when these peripherals are used by multiple tasks.

## Usage notes

- Connect microphones to MIC0 or MIC1 and the speaker across SPK+ and SPK− on SPK0.
- If the board stays in download mode after flashing, release the BOOT button. On the DEBUG serial port, use DTR to drive GPIO33/BOOT low, then use RTS to drive CHIP_EN low and back high.
