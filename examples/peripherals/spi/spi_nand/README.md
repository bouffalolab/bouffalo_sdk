# Raw SPI NAND

This example uses CherryFlash directly to identify a SPI NAND and read the
first 16 bytes of block 0/page 0. The default does not program or erase NAND.
It does not use Dhara or a filesystem. For file operations, use
`examples/fatfs`.

## Dependencies and wiring

CherryFlash sources are included in the FS repository at
`components/fs/cherryflash`; no separate repository checkout is required.
The Bouffalo port uses synchronous single-line SPI0, mode 0, and an active-low
GPIO CS. WP/IO2 and HOLD/IO3 must be held high.

As in the other SPI examples, `main()` configures the SPI pins and obtains
the SPI0 device. It then selects the CherryFlash port frequency and SPI mode,
calls `chry_spi_init()`, identifies the NAND and reads one page prefix.
`chry_spi_init()` initializes the SPI controller through LHAL; no second
`bflb_spi_init()` call is needed. SYSINIT has already initialized the board
clocks and timer before `main()` runs.

`board_spi0_gpio_init()` supplies the SPI0 pinmux. The single driver setting
`CONFIG_CHERRYFLASH_SPI_CS_PIN` selects the active-low software CS GPIO. Its
default matches DK wiring (GPIO16 for BL618DG, GPIO12 otherwise); override this
single driver setting for other boards or wiring layouts. The example uses
8 MHz and has no separate application pin configuration.

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
```

## Explicit destructive block test

`CONFIG_SPI_NAND_EXAMPLE_TEST=y` erases one selected physical block, programs
one main page and reads it back for comparison. `TEST_BLOCK=-1` selects the
last physical block; a nonnegative value selects an exact block. For example:

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap BUILD_DIR=build_write \
  CONFIG_SPI_NAND_EXAMPLE_TEST=y CONFIG_SPI_NAND_EXAMPLE_TEST_BLOCK=1023
```

Only use a disposable block outside all filesystem partitions. The test reads
the chip-defined bad markers first and refuses an already-bad block or any
marker read/ECC failure. It writes only the main page, leaving spare/ECC bytes
untouched. It does not skip to a different block and does not erase the test
page again on exit. A successful run prints `Raw NAND block ...: PASS`,
`SPI NAND test success (0)` and `test end`.

To flash, use the normal SDK `make flash CHIP=... COMX=...` target.
