# 音频示例

[English](README.md)

| 示例 | 功能 | 当前状态 |
| --- | --- | --- |
| [codecs](codecs/README_CN.md) | 自测 11 项音频算法，按芯片生成单一静态库。 | 支持 BL616、BL616CL、BL618DG AP。固件需要 PSRAM。 |
| [minialsa](minialsa/README.md) | 旧版 MiniALSA 播放和接口测试。 | 保留源码待后续适配，当前不参与编译和验证。 |

~~~sh
cd examples/audio/codecs
make test
make lib CHIP=bl616 BUILD_DIR=build-616
make lib CHIP=bl616cl BUILD_DIR=build-616cl
make lib CHIP=bl618dg BUILD_DIR=build-618dg
~~~
