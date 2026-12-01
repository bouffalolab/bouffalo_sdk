# coremark


## Support CHIP

| CHIP              | Remark |
|:-----------------:|:------:|
| BL602/BL604       |        |
| BL702/BL704/BL706 |        |
| BL702L/BL704L     |        |
| BL616/BL618       |        |
| BL618DG           |        |

## Compile

- BL602/BL604

```
make CHIP=bl602 BOARD=bl602dk
```

- BL702/BL704/BL706

```
make CHIP=bl702 BOARD=bl702dk
```

- BL702L/BL704L

```
make CHIP=bl702l BOARD=bl702ldk
```

- BL616/BL618

```
make CHIP=bl616 BOARD=bl616dk
```

- BL618DG

```
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=np
```

## Flash

```
make flash CHIP=chip_name COMX=xxx # xxx is your com name
```

## BL618DG AP performance configuration

The standard BL618DG build command above enables the performance profile on
B0 AP with the standard linker layout. The example uses `-O3` as its base
optimization level and appends `-Ofast`, the 32-bit 900-series compiler tuning
from the [Nuclei SDK](https://github.com/Nuclei-Software/nuclei-sdk/blob/master/application/baremetal/benchmark/coremark/toolchain_nuclei_gnu.mk),
and `-fjump-tables` to the six CoreMark source files. The linker places their
code, constants and jump tables in cached on-chip RAM (OCRAM). The effective
options are listed in [CMakeLists.txt](CMakeLists.txt) and printed by the benchmark.

### Reproduce the result

Use GCC 14.3.0 and the BL618DG AP build command above from this example directory.
The reference runs used Zephyr SDK 1.0.0-rc1. For the same toolchain, pass
`CROSS_COMPILE=/path/to/bin/riscv64-zephyr-elf-` to the build command.

Flash the generated image and reset the board. Replace the port as needed.

```sh
../../tools/bflb_tools/bouffalo_flash_cube/BLFlashCommand-ubuntu \
    --interface=uart --baudrate=2000000 --port=/dev/ttyACM0 \
    --chipname=bl618dg --cpu_id=ap \
    --config=build/flash_prog_cfg.ini --reset
```

Open the UART at 2,000,000 baud immediately after flashing. Press RESET with the
console open to capture the complete output. Check for
`Correct operation validated` and read `Iterations/Sec` for the score. Divide
the score by the AP frequency in MHz to obtain CoreMark/MHz.

### Reference measurements

These runs used one context, stack data, the 2K performance seeds and an AP
frequency of about 638.975 MHz. Each run lasted over 10 seconds and passed CRC
validation. Scores can vary with the toolchain, clock and firmware layout.

| Configuration                                                   | CoreMark | CoreMark/MHz |
| --------------------------------------------------------------- | -------: | -----------: |
| Baseline `-Os`, Flash XIP, recalculated using millisecond ticks |  2113.72 |        3.308 |
| `-O3`, Flash XIP                                                |  2440.02 |        3.819 |
| Nuclei 900 compiler tuning, Flash XIP                           |  2913.75 |        4.560 |
| Nuclei 900 compiler tuning, OCRAM                               |  3254.94 |        5.094 |
| Nuclei 900 compiler tuning, OCRAM and Zba/Zbb/Zbs               |  3244.91 |        5.078 |
| Nuclei 900 compiler tuning, OCRAM and jump tables               |  3426.22 |        5.362 |
| Nuclei 900 compiler tuning, OCRAM, jump tables and Zba/Zbb/Zbs  |  3415.11 |        5.345 |
| Default performance profile, verified on 2026-11-26             |  3440.76 |        5.385 |

To build the original Flash XIP configuration for comparison, use a separate
build directory.

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap BUILD_DIR=build_baseline \
    CONFIG_COREMARK_BL618DG_AP_PERFORMANCE=n
```
