# display / lvgl_v8

[English](README.md)

LVGL v8 演示使用公共 display 框架（`bsp/common/display`）的默认端点。
默认运行 benchmark；修改 `main.c` 中的演示调用即可切换演示。

## 配置

| `DEFCONFIG` | 显示屏 | 支持芯片 / 要求 |
|---|---|---|
| `defconfig`（默认） | 板级显示：AVE V10 ST7796 DBI、Sirius EK79007 DSI、BL616 DK SPI ILI9341 | DSI 需要 `bl618dg` |

显示屏和引脚默认配置由 `bsp/board/<board>` 中的板级实现提供。
未提供显示配置的板需根据实际连接的屏幕配置显示参数。
BL616CL DK 默认外接 SPI ILI9341，CS 使用 GPIO5，D/C 使用 GPIO16。
多核构建时应按实际硬件设置
`CONFIG_PSRAM_LENGTH`，并保证 AP/NP 的 RAM 和 PSRAM 分区配置一致。

## 编译

配置好 SDK 工具链后，在 `examples/display/lvgl_v8` 目录选择一条命令执行。
其他支持的芯片修改 `CHIP` / `BOARD`。

```sh
# 默认 SPI ILI9341
make CHIP=bl616 BOARD=bl616dk

# AVE V10 板级 ST7796 DBI 显示屏
make CHIP=bl616cl BOARD=bl616cl_ave_v10

# Sirius 板级 DSI EK79007 显示屏
make CHIP=bl618dg BOARD=bl618dg_sirius
```

切换配置、芯片或板时，清理旧构建或使用独立的绝对 `BUILD_DIR`：已有的 `generated/autoconfig.menuconfig` 优先于 defconfig。

## 烧录

完成编译后，连接烧录串口并进入下载模式；以下烧录默认 SPI BL616 构建，完成后复位开发板。

```sh
make flash CHIP=bl616 BOARD=bl616dk COMX=/dev/ttyACM0
```

其他配置沿用编译时的 `CHIP`、`BOARD` 及其他覆盖参数，并按实际串口修改 `COMX`。

## 旋转

GRAM 屏通过 `CONFIG_LVGL8_DISP_DEFAULT_SW_ROTATE=y` 启用软件旋转，
再调用 `lv_disp_set_rotation(NULL, LV_DISP_ROT_90)`。
VIDEO 屏不支持旋转：LVGL v8 软件旋转与整屏刷新不兼容。

## 参考

更多细节见 [display 框架文档](../../../bsp/common/display/README_CN.md)。
