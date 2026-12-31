# BL616CL dual-display configuration

[简体中文](README_CN.md)

These profiles reuse the `bl616cldk` BSP with external GC9A01 (240 × 240) and ST7796 (320 × 480) panels. Set `CHIP=bl616cl` and `BOARD=bl616cl_dual_display/<profile>`. The symbols ① and ② identify CS1 and CS2 on the round display module. Display 1 and display 2 indicate the order used by the application.

| Profile | Display 1 | Display 2 |
| --- | --- | --- |
| [`GC9A01x2_SPI`](GC9A01x2_SPI/Kconfig.defconfig) | GC9A01 ① · SPI0 | GC9A01 ② · SPI0 |
| [`GC9A01_SPI_ST7796_SPI`](GC9A01_SPI_ST7796_SPI/Kconfig.defconfig) | GC9A01 ① · SPI0 | ST7796 · SPI1 |
| [`GC9A01_SPI_ST7796_DBI`](GC9A01_SPI_ST7796_DBI/Kconfig.defconfig) | GC9A01 ① · SPI0 | ST7796 · DBI |

## Wiring

The numbers below are BL616CL GPIO numbers. CS and RST are active low. BL is active high. Turn off power before wiring, use each module's rated supply voltage and connect the grounds.

| Panel and interface | SCL / SCK | SDA / MOSI | D/C | CS | RST | BL |
| --- | --- | --- | --- | --- | --- | --- |
| GC9A01 ① · SPI0 | 17 | 15 | 20 | 16 | 21 | 4 |
| GC9A01 ② · SPI0 | 17 | 15 | 20 | 18 | 22 | 5 |
| ST7796 · SPI1 | 25 | 23 | 26 | 27 | 28 | 29 |
| ST7796 · DBI | 26 | 24 | 25 | 27 | 28 | 29 |

## Pin and peripheral sharing

- SPI0, SPI1 and four-wire DBI Type C all default to mode 0, 40 MHz and RGB565.
- The two GC9A01 panels share SPI0 clock, data and D/C on GPIO17, GPIO15 and GPIO20. Each has a separate GPIO chip select.
- When paired with an ST7796, the GC9A01 uses SPI0 and the ST7796 uses either SPI1 or DBI. SPI1 and DBI both use GPIO25 and GPIO26. Wire only the interface selected by the profile.

## Usage notes

Both ST7796 profiles disable inversion for the ST7796 and retain the GC9A01 defaults. If you pair a dual GC9A01 module with an ST7796, keep CS2 high and BL2 low on the unused panel.
