# BL616CL Vision 板

[English](README.md)

## 板卡简介

Vision 是配合 BL616CL-DevKitCore 使用的显示扩展板，提供 40 针显示 FPC、恒流背光驱动、独立触摸 FPC 和 microSD 卡座。DevKitCore 原理图中，BL616CL 主控模组为 BL-M61L-32S（U8）。模组内实装芯片的封装待确认。

基础板级配置使用 `CHIP=bl616cl BOARD=bl616cl_vision`，显示应用选择与面板匹配的子板。BL616CL 构建省略 `CPU_ID`。BSP 复用 `bl616cldk` 的启动、Flash、PSRAM 初始化和链接配置。[板级 GPIO 配置](board_gpio_overlay.c)

[BL616CL Vision V1.0 40 针扩展板原理图](BL616CL_Vision_V1.0_20261210.pdf)

## GPIO 分配

输入和输出均以 BL616CL 为参照。表中的颜色线按 J1 的并行 RGB 接线标注。串行 RGB 屏在同一组 R0–R7 触点上使用 GPIO0–7。

| GPIO | 原理图信号名 | 板上用途 |
| --- | --- | --- |
| 0 | `GPIO0` | R0 输出，J1 第 5 脚 |
| 1 | `GPIO1`、`LCD_R1` | R1 输出，J1 第 6 脚，也可作 ST7701P 命令时钟，J1 第 39 脚 |
| 2 | `GPIO2` | R2 输出，J1 第 7 脚 |
| 3 | `GPIO3` | R3 输出，J1 第 8 脚 |
| 4 | `GPIO4` | R4 输出，J1 第 9 脚 |
| 5 | `GPIO5` | R5 输出，J1 第 10 脚 |
| 6 | `GPIO6` | R6 输出，J1 第 11 脚 |
| 7 | `GPIO7` | R7 输出，J1 第 12 脚 |
| 8 | `GPIO8` | SDH 命令和响应 |
| 9 | `GPIO9` | SDH 时钟输出 |
| 10 | `GPIO10` | SDH 数据位 0，双向 |
| 11 | `GPIO11`、`I2C_SDA_0` | G0 输出，J1 第 13 脚，也可作 I2C0 数据，J3 第 4 脚 |
| 12 | `GPIO12`、`LCD_G1` | G1 输出，J1 第 14 脚，也可作 ST7701P 复位，J1 第 37 脚，低有效 |
| 13 | `GPIO13` | G2 输出，J1 第 15 脚 |
| 14 | `GPIO14` | G3 输出，J1 第 16 脚 |
| 15 | `GPIO15` | G4 输出，J1 第 17 脚 |
| 16 | `GPIO16` | G5 输出，J1 第 18 脚 |
| 17 | `GPIO17` | G6 输出，J1 第 19 脚 |
| 18 | `GPIO18` | G7 输出，J1 第 20 脚 |
| 19 | `GPIO19` | ST7701P 命令片选，J1 第 40 脚，低有效。也可作 NV3047 的 VDIR，J1 第 39/40 脚。 |
| 20 | `GPIO20`、`I2C_SCL_0` | B0 输出，J1 第 21 脚，也可作 I2C0 时钟，J3 第 3 脚 |
| 21 | `GPIO21`、`LCD_B1` | B1 输出，J1 第 22 脚。也可作 ST7701P 命令数据（J1 第 38 脚）或 NV3047 的 HDIR（J1 第 37/38 脚）。 |
| 22 | `GPIO22` | B2 输出，J1 第 23 脚 |
| 23 | `GPIO23` | B3 输出，J1 第 24 脚 |
| 24 | `GPIO24` | B4 输出，J1 第 25 脚 |
| 25 | `GPIO25` | B5 输出，J1 第 26 脚 |
| 26 | `GPIO26` | B6 输出，J1 第 27 脚 |
| 27 | `GPIO27` | B7 输出，J1 第 28 脚 |
| 28 | `GPIO28`、`LCD_PCLK` | 显示像素时钟输出，J1 第 30 脚 |
| 29 | `GPIO29`、`LCD_DE` | 显示数据使能输出，J1 第 34 脚 |
| 30 | `GPIO30`、`LCD_HSYNC` | 显示行同步输出，J1 第 32 脚 |
| 31 | `GPIO31`、`LCD_VSYNC` | 显示场同步输出，J1 第 33 脚 |
| 32 | `GPIO32/USB_DP` | DevKitCore 主控 USB D+ |
| 33 | `GPIO33/USB_DM` | DevKitCore 主控 USB D− |
| 34 | `GPIO34/UART_TX` | 默认下载和日志串口 UART0 发送 |
| 35 | `GPIO35/UART_RX` | 默认下载和日志串口 UART0 接收 |
| 36 | `GPIO36` | DevKitCore 启动模式选择（BOOT），兼作 Vision 显示信号切换控制 |

