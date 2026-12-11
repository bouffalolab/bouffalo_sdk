# BL618DG Orion 板级支持

[English](README.md)

构建时指定 `CHIP=bl618dg BOARD=bl618dg_orion`。Orion BSP 仅支持 AP 核，设置 `CPU_ID=ap`。Orion BSP 提供板级 GPIO 和音频支持，复用 BL618DG DK 的启动与平台支持。

主控为 BL618DG（U23）。

默认 PSRAM 容量为 16 MiB。

- [Orion 原理图（V1.0，3 页）](BL618DG_orion_v1.0_2026_12_10.pdf)

## GPIO 分配

下表列出板上接线对应的 BL618DG GPIO 编号。

| 功能 | GPIO 分配 |
| --- | --- |
| AP UART0 调试串口 | TX 11，RX 42（QFN68） |
| LED 与按键 | LED_CTRL 12，KEY 13 |
| LCD 背光驱动控制 | 14，高有效 |
| 触摸中断与复位 | TP_INT 15，TP_RST 18 |
| LCD 复位 | 17，低有效 |
| 扬声器功放使能 | PA_CTRL 19，高有效 |
| I2C0 | SDA 20，SCL 21 |
| DVP 数据 | D0–D3 0–3，D4–D7 7–10 |
| DVP 同步 | HSYNC 4，VSYNC 5，PCLK 6 |
| 摄像头 MCLK | 22，CLKOUT2 |
| 双数据通道 MIPI DSI | D0−/D0+ 23/24，D1−/D1+ 25/26，CLK−/CLK+ 27/28 |
| I2S0 | FS 29，DI 30，DO 31，BCLK 32 |
| BOOT 与音频 MCLK | 33，音频使用 CLKOUT1 |
| 原生 USB | DP 40，DM 41 |
| SD 卡（4 位 SDH） | DAT2 43，DAT3 44，CMD 45，CLK 46，DAT0 47，DAT1 48 |

### 按 GPIO 编号查询 Pinmux

| GPIO | 原理图信号名 | 板上用途 |
| --- | --- | --- |
| 0 | `DVP_D0` | 摄像头数据输入 |
| 1 | `DVP_D1` | 摄像头数据输入 |
| 2 | `DVP_D2` | 摄像头数据输入 |
| 3 | `DVP_D3` | 摄像头数据输入 |
| 4 | `DVP_HSYNC` | 摄像头行同步 |
| 5 | `DVP_VSYNC` | 摄像头场同步 |
| 6 | `DVP_PCLK` | 摄像头像素时钟输入 |
| 7 | `DVP_D4` | 摄像头数据输入 |
| 8 | `DVP_D5` | 摄像头数据输入 |
| 9 | `DVP_D6` | 摄像头数据输入 |
| 10 | `DVP_D7` | 摄像头数据输入 |
| 11 | `DEBUG_TX` | AP UART0 发送 |
| 12 | `LED_CTRL` | LEDKEY 接口 4 脚，LED 控制 |
| 13 | `KEY` | LEDKEY 接口 3 脚，按键信号 |
| 14 | `BACKLIGHT` | LCD 背光控制，高有效 |
| 15 | `TP_INT` | 触摸中断 |
| 16 | — | 无已记录的板级功能 |
| 17 | `LCD_RST` | LCD 复位，低有效 |
| 18 | `TP_RST` | 触摸复位 |
| 19 | `PA_CTRL` | 扬声器功放使能，高有效 |
| 20 | `I2C0_SDA` | 摄像头、音频 codec 和触摸控制器共用 |
| 21 | `I2C0_SCL` | 摄像头、音频 codec 和触摸控制器共用 |
| 22 | `DVP_MCLK` | 摄像头主时钟输出（CLKOUT2） |
| 23 | `DSI_DN0` | MIPI DSI D0− |
| 24 | `DSI_DP0` | MIPI DSI D0+ |
| 25 | `DSI_DN1` | MIPI DSI D1− |
| 26 | `DSI_DP1` | MIPI DSI D1+ |
| 27 | `DSI_DNCLK` | MIPI DSI CLK− |
| 28 | `DSI_DPCLK` | MIPI DSI CLK+ |
| 29 | `I2S_LRCK` | I2S0 帧同步（FS） |
| 30 | `I2S_SDOUT` | I2S0 数据输入 BL618DG（DI） |
| 31 | `I2S_SDIN` | I2S0 数据从 BL618DG 输出（DO） |
| 32 | `I2S_BCLK` | I2S0 位时钟 |
| 33 | `GPIO33/BOOT`, `I2S_MCLK` | 复位时选择启动模式，运行时可输出音频主时钟（CLKOUT1） |
| 34–39 | — | 无已记录的板级功能 |
| 40 | `GPIO40/USB_DP` | 原生 USB D+ |
| 41 | `GPIO41/USB_DM` | 原生 USB D− |
| 42 | `DEBUG_RX` | AP UART0 接收 |
| 43 | `SD_DA2` | SDH DAT2 |
| 44 | `SD_DA3` | SDH DAT3 |
| 45 | `SD_CMD` | SDH CMD |
| 46 | `SD_CLK` | SDH CLK |
| 47 | `SD_DA0` | SDH DAT0 |
| 48 | `SD_DA1` | SDH DAT1 |
| 49–52 | — | 无已记录的板级功能 |

