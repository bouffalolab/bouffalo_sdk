<div align="center">

# Bouffalo SDK Drivers

**Driver layer of the Bouffalo SDK for every Bouffalo Lab RISC-V chip**

[![License](https://img.shields.io/badge/license-Apache--2.0-brightgreen)](LICENSE)
[![Source](https://img.shields.io/badge/source-bouffalo_sdk-blue)](https://github.com/bouffalolab/bouffalo_sdk)

[Main SDK](https://github.com/bouffalolab/bouffalo_sdk) · [Documentation](https://bl-mcu-sdk.readthedocs.io/zh_CN/latest/) · [Forum](https://bbs.bouffalolab.com/)

</div>

---

This repository holds the `drivers/` subtree of [Bouffalo SDK](https://github.com/bouffalolab/bouffalo_sdk). It is synchronized automatically from the SDK's `master` branch by GitHub Actions after every update: each commit here is a snapshot of `bouffalo_sdk/drivers` and records the SDK commit it came from as `Source: bouffalolab/bouffalo_sdk@<sha>`.

> [!IMPORTANT]
> Do not edit this repository directly. Edits made only here are replaced by the next synchronization. Submit all changes — including changes to this README and `LICENSE` — to the `drivers/` directory of [bouffalo_sdk](https://github.com/bouffalolab/bouffalo_sdk).

## Contents

| Directory | Description |
|---|---|
| [`lhal/`](lhal/) | Low-Level Hardware Abstraction Layer: one peripheral driver API (GPIO, UART, SPI, I2C, DMA, ADC, PWM, USB, flash, ...) shared by all supported chips. |
| [`soc/`](soc/) | Chip-specific SoC drivers: `std` (per-chip standard drivers and ROM support) and `phyrf` (RF libraries) for BL602, BL702/BL702L, BL616/BL616CL and BL618DG. |
| [`rfparam/`](rfparam/) | RF parameter adapter, parameter tables, and efuse/OTP handling for the wireless chips. |
| [`sys/`](sys/) | System drivers: low-power wakeup/firmware, power management and wireless coexistence support. |

## Supported chips

BL602, BL702, BL702L, BL616, BL616CL, BL618M/BL618DG.

## Synchronization

- Source: [`bouffalolab/bouffalo_sdk`](https://github.com/bouffalolab/bouffalo_sdk), directory `drivers/`.
- Workflow: [`.github/workflows/sync-drivers.yml`](https://github.com/bouffalolab/bouffalo_sdk/blob/master/.github/workflows/sync-drivers.yml).
- History is not carried over; a new commit is appended only when the `drivers/` tree changes.

## License

This repository is released under the [Apache License 2.0](LICENSE), the same license as [Bouffalo SDK](https://github.com/bouffalolab/bouffalo_sdk/blob/master/LICENSE). Third-party components keep their own licenses.
