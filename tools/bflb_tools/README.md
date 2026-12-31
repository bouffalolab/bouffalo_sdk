<div align="center">

# Bouffalo Flash Tools

**Flashing, firmware post-processing and manufacturing tools for Bouffalo Lab chips**

[![License](https://img.shields.io/badge/license-Apache--2.0-brightgreen)](LICENSE)
[![Source](https://img.shields.io/badge/source-bouffalo_sdk-blue)](https://github.com/bouffalolab/bouffalo_sdk)

[Main SDK](https://github.com/bouffalolab/bouffalo_sdk) · [Documentation](https://bl-mcu-sdk.readthedocs.io/zh_CN/latest/) · [Forum](https://bbs.bouffalolab.com/)

</div>

---

This repository is the `tools/bflb_tools` subtree of [Bouffalo SDK](https://github.com/bouffalolab/bouffalo_sdk). It is synchronized automatically from the SDK's `master` branch by GitHub Actions after every update: each commit here is a snapshot of `bouffalo_sdk/tools/bflb_tools` with the SDK build glue (`flash_prog_cfg.py`, `project_flash.build`) excluded, and records the SDK commit it came from as `Source: bouffalolab/bouffalo_sdk@<sha>`.

> [!IMPORTANT]
> Do not edit this repository directly. Edits made only here are replaced by the next synchronization. Submit all changes — including changes to this README and `LICENSE` — to the `tools/bflb_tools` directory of [bouffalo_sdk](https://github.com/bouffalolab/bouffalo_sdk).

## Contents

| Directory | Description |
|---|---|
| [`bouffalo_flash_cube/`](bouffalo_flash_cube/) | Bouffalo Flash Cube GUI and CLI flasher (`BLFlashCube`, `BLFlashCommand`) with chip data, documentation and release notes. |
| [`bflb_fw_post_proc/`](bflb_fw_post_proc/) | Firmware post-processing tool for Bouffalo Lab images. |
| [`bouffalo_mfg_tool/`](bouffalo_mfg_tool/) | Bouffalo manufacturing (MFG) tool. |

## Synchronization

- Source: [`bouffalolab/bouffalo_sdk`](https://github.com/bouffalolab/bouffalo_sdk), directory `tools/bflb_tools/`.
- Workflow: [`.github/workflows/sync-bflb-tools.yml`](https://github.com/bouffalolab/bouffalo_sdk/blob/master/.github/workflows/sync-bflb-tools.yml).
- History is not carried over; a new commit is appended only when the exported `tools/bflb_tools` tree changes.

## License

This repository is released under the [Apache License 2.0](LICENSE), the same license as [Bouffalo SDK](https://github.com/bouffalolab/bouffalo_sdk/blob/master/LICENSE). Third-party components keep their own licenses.
