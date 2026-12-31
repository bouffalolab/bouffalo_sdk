**[English](README.md) | 简体中文**

<h1 align="center" style="margin: 30px 0 30px; font-weight: bold;">CherryFlash</h1>
<p align="center">
	<a href="https://github.com/cherry-embedded/CherryFlash/releases"><img src="https://img.shields.io/github/release/cherry-embedded/CherryFlash.svg"></a>
	<a href="https://github.com/cherry-embedded/CherryFlash/blob/master/LICENSE"><img src="https://img.shields.io/github/license/cherry-embedded/CherryFlash.svg?style=flat-square"></a>
	<a href="https://github.com/cherry-embedded/CherryFlash/actions/workflows/build_demo.yml"><img src="https://github.com/cherry-embedded/CherryFlash/actions/workflows/build_demo.yml/badge.svg"> </a>
</p>

CherryFlash 是一个小而美的 xSPI Serial Flash 驱动库。

## 特性

- 支持 SPI 线序：单线，双线，4 线
- 根据线序自动选择最优命令
- 支持基于 **SFDP** 标准的 nor flash
- 支持基于自定义参数表的 nand flash，见 **nandflash/devices/nand_chip_param.c**
- 支持 levelx NAND 适配层
- 支持 Dhara NAND 适配层

## 原生扇区存储和 Bouffalo 移植

- [Dhara 块设备服务](docs/native-sector.md)：以 NAND 主数据页为逻辑扇区，
  使用调用者提供的缓冲区，提供固定容量、显式恢复和可选的整次操作锁。
- [Bouffalo LHAL SPI 移植](port/bouffalo/README.md)：支持同步单线 mode 0/3，
  由调用者提供设备句柄，并支持共享总线的事务锁。
