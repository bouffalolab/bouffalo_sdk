# NetHub Documentation Entry

This directory is the example entry point for NetHub.

If you only need the fastest device build and flash flow, this README is
enough. For architecture, host bring-up, or USER virtual channel details,
continue with the documents under `docs/`.

## Current Support Snapshot

| Item | Current status |
| --- | --- |
| Default interface | `SDIO` |
| USB interface | `ECM + ACM`, with an optional SD card reader (`MSC`) on BL618DG AP |
| BL616 / BL618DG dual profile | `CONFIG_NETHUB_PROFILE_DUAL=y` enables boot-only SDIO/USB autodetect and locks the first effective host candidate |
| SPI interface | not implemented |
| USER virtual channel | end-to-end in-tree Host support is currently on `SDIO`; the USB ACM device path is implemented |
| Optional AT control solution | available through example composition, not a core NetHub dependency |
| Low power | see `docs/NetHub.md`, "Current Support Matrix" |

Important notes:

- `nethub` core does not directly depend on `ATModule`.
- If you only need the data-path, you can ignore the AT control solution.
- The current host Linux stack under
  `bsp/common/msg_router/linux_host/userspace/nethub` follows the default
  `SDIO` interface.

## Device Build

```bash
cd examples/wifi/nethub

# BL616
make CHIP=bl616 BOARD=bl616dk

# BL616CL
make CHIP=bl616cl BOARD=bl616cldk

# BL618DG
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
```

## Device Flash

```bash
cd examples/wifi/nethub
make flash CHIP=bl618dg COMX=/dev/ttyUSB0
```

## Optional USB SD Card Reader

`CONFIG_NETHUB_USB_MSC` defaults to `n`. Enable it with the BL618DG AP USB-only
profile to build an `ECM + command ACM + MSC` composite device:

```bash
cd examples/wifi/nethub
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap \
    CONFIG_NETHUB_DEV_SELECT=usb CONFIG_NETHUB_USB_MSC=y BUILD_DIR=build_usb_msc

make flash CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap \
    BUILD_DIR=build_usb_msc COMX=/dev/ttyACM0
```

The binary is `build_usb_msc/build_out/nethub_bl618dg_ap.bin`; flashing must
use the same `BUILD_DIR`. To persist the feature, set
`CONFIG_NETHUB_PROFILE_SDIO=n`, `CONFIG_NETHUB_PROFILE_USB=y`, and
`CONFIG_NETHUB_USB_MSC=y` in this demo's `defconfig`. In menuconfig, select
the USB profile, then enable the reader under
`NetHub demo options`.

| Function | Interfaces | Endpoints |
| --- | --- | --- |
| ECM network | 0/1 | IN 0x81, OUT 0x02, notification IN 0x85 |
| Command ACM | 2/3 | IN 0x83, OUT 0x04, notification IN 0x86 |
| SD card MSC | 4 | IN 0x87, OUT 0x08 |

The reader uses the board's default SDH pins and a real SD card. Firmware
does not mount the SD card's filesystem. It checks for media once per second
using SD commands, declares removal after two consecutive failures, and
updates SCSI readiness/capacity without USB re-enumeration. SD initialization
requests 50 MHz when supported (the current BL618DG divider yields 48 MHz).
The two 32 KiB transfer buffers use 64 KiB of payload RAM. Disabling the
feature excludes the reader sources, MSC class, buffers, and SDH pin setup
from the default build.

Low power stops the USB composite device and starts it again after wakeup.
Dual profile and
other chips are not supported by this option. SDH logs and USB debug traces
remain disabled in the reader configuration; normal startup/media messages
and actual errors are retained.

Reader code is shared with the standalone demo under
`examples/cherryusb/msc_card_reader_common/`; `app/src/app_usb_composite.c` owns USB
descriptors, function registration, and the generation-aware block callbacks.
An inactive ECM data interface now causes the NetHub RX task to wait before
retrying, so it cannot starve MSC when a host has no ECM driver. Windows MSC
enumeration, read/write performance, and simultaneous Linux ECM traffic still
require board testing after flashing.

