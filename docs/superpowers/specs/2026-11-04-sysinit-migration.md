# SDK 固定初始化迁移到 SYSINIT 的规范

> 组件/板级接入的操作步骤、`SI_SUB`/`SI_ORDER` 选择、deprecated 模板和验收 checklist，
> 见 [SYSINIT 迁移与接入指南](sysinit-migration-guide.md)。

> **文档状态（2026-11-11 更新）**：本文件保留各迁移阶段的验证记录。标题含“（历史）”的章节
> 只描述当时实现，不能作为当前行为依据；当前实现以「强制约定」「启动契约」「单核默认 BSP
> 注册顺序」「BL618DG 多核顺序」以及标题不含“（历史）”的当前章节为准。与代码已不一致的历史
> 段落已就地进行修正或标注取代关系。已知的、尚未修复的代码与文档差异见
> [SYSINIT 迁移合规性审计报告](../../../SYSINIT_MIGRATION_AUDIT_2026-11-11.md)。

## 目标与范围

当前采用旧应用兼容层：examples 恢复到迁移提交的父版本，SDK 内部保留自动初始化，公开旧入口提供兼容行为。下文关于四个专用工程已修改 defconfig、本地 board.c 接入及旧批次构建结果的内容属于迁移历史；不能用这些结果证明恢复后的专用工程已经通过。当前验证与已确认的阻断见文末“旧应用兼容层验证”。

将 SDK 的固定初始化从应用入口移到现有 BSD 风格 SYSINIT 注册表。默认 BSP 覆盖 BL602 / bl602dk、BL702 / bl702dk、BL702L / bl702ldk、BL616 / bl616dk、BL616CL / bl616cldk，以及 BL618DG / bl618dgdk 的 AP、NP、LP 镜像。复用相同板级实现的板型沿用该实现。SYSINIT 注册属于 SDK 组件和板级源码，覆盖板级固定流程、已编译 MTD、已启用的通用 KV 及网络启动准备。普通应用不注册 SYSINIT，也不包含 `sysinit.h`；唯一例外是启用 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT=y` 后，由工程自定义板级源码注册自己负责的板级初始化。应用自己的媒体/镜像挂载、事件订阅和业务任务仍从普通 `main()` 或任务入口调用。

`CONFIG_SYSINIT` 对普通应用默认 `y`，属于 SDK 专用固件的启动集成策略。已有 `CONFIG_BOOT2=y` 的镜像默认 `n`，保留 Boot2/WLAN 的独立启动；其他专用固件需要显式选择启动归属，本轮恢复的 examples 不自动补加配置。`examples/eflash_loader`（RAM 驻留、自带 clock/NP-LP halt/flash 探测、不使用 SDK 堆）在 defconfig 显式设置 `CONFIG_SYSINIT=n`，属于专用固件的显式启动归属，不是普通应用的关闭开关回退。关闭只抑制注册和执行，不生成 `.sysinit.*` 记录，`sysinit_run_pre_schedule()` 是不引用链接表的空兼容入口，SDK 不提供补偿初始化或手动回退路径。专用固件已有的独立启动流程由工程自己负责，不因这个开关新增或补跑初始化。`CONFIG_SYSINIT_CUSTOM_BOARD_INIT` 默认 `n`，只选择自定义板级源，与全局开关相互独立。框架接口继续遵循 [SYSINIT 框架设计](2026-04-29-sysinit-framework-design.md)。下文的自动注册约定以 `CONFIG_SYSINIT=y` 为前提；默认 `board_init()`、`bflb_mtd_init()`、`bflb_boot2_init()` 等旧入口在兼容层保留为空行为的兼容入口，每次旧调用直接输出弃用提示，不重新执行固定初始化。

## 强制约定

1. 保持 `SYSINIT(name, subsystem, order, callback, arg)`、`void callback(const void *arg)` 和 `sysinit_run_pre_schedule()` 不变。继续使用 `.sysinit.<sub>.<order>.<name>`、链接器 `KEEP/SORT_BY_NAME` 和已有 whole-archive 链接策略。调度器分隔符新增 `SI_SUB_PRE_SCHED`、`SI_SUB_SCHED`、`SI_SUB_EVENTS` 和续跑 API `sysinit_run_post_schedule()`；`SYSINIT` 宏、回调和 `sysinit_run_pre_schedule()` 签名保持不变。
2. 不增加 phase、错误返回协议、运行状态机、框架级重复执行保护、required/optional、依赖图或性能统计。SYSINIT 在启动路径中执行一次。
3. 固定初始化失败直接 crash。回调检查必要返回值后调用 `abort()` 或早期可用的致命错误入口；不依靠可能编译关闭的断言，不重试或做框架级回滚。堆注册单独约定：OCRAM、WRAM、PSRAM、EM 等任意单个堆注册失败不直接终止启动；启动时的堆注册由板级调用处记录警告，保持未注册并继续尝试后续堆。MM 组件保持原实现和错误日志不变。板级完成全部堆注册后检查 `kfree_size(0)`，总可用容量为零才终止启动；只要仍有可用堆就继续，不因 OCRAM 单独失败提前终止。容量检查必须晚于该核的 PSRAM 注册，不在单个注册函数或公共 PSRAM 辅助函数中执行。零长可选堆仍跳过注册；PSRAM 硬件初始化和 XIP 地址布局校验沿用原错误处理。
4. 文件系统现有 API、挂载顺序和格式化行为保持原样。只迁移调用位置，不拆分初始化，不增加挂载表、实例管理、格式化策略或通用 VFS。
5. 每个初始化动作只由一个位置发起。迁移后删除原调用，或保留不再执行初始化的空兼容入口；不能靠新增幂等标志掩盖重复调用。
6. 保留硬件先后关系、RAM/TCM 属性、原有硬件条件编译和低功耗恢复入口。不能仅凭子系统名字重排硬件操作。
7. SDK 组件或板级的每条 `SYSINIT` 紧跟它实际注册的回调函数定义，不集中到文件尾。源文件布局不决定运行顺序，运行顺序仍由 subsystem/order 决定。
8. 普通应用层禁止 `SYSINIT` 和 `sysinit.h`，也不能把应用注册搬到其他应用文件或用新宏包装。唯一例外是 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT=y` 的工程自定义板级源码，只能注册替代默认板级的必需硬件流程；不能借此注册应用文件系统、RF、WiFi、事件订阅或业务启动。应用事件订阅直接在 `main()` 中、调度器启动前完成；业务任务从普通入口创建。SDK 自动拥有的初始化不能复制到应用中。
9. 关闭 SYSINIT 框架在常规 app 下不被允许；保留 `CONFIG_SYSINIT` 开关仅用于兼容 MFG、LPFW、Boot2 三类特殊 app（它们拥有独立启动流程），以及自带独立 port 启动流程的 Eflash Loader RAM 镜像（`examples/eflash_loader` 在其 defconfig 显式设置 `CONFIG_SYSINIT=n`，见「目标与范围」）。迁移某个固定初始化函数时，先确认这些专用固件是否依赖该函数：没有依赖时，不需要为该函数设计或保留 `CONFIG_SYSINIT=n` 下的调用路径（不需要额外 fallback、条件初始化或兼容分支）；有依赖时，只在对应特殊 app 的启动流程中显式调用真实初始化入口，常规 app 仍必须保持 `CONFIG_SYSINIT=y`。

## 启动契约

```text
复位 / SystemInit
  → start_load（加载数据、清零 BSS）
  → System_Post_Init
      → SoC BOD / cache / XTAL 处理
      → libc TLS 初始化（picolibc）
      → sysinit_run_pre_schedule（单次链接表遍历）
          → board 固定步骤
          → 分区表（boot2，MTD 组件已编译时）
          → 通用 KV（链接 LittleFS 组件时执行 PSM KV 记录；PSM 不可用时只记录错误日志）
          → SoC 收尾（RC32K/RC32M trim 在表前完成；全局开中断见 PRE_SCHED 记录）
          → 调度器分隔符：创建 sysinit 续跑任务并启动 FreeRTOS，永不返回
      （以下在续跑任务里执行）
          → EVENTS 记录：所选 WiFi 后端的异步事件循环初始化（WiFi4/FHOST 平台同时注册 EV_WIFI filter 维护固件/manager 就绪标志）
          → WIRELESS 记录：RF 和 WiFi 栈同步初始化（内部等待 firmware INIT_DONE_SYS 和 manager MGMR_DONE_SYS）
          → APP 记录：进入应用 main()；APP/LAST 记录在 main() 返回后显式发布面向应用的 INIT_DONE/MGMR_DONE 兼容事件
          → APP 记录：应用 main（WiFi/网络已就绪，可直接使用 API；兼容事件在 main 注册 filter 后由异步分发投递）
  → 应用任务运行
  → 应用连接 / 配网 / 网络业务
```

`sysinit_run_pre_schedule()` 在普通 FreeRTOS 应用（`CONFIG_SYSINIT=y` 且 `CONFIG_FREERTOS=y`）里执行到 `SI_SUB_SCHED` 分隔符后不再返回：分隔符创建 `sysinit` 续跑任务并启动调度器。续跑任务按 `EVENTS → WIRELESS → APP` 顺序执行记录（`NET` 阶段保留但当前无注册）：`EVENTS` 先初始化异步事件循环，`WIRELESS` 在应用入口前同步完成 RF、firmware 和 manager 初始化（内部等待 `_SYS` 就绪事件），最后 `APP` 记录进入应用 `main()`。因此 `main()` 运行时 WiFi 和 TCP/IP 已就绪，应用可直接使用网络/WiFi API；面向应用的 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE` 兼容事件由各后端的 `APP/LAST` 记录在 `main()` 返回后发布，由异步分发在 `main()` 注册 filter 之后投递，供仍依赖旧事件的应用使用，不参与 SDK 内部就绪判断。`main()` 现在运行在任务上下文，应用不应再调用 `vTaskStartScheduler()`；SYSINIT 构建中旧调用会由链接期兼容入口拦截（打印统一弃用提示后 `longjmp` 回 `APP` 记录并跳过其后代码，不增加编译期 deprecated 标注），examples 已删除该调用及其后的 `while(1)`。分隔符之前的记录只做同步硬件初始化，不能等待任务或调用 `vTaskDelay()`；分隔符之后的记录允许阻塞。`CONFIG_SYSINIT=n` 或 `CONFIG_FREERTOS=n` 时不注册分隔符，`sysinit_run_pre_schedule()` 正常返回，启动汇编仍直接调用 `main()`。`sysinit` 续跑任务栈由 `CONFIG_SYSINIT_TASK_STACK_DEPTH` 配置（默认 2048 个 FreeRTOS 栈字）。应用媒体/镜像挂载直接从普通 `main()` 或任务入口调用：SDH 的 RTOS 中断模式挂载放在应用任务中；Lua、JPEG 裸机挂载需要设备中断时，由普通挂载入口保存 IRQ 状态、按当前特权级临时使能 IRQ，挂载后恢复原状态。USB 枚举后挂载保留原任务/事件入口，不改变 SDH 工作模式或文件系统策略。

各芯片进入 SYSINIT 时的全局 IRQ 状态沿用原 SoC 启动代码。板级按原流程保存/恢复状态，不额外假定 IRQ 已开启，也不统一改变开关时机。存在调度器分隔符时，BL602、BL702、BL702L、DG LP 原来的全局开中断改由 `SI_SUB_PRE_SCHED` 记录在分隔符之前执行。RC32K/RC32M trim（BL616 另含 `HBN_Enable_RTC_Counter()`）以及 DG AP 的 RC32K/RC32M trim + DCDC 配置不在 `PRE_SCHED` 记录中，而是在 `System_Post_Init()` 内、`sysinit_run_pre_schedule()` 之前完成，保持迁移前“trim/DCDC → board 时钟/RTC 记录”的顺序（BL602/BL702/BL702L 的 trim 原本就在表前）。BL616、BL616CL 在纯裸机构建（无分隔符）时于表前开中断；DG AP/NP 的裸机路径在 `__cpu_post_init()` 中开中断。低功耗 `board_recovery()` 不执行冷启动注册表。

## 单核默认 BSP 注册顺序

使用现有优先级常量；需要额外数值时用两位十六进制 `SI_PRIO(xx)`。依赖必须明确写成不同 order，不依赖名称字典序。

| subsystem | order | 内容 |
|---|---|---|
| LOWEST (`00`) | FIRST (`00`) | 公共 `board_early` 注册调用普通 `board_early_init()` 弱入口 |
| HW (`10`) | FIRST (`00`) | 保存板级 IRQ 状态、Flash 初始化及 Flash 访问参数 |
| CLOCK (`20`) | FIRST (`00`) | 系统时钟、RTC、正常/低功耗外设时钟 |
| INTR (`30`) | FIRST (`00`) | IRQ 表、WiFi IRQ、高 ISR 栈中断 |
| DRIVERS (`40`) | FIRST (`00`) | 基础 UART / WO console |
| DRIVERS (`40`) | SECOND (`01`) | 内部堆、现有 PSRAM 初始化及堆注册、分配优先级 |
| DRIVERS (`40`) | THIRD (`02`) | 原有启动信息、日志、RTC 引用、安全锁 |
| DRIVERS (`40`) | FOURTH (`03`) | 恢复板级 IRQ 状态、USB console、板级完成信息 |
| DRIVERS (`40`) | LAST (`ff`) | 公共 `board_late` 注册调用普通 `board_late_init()` 弱入口 |
| FS (`50`) | FIRST (`00`) | 分区表初始化（boot2，MTD 组件已编译时） |
| FS (`50`) | SECOND (`01`) | 通用 PSM KV 初始化（链接 LittleFS 组件时注册，不 abort） |
| PRE_SCHED (`52`) | FIRST (`00`) | 全局开中断（BL602/BL702/BL702L；DG LP 见多核表），仅存在调度器分隔符时注册。RC32K/RC32M trim 与 DG AP DCDC 配置在表前完成，不在本记录 |
| PRE_SCHED (`52`) | SECOND (`01`) | RC32K 自动校准复位（BL616，`_pm_rc32k_auto_cal_init()`） |
| PRE_SCHED (`52`) | THIRD (`02`) | 低功耗管理初始化（LPAPP，`_pm_sys_init()`） |
| PRE_SCHED (`52`) | FOURTH (`03`) | 低功耗驱动初始化（LPAPP，`_bl_lp_init()`） |
| SCHED (`55`) | FIRST (`00`) | 分隔符：创建续跑任务并启动调度器；其后的记录在续跑任务里执行 |
| EVENTS (`58`) | FIRST (`00`) | 所选 WiFi 后端的 async_event 初始化（WiFi4/FHOST 平台同时注册 `EV_WIFI` 系统 filter 维护固件/manager 就绪标志），先于 WIRELESS |
| WIRELESS (`70`) | 按组件声明 | 应用入口前同步完成 RF、WiFi 后端初始化，并等待 firmware/manager 就绪（`_SYS` 事件） |
| NET (`80`) | LAST (`ff`) | 预留 TCP/IP 交接阶段，当前无注册记录（面向应用的兼容事件已移到 `APP/LAST`） |
| APP (`90`) | MIDDLE (`80`) | FreeRTOS 集成注册的记录 `app_main`：进入应用 `main()`，此时 WiFi/网络已就绪 |
| APP (`90`) | LAST (`ff`) | 三个后端的 `wifi_app_events`：`main()` 返回后发布面向应用的 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE` 兼容事件 |

> 注（2026-11-11 审计）：BL616 在 `CONFIG_PWRMGMT` 构建中还存在一条本表未列出的
> `hw_power_init`（HW/FIRST）LDO 配置记录；它与 `board_flash` 同 `sub/order`、先后由 section
> 名排序决定，且当前缺少 `(void)arg;`。其 order/CL 对齐与 spec 补表待审计 D1/V9 的代码修复
> 完成后进行，在此之前不要以本表作为 BL616 PWRMGMT 构建的完整清单。

