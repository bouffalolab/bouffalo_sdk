**English | [简体中文](README_zh.md)**

<h1 align="center" style="margin: 30px 0 30px; font-weight: bold;">CherryFlash</h1>
<p align="center">
	<a href="https://github.com/cherry-embedded/CherryFlash/releases"><img src="https://img.shields.io/github/release/cherry-embedded/CherryFlash.svg"></a>
	<a href="https://github.com/cherry-embedded/CherryFlash/blob/master/LICENSE"><img src="https://img.shields.io/github/license/cherry-embedded/CherryFlash.svg?style=flat-square"></a>
	<a href="https://github.com/cherry-embedded/CherryFlash/actions/workflows/build_demo.yml"><img src="https://github.com/cherry-embedded/CherryFlash/actions/workflows/build_demo.yml/badge.svg"> </a>
</p>

CherryFlash is a tiny and beautiful xSPI Serial Flash library.

## Feature

- Support SPI line: single, dual io, qual io
- Automatically select the best command based on the spi line
- Support nor flash based on **SFDP** standard
- Support nand flash based on custom param table, see **nandflash/devices/nand_chip_param.c**
- Support levelx port for nand flash
- Support dhara port for nand flash

## Native-sector storage and Bouffalo port

- [Dhara block device](docs/native-sector.md): caller-owned storage with one
  NAND main page per logical sector, fixed capacity, explicit recovery and
  optional operation locking.
- [Bouffalo LHAL SPI port](port/bouffalo/README.md): synchronous single-line
  mode 0/3 transport, caller-owned handles and shared-bus transaction locking.
