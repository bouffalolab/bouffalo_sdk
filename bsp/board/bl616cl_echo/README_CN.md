# BL616CL Echo 板

[English](README.md)

## 板卡简介

Echo 是 BL616CL 的扩展板，提供音频播放与采集、DVP 摄像头接口、microSD 卡座和外接 DBI 屏的排针。原理图通过板对板连接器接入 BL616CL 主控。核心板模组型号和主控封装待确认。

构建适用的应用时指定 `CHIP=bl616cl BOARD=bl616cl_echo`，无需 `CPU_ID`。BSP 复用 `bl616cldk` 的启动、启动 Flash 和 PSRAM 初始化、RF 及链接配置。[Echo 引脚配置](board_gpio_overlay.c)

[BL616CL Echo V1.0 原理图](BL616CL_Echo_V1.0_20261209.pdf)

## GPIO 分配

输入和输出均以 BL616CL 为参照。用途栏包含 BSP 为 J2 排针分配的 DBI 功能。

| GPIO | 信号 | 板上用途 |
| --- | --- | --- |
| 0 | `GPIO0` | J2 上的 LCD 片选，低有效 |
| 1 | `IIS_MCLK` | 音频 MCLK 连线，BSP 默认关闭时钟输出 |
| 2 | `GPIO2` | J2 上的 LCD 写选通 |
| 3 | `DVP_MCLK` | 摄像头参考时钟输出 |
| 4 | `IIS_SCLK` | 音频位时钟 BCLK 输出 |
| 5 | `IIS_LRCK` | 音频帧同步输出 |
| 6 | `IIS_SDO` | 从音频芯片接收 I2S 采集数据 |
| 7 | `IIS_SDI` | 向 JY6311 输出 I2S 播放数据 |
| 8 | `CMD` | SDH 命令和响应 |
| 9 | `CLK` | SDH 时钟输出 |
| 10 | `DAT0` | SDH 数据位 0 |
| 11 | `I2C_SDA` | 摄像头和音频芯片共用的 I2C0 数据线 |
| 12 | `JTMS`、`AUDIO_PA_EN` | 音频功放使能，高有效。也用作 J2 上的 LCD DB0。 |
| 13 | `JTCK` | J2 上的 LCD DB1 |
| 14 | `GPIO14` | J2 上的 LCD DB2 |
| 15 | `GPIO15` | J2 上的 LCD DB3 |
| 16 | `GPIO16` | J2 上的 LCD DB4 |
| 17 | `GPIO17` | J2 上的 LCD DB5 |
| 18 | `JTDO` | J2 上的 LCD DB6 |
| 19 | `JTDI` | J2 上的 LCD DB7 |
| 20 | `I2C_SCL` | 摄像头和音频芯片共用的 I2C0 时钟线 |
| 21 | `DVP_PCLK` | 摄像头像素时钟输入 |
| 22 | `DVP_HSYNC` | 摄像头行同步输入 |
| 23 | `DVP_VSYNC` | 摄像头帧同步输入 |
| 24 | `DVP_D4` | 摄像头数据位 4 |
| 25 | `DVP_D5` | 摄像头数据位 5 |
| 26 | `DVP_D0` | 摄像头数据位 0 |
| 27 | `DVP_D1` | 摄像头数据位 1 |
| 28 | `DVP_D2` | 摄像头数据位 2 |
| 29 | `DVP_D3` | 摄像头数据位 3 |
| 30 | `DVP_D6` | 摄像头数据位 6 |
| 31 | `DVP_D7` | 摄像头数据位 7 |
| 32 | `GPIO32` | 板对板连接器上的 USB D+ |
| 33 | `GPIO33` | 板对板连接器上的 USB D− |
| 34 | `TXD`（`UART0_TX`） | 日志及烧录串口发送 |
| 35 | `RXD`（`UART0_RX`） | 日志及烧录串口接收 |
| 36 | `BOOT` | 主控复位时选择启动模式，正常运行时用作 J2 上的 LCD D/C |

## 外围器件

| 外设 | 器件和接口 |
| --- | --- |
| 音频 | JY6311（U7，I2C 地址 `0x44`）驱动 NS4150B 扬声器功放（U8，原理图标为 NS4510B）。JY6166（U4，I2C 地址 `0x60`）采集 MIC1 和 MIC2。原理图还将功放输出接回 JY6311 的模拟输入。 |
| 摄像头 | J1 是 24 针、0.5 mm 间距 FPC 接口，按 GC0328 摄像头接线，提供 8 位 DVP、I2C0、MCLK 以及 1.2 V 和 2.8 V 电源。 |
| SD 卡 | 3.3 V microSD 卡座（J14）使用原生单线 SDH，原理图中的 `DET` 卡检测脚未连接。 |
| 显示 | J2 引出外接 8 位 DBI Type B（8080）屏所需的信号。SDK 默认面板为 ST7796（320 × 480）。 |

