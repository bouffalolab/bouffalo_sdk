# Application MSC card reader / 应用层 MSC 读卡器

Shared by `examples/cherryusb/msc_card_reader` and the optional MSC function in
`examples/wifi/nethub`. The CherryUSB submodule and shared SDH sources stay at
their upstream versions. The application implements its own BOT/SCSI class,
derived from CherryUSB under Apache-2.0, and registers it through the public
`usbd_add_interface`, `usbd_add_endpoint` and endpoint transfer APIs. The stock
CherryUSB MSC class is not compiled (`CONFIG_CHERRYUSB_DEVICE_MSC=n`).

该目录由独立读卡器 demo 与 NetHub 可选 MSC 功能共用。CherryUSB 子仓库和
公共 SDH 源码保持上游版本。应用侧 MSC 类沿用 CherryUSB 的 Apache-2.0 许可，
通过公共接口注册 USB 接口和端点，管理 BOT/SCSI、热插拔与数据流水线。
仅使用原版 MSC 的弱回调无法动态更新其初始化时缓存的容量，也不能把它内部的
单缓冲改为真正的 USB/SD 并行双缓冲，因此这里使用独立的应用侧 MSC 类。

| File | Responsibility / 职责 |
| --- | --- |
| `app_msc_dynamic_media.*` | BOT/SCSI、介质变化通知、USB 回调、工作任务及 2×32 KiB 双缓冲 |
| `app_media.*` | 介质快照、代际校验、互斥及后端块读写 |
| `app_sd_monitor.*` | CMD13 轮询、GPIO 中断消抖、插拔状态机及状态发布 |
| `sd_backend.*` | SDH 初始化、块读写、CMD13 探测和资源释放 |
| `Kconfig` | 两种检测模式、周期、CD 引脚、电平与消抖配置 |

```mermaid
flowchart TD
    Host[USB host: CBW / data / CSW] <--> Core[Unmodified CherryUSB core / DCD]
    Core <--> MSC[Application MSC BOT / SCSI]
    MSC <--> Buffers[Application ping-pong: 2 x 32 KiB]
    Buffers <--> Media[Generation-checked media / mutex]
    Media <--> SDH[Unmodified SDH block API]
    Timer[Application 1 s timer] --> Monitor[Application card monitor]
    GPIO[CD GPIO both-edge ISR] --> Debounce[Task notification / debounce]
    Debounce --> Monitor
    Monitor --> Media
```

默认应用每秒检测一次：无卡时尝试 SD 初始化，有卡时发送 CMD13，连续两次失败
后撤销介质、清零容量并释放后端。GPIO 模式使用卡座 CD 引脚的双边沿中断，ISR
只通知任务；任务消抖后读取电平，确认无卡即可移除介质，无需等待两次命令失败。
卡已插入但初始化失败时定时重试，GPIO 模式的就绪/无卡状态不发送周期 CMD13。
两种模式都不因 SD 插拔重新枚举 USB，主机仍用标准 SCSI 查询介质状态。

`CONFIG_MSC_READER_DETECT_GPIO` controls media detection, independently of
`CONFIG_BSP_SDH_OSAL_POLLING_MODE`, which controls waiting for SDH transfer
completion. GPIO detection is disabled by default because CD is currently not
wired. Enabling it requires explicitly selecting a free, physically connected
`CONFIG_MSC_READER_CD_GPIO`; no pin is assigned automatically.

Payload RAM is exactly 65,536 bytes (2 x 32 KiB). The BL618DG build places the
application MSC object in DMA-accessible memory: uncached RAM for the standalone
demo and WRAM for NetHub, preserving the OCRAM heap for RTOS allocations.

SDH 初始化由原协议 API 完成，仍请求 4-bit/50 MHz（BL618DG 实际 48 MHz）。
应用通过公开 host transfer API 发送 CMD13，不增加 SDH 头文件导出接口；重复探测
失败和拔卡清理时，先关闭并分离 SDH CPU IRQ，再调用原驱动 deinit，避免 IRQ
访问已释放的信号量。固件不挂载 SD 卡文件系统。