各默认 BSP 的固定步骤直接注册，`board_init()` 始终是不执行初始化的兼容入口，每次旧调用直接输出弃用提示，不能通过关闭 SYSINIT 恢复初始化。普通 examples 已删除旧入口调用，不得依赖该入口完成初始化。默认自动构建同时编译公共 `bsp/board/board.c`，其 `board_early`、`board_late` 分别调用普通弱入口。完整替换默认板级时启用 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT`。`CONFIG_SYSINIT=n` 时不编译公共早晚注册源，不通过默认 BSP 执行 Flash、时钟、堆、MTD 或副核启动等补偿动作。

BL602 保留 `((uint32_t)main & 0xff000000) == 0x23000000` 判断，仅在原 XIP 条件满足时初始化 Flash 和输出 Flash 信息。BL702、BL702L 保留原来的 Flash 流程与无条件 Flash 信息输出；原实现 Flash 初始化失败只打印后继续，迁移后按强制约定 #3 改为直接 trap（属有意的失败语义变更）。BL602、BL702 的 RTC 初始化及 `log_start()` 保持；BL702L 原本不调用这两个入口，此次不额外添加。BL702 的低功耗恢复和三个 BSP 的 PSRAM 底层函数、TCM 属性不变。所有板级只跨回调保存原 IRQ mask，用于恢复原临界区边界，不添加初始化运行状态。

BL616CL 保留以下差异：Flash 高频校准在系统时钟切换前执行，保留原有校准、回退和恢复参数的顺序。`CONFIG_BOARD_FLASH_96M` 是尚不稳定的内部测试宏，故意不在 Kconfig 中声明，不纳入常规配置或验证命令。BOD 在 console 后、堆初始化前配置，归入 DRIVERS/FIRST。内部堆按 `CONFIG_MEM_HEAP5_EN` 选择 heap5 或 TLSF；零长 WRAM 表示该区域未启用，跳过注册；任意单堆注册失败只警告并继续，全部堆注册完成后总可用容量为零才 crash。trim 信息在版本信息之后输出。总线错误/超时配置在恢复 IRQ 状态、USB console 和板级完成信息之后执行，归入 DRIVERS/FOURTH。`board_recovery()` 保持原路径。

## BL618DG 多核顺序

AP、NP、LP 分别保留原有硬件归属：AP 初始化 Flash、RTC、BOD、PSRAM 硬件并释放从核；NP 不重复这些 AP 硬件动作；LP 保留 MTimer、IRQ、console、内部堆和日志的原有轻量流程。NP 注册自己的已分配内部/PSRAM 堆，LP 不注册 WRAM/PSRAM，也不额外保存/恢复 IRQ 或创建安全锁。

| subsystem / order | AP | NP | LP |
|---|---|---|---|
| LOWEST / FIRST | 公共早期入口 | 公共早期入口 | 公共早期入口 |
| HW / FIRST | IRQ 保存、Flash | IRQ 保存 | 无 |
| CLOCK / FIRST | 系统、RTC、外设时钟 | 系统、外设时钟 | MTimer |
| INTR / FIRST | IRQ、WiFi IRQ、高 ISR 配置 | IRQ、WiFi IRQ | IRQ |
| DRIVERS / FIRST | GPIO33 释放、console、BOD | console | console |
| DRIVERS / SECOND | 内部/PSRAM 堆、分配顺序 | 已分配堆、分配顺序 | 内部堆、分配顺序 |
| DRIVERS / THIRD | 启动信息、日志、RTC 引用、安全锁 | 原有诊断、日志、安全锁 | 原有诊断、日志 |
| DRIVERS / FOURTH | 分区表（boot2），组件已编译时 | IRQ 恢复、USB、完成信息 | USB |
| DRIVERS / FIFTH | 按配置释放 NP，保持原有 LP 启动 | 无 | 无 |
| DRIVERS / MIDDLE | IRQ 恢复、USB、完成信息 | 无 | 无 |
| DRIVERS / LAST | 公共晚期入口 | 公共晚期入口 | 公共晚期入口 |
| FS / FIRST | 无额外分区表 | 分区表（boot2），组件已编译时 | 分区表（boot2），组件已编译时 |
| FS / SECOND | 已启用的通用 PSM KV 组件 | 已启用的通用 PSM KV 组件 | 已启用的通用 PSM KV 组件 |
| PRE_SCHED / FIRST | 无（RC32K/RC32M trim、DCDC 在 `System_Post_Init()` 表前） | 无 | 全局开中断 |

AP 的分区表（boot2）加载必须在 NP/LP 释放前完成，因此沿用现有 DRIVERS/FOURTH；不能统一移动到从核释放后的 FS。AP 的 finish 放在 DRIVERS/MIDDLE，保证释放从核后恢复 IRQ，随后才进入 FS 组件初始化。应用挂载从后续普通 `main()` 或任务入口执行。LP 启动地址仍按原有 A0/B0 条件选择 `0x0` / `0x10000`。不改变核间镜像、内存分区或从核启动协议。DG AP 没有 `PRE_SCHED/FIRST` 记录：RC32K/RC32M trim 与 DCDC 配置在 `System_Post_Init()` 中、`sysinit_run_pre_schedule()` 之前完成（A0 `mx` 与 B0 `mn` 一致，`mx` 无 DCDC 寄存器写）；DG LP 的 `soc_post` 记录（`CONFIG_SYSINIT && CONFIG_FREERTOS`）只做全局开中断；NP 不注册。无分隔符的裸机路径保持原 `System_Post_Init()`/`__cpu_post_init()` 内的动作。

NP 需要有效的内存分配和配套 AP 固件释放该核。现有示例默认主要面向 AP；默认参数只给 NP 约 10.5 KB RAM、0 WRAM，不能直接用于 NP 验证。基础/文件系统验证使用 `CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x28000`；NP WiFi 使用 `CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x10000`，给 NP 256 KB WRAM。FHOST 静态 WiFi 区约 183 KB，160 KB WRAM 不足。AP/NP 实际配套运行必须使用一致的分区参数，且不要同时让两个核占用同一套 WiFi 硬件；编译通过不表示完成了配套固件或上板验证。

## 自定义板级初始化

`bsp/Kconfig` 的 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT` 默认 `n`。普通工程保持默认值，由 SDK 自动编译所选默认板级和公共板级入口。用户确实需要完整替换板级启动时，在工程 defconfig 中启用：

```make
CONFIG_SYSINIT_CUSTOM_BOARD_INIT = y
```

启用后，CMake 跳过六个默认 BSP 的初始化 `board.c`、DG AP 的默认 `board_ap.c`，以及公共 `bsp/board/board.c`。普通 GPIO、Flash/PSRAM 辅助实现、固件头、RF 数据和板级链接布局仍按原配置保留；不以替换头文件或探测头文件存在与否改变归属。分区表（boot2）、通用 KV、独立 RF、WiFi 和 AT 事件桥等已启用 SDK 组件仍保留各自的自动 SYSINIT，不受这个板级开关排除。

工程必须自己提供并编译板级源码，通过 SYSINIT 完成必需的硬件、堆和 IRQ 准备；默认板级及公共早晚入口均不会替它补做。自定义实现还必须明确 Flash/PSRAM、console、时钟和多核启动的归属，保证组件进入前依赖已满足，避免重复初始化其他核拥有的硬件。该例外仅允许工程自定义板级源码包含 `sysinit.h` 和注册板级流程，不授权应用 FS、RF、WiFi、事件订阅或业务注册。

迁移历史中，Boot2 ISP、Eflash Loader、WLAN 和 NCP 曾使用以下工程接入方式；本轮已完整恢复这些 examples，因此以下代码仅是自定义板级配置的示意，不描述当前工程文件。

```cmake
find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})
if(CONFIG_SYSINIT_CUSTOM_BOARD_INIT)
    target_sources(app PRIVATE board.c)
endif()
sdk_set_main_file(main.c)
```

NCP 在配置加载后按 `CHIP` 选择自定义板级和对应 PSRAM 辅助源：

```cmake
find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})
string(TOLOWER "${CHIP}" lower_case_chip)
if(CONFIG_SYSINIT_CUSTOM_BOARD_INIT)
    target_sources(app PRIVATE ncp_board.c board_${lower_case_chip}.c)
    if(CONFIG_PSRAM AND NOT lower_case_chip STREQUAL "bl616")
        target_sources(app PRIVATE ncp_psram_${lower_case_chip}.c)
    endif()
endif()
sdk_set_main_file(main.c)
```

板级头文件始终声明板级接口；`ncp_board.h` 只声明 NCP 自定义板级私有接口。应用不选择公共 WiFi 启动源，也不在 `main()` 手工调用注册表或已由 SDK 拥有的通用入口。

## MFG 的普通板级扩展入口

SDK 自动模式使用公共 `board_early`（LOWEST/FIRST）和 `board_late`（DRIVERS/LAST）注册，调用默认空实现的普通弱入口。工程可用普通强定义补充硬件准备；这些钩子不属于应用 SYSINIT 例外。关闭 SYSINIT 时不编译公共注册源，也不补调用早晚钩子、默认板级或 RF 初始化。MFG 与 LPFW 本轮随 examples 恢复其原始源码和配置，不能沿用恢复前批次的关闭模式验证结果。

## MTD 与文件系统

编译 MTD 组件时，`bflb_boot2` 的分区表入口自动注册，在通用 KV 和应用挂载之前完成分区表读取；DG AP 使用前述 DRIVERS/FOURTH，其他芯片/核使用 FS/FIRST。默认 BSP 和专用固件采用相同的组件注册：真实初始化在 SYSINIT 回调 `boot2_sysinit()` 中调用 `_bflb_boot2_init()`，失败 crash；`bflb_boot2_init()` 与 `bflb_mtd_init()` 的签名保留为带 `deprecated` 属性的空行为兼容入口，每次旧调用直接输出统一弃用提示，不重新读取分区表。这样组件和应用遗留调用不会造成第二次分区表初始化，也不存在第二个初始化发起位置。NCP 不再重复注册分区表回调，不引入可关闭的初始化选项。

启用 `CONFIG_SYSINIT` 时，KV 组件在 `SI_SUB_SERVICES/SECOND` 无条件注册记录，调用全局真实初始化函数 `_lfs_kv_init()` 初始化固定 `PSM` 分区，保留既有 KV、挂载和格式化行为。所有链接了 LittleFS 组件的镜像都会执行该记录，因此没有 `PSM` 分区时只记录错误日志、不 abort，避免影响不使用 KV 的应用；真正使用 KV 的应用仍会在后续 API 调用时失败。`_lfs_kv_init()` 为全局函数并在 `lfs_kv.h` 声明，可供关闭 SYSINIT 的构建显式初始化。公开入口 `lfs_kv_init()` 与其它兼容入口统一：声明带 `deprecated` 属性，调用时打印统一弃用提示（含 Bouffalo SDK v3 删除说明）后直接返回 `LFS_KV_OK`，不再执行初始化。真实初始化保留成功后的幂等行为。`examples/easyflash` 依赖 SYSINIT 自动初始化，不再包含非 SYSINIT 分支。

单独启用 `CONFIG_LITTLEFS` 只编译裸库，不自动挂载 `PSM`；同样不会因为编译 `CONFIG_FATFS` 或 `CONFIG_ROMFS` 就猜测分区、镜像地址或挂载设备。应用自己的媒体/镜像挂载从普通 `main()` 或任务入口调用，保留原有实例、参数生命周期、挂载顺序和失败后格式化行为，不注册应用 SYSINIT。LittleFS 示例的文件读写和 boot_count 业务留在普通入口；通用 KV 由组件负责，应用自定义挂载仍由应用负责。

## RF 冷启动

在既有 `RFPARAM_SUPPORT_CHIPS` 范围（BL602、BL616、BL616CL、BL618DG）内，启用 `CONFIG_RF` 且没有其他 WiFi 后端负责 RF 初始化时（即未启用 WiFi4、FHOST、WLAN），由 RF 驱动在 WIRELESS/FIRST 通过内部入口执行一次 RF 初始化，失败直接 crash；存在调度器分隔符时该记录在续跑任务上下文执行。BL702 / BL702L 沿用各自原有 PHY 驱动路径，不假设它们编译 rfparam 组件。保留既有 `CFG_DBG_RUN_ON_FPGA` 跳过真实 RF 初始化的条件。

WL80211 不再在自己的启动任务里初始化 RF，该配置同样落在上面的驱动冷启动注册中：`wl80211` 的 `wifi_start` 只负责自身事件通知、任务创建和后端初始化。WiFi4 和 FHOST 继续由各自的 SDK 启动任务拥有 RF 初始化（DG `COEX + FHOST` 还需等待共存模块），专用 WLAN 继续由固件平台拥有；三者与驱动冷启动注册互斥，不叠加。应用中的普通冷启动和运行时 `rfparam_init()` 调用由空兼容入口吸收，需要真实运行时 RF 重配的场景使用板级 RF 接口。MFG 关闭 SYSINIT 后不执行此 RF 冷启动注册。

公开的 `rfparam_init()` 在 `CONFIG_SYSINIT=y` 时是空兼容入口：不执行初始化，每次调用打印弃用提示并返回成功，使恢复版应用源码中的旧调用不再造成第二次 RF 初始化。真实初始化改为 SDK 内部入口 `_rfparam_init()`（声明在 `drivers/rfparam/Inc/rfparam_adapter_internal.h`，不放入公开头文件），由 RF 驱动的 `WIRELESS/FIRST` 注册、WiFi4/FHOST 启动任务和板级运行时 RF 配置调用；应用和组件不得直接调用该内部入口。`CONFIG_SYSINIT=n` 的 MFG、LPFW、Boot2 等自启动固件调用公开入口时仍执行真实初始化。需要运行时 RF 重配的场景使用板级 RF 接口（`board_rf_ctl()`、DG 的 `board_rf_*()`），不再依赖 `rfparam_init()`。

## WiFi

WiFi 的 SYSINIT 放在各后端已有的 SDK 平台适配源中：WiFi4 使用 `wifi4/wifi4_adapter/bflb_adapter/plat_bouffalo_sdk.c`，FHOST 使用 `wifi6/macsw_os_adapter/src/platform_bouffalo_sdk.c`，WL80211 使用 `wl80211/wl80211_platform.c`。各组件定义私有启动任务、私有注册回调及紧邻的 `SYSINIT(wifi_start, ...)`，按既有互斥后端配置编译；不再添加公共 `components/wireless/wifi_sysinit.c` 或单独的 `wifi_startup` 库。FHOST 注册位于 SDK 适配层，不要求独立构建或预编译的 FHOST 库包含 SDK 注册项。异步事件、lwIP、固件、后端和 manager 都由对应 SDK 组件拥有，工程不复制通用启动流程；RF 冷启动由 RF 驱动拥有（见上节），WiFi4 和 FHOST 的启动任务仍负责本后端的 RF 初始化，WL80211 的启动任务不再处理 RF。没有新增 WiFi 初始化开关。仅打开 `WIFI6` 时默认选择 FHOST 和 `default` MAC 软件配置，选择 WL80211 时不默认选择 FHOST；已有显式后端配置保持有效。WiFi4 与主机后端选择 FreeRTOS、lwIP、RF 基础依赖，公共 CMake 保留后端互斥与基础依赖检查。

SDK 的 `EVENTS/FIRST` 记录在调度器分隔符之后的续跑任务里初始化异步事件通知并注册系统 filter；`WIRELESS/FIRST` 记录在应用 `main()` 之前同步完成后端初始化：启动 Wi-Fi 固件任务、`_tcpip_init()`（SDK 私有真实初始化）、RF、firmware 和 manager，并等待 firmware `INIT_DONE_SYS` 与 manager `MGMR_DONE_SYS`。因此 `main()` 运行时 WiFi 已就绪，应用可直接使用网络/WiFi API，SDK 内部不再依赖应用可见的普通事件，也不再通过 idle 优先级和 `vTaskPrioritySet()` 提升来安排启动顺序（最终实现改为续跑任务临时降优先级窗口，见本文件末尾 WL80211 段）。后端在 `APP/LAST` 记录（`main()` 返回后）显式发布一次普通 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE` 供未迁移的旧应用使用；旧应用在 `main()` 中订阅事件或调用 `tcpip_init()` 的模式属于后续 examples 清理范围；`_tcpip_init()` 只由 SDK 后端记录调用，公开 `tcpip_init()` 是带 `deprecated` 属性的兼容入口。RF 初始化及可能阻塞的操作都在续跑任务的任务上下文；WL80211 的 RF 冷启动由 rfparam 的 `WIRELESS/FIRST` 记录先执行。SYSINIT 使用各后端的内部启动入口，公开旧入口保留原签名但不再创建第二组任务。各后端顺序为：

- WiFi4 / BL602：RF → 临时降低续跑任务优先级至 `10` → `_tcpip_init()` → `_wifi_task_create()`（固件任务优先级 `30` 抢占并完成初始化）→ 等待原 `INIT_DONE` → `_wifi_mgmr_task_start()` → 等待 manager 就绪 → 恢复续跑任务优先级为 `configMAX_PRIORITIES - 1`；不调用 FHOST。
- FHOST：RF → 临时降低续跑任务优先级至 `10` → `_wifi_task_create()`（固件任务 `27` 抢占并完成 `macswl_init()`/`ke_init()`）→ `_tcpip_init()` → `_fhost_init()` → 等待 `INIT_DONE_SYS`（fhost 控制任务完成固件握手和 vif 建立）→ `_wifi_mgmr_task_start()` → 等待 `MGMR_DONE_SYS` → 恢复续跑任务优先级为 `configMAX_PRIORITIES - 1`；与 WL80211 使用同一优先级窗口机制，但 FHOST 的控制任务和 manager 任务是异步的，因此保留内部 `_SYS` 就绪事件等待。
- WL80211：`WIRELESS` 记录在 `_wifi_task_create()` 前把续跑任务优先级临时降到 `10`（`WL80211_WIFI_STARTUP_PRIORITY`，低于固件任务 `27`），并保持到 manager 初始化完成：`_wifi_task_create()` → 固件任务抢占并完成 `macswl_init()`/`ke_init()` → `_tcpip_init()` → `_wl80211_init()` → `_wl80211_mgmr_init()` → 恢复续跑任务优先级为 `configMAX_PRIORITIES - 1` → 发布 `_SYS` 就绪事件；RF 冷启动已由 rfparam 驱动的 `WIRELESS/FIRST` 记录在续跑任务里先行完成，BL616 在创建固件任务前恢复链接配置的 EM 分配。LPAPP 路径保留固件启动后的 500 ms 延时。

三个后端的面向应用兼容事件记录 `wifi_app_events` 统一位于 `SI_SUB_APP/LAST`：在 APP `main()` 返回后、以临时降低的续跑任务优先级发布 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE`，让应用任务先运行。

