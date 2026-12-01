# AI 推理与语音

以下路径相对 SDK 根目录；区分配置入口、实际源码和可运行的目标。不要因 Kconfig 有开关就断言该能力已集成。

## 推理组件当前状态

`components/ai/Kconfig` 提供 `CONFIG_TINYMAIX` 和 `CONFIG_TENSORFLOWLITE`，当前 checkout 的 `components/ai/` 只有 Kconfig 和 CMakeLists，其要求的 `TinyMaix/`、`TensorFlowLite/` 目录不存在。BL616 在 `examples/audio/xcodec_io` 打开 `CONFIG_TINYMAIX=y` 时已复现 CMake 找不到目录。无法据此承诺任一芯片能执行这些引擎；需先取得与 SDK 兼容的实现、模型及构建配置，再分别验证。

`examples/solution/OpenAI_bl618/` 是云端语音示例，依赖远端服务和密钥，不是本地大模型推理证据。当前 `oai_webrtc.c` 有输出读取到的 API key 的代码，使用或分享日志前应检查凭据。

## 两套 GMF 与语音实现

不要混淆 `components/multimedia/bflb-gmf` 和 `components/bflb_gmf`，它们有不同的接口与后端。

- 前者的 `bflb-sr` 包含 BL618DG B0 AP 的 AEC、ANS、英文 Alexa 唤醒三个预编译库，16 kHz signed PCM16、每声道每帧 160 采样点；唤醒不包含命令词识别，也不要求同时启用 AEC/ANS。独立开关是 `CONFIG_GMF_SR_AEC`、`CONFIG_GMF_SR_ANS`、`CONFIG_GMF_SR_WAKE`；唤醒还要求 FreeRTOS。`gmf_pipeline_input()` 长度为字节，双声道各 160 个 PCM16 样本共 640 字节。
- AEC 的 REF 必须是与录音同步、实际送到扬声器的参考信号。回调同步运行，输出 PCM 指针仅在回调期间有效；需异步处理时复制，pipeline 调用在任务上下文串行执行，不在回调重入。有限流的 wake 需按接口调用 finish。参见 `components/multimedia/bflb-gmf/audio/alg/README.md` 与源码。
- 当前 checkout 中 `bflb-sr/lib/bl618dg/` 有三个 `.a`，但缺 `compat.cmake`。用统一 GCC 14.3.0 为 BL618DG AP 显式启用 GMF AEC 时，CMake 因该文件缺失失败。包的 README 声明预编译库匹配 `riscv64-zephyr-elf`、`ilp32d` 和 short enums，与项目现行 `riscv64-unknown-elf` 工具链存在目标三元组差异；即使补齐元数据也须先确认 ABI 和兼容性，不能直接宣布可用。示例文档中的 Timebox 目录当前缺失。
- 后者 `components/bflb_gmf/elements/gmf_ai_audio/` 的 AEC 可选 SpeexDSP、VAD 使用 libfvad；NS 的默认 `nsnet2` 模型不随当前 SDK 提供，返回 `NOT_SUPPORT`，可显式选择 `speex` 或注册兼容后端。模型式 VAD、未注册后端的 AFE/DOA/WakeNet 不应被当成内置可用。libfvad 支持的采样率和帧时长以该目录 README 为准；变更默认值不会自动重采样。

检查硬件能力还需核实麦克风/参考通道、时钟、内存、队列与目标芯片，再验证端到端音频效果和唤醒；主机模拟测试不能替代设备测试。
