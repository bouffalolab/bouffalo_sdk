# BL616CL 双屏板级配置

[English](README.md)

本配置复用 `bl616cldk` BSP，支持外接 GC9A01（240 × 240）和 ST7796（320 × 480）。指定 `CHIP=bl616cl`，将 `BOARD` 设为 `bl616cl_dual_display/<子目录>`。① 和 ② 对应双目模组的 CS1 和 CS2，屏 1 和屏 2 表示应用中的显示顺序。

| 子目录 | 屏 1 | 屏 2 |
| --- | --- | --- |
| [`GC9A01x2_SPI`](GC9A01x2_SPI/Kconfig.defconfig) | GC9A01 ① · SPI0 | GC9A01 ② · SPI0 |
| [`GC9A01_SPI_ST7796_SPI`](GC9A01_SPI_ST7796_SPI/Kconfig.defconfig) | GC9A01 ① · SPI0 | ST7796 · SPI1 |
| [`GC9A01_SPI_ST7796_DBI`](GC9A01_SPI_ST7796_DBI/Kconfig.defconfig) | GC9A01 ① · SPI0 | ST7796 · DBI |

## 接线

表内数字为 BL616CL 的 GPIO 编号。CS、RST 低有效，BL 高有效。断电后接线，按模组额定电压供电并共地。

| 模组和接口 | SCL / SCK | SDA / MOSI | D/C | CS | RST | BL |
| --- | --- | --- | --- | --- | --- | --- |
| GC9A01 ① · SPI0 | 17 | 15 | 20 | 16 | 21 | 4 |
| GC9A01 ② · SPI0 | 17 | 15 | 20 | 18 | 22 | 5 |
| ST7796 · SPI1 | 25 | 23 | 26 | 27 | 28 | 29 |
| ST7796 · DBI | 26 | 24 | 25 | 27 | 28 | 29 |

## 引脚与外设复用

- SPI0、SPI1 和四线 DBI Type C 均默认使用模式 0、40 MHz、RGB565。
- 两块 GC9A01 共用 SPI0 的时钟、数据和 D/C 信号，分别接 GPIO17、GPIO15、GPIO20。每块屏使用独立的 GPIO 片选。
- 搭配 ST7796 时，GC9A01 使用 SPI0，ST7796 使用独立的 SPI1 或 DBI。SPI1 与 DBI 的接线共用 GPIO25、GPIO26，按所选配置接其中一组。

## 使用注意事项

两种 ST7796 配置都关闭反色，GC9A01 沿用默认设置。若用双目模组搭配 ST7796，请将闲置圆屏的 CS2 保持高电平，BL2 保持低电平。
