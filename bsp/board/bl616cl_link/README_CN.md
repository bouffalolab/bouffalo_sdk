# BL616CL Link 板

[English](README.md)

## 板卡简介

Link 是 BL616CL 的以太网扩展板，提供 RMII PHY、microSD 卡座、外置 SPI NOR Flash 和 UART1 排针。原理图通过板对板连接器接入 BL616CL 主控。实测主控启动日志报告 QFN48 封装，核心板或模组型号待确认。

构建适用的应用时指定 `CHIP=bl616cl BOARD=bl616cl_link`，无需 `CPU_ID`。BSP 复用 `bl616cldk` 的启动、启动 Flash 和 PSRAM 初始化、RF 及链接配置。Link 的外设引脚由 [board_gpio_overlay.c](board_gpio_overlay.c) 配置。

[BL616CL Link V1.0 原理图](BL616CL_Link_V1.0_20261209.pdf)

## GPIO 分配

输入和输出均以 BL616CL 为参照。原理图只画透传连接或通用信号名时，括号内标出板卡引脚表上的名称。

| GPIO | 信号 | 板上用途 |
| --- | --- | --- |
| 0 | `CS` | SPI0 NOR 片选，低有效 |
| 1 | `CLK` | SPI0 时钟输出 |
| 2 | `MISO` | SPI0 数据输入 |
| 3 | `MOSI` | SPI0 数据输出 |
| 4 | `GPIO4` (`XTAL32K_IN`) | 主控引脚表中的 32 kHz 晶振输入 |
| 5 | `GPIO5` (`XTAL32K_OUT`) | 主控引脚表中的 32 kHz 晶振输出 |
| 6 | `DAT2` | SDH 数据位 2 |
| 7 | `DAT3` | SDH 数据位 3 |
| 8 | `CMD` | SDH 命令和响应 |
| 9 | `CLK` | SDH 时钟输出 |
| 10 | `DAT0` | SDH 数据位 0 |
| 11 | `DAT1` | SDH 数据位 1 |
| 12 | `JTMS` | JTAG 模式选择输入 |
| 13 | `JTCK` | JTAG 时钟输入 |
| 14 | `GPIO14` | 板对板连接器 |
| 15 | `GPIO15` | 板对板连接器 |
| 16 | `GPIO16` (`UART1_TX`) | UART1 发送，J2 第 1 脚 |
| 17 | `GPIO17` (`UART1_RX`) | UART1 接收，J2 第 2 脚 |
| 18 | `JTDO` | JTAG 数据输出 |
| 19 | `JTDI` | JTAG 数据输入 |
| 20 | `GPIO20` | 板对板连接器 |
| 21 | `GPIO21` | 板对板连接器 |
| 22 | `GPIO22` | 板对板连接器 |
| 23 | `MDIO` | PHY 管理数据，双向 |
| 24 | `MDC` | PHY 管理时钟输出 |
| 25 | `TXEN` | RMII 发送使能输出 |
| 26 | `TXD1` | RMII 发送数据位 1 |
| 27 | `TXD0` | RMII 发送数据位 0 |
| 28 | `RMII_REF_CLK` | V1.0 原理图中由 PHY 提供的 50 MHz 参考时钟 |
| 29 | `RXD1` | RMII 接收数据位 1 |
| 30 | `RXD0` | RMII 接收数据位 0 |
| 31 | `RXDV` | RMII 载波侦听和接收数据有效输入 |
| 32 | `USBMCU_DP` | 板对板连接器上的 USB D+ |
| 33 | `USBMCU_DN` | 板对板连接器上的 USB D− |
| 34 | `TXD` (`UART0_TX`) | 日志及烧录串口发送 |
| 35 | `RXD` (`UART0_RX`) | 日志及烧录串口接收 |
| 36 | `BOOT` | 主控复位时选择启动模式 |

## 外围器件

| 外设 | 器件和接口 |
| --- | --- |
| 以太网 | V1.0 原理图采用 IP101GR PHY（U1）和 HanRun HR911105A RJ45 接口（J1），支持 10/100 Mbps。PHY 使用 25 MHz 晶振（Y1）。 |
| SD 卡 | 3.3 V microSD 卡座（J13）使用原生四线 SDH。原理图中 `DET` 卡检测脚未连接。 |
| SPI NOR | 板载外置 Flash U15 已改用 W25Q64（8 MiB）。V1.0 原理图原先标注为 W25Q16JVSS（2 MiB）。这颗 Flash 与 BL616CL 启动 Flash 独立。 |
| UART1 | J2 为 4 针排针，第 1 至第 4 脚依次是 TX、RX、3.3 V 和 GND。 |

## 应用工程配置

应用在 `defconfig` 中启用所需组件，Link BSP 提供板级引脚配置。

| 功能 | 配置和初始化 |
| --- | --- |
| lwIP 以太网 | 启用 `CONFIG_FREERTOS=y`、`CONFIG_LWIP=y`、`CONFIG_BSP_ETH_PHY=y`、`CONFIG_BSP_LWIP_NETIF_EMAC=y`、`CONFIG_BSP_LWIP_EMAC_START=y` 及 `CONFIG_RF=y`（用于读取出厂 MAC 地址）。先初始化 TCP/IP 协议栈，再在任务中调用 `lwip_emac_start(NULL, 0)`。启动接口会配置 EMAC0 的 RMII 和 MDIO，并扫描 PHY 地址。 |
| 四线 SD 卡 | 启用 `CONFIG_BSP_SDH_SD=y`，初始化卡之前调用 `board_sdh_gpio_init()`。使用 FatFs 时再启用 `CONFIG_FATFS=y` 和 `CONFIG_FATFS_SDH_SDCARD=y`，挂载前调用 `fatfs_sdh_driver_register()`。 |
| SPI NOR | 调用 `board_spi0_gpio_init()`，将 SPI0 配置为主机，再使用与实装 Flash 匹配的 SPI NOR 驱动。 |
| UART1 | 调用 `board_uartx_gpio_init()`，按应用所需的波特率和帧格式配置 `uart1`。 |
| SDIO 排针 | 使用 J14 前调用 `board_sdio_gpio_init()`。 |
| USB 引脚 | 使用 `BOARD_USB_VIA_GPIO` 的应用在启动 USB 前调用 `board_usb_gpio_init()`。 |

纯有线应用可启用 `CONFIG_LWIP_STANDALONE_INIT=y`，由 SYSINIT 在应用入口前启动 TCP/IP。[lwip_emac 示例](../../../examples/peripherals/emac/lwip_emac/README_zh.md)默认启用了该选项。

## 引脚与外设复用

microSD 卡座（J13）和 SDIO 排针（J14）共用 CMD、CLK 和 DAT0–DAT3，总线上一次只接入一个设备。

## 使用注意事项

- 日志查看和固件烧录使用 UART0。UART1 通信使用 3.3 V 串口，TX/RX 交叉连接并共地。做 UART1 本地回环时，短接 J2 第 1、2 脚。
- 将网线接到 J1，等链路建立后再测试 IP 通信。启用 DHCP 时，等待应用打印分配的 IPv4 地址。
