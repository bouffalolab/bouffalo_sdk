# LVGL v9 dual-display benchmark

[简体中文](README_CN.md)

Display 1 starts first. Display 2 joins after 3 seconds. Each display has its own draw buffer and benchmark instance and keeps its own results page after all 16 scenes. The serial log tags first-frame times and summaries with `[display 1]` and `[display 2]`. FPS, render time and flush time are measured per display. The CPU column reports the shared LVGL timer handler's busy time as a percentage.

## Configurations

This example uses the shared display framework to drive two panels with onboard display memory (GRAM). Each panel can use SPI or four-wire DBI. The board configuration selected by `BOARD` specifies each panel, interface and pin assignment. All combinations use the same example `defconfig`.

| Chip | Board configuration |
| --- | --- |
| BL616CL | Choose shared SPI, two independent SPI controllers or SPI + DBI to match the [dual-display wiring](../../../bsp/board/bl616cl_dual_display/README.md). |
| BL618DG | To reuse this example, first configure both panels and their pins on the target board as described in [Using another dual-display board](#using-another-dual-display-board). |

## Compile

Set up the SDK toolchain and build in `examples/display/lvgl_v9_dual`. For BL616CL, choose the command that matches your wiring.

```sh
# Two GC9A01 panels share SPI0 with separate chip selects
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01x2_SPI

# GC9A01 on SPI0 and ST7796 on SPI1
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01_SPI_ST7796_SPI

# GC9A01 on SPI0 and ST7796 on four-wire DBI
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01_SPI_ST7796_DBI
```

For the BL618DG AP core, use `CHIP=bl618dg CPU_ID=ap` and set `BOARD` to the BL618DG board directory configured for both displays.

When switching chips or board configurations, clean the previous build or set `BUILD_DIR` to a separate absolute path for each configuration.

## Flash

After compiling, connect the programming UART and put the board in download mode. All three BL616CL configurations use the same flash command. Set `COMX` to the actual serial port.

```sh
make flash CHIP=bl616cl COMX=/dev/ttyACM0
```

`make flash` reads `flash_prog_cfg.ini` from the build directory. If you set `BUILD_DIR` when compiling, pass the same path when flashing. Reset the board after flashing.

## Using another dual-display board

In the board's `Kconfig.defconfig`, use `DUAL_DISPLAY_1_*` and `DUAL_DISPLAY_2_*` to select each module, interface, chip select, reset, backlight and rotation. Configure the pin mux in `board_gpio_overlay.c`. Both panels use `DUAL_DISPLAY_FORMAT` and `DUAL_DISPLAY_FREQ_HZ`.

For SPI, set `DUAL_DISPLAY_1_SPI_DEV` or `DUAL_DISPLAY_2_SPI_DEV` to the controller name. The example passes the name directly to the `.dev` field of `DISPLAY_SPI_BUS`. The [board Kconfig](../../../bsp/board/bl616cl_dual_display/Kconfig.defconfig) compares the device names to determine whether the panels share a controller. The [board GPIO header](../../../bsp/board/bl616cl_dual_display/board_gpio_overlay.h) specifies the D/C pin and GPIO setup and release functions for each SPI controller. For four-wire DBI, enable `DUAL_DISPLAY_1_DBI` or `DUAL_DISPLAY_2_DBI`.

[Display initialization](port/dual_display.c) allocates one bus and one DMA channel per controller. Matching SPI device names share clock, data and D/C with separate GPIO chip selects. Different SPI device names use separate signal lines. The [LVGL port](port/dual_lvgl.c) calls `display_get_info()` to read each resolution and pixel format before allocating draw buffers.
