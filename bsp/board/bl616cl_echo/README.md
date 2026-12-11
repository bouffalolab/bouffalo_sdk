# BL616CL Echo board

[简体中文](README_CN.md)

## Board overview

Echo is a BL616CL expansion board with audio playback and capture, a DVP camera connector, a microSD slot and a header for an external DBI display. The schematic shows board-to-board connectors to the BL616CL host. The host module and chip package are unconfirmed.

Build a compatible application with `CHIP=bl616cl BOARD=bl616cl_echo`. No `CPU_ID` is required. The BSP reuses the `bl616cldk` startup, boot flash and PSRAM initialization, RF and linker setup. [Echo pin configuration](board_gpio_overlay.c)

[BL616CL Echo V1.0 schematic](BL616CL_Echo_V1.0_20261209.pdf)

## GPIO mapping

Input and output directions are relative to the BL616CL. The board-use column includes the BSP's DBI pin assignments for J2.

| GPIO | Signal | Board use |
| --- | --- | --- |
| 0 | `GPIO0` | LCD chip select on J2, active low |
| 1 | `IIS_MCLK` | Audio MCLK connection. The BSP leaves clock output disabled. |
| 2 | `GPIO2` | LCD write strobe on J2 |
| 3 | `DVP_MCLK` | Camera reference clock output |
| 4 | `IIS_SCLK` | Audio BCLK output |
| 5 | `IIS_LRCK` | Audio frame sync output |
| 6 | `IIS_SDO` | I2S data input from the audio converters |
| 7 | `IIS_SDI` | I2S playback data output to JY6311 |
| 8 | `CMD` | SDH command and response |
| 9 | `CLK` | SDH clock output |
| 10 | `DAT0` | SDH data bit 0 |
| 11 | `I2C_SDA` | I2C0 data for the camera and audio converters |
| 12 | `JTMS`, `AUDIO_PA_EN` | Audio amplifier enable, active high. LCD DB0 on J2. |
| 13 | `JTCK` | LCD DB1 on J2 |
| 14 | `GPIO14` | LCD DB2 on J2 |
| 15 | `GPIO15` | LCD DB3 on J2 |
| 16 | `GPIO16` | LCD DB4 on J2 |
| 17 | `GPIO17` | LCD DB5 on J2 |
| 18 | `JTDO` | LCD DB6 on J2 |
| 19 | `JTDI` | LCD DB7 on J2 |
| 20 | `I2C_SCL` | I2C0 clock for the camera and audio converters |
| 21 | `DVP_PCLK` | Camera pixel clock input |
| 22 | `DVP_HSYNC` | Camera horizontal sync input |
| 23 | `DVP_VSYNC` | Camera vertical sync input |
| 24 | `DVP_D4` | Camera data bit 4 |
| 25 | `DVP_D5` | Camera data bit 5 |
| 26 | `DVP_D0` | Camera data bit 0 |
| 27 | `DVP_D1` | Camera data bit 1 |
| 28 | `DVP_D2` | Camera data bit 2 |
| 29 | `DVP_D3` | Camera data bit 3 |
| 30 | `DVP_D6` | Camera data bit 6 |
| 31 | `DVP_D7` | Camera data bit 7 |
| 32 | `GPIO32` | USB D+ on the board-to-board connectors |
| 33 | `GPIO33` | USB D− on the board-to-board connectors |
| 34 | `TXD` (`UART0_TX`) | Console and programming UART transmit |
| 35 | `RXD` (`UART0_RX`) | Console and programming UART receive |
| 36 | `BOOT` | Boot mode selection at reset. LCD D/C on J2 during normal operation. |

## Peripheral hardware

| Peripheral | Hardware |
| --- | --- |
| Audio | JY6311 (U7, I2C `0x44`) drives the NS4150B speaker amplifier (U8, labeled NS4510B in the schematic). JY6166 (U4, I2C `0x60`) captures MIC1 and MIC2. The schematic also routes the amplifier output back to the JY6311 analog input. |
| Camera | J1 is a 24-pin, 0.5 mm pitch FPC connector for a GC0328 camera. It carries 8-bit DVP, I2C0 and MCLK, with 1.2 V and 2.8 V supply rails. |
| SD card | The 3.3 V microSD slot (J14) uses native 1-bit SDH. `DET` is unconnected in the schematic. |
| Display | J2 exposes the signals for an external 8-bit DBI Type B (8080) display. The SDK default panel is ST7796 (320 × 480). |

