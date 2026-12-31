# CherryFlash source snapshot

- Repository: https://github.com/cherry-embedded/CherryFlash
- Revision: `5c11f004d0eae83099296ec1b9797313e39cc1c9`
- Upstream commit date: 2026-12-22
- Upstream version: 1.0.0
- SDK location: `components/fs/cherryflash`

Imported source files are unchanged from this revision. The snapshot contains
`chry_spi.h`, the NAND core and device tables, the NOR core, the Dhara adapter
and block device, `third_party/dhara`, `port/bouffalo`, and the associated
licenses, version and documentation files.

The LevelX adapter and library, other platform ports, platform demos, GitHub
workflow and repository tooling files are omitted because the SDK does not
build them. Keep the same import scope when updating to a newer revision and
review upstream changes to the imported paths. Preserve all license files and
copyright notices.

SDK build and configuration entries are in the parent `CMakeLists.txt` and
`Kconfig`. CherryFlash is selected independently of either filesystem. The
upstream port README describes the standalone `components/cherryflash`
installation; this SDK uses the location above. SDK FatFs integration remains
in `fatfs/port` and is enabled separately.
