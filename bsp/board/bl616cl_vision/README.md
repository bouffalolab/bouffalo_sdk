# BL616CL Vision board

[简体中文](README_CN.md)

## Board overview

Vision is a display expansion board for the BL616CL-DevKitCore. It provides a 40-pin display FPC connector, a constant-current backlight driver, a separate touch FPC connector, and a microSD slot. The DevKitCore schematic identifies the BL616CL module as BL-M61L-32S (U8). The chip package in the fitted module is pending confirmation.

Use `CHIP=bl616cl BOARD=bl616cl_vision` for the base board and select the matching board variant for a display application. BL616CL builds omit `CPU_ID`. The BSP reuses the `bl616cldk` startup, Flash, PSRAM, and linker setup. [Board GPIO setup](board_gpio_overlay.c)

[BL616CL Vision V1.0 40-pin expansion board schematic](BL616CL_Vision_V1.0_20261210.pdf)

## GPIO mapping

Directions are relative to the BL616CL. J1 pin numbers for color signals refer to the parallel RGB routing. The serial RGB panel uses GPIO0–7 on those same eight R0–R7 contacts.

| GPIO | Schematic signal | Board use |
| --- | --- | --- |
| 0 | `GPIO0` | R0 output, J1 pin 5 |
| 1 | `GPIO1`, `LCD_R1` | R1 output, J1 pin 6, or ST7701P command clock, J1 pin 39 |
| 2 | `GPIO2` | R2 output, J1 pin 7 |
| 3 | `GPIO3` | R3 output, J1 pin 8 |
| 4 | `GPIO4` | R4 output, J1 pin 9 |
| 5 | `GPIO5` | R5 output, J1 pin 10 |
| 6 | `GPIO6` | R6 output, J1 pin 11 |
| 7 | `GPIO7` | R7 output, J1 pin 12 |
| 8 | `GPIO8` | SDH command and response |
| 9 | `GPIO9` | SDH clock output |
| 10 | `GPIO10` | SDH data bit 0, bidirectional |
| 11 | `GPIO11`, `I2C_SDA_0` | G0 output, J1 pin 13, or I2C0 data, J3 pin 4 |
| 12 | `GPIO12`, `LCD_G1` | G1 output, J1 pin 14, or ST7701P reset, J1 pin 37, active low |
| 13 | `GPIO13` | G2 output, J1 pin 15 |
| 14 | `GPIO14` | G3 output, J1 pin 16 |
| 15 | `GPIO15` | G4 output, J1 pin 17 |
| 16 | `GPIO16` | G5 output, J1 pin 18 |
| 17 | `GPIO17` | G6 output, J1 pin 19 |
| 18 | `GPIO18` | G7 output, J1 pin 20 |
| 19 | `GPIO19` | ST7701P command CS on J1 pin 40, active low, or NV3047 VDIR on J1 pins 39/40 |
| 20 | `GPIO20`, `I2C_SCL_0` | B0 output, J1 pin 21, or I2C0 clock, J3 pin 3 |
| 21 | `GPIO21`, `LCD_B1` | B1 output, J1 pin 22, ST7701P command data on J1 pin 38, or NV3047 HDIR on J1 pins 37/38 |
| 22 | `GPIO22` | B2 output, J1 pin 23 |
| 23 | `GPIO23` | B3 output, J1 pin 24 |
| 24 | `GPIO24` | B4 output, J1 pin 25 |
| 25 | `GPIO25` | B5 output, J1 pin 26 |
| 26 | `GPIO26` | B6 output, J1 pin 27 |
| 27 | `GPIO27` | B7 output, J1 pin 28 |
| 28 | `GPIO28`, `LCD_PCLK` | Display pixel clock output, J1 pin 30 |
| 29 | `GPIO29`, `LCD_DE` | Display data enable output, J1 pin 34 |
| 30 | `GPIO30`, `LCD_HSYNC` | Display horizontal sync output, J1 pin 32 |
| 31 | `GPIO31`, `LCD_VSYNC` | Display vertical sync output, J1 pin 33 |
| 32 | `GPIO32/USB_DP` | DevKitCore USB D+ |
| 33 | `GPIO33/USB_DM` | DevKitCore USB D− |
| 34 | `GPIO34/UART_TX` | Default UART0 transmit for download and logs |
| 35 | `GPIO35/UART_RX` | Default UART0 receive for download and logs |
| 36 | `GPIO36` | DevKitCore BOOT strap and Vision display signal switch control |

