# LVGL v9 双屏 Benchmark

[English](README.md)

屏 1 先运行，3 秒后屏 2 加入。每屏使用独立的绘制缓冲和 Benchmark 实例，跑完 16 个场景后保留各自的成绩页。串口用 `[display 1]` 和 `[display 2]` 标识首帧时间和两份成绩。FPS、渲染时间和刷图时间按屏统计，CPU 列反映两屏共用的 LVGL 定时器处理忙碌率。

## 配置

本示例通过公共 display 框架驱动两块带显存（GRAM）的屏幕。每块屏可使用 SPI 或四线 DBI，屏幕型号、接口和引脚由 `BOARD` 指定的板级配置决定。不同组合共用示例的 `defconfig`。

| 芯片 | 板级配置 |
| --- | --- |
| BL616CL | 已提供共用 SPI、独立双 SPI 和 SPI + DBI 三种配置，详见[双屏板接线](../../../bsp/board/bl616cl_dual_display/README_CN.md)。 |
| BL618DG | 可复用本示例，需先为目标板添加双屏配置，详见[接入其他双屏板](#接入其他双屏板)。 |

## 编译

配置好 SDK 工具链后，在 `examples/display/lvgl_v9_dual` 目录编译。以下以 BL616CL 为例，按实际接线选择一条命令执行。

```sh
# 两块 GC9A01 共用 SPI0，分别使用独立的片选
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01x2_SPI

# GC9A01 使用 SPI0，ST7796 使用 SPI1
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01_SPI_ST7796_SPI

# GC9A01 使用 SPI0，ST7796 使用四线 DBI
make CHIP=bl616cl BOARD=bl616cl_dual_display/GC9A01_SPI_ST7796_DBI
```

在 BL618DG 的 AP 核上运行时，使用 `CHIP=bl618dg CPU_ID=ap`，并将 `BOARD` 设为已配置双屏的 BL618DG 板级目录。

切换芯片或板级配置时，清理旧构建或为每种配置指定独立的 `BUILD_DIR` 绝对路径。

## 烧录

编译完成后，连接烧录串口并让开发板进入下载模式。上述三种 BL616CL 配置使用相同的烧录命令，按实际串口修改 `COMX`。

```sh
make flash CHIP=bl616cl COMX=/dev/ttyACM0
```

`make flash` 从构建目录读取 `flash_prog_cfg.ini`。如果编译时指定了 `BUILD_DIR`，烧录时也要指定同一路径。烧录完成后复位开发板。

## 接入其他双屏板

板级的 `Kconfig.defconfig` 分别用 `DUAL_DISPLAY_1_*` 和 `DUAL_DISPLAY_2_*` 选择模组、接口、片选、复位、背光和旋转方向。`board_gpio_overlay.c` 负责引脚复用。两屏共用 `DUAL_DISPLAY_FORMAT` 和 `DUAL_DISPLAY_FREQ_HZ`。

SPI 屏用 `DUAL_DISPLAY_1_SPI_DEV` 或 `DUAL_DISPLAY_2_SPI_DEV` 指定设备名。示例将设备名直接传给 `DISPLAY_SPI_BUS` 的 `.dev`。[板级 Kconfig](../../../bsp/board/bl616cl_dual_display/Kconfig.defconfig) 根据设备名判断两屏是否共用控制器，[板级 GPIO 头文件](../../../bsp/board/bl616cl_dual_display/board_gpio_overlay.h) 为各路 SPI 指定 D/C 引脚和 GPIO 初始化、释放函数。DBI 屏用 `DUAL_DISPLAY_1_DBI` 或 `DUAL_DISPLAY_2_DBI` 选择四线接口。

[显示初始化](port/dual_display.c) 为每个控制器分配一条总线和一个 DMA 通道。两屏填写相同的 SPI 设备名时，共用时钟、数据和 D/C，使用独立的 GPIO 片选。填写不同的设备名时，两屏各用一组信号线。[LVGL 适配](port/dual_lvgl.c) 通过 `display_get_info()` 读取每屏的分辨率和像素格式，并分配绘制缓冲。
