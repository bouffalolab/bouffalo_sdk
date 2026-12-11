# BL618DG Sirius 板级支持

[English](README.md)

构建时指定 `CHIP=bl618dg BOARD=bl618dg_sirius`。构建 AP 核镜像时设置 `CPU_ID=ap`，构建 NP 核镜像时设置 `CPU_ID=np`。两个镜像使用相同的 `BOARD`。Sirius 提供板级 GPIO 配置，并复用 BL618DG DK 的启动与平台支持。

主控为 BL618DG（U39）。

默认 PSRAM 容量为 16 MiB。

- [Sirius V1.2 板卡原理图（图纸版本 V1.2，8 页）](BL618DG_sirius_v1.2_2026_11_29.pdf)

## GPIO 分配

下表列出板上接线对应的 BL618DG GPIO 编号。

| 外设 | GPIO 分配 |
| --- | --- |
| AP UART0 调试串口 | TX 11、RX 42 |
| I2C0 | SDA 12、SCL 13 |
| CAN1 | RX 14、TX 15 |
| DVP 数据与同步 | D0–D3 0–3、D4–D7 7–10、HSYNC 4、VSYNC 5、PCLK 6 |
| LCD 与触摸 | 背光 20，高有效。DSI 数据 23–26、时钟 27/28、触摸中断 19 |
| I2S | FS 29、DI 30、DO 31、BCLK 32 |
| 摄像头和 codec 共用 MCLK | 48，CLKOUT0 |
| ADC 按键、AuPWM | ADC0_CH3 18。AuPWM P 18、N 19 |
| BOOT、WS2812 和可选复位 | 33 |
| 原生 USB | DP 40、DM 41 |
| UART1 RS485 / I2C2 | RX 或 SDA 43、TX 或 SCL 44 |
| 1 位 SD 卡 | CMD 45、CLK 46、DAT0 47 |

### 按 GPIO 编号查询 Pinmux

| GPIO | 原理图信号名 | 板上用途 |
| --- | --- | --- |
| 0 | `CAM0_DATA0/WAKEUP_KEY` | DVP D0 |
| 1 | `CAM0_DATA1` | DVP D1 |
| 2 | `CAM0_DATA2` | DVP D2 |
| 3 | `CAM0_DATA3` | DVP D3 |
| 4 | `CAM0_HSYNC` | DVP 行同步 |
| 5 | `CAM0_VSYNC` | DVP 场同步 |
| 6 | `CAM0_CLK` | DVP 像素时钟 |
| 7 | `CAM0_DATA4` | DVP D4 |
| 8 | `CAM0_DATA5` | DVP D5 |
| 9 | `CAM0_DATA6` | DVP D6 |
| 10 | `CAM0_DATA7` | DVP D7 |
| 11 | `UART0_TXD` | AP 调试串口发送 |
| 12 | `I2C0_SDA` | 共用 I2C0 数据 |
| 13 | `I2C0_SCL` | 共用 I2C0 时钟 |
| 14 | `CAN1_RX` | CAN1 接收 |
| 15 | `CAN1_TX` | CAN1 发送 |
| 16 | — | 经 R39 接 U39 的 `RF_SWITCH` 引脚 |
| 17 | `TYPEB_DBI_WRn` | Type-B DBI 写选通 |
| 18 | `ADC_Key/AUPWM_P` | ADC0_CH3 按键 SW3–SW6／AuPWM 正端 |
| 19 | `TOUCH_INT/AUPWM_N` | 触摸中断／AuPWM 负端 |
| 20 | `TYPEB_DBI_DCn_BL` | Type-B DBI D/C／DSI 背光，高有效 |
| 21 | `TYPEB_DBI_DB0` | Type-B DBI D0 |
| 22 | `TYPEB_DBI_DB1` | Type-B DBI D1 |
| 23 | `DN0` | MIPI DSI DN0 |
| 24 | `DP0` | MIPI DSI DP0 |
| 25 | `DN1` | MIPI DSI DN1 |
| 26 | `DP1` | MIPI DSI DP1 |
| 27 | `CLKN` | MIPI DSI CLKN |
| 28 | `CLKP` | MIPI DSI CLKP |
| 29 | `I2S_FS` | I2S 帧同步 |
| 30 | `I2S_DI/I2S_RCLK_O` | codec 模式下为 BL618DG 数据输入 |
| 31 | `I2S_DO/I2S_RCLK_O` | codec 模式下为 BL618DG 数据输出 |
| 32 | `I2S_BCLK` | I2S 位时钟 |
| 33 | `WS2812_DBI_TOUCH_RST` | 复位时为 BOOT，运行时可驱动 WS2812 或经 R132 控制复位 |
| 34–39 | — | 板级原理图标为未连接 |
| 40 | `USB_DP` | 原生 USB D+ |
| 41 | `USB_DM` | 原生 USB D− |
| 42 | `UART0_RXD` | AP 调试串口接收 |
| 43 | `RS485_RX` | UART1 RX／可复用为 I2C2 SDA |
| 44 | `RS485_TX` | UART1 TX／可复用为 I2C2 SCL |
| 45 | `SDH_CMD/SDIO_CMD` | 卡命令线 |
| 46 | `SDH_CLK/SDIO_CLK` | 卡时钟线 |
| 47 | `SDH_DATA0/SDIO_DATA0` | 卡数据 D0（1 位总线） |
| 48 | `I2S_CAM_MCLK0` | 摄像头与 codec 共用主时钟（CLKOUT0） |

