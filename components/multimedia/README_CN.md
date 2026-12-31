# Multimedia 音频组件

[English](README.md)

## 录音与播放

[设备 API](xcodec/README_ZN.md) 以源码交付。启用 `CONFIG_FREERTOS=y` 和 `CONFIG_XCODEC_IO=y` 后，SDK 使用板级 Codec、LHAL、FreeRTOS 和 `components/utils/ring_buffer`。只做 PCM 录放时无需勾选软件算法。MiniALSA 暂存源码，不参加当前构建。

## 生成音频编解码静态库

从 SDK 根目录执行下面的命令，或进入 `components/multimedia/codecs/` 直接执行 `make`。默认目标为 BL618DG AP。使用 PATH 中的 SDK RISC-V 工具链，无需先配置应用。相对 `BUILD_DIR` 从组件目录计算。

~~~sh
make -C components/multimedia/codecs CHIP=bl618dg CPU_ID=ap
make -C components/multimedia/codecs CHIP=bl616 BUILD_DIR=build-bl616
make -C components/multimedia/codecs CHIP=bl616cl BUILD_DIR=build-bl616cl
~~~

每个芯片单独生成 `libbflb_audio_codec.a`，包含下表的 11 个模块。CMake 保留各模块私有的编译选项，将目标文件直接归入同一静态库。手动链接时使用 `-lbflb_audio_codec`。

- 编译输出为 `<BUILD_DIR>/build_multimedia/lib/<chip>/libbflb_audio_codec.a`。上面的命令分别生成 `bl618dg`、`bl616`、`bl616cl` 目录。
- `<BUILD_DIR>/build_multimedia/package/` 对应发布版 SDK 的 `components/multimedia/`，包含 `codecs/lib/<chip>/`、公开头文件、XCodec IO 源码和 SDK 接入文件。不同芯片或配置使用独立的构建目录。
- 默认按芯片选择短枚举库。若应用设置 `CONFIG_NO_SHORT_ENUMS=y`，打包也要设置该参数，库位于 `codecs/lib/<chip>/full-enums/`。BL618DG 默认目标为 AP，其他浮点 ABI 使用独立子目录，避免与 AP 混用。
- 从旧版升级时请重新生成并使用匹配当前芯片的库。预编译模式只查找对应芯片目录，缺库时会显示确切路径。

在 SDK 根目录执行 `make -C examples/audio/codecs test`，可直接在主机运行 [11 项软件自测](../../examples/audio/codecs/README_CN.md)。

## 应用选编

在应用 `defconfig` 中按需开启算法。下列配置在源码构建时只把 Opus 和 SpeexDSP 编入同一个库。

~~~make
CONFIG_MULTIMEDIA=y
CONFIG_OPUS=y
CONFIG_SPEEXDSP=y
~~~

应用执行 `make` 时，`library.mk` 先配置独立 CMake 工程，再把所选模块编入单库。SDK 只导入该库和所选模块的公开头目录。`CONFIG_VORBIS=y` 会自动选上 `CONFIG_OGG`。

要使用预编译库，将打包目录的内容放入发布版 SDK 的 `components/multimedia/`，应用保留算法选择并增加 `CONFIG_MULTIMEDIA_PREBUILT=y`。也可只把 `package/codecs/lib/` 放入现有源码树的 `components/multimedia/codecs/lib/`。找不到匹配的静态库时配置会失败并显示文件路径。

## 头文件和链接依赖

每个算法导出 `codecs/<模块>/include`，模块名为配置项去掉 `CONFIG_` 后的小写名称。SpeexDSP 额外导出 `codecs/speexdsp/include/speex`。私有路径相对各模块根目录。工具链头文件来自 BL618DG AP、GCC 14.3 对 512 个编译单元的预处理结果，不含标准库内部的间接引用。

| Kconfig | 应用头文件示例 | 构建私有搜索目录 | 工具链头文件 |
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

- 跨模块引用只有 Vorbis 使用 `ogg/ogg.h`、`ogg/os_types.h` 和 `ogg/config_types.h`。两者都在同一个库中。
- 算法构建不需要 SDK 设备驱动、FreeRTOS 或板级头文件。最终链接仍需要 C 运行库、数学库和编译器运行库。AMR、MP3 部分代码使用 C++11。SDK 的 Picolibc 适配提供 `__errno` 和 `stderr`。
- Vorbis 文件接口还可能使用 `fopen`、`fread`、`fseek`、`ftell` 和 `fclose`。没有文件系统时选用内存流或回调接口。