## 应用工程配置

在 `defconfig` 中启用应用所需的组件。[Echo 板级默认配置](Kconfig.defconfig)

| 功能 | 配置和初始化 |
| --- | --- |
| 音频播放与采集 | 启用 `CONFIG_FREERTOS=y`、`CONFIG_MULTIMEDIA=y`、`CONFIG_BSP_AUDIO_CODEC=y` 和 `CONFIG_BSP_AUDIO_PLAYER=y`。需要采集时启用 `CONFIG_WAVE_PLAYER_ENABLE_REC=y`。调用 `wave_player_init()` 时传入 `i2s0`、`i2c0` 和板级采集掩码。播放器会为外部 codec 调用 `board_i2s_codec_gpio_init()`。 |
| DVP 摄像头 | 启用 `CONFIG_BSP_IMAGE_SENSOR=y`，在传感器初始化前调用 `board_dvp_gpio_init()`，并选择实际接入的摄像头驱动。 |
| 单线 SD 卡 | 启用 `CONFIG_BSP_SDH_SD=y`，初始化卡之前调用 `board_sdh_gpio_init()`。BSP 已设置 `CONFIG_SDH_BUS_WIDTH_1LINE=1`。使用 FatFs 时再启用 `CONFIG_FATFS=y` 和 `CONFIG_FATFS_SDH_SDCARD=y`，挂载前调用 `fatfs_sdh_driver_register()`。 |
| DBI 显示 | 启用 `CONFIG_BSP_DISPLAY=y` 和 `CONFIG_DISPLAY_DEFAULT=y`，将 `display_default_get()` 返回的显示设备传给 `display_init()`。使用 LVGL v9 时，启用 `CONFIG_LVGL9=y` 和 `CONFIG_LVGL9_PORT_DISP=y`，在 `lv_init()` 后调用 `lv_port_disp_init()`。Echo 默认采用 8 位 DBI Type B、ST7796 和 GPIO0 软件片选，按所接模组的需求配置屏幕复位和背光。 |

SDK 的 JY6316 配置使用 JY6311 和 JY6166，两颗芯片均从 BCLK 取时钟。播放器默认使用 2 路播放 PCM 和 4 槽 TDM 总线。slot0 是 JY6311 的数字播放参考（`DAC_DI`），slot1 无分配用途，slot2 和 slot3 是 JY6166 的麦克风输入。默认 MIC 掩码 `0x08` 选中 slot3，回采参考掩码 `0x01` 选中 slot0。采集帧仍包含 4 槽，未分配槽位的数值不确定。

使用 `CONFIG_BSP_LCD=y` 的旧版应用可通过 `board_lcd_dbi_type_b_gpio_init()` 配置引脚复用。应用的 LCD 配置须匹配所接面板和 Echo 接线。

## 引脚与外设复用

- LCD 的 DB0 和 NS4150B 的 `CTRL` 共用 GPIO12。DBI 输出低电平时可能关断功放。
  - **RGB888（SDK 输入格式）。** 如需分时复用，每次刷屏先将 GPIO12 配为 DBI 的 DB0，发送 LCD 命令和参数。发完后，在发送像素前将 GPIO12 切为功放 `CTRL` 并拉高。
  - **RGB565（默认）。** DB0 传输 16 位像素的 bit8 和 bit0。固定 DB0 可能造成偏色。
  - **硬件隔离。** 拆除 R48，将 U8 一侧的 `CTRL` 单独通过电阻上拉到 3.3 V，使功放保持开启。功放以 5 V 供电时，`CTRL` 高电平输入下限为 1.7 V。将 GPIO12 专用于 DBI，音频初始化应跳过对 GPIO12 的配置。
- GPIO12、GPIO13、GPIO18 和 GPIO19 也用于 JTAG，使用 DBI 总线时会占用这些引脚。
- GPIO36 兼作 BOOT 和 LCD D/C，主控复位时需保持预期的 BOOT 电平。
- 摄像头和音频芯片共用 I2C0。多个任务访问时应串行进行总线传输。
- SDK 的 EMAC0 RMII/MDIO 引脚复用与 DVP 在 GPIO23–31 上重叠。原理图未画出板载以太网 PHY。

## 使用注意事项

- 日志查看和固件烧录使用主控的 UART0。
- 扬声器接到 J3 的 `VOP` 和 `VON` 两端。原理图中功放默认通过 R50 使用 5 V 供电。
- 接入摄像头或显示屏前，核对接口引脚、供电和信号电压。默认显示配置未启用屏幕复位和背光 GPIO 控制。
