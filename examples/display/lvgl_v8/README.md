# display / lvgl_v8

[中文](README_CN.md)

LVGL v8 demos use the shared display framework's default endpoint (`bsp/common/display`).
The benchmark runs by default; change the demo call in `main.c` to select another demo.

## Configurations

| `DEFCONFIG` | Display | Supported chips / requirements |
|---|---|---|
| `defconfig` (default) | Board display: AVE V10 ST7796 DBI, Sirius EK79007 DSI, BL616 DK SPI ILI9341 | DSI requires `bl618dg` |

Display and pin defaults belong in the board implementation in `bsp/board/<board>`.
Boards without a display profile need display settings matching the connected panel.
BL616CL DK defaults to an external SPI ILI9341 with CS on GPIO5 and D/C on GPIO16.
For a multicore build, configure `CONFIG_PSRAM_LENGTH` for the actual hardware and use matching
AP/NP RAM and PSRAM partitions.

## Compile

Set up the SDK toolchain, then run one command in `examples/display/lvgl_v8`.
For other supported chips, change `CHIP` / `BOARD`.

```sh
# Default SPI ILI9341
make CHIP=bl616 BOARD=bl616dk

# AVE V10 board's ST7796 DBI display
make CHIP=bl616cl BOARD=bl616cl_ave_v10

# Sirius board's DSI EK79007 display
make CHIP=bl618dg BOARD=bl618dg_sirius
```

When switching configurations, chips or boards, clean the previous build or use a separate absolute `BUILD_DIR`: saved `generated/autoconfig.menuconfig` takes precedence over defconfig.

## Flash

After compiling, connect the programming UART and enter download mode; flash the default SPI BL616 build below, then reset the board.

```sh
make flash CHIP=bl616 BOARD=bl616dk COMX=/dev/ttyACM0
```

For another configuration, reuse its build-time `CHIP`, `BOARD` and any other overrides, and adjust `COMX` to the actual port.

## Rotation

For GRAM displays, enable `CONFIG_LVGL8_DISP_DEFAULT_SW_ROTATE=y` for software rotation,
then call `lv_disp_set_rotation(NULL, LV_DISP_ROT_90)`.
VIDEO displays do not support rotation; LVGL v8 software rotation is incompatible with full refresh.

## Reference

See the [display framework documentation](../../../bsp/common/display/README.md) for further details.
