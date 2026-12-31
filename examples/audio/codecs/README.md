# Audio codec self-test

[中文](README_CN.md)

This example exercises the SDK's `libbflb_audio_codec.a` with in-memory bitstreams and synthetic signals. The host and firmware use the same tests. No microphone, external audio codec, audio files or network connection are required.

## Run on a development host

Use a source SDK, Make, CMake 3.15 or later and C99 and C++11 compilers.

~~~sh
cd examples/audio/codecs
make test
~~~

Each module prints `RUN` followed by `PASS` or `FAIL`. Expect `[codecs] 11/11 passed`. On failure the runner prints the module and source line, finishes the other tests and returns a nonzero status. CTest counts the entire program as one test. To repeat the run directly, use `build/host/codecs_test`.

## Build options

Run the commands below in this directory. Cross builds require the SDK RISC-V toolchain on PATH.

| Command | Result |
| --- | --- |
| `make test` | Build and run natively, producing `build/host/lib/native/libbflb_audio_codec.a`. No chip or board selection needed. |
| `make lib` | Build the BL618DG AP archive at `build/archive/build_multimedia/lib/bl618dg/libbflb_audio_codec.a`. |
| `make lib CHIP=bl616 BUILD_DIR=build-616` | Build `build-616/archive/build_multimedia/lib/bl616/libbflb_audio_codec.a`. |
| `make lib CHIP=bl616cl BUILD_DIR=build-616cl` | Build `build-616cl/archive/build_multimedia/lib/bl616cl/libbflb_audio_codec.a`. |
| `make test lib` | Run the native suite, then generate the default RISC-V archive. |
| `make` | Build BL618DG AP firmware with `BOARD=bl618dgdk` by default. |
| `make CHIP=bl616 BUILD_DIR=build-616` | Build BL616 firmware with `BOARD=bl616dk` by default. |
| `make CHIP=bl616cl BUILD_DIR=build-616cl` | Build BL616CL firmware with `BOARD=bl616cldk` by default. |

`make lib` uses the [component build](../../../components/multimedia/README.md) without a board selection. Find the SDK package under `<BUILD_DIR>/archive/build_multimedia/package/`. Firmware uses `CHIP` to select `codecs/lib/<chip>/libbflb_audio_codec.a`. Set `CONFIG_NO_SHORT_ENUMS=y` for both archive and application to use the `full-enums/` subdirectory. Packages keep each chip separate and report the missing file if a chip is absent. Use fresh build directories when switching chips or upgrading from the previous layout.

Firmware builds generate ELF and BIN files under `<BUILD_DIR>/build_out/`. Source builds also create `<BUILD_DIR>/build_multimedia/lib/<chip>/libbflb_audio_codec.a`. To test a prebuilt archive, copy the packaged `codecs/lib/` into `components/multimedia/codecs/lib/` and run `make CONFIG_MULTIMEDIA_PREBUILT=y BUILD_DIR=build-prebuilt`. Binary SDK distributions can build the firmware directly. The `test` and `lib` targets require the algorithm sources.

## Test coverage

| Module | Checks |
| --- | --- |
| AAC-LC | Three mono ADTS frames at 32 kHz, 1,024 samples each. Check bytes consumed, mean absolute amplitude and zero crossings of the settled 1 kHz tone. |
| MP3 | Three consecutive mono frames at 32 kHz, 1,152 samples each. Check bytes consumed and the settled 1 kHz tone. |
| AMR-NB | All eight speech modes. Compare each 160-sample PCM16 frame checksum to the OpenCORE reference. |
| AMR-WB | All nine speech modes. Compare each 320-sample frame checksum using the 14 significant bits of OpenCORE output. |
| Opus | Mono encode and decode at 8, 12, 16, 24 and 48 kHz in Audio, VoIP and Restricted Low Delay modes. Check frame length, amplitude and 500 Hz pitch across all 15 cases. |
| Speex | Six frames each in narrowband, wideband and ultra-wideband. Check decoded length, amplitude and pitch. |
| Ogg | Pack 300 bytes, deliver the page header and payload separately, then verify serial number, stream flags and byte-for-byte equality. |
| Vorbis | Release the encoder before starting the decoder to limit peak heap usage. Encode 1,024 samples, parse three headers and recover a long tag. Require matching decoded length and SNR above 10 dB. |
| SpeexDSP | Resample ten 480-sample frames at 48 kHz to 160 samples each at 16 kHz, preserving the 500 Hz tone. |
| Sonic | At 2x speed, require 1,600 ± 80 output samples from 3,200 input samples and verify pitch. |
| libfvad | Check invalid frame length, silence and synthetic signal detection. |

The first four modules provide decoders only in this SDK. These cases exercise the main paths of each module. They do not exhaust all bitstream formats, parameter combinations or APIs. The fixtures are checked into `vectors/`. The Python scripts there and the external tools listed in their docstrings are only needed to regenerate them.

## Board test

Firmware uses FreeRTOS, TLSF, a 64 KiB startup task stack and PSRAM. Choose a board with working PSRAM. For the default target, replace the example port below with the actual serial device. Keep `CHIP`, `BOARD` and `BUILD_DIR` consistent between build and flash.

~~~sh
make
make flash COMX=/dev/ttyUSB0
~~~

Reset and monitor the console at 2,000,000 baud. Verify one `PASS` per module, the `11/11 passed` summary and no allocation failures or unexpected resets. Repeat after another reset. Verify board startup, PSRAM and FreeRTOS separately on hardware.