## 外围器件

| 外设 | 板端接口或板载器件 |
| --- | --- |
| 调试 USB | CH347F（U8），连接 DEBUG Type-C 接口 |
| 摄像头 | 24 针 CamFPC2 接口，使用 8 位 DVP0、I2C0 控制总线和 MCLK |
| LCD | 30 针 FPC 接口，提供双数据通道 MIPI DSI、屏幕复位和 LEDA/LEDK 背光接线 |
| 触摸 | 通过 LCD FPC 连接 I2C0，并提供 TP_INT 和 TP_RST 信号 |
| 音频 | SDK 的 JY6316 配置对应 JY6311 DAC（U13）和 JY6166 ADC（U7）。NS4150B（U14）驱动 SPK0 |
| SD 卡 | CARD1（TF-115-BCP9），3.3 V |
| 电源与背光 | TPS54202DDCR（U1）将 5 V 转为 3.3 V。SGM3732YTN6G/TR（U11）为 LCD 背光供电 |

更换摄像头或屏幕时，核对连接器引脚、供电、信号电平，以及 SDK 是否支持该器件。

## 应用工程配置

在应用工程的 `defconfig` 中按需启用。

| 功能 | 配置项 |
| --- | --- |
| DVP 摄像头 | `CONFIG_BSP_IMAGE_SENSOR=y` |
| 新版 Display | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| 旧版 LCD | `CONFIG_BSP_LCD=y` |
| xcodec 音频 | `CONFIG_FREERTOS=y`, `CONFIG_XCODEC_IO=y` |
| SD 卡 | `CONFIG_BSP_SDH_SD=y` |
| SD 卡上的 FatFs | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

使用新版 Display 时，选择与所接 DSI 面板匹配的配置。旧版框架使用 YDP395BT008-V1 面板时，在 `lcd_conf_user.h` 中先定义 `LCD_DSI_ST7102_YDP395BT008`，再包含 `board_lcd_config.h`。使用其他面板时选择对应的驱动。每个应用工程启用一套显示框架。

## 引脚与外设复用

- **BOOT 与音频 MCLK**。GPIO33 在复位时决定启动模式，应用初始化音频后用作 I2S MCLK。音频运行时避免通过串口工具切换 BOOT 电平。正常启动的复位步骤见下文。
- **共享 I2C0**。摄像头、音频 codec 和触摸共用 I2C0，两线各用 4.7 kΩ 上拉至 3.3 V。多个任务访问时，应串行进行总线传输。

## 使用注意事项

- 麦克风接 MIC0 或 MIC1，扬声器接 SPK0 的 SPK+ 和 SPK−。
- 烧录后若仍停在下载模式，先松开 BOOT 键。在 DEBUG 串口工具中用 DTR 将 GPIO33/BOOT 拉低，再用 RTS 将 CHIP_EN 先拉低、后拉高。
