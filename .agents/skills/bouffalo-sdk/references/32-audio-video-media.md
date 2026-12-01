# 音视频多媒体

以下路径均相对 SDK 根目录。能力取决于芯片、板级 codec、配置和所选后端；编译通过不代表实机音视频正常。

## 组件入口

- `components/multimedia/`：音频、视频和媒体相关实现；`components/multimedia/README_CN.md` 描述配置。
- `components/bflb_gmf/`：媒体框架；与 `components/multimedia/bflb-gmf/` 的另一套 GMF 区分，见 [33-ai-inference-speech.md](33-ai-inference-speech.md)。
- `components/av_render/README.md`：独立音视频播放与显示 facade，接口在 `components/av_render/include/av_render.h`。
- `components/soln_utils/README_zh.md`：基于 FBQ 的音视频、显示和存储等方案辅助；组合示例见 `examples/solution/solution_bl616/image_transmission/`。

## 音频路径与配置

- 直接 PCM：`minialsa` 的 `msp_pcm_*` 经 `drv_snd`、`xcodec` 到板级硬件；参考 `examples/audio/minialsa/`。现有设备名 `pcmP0` 为播放、`pcmC0` 为采集。`msp_pcm_readi`/`writei` 的长度和返回值、period 与 buffer 均以 PCM 帧为单位，一帧包含各声道一个采样；检查负错误码并在需要时恢复。结束时 drain 或 drop，再 close。
- 播控：`smart_audio` → `uservice`/`xav` → `minialsa` → 声卡和 codec。`examples/audio/player_mp3/app/player/app_player.c` 展示声卡注册、`smtaudio_init()`、音源注册及开始播放。文件系统、网络、TLS 和蓝牙 profile 需按音源分别配置。
- 使组件加入编译与注册具体媒体后端是两步：同时检查工程 `defconfig` 和 `multimedia_user.h` 的 decoder、demuxer 与 streamer。`player_mp3` 打开多个 codec 库并不意味着各格式均已注册。`CONFIG_MSP_USE_CODEC_ONLY` 是精简路径，完整 `xav` 播放需要对应的完整配置。细节见 `components/multimedia/README_CN.md`。
- `examples/audio/xcodec_io/` 展示板级初始化、打开设备、PCM 读写及释放；`CONFIG_XCODEC_IO` 依赖 FreeRTOS 并限制芯片，实用声道、时钟、DMA 和模拟或 I2S 后端由目标板决定。

## BSP 音频和缓冲所有权

`bsp/common/audio_player/README.md` 描述另一套 BSP 播放器。`CONFIG_BSP_AUDIO_PCM` 在构建时选择 PCM 前端，否则使用直接播放器前端；不能同时绕过 PCM 会话序列化。`wave_player` 持有 codec、DMA、ring buffer 与硬件任务，`audio_pcm` 管理逻辑会话和回调。

采集回调收到的 DMA 数据只读，应在复制时遵循 `muted_mic_mask`，不要改写正在采集的 DMA；播放静音作用于可写 PCM/DMA 块。通道 mask 的 bit N 对应物理 slot N，必须与板级接线和声明的 mic/speaker mask 一致；slot 不等同于声源的空间位置。停止会话、回调和缓冲生命周期以实现为准。

## 摄像头和视频

- `examples/peripherals/mjpeg/mjpeg_cam_normal/` 演示传感器 → DVP → 硬件 MJPEG，ISR 收取 5 帧后停止；默认只打印地址与长度，不能当作连续视频传输。示例 DVP 静态缓冲按 640 像素宽分配，但配置长度使用传感器实际宽度，适配更宽分辨率前必须重新检查容量。
- `mjpeg_no_camera/` 用内置 YUYV 数据触发硬件 MJPEG，依然需要相应外设和 PSRAM。两例的编译不等于图像编码正确。
- GMF 的 DVP 后端仅枚举 MJPEG，当前要求宽高为 8 的倍数并匹配传感器；采集前设置格式、帧率、质量并申请缓冲。`dqbuf` 返回的帧需按约定 `qbuf` 归还；后端可丢弃较旧 READY 帧，`streamoff` 释放存储，不能继续使用旧帧指针。细节见 `components/multimedia/bflb-gmf/video/mjpeg/gmf_v4l2_dvp_mjpeg.c`。不要从该后端限制推断所有芯片都不支持 H.264。

## 验证入口

在确认 GCC 14.3.0 和目标板后，可编译 `examples/audio/xcodec_io` 与 `examples/peripherals/mjpeg/mjpeg_no_camera`；使用隔离构建目录。播放器主机测试入口为 `bsp/common/audio_player/tests/run_host_tests.py`，覆盖逻辑和 sanitizer 测试，不代替 codec、音频时钟、DMA、摄像头和画质的硬件验证。