`INIT_DONE` 系统 filter 只发布状态，manager 初始化在启动任务内执行，避免在暂停调度的 async 事件回调中阻塞。SDK 不提供 `wifi_startup_is_ready()`/`wifi_startup_wait_ready()` 阻塞等待接口：`EVENTS` 记录在 `main()` 之前初始化 async_event，应用在 `main()` 中订阅事件，通过真实的 `INIT_DONE`/`MGMR_DONE` 事件决定何时使用后端；不得在分隔符之前的回调、ISR 或暂停调度的事件处理中等待。应用事件处理器直接在 `main()` 中注册；存在分隔符时 `main()` 由 `APP` 记录在 `EVENTS` 和 `WIRELESS` 之后执行，WiFi 启动任务已在 `WIRELESS` 中创建完成，但面向应用的一次性 `INIT_DONE`/`MGMR_DONE` 兼容事件在 `main()` 返回后的 `APP/LAST` 才发布，因此订阅顺序不变。原 WFA 示例在 Wi-Fi 启动任务里调用 `wifi_mgmr_set_ht40_enable(1)` 的“固件前策略”不能在 `main()` 中执行（此时 Wi-Fi 已启动），改由 FHOST 的 `WIRELESS` 记录按 WFA 工程的构建配置 `CONFIG_WIFI6_HT40_ENABLE` 在 firmware/manager 启动前应用，应用源码不再设置。该符号定义在 WFA 工程自己的 Kconfig（`examples/wifi/wfa/Kconfig`、`examples/wifi/wfa_dualcore/wfa_np/Kconfig`）中，BL616 默认 `y`，可在该工程的 defconfig 或 menuconfig 中按需配置。

WiFi4、FHOST 和 WL80211 的旧 `wifi_task_create()`、`fhost_init()`、`wifi_mgmr_init()`、`wifi_mgmr_task_start()`、`wl80211_init()` 等公开入口继续提供原签名，调用时直接输出弃用提示并返回兼容结果，不重复创建任务、重置 host 或重发初始化事件；WL80211 的 `EV_WIFI` 使用稳定的 `wifi_mgmr_sta_connect` 地址作为事件目录 tag，不再依赖 `wifi_mgmr_init`（该兼容入口会在 Bouffalo SDK v3 删除）。TCP/IP 的真实初始化收口到 SDK 私有的 `_tcpip_init()`；公开 `tcpip_init()` 变为带 `deprecated` 属性（含 SDK v3 删除提示）的兼容入口：打印提示后，若 TCP/IP 尚未初始化则执行真实初始化，已初始化则不再重复初始化并保留旧回调语义。动态挂载和连接/配网接口仍是可被业务使用的运行时 API，不做全局空化；RF 的固定初始化已收口到 SYSINIT 和 `_rfparam_init()`，公开 `rfparam_init()` 是空兼容入口，运行时 RF 重配使用板级 RF 接口；独立工程的 TCP/IP、RF 重配和媒体挂载继续由原入口负责。

应用只保留 SSID/密码、AP/STA、配网、扫描、国家码和业务任务。国家码等可能阻塞的策略在业务任务等待就绪后执行。WiFi 层始终注册底层事件桥（`EV_WL80211` → `EV_WIFI` 转换、netif/DHCP 和 manager 处理），不允许依赖任何上层配置；AT 作为应用层只能在系统 async event 总线上注册 `EV_WIFI` 观察者（例如 `at_wifi_start()` 中的 AT 事件转发），不得注册 `EV_WL80211`、不得接管底层事件桥，也不重复发布 `EV_WIFI` 事件；AT 不注册 SYSINIT 记录。历史章节中的 `at_wifi_events` 记录顺序仅代表旧实现。后端完成后由 APP/LAST 记录在 `main()` 返回后发布兼容的 INIT/MGMR 事件。AT FHOST/WiFi4 同样不再自行初始化 manager。AT 组件内部不等待 WiFi ready：`at_wifi_cmd_regist()` 和三个后端的 `at_wifi_start()` 不调用阻塞等待接口，`wifi_startup_wait_ready()` 已随接口一起删除。AT 示例在 app 入口直接调用 `at_module_init()`/`app_atmodule_init()`；`WIRELESS` 记录在 `main()` 返回后才启动 WiFi，AT 的 WL/DHCP 事件桥在后端完成后发布兼容事件，主机在启动完成后才下发 AT 命令，因此不需要也不应该阻塞等待。直接调用 `at_module_init()` 的其他工程需要自行保证 WiFi 命令在后端启动后下发。

BL616 的 EM 分配恢复使用链接配置指定的值，不强制抢占蓝牙内存；WiFi4/FHOST 在 RF 初始化前恢复，WL80211 在创建固件任务前恢复（RF 冷启动已由 rfparam 记录在续跑任务里完成）。BL618DG `CONFIG_COEX && CONFIG_FHOST` 路径的板型、SPDT GPIO 和 RF 准备已改为编译期 Kconfig，由 `WIRELESS` 记录在启动 Wi-Fi 固件/manager 之前同步完成，失败直接中止，不再等待运行时 shell 命令（原等待环已移除）；应用只保留 Bluetooth 业务启动。真实运行时 RF 重配和低功耗恢复保留。初始化失败或任务资源创建失败 crash。

## 全部 examples 的接入规则

所有 examples 已删除由 SDK 接管的固定初始化调用，保留迁移前的业务顺序；`board_init()`、`bflb_mtd_init()`、`bflb_boot2_init()`、KV/WiFi 固定入口仅作为 deprecated 兼容层存在，应用不再调用。WiFi 通用 RF、网络、固件和 manager 初始化由 SDK 配置自动接入，通用 KV 由既有功能配置接入。普通应用源码禁止新增 SYSINIT 和 `sysinit.h`，包括本地启动回调、仅创建任务的回调、事件订阅回调及文件系统回调；不能用新的应用包装宏复制 SDK 启动。仅 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT=y` 工程的自定义板级源码可以注册自身硬件流程，应用 FS、WiFi、RF 和业务仍不属于此例外。

应用事件直接在 `main()` 中订阅（存在分隔符时 `main()` 在续跑任务里执行，仍先于 WiFi 任务发布一次性事件）。应用媒体/镜像挂载及业务任务创建从普通 `main()` 或任务入口调用；已有任务包含延时、事件等待、BLE/USB 先后关系或核间依赖时，保留其任务上下文和原业务顺序，任务由普通入口创建。初始化参数、挂载实例等异步引用的对象保持原等效生命周期。

应用连接策略、业务任务、命令触发的无线操作、运行时重新配置、USB/SD 热插拔挂载、升级烧录和低功耗恢复仍由原任务、命令或事件触发。迁移 SDK 固定启动入口不意味着把每一个 `init` 命名的业务操作提前执行，也不能在这些业务路径中复制 SDK 通用启动。

专用硬件入口归属启用自定义板级配置的工程 `board*.c`，不能同时执行默认板级与完整替代板级的 Flash/时钟/堆流程。WLAN 的原 `firwmare_board_init()` 由工程 `board.c` 的 HW/FIRST 回调调用，应用 `main()` 只进入固件平台主流程。Thread NCP 按芯片选择自己的板级源码，保持专用 UART/时钟、堆、日志和安全锁，不添加默认 BSP 的 RTC 等动作；分区表（boot2）由组件统一注册到 FS/FIRST，Thread 业务从普通 `main()` 启动，不额外注册 APP/FIRST。

Boot2 ISP 在 `main()` 的 Flash 探测前显式调用自己的板级启动；Eflash Loader 的工程 `board.c` 继续在 HW/FIRST 自动执行原硬件前缀，二者均不提前执行普通应用 BSP 或释放从核。Flash 探测失败后的救援/重试、升级与协议交互仍留在运行路径；Boot2 的 `hal_boot2_custom()` 返回 PSRAM ID，不能把非零值当成错误。DG 专用板级提供自己的 NP 停驻入口。恢复后的 MFG/LPFW 示例保持默认 `CONFIG_SYSINIT=y`（关闭模式仅属于历史专用固件配置），不通过默认 BSP 或新增手动调用补偿初始化。

共存、低功耗、Nethub、OpenAMP、BT 和方案工程保留自身业务、PM、IPC 与 BT 时序，删除复制的 WiFi 通用启动，业务准备从普通入口执行。GCOV 版 `macsw_bare` 和 `wifi_gcov_dump` 在普通 `main()` 中执行自己的 GCOV 注册、堆策略和自定义 Flash 文件系统挂载，晚于 SDK 板级/MTD 初始化、早于调度器启动；不注册 FS/MIDDLE，也不复制 RF、事件、固件、lwIP、WL80211 和 manager 初始化。

## SDK 组件与板级接入模板

以下示意模板用于 SDK 组件或板级源码；`existing_component_init()` 代表该组件已有的同步初始化接口。工程自定义板级只有在 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT=y` 且该源码被 CMake 条件收录时，才可按相同回调约定注册自己负责的板级硬件流程。除此之外，应用、examples 的业务源和辅助文件均不得复制此模板或包含 `sysinit.h`。应用挂载和业务任务直接从普通入口调用，不提供应用 FS、RF、WiFi 或业务 SYSINIT 模板；MFG 只实现前述普通早晚入口，也不复制注册。

```c
#include <stddef.h>
#include <stdlib.h>
#include "sysinit.h"

static void sdk_component_sysinit(const void *arg)
{
    (void)arg;
    if (existing_component_init() != 0) {
        abort();
    }
}
SYSINIT(sdk_component, SI_SUB_DRIVERS, SI_ORDER_LAST,
        sdk_component_sysinit, NULL);
```

组件或板级注册按实际依赖选择 subsystem/order；存在依赖时分配不同 order，不照搬示意优先级。不能在应用 `main()` 再执行 SDK 已注册的入口，也不能手工再次调用 `sysinit_run_pre_schedule()`。应用自己的挂载、策略和业务任务保持普通 `main()` / 任务调用，事件在 `main()` 中注册（存在调度器分隔符时 `main()` 在续跑任务里执行）。

## 实施与验证记录（历史）

> 以下各节保留相应迁移阶段的历史实现和验证结果，不代表当前应用接入规范。旧记录中的应用/本地 SYSINIT、项目文件系统回调、由回调创建应用任务、NCP `APP/FIRST` 及当时的注册项数量，仅描述当时实现；当前以自定义板级开关的唯一例外、组件 KV 自动初始化及普通应用入口规则为准。历史构建数、ELF 注册项计数及复现命令保持原记录，不据此声称已验证最新板级配置与 MFG 入口。

6 个默认 BSP 已完成迁移，BL618DG 分别覆盖 AP、NP、LP。`board_init()` 均为空兼容入口，每条注册紧跟对应回调。复用同一板级源码的板型沿用自动初始化；独立 board overlay 保留自己的入口。SYSINIT 框架源码、SoC 启动入口和链接脚本均未修改，也没有新增板级或 WiFi 初始化开关。

板级迁移阶段使用 RISC-V GCC 14.3.0 完成以下 34 个成功构建，并逐一检查 ELF 注册表：

| 芯片 / 核 | helloworld | freertos | littlefs | wifi_tcp | macsw_bare | 额外配置 |
|---|---|---|---|---|---|---|
| BL602 | 通过 | 通过 | 通过 | WiFi4 通过 | 无对应后端 | — |
| BL702 | 通过 | 通过 | 通过 | 无对应后端 | 无对应后端 | helloworld + PSRAM 通过 |
| BL702L | 通过 | 通过 | 通过 | 无对应后端 | 无对应后端 | helloworld + PSRAM 通过 |
| BL616 | 通过 | 通过 | 通过 | FHOST 通过 | WL80211 通过 | — |
| BL616CL | 通过 | 通过 | 通过 | FHOST 通过 | WL80211 通过 | — |
| BL618DG AP | 通过 | 通过 | 通过 | FHOST 通过 | WL80211 通过 | helloworld + NP 释放分支通过 |
| BL618DG NP | 通过 | 通过 | 通过 | FHOST 通过 | WL80211 通过 | 使用前述显式 RAM / WRAM 分配 |
| BL618DG LP | 通过 | 未纳入 | 未纳入 | 无对应后端 | 无对应后端 | 保留轻量板级流程 |

34 个 ELF 检查全部通过：每项 12 字节，注册项连续、数量和顺序正确。单核板级和 DG NP 基础表为 7 项 / 84 字节；LittleFS、WiFi 各增加 2 项。DG AP 基础表为 8 项 / 96 字节，LittleFS 表中 MTD 位于从核释放之前；DG LP 为 6 项 / 72 字节，不包含 Flash/IRQ 保存或从核释放。所有已迁移 WiFi 产物均已移除原手动固件启动任务。

DG 默认 NP 内存参数构建出现 RAM 溢出，160 KB NP WRAM 的 FHOST 构建也出现 WiFi 静态区溢出；采用前述明确分配后均通过，没有为适配构建修改内存默认值或核间协议。AP 的 NP 释放分支仅做构建验证，未打包配套镜像。

额外尝试 BL702 `CONFIG_PM=y` 构建未通过：未修改的低功耗代码存在 `bl_lp_info_t`、`lp_fw_bcn_loss_level_t` 未定义、`bl_lp_io_wakeup_cfg` 声明冲突和 `LPFW_WAKEUP_*` 宏缺失。该项不计入 34 个通过项，也不作为低功耗运行验收。既有 `board_recovery()` 和低功耗初始化顺序没有改变。

此前已完成 BL616 / BL616CL 的 LTO + PSRAM，以及 BL616CL heap5 + 零长 WRAM 构建/ELF 验证；零值链接符号的条件分支在反汇编中保留。未启用 96 MHz 测试宏。后续全部 examples 迁移及其验证记录见下一节。

在相应示例目录复现主要构建：

```sh
make ninja CHIP=bl602 BOARD=bl602dk BUILD_DIR=build_sysinit_all_bl602
make ninja CHIP=bl702 BOARD=bl702dk BUILD_DIR=build_sysinit_all_bl702
make ninja CHIP=bl702l BOARD=bl702ldk BUILD_DIR=build_sysinit_all_bl702l
make ninja CHIP=bl616 BOARD=bl616dk BUILD_DIR=build_sysinit
make ninja CHIP=bl616cl BOARD=bl616cldk BUILD_DIR=build_sysinit_bl616cl
make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap BUILD_DIR=build_sysinit_all_ap
# NP 的基础 / FreeRTOS / LittleFS 示例
make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=np CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x28000 BUILD_DIR=build_sysinit_all_np
# NP 的 WiFi 示例
make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=np CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x10000 BUILD_DIR=build_sysinit_all_np
# helloworld 的 LP 镜像与 AP 从核释放分支
make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=lp BUILD_DIR=build_sysinit_all_lp
make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CONFIG_DUALCORE_NP_ENABLE=y CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x28000 BUILD_DIR=build_sysinit_all_ap_dual
# helloworld 的单核 PSRAM 分支
make ninja CHIP=bl702 BOARD=bl702dk CONFIG_PSRAM=y BUILD_DIR=build_sysinit_all_bl702_psram
make ninja CHIP=bl702l BOARD=bl702ldk CONFIG_PSRAM=y BUILD_DIR=build_sysinit_all_bl702l_psram
```

附带修复保持：堆和 PSRAM 失败停止；使用 volatile 局部值保留绝对链接符号和可选零长堆的判断；为 LittleFS 示例已有 6 个 KV 参数补齐缺失定义，保持原值。应用过滤器先接收 `INIT_DONE`，因此隐藏 SSID 策略放在 `MGMR_DONE`，避免 manager 尚未准备好。后端既有 void API 的内部行为不变。

未修改的 KV 测试和无线后端仍有编译告警，BL616 LTO 路径存在既有低功耗声明类型不一致和 PSRAM 链接脚本宏重复定义告警。

未烧录、未运行上板测试、未触发 Jenkins。启动时序、RAM/XIP 实际启动、PSRAM 读写、LittleFS boot_count 和 WiFi 扫描连接仍需硬件验收。DG 还需验证配套镜像释放从核及共享 Flash 访问；没有为未验证的 NP/LP 场景额外重做 AP 的 Flash 硬件初始化。构建与 ELF 验证不能替代上板验证。

## 全部 examples 扩展与验证（历史）

> 本节记录采用过应用 SYSINIT 的中间迁移阶段。后续规范已禁止该方案，以下旧入口归属、源码/注册数量和构建结论仅作历史保留。

全部受版本管理的 examples 已清理默认板级和 MTD 直接调用，包括普通外设、C++ POSIX 测试、文件系统、RF/WiFi、BT、Thread、共存、PMU、LVGL、OpenAMP、方案和专用固件。固定启动段由相邻 SYSINIT 回调承接；需要运行调度器的动作由回调创建原启动任务，业务任务和调度器仍由应用启动。

本轮使用独立 `build_sysinit_examples_*` 目录和同名 `_validation.log` 记录构建。最终 113 组代表性配置中 100 组完成构建，13 组被既有 API、配置或目标依赖阻断；其中 NCP 三芯片的默认与 PSRAM 共 6 组已在专用路径修正后重新通过。覆盖范围如下，不表示把每一个示例编译到每一种芯片：

| 范围 | 验证配置 |
|---|---|
| 普通入口清理 | 六芯片的 helloworld、FreeRTOS、GPIO input/output、UART polling，共 24 组 |
| 固定存储与 IRQ 上下文 | mquickjs、Lua 裸机/RTOS、JPEG 默认/SD、EasyFlash；不改变挂载和格式化策略 |
| 无线与网络 | WiFi TCP 四芯片、macsw_bare 三芯片，以及 UDP、HTTP(S)、MQTT、P2P、高吞吐、WFA、桥接、WebSocket、BLE 配网、Nethub |
| 非 WiFi 无线与共存 | Zigbee、LMAC154/CLI、Thread CLI/NCP 三芯片、两种 Thread BR、两个共存例程、BT peripheral/CLI |
| 特殊任务启动 | 五个音频例程、EMAC、OpenAMP NP、PMU 三芯片和 wl_lp、LVGL v9 与 DG 两个 OSD 例程 |
| 方案 | TvBox 两例程及 USB router 的额外芯片、双核方案 AP/NP、图传 BL616/BL616CL |
| 专用固件 | 六芯片 Boot2 ISP、DG AP Eflash Loader、两芯片 WLAN 固件；排除默认 BSP 的重复初始化 |