## Application configuration

Enable the components used by the application in `defconfig`. [Echo board defaults](Kconfig.defconfig)

| Function | Configuration and initialization |
| --- | --- |
| Audio playback and capture | Enable `CONFIG_FREERTOS=y`, `CONFIG_MULTIMEDIA=y`, `CONFIG_BSP_AUDIO_CODEC=y` and `CONFIG_BSP_AUDIO_PLAYER=y`. For capture, enable `CONFIG_WAVE_PLAYER_ENABLE_REC=y`. Call `wave_player_init()` with `i2s0`, `i2c0` and the board's capture masks. The player calls `board_i2s_codec_gpio_init()` for the external codec. |
| DVP camera | Enable `CONFIG_BSP_IMAGE_SENSOR=y`, call `board_dvp_gpio_init()` before sensor setup, and select the driver for the attached camera. |
| 1-bit SD card | Enable `CONFIG_BSP_SDH_SD=y` and call `board_sdh_gpio_init()` before card initialization. The BSP sets `CONFIG_SDH_BUS_WIDTH_1LINE=1`. For FatFs, also enable `CONFIG_FATFS=y` and `CONFIG_FATFS_SDH_SDCARD=y`, then call `fatfs_sdh_driver_register()` before mounting. |
| DBI display | Enable `CONFIG_BSP_DISPLAY=y` and `CONFIG_DISPLAY_DEFAULT=y`. Pass the device returned by `display_default_get()` to `display_init()`. For LVGL v9, enable `CONFIG_LVGL9=y` and `CONFIG_LVGL9_PORT_DISP=y` and call `lv_port_disp_init()` after `lv_init()`. Echo defaults to 8-bit DBI Type B, ST7796 and software CS on GPIO0. Configure panel reset and backlight if required by the module. |

The JY6316 SDK profile uses JY6311 and JY6166 with BCLK as the converter clock source. The player defaults to two playback PCM channels and a four-slot TDM bus. Slot0 carries the digital playback reference from JY6311 (`DAC_DI`), slot1 is unassigned, and slots 2 and 3 carry the JY6166 microphone inputs. The default MIC mask `0x08` selects slot3 and the reference mask `0x01` selects slot0. Capture frames still contain all four slots. The value in the unassigned slot is unspecified.

Legacy applications using `CONFIG_BSP_LCD=y` have `board_lcd_dbi_type_b_gpio_init()` for pinmux. Their LCD configuration must match the attached panel and Echo wiring.

## Pin and peripheral sharing

- LCD DB0 and the NS4150B `CTRL` input share GPIO12. Driving DB0 low can shut down the amplifier.
  - **RGB888 (SDK input format).** To share GPIO12, use it as DBI DB0 to send the LCD commands and parameters for each update. Once they have been sent, switch GPIO12 to amplifier `CTRL` and drive it high before sending pixels.
  - **RGB565 (default).** DB0 carries bits 8 and 0 of the 16-bit pixel. Holding DB0 at a fixed level can shift colors.
  - **Hardware isolation.** Remove R48 and use a separate pull-up resistor to 3.3 V on the U8 side to keep the amplifier enabled. With a 5 V amplifier supply, the minimum `CTRL` high input level is 1.7 V. Reserve GPIO12 for DBI and skip its configuration in audio initialization.
- GPIO12, GPIO13, GPIO18 and GPIO19 also carry JTAG signals. Using the DBI bus takes over these pins.
- GPIO36 doubles as BOOT and LCD D/C. Keep the intended BOOT level at host reset.
- The camera and audio converters share I2C0. Serialize transfers when multiple tasks use the bus.
- The available EMAC0 RMII/MDIO pinmux overlaps DVP on GPIO23–31. The schematic shows no onboard Ethernet PHY.

## Usage notes

- Use the host's UART0 for serial logs and firmware programming.
- Connect the speaker across `VOP` and `VON` at J3. The default amplifier supply shown in the schematic is 5 V via R50.
- Before connecting a camera or display, check its connector pinout and supply and signal voltages against the board. The default display configuration leaves panel reset and backlight GPIO control disabled.
