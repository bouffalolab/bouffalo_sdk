# fatfs


## Support CHIP

| CHIP        | Remark |
|:-----------:|:------:|
| BL616/BL618 |        |
| BL618DG     |        |

## Compile

- BL616/BL618

```
make CHIP=bl616 BOARD=bl616dk
```

- BL618DG

```
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
```

## Flash

```
make flash CHIP=chip_name COMX=xxx # xxx is your com name
```

## SPI NAND

The default configuration uses SD and keeps the original SD format/write/read
example. Use a disposable card: an unformatted SD card is formatted, and
`test_file.txt` is replaced. Each cycle writes, reads and checks 1000 blocks of
32 KiB; five cycles run by default.

`nand.defconfig` selects SPI NAND instead of SD. It uses CherryFlash and Dhara
from `components/fs/cherryflash`, with one NAND page per logical sector and the
whole chip assigned to `/flash`. `fatfs_conf_user.h` keeps SD sectors at 512 bytes
and allows NAND sectors up to 4096 bytes. The same write/read/check test runs
on the selected medium; the example does not mount both media together.

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap DEFCONFIG=nand.defconfig BUILD_DIR=build_nand
```

As in the SDH path, the application configures the board pinmux, registers
its disk driver, then mounts the volume. For NAND it calls
`board_spi0_gpio_init()`, `fatfs_spi_nand_driver_register()` and `f_mount()`.
The NAND disk-initialize callback opens SPI0 at 8 MHz, probes the chip and
resumes Dhara. The board supplies the SPI0 pinmux. The single driver setting
`CONFIG_CHERRYFLASH_SPI_CS_PIN` selects the active-low software CS GPIO. Its
default matches DK wiring (GPIO16 for BL618DG, GPIO12 otherwise); override this
single driver setting for other boards or wiring layouts. There is no separate
application pin configuration.

For first use of blank NAND, explicitly add
`CONFIG_FATFS_EXAMPLE_NAND_FORMAT=y`. Formatting requires both
`FR_NO_FILESYSTEM` and an empty Dhara map. It never reformats a nonempty map.
This option is unnecessary when an existing filesystem mounts successfully.
The write test replaces `/flash/test_file.txt`; retain any needed data before
running it. Keep the chip geometry and Dhara capacity policy unchanged when
reopening existing data.

`TEST_DATA_SIZE`, `TEST_RW_CNT` and `TEST_CYCLE_NUM` may be overridden with C
compiler definitions for a shorter regression run; their defaults are unchanged.
Filesystem and NAND synchronization errors stop the test and are reported.