未通过的 13 组不计为通过，也不据此声称全部示例可直接构建：

| 配置 | 阻断原因 |
|---|---|
| OpenAI BL616 | 旧 HTTPS 代码包含不存在的 `mbedtls/net.h`；已补配置头自身需要的 `stdint.h` |
| Mimiclaw BL616 | defconfig 使用未定义的 `HTTP_PARSER` / `HTTP_PARSER_URL` |
| AWS IoT、HTTP REST BL616（2 组） | 原 TLS 代码与当前 `mbedtls_pk_parse_key()` / `mbedtls_pk_check_pair()` 参数不匹配 |
| Smartconfig SoftAP BL616 | 原 WiFi 类型和 AP/manager 接口不匹配；迁移保留原配置与调用语义 |
| RF OTA BL616 | defconfig 使用未定义的 `WIFI_TCP_HIGH_PERF` |
| wl_ble_lp BL616 | 原低功耗代码引用当前 `bl_lp_info_t` 中不存在的 BLE 字段 |
| LVGL OSD v8/v9 BL616（2 组） | 依赖 DG 的 `bl618dg_glb.h`；对应 DG AP 配置均通过 |
| 图传 BL618DG | 原 MJPEG 组件明确只支持 BL616 / BL616CL；这两个受支持目标通过 |
| MFG CL 默认、CL RAM（2 组） | 原 BT controller 的 `extern putchar` 与 picolibc 宏冲突 |
| MFG DG RAM | 原专用链接脚本缺少 picolibc TLS 起止/大小符号 |

BL616CL ROM test 的两个旧专用链接脚本补齐了 `KEEP/SORT_BY_NAME` 和 SYSINIT 起止符号。使用最小 RV32 目标文件、两条反向声明的记录和 `--gc-sections` 分别验证 Flash/RAM 脚本：记录仍保留、按优先级排序、总计 24 字节。该检查只证明链接布局，不计为整个 ROM test 工程构建通过；GEN_ROM 的库生成路径未改。WFA dualcore NP 的 CL 分支另有既有缺失链接脚本，未虚构目标支持。

examples 迁移阶段的静态检查覆盖 1319 个 C/C++ 源文件，剔除注释和字符串后扫描了 341 个 `main()`，未发现直接调用固定 board/MTD、RF、TCP/IP、固件/manager 或固定文件系统入口；当时 139 处 SYSINIT 均紧随实际回调。对全部 100 个成功构建的 ELF 检查了起止符号、12 字节记录连续性和专用硬件入口归属。

移除隐式板级选择后重新验证 32 种配置，全部构建与 ELF 检查通过：六芯片默认板、四种 WiFi TCP、六芯片 Boot2、DG Eflash、两种 WLAN、NCP 三芯片默认/PSRAM 六配置、DG NP/LP、LittleFS BL616/DG AP/NP，以及 AVE/MStar 两种复用板型。直接在既有构建目录增量重配，同时检查 Ninja 实际编译源，确认专用固件不编译默认 `board.c` / `board_ap.c`。NCP 六配置均为 `board_ncp → mtd → thread_bootstrap`，分区表由 MTD 组件唯一初始化；该阶段 examples/BSP/公共 WiFi 源中共有 138 处 SYSINIT。LittleFS 的 MTD 仍早于挂载，DG AP 的 MTD 仍早于从核释放。

历史阶段采用显式板级源接入，已验证更换实际编译源会更新构建图；不依赖头文件是否存在来改变默认 BSP、MTD 或 WiFi 的初始化归属。当前工程以本规范的 Kconfig 自定义板级条件为准。

Lua/display 的临时 IRQ、共存的动态板型与 RF 准备、USB/SD 热插拔、挂载测试循环、Flash 救援与低功耗恢复均保持在各自适用的上下文；共存 WiFi 在 RF 前置条件满足后由 SDK 自动启动。

复现举例：

```sh
make -C examples/peripherals/gpio/gpio_input_output ninja CHIP=bl702 BOARD=bl702dk BUILD_DIR=build_sysinit_examples_bl702
make -C examples/wifi/sta/wifi_mqtt ninja CHIP=bl616 BOARD=bl616dk BUILD_DIR=build_sysinit_examples_bl616
make -C examples/lua ninja CHIP=bl616 BOARD=bl616dk CONFIG_FREERTOS=y BUILD_DIR=build_sysinit_examples_rtos
make -C examples/tpjdec_disp ninja CHIP=bl616 BOARD=bl616dk CONFIG_FATFS=y CONFIG_FATFS_SDH_SDCARD=y BUILD_DIR=build_sysinit_examples_sd
make -C examples/thread/openthread_ncp ninja CHIP=bl702l BOARD=bl702ldk BUILD_DIR=build_sysinit_examples_bl702l
make -C examples/lvgl/lvgl_v9_with_osd ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap BUILD_DIR=build_sysinit_examples_bl618dg
```

本轮仍仅做源码、构建和链接验证，没有烧录、上板或 Jenkins 测试。

## WiFi 由 SDK 自动接入的验证（历史）

> 本节保留 SDK 自动接入阶段的原验证记录和数量；后续应用 SYSINIT 清理及 KV/板级归属调整不追加计入这些结果。

应用 CMake 不再添加公共 WiFi 启动源，SDK 根据现有 Kconfig 自动编译 `wifi_startup` 库并保留唯一的 `wifi_start` 注册项。普通 FreeRTOS 示例不增加任何 WiFi 头文件、调用或本地 SYSINIT，分别仅增加以下配置完成构建：BL602 的 `CONFIG_WIFI4=y`，BL616 / BL616CL / BL618DG AP 的 `CONFIG_WIFI6=y`，以及 BL616 的 `CONFIG_WIFI6=y CONFIG_WL80211=y`。BL616 WL80211 另通过 `CONFIG_IPV6=y CONFIG_LWIP_ALTCP=y` 组合构建。DG NP 也只增加 `CONFIG_WIFI6=y` 接入，使用前述显式 RAM / WRAM 分配；双核方案 NP 额外覆盖原 WiFi 业务分支开启的构建。

本阶段共尝试 46 种代表配置，43 种构建通过：

| 范围 | 成功配置数 | 覆盖 |
|---|---|---|
| 普通 FreeRTOS 仅通过配置接入 | 7 | WiFi4 BL602、FHOST BL616/CL/DG AP/NP、WL80211 BL616、WL IPv6 + ALTCP |
| 普通 WiFi / 网络 / AT | 18 | TCP 四芯片、UDP、P2P、高吞吐、macsw、WFA、WebSocket、BLE 配网、两种桥接、Nethub、UART FHOST/WL、SPI/USB AT |
| 低功耗与组合无线任务 | 8 | wl_lp 三芯片及 WL、DG BZ 共存、WiFi/BLE、音频、OpenAMP NP |
| 方案与显示/网络组合 | 8 | 图传正确板型、双核 AP、NP 默认/开启 WiFi、LMAC154 CLI、Thread WiFi BR、LVGL OSD 默认/USB |
| 关闭 WiFi 的基础回归 | 2 | BL602、BL616 helloworld |

43 个 ELF 的 SYSINIT 记录均连续且每项 12 字节；Ninja 实际编译源与入口数量一致。40 个启用 WiFi 的产物只保留 SDK 的一条 `wifi_start`，另 3 个未启用 WiFi 的产物没有该项。检查了记录内的真实函数指针和名称，以及 AT 的 `wifi_start → at_wifi_events`、显示方案的 `wifi_start → display_startup` 顺序。examples 和 AT 内置示例均未残留 WiFi 通用固件、主机后端、manager 或 async 初始化调用；公共启动源仅由 SDK 组件 CMake 引入。

额外三组未通过，不计入成功项：macsw GCOV 使用未定义的 `GCOV_DUMP` 配置；TCP BL616CL 强制 WL 后端仍依赖 FHOST 的头文件和扫描回调接口；Nethub 强制 WL 后端的旧 CLI 引用不存在的 `twt_setup_params_struct_t`。默认后端的 TCP/Nethub、最小 WL、低功耗 WL 和 AT WL 均已通过，未为修复这些额外配置扩改业务 API。

这组最小验证同时修正了以前由 WiFi 示例补齐的组件依赖：默认 MAC 软件配置、后端的 lwIP/RF/crypto/DHCP 依赖、WL80211 supplicant 和 WiFi4/WL80211 的默认 lwIP 配置。项目已有 `lwipopts_user.h` 继续优先；FHOST 默认缓冲区数量使用实际 MAC 软件配置的 `CFG_*` 定义，不再引用失效的私有宏。WL 默认发送 headroom 满足 MAC 描述符尺寸，MDNS、ALTCP/TLS 和 IPv6 随对应配置启用。WiFi4 shell 命令只在使能 shell 时编译，不强迫最小应用启用命令行。

通用后端初始化仅在 SDK 中执行。应用订阅事件时在 `main()` 中注册（分隔符存在时 `main()` 在续跑任务里执行，先于 WiFi 任务发布事件）；AT 的 WL/DHCP 桥由组件提前注册，UART/SPI/USB AT 业务任务等待 SDK 后端就绪后继续初始化。OpenAMP、低功耗、共存、图传、Thread BR、LMAC154 与 LVGL 保留自身业务、PM 和 IPC 顺序，删除复制的 WiFi 通用启动。

复现最小接入，无需编辑应用源码：

```sh
make -C examples/freertos ninja CHIP=bl616 BOARD=bl616dk CONFIG_WIFI6=y BUILD_DIR=build_sysinit_wifi_config_only
make -C examples/freertos ninja CHIP=bl602 BOARD=bl602dk CONFIG_WIFI4=y BUILD_DIR=build_sysinit_wifi_config_only_bl602
make -C examples/freertos ninja CHIP=bl616 BOARD=bl616dk CONFIG_WIFI6=y CONFIG_WL80211=y BUILD_DIR=build_sysinit_wifi_config_only_wl
```

## 应用层 SYSINIT 清理的验证（历史）

> 本节记录自定义板级开关引入之前的应用入口清理。源码扫描零匹配、板级归属和构建/注册计数只对应当时版本，不能替代末尾的当前验证；当前允许的唯一应用目录例外仍是已启用开关的自定义板级源码。

本阶段将固定组件初始化归还组件，将专用硬件启动与普通业务分离。应用只保留普通业务入口、调度器前事件订阅、业务任务和自有媒体/镜像挂载；不在其他业务文件注册，也不使用宏包装规避分层。

检查 SDK examples 和嵌套 AT examples 的 1797 个 C/C++ 源码及头文件，忽略大小写的 `sysinit` 字串为零匹配。应用内没有 `lfs_kv_init()`、`bflb_mtd_init()` 或复制的 WiFi 固件/后端/manager/async 初始化调用。仅保留 7 处已复审的运行时 RF 调用：5 个蓝牙示例的 standalone 重配、wl_ble_lp 的运行时重配，以及 DG 共存调试命令。

KV 使用现有 `CONFIG_LITTLEFS_KV_EASYFLASH` 由组件初始化固定 PSM 分区；蓝牙 settings、NIMBLE 持久化、AT 存储及依赖 KV 的时钟源配置补齐该功能依赖，组件内原有 lazy MTD/KV 初始化也一并删除。兼容 API 的成功幂等行为不能作为保留重复调用的理由。裸 LittleFS 库和应用自有媒体/镜像挂载策略不变。

使用 `build_sysinit_layers_*` 隔离构建目录共尝试 67 种代表配置，61 种通过：

| 范围 | 成功配置数 | 覆盖 |
|---|---|---|
| 存储示例 | 10 | Easyflash 六芯片；LittleFS、Lua、JPEG、MQuickJS BL616 |
| 完整专用板级（历史） | 15 | Boot2 六芯片、Eflash DG、WLAN BL616/CL、NCP 三芯片默认/PSRAM |
| 网络、AT、显示与方案 | 13 | TCP、BLE 配网、Nethub、UART FHOST/WL、SPI/USB AT、AP/STA 桥、Thread WiFi BR、图传、NP WiFi、LVGL 默认/USB |
| 不改普通 FreeRTOS 源码、仅配置接入 | 4 | BL616 RF+KV、WiFi6+KV、关闭状态；BL602 RF+KV |
| MFG 板级补充（历史） | 1 | DG 普通镜像 |
| 蓝牙、低功耗、共存、OpenAMP | 9 | Peripheral/CLI/NIMBLE BL616、wl_lp BL616/CL/DG/WL、DG BZ 共存、OpenAMP NP |
| 非 WiFi Thread / LMAC | 3 | Thread CLI、Ethernet BR、plain LMAC154 BL616 |
| 音频与 Zigbee | 6 | Player、Player WiFi、Player MP3；Light、Coordinator、Zigbee Thread BL616 |

直接解析 61 个 ELF 的 451 条 SYSINIT 记录：每项 12 字节且连续，记录名称及真实回调指针均与实际编译的 SDK 组件或 BSP 源码对应。按生成配置检查组件只有一个入口：MTD 41 项、KV 27 项、独立 RF 14 项、WiFi 23 项、AT WL 事件桥 1 项。验证 MTD 在 KV 之前、DG AP MTD 在从核启动之前、WiFi 在 AT 桥之前、MFG 早期准备与硬件准备在 RF 之前。15 个完整替代板级的实际编译图没有默认 `board.c` / `board_ap.c`，MFG 继续补充默认 BSP。

其余 6 种未通过，不计入成功项，原因均为既有构建问题或目标不支持：

| 配置 | 限制 |
|---|---|
| Eflash BL616 | 工程明确拒绝该目标：`eflash_loader port for bl616 does not exist` |
| Peripheral BL702，显式选择现有 m0s1p 控制器库 | 控制器 HCI 提供者的 `putchar` 声明与当前 libc 宏冲突 |
| MFG BL616CL 普通 / RAM | `putchar` / `stdout` 宏冲突，共两组 |
| MFG DG RAM | 原链接脚本缺少 libc TLS 符号 |
| wl_ble_lp BL616 | 原业务引用不存在的 `bl_lp_info_t` 字段 |

复现组件拥有初始化，无需编辑应用源码：

```sh
make -C examples/freertos ninja CHIP=bl616 BOARD=bl616dk CONFIG_RF=y CONFIG_LITTLEFS=y CONFIG_LITTLEFS_KV_EASYFLASH=y BUILD_DIR=build_sysinit_layers_bl616_rf_kv
make -C examples/freertos ninja CHIP=bl616 BOARD=bl616dk CONFIG_WIFI6=y CONFIG_LITTLEFS=y CONFIG_LITTLEFS_KV_EASYFLASH=y BUILD_DIR=build_sysinit_layers_bl616_wifi_kv
make -C examples/freertos ninja CHIP=bl602 BOARD=bl602dk CONFIG_RF=y CONFIG_LITTLEFS=y CONFIG_LITTLEFS_KV_EASYFLASH=y BUILD_DIR=build_sysinit_layers_bl602_rf_kv
```

根仓库及已修改的 AT、lwIP、WiFi6、WL80211 嵌套仓库差异检查通过。本阶段仅做源码、构建和链接验证，没有烧录、上板或 Jenkins 测试。

## 自定义板级开关与 MFG 普通入口的验证（历史阶段）

