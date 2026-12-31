# Audio examples

[中文](README_zh.md)

| Example | Purpose | Status |
| --- | --- | --- |
| [codecs](codecs/README.md) | Test 11 audio modules and build one static archive per chip. | BL616, BL616CL and BL618DG AP. Firmware requires PSRAM. |
| [minialsa](minialsa/README.md) | Legacy MiniALSA playback and API tests. | Retained for a future port. Excluded from the current build and validation. |

~~~sh
cd examples/audio/codecs
make test
make lib CHIP=bl616 BUILD_DIR=build-616
make lib CHIP=bl616cl BUILD_DIR=build-616cl
make lib CHIP=bl618dg BUILD_DIR=build-618dg
~~~
