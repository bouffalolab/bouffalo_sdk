# CherryUSB MSC Card Reader Demo

This BL618DG AP example exposes a physical SD card as a raw CherryUSB MSC block
device. USB starts once with no medium, then the firmware detects SD insertion
and removal without disconnecting or re-enumerating the USB device. Physical SD
is the only storage backend.

本示例将真实 SD 卡作为裸块设备提供给 CherryUSB MSC。USB 启动时只枚举一次并
初始上报无介质，之后检测 SD 卡插拔时不会断开或重新枚举 USB。存储后端仅支持
真实 SD 卡。

BL618DGDK uses the board default SDH pins GPIO43--48. Card initialization starts
at 1-bit/400 kHz and switches to 4-bit SDR25 at 50 MHz when supported. There is
no Card Detect GPIO: absent cards are probed once per second, and two
consecutive CMD13 failures declare removal.

The application MSC class in `examples/cherryusb/msc_card_reader_common` registers its
interface and endpoints through the public CherryUSB device API. The stock
CherryUSB MSC class is not linked; no CherryUSB submodule changes are needed.
SDH source files are also unchanged: CMD13 probing and safe IRQ teardown for
repeated initialization live in the application SD backend.

MSC uses two application-owned 32 KiB non-cache buffers. During sequential transfers, USB VDMA
uses one buffer while SDH ADMA uses the other; the two payload buffers occupy
64 KiB in total.

BL618DGDK 使用默认 SDH GPIO43--48。卡初始化从 1-bit/400 kHz 开始，支持时切换到
4-bit SDR25/50 MHz。示例不使用 Card Detect GPIO：无卡时每秒尝试初始化，有卡时
连续两次 CMD13 失败才判定拔卡。

MSC 类、动态介质状态、检测任务和双缓冲均在
`examples/cherryusb/msc_card_reader_common` 应用代码中，两个 demo 共用这一份实现。
通过 CherryUSB 公共 API 注册接口及端点，不链接原版 MSC 类，也不修改子仓库。
SDH 源文件保持上游版本；应用后端发送 CMD13，并在反复初始化/释放时先关闭
SDH CPU 中断，避免驱动释放信号量后发生中断访问。

MSC 使用两个应用层的 32 KiB non-cache 缓冲区。顺序传输时，USB VDMA 使用一块缓冲区的
同时，SDH ADMA 使用另一块；两块 payload buffer 合计占用 64 KiB。

## Build / 编译

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
```

## Detection options / 插拔检测选项

Default: `CONFIG_MSC_READER_DETECT_GPIO=n`. The application task probes every
`CONFIG_MSC_READER_POLL_INTERVAL_MS` (1000 ms by default), and removes the
medium after two consecutive CMD13 failures. This is media detection, separate
from SDH command completion interrupts (`CONFIG_BSP_SDH_OSAL_POLLING_MODE=n`).

默认没有 CD 接线时，应用任务每 1000 ms 检测一次，连续两次 CMD13 失败判拔卡。
`CONFIG_MSC_READER_POLL_INTERVAL_MS` 可调整该周期。该选项与 SDH 命令完成的
中断/轮询等待模式是不同的配置，不改变 SDH 的底层传输方式。

For a board with a wired CD pin, enable GPIO detection (GPIO42 below is only
an example; choose an unused pin actually connected to CD):

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap \
    CONFIG_MSC_READER_DETECT_GPIO=y CONFIG_MSC_READER_CD_GPIO=42
```

`CONFIG_MSC_READER_CD_ACTIVE_LOW=y` and
`CONFIG_MSC_READER_CD_DEBOUNCE_MS=30` are the defaults. Both GPIO edges wake
the task; the ISR does no SD I/O or USB work. After a quiet debounce interval,
the task samples CD: removal immediately clears the medium, insertion starts
SD initialization. Initialization failures retry at the configured interval
while CD remains present. A ready or absent card causes no periodic CMD13
traffic in GPIO mode. The host still uses normal SCSI polling in either mode.

GPIO 模式默认低电平有卡、消抖 30 ms，使用 CD 双边沿中断。ISR 只通知任务；
任务在最后一次抖动后消抖、读取电平，再初始化或移除介质。CD 确认拔卡后无需
等两次 CMD13 失败；插卡初始化失败会定时重试。卡已就绪或无卡时不周期发送
CMD13。两种模式都不重新枚举 USB，主机仍通过 SCSI 轮询介质。

## Shell commands / 命令

```text
msc_status            Print SD state, link, generation, and capacity
```

Insertion and removal never stop USB or change descriptors. Each successful
insertion/replacement changes the media generation once. A successful removal
changes it once; repeated removal is a no-op.

插入和移除不会停止 USB，也不会修改描述符。每次成功插入或替换只增加一次
generation；成功移除增加一次，重复移除不改变状态。

## Storage ownership / 存储所有权

Firmware does not mount FatFS, inspect partitions, or access files. The USB host
is the exclusive owner of the SD block device and its filesystem.

固件不挂载 FatFS，不解析分区，也不访问文件。USB 主机独占 SD 裸块设备及其文件系统。
主机端程序不属于本示例本阶段的实现范围；当前主机约每 2 秒轮询一次标准 SCSI
介质状态。

## USB stress test recovery / USB 压测恢复

The double-buffer worker tags queued work with a command epoch. USB/BOT reset
cancels old work and wakes a worker waiting for USB IN. If SDH still owns a
payload buffer, the next CBW is armed after that backend call returns. Completion
of the final read chunk uses local state so an immediate next CBW cannot restart
the previous read loop. Semaphore reset is restricted to task context.

双缓冲任务使用独立的命令编号丢弃复位前的旧事件。USB/BOT 复位会唤醒正在等待
USB IN 的任务；若 SDH 仍占用缓冲区，则在该次底层调用返回后才开始接收新的
CBW。最后一块读数据使用局部完成标记，避免快速连续命令干扰上一条命令退出。
信号量重置只在任务上下文执行，USB 中断中不调用任务专用的重置接口。

Windows hardware stress testing is still required. Controller reset/deinit
cancels old VDMA transfers before clearing
endpoint state. The EP0 SETUP DMA wait is limited to 1 ms so a stalled DMA
cannot hold the USB ISR indefinitely.

仍需在 Windows 实机复测原压测项目，并验证异常后重新插拔 USB 能否恢复。控制器复位和关闭时
先停止旧 VDMA，再清理端点状态；EP0 SETUP 的 DMA 等待限制为 1 ms，避免
DMA 停滞导致 USB 中断一直无法退出。

## Logging / 日志

Temporary USB diagnostic tasks, register dumps, and diagnostic shell commands
have been removed. USB IN tracing and the experimental short-packet FIFO reset
are disabled. CherryUSB reports errors only; SDH logging is disabled. Normal
startup, SD insertion/removal messages, and the explicit `msc_status` query
remain available. There are no periodic empty-card or per-block debug prints.

已移除临时 USB 诊断任务、寄存器转储和诊断命令，关闭 USB IN 记录及实验性的
短包 FIFO 清理。CherryUSB 仅输出错误，SDH 日志关闭。保留正常启动、SD 插拔
提示和手动 `msc_status` 查询；无卡轮询和正常块读写不输出周期性调试日志。