本阶段按最新的 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT` 契约验证 31 种代表配置：28 种构建通过，3 种被既有 MFG 构建问题阻断，不计为通过。结果与上述历史批次分开记录。

| 范围 | 尝试 | 通过 | 覆盖 |
|---|---|---|---|
| 默认板级 | 12 | 12 | 六芯片 helloworld、DG NP/LP、两种复用板型、EasyFlash BL616、WiFi TCP BL616 |
| 自定义板级 | 15 | 15 | 六芯片 Boot2 ISP、Eflash DG、WLAN BL616/CL、NCP 三芯片默认/PSRAM |
| MFG 默认 BSP + 普通早晚入口 | 4 | 1 | DG 普通镜像通过；CL 普通/RAM 与 DG RAM 保留既有阻断 |

DG NP 的验证固定使用 `CONFIG_RAM_FOR_AP_SIZE=0x40000 CONFIG_WRAM_FOR_AP_SIZE=0x10000`。三个未通过配置分别是 MFG BL616CL 普通/RAM 的 `stdout` 宏冲突，以及 MFG DG RAM 链接脚本缺少 TLS 符号；本阶段未扩改这些既有问题。

28 个通过产物包含 15 个自定义板级和 13 个默认板级产物（含通过的 MFG DG）。逐一检查实际 Ninja 编译图、ELF 中的记录名称和真实回调指针，全部 146 条 SYSINIT 记录均通过连续性、归属和顺序检查。15 个自定义板级产物都未编译 SDK 公共 `bsp/board/board.c`、所选默认 BSP 的 `board.c` 或 DG 默认 `board_ap.c`，各自恰好保留一条工程板级注册；启用的组件入口仍存在，合计 MTD 7 项、KV 1 项、WiFi 1 项，且各启用产物只有一条对应组件入口。

MFG DG 产物保留默认板级和 SDK 公共注册，`board_early_init()`、`board_late_init()` 符号解析到工程强定义而非弱定义，验证了 `board_early → board_prepare → board_late → RF` 的相对顺序。MFG 工程本身没有 SYSINIT 或 `sysinit.h`。

静态扫描 SDK examples 和嵌套 AT examples 的 1808 个 C/C++ 源码及头文件，仅以下 6 个自定义板级文件出现不区分大小写的 `sysinit` 字串：

- `examples/boot2_isp/board.c`
- `examples/eflash_loader/board.c`
- `examples/wlan/wlan_fw/board.c`
- `examples/thread/openthread_ncp/board_bl616.c`
- `examples/thread/openthread_ncp/board_bl702.c`
- `examples/thread/openthread_ncp/board_bl702l.c`

它们所属的四个工程均启用自定义板级配置，并由 CMake 条件控制收录；没有应用 FS、RF、WiFi 或业务注册。已移除的板级选择机制和目录在源码中均无引用。此次验证没有烧录、上板或 Jenkins 测试，构建与 ELF 检查不代表完成硬件运行验收。

## 专用固件关闭 SYSINIT 的验证（历史阶段，回退路径已撤销）

以下数据记录上一阶段产物，其中默认 BSP/MTD 的关闭模式回退以及 MFG 的四步手动调用不再是当前实现；不能据此声称当前专用启动流程已通过运行验证。

增加全局 `CONFIG_SYSINIT`，默认 `y`。LPFW、MFG 和 Boot2 的 defconfig 明确设置 `n`，不只跳过板级包装器，而是禁止整个镜像注册和分派 SYSINIT，包括 RF、MTD 等组件入口。`sysinit_run_pre_schedule()` 保留为空兼容函数，使现有 SoC 启动代码不需要按工程分叉，关闭时不引用初始化表。

关闭模式由固件显式初始化：LPFW 保留自己的低功耗启动；Boot2 调用 `boot2_board_init()` 后继续 Flash 探测/救援；MFG 按 `board_early_init() → board_init() → board_late_init() → rfparam_init()` 启动。默认 BSP 的手动 `board_init()` 复用原有步骤，MTD 的公开 `bflb_mtd_init()` 在关闭模式恢复检查返回值的分区加载功能。普通应用默认仍自动初始化，不要求恢复任何手动调用。Eflash、WLAN、NCP 的自定义板级自动模式不变。

本阶段共尝试 26 种配置，23 种构建通过，3 种 MFG 既有问题阻断：

| 模式 | 尝试 | 通过 | 覆盖 |
|---|---|---|---|
| SYSINIT 关闭 | 13 | 10 | 三个 LPFW、六芯片 Boot2、MFG DG 普通镜像通过；MFG CL 普通/RAM、DG RAM 阻断 |
| SYSINIT 开启 | 13 | 13 | 六芯片 helloworld、DG NP/LP、EasyFlash、WiFi TCP、NCP BL616、Eflash DG、WLAN CL |

三个阻断仍是 MFG CL 普通/RAM 的 `stdout` 宏冲突，以及 DG RAM 缺少 TLS 链接符号，本阶段未扩改。

检查全部 23 个通过 ELF：10 个关闭模式均没有 `_sysinit_*` 注册记录，初始化表为空或不存在，也未生成禁用宏中的占位函数；13 个开启模式保留连续的 12 字节注册记录。EasyFlash 和 WiFi TCP 分别保留组件 KV、WiFi 自动入口。六个 Boot2 的 `main` 反汇编均包含对 `boot2_board_init()` 的调用；MFG DG 的 `main` 反汇编确认四个手动调用按上述顺序执行。公共早晚包装源未进入关闭模式编译图。差异格式检查通过。没有烧录、上板或 Jenkins 测试。

## 关闭只停用初始化的修正验证（历史，examples 已恢复）

默认 BSP 的 `board_init()` 和 `bflb_mtd_init()` 均不执行初始化；兼容入口只在旧调用发生时输出一次弃用提示。撤销 MFG 上一轮补加的早期、默认 BSP、晚期和 RF 四个调用，删除对应头文件依赖。Kconfig 与接口说明不再承诺关闭时补做初始化，普通应用应保持 `CONFIG_SYSINIT=y`。

本轮十二项构建全部通过：默认开启模式的六芯片 helloworld，以及关闭模式的三个 LPFW、BL616/BL618DG Boot2 和 BL618DG 普通 MFG。六个关闭模式 ELF 均没有 SYSINIT 注册记录，初始化表为空或不存在。静态检查确认六个默认板和 MTD 的兼容函数体为空，MFG 不含上述补偿调用；在关闭配置下独立编译并运行分派验证程序，回调执行次数为零，且不引用链接表。

MFG 当前没有独立完整板级启动路径；本轮只验证其构建与关闭语义，不宣称其可独立启动。没有烧录、上板或 Jenkins 测试。

## 旧应用兼容层验证（当前）

为保留迁移前的 examples 源码，应用侧固定初始化调用恢复到迁移前版本，SDK 侧保留唯一真实初始化路径。默认 BSP 的 `board_init()` 与 MTD 的 `bflb_mtd_init()` 每次调用直接打印弃用提示；不会重新执行 Flash、时钟、堆或分区初始化。分区表的真实初始化同样收口到 boot2 的 SYSINIT 记录：`_bflb_boot2_init()` 由 `boot2_sysinit()` 调用，公开的 `bflb_boot2_init()` 与 `bflb_mtd_init()` 均为空行为兼容入口。LittleFS KV 的真实初始化函数 `_lfs_kv_init()` 为全局函数并在 `lfs_kv.h` 声明。公开入口 `lfs_kv_init()` 现为统一的 deprecated 兼容入口：由自动 KV 注册负责初始化，公开入口打印提示后直接返回 `LFS_KV_OK`；关闭 SYSINIT 的构建可显式调用全局 `_lfs_kv_init()`。`examples/easyflash` 已移除应用侧显式初始化调用，完全依赖 SYSINIT。

WiFi4、FHOST 和 WL80211 将固件任务、host、manager 的真实实现拆为 SDK 私有入口，SYSINIT 只调用私有入口。公开旧入口保留原签名，每次调用直接打印弃用提示并返回兼容结果，不使用共享内部头文件、警告宏或原子去重标志，避免第二次创建任务、重置 host 或重复发布初始化事件。`EV_WIFI` 改用 WL80211 公开的 `wifi_mgmr_sta_connect` 地址作为事件目录 tag，不再依赖 `wifi_mgmr_init`。TCP/IP 初始化和媒体挂载、连接和配网仍是业务运行时 API，没有被全局屏蔽；RF 固定初始化由 SYSINIT 和 `_rfparam_init()` 承担，公开 `rfparam_init()` 变为空兼容入口。

验证结果：BL616 helloworld、BL602 WiFi4 `wifi_tcp`、BL616 FHOST `wifi_tcp` 和 BL616 EasyFlash 均完成构建；WiFi 后端使用既有构建参数执行 11/11 交叉 `-fsyntax-only` 检查；早期 WiFi 兼容入口的 host 并发检查共调用 8,800 次，当时的 11 个一次性提示各输出一次，整数接口均返回 0；现已移除兼容提示去重状态，每次旧调用直接打印。示例工作树中除两个从迁移提交删除、已恢复为父提交内容的旧文件外，跟踪文件与迁移前提交一致。上述验证未包含烧录、上板或 Jenkins 测试。

本轮补充验证：修正 TCP/IP 复用和启动任务优先级后，BL602 WiFi4、BL616 FHOST 再构建均通过；移除新增 KV 编译期弃用属性后，EasyFlash 再构建通过且无新增弃用编译警告。旧 EasyFlash 默认仅启用 LITTLEFS，其公开 KV 入口仍负责显式初始化；额外使用命令行 `CONFIG_LITTLEFS_KV_EASYFLASH=y` 构建也通过，覆盖 SDK 自动 KV 后旧入口的幂等兼容。SDK `CONFIG_SYSINIT` 对已有 `CONFIG_BOOT2=y` 默认关闭，恢复的 BL616 与 BL618DG AP Boot2 构建通过。

网络后续验证通过 14/14 交叉语法检查及 60/60 host 场景：三种后端、core locking 开关、应用是否已创建 TCP/IP core、五档应用任务优先级。使用实际函数体和 async_event 实现，验证单次 core 创建、原 callback/arg 保留、旧应用订阅先于 SDK 启动以及 INIT/MGMR 事件各送达一次；这些是 host 调度模型验证，不能代替硬件时序验收。

BL616 `wifi_tcp` 改选 WL 后端的完整构建未通过：恢复后的应用引用 FHOST 专用 `lwiphooks.h`、`wifi_mgmr_scan_frame_t` 及 scan frame 字段，超出通用启动 wrapper 的兼容范围。WL 的 SDK 源码交叉检查和 host 验证通过，不据此宣称该示例完整构建通过。

专用工程的归属必须另行确认。WLAN 已有 `board_overlay.h` 和独立 `firwmare_board_init()`，且启用 BOOT2；NCP 的重复堆注册由 MM 原有 initialized/heap-ID 检查拒绝，不会清空已分配堆，但完整自定义硬件流程仍会重复默认板级动作。本轮没有修改 MM。

Eflash BL618DG 恢复原始配置后实际构建失败：`undefined reference to g_tlsf_allocator`。原配置关闭分配器，而默认 SYSINIT 板级 heap 初始化使 MM 可达；该工程没有可用于选择独立启动的现成功能标志。命令行显式 `CONFIG_SYSINIT=n` 的 BL618DG AP 构建通过，保留原独立 port 启动。默认配置的冲突仍需专用固件配置例外解决；仅靠旧公开初始化 wrapper 无法解决。本轮未通过工程名或路径隐式识别 Eflash，也未修改其已恢复的应用配置。未完成全部专用固件的运行兼容验收。

## WiFi 注册归入既有组件（当前）

已删除公共 WiFi 启动源及独立 `wifi_startup` 库。WiFi4、FHOST、WL80211 各自已有的平台适配文件保留私有启动回调及紧邻的 `WIRELESS/FIRST` 注册，继续使用唯一的 `wifi_start` 记录名称。WiFi4 和 FHOST 复用平台已有的异步事件唤醒器。原来的公共就绪接口由所选后端实现，旧启动入口的弃用行为保持不变。

六种配置构建及最终 ELF/编译图检查通过：BL602 WiFi4、BL616 FHOST、BL616 WL80211、BL618DG AP FHOST+COEX、BL616 UART AT+WL80211，以及 BL616 无 WiFi 的 helloworld。启用 WiFi 的五个产物均只有一条记录，真实回调指向所选组件的本地静态函数；无 WiFi 产物没有该记录。编译图均不再包含已删除的公共启动源。

使用真实交叉编译参数预处理迁移前后源码，逐一对比 RF、启动任务、事件处理、注册回调和就绪查询函数体。WiFi4、FHOST、WL80211、DG 共存、WL LPAPP 和 WL AT 六条配置分支当时保持了一致，保留 TCP/IP core 复用、真实 INIT/MGMR 同步、共存等待及低功耗 500ms 等顺序（idle 后提升优先级的做法已在后续改为 main 前同步初始化时移除）。2026-11-11 审计复核：WL80211 的 LPAPP 500 ms 延时与 DG COEX+FHOST 的共存等待顺序并未真正保留（平台文件只有通用 300 ms settle、DG COEX 等待在 `main()` 前无法满足），见 `SYSINIT_MIGRATION_AUDIT_2026-11-11.md` V5/V6；其余顺序保持。WL 严格编译要求 RF 头文件两个无参数声明补全 `(void)`，未改变接口行为。examples 与 MM 均无本轮修改；未执行上板或 Jenkins 测试。

### RF 冷启动归还 rfparam 驱动（当前）

WL80211 的 `wifi_start` 启动任务不再初始化 RF：`wl80211_platform.c` 只保留自身的事件通知、系统 filter、启动任务和后端初始化，BL616 仍在创建固件任务前恢复链接配置的 EM 分配。RF 驱动的两个适配文件只在 `!defined(CONFIG_WIFI4) && !defined(CONFIG_FHOST) && !defined(CONFIG_WLAN) && !defined(CFG_DBG_RUN_ON_FPGA)` 时注册冷启动记录，因此 WL80211 和无 WiFi 后端的配置都由 RF 驱动在 `WIRELESS/FIRST` 通过内部入口执行唯一的 RF 初始化，失败时保留 `PHY RF init failed!` 日志并 crash；WiFi4、FHOST 和专用 WLAN 的 RF 归属不变，仍不出现驱动冷启动注册。`wl80211_platform.c` 不再包含 `rfparam_adapter.h`。

公开的 `rfparam_init()` 在 `CONFIG_SYSINIT=y` 时是空兼容入口：只打印弃用提示并返回成功，不再执行 RF 初始化。真实初始化改由 SDK 内部入口 `_rfparam_init()` 承担，调用方为 RF 驱动的 `WIRELESS/FIRST` 注册、WiFi4/FHOST 启动任务，以及 DG 板级 `board_rf.c` 的运行时 RF 重配；应用和组件不得直接调用该内部入口。`CONFIG_SYSINIT=n` 时公开入口尾调用内部入口，保持 MFG、LPFW、Boot2 等自启动固件的真实初始化。examples 中应用级 `rfparam_init()` 调用已清理；需要真实运行时 RF 重配的旧业务（如 DG 蓝牙 standalone 路径）改用板级 RF 接口。

验证（构建 + 对象/ELF 检查，未烧录、未上板、未运行 Jenkins）：

- 13 种配置构建通过：freertos 的 BL616 WL80211、BL616CL WL80211、BL618DG AP WL80211、BL616 FHOST、BL602 WiFi4、BL616 仅 RF、BL618DG AP FHOST+COEX、BL616 RF + `CONFIG_SYSINIT=n`；应用示例 BL616 `wifi_tcp`（FHOST）、BL616 `macsw_bare`（WL）、BL616 蓝牙 peripheral、BL616 UART AT+WL80211、BL616CL `wl_lp`（WL+LPAPP）。`wifi_tcp` 切到 WL 的构建仍因既有 `lwiphooks.h`/scan frame API 不兼容失败，与本轮无关。
- 目标文件检查：`CONFIG_SYSINIT=y` 的 `rfparam_adapter.c.obj` 中 `rfparam_init` 只有弃用打印和 `return 0`，不引用内部入口；`CONFIG_SYSINIT=n` 的同一函数是对 `_rfparam_init` 的尾调用。
- ELF 检查：WL 三芯片、FHOST、WiFi4、仅 RF 产物各有恰好一处 `_rfparam_init` 冷启动调用点；DG `FHOST + COEX` 为 0（共存模块拥有 RF）；`SYSINIT=n` 产物没有 `_sysinit_*` 记录。三个 WL 产物和仅 RF 产物含 `_sysinit_rfparam`，三个 WL 产物记录顺序为板级服务 → `rfparam` → `wifi_start`；仅 RF 产物没有 `wifi_start`。`macsw_bare`、`wifi_tcp`（FHOST）、蓝牙 peripheral 和 `wl_lp` 产物中，应用调用的公开 `rfparam_init` 为打印+返回成功，反汇编确认它不调用内部入口；这些配置的真实初始化分别来自 `rfparam` SYSINIT、FHOST 启动任务和 `rfparam` SYSINIT。AT+WL 产物记录顺序为 `mtd → rfparam → wifi_start → at_wifi_events`（该批次记录名为 `mtd`；bflb_boot2 迁移后同名动作的记录改名为 `boot2`，subsystem/order 与顺序不变）。
- 源码检查：SDK/驱动/BSP 中除 rfparam 适配文件本身外已无公开 `rfparam_init` 调用者；内部入口只被 `rfparam` SYSINIT、WiFi4/FHOST 平台启动和 DG `board_rf.c` 使用，声明放在非公开的 `rfparam_adapter_internal.h`。RF 冷启动由 rfparam 的 `WIRELESS/FIRST` 记录在调度器续跑任务里执行，不再需要 wl80211 启动任务内初始化；仍需硬件时序验收。
- 已解决（2026-11-12）：BL618DG `CONFIG_COEX` 的 WIRELESS 路径不再在 `platform_chip_bl618dg.c` 中循环等待 `wifi_mgmr_coex_rf_status_get()==WIFI_MGMR_COEX_OK`。板级 RF 拓扑和 SPDT GPIO 改为编译期 Kconfig（定义在 wifi6 子模块的 `components/wireless/wifi6/Kconfig`，菜单 `Wi-Fi/Bluetooth coexistence`：`CONFIG_COEX_BOARD_TOPOLOGY_*`、`CONFIG_COEX_BOARD_SPDT_GPIO`，由 `components/Kconfig` 以 `osource` 引入），`WIRELESS` 记录在启动 Wi-Fi 固件/manager 之前按该配置调用 `wifi_mgmr_coex_board_configure()` 与 `wifi_mgmr_coex_rf_prepare()`，校验 RF 状态通过后才继续，失败时打印日志并中止，因此不再依赖 shell 输入。启动命令 `wifi_coex_board_config`/`wifi_coex_init` 已退役、不再从 shell 导出（RF 准备完全由 SYSINIT 拥有）；运行时 `wifi_coex_start/stop/status/duty_set/protection` 和调试转储不变。BL618DG `CONFIG_COEX` 构建若未选择拓扑，会以 `#error` 明确失败；`examples/coex/wifi_bz_coexm` 的 defconfig 显式选择单天线 SPDT 拓扑和 GPIO18，应用启动只保留 `wifi_bt_init` 启动 Bluetooth。本轮已完成构建验证（含配置生成与编译），未进行上板冷启动测试，硬件时序验收仍待补。

### BL618DG 蓝牙 standalone RF 路径收回板级（当前）

`7346b6c` 把 RF 冷启动迁入 SYSINIT 后，`examples/btble/*` 仍保留迁移前的 `rfparam_init() -> cmd_set_btble_standalone() -> rfparam_init()` 序列；公开 `rfparam_init()` 已是空兼容入口，切换 standalone 后不会再有第二次真实 `_rfparam_init()`，BL618DG 蓝牙广播因此无法正确发出。修复把路径选择收回到板级：

