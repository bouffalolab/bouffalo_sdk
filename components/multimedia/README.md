# Multimedia audio components

[中文](README_CN.md)

## PCM capture and playback

The [device API](xcodec/README.md) ships as source. Enable `CONFIG_FREERTOS=y` and `CONFIG_XCODEC_IO=y` for the board codec, LHAL, FreeRTOS and `components/utils/ring_buffer`. PCM IO works without selecting any software algorithm. MiniALSA remains in the source tree and is excluded from the build.

## Build the audio codec archive

Run these commands from the SDK root, or run `make` in `components/multimedia/codecs/` for BL618DG AP. Put the SDK RISC-V toolchain on PATH. No application configuration is needed. Relative `BUILD_DIR` paths start at the component directory.

~~~sh
make -C components/multimedia/codecs CHIP=bl618dg CPU_ID=ap
make -C components/multimedia/codecs CHIP=bl616 BUILD_DIR=build-bl616
make -C components/multimedia/codecs CHIP=bl616cl BUILD_DIR=build-bl616cl
~~~

Each chip gets one `libbflb_audio_codec.a` with all 11 modules listed below. CMake archives the objects directly and preserves private compiler flags. Use `-lbflb_audio_codec` for manual linking.

- The archive is at `<BUILD_DIR>/build_multimedia/lib/<chip>/libbflb_audio_codec.a`. The commands above generate `bl618dg`, `bl616` and `bl616cl` directories respectively.
- `<BUILD_DIR>/build_multimedia/package/` mirrors the SDK's `components/multimedia/`. It contains `codecs/lib/<chip>/`, public headers, XCodec IO source and SDK integration files. Use a fresh build directory for each configuration.
- Short enums are the default. Set `CONFIG_NO_SHORT_ENUMS=y` for both archive and application to select `codecs/lib/<chip>/full-enums/`. BL618DG defaults to AP. Alternate ABIs use separate subdirectories.
- When upgrading, regenerate the archive for your chip. The prebuilt mode looks only under the selected chip and reports the expected path if missing.

Run `make -C examples/audio/codecs test` from the SDK root to execute the [11 software self-tests](../../examples/audio/codecs/README.md) on the host.

## Select libraries in an application

For a source build containing only Opus and SpeexDSP in the archive, use the following application `defconfig`.

~~~make
CONFIG_MULTIMEDIA=y
CONFIG_OPUS=y
CONFIG_SPEEXDSP=y
~~~

During `make`, `library.mk` configures and builds the selected modules in a separate CMake project. The SDK imports one archive and public includes. `CONFIG_VORBIS=y` automatically selects `CONFIG_OGG`.

To use binary libraries, place the package contents under `components/multimedia/` in a distribution SDK. Alternatively copy only `package/codecs/lib/` into `components/multimedia/codecs/lib/` in the source SDK. Keep the algorithm selections and add `CONFIG_MULTIMEDIA_PREBUILT=y`. Configuration reports the exact path of any missing archive.

## Header and link dependencies

Each algorithm exports `codecs/<module>/include`, where the module is the lower-case Kconfig name without `CONFIG_`. SpeexDSP also exports `codecs/speexdsp/include/speex`. Private paths are relative to the module directory. Toolchain headers were traced across 512 translation units on BL618DG AP with GCC 14.3, excluding transitive dependencies inside system headers.

| Kconfig | Example public header | Private search paths | Toolchain headers |
|---|---|---|---|
| `CONFIG_AACDEC` | `pvmp4audiodecoder_api.h` | `src` | `stdbool.h`, `stdint.h`, `stdio.h`, `string.h` |
| `CONFIG_AMRNB` | `amrnb/amrdecode.h` | `src`, `src/common/include`, `src/dec/src`, `include/amrnb` | `stdlib.h`, `stdint.h`, `string.h` |
| `CONFIG_AMRWB` | `amrwb/pvamrwbdecoder_api.h` | `src`, `include/amrwb` | `stdint.h`, `string.h` |
| `CONFIG_PVMP3DEC` | `pvmp3dec/pvmp3decoder_api.h` | `include/pvmp3dec` | `stdint.h`, `string.h` |
| `CONFIG_OPUS` | `opus/opus.h` | `src`, `src/celt`, `src/silk`, `src/silk/float`, `src/silk/fixed`, `include/opus` | `limits.h`, `math.h`, `stdarg.h`, `stddef.h`, `stdint.h`, `stdio.h`, `stdlib.h`, `string.h` |
| `CONFIG_SPEEX` | `speex/speex.h` | `include/speex`, `src` | `math.h`, `stdint.h`, `stdio.h`, `stdlib.h`, `string.h` |
| `CONFIG_SPEEXDSP` | `speex/speex_resampler.h` | — | `limits.h`, `math.h`, `stdint.h`, `stdio.h`, `stdlib.h`, `string.h` |
| `CONFIG_VORBIS` | `vorbis/codec.h` | `src` | `errno.h`, `inttypes.h`, `limits.h`, `math.h`, `stddef.h`, `stdio.h`, `stdlib.h`, `string.h`, `sys/types.h` |
| `CONFIG_OGG` | `ogg/ogg.h` | — | `inttypes.h`, `limits.h`, `stddef.h`, `stdlib.h`, `string.h`, `sys/types.h` |
| `CONFIG_SONIC` | `sonic.h` | — | `limits.h`, `math.h`, `stdlib.h`, `string.h` |
| `CONFIG_LIBFVAD` | `fvad.h` | `src`, `src/vad`, `src/signal_processing` | `assert.h`, `stdbool.h`, `stddef.h`, `stdint.h`, `stdlib.h`, `string.h` |

- Vorbis uses `ogg/ogg.h`, `ogg/os_types.h` and `ogg/config_types.h`. This is the only cross-module header dependency. Both modules are in the same archive.
- The algorithms compile without SDK device, FreeRTOS or board headers. Final linkage requires the C, math and compiler runtimes. AMR and MP3 use C++11. The SDK Picolibc port provides `__errno` and `stderr`.
- The Vorbis file API can require `fopen`, `fread`, `fseek`, `ftell` and `fclose`. Use memory streams or callbacks when a filesystem is unavailable.
