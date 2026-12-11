# BL616CL AVE V10 板级支持

[English](README.md)

构建时指定 `CHIP=bl616cl BOARD=bl616cl_ave_v10`。BL616CL 为单核，构建时可省略 `CPU_ID`。AVE V10 BSP 提供板级 GPIO 配置，复用 BL616CL DK 的启动和平台支持。

主控为 BL616CL（U2）。

默认 PSRAM 容量为 4 MiB。

- [AVE V10 原理图（图纸版本 A0，5 页）](BL616CL_ave_v10_2026_8_21.pdf)

## GPIO 分配

下表列出板上接线对应的 BL616CL GPIO 编号。

| 功能 | GPIO 分配 |
| --- | --- |
| UART0 调试串口 | TX 34，RX 35 |
| LCD（8 位 DBI Type B） | CS 0，WR 2，D/C 36，D0–D7 12–19 |
| 摄像头 MCLK | 3，CLKOUT3 |
| DVP 同步 | PCLK 21，HSYNC 22，VSYNC 23 |
| DVP 数据 | D0–D3 26–29，D4–D5 24–25，D6–D7 30–31 |
| 以太网 RMII / MDIO | MDIO 23，MDC 24，TX_EN 25，TXD1 26，TXD0 27，REF_CLK 28，RXD1 29，RXD0 30，RX_DV 31 |
| I2C0 | SDA 11，SCL 20 |
| 音频 I2S | BCLK 4，FS 5，DI 6，DO 7 |
| 音频 MCLK | 1，CLKOUT1 |
| BOOT 与 LCD D/C | 36 |
| 原生 USB | DP 32，DM 33 |
| microSD（1 位 SDH） | CMD 8，CLK 9，DAT0 10 |

### 按 GPIO 编号查询 Pinmux

| GPIO | 原理图信号名 | 板上用途 |
| --- | --- | --- |
| 0 | `DBI_CSn` | U10 LCD 片选，低有效 |
| 1 | `I2S_MCLK` | 音频 codec 主时钟 |
| 2 | `DBI_WRn` | U10 LCD 写选通，低有效 |
| 3 | `DVP_MCLK3` | 摄像头主时钟 |
| 4 | `I2S_BCLK` | 音频位时钟 |
| 5 | `I2S_FS` | 音频帧同步 |
| 6 | `I2S_DI` | ES8388 到 BL616CL 的音频数据 |
| 7 | `I2S_DO` | BL616CL 到 ES8388 的音频数据 |
| 8 | `SDIO_CMD` | microSD 命令 |
| 9 | `SDIO_CLK` | microSD 时钟 |
| 10 | `SDIO_DATA0` | microSD 数据 D0 |
| 11 | `I2C_SDA0` | 共用 I2C0 数据线 |
| 12 | `DBI_DB0` | U10 LCD 数据 D0 |
| 13 | `DBI_DB1` | U10 LCD 数据 D1 |
| 14 | `DBI_DB2` | U10 LCD 数据 D2 |
| 15 | `DBI_DB3` | U10 LCD 数据 D3 |
| 16 | `DBI_DB4` | U10 LCD 数据 D4 |
| 17 | `DBI_DB5` | U10 LCD 数据 D5 |
| 18 | `DBI_DB6` | U10 LCD 数据 D6 |
| 19 | `DBI_DB7` | U10 LCD 数据 D7 |
| 20 | `I2C_SCL0` | 共用 I2C0 时钟线 |
| 21 | `DVP_CLK` | 摄像头像素时钟 |
| 22 | `DVP_HSYNC` | 摄像头行同步 |
| 23 | `GPIO23` | `DVP_VSYNC` / `RMII_MDIO` |
| 24 | `GPIO24` | `DVP_DAT4` / `RMII_MDC` |
| 25 | `GPIO25` | `DVP_DAT5` / `RMII_TX_EN` |
| 26 | `GPIO26` | `DVP_DAT0` / `RMII_TXD1` |
| 27 | `GPIO27` | `DVP_DAT1` / `RMII_TXD0` |
| 28 | `GPIO28` | `DVP_DAT2` / `RMII_REF_CLK` |
| 29 | `GPIO29` | `DVP_DAT3` / `RMII_RXD1` |
| 30 | `GPIO30` | `DVP_DAT6` / `RMII_RXD0` |
| 31 | `GPIO31` | `DVP_DAT7` / `RMII_RX_DV` |
| 32 | `USB_DP` | USBC1 原生 USB D+ |
| 33 | `USB_DM` | USBC1 原生 USB D− |
| 34 | `UART_TX` | BL616CL UART0 发送 |
| 35 | `UART_RX` | BL616CL UART0 接收 |
| 36 | `BOOT/DBI_DCn` | 复位时选择启动模式 / U10 LCD 数据与命令选择 |

