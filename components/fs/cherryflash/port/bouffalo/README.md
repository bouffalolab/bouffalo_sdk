# Bouffalo LHAL SPI port

This port uses the synchronous LHAL SPI master interface, an active-low GPIO
chip select and the monotonic microsecond timer. It has no board pin table,
global host instance, allocator or operating-system dependency.

## Supported transport

* Single-line command, address and data phases; 8-bit, MSB-first transfers.
* SPI mode 0 or 3, a zero to four byte big-endian address, optional dummy bytes
  and optional read or write data under one continuous GPIO CS assertion.
* Command-only requests, including write-enable and reset with no data.
* Unaligned and read-only write buffers. Polling uses byte accesses; no DMA
  buffer alignment or cache maintenance is required.

DMA, dual, quad, octal and other SPI modes return `-CHRY_SPI_ERR_SUPPORT`.
They must not be advertised by a host using this port. Synchronous SIO is the
initial implementation; DMA and multiline operation need separate hardware
validation before being added.

Each request's frequency is passed to LHAL; the controller may round it to a
supported clock divider. The application must choose a frequency supported by
its controller, wiring and flash. The NAND core also caps the operating
frequency at the detected device profile's limit. `-ETIMEDOUT` from LHAL maps to
`-CHRY_SPI_ERR_TIMEOUT`; other LHAL failures map to `-CHRY_SPI_ERR_IO`.

## Integration

In Bouffalo SDK, place this repository at `components/cherryflash`, source
`port/bouffalo/Kconfig` from the component menu and add `port/bouffalo` as a
CMake subdirectory when `CONFIG_CHERRYFLASH` is enabled. Select
`CONFIG_CHERRYFLASH_NAND` for physical NAND access and
`CONFIG_CHERRYFLASH_DHARA` for the native-page block service. Do not build a
second Dhara adapter defining the same `dhara_nand_*` callbacks.

Compile `chry_spi_port_bflb.c` with the CherryFlash root and this directory on
the include path. LHAL must provide `bflb_spi.h`, `bflb_gpio.h` and
`bflb_mtimer.h`, plus these functions:

```
bflb_spi_init
bflb_spi_deinit
bflb_spi_feature_control   (SPI_CMD_SET_CS_DISABLE)
bflb_spi_poll_exchange
bflb_gpio_init
bflb_gpio_set
bflb_gpio_reset
bflb_mtimer_get_time_us
```

The caller obtains the SPI and GPIO device handles and configures the SPI
clock, MOSI and MISO pinmux before initialization. It also initializes the
platform timer. Do not assign the CS pin to the SPI hardware CS function.
`chry_spi_cs_init()` sets the inactive output latch before enabling GPIO output.

For example, after obtaining `spi` and `gpio` and configuring their pins:

```c
#include "chry_spi_port_bflb.h"
#include "chry_nandflash.h"

static chry_spi_bflb_port_t port;
static struct chry_spi_host host;
static chry_nandflash_t flash;

int flash_init(struct bflb_device_s *spi, struct bflb_device_s *gpio,
               uint16_t cs_pin)
{
    port.spi = spi;
    port.gpio = gpio;
    port.frequency = 8000000;
    host.iomode = CHRY_SPI_IOMODE_SINGLE;
    host.format = CHRY_SPI_FORMAT_MODE0;
    host.dma_enable = false;
    host.user_data = &port;

    int ret = chry_spi_init(&host);
    if (ret) {
        return ret;
    }
    ret = chry_nandflash_init(&flash, &host, cs_pin, 8000000);
    if (ret) {
        chry_spi_deinit(&host);
    }
    return ret;
}
```

Zero-initialize each context before first use. A zero initial `frequency`
selects 8 MHz; `format` and `initialized` are port-maintained state. Keep the
host, port and device handles valid throughout use. Init, deinit and changes
to the host/context require exclusive access.

## Concurrency and shared controllers

For a shared SPI controller, provide both `port.lock` and `port.unlock`, with
`port.lock_ctx` as their argument. The callbacks serialize one entire CS
transaction, including restoring the controller frequency, format and manual
CS mode. Every operation restores those settings when callbacks are supplied,
because another client may have changed them. All users of the same controller
must participate in that same bus lock. The callbacks must complete normally
and must not invoke CherryFlash recursively.

The bus lock alone does not serialize complete flash operations. NAND cache
state spans commands such as page-read/cache-read and load/program-execute.
Separately serialize complete NAND, NOR, Dhara or LevelX operations that share
one flash device. A dedicated controller with a single serialized caller may
leave both callbacks null. Multiple independent hosts use separate contexts.
