# BL616CL Dock board

[简体中文](README_CN.md)

## Board overview

Dock is a peripheral expansion board for a BL616CL host. It connects to the host through board-to-board connectors and provides UART1, PWM outputs, two adjustable GPADC inputs, an I2C EEPROM and IMU, a PDM microphone header, and an audio amplifier. The host board or module part number and the BL616CL package are pending confirmation.

Build a compatible SDK application with `make CHIP=bl616cl BOARD=bl616cl_dock`. BL616CL builds omit `CPU_ID`. The BSP reuses the `bl616cldk` startup, clock, memory, and linker setup. Dock-specific pin initialization is in [board_gpio_overlay.c](board_gpio_overlay.c).

[BL616CL Dock V1.0 schematic](BL616CL_Dock_V1.0_20261209.pdf)

## GPIO mapping

Directions are relative to the BL616CL. Parentheses identify the peripheral signal where the schematic uses a generic GPIO label.

| GPIO | Signal | Board use |
| --- | --- | --- |
| 6 | `GPIO6` | GPADC channel 6 input on J12 pin 1 |
| 7 | `GPIO7` | GPADC channel 7 input on J12 pin 4 |
| 8 | `GPIO8` | D9 LED output, active low |
| 11 | `GPIO11` (`SDA`) | I2C0 bidirectional data for the EEPROM and IMU |
| 14 | `GPIO14` | PDM microphone clock output on J1 pin 4 |
| 15 | `GPIO15` | PDM microphone data input on J1 pin 5 |
| 16 | `GPIO16` (`UART1_TX`) | UART1 transmit on J10 pin 1 |
| 17 | `GPIO17` (`UART1_RX`) | UART1 receive on J10 pin 2 |
| 20 | `GPIO20` (`SCL`) | I2C0 controller clock for the EEPROM and IMU |
| 22 | `GPIO22` | PWM0 channel 2 output on J2 pin 2 and J11 pin 3 |
| 23 | `GPIO23` | PWM0 channel 3 output on J2 pin 3 and J11 pin 5 |
| 24 | `GPIO24` | PWM0 channel 0 output on J2 pin 4 and J11 pin 7 |
| 25 | `GPIO25` | PWM0 channel 1 output on J2 pin 5 and J11 pin 9 |
| 30 | `GPIO30` (`PWM_P`) | Positive AUPWM output to the audio amplifier |
| 31 | `GPIO31` (`PWM_N`) | Negative AUPWM output to the audio amplifier |
| 34 | `TXD` (`UART0_TX`) | Host UART0 transmit for the default serial console |
| 35 | `RXD` (`UART0_RX`) | Host UART0 receive for the default serial console |

## Peripheral hardware

| Peripheral | Hardware |
| --- | --- |
| EEPROM | AT24C02-SSHM (U11) on I2C0, 7-bit address `0x50`. The write-protect pin is tied low. |
| IMU | LSM6DS3 (U12) on I2C0, 7-bit address `0x6A`. INT1 and INT2 are unconnected in the schematic. |
| GPADC | RV1 and RV2 are 3296P-1-103LF trimmers. J12 connects their wipers to the two GPADC inputs through jumpers. |
| Audio input | J1 connects an external PDM microphone. Pin 1 is 3.3 V, pin 2 is GND, pin 3 is unconnected, and pins 4 and 5 are CLK and DATA. The microphone module part number is pending confirmation. |
| Audio output | NS4510C differential speaker amplifier (U14) powered by 5 V. J8 pin 2 is `SP_P` and pin 1 is `SP_N`. |
| UART1 | J10 pins 1 through 4 are TX, RX, 3.3 V, and GND. |

## Application configuration

The application selects the peripherals it uses. Dock uses the SDK's common configuration defaults.

| Function | Configuration and initialization |
| --- | --- |
| UART1 | Call `board_uartx_gpio_init()` and configure `uart1` for the required baud rate and frame format. |
| I2C0 | Call `board_i2c0_gpio_init()` and configure `i2c0` as the controller for the EEPROM or IMU. |
| PWM0 | Call `board_pwm_gpio_init()` and configure the desired PWM0 channel, frequency, and duty cycle. |
| GPADC | Call `board_adc_gpio_init()` and select external channel 6, channel 7, or both. |
| Audio input | Call `board_auadc_gpio_init()` and select the AUADC PDM input channel to match the attached microphone. |
| Audio output | Call `board_audac_gpio_init()` and use `AUDAC_OUTPUT_MODE_PWM` for speaker playback. |
| LED | Call `board_led_gpio_init()`. Drive GPIO8 low to turn D9 on. |

## Pin and peripheral sharing

- The EEPROM and IMU share I2C0 on GPIO11 and GPIO20. Access each device at its own 7-bit address.
- GPIO22 through GPIO25 carry the same four PWM0 outputs on J2 and J11. Each signal is shared by both headers.

## Usage notes

- For UART1 communication, use a 3.3 V serial interface, cross TX and RX, and connect GND. For local loopback, short J10 pins 1 and 2.
- To sample RV1 and RV2, bridge J12 pins 1 and 2 for channel 6 and pins 3 and 4 for channel 7. Keep the input voltage within the configured GPADC range.
- Connect the speaker across J8 pins 2 and 1. The two pins are the differential speaker outputs.
