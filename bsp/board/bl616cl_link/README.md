# BL616CL Link board

[简体中文](README_CN.md)

## Board overview

Link is a BL616CL Ethernet expansion board with an RMII PHY, a microSD slot, an external SPI NOR flash and a UART1 header. The schematic shows board-to-board connectors to the BL616CL host. The tested host reported a QFN48 package. The host board or module part number is unconfirmed.

Build a compatible application with `CHIP=bl616cl BOARD=bl616cl_link`. No `CPU_ID` is required. The BSP reuses the `bl616cldk` startup, boot flash and PSRAM initialization, RF and linker setup. Link-specific peripheral pins are configured in [board_gpio_overlay.c](board_gpio_overlay.c).

[BL616CL Link V1.0 schematic](BL616CL_Link_V1.0_20261209.pdf)

## GPIO mapping

Input and output directions are relative to the BL616CL. Signal names in parentheses record the board pinout where the Link schematic only shows a pass-through connection or a generic label.

| GPIO | Signal | Board use |
| --- | --- | --- |
| 0 | `CS` | SPI0 NOR chip select, active low |
| 1 | `CLK` | SPI0 clock output |
| 2 | `MISO` | SPI0 data input |
| 3 | `MOSI` | SPI0 data output |
| 4 | `GPIO4` (`XTAL32K_IN`) | 32 kHz crystal input in the host pinout |
| 5 | `GPIO5` (`XTAL32K_OUT`) | 32 kHz crystal output in the host pinout |
| 6 | `DAT2` | SDH data bit 2 |
| 7 | `DAT3` | SDH data bit 3 |
| 8 | `CMD` | SDH command and response |
| 9 | `CLK` | SDH clock output |
| 10 | `DAT0` | SDH data bit 0 |
| 11 | `DAT1` | SDH data bit 1 |
| 12 | `JTMS` | JTAG mode select input |
| 13 | `JTCK` | JTAG clock input |
| 14 | `GPIO14` | Board-to-board connector |
| 15 | `GPIO15` | Board-to-board connector |
| 16 | `GPIO16` (`UART1_TX`) | UART1 transmit on J2 pin 1 |
| 17 | `GPIO17` (`UART1_RX`) | UART1 receive on J2 pin 2 |
| 18 | `JTDO` | JTAG data output |
| 19 | `JTDI` | JTAG data input |
| 20 | `GPIO20` | Board-to-board connector |
| 21 | `GPIO21` | Board-to-board connector |
| 22 | `GPIO22` | Board-to-board connector |
| 23 | `MDIO` | Bidirectional PHY management data |
| 24 | `MDC` | PHY management clock output |
| 25 | `TXEN` | RMII transmit enable output |
| 26 | `TXD1` | RMII transmit data bit 1 |
| 27 | `TXD0` | RMII transmit data bit 0 |
| 28 | `RMII_REF_CLK` | 50 MHz reference clock from the PHY in the V1.0 schematic |
| 29 | `RXD1` | RMII receive data bit 1 |
| 30 | `RXD0` | RMII receive data bit 0 |
| 31 | `RXDV` | RMII carrier sense and receive data valid input |
| 32 | `USBMCU_DP` | USB D+ on the board-to-board connectors |
| 33 | `USBMCU_DN` | USB D− on the board-to-board connectors |
| 34 | `TXD` (`UART0_TX`) | Console and programming UART transmit |
| 35 | `RXD` (`UART0_RX`) | Console and programming UART receive |
| 36 | `BOOT` | Host boot mode selection at reset |

## Peripheral hardware

| Peripheral | Hardware |
| --- | --- |
| Ethernet | The V1.0 schematic specifies an IP101GR PHY (U1) and a HanRun HR911105A RJ45 jack (J1) for 10/100 Mbps Ethernet. The PHY uses a 25 MHz crystal (Y1). |
| SD card | The 3.3 V microSD slot (J13) uses native 4-bit SDH. The `DET` switch is unconnected in the schematic. |
| SPI NOR | The external flash at U15 has been changed to W25Q64 (8 MiB). The V1.0 schematic originally specified W25Q16JVSS (2 MiB). This device is separate from the BL616CL boot flash. |
| UART1 | J2 is a 4-pin header with TX, RX, 3.3 V and GND on pins 1 through 4. |

## Application configuration

The application enables the components it uses in `defconfig`. The Link BSP provides the pin assignments.

| Function | Configuration and initialization |
| --- | --- |
| Ethernet with lwIP | Enable `CONFIG_FREERTOS=y`, `CONFIG_LWIP=y`, `CONFIG_BSP_ETH_PHY=y`, `CONFIG_BSP_LWIP_NETIF_EMAC=y`, `CONFIG_BSP_LWIP_EMAC_START=y` and `CONFIG_RF=y` (factory MAC address support). Initialize the TCP/IP stack before calling `lwip_emac_start(NULL, 0)` from a task. The startup helper configures RMII and MDIO for EMAC0 and scans for the PHY address. |
| 4-bit SD card | Enable `CONFIG_BSP_SDH_SD=y` and call `board_sdh_gpio_init()` before card initialization. For FatFs, also enable `CONFIG_FATFS=y` and `CONFIG_FATFS_SDH_SDCARD=y`, then call `fatfs_sdh_driver_register()` before mounting. |
| SPI NOR | Call `board_spi0_gpio_init()`, then configure SPI0 as a master and use a SPI NOR driver suited to the fitted flash. |
| UART1 | Call `board_uartx_gpio_init()` and configure `uart1` for the required baud rate and frame format. |
| SDIO header | Call `board_sdio_gpio_init()` before using J14. |
| USB pins | Applications using `BOARD_USB_VIA_GPIO` call `board_usb_gpio_init()` before starting USB. |

For Ethernet-only applications, enable `CONFIG_LWIP_STANDALONE_INIT=y` to start TCP/IP through SYSINIT before application main. The [lwip_emac example](../../../examples/peripherals/emac/lwip_emac/README.md) enables this by default.

## Pin and peripheral sharing

The microSD slot (J13) and SDIO header (J14) share CMD, CLK and DAT0–DAT3. Use one device on this bus at a time.

## Usage notes

- Use UART0 for serial logs and firmware programming. For UART1 communication, use a 3.3 V serial interface, cross TX and RX, and connect GND. For a local UART1 loopback, short pins 1 and 2 of J2.
- For Ethernet, connect J1 to the network and wait for link up before testing IP traffic. When DHCP is enabled, wait for the application to report an IPv4 address.