- `CONFIG_BTBLE_USE_STANDALONE_PATH` 继续作为“板级 standalone 路径”的编译期开关，但**不新增全局 Kconfig 符号**：需要它的仅蓝牙示例分别在各自 `Kconfig` 中声明（与 `examples/pmu/wl_ble_lp` 的既有模式一致），默认 combo，用 `CONFIG_BTBLE_USE_STANDALONE_PATH=y` 选择。这样产品工程可以在自己的 Kconfig 中继续定义同名符号而不冲突，LPFW 等非 SYSINIT 镜像也不需要依赖 SYSINIT 概念；旧示例 Makefile 只转发 `-D...=1` 的失效 plumbing 删除。
- `bsp/board/bl618dgdk/board_rf.c` 新增 `WIRELESS/SECOND` 记录 `board_rf_btble`：在 RF 驱动 `WIRELESS/FIRST` 冷启动之后，standalone 配置执行 `cmd_set_btble_standalone()` + `_rfparam_init()` 重新应用 PHY 参数（`rf_pri_init()` 依据 `rf_bz_only_enable` 执行 BZ-only 校准），combo 配置执行 `cmd_set_btble_combo()`；失败打印日志并 `abort()`。记录限定为 BL618DG AP、启用 Bluetooth 且无 WiFi 后端（WiFi4/WiFi6/FHOST/WLAN）、未启用 `CONFIG_SYSINIT_CUSTOM_BOARD_INIT` 且非 FPGA 调试的镜像；WiFi 后端的 RF 归属不变。`CONFIG_SYSINIT=n` 或自定义板级的工程需自行选择路径并执行后续 RF 初始化。
- 仅蓝牙的 BT 示例（peripheral、central、btble_cli、btblecontroller_test、btble_nimble、btble_autopts、a2dp_player）删除应用侧 `rfparam_init()`/`cmd_set_btble_*` 调用，并在各自 Kconfig 中声明 `BTBLE_USE_STANDALONE_PATH` 开关。`examples/pmu/wl_ble_lp` 是启用 BLE 低功耗（LPAPP）的普通应用（`CONFIG_SYSINIT=y`），不是 LPFW 镜像：该应用只在构建末尾通过 `CONFIG_POST_BUILDS_CONCAT_WITH_LP_FW` 把 LPFW bin 拼接进自己的镜像；真正的 LPFW 由 `examples/pmu/lp_fw/*` 独立构建（BL618DG LPFW 显式 `CONFIG_SYSINIT=n`，启动由 `lp_clock_init`/`lp_SystemInit`/`lp_board_init` 承担）。它同时启用 WiFi6/FHOST，RF 冷启动归 WiFi 后端，不在 `board_rf_btble` 板级记录（只覆盖无 WiFi 后端的 BL618DG AP 镜像）的覆盖范围，其 standalone 切换后的真实 RF 重配由应用侧在切换路径后调用 `board_rf_ctl(BRD_CTL_RF_INIT_BZ)` 完成。仍含 WiFi 后端的示例（smartconfig_ble、wifi_a2dpsource、lmac154 AP 启动、wifi_bz_coexm 调试命令）的运行时路径选择保持原代码，待改用板级运行时 RF 接口并做上板时序验收。

验证（构建 + ELF 检查，未烧录、未上板、未运行 Jenkins）：BL618DG AP `btble/peripheral` 在 `CONFIG_BTBLE_USE_STANDALONE_PATH=y` 与默认 combo 两种配置下构建通过，`btble/central` standalone 配置亦通过；BL616 `btble/peripheral` 回归构建通过；BL618DG LPFW 的配置生成保持原样；standalone 产物中 `_rfparam_init` 冷启动调用点为 rfparam `WIRELESS/FIRST` 与板级 `WIRELESS/SECOND` 两处，combo/BL616 产物只有驱动冷启动一处；`_sysinit_rfparam` 位于 `_sysinit_board_rf_btble` 之前；应用 `main()` 不再引用 `cmd_set_btble_*`/`rfparam_init`。CI 构建矩阵目前没有 DG standalone 变体，建议后续增加（例如 `btble_peripheral` 的 `CONFIG_BTBLE_USE_STANDALONE_PATH=y` 行）以防回归；硬件扫描与时序验收仍待补。


### AT 组件去掉重复的 WiFi ready 等待（当前）

AT 组件内部的 `wifi_startup_wait_ready()` 调用已删除：`at_wifi_cmd_regist()` 和三个后端的 `at_wifi_start()` 不再检查后端就绪，也不再把 `wifi_startup.h` 作为组件依赖；AT 示例 `app_wifi_init()` 和恢复版 Nethub 示例中的阻塞等待也已删除。`wifi_startup_is_ready()`/`wifi_startup_wait_ready()` 及头文件 `components/wireless/include/wifi_startup.h` 随后整体删除（见本节末尾的当前清理记录）：异步事件循环由 `EVENTS` 记录在应用入口前初始化，应用在 `main()` 中订阅事件，后端完成后发布兼容的 `INIT_DONE`/`MGMR_DONE` 事件，不再用轮询标志同步。WiFi 层始终保留底层事件桥；AT 的 `WIRELESS/SECOND` 记录只注册 `EV_WIFI` 应用层观察者，用于转发 AT 事件通知。直接调用 `at_module_init()` 的其他工程需要自行保证 WiFi 命令在后端启动后下发。

验证：BL616 UART AT+WL80211、BL616 UART AT+FHOST 和 BL616 SPI AT+FHOST 构建通过且无错误；三个 ELF 中均不存在 `wifi_startup_wait_ready()`/`wifi_startup_is_ready()` 符号。未烧录、未上板、未运行 Jenkins。

AT v2.0 适配层不再直接调用 SDK 拥有的 WiFi 启动入口：`at_core/v2.0/src/at_wifi/at_wifi_fhost.c` 删除 `wifi_mgmr_init()` 以及未使用的 `wifi_mgmr_task_start()`/`fhost_init()` 声明，`at_core/v2.0/src/at_wifi/at_wifi4_adapter.c` 删除 `wifi_mgmr_task_start()`。两个适配层对 `CODE_WIFI_ON_INIT_DONE` 只做过滤，不再用它驱动 manager 启动；AT 自己的 MAC/国家码配置改在 `at_wifi_start()` 中通过公开运行时 API 应用，此时调用方已等到 `CODE_WIFI_ON_MGMR_DONE`。WiFi4 适配层的 `wifi_event_handler` 改为文件内 `static`，消除与 AT 示例应用同名全局符号的既有链接冲突。

验证（构建 + 对象/ELF 检查，未烧录、未上板）：
- BL616 UART AT+FHOST（`CONFIG_ATMODULE_V2_0=y`）和 BL602 UART AT+WiFi4（`CONFIG_ATMODULE_V2_0=y`）构建通过；两个 ELF 反汇编中不存在对 `wifi_mgmr_init`/`wifi_mgmr_task_start` 的调用点，`libatmodule.a` 也不再引用这些符号。
- BL616 AT+WL80211（v1.0 默认核）回归构建通过。

### WiFi mgmr 初始化前配置 API 审计（当前）

`wifiMgmr` 中有一类配置 API 只能在 Wi-Fi manager 初始化之前调用：它们写入 `fhost_config.c` 的静态默认值，或在 `fhost_cntrl_start()`（`_fhost_init()` 内）被消费。`wifi_mgmr_ext.c` 的 `check_wifi_ready()` 在 `wifiMgmr.ready == 0` 时返回 -1，因此 `if (!check_wifi_ready()) return -1;` 表示“必须在初始化前调用”，`if (wifiMgmr.ready) return -1;` 含义相同。SYSINIT 框架中 `main()` 是 `SI_SUB_APP/MIDDLE` 记录，位于 `WIRELESS` 之后，应用/示例运行在该阶段时 WiFi 已初始化，因此应用侧调用这些 API 一律不合法。

| API | 前置检查 | 初始化期消费点 |
|---|---|---|
| `wifi_mgmr_set_ht40_enable()` | `if (!check_wifi_ready())`，打印 `configuration takes effect only before WifiMgmr init` | 静态 `ht40_enable`（`fhost_config.c`）由 `fhost_cntrl_start()` 的 `fhost_config_prepare(..., true)` 读取 |
| `wifi_mgmr_set_dcm_enable()` | `if (value > 1 \|\| wifiMgmr.ready)` | 静态 `dcm_enable`，同一初始化路径 |
| `wifi_mgmr_mac_set()` | 本次补加 `if (wifiMgmr.ready)` 守卫 | `wlan_sta/ap.mac` 由 `fhost_cntrl_start()` 的 `wifi_mgmr_sta_mac_get()`/`wifi_mgmr_ap_mac_get()` 读取 |
| `wifi_mgmr_sta_set_mac()` | 本次补加同上守卫 | 同上 |
| `wifi_mgmr_ap_set_mac()` | 本次补加同上守卫 | 同上 |

内部等价接口 `fhost_set_ht40_mode_enable()`、`fhost_set_dcm_enable()`（`fhost_config.h`）同样只能在初始化前调用，应用不应直接使用。注意 `wifi_mgmr_set_ldpc_rx_enable()` 的头文件原本误写为“before the initiation of the WiFi task”，实际实现要求 `check_wifi_ready() == 0`（已初始化）且 STA 断开/AP 关闭，是运行时 API；本次已修正注释。

应用调用审计（仓库 examples/bsp/components 及子模块，HEAD 与工作区）：除 SDK 自己在 `WIRELESS/FIRST` 记录内的合法调用（`platform_bouffalo_sdk.c` 的 `wifi_startup_before_firmware_config()`，位于 `_wifi_task_create()`/`_fhost_init()` 之前）外，只有 WFA 工程存在非法调用：`examples/wifi/wfa/main.c` 与 `examples/wifi/wfa_dualcore/wfa_np/main.c` 的旧 `wifi_start_firmware_task()` 中调用 `wifi_mgmr_set_ht40_enable(1)`。SYSINIT 下 `wifiMgmr.ready == 1`，该调用只打印错误并返回 -1，HT40 实际不生效；两处调用已删除。`wifi_mgmr_set_dcm_enable()` 与三个 MAC setter 在示例、组件和 BSP 中均无调用方。

HT40 的合法迁移路径：WFA 工程自己的 Kconfig（`examples/wifi/wfa/Kconfig`、`examples/wifi/wfa_dualcore/wfa_np/Kconfig`）定义 `CONFIG_WIFI6_HT40_ENABLE`（BL616 默认 `y`，可在该工程 defconfig/menuconfig 中配置），FHOST 的 `WIRELESS` 记录在 RF 初始化后、firmware/manager 启动前调用 `wifi_mgmr_set_ht40_enable(1)`；`wifi_mgmr_ext.h` 注明应用不再在启动阶段调用该 API。

验证（构建 + 对象检查，未烧录、未上板）：
- WFA BL616：`autoconfig.h` 含 `CONFIG_WIFI6_HT40_ENABLE 1`，`platform_bouffalo_sdk.c` 目标文件引用 `wifi_mgmr_set_ht40_enable(1)`，ELF 含 `HT40 default: enabled` 日志；应用 `main.c` 不再引用该 API。
- BL618DG FHOST+COEX 构建通过，配置无该符号、平台对象无 HT40 引用（DG 内置 40 MHz 默认不受影响）。
- 三个 MAC setter 补加守卫后 FHOST 库与示例重编译通过；仓库内不存在初始化后仍调用它们的代码。

### 调度器分隔符与续跑任务（当前）

`sysinit_run_pre_schedule()` 增加调度器分隔符：新增 `SI_SUB_PRE_SCHED`（`52`）承载原先在 `sysinit_run_pre_schedule()` 之后执行的 SoC 全局开中断（RC32K/RC32M trim/DCDC 的最终位置见下一段），新增 `SI_SUB_SCHED`（`55`）由 FreeRTOS 集成 `components/sysinit/sysinit_freertos.c` 注册唯一记录。分隔符回调创建 `sysinit` 续跑任务（栈由 `CONFIG_SYSINIT_TASK_STACK_DEPTH` 配置，默认 2048 个 FreeRTOS 栈字；优先级 `configMAX_PRIORITIES - 1`），然后通过 `__real_vTaskStartScheduler()` 启动内核并永不返回；应用对 `vTaskStartScheduler()` 的引用由 `-Wl,--wrap,vTaskStartScheduler` 转到兼容入口 `__wrap_vTaskStartScheduler()`。续跑任务执行分隔符之后的记录（EVENTS/WIRELESS/APP；NET 预留但当前无记录），最后由 `APP/MIDDLE` 记录调用应用 `main()`（C/C++ 构造函数由 libc 组件的 `cxx_runtime` 记录在 `SI_SUB_DRIVERS`/`SI_ORDER_MIDDLE` 通过 `__libc_init_array()` 初始化一次，位于调度器分隔符之前；当前没有 `-Wl,--wrap,main`）。框架记录续跑位置，`sysinit_run_post_schedule()` 只由该任务调用。`CONFIG_SYSINIT=n` 或 `CONFIG_FREERTOS=n` 时不注册分隔符，`sysinit_run_pre_schedule()` 正常返回，启动汇编仍直接调用 `main()`。

SoC 收尾迁移：BL602、BL702、BL702L、DG LP 的全局开中断改由 `SI_SUB_PRE_SCHED/FIRST` 的 `soc_post` 记录执行；该记录仅在 `CONFIG_SYSINIT && CONFIG_FREERTOS` 时注册，无分隔符的构建保留原 `System_Post_Init()` 末尾调用。BL616、BL616CL 的 `HBN_Trim_RC32K()`（BL616 另含 `HBN_Enable_RTC_Counter()`）以及 DG AP `mn`/`mx` 的 RC32K/RC32M trim + DCDC 配置**不在记录中**，而是保留在 `System_Post_Init()` 内、`sysinit_run_pre_schedule()` 之前：迁移后的 pre-scheduler 表已包含 `board_clock`/RTC 等板级记录，trim 必须先于这些记录执行才能保持迁移前的硬件顺序（否则 RC32K/RC32M 会在 RTC/时钟初始化之后才被校准）；BL602/BL702/BL702L 的 trim 同样保持在表前。`mx`（A0）与 `mn`（B0）的差异仅为 `mn` 多两处 DCDC12 寄存器写，顺序一致。

> 本文件中标题含“（当前）”之前的历史验证记录若出现 `soc_post` 记录名，仅代表当时批次的产物；当前 BL616、BL616CL、DG AP 已不再注册该记录（DG LP 仍注册全局开中断记录，BL602/BL702/BL702L 仍注册开中断记录）。记录检查命令与顺序读取方法不变。

验证（12 种配置构建通过，未烧录、未上板、未运行 Jenkins）：
- FreeRTOS + SYSINIT：BL616 freertos、BL616 WL80211、BL616CL WL80211、BL602 WiFi4、BL618DG AP FHOST+COEX、BL618DG NP、BL702、BL702L、BL616 UART AT+WL80211。
- 回退：BL616 helloworld（裸机，无 FreeRTOS）、BL616 `CONFIG_RF` + `CONFIG_SYSINIT=n`、BL616 Boot2 ISP（`CONFIG_BOOT2`，SYSINIT 默认关闭）。
- ELF 检查：FreeRTOS 产物记录顺序为板级记录 → `soc_post`(52) → `sysinit_sched`(55) → `rfparam`/`wifi_start`/`at_wifi_events`；`sysinit_task` 反汇编为 `sysinit_run_post_schedule()` → `main()` → `vTaskDelete()`；裸机产物没有 `soc_post`/`sysinit_sched` 记录；`SYSINIT=n` 产物 0 条记录且没有分隔符/续跑任务符号。AT+WL 产物已无 `wifi_startup_wait_ready()`/`wifi_startup_is_ready()` 符号。

> 注：本节是 `main()` 拆分前的实现记录（续跑任务在表走完后直接调用 `main()`）；当前续跑顺序见下一节。

### C++ 运行时构造函数接入 SYSINIT（当前）

`bflb_cxx_runtime_init()` 原先只在 `examples/cxx_runtime` 的 `main()` 中手动调用，C++ 全局构造函数因此要等应用入口自己触发。现将其迁移到 libc 组件：

- `components/libc/cxx/cxx_runtime.c` 新增 `cxx_runtime` 记录（`SI_SUB_DRIVERS`/`SI_ORDER_MIDDLE`），回调 `cxx_runtime_sysinit()` 直接调用 `__libc_init_array()`。该初始化依赖系统 heap（构造函数的 `new`/`malloc`）：默认 BSP 的 `board_heap` 在 `DRIVERS/SECOND`（`40.01`）注册，`cxx_runtime` 用 `DRIVERS/MIDDLE`（`40.80`）明确晚于 heap/console/board 服务，不依赖名称排序；自定义板级若把 heap 注册放到更晚的 order，必须同步后移本记录。默认 BSP 在 `DRIVERS` 中排在 `MIDDLE` 之后的 board finish/late 是板级收尾，不属于构造函数的依赖。构造函数因此可以 malloc/printf/LOG，但仍位于调度器分隔符之前，必须保持非阻塞的启动上下文语义：不得使用任务、阻塞调用、中断依赖或 `SI_SUB_DRIVERS` 之后才初始化的服务（FS/WiFi 等）。
- 按「旧公开入口」兼容模板处理：真实初始化收口到 `cxx_runtime_sysinit()` 回调中直接调用 `__libc_init_array()`（SYSINIT 只执行一次，不保留独立私有入口和幂等标志）；`bflb_cxx_runtime_init()` 的兼容定义由 `CONFIG_COMPAT_V2` 守卫，只打印统一弃用提示并返回，不重新执行构造函数。该入口没有公开头文件，因此不声明 `deprecated` 属性，弃用提示只在运行时输出。三类专用固件（MFG/LPFW/Boot2）和 Eflash Loader 都不依赖该入口，因此也不声明私有实现，不为 `CONFIG_SYSINIT=n` 增加 fallback 或条件初始化。
- `examples/cxx_runtime` 删除手动 `bflb_cxx_runtime_init()` 与 `board_init()` 调用（板级初始化已由 SYSINIT 完成），改为在 `main()` 校验全局构造函数在 `main()` 之前恰好执行一次、全局 `new`/`delete` 可用。