## Peripheral hardware

| Peripheral | Hardware |
| --- | --- |
| Display | J1 (FPC-05FB-40PH20) supplies 3.3 V logic power on pin 4. Pins 31 and 35 are configured to match the panel. |
| Backlight | The SGM3732 (U3) uses the 5 V supply and drives J1 pin 1 (LEDK) and pin 2 (LEDA). R21/R22 set the current. R17 keeps the backlight enabled by default. |
| External touch | J3 is a 6-pin FPC connector. Pins 1–6 are 3.3 V, GND, I2C0 SCL, I2C0 SDA, NC, and RESET. Pin 6 shares the DevKitCore reset signal. |
| microSD | J2 (TF-01A) is a 3.3 V microSD slot on a 1-bit SDH bus. The card detect pin is unconnected. |
| Board-to-board | Vision CN1 mates with DevKitCore J19, and CN2 mates with J18. The DevKitCore supplies 3.3 V and 5 V through these connectors. |

## Application configuration

| Function | Configuration and initialization |
| --- | --- |
| Display | Enable `CONFIG_BSP_DISPLAY=y` and `CONFIG_DISPLAY_DEFAULT=y`. Select the matching `BOARD` below. |
| External touch | Call `board_i2c0_gpio_init()` before configuring `i2c0`. Select the driver and I2C address for the attached touch controller. |
| microSD | Enable `CONFIG_BSP_SDH_SD=y` and call `board_sdh_gpio_init()` before initializing the card. The BSP selects 1-bit SDH operation. |

| `BOARD` | Panel profile |
| --- | --- |
| `bl616cl_vision/rgb_st7265_800x480` | ST7265, 800 × 480 parallel RGB |
| `bl616cl_vision/rgb_st7701p_480x480` | ST7701P, 480 × 480 parallel RGB with a three-wire SPI command port |
| `bl616cl_vision/srgb_nv3047_480x272` | NV3047, 480 × 272 serial RGB (sRGB) |

The three display variants default to RGB565 and enable PSRAM for the display configuration. Select the framebuffer format with `DISPLAY_DEFAULT_VIDEO_FORMAT` in Kconfig. RGB888 uses three bytes per pixel and XRGB8888 uses four.

For direct use of the display API, initialize the device with `display_init(display_default_get())`. For LVGL v9, enable `CONFIG_LVGL9=y` and `CONFIG_LVGL9_PORT_DISP=y` and call `lv_port_disp_init()` after `lv_init()`. The LVGL port initializes the display device.

## Pin and peripheral sharing

- Close SW1 pins 1–4 to route GPIO11 and GPIO20 to J3 for external touch. Open SW1 to route them to the parallel RGB G0/B0 lines. External touch can run with RGB565, which uses R[7:3], G[7:2], and B[7:3]. For all 24 parallel RGB data lines, use the RGB routing.
- For ST7701P, GPIO36 starts high to route the SPI command signals. The BSP drives it low before pixel output starts and high when it releases the display pins. GPIO1, GPIO12, and GPIO21 return to their color-data roles when 24-bit output is selected.
- For NV3047, keep GPIO36 low during display output so GPIO1 reaches the data contact on J1. The BSP drives GPIO21 (HDIR) and GPIO19 (VDIR) high.

## Usage notes

- Power off before connecting a panel, changing SW1, or changing the resistor population. Match the J1 pinout, logic voltage, backlight current, and resistor population to the panel. The schematic includes the resistor options for each wiring mode. [Vision schematic](BL616CL_Vision_V1.0_20261210.pdf)
- Connect the PC to the DevKitCore J2 debug USB Type-C port. Use the CH347T UART for firmware downloads and logs.