## 外围器件

| 外设 | 器件和接口 |
| --- | --- |
| 显示 | J1（FPC-05FB-40PH20）第 4 脚提供 3.3 V 逻辑电源，第 31、35 脚按屏幕要求选配。 |
| 背光 | SGM3732（U3）由 5 V 供电，驱动 J1 第 1 脚 LEDK 和第 2 脚 LEDA。R21、R22 设置背光电流，R17 上拉使背光默认使能。 |
| 外接触摸 | J3 是 6 针 FPC，第 1 至第 6 脚依次为 3.3 V、GND、I2C0 SCL、I2C0 SDA、NC 和 RESET。第 6 脚与 DevKitCore 共用复位信号。 |
| microSD | J2（TF-01A）是 3.3 V microSD 卡座，使用单线 SDH，卡检测脚未连接。 |
| 板对板连接 | Vision 的 CN1 接 DevKitCore 的 J19，CN2 接 J18。DevKitCore 经板对板连接器提供 3.3 V 和 5 V。 |

## 应用工程配置

| 功能 | 配置和初始化 |
| --- | --- |
| 显示 | 启用 `CONFIG_BSP_DISPLAY=y` 和 `CONFIG_DISPLAY_DEFAULT=y`，选择下表中匹配的 `BOARD`。 |
| 外接触摸 | 配置 `i2c0` 前调用 `board_i2c0_gpio_init()`，按所接触摸控制器选择驱动和 I2C 地址。 |
| microSD | 启用 `CONFIG_BSP_SDH_SD=y`，初始化卡前调用 `board_sdh_gpio_init()`。BSP 已设为单线 SDH。 |

| `BOARD` | 面板配置 |
| --- | --- |
| `bl616cl_vision/rgb_st7265_800x480` | ST7265，800 × 480，并行 RGB |
| `bl616cl_vision/rgb_st7701p_480x480` | ST7701P，480 × 480，并行 RGB，使用三线 SPI 发送初始化命令 |
| `bl616cl_vision/srgb_nv3047_480x272` | NV3047，480 × 272，串行 RGB（sRGB） |

三个显示子板默认使用 RGB565，并在显示配置下启用 PSRAM。帧缓冲格式可通过 Kconfig 的 `DISPLAY_DEFAULT_VIDEO_FORMAT` 选择。RGB888 每像素占 3 字节，XRGB8888 每像素占 4 字节。

直接使用显示 API 时，调用 `display_init(display_default_get())` 初始化显示设备。使用 LVGL v9 时，启用 `CONFIG_LVGL9=y` 和 `CONFIG_LVGL9_PORT_DISP=y`，在 `lv_init()` 后调用 `lv_port_disp_init()`，由移植层初始化显示设备。

## 引脚与外设复用

- SW1 的第 1、4 脚闭合时，GPIO11、GPIO20 接到 J3 用于外接触摸。断开时，接到并行 RGB 的 G0、B0。RGB565 使用 R[7:3]、G[7:2]、B[7:3]，可与外接触摸同时使用。使用完整的 24 位并行 RGB 数据线时，SW1 需断开。
- ST7701P 初始化时 GPIO36 为高，选通 SPI 命令口。BSP 在开始输出像素前拉低 GPIO36，释放显示引脚时再拉高。使用 24 位并行输出时，GPIO1、GPIO12、GPIO21 在初始化后切换为颜色数据线。
- NV3047 显示期间 GPIO36 保持低电平，使 GPIO1 连到 J1 的数据触点。BSP 将 GPIO21（HDIR）和 GPIO19（VDIR）拉高。

## 使用注意事项

- 插拔屏幕排线、切换 SW1 或修改选装电阻前先断电。按面板要求核对 J1 针序、逻辑电压、背光电流和板上的电阻装配。各接线方式的选装表见原理图。[Vision 原理图](BL616CL_Vision_V1.0_20261210.pdf)
- 电脑连接到 DevKitCore 的 J2 调试 USB Type-C，通过 CH347T 对应的串口下载固件和查看日志。