验证（构建 + ELF 检查，未烧录、未上板、未运行 Jenkins）：

- 构建通过：BL616 `cxx_runtime`（裸机，`CONFIG_SYSINIT=y`/`CONFIG_FREERTOS=n`）、BL616 `cxx_runtime` + `CONFIG_COMPAT_V2=n`、BL616 `cxx_runtime` + `CONFIG_SYSINIT=n`（记录抑制/链接回归）；回归 BL616 `helloworld`（裸机 C）和 BL616 `freertos`（FreeRTOS）。
- ELF/目标文件检查：`cxx_runtime` 产物中 `_sysinit_board_heap`（`40.01`）位于 `_sysinit_cxx_runtime`（`40.80`）之前，`_sysinit_cxx_runtime` 位于 `_sysinit_board_finish`（`40.03`）之后、`_sysinit_board_late`（`40.ff`）之前；`cxx_runtime_sysinit` 直接调用 `__libc_init_array()`（产物中没有 `_bflb_cxx_runtime_init` 符号），`__init_array_start`/`__init_array_end` 之间恰有 1 个条目（`_GLOBAL__sub_I_*`）；`main` 不引用 `bflb_cxx_runtime_init`。`liblibc` 的 `cxx_runtime.c.obj` 在 `CONFIG_COMPAT_V2=y` 时含 `bflb_cxx_runtime_init`（含统一弃用提示字符串），`=n` 时没有该兼容符号和该字符串；旧入口没有公开头文件，因此不提供编译期弃用告警，兼容性仅为运行时提示。`freertos` 产物的顺序为板级记录 → `cxx_runtime`（`40.80`）→ `sysinit_sched`（`55.00`）→ `app_main`（`90.80`），其 `__init_array_start == __init_array_end`（无 C++ 构造函数）。`helloworld` 同样带该记录且初始化表为空。

### WiFi/TCPIP 在 main 之前同步完成，事件隔离（当前）

调度器续跑任务按 `EVENTS`（`58`）→ `WIRELESS`（`70`）→ `APP`（`90`）顺序执行记录（`NET` 阶段预留、当前无记录）：`main()` 仍是 `app_main` 记录，位于 `SI_SUB_APP`/`SI_ORDER_MIDDLE`，排在 WIRELESS 之后，因此进入应用入口时 WiFi 后端和 TCP/IP 都已就绪；末尾的 `APP/LAST` 兼容事件记录在下发事件前把续跑任务临时降到优先级 `1`，让 `main()` 创建的应用任务先完成 AT 等组件的事件注册，再收到 `INIT_DONE`/`MGMR_DONE`。

WiFi 后端把原来的单条 `WIRELESS/FIRST` 记录拆成两段，并把事件分成两类：

- `EVENTS/FIRST` 在 WIRELESS 之前初始化 async_event（WiFi4/FHOST 平台同时注册 `EV_WIFI` 系统 filter）。真实固件/manager 就绪事件改为隔离码 `CODE_WIFI_ON_INIT_DONE_SYS`/`CODE_WIFI_ON_MGMR_DONE_SYS`（`0x100`/`0x101`，`uint16_t code` 范围内），只被平台 filter 和 AT 组件等系统消费者使用。
- `WIRELESS/FIRST` 在续跑任务里同步执行后端初始化，不再创建私有启动任务；固件先于 host 初始化的顺序由续跑任务临时降优先级窗口保证（最终实现，见本文件末尾 WL80211 段），不是 idle 优先级提升。WiFi4/FHOST 等待 firmware `INIT_DONE_SYS`，启动 manager 后等待 `MGMR_DONE_SYS`，保证进入 `main()` 前 manager 已就绪；WL80211 的 host 初始化本身同步完成并发布 `_SYS` 就绪事件。
- 每个后端在 `APP/LAST` 注册 `wifi_app_events` 记录，在 `main()` 返回后显式发布普通 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE` 各一次（发布时临时降低续跑任务优先级，让应用任务先运行）。普通事件与 `_SYS` 事件隔离：应用仍可在 `main()` 中注册 filter 接收兼容事件（异步分发发生在注册之后），AT 组件已全部改用 `_SYS` 事件。

新增 `SI_SUB_POST_SCHED`（`56`）作为调度器之后的第一个通用阶段，当前预留给需要在续跑任务里先于组件阶段执行的公共记录（暂无注册者）。平台文件使用续跑任务临时降优先级窗口，要求 `INCLUDE_vTaskPrioritySet=1`（WiFi4/FHOST/WL80211 平台文件均有 `#error` 检查），详见本文件末尾 WL80211 段。`rfparam` 冷启动和 AT 的 `WIRELESS/SECOND` 记录与 `WIRELESS` 记录同在 `main()` 之前执行。TCP/IP 初始化保留在各后端记录内（调用 `_tcpip_init()`），没有新增 `NET` 记录。

WiFi 层与 AT 解耦：`wl80211_platform.c` 不再有 `CONFIG_ATMODULE` 判断，始终调用 `_wl80211_mgmr_init()` 注册底层事件桥，因此 WiFi 层不依赖任何上层 flag；AT 应用层（v1.0/v2.0 的 `at_wifi_wl80211.c`）只注册 `EV_WIFI` 观察者把事件转发给 AT core，不再注册 `EV_WL80211`、不再转换/重复发布 `EV_WIFI` 事件；netif/DHCP 行为统一由 WiFi 层事件桥处理（AT 连接 API 已把 `use_dhcp` 传入 WiFi 层）。

验证（构建 + ELF 检查，未烧录、未上板、未运行 Jenkins）：
- 构建通过：BL616 WL80211、BL616 FHOST、BL602 WiFi4、BL618DG AP FHOST+COEX、BL616CL WL80211、BL616 `macsw_bare`、BL616 UART AT+WL80211、BL616 UART AT+FHOST。
- ELF 记录顺序（名称序即运行序）：`… → soc_post`(52) → `sysinit_sched`(55) → `wifi_events`(58) → `rfparam`(70)/`wifi_start`(70) → `app_main`(90.80) → `wifi_app_events`(90.ff)；FHOST/WiFi4 没有 `rfparam`，RF 由后端记录完成；AT+WL 在 `wifi_start` 之后还有 `at_wifi_events`(70.01)。
- 记录内容：`wifi_events`（`wifi_sysinit_events`/`wifi_startup_events`）、`wifi_start`（同步初始化）、`app_main`（进入 main）、`wifi_app_events`（`APP/LAST` 在 main 返回后发布兼容事件）。
- 待上板/回归验证：examples 已删除 `tcpip_init()`、旧固定初始化入口和 `vTaskStartScheduler()`/`while(1)` 遗留；DG `CONFIG_COEX` 的 RF 就绪依赖应用侧共存配置命令，`main()` 前同步等待的运行时顺序需要在 examples 迁移时确认。

### 首个应用迁移：BL616CL `macsw_bare`（当前）

`examples/wifi/macsw_bare` 按新的 `EVENTS → WIRELESS → APP` 契约（`NET` 预留）清理：删除原 `vTaskStartScheduler()`/`while(1)` 遗留调用、旧 `wifi_start_firmware_task`（`wifi_task_create()`、`tcpip_init()`、`wl80211_init()`、`wifi_mgmr_init()` 和 Wi-Fi 堆大小打印）、`board_init()`/`rfparam_init()` 兼容调用以及应用自有的 async_event 初始化与唤醒器。`main()` 现在只初始化 shell 后返回；RF、lwIP、固件和 manager 都由 SDK 的 `SYSINIT` 记录在 `main()` 之前同步启动。原 `wifi_ready_task` 及其 `wifi_startup_wait_ready()` 等待已随接口删除。`CONFIG_GCOV_DUMP` 分支的堆策略、GCOV 注册和 FatFS 挂载保持不变（该配置当前未在 Kconfig 中定义，未参与验证）。

验证（构建 + ELF 检查，未烧录、未上板）：
- BL616CL（`CHIP=bl616cl BOARD=bl616cldk`，新建 `build_verify_bl616cl`）与 BL616（`build_sysinit`）构建通过。
- 两个 ELF 的记录顺序为板级记录 → `soc_post`(52) → `sysinit_sched`(55) → `wifi_events`(58) → `rfparam`(70) → `wifi_start`(70) → `app_main`(90.80) → `wifi_app_events`(90.ff)。
- `main()` 反汇编只调用 `bflb_device_get_by_name()`、`shell_init_with_task()` 后返回；旧 `wifi_start_firmware_task` 和 `wifi_ready_task` 均已不存在，ELF 中没有 `wifi_startup_is_ready`/`wifi_startup_wait_ready` 符号。

### 删除 wifi_startup ready 等待接口（当前）

`wifi_startup_is_ready()`/`wifi_startup_wait_ready()` 及头文件 `components/wireless/include/wifi_startup.h` 已删除。删除依据：库代码没有调用者，剩余调用点只在示例层；`EVENTS` 记录在 `APP` 之前初始化异步事件循环并（WiFi4/FHOST）维护固件就绪标志，应用在 `main()` 中订阅事件即可拿到真实的 `INIT_DONE`/`MGMR_DONE`，不需要轮询标志；阻塞等待接口依赖在业务任务里轮询，放在 `main()`、timer daemon 或暂停调度的事件回调中容易误用。

清理范围：
- WL80211 平台删除 `wifi_manager_ready`、`wifi_startup_is_ready()`、`wifi_startup_wait_ready()` 和 `EV_WIFI` 中的 `MGMR_DONE` 状态发布；WiFi4/FHOST 保留内部静态 `wifi_firmware_ready`/`wifi_manager_ready` 及 `INIT_DONE_SYS`/`MGMR_DONE_SYS` 等待（仅供 `main()` 前同步初始化使用，不是应用可见 API）；WL80211 不再注册系统 filter。
- `examples/wifi/macsw_bare` 删除 `wifi_ready_task` 及其创建调用，`main()` 只初始化 shell 后返回。
- AT 的 `usb_wifi`/`spi_wifi`/`uart_wifi` 示例 `app_wifi_init()` 删除等待调用和 `wifi_startup.h` 包含。

验证（构建 + ELF 检查，未烧录、未上板、未运行 Jenkins）：
- 构建通过：BL616 WL80211、BL618DG AP FHOST+COEX、BL602 WiFi4、BL616 `macsw_bare`、AT `uart_wifi`（WL80211/FHOST）和 AT `spi_wifi`（FHOST）。
- ELF 检查：以上产物均无 `wifi_startup_is_ready`/`wifi_startup_wait_ready` 符号；WiFi4/FHOST 只保留内部 `wifi_firmware_ready`，`macsw_bare` 与 AT+WL 产物中也没有遗留的 ready task。

### 旧兼容入口的编译期弃用告警（当前）

所有由 SYSINIT 接管、同时保留 deprecated 兼容入口的公有接口，在公开头文件声明上统一增加 `__attribute__((deprecated("handled by SYSINIT; will be removed in Bouffalo SDK v3")))`，旧调用在编译期产生 `-Wdeprecated-declarations` 警告；运行时统一打印 `[W] deprecated: <func>() is handled by SYSINIT, will be removed in Bouffalo SDK v3`。EasyFlash KV API 的 deprecated 属性使用同风格消息 `use the lfs_kv API (lfs_kv.h); will be removed in Bouffalo SDK v3`，其 `easyflash_init()` 包装内部对 `lfs_kv_init()` 的弃用告警用 `#pragma GCC diagnostic` 局部屏蔽，避免头文件被包含时产生告警，调用点仍由 `EF_DEPRECATED` 告警。

覆盖的入口：
- `board_init()`（默认 BSP 各 `board.h`）
- `bflb_mtd_init()`（`bflb_mtd.h`；分区表由 boot2 的 SYSINIT 记录加载，公开入口只打印弃用提示）
- `bflb_boot2_init()`（`bflb_boot2.h`；真实初始化在 SYSINIT 回调 `boot2_sysinit()` 中调用 `_bflb_boot2_init()`）
- `bflb_cxx_runtime_init()`（无公开头文件，因此没有编译期 `deprecated` 属性，只在运行时打印统一提示；真实初始化由 `cxx_runtime` SYSINIT 记录回调直接调用 `__libc_init_array()`，公开入口打印提示后返回，不重新执行 C++ 构造函数）
- `rfparam_init()`（`rfparam_adapter.h`；`CONFIG_SYSINIT=n` 的真实初始化路径不受影响）
- `wifi_task_create()`（`macsw_plat.h`，两个平台定义同步标注）
- `fhost_init()`（WiFi6 `fhost_api.h`、WiFi4 manager 内部定义）
- `wifi_mgmr_init()`（WiFi4/WiFi6 公开头、WL80211 `wifi_mgmr.h`）
- `wifi_mgmr_start_background()`（WiFi4 `wifi_mgmr_ext.h`）
- `wifi_mgmr_task_start()`（WiFi6 头、WiFi4 manager 内部定义）
- `wl80211_init()`（`wl80211.h`）
- `tcpip_init()`（`lwip/tcpip.h`；真实初始化改名为私有 `_tcpip_init()`，兼容入口打印提示并在未初始化时补做初始化、已初始化时保留旧回调语义）
- `lfs_kv_init()`（`lfs_kv.h`；真实初始化改为全局 `_lfs_kv_init()`，由 SYSINIT 记录调用；公开入口打印统一提示后直接返回 OK；关闭 SYSINIT 的构建可显式调用 `_lfs_kv_init()`）
- `pm_sys_init()`（`pm_manager.h`；真实初始化改为 `_pm_sys_init()`，由 `SI_SUB_PRE_SCHED/THIRD` 记录在 LPAPP 构建中调用）
- `bl_lp_init()`（`bl_lp.h`/`bl702_lp.h`；真实初始化改为 `_bl_lp_init()`，由 `SI_SUB_PRE_SCHED/FOURTH` 记录在 LPAPP 构建中调用）
- `pm_rc32k_auto_cal_init()`（BL616 `bl616_pm.h`；真实初始化改为 `_pm_rc32k_auto_cal_init()`，由 `SI_SUB_PRE_SCHED/SECOND` 记录调用）
- `vTaskStartScheduler()`（FreeRTOS；不增加编译期 deprecated 标注。SYSINIT 构建中调度器已由分隔符启动，旧 `main()` 末尾调用由链接期 `-Wl,--wrap,vTaskStartScheduler` 兼容入口拦截：打印统一弃用提示，并通过 `setjmp`/`longjmp` 回到 `APP` 记录、跳过 `main()` 中后续代码（通常是 `while(1){}`），随后继续执行剩余 SYSINIT；非 SYSINIT 构建首次调用行为不变）
- EasyFlash KV API（`components/fs/littlefs/lfs_kv/easyflash.h` 既有 deprecated 属性）

`vTaskStartScheduler()` 兼容实现：SYSINIT + FreeRTOS 镜像通过 `-Wl,--wrap,vTaskStartScheduler` 拦截应用调用，链接器把 `main()` 里的调用重定向到 `components/sysinit/sysinit_freertos.c` 的 `__wrap_vTaskStartScheduler()`；分隔符的首次启动在续跑任务运行前通过 `__real_vTaskStartScheduler()` 转发真实内核入口，续跑任务启动后置位 `sysinit_scheduler_started`；此后的旧调用打印统一弃用提示，若 `sysinit_app_main()` 在调用 `main()` 前保存的 `setjmp()` 恢复点已 armed，则 `longjmp()` 回去，跳过 `main()` 中后续代码（含死循环），`APP` 记录返回后继续执行其后的 SYSINIT 记录。内核 `tasks.c` 和 `task.h` 均不需要修改，因此该兼容路径不产生编译期弃用告警。

SDK 私有真实实现统一采用 `_<原公有函数名>` 命名（如 `_tcpip_init`、`_rfparam_init`、`_wifi_mgmr_init`、`_wifi_task_create`、`_fhost_init`、`_wifi_mgmr_start_background`、`_wifi_mgmr_task_start`、`_wl80211_init`、`_wl80211_mgmr_init`、`_bflb_boot2_init`、`_lfs_kv_init`、`_pm_rc32k_auto_cal_init`、`_pm_sys_init`、`_bl_lp_init`），替换原先的 `*_internal` 后缀；`rfparam_adapter_internal.h` 头文件名保持不变。C++ 构造函数数组的初始化只在 `cxx_runtime_sysinit()` 回调中直接执行，没有专用固件需要显式调用，因此不保留私有 `_bflb_cxx_runtime_init()` 入口。分区表初始化归还 boot2 后，先前的 `_bflb_mtd_init` 已删除，记录名由 `mtd` 改为 `boot2`，subsystem/order 不变。

WL80211 的 `EV_WIFI` 只需要一个唯一、稳定的地址作为事件目录 tag；该宏改为取公开的 `wifi_mgmr_sta_connect` 地址，不再依赖 `wifi_mgmr_init`。这样给 `wifi_mgmr_init` 加 `deprecated` 属性不会让每个 `async_post_event(EV_WIFI, ...)` 触发告警，后续删除 `wifi_mgmr_init` 也不影响事件目录。