## 外围器件

| 外设 | 板载器件或接口 |
| --- | --- |
| 调试串口 | USBC2 连接 CH343P USB 转串口芯片，CN2 也引出 UART 信号。 |
| 摄像头 | FPC1 提供 8 位 DVP、I2C0 和 MCLK，摄像头复位由 RC 电路控制。 |
| 显示 | U10 提供带 CS、WR 和 D/C 的 8080 时序 8 位 DBI 写接口，同时引出 I2C0 和供电。 |
| 音频 | ES8388 codec 走 I2S 和 I2C0，板上还有 IMA2718T421 麦克风、NS4150B 扬声器功放和 U7 扬声器接口。 |
| 以太网 | RTL8201F PHY 走 RMII，RJ2 为 HY951180A 网口。 |
| 存储 | TF-01A microSD 卡座采用 1 位接线，连接 CMD、CLK 和 DAT0。 |
| 电源指示 | LED1 接在 3.3 V 电源上。 |

选用其他摄像头或屏幕时，核对连接器引脚、供电和信号电压，并确认 SDK 中有适用的驱动和初始化配置。

## 应用工程配置

在应用工程的 `defconfig` 中按需启用。

| 功能 | 配置项 |
| --- | --- |
| DVP 摄像头 | `CONFIG_BSP_IMAGE_SENSOR=y` |
| 新版 Display | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| 音频 codec（ES8388） | `CONFIG_BSP_AUDIO_CODEC=y` |
| 音频播放器 | `CONFIG_FREERTOS=y`, `CONFIG_BSP_AUDIO_CODEC=y`, `CONFIG_MULTIMEDIA=y`, `CONFIG_BSP_AUDIO_PLAYER=y` |
| 以太网 PHY | `CONFIG_BSP_ETH_PHY=y` |
| SD 卡 | `CONFIG_BSP_SDH_SD=y` |
| SD 卡上的 FatFs | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

## 引脚与外设复用

- **DVP 与 RMII**。GPIO23–31 通过 TPI3A412ZHEX 模拟开关连接到 DVP 或 RMII，开关由 H1
  （`STATUS_SW`）控制，两路不能同时使用。BSP 配置芯片的引脚复用，H1 决定板上的物理通路。
- **共享 I2C0**。GPIO11 和 GPIO20 上的 I2C0 由摄像头、ES8388 和 U10 共用。外接器件时核对地址和信号电平。
- **BOOT 与 LCD D/C**。GPIO36 在复位时选择启动模式，运行时可作为 LCD D/C 输出。外接屏幕应避免在复位期间驱动该信号。

## 使用注意事项

- **H1** 短接 1–2 脚选择 DVP，短接 2–3 脚选择 RMII。
- **H2** 断电后按摄像头核心供电要求设置。短接 1–2 脚选 1.2 V，短接 2–3 脚选 1.8 V。
- **手动烧录模式** 按住 SW1，点按 SW2，再松开 SW1。
