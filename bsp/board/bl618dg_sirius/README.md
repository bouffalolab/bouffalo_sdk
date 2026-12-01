# BL618DG Sirius board support

Build with `BOARD=bl618dg_sirius CHIP=bl618dg`. Use the same board selection
when building the AP and NP images.

This directory provides the board GPIO overlay. Other startup and platform
support is inherited from the shared BL618DG DK board.

The reference hardware reports `WB_16MB`. `PSRAM_LENGTH` defaults to
`0x1000000` bytes as the linker region, which applications can override.
Applications select PSRAM use and their AP/NP budget with `PSRAM_FOR_AP_SIZE`.

The board provides a DVP JPEG capture default through `Kconfig.defconfig`.

## GPIO mapping

| Function | GPIO assignment |
| --- | --- |
| UART0 console | TX 11, RX 42 |
| I2C0 | SDA 12, SCL 13 |
| CAN1 | RX 14, TX 15 |
| RF switch | 16; reserved for the application's RF configuration |
| ADC keys | 18, ADC0_CH3; `board_adc_gpio_init()` |
| Touch interrupt | 19; `board_touch_int_gpio_init()` |
| AuPWM | P 18, N 19; `board_audac_gpio_init()` |
| DSI backlight enable | 20, active high; controlled by the default DSI display |
| DSI, two data lanes | DN0 23, DP0 24, DN1 25, DP1 26, CLKN 27, CLKP 28 |
| I2S | FS 29, DI 30, DO 31, BCLK 32 |
| WS2812 / optional touch reset / BOOT | 33 |
| USB | DP 40, DM 41 |
| UART1 RS485 | RX 43, TX 44 |
| I2C2 alternate function | SDA 43, SCL 44; shared with RS485 |
| SD card, 1-bit | CMD 45, CLK 46, DAT0 47 |
| Camera / codec MCLK | 48, chip clock output 0 |
| DVP data | D0-D3 0-3, D4-D7 7-10 |
| DVP synchronization | HSYNC 4, VSYNC 5, PCLK 6 |

GPIO34-39 are available to the Flash interface; the overlay leaves them
untouched and does not force dual-line Flash mode.

## Shared connections

- GPIO48 is shared by the GC2145 and JY6316. `board_dvp_gpio_init()` and
  `board_i2s_codec_gpio_init()` select the I2S reference clock for MCLK:
  nominally 24.576 MHz for the 48 kHz audio family and 22.5792 MHz for the
  44.1 kHz family. DVP initialization configures the 48 kHz family and must
  not run while audio is active: it resets the PLL and overrides any 44.1 kHz
  family configuration. PLL reconfiguration interrupts the shared clock even
  when selecting the same rate; stop and reinitialize capture when changing
  rates.
  Both initializers route the GC2145 data and synchronization pins to DVP
  before enabling MCLK. Audio-only applications also need this: leaving the
  camera pins at their reset mux while the shared clock starts the sensor
  causes unstable PSRAM code reads on the reference hardware.
  `board_i2s_gpio_init()` configures only GPIO29-32 and preserves MCLK.
- DVP uses BCLK / 2 for its internal clock. `Kconfig.defconfig` supplies
  capture defaults of 1280x720. The GC2145 sensor configuration selects a
  DVP line-output FIFO threshold of 256 for this resolution.
- GPIO16 is connected to the RF switch. The GPIO helpers leave it untouched;
  the application must select the RF mode appropriate for the fitted module.
- The console connector GPIO11/42 belongs to AP UART0.
  `board_np_console_gpio_init()` leaves the pin mux untouched.
  UART1 is the RS485 peripheral on GPIO43/44; applications select the RS485
  pins explicitly.
- RS485 and I2C2 use the same GPIO43/44. The I2C2 helper only selects the
  alternate function; it does not disconnect the fitted RS485 circuitry.
- The SD helpers configure only CMD, CLK and DAT0. The SD-card stack defaults
  to `CONFIG_SDH_BUS_WIDTH_1LINE=y` when SD/SDIO host support is enabled.
  A separate host/device implementation must also select 1-bit operation.
  GPIO43/44 and GPIO48 are not SD data pins
  on this revision and are left untouched by SD initialization/deinitialization.
- GPIO33 is sampled as BOOT during reset and drives the WS2812 chain after
  startup. R132 is normally unpopulated; `board_touch_reset_gpio_init()` can
  control screen reset only when R132 is fitted, sharing it with WS2812 and
  BOOT. The default display does not drive a reset GPIO; check the fitted reset
  circuit and panel power-on reset requirements.
- The default DSI display controls GPIO20 as an active-high backlight. It shares
  Type-B DBI D/C, so the GPIO backlight is not selected by default for other
  display interfaces. `board_lcd_backlight_gpio_init()` remains available for
  applications that do not use the display framework.
- Legacy LCD applications include `board_lcd_config.h` for the reset and
  backlight wiring. Panel selection and framebuffer mode remain application
  choices; including the header does not initialize the display.
- GPIO18/19 are shared by AuPWM, ADC keys and touch interrupt. Choose the
  matching resistor population and initialize only the function being used.
- I2C0 is shared by the camera, touch controller, ICM-42688-P, BMM150 and audio
  codecs. IMU and magnetometer acquisition uses polling; no interrupt GPIOs
  are assigned. Serialize transfers when several tasks share the bus.
- `AUDIO_CODEC_JY6316_ENABLE` names the SDK composite driver for the JY6311
  DAC and JY6166 ADC pair. Capture slot roles depend on the application's
  codec configuration; set the microphone/reference masks for that mode.
