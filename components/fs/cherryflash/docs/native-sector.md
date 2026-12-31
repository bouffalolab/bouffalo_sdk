# Native-page NAND block device

`nandflash/dhara_chry_nandflash_blockdev.[ch]` adds a serialized block-device
service above the existing CherryFlash Dhara adapter. It uses the existing
`third_party/dhara` source tree; it does not introduce another Dhara copy or a
second NAND translation layer.

The application initializes the physical NAND with `chry_nandflash_init()`, then
opens a partition with `dhara_chry_nandflash_blockdev_open()`. One logical sector
is one physical **main page**, excluding spare bytes. A 2048-byte-page device
therefore exports 2048-byte sectors, and a 4096-byte-page device exports 4096-byte
sectors. `read(..., sector, count, data)` and `write()` use these units. The
caller supplies `count * sector_size` accessible bytes. There is no implicit
512-byte conversion, partial-sector cache, LevelX layer or legacy disk format
conversion.

Logical sector count is fixed by partition geometry, garbage-collection ratio
and a reserved bad-block budget; discovering another bad block does not silently
change the filesystem's sector count. `reserved_bad_blocks == 0` selects the
greater of `DHARA_MAX_RETRIES` and 5% of partition blocks rounded up. An explicit
nonzero budget overrides that policy. Keep this setting stable across reopen.
If Dhara's observed usable capacity falls below the exported fixed count,
further writes fail with `FULL`, existing-session reads remain available, and
reopen fails with `FULL`. The application must recover the volume explicitly.
Sync still attempts to drain pending Dhara metadata, then reports `FULL` if the
budget was exhausted, including a failure discovered during sync itself. Close
retains the opened context and buffers on that error; stop users and explicitly
recover/discard the session after extracting any needed readable data.

## Buffer and ownership contract

The caller zero-initializes the device context before its first open and owns
all memory. No block-device operation allocates memory. Keep the NAND context,
SPI host context, device context and both workspaces alive until close succeeds:

| Workspace | Minimum bytes | Purpose |
| --- | --- | --- |
| `page_buffer` | `chip->page_size + chip->spare_size` | Physical I/O staging, including the programmed-page spare tag |
| `map_buffer` | `chip->page_size` | Dhara journal metadata |

The two declared buffer extents must not overlap one another or the device
context. Read/write/info output buffers must not overlap the device context or
either workspace. Size and pointer-range overflow are rejected. The service
cannot discover the actual allocation size behind a caller pointer; passing a
512-byte allocation for one 2048-byte logical sector is a caller error.

The transport defines DMA alignment, accessible-memory and cache-maintenance
requirements. Supply a `page_buffer` satisfying that transport's requirements.
The generic service does not assume a particular cache-line size or silently
allocate a bounce buffer. Application read/write buffers are copied through the
physical staging buffer and do not go directly to SPI DMA.

Only one service may own a given NAND partition. Do not concurrently use raw
NAND APIs, another Dhara map or another filesystem over the same partition.

## Locking and lifecycle

`lock` and `unlock` are optional **paired, infallible** callbacks. They protect a
complete block operation, including all sectors in a multi-sector request and
all Dhara recovery/garbage-collection steps. They must not be the same
nonrecursive mutex already taken by the physical SPI transport. If callbacks
are absent, the caller serializes all operations. Creation, close and recovery
of the device context require exclusive lifecycle access in either case. A
callback unable to obtain its lock must not return to the service as though it
had acquired it.

Opening an already open device fails. Open validates geometry, partition bounds
and workspaces before any media access. A successful resume reads the existing
map. If Dhara cannot locate a checkpoint, open scans **every main and spare
byte of every good block** before accepting an empty map. Factory-bad blocks
are skipped according to the existing adapter's marker policy. Any programmed
byte on otherwise checkpoint-free media causes a recovery error. An ECC or
transport failure causes open to fail. Opening never erases, programs or formats
media; a first open on empty NAND may take a full-partition read scan.

Keep partition bounds, physical page geometry and nonzero `gc_ratio` unchanged
when reopening existing media. A changed configuration is not a disk migration.
The service does not embed a separate partition descriptor on NAND.

`sync()` makes successful writes durable according to Dhara's contract.
`close()` synchronizes first and clears the opened flag only after success. A
failed close leaves the device open, allowing inspection of its error state.
Multi-sector requests are sequential; an error may occur after a prefix of the
request has completed. Filesystems remain responsible for their own transaction
and metadata-consistency rules.

## Errors and recovery

All operations return zero on success. Errors retain negative CherryFlash
transport status values when applicable:

| Result | Meaning |
| --- | --- |
| `-CHRY_SPI_ERR_INVAL` | Invalid arguments, invalid geometry or overlapping workspace |
| `-CHRY_SPI_ERR_RANGE` | Invalid partition, insufficient workspace or sector range |
| `-CHRY_SPI_ERR_IO`, `-CHRY_SPI_ERR_TIMEOUT` | Transport failure; physical recovery and map reopen are required |
| `-CHRY_SPI_ERR_ECC` | Uncorrectable media read |
| `DHARA_CHRY_NANDFLASH_ERR_STATE` | Device is not open, or already open during open |
| `DHARA_CHRY_NANDFLASH_ERR_FULL` | Dhara map/journal capacity exhausted |
| `DHARA_CHRY_NANDFLASH_ERR_BAD_BLOCK` | Bad-block recovery budget exhausted |
| `DHARA_CHRY_NANDFLASH_ERR_RECOVERY` | Existing nonblank media cannot be safely resumed |

The adapter's sticky transport result takes precedence even if a Dhara callback
has no error return value. Once sticky transport failure occurs, later I/O and
sync fail without further media access. A transport timeout is not evidence of
a defective NAND block and does not trigger block retirement. Actual device
program/erase failure status remains a media error; Dhara can retire and replace
that block using its existing algorithm.

After transport failure, stop users, recover/reinitialize the physical NAND,
discard the failed in-memory block-device context, zero-initialize a new context
and reopen the same partition. Unsynchronized writes might be lost or might have
reached an automatic checkpoint. Do not clear only `io_error` and continue using
the interrupted Dhara map. `get_info()` remains available for diagnostics while
a successfully opened session has a sticky error.

Formatting is an explicit application/filesystem decision and must not be an
automatic response to an open error. This service intentionally has no erase-all
or implicit format operation.

A persistent uncorrectable orphan row can prevent later Dhara collection or
sync. That media error is propagated and the opened context is retained for
diagnosis. Recover or extract durable data before attempting additional writes
to damaged media.
