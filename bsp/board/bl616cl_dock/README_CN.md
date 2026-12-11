# BL616CL Dock 板

[English](README.md)

## 板卡简介

Dock 是一块通过板对板连接器接入 BL616CL 主控的外设扩展板，提供 UART1、PWM 输出、两路可调 GPADC 输入、I2C EEPROM 和 IMU、PDM 麦克风接口及音频功放。主控板或模组料号以及 BL616CL 封装待确认。

构建适用的 SDK 应用时使用 `make CHIP=bl616cl BOARD=bl616cl_dock`，BL616CL 构建省略 `CPU_ID`。BSP 复用 `bl616cldk` 的启动、时钟、内存及链接配置。Dock 专用引脚初始化见 [board_gpio_overlay.c](board_gpio_overlay.c)。

[BL616CL Dock V1.0 原理图](BL616CL_Dock_V1.0_20261209.pdf)

## GPIO 分配

输入和输出均以 BL616CL 为参照。原理图使用通用 GPIO 名称时，括号内标出对应的外设信号。

| GPIO | 信号 | 板上用途 |
| --- | --- | --- |
| 6 | `GPIO6` | GPADC 通道 6 输入，J12 第 1 脚 |
| 7 | `GPIO7` | GPADC 通道 7 输入，J12 第 4 脚 |
| 8 | `GPIO8` | D9 LED 输出，低有效 |
| 11 | `GPIO11` (`SDA`) | EEPROM 和 IMU 的 I2C0 双向数据 |
| 14 | `GPIO14` | PDM 麦克风时钟输出，J1 第 4 脚 |
| 15 | `GPIO15` | PDM 麦克风数据输入，J1 第 5 脚 |
| 16 | `GPIO16` (`UART1_TX`) | UART1 发送，J10 第 1 脚 |
| 17 | `GPIO17` (`UART1_RX`) | UART1 接收，J10 第 2 脚 |
| 20 | `GPIO20` (`SCL`) | EEPROM 和 IMU 的 I2C0 主机时钟 |
| 22 | `GPIO22` | PWM0 通道 2 输出，J2 第 2 脚和 J11 第 3 脚 |
| 23 | `GPIO23` | PWM0 通道 3 输出，J2 第 3 脚和 J11 第 5 脚 |
| 24 | `GPIO24` | PWM0 通道 0 输出，J2 第 4 脚和 J11 第 7 脚 |
| 25 | `GPIO25` | PWM0 通道 1 输出，J2 第 5 脚和 J11 第 9 脚 |
| 30 | `GPIO30` (`PWM_P`) | 至音频功放的 AUPWM 正端输出 |
| 31 | `GPIO31` (`PWM_N`) | 至音频功放的 AUPWM 负端输出 |
| 34 | `TXD` (`UART0_TX`) | 主控默认控制台 UART0 发送 |
| 35 | `RXD` (`UART0_RX`) | 主控默认控制台 UART0 接收 |

## 外围器件

| 外设 | 器件和接口 |
| --- | --- |
| EEPROM | I2C0 上的 AT24C02-SSHM（U11），7 位地址为 `0x50`。写保护引脚接低电平。 |
| IMU | I2C0 上的 LSM6DS3（U12），7 位地址为 `0x6A`。原理图中 INT1 和 INT2 均未连接。 |
| GPADC | RV1 和 RV2 为 3296P-1-103LF 可调电阻，其滑端通过 J12 上的跳线接入两路 GPADC 输入。 |
| 音频输入 | J1 接外置 PDM 麦克风，第 1 脚为 3.3 V，第 2 脚为 GND，第 3 脚未连接，第 4、5 脚为 CLK、DATA。麦克风模组料号待确认。 |
| 音频输出 | NS4510C 差分扬声器功放（U14），5 V 供电。J8 第 2 脚为 `SP_P`，第 1 脚为 `SP_N`。 |
| UART1 | J10 第 1 至第 4 脚依次为 TX、RX、3.3 V 和 GND。 |

## 应用工程配置

应用选择所需的外设，Dock 使用 SDK 的通用配置默认值。

| 功能 | 配置和初始化 |
| --- | --- |
| UART1 | 调用 `board_uartx_gpio_init()`，按应用所需的波特率和帧格式配置 `uart1`。 |
| I2C0 | 调用 `board_i2c0_gpio_init()`，将 `i2c0` 配置为主机，访问 EEPROM 或 IMU。 |
| PWM0 | 调用 `board_pwm_gpio_init()`，配置所需的 PWM0 通道、频率和占空比。 |
| GPADC | 调用 `board_adc_gpio_init()`，选择外部通道 6、通道 7 或同时采集两路。 |
| 音频输入 | 调用 `board_auadc_gpio_init()`，按所接麦克风选择 AUADC 的 PDM 输入通道。 |
| 音频输出 | 调用 `board_audac_gpio_init()`，使用 `AUDAC_OUTPUT_MODE_PWM` 通过扬声器播放。 |
| LED | 调用 `board_led_gpio_init()`。将 GPIO8 拉低点亮 D9。 |

## 引脚与外设复用

- EEPROM 和 IMU 共用 GPIO11 和 GPIO20 上的 I2C0，通过各自的 7 位地址访问。
- GPIO22 至 GPIO25 的四路 PWM0 输出同时引出到 J2 和 J11，每路信号由两个排针共用。

## 使用注意事项

- UART1 通信使用 3.3 V 串口，TX/RX 交叉连接并共地。做本地回环时，短接 J10 第 1、2 脚。
- 采样 RV1 和 RV2 时，短接 J12 第 1、2 脚接入通道 6，短接第 3、4 脚接入通道 7。输入电压应在 GPADC 配置的量程内。
- 将扬声器接到 J8 第 2、1 脚之间，两脚为差分扬声器输出。