## 外围器件

| 外设 | 板载器件或接口 |
| --- | --- |
| 摄像头 | 8 位 DVP、I2C0 和共用 MCLK。BSP 提供 GC2145 的采集配置。 |
| LCD 与触摸 | 双数据通道 MIPI DSI，GPIO 控制背光。新版 Display 默认面板为 EK79007 1024×600。触摸使用 I2C0 和 GPIO19。 |
| 音频 | JY6311 DAC 与 JY6166 ADC 使用 I2S 和 I2C0。AuPWM 走线取决于板上电阻装配。 |
| 运动传感器 | ICM-42688-P 和 BMM150 共用 I2C0，SDK 通过轮询取数。 |
| 调试 USB | CH343P USB 转 UART 芯片连接 AP UART0。 |
| SD 卡 | 1 位 SDH/SDIO，只接 CMD、CLK 和 DAT0。 |

更换摄像头或屏幕时，核对连接器引脚、供电、信号电平，以及 SDK 是否支持该器件。

## 应用工程配置

在应用工程的 `defconfig` 中按需启用。

| 功能 | 配置项 |
| --- | --- |
| DVP 摄像头 | `CONFIG_BSP_IMAGE_SENSOR=y` |
| 新版 Display | `CONFIG_BSP_DISPLAY=y`, `CONFIG_DISPLAY_DEFAULT=y` |
| 音频 codec | `CONFIG_BSP_AUDIO_CODEC=y` |
| 音频播放器 | `CONFIG_FREERTOS=y`, `CONFIG_BSP_AUDIO_CODEC=y`, `CONFIG_MULTIMEDIA=y`, `CONFIG_BSP_AUDIO_PLAYER=y` |
| SD 卡 | `CONFIG_BSP_SDH_SD=y` |
| SD 卡上的 FatFs | `CONFIG_BSP_SDH_SD=y`, `CONFIG_FATFS=y`, `CONFIG_FATFS_SDH_SDCARD=y` |
| PSRAM | `CONFIG_PSRAM=y` |

## 引脚与外设复用

- GPIO18/19 由 ADC 按键、触摸中断和 AuPWM 复用，具体功能取决于电阻装配。
- GPIO48 是摄像头和音频共用的 MCLK。使用板级初始化函数在输出 MCLK 前配置 DVP 引脚，纯音频应用也适用。重配共用时钟前先停止音频和采集，重配后重新初始化采集。
- GPIO20 由 DSI 背光和 DBI D/C 共用。GPIO33 在复位时用作 BOOT，运行时可驱动 WS2812。
- GPIO43/44 由 UART1 RS485 和 I2C2 共用。切到 I2C2 后，RS485 电路仍保持连接。
- 摄像头、触摸控制器、运动传感器和音频 codec 共用 I2C0。

## 使用注意事项

- 断电后按摄像头核心供电要求设置 H2。短接 1–2 脚选 1.2 V，短接 2–3 脚选 1.8 V。
- 装配 R132 后，屏幕复位线与 BOOT、WS2812 共用 GPIO33。
- SD 卡座仅接 1 位总线。使用 SDIO 时，需确保驱动保持 1 位模式。
