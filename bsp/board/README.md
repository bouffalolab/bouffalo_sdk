# Adding a Board to the SDK

[Simplified Chinese](README_CN.md)

Place the board support package (BSP) and documentation in
`bsp/board/<board>/`. The directory name `<board>` matches the build
parameter `BOARD`.

## 1. Add board support

- Add a board `CMakeLists.txt` with the board sources, include paths, and
  build settings. The SDK uses `BOARD` to select the directory.
  [Board build entry point](CMakeLists.txt)
- Implement the board initialization. If the board reuses a compatible base
  BSP, include it from the new board's `CMakeLists.txt` and implement any GPIO
  pin multiplexing and peripheral initialization specific to the wiring.
- Define fixed pin assignments, active levels, and onboard device parameters
  in the board sources or configuration headers. Use `Kconfig.defconfig`
  for board-specific Kconfig defaults when needed.
  [Board Kconfig defaults](Kconfig)

## 2. Add the schematic

Place the board's schematic PDF in the board directory. Use a filename that
identifies the board and the verified schematic revision. If the filename
includes a date, use a format such as `<BoardName>_<Revision>_<YYYYMMDD>.pdf`.
If the revision is unconfirmed, indicate that in both board READMEs.

## 3. Write the board README files

Create or update the English `README.md` and Simplified Chinese
`README_CN.md` in the board directory. Link the two files at the top and
use relative links to the same schematic PDF in both.

| Section | Content |
| --- | --- |
| Board overview | Chip or module model, confirmed package, board support scope, `CHIP`, `BOARD`, `CPU_ID` where applicable, and a schematic link. |
| GPIO mapping | Schematic signal and board function for each SoC GPIO, in ascending order. Specify the reference for signal direction and any applicable active levels. |
| Peripheral hardware | Onboard device models and functions, plus pin assignments, supply, and signal limits for external interfaces. Identify device combinations verified on hardware. |
| Application configuration | Board defaults, options the application needs to enable, initialization functions, and any external devices or drivers selected to match the wiring. |
| Pin and peripheral sharing | Shared GPIOs, buses, or peripherals, and limits on simultaneous use. |
| Usage notes | Confirmed jumper settings, assembly options, wiring, and power-on or reset steps. |

## 4. Check the board information

Check pin assignments, devices, and active levels against the schematic,
the board GPIO initialization, and configuration headers. Base the
application instructions on the active configuration paths and defaults.
State what the SDK supports and what has been verified on hardware.

Match the GPIO tables, device models, configuration options, sharing limits,
and schematic revision across both READMEs. Verify that the relative links
open the intended files. Document discrepancies among the hardware
documentation, code, and board assembly, along with any unconfirmed details.
