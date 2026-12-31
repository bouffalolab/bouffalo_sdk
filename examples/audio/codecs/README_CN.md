# 音频编解码自测

[English](README.md)

`examples/audio/codecs` 使用内存中的固定码流和合成信号，调用 SDK 的 `libbflb_audio_codec.a`。主机和固件共用测试代码。无需麦克风、外部音频 Codec、音频文件或网络。

## 快速开始

在含算法源码的 SDK 中执行以下命令。主机需要 Make、CMake 3.15 或更新版本、C99 和 C++11 编译器。

~~~sh
cd examples/audio/codecs
make test
~~~

每项打印 `RUN` 和 `PASS` 或 `FAIL`。最终应看到 `[codecs] 11/11 passed`。失败会打印模块名称及源码行号，继续执行剩余项，最后返回非零状态。CTest 将整个程序视作一个测试，模块数以程序的汇总为准。可直接运行 `build/host/codecs_test` 复测。

## 构建命令

除 `make test` 外，先将 SDK 的 RISC-V 工具链加入 PATH。命令均在本目录执行。

| 命令 | 结果 |
| --- | --- |
| `make test` | 本机编译、链接并执行，生成 `build/host/lib/native/libbflb_audio_codec.a`。无需指定芯片或开发板。 |
| `make lib` | 默认生成 BL618DG AP 的 `build/archive/build_multimedia/lib/bl618dg/libbflb_audio_codec.a`。 |
| `make lib CHIP=bl616 BUILD_DIR=build-616` | 生成 BL616 的 `build-616/archive/build_multimedia/lib/bl616/libbflb_audio_codec.a`。 |
| `make lib CHIP=bl616cl BUILD_DIR=build-616cl` | 生成 BL616CL 的 `build-616cl/archive/build_multimedia/lib/bl616cl/libbflb_audio_codec.a`。 |
| `make test lib` | 先在主机自测，再生成默认 RISC-V 库。 |
| `make` | 生成 BL618DG AP 自测固件，默认 `BOARD=bl618dgdk`。 |
| `make CHIP=bl616 BUILD_DIR=build-616` | 生成 BL616 自测固件，默认 `BOARD=bl616dk`。 |
| `make CHIP=bl616cl BUILD_DIR=build-616cl` | 生成 BL616CL 自测固件，默认 `BOARD=bl616cldk`。 |

`make lib` 复用[组件构建入口](../../../components/multimedia/README_CN.md)，无需指定开发板。交付包位于 `<BUILD_DIR>/archive/build_multimedia/package/`。固件按 `CHIP` 选择 `codecs/lib/<chip>/libbflb_audio_codec.a`。打库和应用均使用 `CONFIG_NO_SHORT_ENUMS=y` 时，固件从芯片目录下的 `full-enums/` 取库。不同芯片的库独立打包，缺库时直接报告所需路径。更换芯片或从旧版升级时，请使用新的构建目录。

固件构建会在 `<BUILD_DIR>/build_out/` 输出 ELF 和 BIN。源码模式同时生成 `<BUILD_DIR>/build_multimedia/lib/<chip>/libbflb_audio_codec.a`。如需验证已有库，将打包的 `codecs/lib/` 复制到 `components/multimedia/codecs/lib/`，再用 `make CONFIG_MULTIMEDIA_PREBUILT=y BUILD_DIR=build-prebuilt`。仅提供预编译库的发行版可直接构建固件。`test` 和 `lib` 两个目标需要算法源码。

## 11 项测试覆盖范围

| 模块 | 验收条件 |
| --- | --- |
| AAC-LC | 解码 3 帧单声道 ADTS，每帧 1,024 点。检查 32 kHz、输入消耗和稳态 1 kHz 信号的平均绝对幅值及过零数。 |
| MP3 | 连续解码 3 帧，每帧 1,152 点。检查单声道、32 kHz、输入消耗及稳态 1 kHz 信号。 |
| AMR-NB | 8 种语音模式各解码 160 点，逐帧校验与 OpenCORE 参考 PCM16 的摘要。 |
| AMR-WB | 9 种语音模式各解码 320 点，按 OpenCORE 有效 14 位逐帧校验摘要。 |
| Opus | 8、12、16、24、48 kHz 分别测试 Audio、VoIP、Restricted Low Delay，共 15 组单声道编码和解码。检查帧长、幅值与 500 Hz 频率。 |
| Speex | 窄带、宽带、超宽带各做 6 帧编解码往返，检查帧长、幅值与频率。 |
| Ogg | 300 字节包封装，分开输入页头和数据。检查序列号、首尾标记和逐字节一致性。 |
| Vorbis | 编码完成后先释放编码器，再启动解码器，降低峰值内存。编码 1,024 点，解析三个头包，读回长标签，解码点数一致且信噪比大于 10 dB。 |
| SpeexDSP | 连续 10 帧从 48 kHz 重采样到 16 kHz，每帧 480 点转 160 点，保留 500 Hz 信号。 |
| Sonic | 2 倍速处理 3,200 点，输出 1,600 ± 80 点，检查音调。 |
| libfvad | 检查非法帧长、静音及合成活动信号的返回值。 |

前四个模块在当前 SDK 中仅有解码器。测试覆盖各模块的主要处理路径，未穷举全部码流格式、采样率组合或 API。固定测试向量已放在 `vectors/`。仅在重新生成向量时需要运行其中的 Python 脚本，依赖版本见脚本顶部。

## 板端验收

默认固件使用 FreeRTOS、TLSF、64 KiB 启动任务栈和 PSRAM。请选用能正确初始化 PSRAM 的板卡。以默认目标为例，将串口改成实际设备，其他目标需保持构建和烧录时的 `CHIP`、`BOARD`、`BUILD_DIR` 一致。

~~~sh
make
make flash COMX=/dev/ttyUSB0
~~~

复位后以 2,000,000 波特查看串口。确认 11 项各打印一次 `PASS`，汇总为 `11/11 passed`，无异常重启或内存分配失败。再次复位复验。主机自测和 CPU 仿真覆盖算法逻辑，板端启动、PSRAM 与 FreeRTOS 需在目标硬件上另行验收。