验证（构建 + 编译告警检查，未烧录、未上板、未运行 Jenkins）：
- 构建通过：BL616 `helloworld`、BL616 WL80211、BL602 WiFi4、BL618DG AP FHOST+COEX、BL616 `macsw_bare`、BL616 UART AT+WL80211、BL616 `examples/wifi/ap_sta_bridge`。
- `helloworld`/freertos `main.c` 对 `board_init()` 的旧调用产生预期的 `-Wdeprecated-declarations` 警告，且警告文本包含 `will be removed in Bouffalo SDK v3`；`ap_sta_bridge` 对 `wifi_task_create()`、`fhost_init()`、`wifi_mgmr_task_start()`、`board_init()`、`rfparam_init()` 共产生 5 条预期告警；用各后端配置的编译命令做单文件检查，确认 `wifi_mgmr_init()`（WiFi4/WiFi6/WL80211）、`wifi_mgmr_task_start()`/`fhost_init()`（WiFi4/WiFi6）、`wl80211_init()`、`bflb_mtd_init()`、`bflb_boot2_init()` 均产生预期告警。
- 构建未开启 `-Werror`，告警不中断；WL80211 产物中没有因 `EV_WIFI` tag（`wifi_mgmr_sta_connect` 地址）产生的告警。
- `vTaskStartScheduler()` 兼容验证：不产生编译期弃用告警；ELF 中 `main` 对 `vTaskStartScheduler` 的调用被重定向到 `__wrap_vTaskStartScheduler`（wrapper 在 `sysinit_scheduler_started == 0` 时尾调真实 `vTaskStartScheduler`，否则打印提示并按 `sysinit_app_jmp_armed` 执行 `longjmp`），`sysinit_app_main` 在调用 `main()` 前调用 `setjmp`，产物含 `setjmp`/`longjmp` 符号；`CONFIG_SYSINIT=n` 产物不启用 wrap，`main` 直接调用真实 `vTaskStartScheduler`；内核 `tasks.c` 未修改。

低功耗与 RC32K 自动校准初始化改由 SYSINIT 记录完成：`SI_SUB_PRE_SCHED/SECOND` 调用 `_pm_rc32k_auto_cal_init()`（BL616），`SI_SUB_PRE_SCHED/THIRD` 在 LPAPP 构建中调用 `_pm_sys_init()`，`SI_SUB_PRE_SCHED/FOURTH` 在 LPAPP 构建中调用 `_bl_lp_init()`。这两个低功耗初始化在迁移前只由 examples 与 BL616 低功耗唤醒路径调用，启动路径原本不存在该调用；唤醒路径改用私有 `_pm_rc32k_auto_cal_init()`。公开的 `pm_rc32k_auto_cal_init()`、`pm_sys_init()`、`bl_lp_init()` 变为带 `deprecated` 属性的兼容入口：`pm_rc32k_auto_cal_init()` 在 `CONFIG_SYSINIT=y` 时只打印、`=n` 时执行真实初始化；`pm_sys_init()`/`bl_lp_init()` 只有在 `CONFIG_SYSINIT=y && CONFIG_LPAPP` 时由 SYSINIT 接管并只打印，其余构建（含 `CONFIG_SYSINIT=n` 与非 LPAPP 构建）公开入口执行真实初始化以保持旧行为。

### 分区表初始化归还 boot2（当前）

`bflb_boot2_init()` 原先被 `bflb_mtd_init()` 对应的 MTD SYSINIT 回调和 LittleFS 端口的非 MTD 分支直接调用，属于第二处公开初始化入口。本次将分区表固定初始化归还 `components/utils/bflb_mtd/bflb_boot2.c`：

- 真实实现改名为 `_bflb_boot2_init()`，由紧跟其后的新 SYSINIT 记录 `boot2` 调用：其他芯片/核为 `SI_SUB_SERVICES/SI_ORDER_FIRST`（早于 `lfs_kv` 的 `SERVICES/SECOND`），BL618DG AP 保持 `SI_SUB_DRIVERS/SI_ORDER_FOURTH`（早于 `DRIVERS/FIFTH` 释放 NP/LP）。记录只在编译 `CONFIG_BFLB_MTD` 时存在，时序与先前的 `mtd` 记录一致。
- 公开 `bflb_boot2_init()` 成为带 `deprecated` 属性的空兼容入口：`CONFIG_COMPAT_V2` 下声明并定义，调用时打印统一弃用提示并返回 0，不重新读取分区表。
- `bflb_mtd_init()` 的兼容行为和声明不变；它原先的 `_bflb_mtd_init` 回调和 `mtd` 记录已删除，MTD 使用的分区表由 `boot2` 记录唯一初始化。
- 依赖确认：MFG（`examples/mfg_test`）、LPFW（`examples/pmu/lp_fw/bl616`、`examples/pmu/lp_fw/bl616cl`、`examples/pmu/lp_fw/bl618dg`）和 Boot2（`examples/boot2_isp`）都不启用 `CONFIG_BFLB_MTD`/`CONFIG_LITTLEFS`/`CONFIG_NEWLIB_LITTLEFS`（`BFLB_MTD` 只由 LittleFS KV、WiFi P2P 持久化组选择，`NEWLIB_LITTLEFS` 只在 mquickjs defconfig 显式开启；Boot2 ISP 使用自带的 `bflb_port_boot2`/`partition` 代码），因此不编译 `bflb_boot2.c` 或 LittleFS 端口，也不调用 `bflb_boot2_init()`。按规范不为该函数设计 `CONFIG_SYSINIT=n` 下的调用路径：没有 fallback、条件初始化或额外兼容分支。
- LittleFS 端口的非 MTD 路径删除对公开入口的直接调用，分区表启动完全由 `boot2` SYSINIT 记录拥有；端口不为 `CONFIG_SYSINIT=n` 补做初始化。
- `_bflb_boot2_init()` 无公开头文件声明，只在 `bflb_boot2.c` 内被 `boot2_sysinit()` 引用（定义保持无条件，`CONFIG_SYSINIT=n` 构建仍可编译/链接）；公开入口声明与定义由 `CONFIG_COMPAT_V2` 守卫，头文件使用 `defined(CONFIG_COMPAT_V2) && CONFIG_COMPAT_V2` 以兼容可能不包含 `autoconfig.h` 的包含者。

验证（构建 + ELF/符号检查，未烧录、未上板、未运行 Jenkins）：

- 合规修改后的构建重验（8 种配置全部通过，改动文件 0 新增告警）：BL616 `easyflash`、BL616 `easyflash` + `CONFIG_COMPAT_V2=n`、BL616 `easyflash` + `CONFIG_SYSINIT=n`（仅用于验证记录抑制与链接不回归，不是受支持配置）、BL618DG AP `easyflash`、BL602 `easyflash`、BL616 `mquickjs`（`CONFIG_NEWLIB_LITTLEFS=y`，会编译 `port_file_littlefs.c`）、BL616 `helloworld` 和 BL616 `boot2_isp`（专用固件）；BL616 `littlefs` 在同源码的前一轮验证中通过（其受管 defconfig 与 Kconfig 的既有不匹配问题用构建目录内 shim 绕过，未改动受管文件）。littlefs 应用仍产生预期的 `board_init()`/`bflb_mtd_init()` 弃用告警。
- 特殊 app 依赖确认（新规范要求）：用 `make config` 为 `examples/boot2_isp`（BL616）、`examples/mfg_test`（BL616）和 `examples/pmu/lp_fw/bl616` 生成配置并复核，三者均为 `#undef CONFIG_BFLB_MTD`、`#undef CONFIG_LITTLEFS`、`#undef CONFIG_NEWLIB_LITTLEFS`、`#undef CONFIG_PARTITION`（Boot2 ISP 另有 `#undef CONFIG_SYSINIT`），且构建图不包含 `bflb_boot2.c`/`bflb_mtd.c`/`port_file_littlefs.c`；同类 SYSINIT=n 的 Eflash Loader、WLAN FW 配置同样不启用 MTD/LittleFS。`BFLB_MTD` 只由 LittleFS KV、WiFi P2P 持久化组选择，`NEWLIB_LITTLEFS` 只在 mquickjs defconfig 显式开启。因此这些专用固件都不依赖 `bflb_boot2_init()`，本次迁移不设计 `CONFIG_SYSINIT=n` 下的调用路径（无 fallback、条件初始化或额外兼容分支）。
- 记录：所有启用 MTD 的产物恰好一条 `_sysinit_boot2`，没有 `_sysinit_mtd` 记录；`nm -n` 顺序为 BL616/BL602 `_sysinit_boot2` 在 `_sysinit_lfs_kv`（`50.01`）之前，DG AP `_sysinit_boot2`（`40.03`）在释放 NP/LP 的 `_sysinit_board_secondary`（`40.04`）之前；`boot2_sysinit` 反汇编为调用 `_bflb_boot2_init()`，失败 `abort()`。BL602 链接脚本的独立 `.sysinit.array` 为 11×12 字节连续记录。
- 兼容入口：`CONFIG_COMPAT_V2=y` 的 `bflb_boot2.c.obj` 同时含 `bflb_boot2_init`/`_bflb_boot2_init`，兼容函数只打印统一弃用提示并 `return 0`，不引用真实初始化；`CONFIG_COMPAT_V2=n` 时目标文件没有该符号和 `handled by SYSINIT` 字符串。对调用 `bflb_boot2_init()` 的单文件编译检查产生含 `handled by SYSINIT` 的 `-Wdeprecated-declarations` 告警，关闭兼容后声明消失。由于 SDK 内已无该公开入口的调用者，最终 ELF 在 `--gc-sections` 下会丢弃未被引用的兼容函数，符号/字符串检查在目标文件上完成。
- `CONFIG_SYSINIT=n`：`bflb_boot2.c.obj` 没有 `.sysinit.*` 输入段，ELF 初始化表为空（起止地址相同）。因这些专用固件均不依赖该函数，本次迁移不提供关闭 SYSINIT 时的初始化路径（无 fallback/条件分支）；该配置仅用于构建验证记录抑制与链接不回归。
- 唯一发起位置：`_bflb_boot2_init()` 在整个仓库中只出现在 `bflb_boot2.c`（定义与 `boot2_sysinit()` 调用），公开头文件不声明内部入口；源码中除 `boot2_sysinit()` 外没有 `bflb_boot2_init()` 调用，`objdump` 在所有产物中未发现对公开入口的调用。`port_file_littlefs.c` 已删除非 MTD 分支的初始化调用且不再引用 `_bflb_boot2_init()`；用 `-DCONFIG_LFS_USE_MTD=0` 单文件编译确认 RC=0 且目标文件没有 `_bflb_boot2_init`/`bflb_boot2_init` 引用。

### 全局兼容开关 CONFIG_COMPAT_V2（当前）

所有计划在 Bouffalo SDK v3 删除的兼容代码统一用 `#if IS_ENABLED(CONFIG_COMPAT_V2)` 包住；公开头文件可改用等价的 `#if defined(CONFIG_COMPAT_V2) && CONFIG_COMPAT_V2`，以兼容可能不包含 `autoconfig.h` 的外部子构建（如 `bflb_boot2.h`、`rfparam_adapter.h`、`tcpip.h`）。

- Kconfig 根选项 `COMPAT_V2`（"Build Options"，`default y`）；`tools/kconfig/config_seed.py` 把它写入 `generated/autoconfig.h`，启用时 `#define CONFIG_COMPAT_V2 1`，关闭时为 `#undef CONFIG_COMPAT_V2`。`IS_ENABLED()` 宏本来就由 `config_seed.py` 的 `write_header()` 生成到 `autoconfig.h`，因此不需要额外头文件或 CMake 改动。
- 受保护的代码：
  - 旧公有兼容入口的声明、定义和弃用打印：`board_init()`、`bflb_mtd_init()`、`bflb_boot2_init()`、`rfparam_init()`、`fhost_init()`、`wifi_task_create()`、`wifi_mgmr_init()`、`wifi_mgmr_start_background()`、`wifi_mgmr_task_start()`、`wl80211_init()`、`tcpip_init()`、`lfs_kv_init()`、`pm_rc32k_auto_cal_init()`、`pm_sys_init()`、`bl_lp_init()`、`bflb_cxx_runtime_init()`；
  - EasyFlash KV 兼容层（`easyflash.h` 全部内容）；
  - 面向应用的兼容事件 `CODE_WIFI_ON_INIT_DONE`/`CODE_WIFI_ON_MGMR_DONE` 及三个后端的 `wifi_app_events` 记录（`_SYS` 内部事件保留）；
  - `vTaskStartScheduler()` 的 `-Wl,--wrap` 兼容入口、`setjmp`/`longjmp` 跳过逻辑（`sysinit_freertos.c`），`components/sysinit/CMakeLists.txt` 的 wrap 链接选项也只在 `CONFIG_COMPAT_V2=y` 时添加。
- 独立子构建（`components/wireless/wl80211/src`、`components/wireless/wifi6/fhost`，由 `library.mk` 调起、不包含 SDK 的 `autoconfig.h`）：`library.mk` 把 `CONFIG_COMPAT_V2` 的 y/n 值原样传给它们的 CMake；嵌套 CMake 仅在该值为 y 时追加 `-DCONFIG_COMPAT_V2=1`，为 n 时不定义该宏。wl80211 公共头文件使用 `#if defined(CONFIG_COMPAT_V2) && CONFIG_COMPAT_V2` 形式（不需要 `IS_ENABLED` 兜底宏）；wifi6/fhost 直接使用 `macsw.h` 中已有的 `IS_ENABLED` 定义（fhost 始终依赖 macsw，三个 fhost 头文件在守卫前均已包含 `macsw.h`）。
- `components/wireless/macsw` 工程（`inc/macsw_plat.h` 中 `wifi_task_create` 声明）只增加 `deprecated` 属性、按约束不加 `CONFIG_COMPAT_V2` 条件：关闭兼容宏后声明仍在、定义被移除，未调用时不影响构建，v3 清理时随 macsw 工程一起删除。
- v3 操作：在 defconfig/Kconfig 中把 `CONFIG_COMPAT_V2` 设为 `n`（或删除 `default y`），各 `#if IS_ENABLED(CONFIG_COMPAT_V2)` 代码块自动失效，随后可直接删除这些块。
- `CONFIG_STRICT=y`（`-Werror`）时，弃用告警仍按告警输出、不升级为错误：`cmake/toolchain.cmake` 的 legacy 诊断豁免列表加入 `-Wno-error=deprecated-declarations`，与其余 GCC 14 兼容性豁免同一机制。

验证：`CONFIG_COMPAT_V2=y`/`n` 两种配置均通过构建：macsw_bare BL616CL（含 `n`）、BL616 WL80211、BL602 WiFi4、BL618DG AP COEX、BL616 AT+WL80211；`autoconfig.h` 分别生成 `#define CONFIG_COMPAT_V2 1` 与 `#undef CONFIG_COMPAT_V2`；关闭兼容宏后 ELF 中不再有 `__wrap_vTaskStartScheduler` 等兼容符号。

> 2026-11-11 审计补充：`CONFIG_COMPAT_V2=n` 对已清理工程（macsw_bare 等）构建通过且不再有 `__wrap_vTaskStartScheduler`；但 FHOST/WL80211 的 `wifi_app_events` 记录、三个后端的兼容事件码尚未加 guard，且 `rfparam_adapter.h` 的 `#ifndef CONFIG_COMPAT_V2` 兜底会在 SDK 内重新打开该宏（实测 =n 的 rfparam 目标文件仍含 `rfparam_init`），因此本段验收项当前并未完全满足，需按 `SYSINIT_MIGRATION_AUDIT_2026-11-11.md` V1–V4 修复后再复验。

后续清理（运行时阻塞项）：
- FreeRTOS examples 已删除 `main()` 末尾的 `vTaskStartScheduler()` 及其后的 `while(1)`（约 115 处，含 AT 内置示例），`main()` 只创建业务任务后以显式 `return 0;` 返回。链接期 `--wrap` 兼容入口仍保留给非 example 的遗留应用。
- 分隔符之后的组件记录当前直接运行在续跑任务里（WiFi 后端通过临时降优先级窗口保证固件先完成初始化），不存在各后端私有启动任务；就绪同步仍使用内部 `_SYS` 事件。
- 应用事件订阅仍在 `main()` 中（续跑任务内、`APP/LAST` 发布兼容事件之前）注册，尚未迁移为 SYSINIT 记录。
WL80211 的 `WIRELESS` 记录需要在续跑任务（优先级 `configMAX_PRIORITIES - 1`，高于 WiFi 固件任务的 `27`）之外保证固件先初始化：记录在 `_wifi_task_create()` 前用 `vTaskPrioritySet(NULL, WL80211_WIFI_STARTUP_PRIORITY)`（默认 `10`）临时降低续跑任务优先级，固件任务创建后立即抢占并完成 `macswl_init()`/`ke_init()`；续跑任务继续执行 `_tcpip_init()`、`_wl80211_init()`、`_wl80211_mgmr_init()`，然后恢复优先级为 `configMAX_PRIORITIES - 1`，再发布 `_SYS` 就绪事件并返回，`NET`/`APP` 记录继续执行。这样既不需要额外的 `wifi init` 任务（不增加任务栈/heap），也不需要修改 macsw 固件或 `macsw_plat.c`；代价是要求在 FreeRTOSConfig.h 中打开 `INCLUDE_vTaskPrioritySet`（`wl80211_platform.c` 用 `#error` 做了编译期检查，SDK 内 WL80211 示例均已满足）。等待仍是隐式的：依赖固件完成初始化后在 `macsw_event_loop()` 阻塞，续跑任务才能继续，这与旧实现中 WiFi 初始化任务优先级 `10` 的行为一致。`APP` 记录继续在 `main()` 前进入应用入口（`NET` 预留、当前无记录）。
