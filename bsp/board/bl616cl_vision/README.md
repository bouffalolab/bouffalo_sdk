# BL616CL Vision

Select `CHIP=bl616cl BOARD=bl616cl_vision`.
This board reuses `bl616cldk` startup, Flash, PSRAM and linker setup.
Peripheral GPIO initialization is in `board_gpio_overlay.c`;
each panel's `Kconfig.defconfig` lists its data and timing GPIOs.

| Signal | GPIO |
|---|---|
| RGB888 R[7:0] / G[7:0] / B[7:0] | 7..0 / 18..11 / 27..20 |
| RGB565 R[7:3] / G[7:2] / B[7:3] | 7..3 / 18..13 / 27..23 |
| PCLK / DE / HSYNC / VSYNC | 28 / 29 / 30 / 31 |
| SPI SCK / CS / SDI | 1 / 19 / 21 |
| Display RESET / BOOT-SPDT | 12 / 36 |
| SDH CMD / CLK / DAT0 | 8 / 9 / 10 |
| I2C0 SDA / SCL | 11 / 20 |
| UART TX / RX | 34 / 35 |

Call `board_sdh_gpio_init()` or `board_i2c0_gpio_init()` before using the
corresponding peripheral. SDH uses a 1-bit bus.
I2C0 shares GPIO11/20 with the low RGB888 data bits.

For an application using the default display, choose the board matching the panel.

| `BOARD` | Panel |
|---|---|
| `bl616cl_vision/rgb_st7265_800x480` | ST7265, parallel RGB, 800×480 |
| `bl616cl_vision/rgb_st7701p_480x480` | ST7701P, 480×480 |
| `bl616cl_vision/srgb_nv3047_480x272` | NV3047, serial RGB, 480×272 |

Each board variant defaults to RGB565. Applications can select RGB888 or XRGB8888 with Kconfig.

Each variant inherits the common Vision board and uses its board pin setup.
For ST7701P, board startup sets GPIO36 high to select the SPI command port.
The board switches GPIO36 low to select RGB before scanout starts. When
scanout stops, the board releases the RGB pins and drives GPIO36 high.
For NV3047, the board drives HDIR (GPIO21) and VDIR (GPIO19) high before
scanout starts.