The application owns the MSC BOT/SCSI class, media tracker, worker and both
32 KiB buffers. CherryUSB supplies its unchanged USB core/OSAL/device API;
`CONFIG_CHERRYUSB_DEVICE_MSC=n` prevents linking the stock class. SDH sources
also remain at the upstream version; polling and hotplug IRQ cleanup are in
the application backend.

Default detection is `CONFIG_MSC_READER_DETECT_GPIO=n`, with a 1000 ms
`CONFIG_MSC_READER_POLL_INTERVAL_MS` and two failed CMD13 probes for removal.
For a wired CD pin, add `CONFIG_MSC_READER_DETECT_GPIO=y` and
`CONFIG_MSC_READER_CD_GPIO=<pin>` to the build. The shared options also include
`CONFIG_MSC_READER_CD_ACTIVE_LOW` (default y) and
`CONFIG_MSC_READER_CD_DEBOUNCE_MS` (default 30). GPIO ISR work is limited to
notifying the application task; the task debounces and updates media state.
These options are under `NetHub demo options` in menuconfig.

## Key Configuration

Configuration entry:

- `examples/wifi/nethub/defconfig`

Important options:

- `CONFIG_NETHUB=y`
- `CONFIG_NETHUB_PROFILE_DUAL=y`
  - BL616 and BL618DG production option: compile SDIO and USB together, wait for the first effective host candidate, then lock one active host; after lock, the selected host follows its single-profile behavior
- `CONFIG_NETHUB_PROFILE_SDIO=y`
- `CONFIG_NETHUB_PROFILE_USB=y`
- `CONFIG_NETHUB_USB_MSC=y`
  - optional BL618DG AP USB SD card reader; disabled by default
- `CONFIG_NETHUB_PROFILE_SPI=y`
  - config symbol names use `PROFILE`; use SDIO-only, USB-only, or the dual profile option on BL616 and BL618DG
- `CONFIG_WL80211=y`
  - use the `wl80211` Wi-Fi backend
- `CONFIG_FHOST=y`
  - use the default `fhost` Wi-Fi backend
- `CONFIG_NETHUB_CTRLCHANNEL_USE_ATMODULE=y`
  - enable the optional example AT control solution
- `CONFIG_NETHUB_CTRLCHANNEL_USE_ATMODULE=n`
  - disable the optional AT control solution; `nethub_ctrl_*` returns
    unsupported and the host must provide any required private control flow
- `CONFIG_MR_VIRTUALCHAN=y`
  - required for the current in-tree SDIO USER virtual channel path
- `CONFIG_NETHUB_LOWPOWER_ENABLE=y`
  - enabled by default for `BL616`, `BL616CL`, and `BL618DG` when their low-power configuration is selected

About `CONFIG_NETHUB_AT_USE_VCHAN`:

- it still exists in the example configuration
- treat it as an example or legacy SDIO control path convention
- do not treat it as the selector that makes all backends share one
  finished control implementation

Current default example values include:

- `CONFIG_NETHUB_PROFILE_DUAL=n`
- `CONFIG_NETHUB_PROFILE_SDIO=y`
- `CONFIG_NETHUB_PROFILE_USB=n`
- `CONFIG_NETHUB_CTRLCHANNEL_USE_ATMODULE=y`
- `CONFIG_MR_VIRTUALCHAN=y`
- `CONFIG_NETHUB_AT_USE_VCHAN=n`
- `CONFIG_MR_TTY=n`

## Documentation Index

In-repo Markdown documents:

- `docs/NetHub.md`
- `docs/NetHubQuickBringup.md`
- `docs/NetHubArchitecture.md`
- `docs/NetHubVirtualChannel.md`

Online wiki:

- <https://docs.bouffalolab.com/index.php?title=NetHub>
- <https://docs.bouffalolab.com/index.php?title=NetHubQuickBringup>
- <https://docs.bouffalolab.com/index.php?title=NetHubArchitecture>
- <https://docs.bouffalolab.com/index.php?title=NetHubVirtualChannel>

Recommended reading order:

1. `docs/NetHubQuickBringup.md`
2. `docs/NetHub.md`
3. `docs/NetHubArchitecture.md`
4. `docs/NetHubVirtualChannel.md`
