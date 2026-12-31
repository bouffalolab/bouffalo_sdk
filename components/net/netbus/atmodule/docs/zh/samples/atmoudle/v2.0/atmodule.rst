AT命令介绍
==========

简介
--------
本文主要介绍AT命令集及其使用方法。该命令集包括：基础AT命令、Wi-Fi功能AT命令、TCP/IP工具包AT命令和蓝牙低功耗（BLE）相关AT命令。

.. list-table:: 指令类型
   :header-rows: 1
   :widths: 20 20 60

   * - 类型
     - 格式
     - 描述
   * - 查询指令
     - AT+<x>?
     - 该指令用于返回当前参数的值
   * - 设置指令
     - AT+<x>=<···>
     - 该指令用于设置用户自定义参数
   * - 执行指令
     - AT+<x>
     - 该指令用于执行模块内部参数不可变的功能

- 并非每个AT命令都具备上述三种类型。
- 当前AT命令仅支持字符串和整数作为输入参数。
- 尖括号 < > 表示不可省略的参数。
- 方括号 [ ] 表示可选参数，可省略。省略时将使用参数的默认值。
- 若要省略的参数后有其他参数，必须用逗号 , 占位。例如：AT+CWJAP=\"ssid\",\"password\",,1。
- 字符串值需用双引号括起，例如：AT+CWSAP=\"AP-NAME\",\"12345678\"。
- 每个AT命令长度不得超过256字节。
- AT命令以换行符（CR-LF）结尾，因此串口工具应设置为“换行模式”。

.. note::
    AT命令的参数存储通过EasyFlash库实现。

AT消息
--------
从AT命令端口返回的AT消息有两种类型：AT响应消息和AT消息报告。

响应消息
~~~~~~~~
每条AT命令输入后都会返回响应消息，告知发送方AT命令的执行结果。响应的最后一条消息始终为“OK”或“ERROR”。

  .. list-table:: 响应消息
      :header-rows: 1
      :widths: 30 70

      * - AT响应消息
        - 描述
      * - OK
        - AT命令处理完成并返回成功
      * - ERROR
        - AT命令错误或执行过程中发生错误
      * - SEND OK
        - 数据已发送至协议栈
      * - SEND FAIL
        - 向协议栈发送数据时发生错误
      * - +<Command Name>:``...``
        - 向发送方返回AT命令处理结果的详细描述

消息报告
~~~~~~~~
AT会报告系统中的重要状态变化或消息。

.. list-table:: 消息报告
     :header-rows: 1
     :widths: 30 70

     * - AT消息报告
       - 描述
     * - ready
       - AT固件已就绪
     * - busy p...
       - 繁忙处理中。系统正在处理前一条命令，无法接受新输入
     * - ERR CODE:``<0x%08x>``
       - 不同命令的错误代码
     * - +CW:CONNECTING
       - Wi-Fi站点接口正在连接AP
     * - +CW:CONNECTED
       - Wi-Fi站点接口已连接至AP
     * - +CW:ERROR
       - Wi-Fi站点接口连接AP失败
     * - +CW:GOTIP
       - Wi-Fi站点接口已获取IPv4地址。如果启用AT+SYSLOG（设置为1），此消息后将打印额外的网络信息，包括IP地址、网关、子网掩码和DNS服务器
     * - +CW:DISCONNECTED
       - Wi-Fi站点接口已与AP断开连接
     * - +CW:STA_CONNECTED <sta_mac>
       - 有站点连接至AT的Wi-Fi软AP接口
     * - +CW:STA_DISCONNECTED <sta_mac>
       - 有站点从AT的Wi-Fi软AP接口断开连接
     * - +CW:SCAN_DONE
       - Wi-Fi扫描完成事件
     * - CONNECT / <link_id>,CONNECT
       - 网络连接已建立。单连接模式输出 ``CONNECT``，多连接模式输出 ``<link_id>,CONNECT``
     * - CLOSED / <link_id>,CLOSED
       - 网络连接已关闭。单连接模式输出 ``CLOSED``，多连接模式输出 ``<link_id>,CLOSED``
     * - +LINK_CONN
       - TCP/UDP/SSL的详细连接信息
     * - >
       - AT正在等待接收更多数据
     * - Recv ``<xxx>`` bytes
       - AT已从AT命令端口接收``<xxx>``字节数据
     * - +IPD
       - 在非透传模式下，AT已从网络接收数据。具体数据格式见下表
     * - +MQTTCONNECTED:<LinkID>,<scheme>,<"host">,<"port">,<"path">,<reconnect>
       - MQTT已连接至代理服务器
     * - +MQTTDISCONNECTED:<LinkID>
       - MQTT已与代理服务器断开连接
     * - +MQTTSUBRECV:<LinkID>,<"topic">,<data_length>,<data>
       - AT已收到订阅主题的MQTT消息
     * - +WS_CONNECTED:<link_id>
       - WebSocket连接已建立
     * - +WS_DISCONNECTED:<link_id>
       - WebSocket连接已断开
     * - +WS_DATA:<link_id>,...
       - AT已收到WebSocket数据，格式由 `AT+WSDATAFMT`_ 设置
     * - Data in passthrough mode
       - 在透传模式下，已从网络或蓝牙接收数据
     * - SEND CANCELLED
       - 取消Wi-Fi普通传输模式下的数据发送
     * - +BLECONN
       - 已建立蓝牙低功耗连接
     * - +BLEDISCONN
       - 蓝牙低功耗连接已终止
     * - +BLE:CONNPARAM
       - 蓝牙低功耗连接参数更新
     * - +BLE:GATTREAD
       - 蓝牙低功耗连接的读取操作
     * - +BLE:GATTWRITE
       - 蓝牙低功耗连接的写入操作
     * - +BLE:SRV
       - 发现蓝牙低功耗连接服务
     * - +BLE:SRVCHAR
       - 发现蓝牙低功耗连接特征
     * - +BLE:NOTIFICATION
       - 蓝牙服务通知状态
     * - +BLE:NOTIDATA
       - 蓝牙服务接收通知/指示数据
     * - +BLE:MTUSIZE
       - 蓝牙MTU大小更新
     * - +BLE:PAIRINGFAILED
       - 蓝牙配对失败
     * - +BLE:PAIRINGCOMPLETED
       - 蓝牙配对完成
     * - +BLE:PAIRINGCONFIRM
       - 蓝牙配对确认通知
     * - +BLE:PASSKEYENTRY
       - 蓝牙配对密钥输入通知
     * - +BLE:PASSKEYDISPLAY
       - 蓝牙配对密钥显示通知
     * - +BLE:BASLEVEL
       - 蓝牙BAS配置文件级别
     * - +QUITT
       - AT退出Wi-Fi `Passthrough Mode`

.. note ::

    在非透传模式下，AT从网络接收数据的格式：

    - 若AT+CIPMUX=0且AT+CIPRECVTYPE=1，输出：+IPD,<length>
    - 若AT+CIPMUX=1且AT+CIPRECVTYPE=<link_id>,1，输出：+IPD,<link_id>,<length>
    - 若AT+CIPMUX=0、AT+CIPRECVTYPE=0且AT+CIPDINFO=0，输出：+IPD,<length>:<data>
    - 若AT+CIPMUX=1、AT+CIPRECVTYPE=<link_id>,0且AT+CIPDINFO=0，输出：+IPD,<link_id>,<length>:<data>
    - 若AT+CIPMUX=0、AT+CIPRECVTYPE=0且AT+CIPDINFO=1，输出：+IPD,<length>,"<remote_ip>",<remote_port>:<data>
    - 若AT+CIPMUX=1、AT+CIPRECVTYPE=<link_id>,0且AT+CIPDINFO=1，输出：+IPD,<link_id>,<length>,"<remote_ip>",<remote_port>:<data>

    其中，link_id表示连接ID，length表示数据长度，remote_ip表示远程IP地址，remote_port表示远程端口号，data表示数据内容。

    主动接收时，TCP/SSL 每帧最多包含 2920 字节。UDP 每个报文对应一帧，载荷最多 5760 字节，超限时整包丢弃。实际可接收长度还受套接字缓冲区和传输接口限制。载荷后不额外追加换行。

    被动接收通知以 CR-LF 结束，同一连接在读取前只通知一次。

    当为SSL连接时，在被动接收模式（AT+CIPRECVTYPE=1）下，AT命令返回的长度可能与实际可读的SSL数据长度不一致。这是因为AT优先返回SSL层的可读数据长度。若SSL层的可读数据长度为0，AT将返回套接字层的可读数据长度。

基础AT命令
----------

基础AT命令概览
~~~~~~~~~~~~~~
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 50 50

   * - 命令
     - 描述
   * - `AT`_
     - 测试AT启动
   * - `AT+GMR`_
     - 查看版本信息
   * - `AT+CMD?`_
     - 列出当前固件支持的所有AT命令及类型
   * - `AT+FAKEOUTPUT`_
     - 查询或设置 AT 输出通道
   * - `AT+GSLP`_
     - 设置定时深度睡眠
   * - `AT+MFG`_
     - 重启模块并进入射频产测固件
   * - `AT+RFCAL`_
     - 重新加载射频参数并执行射频全校准
   * - `AT+RFPOWER`_
     - 配置射频发射功率（暂不支持）
   * - `AT+SLEEP`_
     - 查询或设置睡眠模式
   * - `AT+SLEEPWKCFG`_
     - 配置轻度睡眠的 GPIO 唤醒源及触发电平
   * - `AT+RST`_
     - 重启模块
   * - `AT+RESTORE`_
     - 恢复出厂设置
   * - `ATE`_
     - 配置AT命令回显
   * - `AT+SYSRAM?`_
     - 查询当前剩余堆大小和历史最小剩余堆大小
   * - `AT+SYSMSG?`_
     - 查询/设置系统提示信息
   * - `AT+SYSLOG?`_
     - 启用或禁用AT错误代码提示
   * - `AT+SYSSTORE?`_
     - 查询/设置参数存储模式
   * - `AT+SYSMSGFILTER?`_
     - 查询/设置系统消息过滤开关
   * - `AT+SYSMSGFILTERCFG?`_
     - 查询、添加、删除系统消息过滤规则
   * - `AT+SYSREG`_
     - 读写指定的 32 位系统寄存器
   * - `AT+SYSROLLBACK`_
     - 回滚到备用固件镜像
   * - `AT+SYSTIMESTAMP?`_
     - 查询/设置系统时间戳
   * - `AT+TRANSINTVL?`_
     - 查询/设置透传数据聚合等待时间
   * - `AT+UART_CUR?`_
     - 查询/设置当前 UART 参数
   * - `AT+UART_DEF?`_
     - 查询/设置并保存默认 UART 参数
   * - `AT+SYSFLASH`_
     - 查询、读取、写入或擦除用户分区
   * - `AT+SYSMFG`_
     - 查询、读取、写入或删除用户分区中的键值对
   * - `AT+TEMP?`_
     - 查询芯片温度
   * - `AT+EFUSE-W`_
     - Efuse写入操作
   * - `AT+EFUSE-R`_
     - Efuse读取操作
   * - `AT+EFUSE-CFM`_
     - Efuse写入确认（直接写入Efuse）
   * - `AT+FLASH-W`_
     - Flash写入操作
   * - `AT+FLASH-R`_
     - Flash读取操作
   * - `AT+FLASH-E`_
     - Flash擦除操作
   * - `AT+IOPUPD`_
     - 将GPIO引脚初始化为上拉/下拉模式
   * - `AT+IOOUT`_
     - 设置GPIO输出高/低电平
   * - `AT+IOIN`_
     - 查询/设置GPIO输入模式
   * - `AT+IORST`_
     - 重置GPIO的模拟输入模式
   * - `AT+PART`_
     - 获取分区信息
   * - `AT+OTASTART`_
     - 启动OTA传输
   * - `AT+OTASEND`_
     - 发送OTA数据
   * - `AT+OTAFIN`_
     - OTA传输完成
   * - `AT+FS`_
     - 文件系统操作
   * - `AT+GMAC`_
     - 查询efuse中3个槽位的MAC地址
   * - `AT+PN`_
     - 查询部件编号
   * - `AT+VBAT`_
     - 查询电源引脚电压值（单位：mV）
   * - `AT+MINIDUMP`_
     - 以十六进制格式导出 minidump 分区
   * - `AT+EFUSE-W-HEX`_
     - 以十六进制字符串格式写入 eFuse
   * - `AT+EFUSE-R-HEX`_
     - 以十六进制字符串格式读取 eFuse
   * - `AT+FLASH-W-HEX`_
     - 以十六进制字符串格式写入 Flash
   * - `AT+FLASH-R-HEX`_
     - 以十六进制字符串格式读取 Flash

基础AT命令说明
~~~~~~~~~~~~~~
AT
^^^^^^^^
功能：测试AT启动。

执行命令
""""""""

**命令：**

::

    AT

**响应：**

::

    OK

AT+GMR
^^^^^^^^
功能：查看版本信息。

执行命令
""""""""

**命令：**

::

    AT+GMR

**响应：**

::

    <AT version info>
    <macsw version info>
    <phyrf version info>
    <fhost version info>
    <lhal version info>
    <bthost version info>
    <btblecontroller version info>
    <SDK version info>
    <compile time>
    Bin version:<Bin version>(<module_name>)

    OK

参数
""""""""

-  **<AT version info>**: AT版本信息
-  **<macsw version info>**: macsw组件版本信息
-  **<phyrf version info>**: phyrf组件版本信息
-  **<fhost version info>**: fhost组件版本信息
-  **<lhal version info>**: LHAL驱动版本信息
-  **<bthost version info>**: bthost组件版本信息
-  **<btblecontroller version info>**: btblecontroller组件版本信息
-  **<SDK version info>**: SDK版本信息
-  **<compile time>**: 编译时间
-  **<Bin version>**: 编译时确定的 AT 固件版本。
-  **<module_name>**: 模组名称，由 ``factory_param/module_name`` 指定，修改后下次查询生效。

组件版本信息根据固件配置输出。

示例
""""""""

::

    AT+GMR
    AT version:2.0.0.1(Nov  9 2026 15:04:57)
    component_version_macsw_1.7.10 b07e8a4e
    2026-08-07 b85b8fe
    component_version_fhost_1.7.10 7f23c5bd
    component_version_lhal: lhal-v1.1.0-528-g52d2e4cc
    SDK version:1.1.1 1bbb802c+
    compile time:Nov  9 2026 16:09:46
    Bin version:1.0.0(bl616dk)

    OK

AT+RST
^^^^^^^^
功能：重启模块。

执行命令
""""""""

**命令：**

::

    AT+RST

**响应：**

::

    OK

AT+RESTORE
^^^^^^^^^^
功能：恢复出厂设置。

执行命令
""""""""

**命令：**

::

    AT+RESTORE

**响应：**

::

    OK

AT+CMD?
^^^^^^^^
功能：列出当前固件支持的所有AT命令及类型。

查询命令
""""""""

**命令：**

::

    AT+CMD?

**响应：**

::

    +CMD:<index>,<AT command name>,<support test command>,<support query command>,<support set command>,<support execute command>

    OK

参数
""""""""

-  **<index>**: AT命令序列号。
-  **<AT command name>**: AT命令名称。
-  **<support test command>**: 0表示不支持，1表示支持。
-  **<support query command>**: 0表示不支持，1表示支持。
-  **<support set command>**: 0表示不支持，1表示支持。
-  **<support execute command>**: 0表示不支持，1表示支持。

示例
""""""""

::

    AT+CMD?
    +CMD:0,\"AT\",0,0,0,1
    +CMD:1,\"AT+RST\",0,0,0,1
    +CMD:2,\"AT+GMR\",0,0,0,1
    +CMH:3,\"AT+CMD\",0,1,0,0
    +CMD:4,\"ATE0\",0,0,0,1
    +CMD:5,\"ATE1\",0,0,0,1
    +CMD:6,\"AT+RESTORE\",0,0,0,1
    +CMD:7,\"AT+SLEEP\",0,1,1,0
    OK


AT+FAKEOUTPUT
^^^^^^^^^^^^^
功能：查询或设置 AT 输出通道。配置立即生效，重启后恢复默认输出通道。

查询命令
""""""""

**命令：**

::

    AT+FAKEOUTPUT?

**响应：**

::

    +FAKEOUTPUT:<enable>

    OK

    OK

设置命令
""""""""

**命令：**

::

    AT+FAKEOUTPUT=<enable>

**响应：**

::

    OK

参数
""""""""

- **<enable>**：输出通道，0 为 AT 通信端口，1 为调试日志串口。当前命令的响应使用新通道，输入通道保持不变。


AT+GSLP
^^^^^^^^
功能：设置定时深度睡眠。定时唤醒后模块重新启动，运行状态和网络连接不保留。

设置命令
""""""""

**命令：**

::

    AT+GSLP=<time>

**响应：**

::

    <time>

    OK

参数
""""""""

- **<time>**：睡眠时间，单位为毫秒，范围为 0～2147483647。0 表示重启模块；大于 0 表示进入定时深度睡眠。

示例
""""""""

::

    AT+GSLP=1000
    1000

    OK


AT+MFG
^^^^^^^^
功能：切换至射频产测固件。Flash 中须已烧录与芯片匹配的 ``mfg`` 产测固件；返回 ``OK`` 后重启模块，并使用产测固件的通信协议。

执行命令
""""""""

**命令：**

::

    AT+MFG

**响应：**

::

    OK


AT+RFCAL
^^^^^^^^
功能：重新加载射频参数并执行射频全校准。

执行命令
""""""""

**命令：**

::

    AT+RFCAL

**响应：**

::

    OK


AT+RFPOWER
^^^^^^^^^^
功能：配置射频发射功率。

当前版本不支持此命令。


AT+SLEEP
^^^^^^^^
功能：查询或设置睡眠模式。

查询命令
""""""""

**命令：**

::

    AT+SLEEP?

**响应：**

::

    +SLEEP:<mode>

    OK

设置命令
""""""""

**命令：**

::

    AT+SLEEP=<mode>

**响应：**

::

    OK

参数
""""""""

- **<mode>**：睡眠模式，取值如下。配置不保存到 Flash，重启后恢复为默认值 0。Wi-Fi 开启时，模式 1、2 仅支持 Station 模式。

.. list-table::
   :header-rows: 1

   * - 模式
     - 功能
   * - 0
     - 关闭 Wi-Fi 省电和轻度睡眠。
   * - 1
     - 启用 Wi-Fi Modem-sleep。Station 连接和重新连接时应用当前省电设置。
   * - 2
     - 启用 tickless 低功耗，系统空闲时可进入轻度睡眠。需要启用 ``CONFIG_USE_LPAPP=y``，GPIO 唤醒通过 ``AT+SLEEPWKCFG`` 配置。
   * - 3
     - 按监听间隔唤醒的 Modem-sleep，暂不支持。

示例
""""""""

::

    AT+SLEEP=1
    OK

    AT+SLEEP?
    +SLEEP:1

    OK


ATE
^^^^^^^^
功能：配置AT命令回显。

执行命令
""""""""

**命令：**

::

    ATE0

或

::

    ATE1

**响应：**

::

    OK

参数
""""""""

-  **ATE0**: 关闭回显。
-  **ATE1**: 开启回显。

AT+SYSRAM?
^^^^^^^^^^
功能：查询当前剩余堆大小和历史最低剩余堆空间。

查询命令
""""""""

**命令：**

::

    AT+SYSRAM?

**响应：**

::

    +SYSRAM:<remaining RAM size>,<minimum_ever_free>
    OK

参数
""""""""

-  **<remaining RAM size>**: 当前系统剩余堆大小，单位：字节。
-  **<minimum_ever_free>**: 历史最低剩余堆空间，单位：字节。

示例
""""""""

::

    AT+SYSRAM?
    +SYSRAM:148408,84044
    OK

AT+SYSMSG?
^^^^^^^^^^
功能：查询/设置系统提示信息。

查询命令
""""""""

**功能：**

查询当前系统提示信息状态。

**命令：**

::

    AT+SYSMSG?

**响应：**

::

    +SYSMSG:<state>
    OK

设置命令
""""""""

**功能：**

配置系统提示信息。

**命令：**

::

    AT+SYSMSG=<state>

**响应：**

::

    OK

参数
""""""""

-  **<state>**: 位掩码，范围为 0~7，默认值为 0。各位可组合使用。

   - 位0：退出透传模式时的提示信息。

     - 0：不打印退出提示。
     - 1：通过透传退出序列退出时打印 ``+QUITT``。

   - 位1：Socket 连接成功时的提示信息类型。

     - 0：单连接模式打印 ``CONNECT``，多连接模式打印 ``<link_id>,CONNECT``。
     - 1：打印详细提示 ``+LINK_CONN:0,<link_id>,"<ip_type>",<terminal_type>,"<remote_ip>",<remote_port>,<local_port>``。

   - 位2：透传模式下的 Wi-Fi、Socket 和 BLE 连接状态提示信息。

     - 0：透传模式下不打印这些状态提示。
     - 1：透传模式下允许打印这些状态提示，包括：

       - Socket 连接成功：``CONNECT``、``<link_id>,CONNECT`` 或以 ``+LINK_CONN:`` 开头的消息，具体由位1及连接模式决定。
       - Socket 断开：``CLOSED`` 或 ``<link_id>,CLOSED``。
       - Wi-Fi 状态：``WIFI CONNECTED``、``WIFI DISCONNECT``、``WIFI GOT IP``、``WIFI GOT IPv6 LL``、``WIFI GOT IPv6 GL``。
       - SoftAP 事件：以 ``+STA_CONNECTED:``、``+STA_DISCONNECTED:`` 开头的消息。
       - BLE 连接和断开：以 ``+BLECONN:``、``+BLEDISCONN:`` 开头的消息。

注意事项
""""""""

- 位2仅控制透传模式下的上述状态提示；命令模式下，这些提示不受位2限制。
- Wi-Fi 和 SoftAP 事件还受 ``AT+CWEVT`` 控制，Socket 事件还受 ``AT+CIPEVT`` 控制。
- IPv6 提示需要构建时启用 ``CONFIG_IPV6`` 并执行 ``AT+CIPV6=1``；LL 提示还需要 ``LWIP_NETIF_EXT_STATUS_CALLBACK=1``，UART、USB 和 SPI 示例已默认启用；GL 地址还需要 AP 提供 IPv6 前缀。
- LL 提示在链路本地地址从无效变为有效时上报，GL 提示沿用 Wi-Fi 管理层事件，同一地址的有效状态变化不会重复产生 LL 提示。
- 当前 SDK 不提供 DHCP 租约分配事件，也不将 CCCD 写入传递给 AT 写回调，因此不产生 ``+DIST_STA_IP:`` 和订阅 notify/indicate 时的 ``+WRITE:`` 提示。
- 当前未实现 BLE SPP 透传和 Ethernet AT 事件，因此不产生 ``+BLE_TT_MODE`` 和 ``+ETH_*`` 提示。
- 位1仅改变 Socket 连接成功提示的格式，不改变断开提示的格式。
- 启用参数存储功能且 ``AT+SYSSTORE=1`` 时，设置值保存到 Flash，重启后加载；否则仅修改当前运行值。
- 系统日志由 ``AT+SYSLOG`` 单独控制，不包含在 ``<state>`` 的三个位中。

示例
""""""""

::

    // 退出透传模式时不打印 +QUITT
    // Socket 连接成功时使用详细提示
    // 透传模式下不打印上述连接状态提示，命令模式下仍允许打印
    AT+SYSMSG=2
    OK

    AT+SYSMSG?
    +SYSMSG:2
    OK

AT+SYSLOG?
^^^^^^^^^^
功能：启用或禁用AT错误代码提示。

查询命令
""""""""

**功能：**

查询是否启用AT错误代码提示。

**命令：**

::

    AT+SYSLOG?

**响应：**

::

    +SYSLOG:<status>

    OK

设置命令
""""""""

**功能：**

启用或禁用AT错误代码提示。

**命令：**

::

    AT+SYSLOG=<status>

**响应：**

::

    OK

参数
""""""""

-  **<status>**: 启用或禁用

   -  0: 禁用AT错误代码提示
   -  1: 启用AT错误代码提示

示例
""""""""

::

   // 启用AT错误代码提示
   AT+SYSLOG=1

   OK
   AT+FAKE
   ERR CODE:0x01090000

   ERROR


::

   // 禁用AT错误代码提示
   AT+SYSLOG=0

   OK
   AT+FAKE
   // 无 `ERR CODE:0x01090000`

   ERROR

错误代码是一个32位的十六进制值，定义如下：

.. list-table::
   :header-rows: 1

   * - 类别
     - 子类别
     - 扩展
   * - 位32 ~ 位24
     - 位23 ~ 位16
     - 位15 ~ 位0

-  **类别:** 固定值0x01。
-  **子类别:** 错误类型。

   .. list-table:: 错误代码子类别
      :header-rows: 1

      * - 错误类型
        - 错误代码
        - 描述
      * - AT_SUB_OK
        - 0x00
        - 正常
      * - AT_SUB_COMMON_ERROR
        - 0x01
        - 保留
      * - AT_SUB_NO_TERMINATOR
        - 0x02
        - 未找到终止字符（期望 "\r\n"）
      * - AT_SUB_NO_AT
        - 0x03
        - 未找到起始AT（或输入了at、At或aT）
      * - AT_SUB_PARA_LENGTH_MISMATCH
        - 0x04
        - 参数长度不匹配
      * - AT_SUB_PARA_TYPE_MISMATCH
        - 0x05
        - 参数类型不匹配
      * - AT_SUB_PARA_NUM_MISMATCH
        - 0x06
        - 参数数量不匹配
      * - AT_SUB_PARA_VALUE_INVALID
        - 0x07
        - 参数值超出范围
      * - AT_SUB_PARA_PARSE_FAIL
        - 0x08
        - 解析参数失败
      * - AT_SUB_UNSUPPORT_CMD
        - 0x09
        - 命令不支持
      * - AT_SUB_CMD_EXEC_FAIL
        - 0x0A
        - 命令执行失败
      * - AT_SUB_CMD_PROCESSING
        - 0x0B
        - 前一个命令正在处理中
      * - AT_SUB_CMD_OP_ERROR
        - 0x0C
        - 命令操作类型错误
      * - AT_SUB_NO_MEMORY
        - 0x0D
        - 内存分配错误
      * - AT_SUB_NO_RESOURCE
        - 0x0E
        - 资源分配错误
      * - AT_SUB_TIMEOUT
        - 0x0F
        - 操作超时
      * - AT_SUB_NOT_ALLOWED
        - 0x10
        - 操作不允许
      * - AT_SUB_NOT_INIT
        - 0x11
        - 操作未初始化
      * - AT_SUB_IO_ERROR
        - 0x12
        - 设备IO错误
      * - AT_SUB_OP_ADDR_ERROR
        - 0x13
        - 操作地址错误
      * - AT_SUB_HANDLE_INVALID
        - 0x14
        - 操作句柄无效

AT+SYSSTORE?
^^^^^^^^^^^^
功能：查询/设置参数存储模式。

查询命令
""""""""

**功能：**

查询AT参数存储模式。

**命令：**

::

    AT+SYSSTORE?

**响应：**

::

    +SYSSTORE:<store_mode>

    OK

设置命令
""""""""

**命令：**

::

    AT+SYSSTORE=<store_mode>

**响应：**

::

    OK

参数
""""""""

-  **<store_mode>**:

   -  0: 命令配置不存储到闪存。
   -  1: 命令配置存储到闪存。(默认)

注意事项
""""""""

- 此命令仅影响设置命令。查询命令始终从RAM获取。
- UART_DEF 始终单独保存到 Flash，不受 SYSSTORE 当前值影响。
- UART_CUR 只修改运行时参数，不会保存到 Flash。

示例
""""""""

::

   AT+SYSSTORE=0
   AT+CWMODE=1  // 不存储到闪存
   AT+CWJAP="test","1234567890" // 不存储到闪存

   AT+SYSSTORE=1
   AT+CWMODE=3  // 存储到闪存
   AT+CWJAP="test","1234567890" // 存储到闪存


AT+SYSMSGFILTER?
^^^^^^^^^^^^^^^^
功能：查询/设置系统消息过滤开关。

查询命令
""""""""

**功能：**

查询系统消息过滤开关。

**命令：**

::

    AT+SYSMSGFILTER?

**响应：**

::

    +SYSMSGFILTER:<enable>

    OK

设置命令
""""""""

**命令：**

::

    AT+SYSMSGFILTER=<enable>

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   -  0: 关闭过滤。
   -  1: 启用过滤。

注意事项
""""""""

- 过滤规则仅保存在运行时内存中，重启后恢复为空。


AT+SYSMSGFILTERCFG?
^^^^^^^^^^^^^^^^^^^
功能：查询、添加或删除系统消息过滤规则。

查询命令
""""""""

**功能：**

查询当前已配置的过滤规则。

**命令：**

::

    AT+SYSMSGFILTERCFG?

**响应：**

::

    +SYSMSGFILTERCFG:<index>,"<head>","<tail>"

    OK

设置命令
""""""""

**功能：**

添加、删除或清除过滤规则。

**命令：**

::

    AT+SYSMSGFILTERCFG=0
    AT+SYSMSGFILTERCFG=1,<head_length>,<tail_length>[,<cflags>]
    AT+SYSMSGFILTERCFG=2,<head_length>,<tail_length>[,<cflags>]

设置添加或删除规则的命令后，AT 返回 ``>``，然后依次接收 ``head`` 和 ``tail`` 的原始字节。

参数
""""""""

-  **<operation>**:

   -  0: 清除全部规则。
   -  1: 添加规则。
   -  2: 删除规则。

-  **<head_length>**: 头部正则表达式长度，范围为 0~64。
-  **<tail_length>**: 尾部正则表达式长度，范围为 0~64。
-  **<cflags>**: 正则表达式标志，范围为 0~7。

   -  bit0: 启用扩展正则表达式。
   -  bit1: 忽略大小写。
   -  bit2: 按换行符处理。

注意事项
""""""""

- ``<head_length>`` 和 ``<tail_length>`` 不能同时为 0。
- 添加相同规则不会重复插入。
- 删除不存在的规则返回错误。
- 规则仅保存在运行时内存中，重启后恢复为空。
- 设置规则后，还需执行 ``AT+SYSMSGFILTER=1`` 才会启用过滤。


AT+SYSREG
^^^^^^^^^
功能：读取或写入指定的 32 位系统寄存器。

设置命令
""""""""

**命令：**

::

    AT+SYSREG=<direct>,<address>[,<write_value>]

**响应：**

读取寄存器时返回：

::

    +SYSREG:0x<value>

    OK

写入寄存器时返回：

::

    OK

参数
""""""""

-  **<direct>**:

   - 0: 读取寄存器。
   - 1: 写入寄存器。

-  **<address>**: 以 ``0x`` 开头的 32 位寄存器地址。
-  **<write_value>**: 写入值，仅在 ``<direct>=1`` 时使用。

注意事项
""""""""

- 地址必须按 4 字节对齐。
- 写入操作会直接修改硬件寄存器，只能使用已经确认安全的地址。
- 该命令没有查询形式 ``AT+SYSREG?``。


AT+SYSROLLBACK
^^^^^^^^^^^^^^
功能：回滚到备用固件镜像并重启设备。

查询命令
""""""""

**命令：**

::

    AT+SYSROLLBACK?

**响应：**

::

    +SYSROLLBACK:<table_id>,<active_index>,0x<active_addr>,<active_size>,0x<backup_addr>,<backup_size>

    OK

参数
""""""""

-  **<table_id>**：当前使用的分区表编号，0 或 1。
-  **<active_index>**：当前运行固件所在的槽位，0 或 1。
-  **<active_addr>**：当前运行固件槽位的起始地址。
-  **<active_size>**：当前运行固件槽位的最大容量，单位为字节。
-  **<backup_addr>**：备用固件槽位的起始地址。
-  **<backup_size>**：备用固件槽位的最大容量，单位为字节。

执行命令
""""""""

**命令：**

::

    AT+SYSROLLBACK

**响应：**

::

    OK

注意事项
""""""""

- 该命令仅在启用 FOTA 且存在可启动备用镜像时可用。
- 执行后设备会重启；可通过 ``AT+GMR`` 验证当前运行的固件版本。
- 查询结果来自当前分区表，只表示两个固件槽位的布局，不校验备用槽位中的固件是否完整或可启动。


AT+SYSTIMESTAMP?
^^^^^^^^^^^^^^^^
功能：查询/设置系统时间戳，单位为秒。

查询命令
""""""""

**命令：**

::

    AT+SYSTIMESTAMP?

**响应：**

::

    +SYSTIMESTAMP:<timestamp>

    OK

设置命令
""""""""

**命令：**

::

    AT+SYSTIMESTAMP=<timestamp>

**响应：**

::

    OK

参数
""""""""

-  **<timestamp>**: Unix 时间戳，单位为秒，范围为 0~2147483647。

注意事项
""""""""

- 该值仅保存在运行时内存中，不通过 ``AT+SYSSTORE`` 持久化。


AT+TRANSINTVL?
^^^^^^^^^^^^^^^
功能：查询/设置透传模式下的数据聚合等待时间。

查询命令
""""""""

**命令：**

::

    AT+TRANSINTVL?

**响应：**

::

    +TRANSINTVL:<interval>

    OK

设置命令
""""""""

**命令：**

::

    AT+TRANSINTVL=<interval>

**响应：**

::

    OK

参数
""""""""

-  **<interval>**: 等待时间，单位为毫秒，范围为 0~1000，默认值为 20。

注意事项
""""""""

- 该设置仅作用于 UART 透传数据；缓冲区满或等待时间到期时发送。
- 0 表示不等待后续数据。
- ``+++`` 退出序列的识别不受聚合间隔影响；退出前发送已缓存的数据。
- ``AT+SYSSTORE=1`` 时，设置值保存到 Flash。


AT+UART_CUR?
^^^^^^^^^^^^
功能：查询/设置当前运行中的 UART 参数。

查询命令
""""""""

**命令：**

::

    AT+UART_CUR?

**响应：**

::

    +UART_CUR:<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

    OK

设置命令
""""""""

**命令：**

::

    AT+UART_CUR=<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

**响应：**

::

    OK

参数
""""""""

-  **<baudrate>**: 波特率，范围为 80~5000000。
-  **<databits>**: 数据位，范围为 5~8。
-  **<stopbits>**: 停止位，1、2、3 分别表示 1、1.5、2 个停止位。
-  **<parity>**: 校验方式，0 表示无校验，1 表示奇校验，2 表示偶校验。
-  **<flow_control>**: 硬件流控，当前仅支持 0，表示关闭硬件流控。

注意事项
""""""""

- ``UART_CUR`` 只修改当前运行参数，不修改 ``UART_DEF``，也不会写入 Flash。
- 设备会先使用旧 UART 参数发送 ``OK``，然后切换到新参数。
- 主机收到 ``OK`` 后，必须关闭串口并使用新参数重新打开。


AT+UART_DEF?
^^^^^^^^^^^^
功能：查询/设置默认 UART 参数。

查询命令
""""""""

**命令：**

::

    AT+UART_DEF?

**响应：**

::

    +UART_DEF:<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

    OK

设置命令
""""""""

**命令：**

::

    AT+UART_DEF=<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

**响应：**

::

    OK

参数
""""""""

-  **<baudrate>**: 波特率，范围为 80~5000000。
-  **<databits>**: 数据位，范围为 5~8。
-  **<stopbits>**: 停止位，1、2、3 分别表示 1、1.5、2 个停止位。
-  **<parity>**: 校验方式，0 表示无校验，1 表示奇校验，2 表示偶校验。
-  **<flow_control>**: 硬件流控，当前仅支持 0，表示关闭硬件流控。

注意事项
""""""""

- ``UART_DEF`` 保存到 Flash，并在设备启动时加载。
- ``UART_DEF`` 的保存不受 ``AT+SYSSTORE`` 当前值影响。
- 设置成功后，设备同时使用新的 UART 参数；主机收到 ``OK`` 后必须使用新参数重新打开串口。

AT+SYSFLASH
^^^^^^^^^^^
功能：查询、读取、写入或擦除用户分区。

查询命令
""""""""

**命令：**

::

    AT+SYSFLASH?

**响应：**

::

    +SYSFLASH:"<partition>",<type>,<subtype>,<address>,<size>

    OK

设置命令
""""""""

**命令：**

::

    AT+SYSFLASH=<operation>,"<partition>"[,<offset>,<length>]

**响应：**

擦除成功：

::

    OK

写入前须擦除目标区域。写入命令返回 ``>`` 后，发送指定长度的数据，无需追加回车换行；写入完成后返回 ``OK``。

读取成功：

::

    +SYSFLASH:<length>,<data>

    OK

参数
""""""""

- **<operation>**：操作类型，0 为擦除，1 为写入，2 为读取。擦除时省略偏移和长度表示擦除整个分区。
- **<partition>**：分区名称，固定为 ``user_kv``。该分区保存出厂参数，整分区擦除后须重新烧录有效的 ``user_kv.bin``。
- **<offset>**：相对于分区起始地址的偏移，单位为字节，必须大于或等于 0。擦除时须按 4096 字节对齐。
- **<length>**：数据长度，单位为字节，必须大于 0，且操作范围不得超出分区。读写时须同时指定偏移和长度，擦除长度须按 4096 字节对齐。
- **<type>**：分区类型，固定为 1。
- **<subtype>**：分区子类型，固定为 255。
- **<address>**：分区起始地址，十六进制。
- **<size>**：分区容量，单位为字节，以十六进制返回。
- **<data>**：读取的原始字节。

写入或擦除后，须重启模块才能继续使用 ``AT+SYSMFG``。

示例
""""""""

::

    AT+SYSFLASH?
    +SYSFLASH:"user_kv",1,255,0x3d9000,0x10000

    OK

    AT+SYSFLASH=2,"user_kv",0,16

AT+SYSMFG
^^^^^^^^^
功能：查询、读取、写入或删除 ``user_kv`` 分区中的键值对。数据不受 ``AT+SYSSTORE`` 控制，自定义键值不会自动应用为系统配置。

查询命令
""""""""

**命令：**

::

    AT+SYSMFG?

**响应：**

::

    +SYSMFG:"<namespace>"

    OK

设置命令
""""""""

**命令：**

::

    AT+SYSMFG=1
    AT+SYSMFG=1,"<namespace>"
    AT+SYSMFG=1,"<namespace>","<key>"[,<offset>,<length>]
    AT+SYSMFG=2,"<namespace>","<key>",<type>,<value>
    AT+SYSMFG=0,"<namespace>"[,"<key>"]

操作 0 删除指定键；省略键名时清空命名空间并保留条目。操作 1 未指定命名空间时列出所有命名空间，响应与查询命令相同；指定命名空间时列出键，同时指定键时读取值。操作 2 写入键值，自动创建不存在的命名空间，并覆盖已存在的同名键。

**响应：**

查询指定命名空间的键列表：

::

    +SYSMFG:"<namespace>","<key>",<type>

    OK

读取键值：

::

    +SYSMFG:"<namespace>","<key>",<type>,<length>,<data>

    OK

写入或删除成功：

::

    OK

参数
""""""""

- **<namespace>**：命名空间名称，最多 15 字节。
- **<key>**：键名，最多 15 字节。
- **<offset>**：读取偏移，单位为字节，必须大于或等于 0，默认为 0。
- **<length>**：读取长度，单位为字节，必须大于或等于 0。偏移和长度须同时指定；省略时读取完整值。指定范围须位于值的长度内。
- **<type>**：数据类型，取值如下。

.. list-table::
   :header-rows: 1

   * - type
     - 数据类型
     - 取值范围
   * - 1
     - u8
     - 0 ~ 255
   * - 2
     - i8
     - -128 ~ 127
   * - 3
     - u16
     - 0 ~ 65535
   * - 4
     - i16
     - -32768 ~ 32767
   * - 5
     - u32
     - 0 ~ 4294967295
   * - 6
     - i32
     - -2147483648 ~ 2147483647
   * - 7
     - string
     - 字符串
   * - 8
     - binary
     - 二进制数据

- **<value>**：类型 1～6 为整数值；类型 7～8 为待写入数据的字节数，允许为 0。类型 7～8 在返回 ``OK`` 和 ``>`` 后接收数据，保存成功后再次返回 ``OK``。
- **<data>**：读取的数据。整数以十进制文本返回，读取偏移和长度作用于该文本。

出厂参数
""""""""

出厂参数保存在 ``factory_param`` 命名空间中。BL616DK 的预置值如下。

.. list-table::
   :header-rows: 1

   * - 键名
     - 类型
     - 预置值
     - 说明
   * - module_name
     - string
     - bl616dk
     - 模组名称，用于 AT+GMR 输出。
   * - max_tx_power
     - i8
     - -1
     - Wi-Fi 最大发射功率。当前版本仅支持存储，不影响实际发射功率。
   * - country_code
     - string
     - CN
     - 国家码：CN、JP、US、EU 或 WW。
   * - start_channel
     - u8
     - 1
     - 2.4 GHz 起始信道，范围为 1～14。
   * - channel_num
     - u8
     - 13
     - 2.4 GHz 信道数量，范围为 1～(15 - start_channel)。
   * - uart_port
     - i8
     - 1
     - AT UART 端口号：0 或 1。
   * - uart_baudrate
     - i32
     - 2000000
     - AT UART 波特率。
   * - uart_tx_pin
     - i32
     - 14
     - UART TX 引脚，-1 表示不配置。
   * - uart_rx_pin
     - i32
     - 15
     - UART RX 引脚，-1 表示不配置。
   * - uart_cts_pin
     - i32
     - -1
     - UART CTS 引脚。当前版本仅支持存储，不配置引脚。
   * - uart_rts_pin
     - i32
     - -1
     - UART RTS 引脚。当前版本仅支持存储，不配置引脚。
   * - sys_store
     - u8
     - 1
     - 参数存储模式：0 为不保存，1 为保存。

出厂参数的生效规则如下：

- ``module_name`` 在执行 ``AT+GMR`` 时读取，修改后下次查询生效；读取失败或类型不符时使用编译时指定的板卡名称。
- UART 配置在启动时加载。启动时优先加载已保存的 ``UART_DEF`` 参数；未保存时使用出厂波特率，出厂波特率读取失败时使用 2000000，配置值必须大于 0。端口、TX 和 RX 读取失败时分别取 -1；端口为 -1 时初始化失败，TX/RX 为 -1 时不配置对应引脚。
- 国家码和信道范围在启动时加载，采用固定策略（``country_policy=1``）；配置缺失或无效时使用 WW 自动策略（``country_policy=0``）。``AT+CWCOUNTRY`` 修改当前配置，不保存到 Flash；重启后重新加载出厂配置。
- 使用 FHOST 的 Wi-Fi 6 设备只需提供已支持的出厂国家码。SDK 根据国家码选择 2.4 GHz 范围和双频设备的 5 GHz 信道列表。注册新国家码时才需要有效的出厂信道参数，用于创建 2.4 GHz 配置。
- ``sys_store`` 在启动时加载，读取失败时使用 1。``AT+SYSSTORE`` 修改当前存储模式，重启后重新加载出厂值。

``AT+RESTORE`` 清除已保存的运行配置，保留 ``user_kv`` 分区中的数据。重新烧录 ``user_kv.bin`` 会覆盖该分区中的数据。

证书与 BLE 数据存储
""""""""""""""""""""

证书、私钥和 BLE GATT 属性定义可通过 ``AT+SYSMFG`` 保存到 ``user_kv`` 分区。以下为命名空间和键名示例。

.. list-table::
   :header-rows: 1

   * - 数据分类
     - 命名空间
     - 键名
   * - SSL 客户端
     - ``client_cert``、``client_key``、``client_ca``
     - ``<namespace>.<index>``，如 ``client_ca.0``
   * - SSL 服务器
     - ``server_cert``、``server_key``、``server_ca``
     - 与命名空间同名
   * - MQTT
     - ``mqtt_cert``、``mqtt_key``、``mqtt_ca``
     - 与命名空间同名
   * - HTTPS
     - ``https_cert``、``https_key``、``https_ca``
     - ``<namespace>.<index>``，如 ``https_ca.0``
   * - WSS
     - ``wss_cert``、``wss_key``、``wss_ca``
     - ``<namespace>.<index>``，如 ``wss_ca.0``
   * - OTA
     - ``ota_ca``
     - ``ota_ca.<index>``
   * - Wi-Fi 企业认证
     - ``wpa_ent_cert``、``wpa_ent_key``、``wpa_ent_ca``
     - 与命名空间同名
   * - BLE GATTS
     - ``ble_data``
     - ``cfg0``、``cfg1``、``cfg2`` 等

证书和私钥使用二进制类型（8）。SSL 客户端、HTTPS、MQTT 和 WSS 分别通过 ``AT+CIPSSLCCONF``、``AT+HTTPCFG``、``AT+MQTTUSERCFG`` 和 ``AT+WSCFG`` 设置证书索引。BLE GATT 属性定义使用字符串类型（7），每个 ``cfgN`` 保存一行定义。

**预置数据：**

预置数据通过 ``config/<chip>/factory_param.csv`` 配置，支持整数、``data,string``、``data,hex2bin``、``data,base64`` 和 ``file,binary``。引用的文件放在对应芯片配置目录内，文件路径相对于 CSV 所在目录。

在 CSV 中追加以下条目，构建时将证书文件和 GATT 属性定义写入 ``user_kv.bin``：

.. code-block:: text

    client_ca,namespace,,
    client_ca.0,file,binary,certs/client_ca.pem
    ble_data,namespace,,
    cfg0,data,string,"0,16,0x2800,0x01,2,2,A002"
    cfg1,data,string,"1,16,0x2803,0x01,1,1,02"
    cfg2,data,string,"2,16,0xC300,0x01,1,1,30"

**证书读写：**

写入证书：

::

    AT+SYSMFG=2,"client_ca","client_ca.0",8,<length>

``<length>`` 为证书文件的字节数。返回 ``OK`` 和 ``>`` 后发送指定字节数的文件数据，无需追加回车换行；保存成功后返回 ``OK``。

读取证书：

::

    AT+SYSMFG=1,"client_ca","client_ca.0"

示例
""""""""

::

    AT+SYSMFG=2,"app","timeout",6,5000
    OK

    AT+SYSMFG=1,"app","timeout"
    +SYSMFG:"app","timeout",6,4,5000
    OK

    AT+SYSMFG=2,"app","name",7,5
    OK
    >
    hello
    OK


AT+TEMP?
^^^^^^^^
功能：查询芯片温度。

查询命令
""""""""

**功能：**

查询AT参数存储模式。

**命令：**

::

    AT+TEMP?

**响应：**

::

    +TEMP:<temperature>

    OK

参数
""""""""

-  **<temperature>**: 芯片温度（单位：°C）。


AT+EFUSE-W
^^^^^^^^^^
功能：Efuse写入操作。执行写入确认操作后，数据将写入Efuse。

设置命令
""""""""

**命令：**

::

    AT+EFUSE-W=<nbytes>,<addr>

**响应：**

::

    OK

    >

此响应表示AT已准备好接收串行数据。您应输入数据，当数据长度达到 ``<nbytes>`` 值时，数据传输开始。

如果在数据传输期间无法建立连接或连接中断，系统返回：

::

    ERROR

如果数据已成功发送到协议栈（并不意味着数据已发送到对端），系统返回：

::

    SEND OK

参数
""""""""

-  **<nbytes>**: 要写入的字节数需要按4字节对齐。最大值：8192字节。

-  **<addr>**: 这是Efuse的地址，需要以字符串形式填写。


AT+EFUSE-R
^^^^^^^^^^
功能：Efuse读取操作。

设置命令
""""""""

**功能：**

读取指定地址处Efuse的内容。

**命令：**

::

    AT+EFUSE-R=<nbytes>,<addr>,<reload>

**响应：**

::

    +EFUSE-R:<nbytes>,[data]

    OK

注意事项
""""""""

-  在这些参数中，'nbytes'和'addr'是必需输入，其他参数是可选的。
-  读取的字节数需要按4字节对齐，最大长度为8192字节。

示例
""""""""

::

    AT+EFUSE-R=4,"0x1c"

**响应：**

::

    +EFUSE-R:<nbytes>,[data]

    OK

参数
""""""""

-  **<nbytes>**: 要读取的字节数。
-  **<addr>**: 这是Efuse的地址，需要以字符串形式填写。
-  **<reload>**: 从Efuse地址重新加载读取操作。

   -  0: 表示不重新加载，读取的数据可能来自Efuse备份区。
   -  1: 表示重新加载。

示例
""""""""

::

    // 读取Efuse命令
    AT+EFUSE-R=4,"0x1c"

    // 响应
    +EFUSE-R:1234
    OK


    // 写入Efuse命令
    AT+EFUSE-W=4,"0x1c"

    // 响应
    OK

    // 写入数据
    aaaa

    // 响应
    SEND OK

    // 读取Efuse命令
    AT+EFUSE-R=4,"0x1c"

    // 响应
    +EFUSE-R:4,aaaa
    OK

    // 读取Efuse命令
    AT+EFUSE-R=4,"0x1c",1

    // 响应
    +EFUSE-R:0000
    OK

AT+EFUSE-CFM
^^^^^^^^^^^^
功能：Efuse写入确认操作。

设置命令
""""""""

**功能：**

Efuse写入确认将直接写入Efuse。

**命令：**

::

    AT+EFUSE-CFM

**响应：**

::

    OK

示例
""""""""

::

    // 写入Efuse命令
    AT+EFUSE-W=4,"0x1c"

    // 响应
    OK

    // 写入数据
    aaaa

    // 响应
    SEND OK

    // 写入Efuse确认命令
    AT+EFUSE-CFM

    // 响应
    OK

    // 读取Efuse命令
    AT+EFUSE-R=4,"0x1c"

    // 响应
    +EFUSE-R:aaaa
    OK


AT+FLASH-W
^^^^^^^^^^
功能：Flash写入操作。

设置命令
""""""""

**命令：**

::

    AT+FLASH-W=<nbytes>,<addr>

**响应：**

::

    OK

    >

此响应表示AT已准备好接收串行数据。您应输入数据，当数据长度达到 ``<nbytes>`` 值时，数据传输开始。

如果在数据传输期间无法建立连接或连接中断，系统返回：

::

    ERROR

如果数据已成功发送到协议栈（并不意味着数据已发送到对端），系统返回：

::

    SEND OK

参数
""""""""

-  **<nbytes>**: 要写入的字节数。最大值：8192字节。

-  **<addr>**: 这是Flash的地址，需要以字符串形式填写。


AT+FLASH-R
^^^^^^^^^^
功能：Flash读取操作。

设置命令
""""""""

**功能：**

读取指定地址处Flash的内容。

**命令：**

::

    AT+FLASH-R=<nbytes>,<addr>

**响应：**

::

    +FLASH-R:[data]
    OK

示例
""""""""

::

    // Flash读取命令
    AT+FLASH-R=4,"0x210000"

    // 响应
    +FLASH-R:ffff
    OK

参数
""""""""

-  **<nbytes>**: 要读取的字节数。
-  **<addr>**: 这是Flash的地址，需要以字符串形式填写。

AT+FLASH-E
^^^^^^^^^^
功能：Flash擦除操作。

设置命令
""""""""

**功能：**

擦除指定地址处Flash的内容。

**命令：**

::

    AT+FLASH-E=<nbytes>,<addr>

**响应：**

::

    OK

示例
""""""""

::

    // Flash擦除命令
    AT+FLASH-E=4096,"0x210000"

    // 响应
    OK

参数
""""""""

-  **<nbytes>**: 要擦除的字节数。
-  **<addr>**: 这是Flash的地址，需要以字符串形式填写。


AT+IOPUPD
^^^^^^^^^
功能：将GPIO引脚初始化为上拉/下拉模式。

设置命令
""""""""

**命令：**

::

    AT+IOPUPD=<pin>,<state>

**响应：**

::

    OK

示例
""""""""

::

    // 初始化GPIO命令
    AT+IOPUPD=15,1

    // 响应
    OK

参数
""""""""

-  **<pin>**: bl616的引脚编号。
-  **<state>**: 需要初始化为上拉、下拉或浮空。

   -  0: 浮空。
   -  1: 上拉。
   -  2: 下拉。

AT+IOOUT
^^^^^^^^
功能：将GPIO输出设置为高/低电平。

设置命令
""""""""

**命令：**

::

    AT+IOOUT=<pin>,<state>

**响应：**

::

    OK

示例
""""""""

::

    // 设置GPIO命令
    AT+IOOUT=15,1

    // 响应
    OK

参数
""""""""

-  **<pin>**: bl616的引脚编号。
-  **<state>**: GPIO输出为高/低电平。

   -  0: 低电平。
   -  1: 高电平。

AT+IOIN
^^^^^^^^
功能：查询/设置GPIO输入模式。

设置命令
""""""""

**命令：**

::

    AT+IOIN=<pin>,<pull_state>

**响应：**

::

    OK

查询命令
""""""""

**命令：**

::

    AT+IOIN=<pin>?

**响应：**

::

    +IOIN=<pin>:<state>
    OK

示例
""""""""

::

    // 设置GPIO输入命令
    AT+IOIN=15

    // 响应
    OK

    // 查询GPIO输入状态
    AT+IOIN=15?

    // 响应
    +IOIN=15:1
    OK

参数
""""""""

-  **<pin>**: bl616的引脚编号。

-  **<state>**: 需要初始化为上拉、下拉或浮空。

   -  0: 浮空。
   -  1: 上拉。
   -  2: 下拉。

AT+IORST
^^^^^^^^
功能：将GPIO恢复为浮空输入状态。

设置命令
""""""""

**命令：**

::

    AT+IORST=<pin>

**响应：**

::

    OK

示例
""""""""

::

    // 重置GPIO命令
    AT+IORST=15

    // 响应
    OK

参数
""""""""

-  **<pin>**: bl616的引脚编号。


AT+PART
^^^^^^^^
功能：获取分区信息。

查询命令
""""""""

**命令：**

::

    AT+PART?

**响应：**

::

    +PART:<active_idx>,<age>,<"name">,<addr0>,<addr1>,<len0>,<len1>

    +PART:<active_idx>,<age>,<"name">,<addr0>,<addr1>,<len0>,<len1>

    ...

    OK

示例
""""""""

::

    // 重置GPIO命令
    AT+PART?

    // 响应

    +PART=0,0,"   Boot2",0x00000000,0x00000000,57344,0

    +PART=0,0,"      FW",0x00010000,0x00210000,2097152,1474560

    +PART=0,0,"     mfg",0x00210000,0x00000000,1474560,0

    +PART=0,0,"   media",0x00378000,0x00000000,462848,0

    +PART=0,0,"     PSM",0x003e9000,0x00000000,32768,0

    OK

参数
""""""""

-  **<active_idx>**:

    - 0: 当前活动分区索引为0。
    - 1: 当前活动分区索引为1。

-  **<age>**: 此分区的更新次数。例如，当"FW"分区通过OTA更新时，每次OTA更新age都会增加。
-  **<name>**: 分区名称。
-  **<addr0>**: 分区索引0的地址。
-  **<addr1>**: 分区索引1的地址。
-  **<len0>**: 分区索引0的长度。
-  **<len1>**: 分区索引1的长度。


AT+OTASTART
^^^^^^^^^^^
功能：启动OTA传输。

设置命令
""""""""

**命令：**

::

    AT+OTASTART=<enable>

参数
""""""""

-  **<enable>**:

    - 0: 终止OTA传输。
    - 1: 启动OTA传输。

**响应：**

::

    ERROR

或

::

    OK


AT+OTASEND
^^^^^^^^^^
发送OTA数据。此命令将数据实时写入OTA分区并进行验证。


设置命令
""""""""

**命令：**

::

    AT+OTASEND=<length>

**响应：**

::

    OK

    >

符号>表示AT已准备好接收串行数据，您现在可以输入数据。当满足参数<length>确定的消息长度要求时，传输开始。

如果传输成功，AT返回：


::

    SEND OK

否则，返回：

::

    SEND FAIL


参数
""""""""

- **<length>**: OTA数据长度。最大长度等于系统可分配的堆大小。


AT+OTAFIN
^^^^^^^^^
功能：验证并从另一个分区重启。

设置命令
""""""""

**命令：**

::

    AT+OTAFIN

**响应：**

如果OTA已写入相应分区并成功验证完整性，即将重启，则返回：

::

    OK

如果重启失败，则返回：

::

    ERROR


AT+FS
^^^^^^^^
功能：文件系统操作。

设置命令
""""""""

**命令：**

::

    AT+FS=<type>,<operation>[,<filename>][,<offset>,<length>]

**响应：**

::

    OK

参数
""""""""

- **<type>** 必须与 Kconfig 中编译时选定的文件系统一致。默认选择 LittleFS。
  文件系统未挂载时，先执行 ``AT+FSMOUNT=1`` 再进行文件操作。

    - 0: FatFs，需要名为 ``fatfs`` 的分区。
    - 1: LittleFS。

- **<operation>**:

    - 0: 删除文件。
    - 1: 写入文件。
    - 2: 读取文件。
    - 3: 查询文件大小。
    - 4: 列出根目录中的文件。
    - 5: 计算文件的 MD5。
    - 6: 查询空闲空间和总空间。

- **<filename>**: 操作 0 至 5 需要的文件名或目录名。

- **<offset>**: 仅适用于写入和读取操作。

- **<length>**: 数据长度，仅适用于写入和读取操作。

示例
""""""""

::

    // 查询当前目录'.'中的文件列表
    AT+FS=1,4,"."

    // 响应
    ca_1.crt
    ca_1.key
    ca_2.crt
    ca_2.key
    client_1.crt
    client_1.key
    client_2.crt
    client_2.key
    server_1.crt
    server_1.key
    server_2.crt
    server_2.key

    OK


AT+FSMOUNT
^^^^^^^^^^^
使用 ``AT+FSMOUNT=<mount>`` 挂载或卸载 Kconfig 中编译时选定的文件系统。
``<mount>`` 为 1 时挂载，为 0 时卸载。


AT+GMAC
^^^^^^^^
功能：查询efuse中3个槽位的MAC地址。

查询命令
""""""""

**命令：**

::

    AT+GMAC?

**响应：**

::

    +GMACSLOT0:<mac_addr>

    +GMACSLOT1:<mac_addr>

    +GMACSLOT2:<mac_addr>

    OK

参数
""""""""

- **<mac_addr>**: efuse中的MAC地址。

示例
""""""""

::

    // 查询efuse中3个槽位的MAC地址。
    AT+GMAC?

    // 响应
    +GMACSLOT0:9c:b7:93:0c:c1:26
    +GMACSLOT1:00:00:00:00:00:00
    +GMACSLOT2:00:b7:00:00:00:00

    OK


AT+PN
^^^^^^^^
功能：查询部件编号。

查询命令
""""""""

**命令：**

::

    AT+PN?

**响应：**

::

    +PN:<pn_num>

    OK

参数
""""""""

- **<pn_num>**: efuse中的部件编号。

示例
""""""""

::

    AT+PN?

    // 响应
    +PN:CP90-79196-2

    OK



AT+VBAT
^^^^^^^^
功能：查询电源引脚的电压值。

查询命令
""""""""

**命令：**

::

    AT+VBAT?

**响应：**

::

    +VBAT:<vbat_val>

    OK

参数
""""""""

- **<vbat_val>**: 电源引脚的电压值（单位：mV）。

示例
""""""""

::

    AT+VBAT?

    // 响应
    +VBAT:3326

    OK


AT+MINIDUMP
^^^^^^^^^^^
功能：以十六进制格式导出 minidump 分区。可执行 ``xxd -r -p hex.output crash.bin`` 将导出的十六进制数据转换为 ``crash.bin``，使用方法参考 ``examples/crash/README_v1.md``。

执行命令
""""""""

**命令：**

::

    AT+MINIDUMP

**响应：**

::

    hex dump ......

    OK

参数
""""""""

- 无。

示例
""""""""

::

    AT+MINIDUMP

    // 响应
    hex dump ......

    OK


AT+EFUSE-W-HEX
^^^^^^^^^^^^^^
功能：以十六进制格式向 eFuse 写入数据。输入数据为十六进制字符串，转换为二进制后写入指定地址。数据按 4 字节对齐，写入后需要执行 AT+EFUSE-CFM 确认。

设置命令
""""""""

**命令：**

::

    AT+EFUSE-W-HEX=<nbytes>,"<address>"

    // 随后发送十六进制字符串数据，长度为 nbytes * 2

**响应：**

::

    OK

    Recv <X> hex chars

    SEND OK

参数
""""""""

- **<nbytes>**: 写入字节数，范围：1 ~ 8192。
- **<address>**: 起始地址，十六进制格式，例如 ``"0x1c"``。

示例
""""""""

::

    AT+EFUSE-W-HEX=10,"0x2c"

    // 发送十六进制字符串：01020304050607080910

    // 响应
    OK

    Recv 20 hex chars

    SEND OK


AT+EFUSE-R-HEX
^^^^^^^^^^^^^^
功能：以十六进制格式读取 eFuse 数据。输出为读取到的二进制数据对应的十六进制字符串。

设置命令
""""""""

**命令：**

::

    AT+EFUSE-R-HEX=<nbytes>,"<address>"

**响应：**

::

    +EFUSE-R-HEX:<nbytes>,<hex data>

    OK

参数
""""""""

- **<nbytes>**: 读取字节数，范围：1 ~ 8192。
- **<address>**: 起始地址，十六进制格式，例如 ``"0x1c"``。

示例
""""""""

::

    AT+EFUSE-R-HEX=10,"0x2c"

    // 响应
    +EFUSE-R-HEX:10,01020304050607080910

    OK


AT+FLASH-W-HEX
^^^^^^^^^^^^^^
功能：以十六进制格式向 Flash 写入数据。输入数据为十六进制字符串，转换为二进制后写入指定地址。

设置命令
""""""""

**命令：**

::

    AT+FLASH-W-HEX=<nbytes>,"<address>"

    // 随后发送十六进制字符串数据，长度为 nbytes * 2

**响应：**

::

    OK

    Recv <X> hex chars

    SEND OK

参数
""""""""

- **<nbytes>**: 写入字节数，范围：1 ~ 8192。
- **<address>**: 起始地址，十六进制格式，例如 ``"0x210000"``。

示例
""""""""

::

    AT+FLASH-W-HEX=10,"0x210000"

    // 发送十六进制字符串：01020304050607080910

    // 响应
    OK

    Recv 20 hex chars

    SEND OK


AT+FLASH-R-HEX
^^^^^^^^^^^^^^
功能：以十六进制格式读取 Flash 数据。输出为读取到的二进制数据对应的十六进制字符串。

设置命令
""""""""

**命令：**

::

    AT+FLASH-R-HEX=<nbytes>,"<address>"

**响应：**

::

    +FLASH-R-HEX:<nbytes>,<hex data>

    OK

参数
""""""""

- **<nbytes>**: 读取字节数，范围：1 ~ 8192。
- **<address>**: 起始地址，十六进制格式，例如 ``"0x210000"``。

示例
""""""""

::

    AT+FLASH-R-HEX=10,"0x210000"

    // 响应
    +FLASH-R-HEX:10,01020304050607080910

    OK


WiFi命令
--------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 30 70

   * - 指令
     - 描述
   * - `AT+WIFISP`_
     - 查询/设置启用/禁用WLAN射频
   * - `AT+CWINIT`_
     - 查询或设置 Wi-Fi 驱动初始化状态（暂不支持）
   * - `AT+CWMODE`_
     - 设置Wi-Fi模式
   * - `AT+CWNETMODE`_
     - 查询设备工作在NCP/RCP模式
   * - `AT+CWSTATE`_
     - 查询Wi-Fi状态及Wi-Fi信息
   * - `AT+CWJAP`_
     - 连接到AP
   * - `AT+CWRECONNCFG`_
     - 查询/设置Wi-Fi重新连接配置
   * - `AT+CWLAPOPT`_
     - 设置AT+CWLAP命令扫描结果属性
   * - `AT+CWLAP`_
     - 扫描附近AP
   * - `AT+CWQAP`_
     - 断开AP连接
   * - `AT+CWCREDADD`_
     - 添加 Wi-Fi 凭据到凭据存储
   * - `AT+CWCREDDEL`_
     - 从凭据存储中删除 Wi-Fi 凭据
   * - `AT+CWCRED`_
     - 查询已存储的 Wi-Fi 凭据
   * - `AT+CWJAPS`_
     - 使用已存储的 Wi-Fi 凭据连接 AP
   * - `AT+CWSAP`_
     - 查询/设置SoftAP配置
   * - `AT+CWLIF`_
     - 获取连接到SoftAP的站点IP地址
   * - `AT+CWQIF`_
     - 从SoftAP断开站点连接
   * - `AT+CWDHCP`_
     - 启用/禁用DHCP
   * - `AT+CWDHCPS`_
     - 查询/设置SoftAP的DHCP服务器分配的IP地址
   * - `AT+CWAUTOCONN`_
     - 设置自动重连
   * - `AT+CIPSTAMAC`_
     - 查询/设置站点MAC地址
   * - `AT+CIPAPMAC`_
     - 查询/设置SoftAP的MAC地址
   * - `AT+CIPSTA`_
     - 查询/设置站点IP地址
   * - `AT+CIPAP`_
     - 查询/设置SoftAP的IP地址
   * - `AT+CWHOSTNAME`_
     - 查询/设置站点主机名
   * - `AT+CWCOUNTRY`_
     - 查询/设置Wi-Fi国家代码
   * - `AT+CWMONITOR`_
     - 设置WiFi进入监控模式
   * - `AT+CWSTAPROTO`_
     - 查询/设置站点模式的802.11 b/g/n/ax协议标准
   * - `AT+CWAPPROTO`_
     - 查询/设置SoftAP模式的802.11 b/g/n/ax协议标准
   * - `AT+CWBANDWIDTH`_
     - 查询/设置SoftAP带宽
   * - `AT+CWCONFIG`_
     - 查询/设置Wi-Fi非活动时间和监听间隔
   * - `AT+WPS`_
     - 启用WPS功能
   * - `AT+CWANTENABLE`_
     - 启用/禁用天线分集功能
   * - `AT+CWANTNUM`_
     - 获取当前设备的最大天线数量
   * - `AT+CWANT`_
     - 设置/查询当前使用的天线
   * - `AT+CWCOEXDUTY`_
     - 设置 Wi-Fi/BLE 共存占空比
   * - `AT+CWCOEXEN`_
     - 启用/禁用 Wi-Fi/BLE 共存模式

WiFi命令说明
~~~~~~~~~~~~
AT+WIFISP
^^^^^^^^^
功能：查询/设置启用/禁用WLAN射频。

查询命令
""""""""

**功能：**

查询WLAN射频启用状态。

**命令：**

::

    AT+WIFISP?

**响应：**

::

    +WIFISP:<enable>

    OK

设置命令
""""""""

**功能：**

启用/禁用WLAN射频。

**命令：**

::

    AT+WIFISP=<enable>

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   -  0: 禁用WLAN射频。
   -  1: 启用WLAN射频。


AT+CWINIT
^^^^^^^^^
当前固件暂不支持通过 AT 指令查询或设置 Wi-Fi 驱动初始化状态。


AT+CWMODE
^^^^^^^^^
功能：查询/设置Wi-Fi模式。

查询命令
""""""""

**功能：**

查询设备的Wi-Fi模式。

**命令：**

::

    AT+CWMODE?

**响应：**

::

    +CWMODE:<mode>

    OK

设置命令
""""""""

**功能：**

设置设备的Wi-Fi模式。

**命令：**

::

    AT+CWMODE=<mode>[,<auto_connect>]

**响应：**

::

    OK

参数
""""""""

-  **<mode>**:

   -  0: 空模式。Wi-Fi射频将被禁用。
   -  1: 站点模式。
   -  2: 软AP模式。
   -  3: 软AP+站点模式。

-  **<auto_connect>**: 当设备从软AP模式或空模式切换到站点模式时，启用或禁用自动连接到AP。默认值：1。如果省略该参数，将使用默认值，即自动连接到AP。

   -  0: 设备不会自动连接到AP。
   -  1: 如果之前已将连接AP的配置保存到闪存中，设备将自动连接到AP。

注意事项
""""""""

-  如果AT+SYSSTORE=1，配置更改将保存在easyflash区域。
-  软AP+站点模式要求AP和STA位于同一信道。

示例
""""""""

::

    AT+CWMODE=1


AT+CWNETMODE
^^^^^^^^^^^^
功能：查询设备工作在NCP/RCP模式。

查询命令
""""""""

**功能：**

查询设备是否工作在NCP/RCP模式。

**命令：**

::

    AT+CWNETMODE?

**响应：**

::

    +CWNETMODE:<netmode>

    OK

参数
""""""""

-  **<netmode>**:

   -  0: RCP模式。
   -  1: NCP模式。

注意事项
""""""""

-  当设备处于RCP模式时，所有与网络、HTTP和MQTT相关的AT命令均失效。

AT+CWSTATE
^^^^^^^^^^
功能：查询Wi-Fi状态及Wi-Fi信息。

查询命令
""""""""

**功能：**

查询设备的Wi-Fi状态及Wi-Fi信息。

**命令：**

::

    AT+CWSTATE?

**响应：**

::

    +CWSTATE:<state>,<"ssid">

    OK

参数
""""""""

-  **<state>**: 当前Wi-Fi状态。

   -  0: 站点空闲，尚未配置目标AP。
   -  1: 站点已连接到AP，但尚未获取IPv4地址。
   -  2: 站点已连接到AP，并获取了IPv4地址。
   -  3: 站点处于Wi-Fi连接或重新连接状态。
   -  4: 站点已配置目标AP，当前处于断开状态。

-  **<\"ssid\">**: 已配置的目标AP的SSID。断开后仍可查询该SSID，未配置目标AP时为空字符串。

注意事项
""""""""

-  当站点未连接到AP时，建议使用此命令查询Wi-Fi信息；站点连接到AP后，建议使用AT+CWJAP查询Wi-Fi信息。

AT+CWJAP
^^^^^^^^
功能：连接到AP。

查询命令
""""""""

**功能：**

查询站点已连接的AP信息。

**命令：**

::

    AT+CWJAP?

**响应：**

::

    +CWJAP:<ssid>,<bssid>,<channel>,<rssi>,<pci_en>,<reconn_interval>,<listen_interval>,<scan_mode>,<pmf>

    OK

设置命令
""""""""

**功能：**

将站点连接到目标AP。

**命令：**

::

    AT+CWJAP=[<"ssid">],[<"pwd">][,<"bssid">][,<authmode>][,<reconn_interval>][,<listen_interval>][,<scan_mode>][,<jap_timeout>][,<pmf>]

注意事项
""""""""

-  同时省略SSID和密码时复用上次配置，例如 ``AT+CWJAP=,``。没有历史SSID时返回ERROR。
-  显式提供的SSID长度为1～32字节。指定SSID后，可省略密码或使用 ``""`` 连接开放网络。
-  获取IPv4地址后才返回OK；连接通知不附带IP、Gateway、Mask或DNS行。地址可通过AT+CIPSTA?查询。

**响应：**

::

    WIFI CONNECTED
    WIFI GOT IP

    OK

或

::

    +CWJAP:<error code>
    ERROR

执行命令
""""""""

**功能：**

使用上次的Wi-Fi配置连接到目标AP。

**命令：**

::

    AT+CWJAP

**响应：**

::

    WIFI CONNECTED
    WIFI GOT IP

    OK

或

::

    +CWJAP:<error code>
    ERROR

参数
""""""""

-  **<ssid>**: 目标AP的SSID。

   -  如果SSID或密码包含特殊字符（如`,`、`"`或`\\`），需要使用转义字符语法。

-  **<pwd>**: 密码，最大64字节ASCII。
-  **<bssid>**: 目标AP的MAC地址。当多个AP具有相同SSID时，不可省略。
-  **<channel>**: 信道。
-  **<rssi>**: 信号强度。
-  **<pci_en>**: 查询字段。设置WPA或更高认证门槛时为1，其余情况为0。
-  **<authmode>** 指定最低认证等级，取值范围为 0～16，默认值为 0（按 SSID 和密码选择）。
   WiFi6 FHOST 支持 0、1 或 2（WPA）、3（WPA2）和 6（WPA3）。WiFi4 支持 0、1 和 2。wl80211 支持 0。
   认证等级在上述范围内但设备不支持时，依次返回 ``+CWJAP:4`` 和 ``ERROR``。
-  **<reconn_interval>**: 重连间隔，范围0～7200秒，设置命令省略时为1秒。0关闭重连，重试次数与AT+CWRECONNCFG共用。
-  **<listen_interval>**: 以AP beacon周期为单位的监听间隔，AT接受1～100，默认3。WiFi6 FHOST驱动实际支持1～20。
-  **<scan_mode>**：0 为快速扫描（默认），1 为全信道扫描。WiFi4 和 FHOST 的普通连接会应用此设置。wl80211 和启用静态天线分集的 FHOST 连接按驱动策略扫描。
-  **<jap_timeout>** 指定等待 IPv4 就绪的最长时间，范围为 3～600 秒。设置命令省略此参数时默认使用 15 秒。
-  **<pmf>**: 0禁用，1支持（默认），2或3要求受保护管理帧。查询时，要求PMF显示为3。

-  **<error code>**: （仅供参考）

   -  1: 连接超时。
   -  2: 密码错误。
   -  3: 找不到目标AP。
   -  4: 连接失败。
   -  其他: 发生未知错误。


注意事项
""""""""

-  AT+SYSSTORE=1时，设置命令在发起连接前保存STA配置和重连间隔。凭据缓存仍在关联成功后更新。
-  此命令需要启用站点模式。
-  未获取 IPv4 地址时，执行命令使用上次配置连接，并沿用其中的 ``<jap_timeout>``。IPv4 已就绪时直接返回 OK。
-  收到连接失败事件后，设备可按配置在剩余等待时间内重试。连接错误码按驱动报告的原因映射，原因不明的超时返回1，其他无法细分的连接失败返回4。

示例
""""""""

::

    // 如果目标AP的SSID为"abc"，密码为"0123456789"，命令应为：
    AT+CWJAP="abc","0123456789"

    // 如果目标AP的SSID为"ab\,c"，密码为"0123456789\"，命令应为：
    AT+CWJAP="ab\\\\,c","0123456789\"\\\\"

    // 如果多个AP的SSID均为"abc"，可通过BSSID定位目标AP：
    AT+CWJAP="abc","0123456789","ca:d7:19:d8:a6:44"

    // 如果需要通过受保护的管理帧连接到AP，命令应为：
    AT+CWJAP="abc","0123456789",,,,,,,3

AT+CWRECONNCFG
^^^^^^^^^^^^^^
功能：查询/设置Wi-Fi重新连接配置。

查询命令
""""""""

**功能：**

查询Wi-Fi重新连接配置。

**命令：**

::

    AT+CWRECONNCFG?

**响应：**

::

    +CWRECONNCFG:<interval_second>,<repeat_count>

    OK

设置命令
""""""""

**功能：**

设置Wi-Fi重新连接配置。

**命令：**

::

    AT+CWRECONNCFG=<interval_second>,<repeat_count>[,<reconnect_now>]

**响应：**

::

    OK

参数
""""""""

-  **<interval_second>**: Wi-Fi重新连接的时间间隔。单位：秒。默认值：0。最大值：7200。

   -  0: 站点断开连接后不会重新连接到AP。
   -  [1,7200]: 站点断开连接后将按指定间隔重新连接到AP。

-  **<repeat_count>**: 设备尝试重新连接到AP的次数。此参数仅在参数``<interval_second>``不为0时生效。默认值：0。最大值：1000。

   -  0: 站点将始终尝试重新连接到AP。
   -  [1,1000]: 站点将尝试重新连接到AP指定的次数。

-  **<reconnect_now>** 控制设置完成后是否主动启动重连流程。STA 已关联 AP 时会保留当前连接，包括仍在等待 IPv4 地址的情况。

   -  ``0`` 为默认值，应用配置时不主动启动重连。
   -  ``1`` 在 STA 已断开且有 AP 连接配置时启动重连。等待设定的间隔后先尝试连接一次。后续重试次数由 ``<repeat_count>`` 决定。此时 ``<interval_second>`` 必须大于 0。

示例
""""""""

::

    // 站点以1秒的间隔尝试重新连接AP，共100次。
    AT+CWRECONNCFG=1,100

    // 站点断开连接后不会重新连接到AP。
    AT+CWRECONNCFG=0,0

    // 先尝试连接一次，失败后以 2 秒为间隔最多重试 50 次。
    AT+CWRECONNCFG=2,50,1

注意事项
""""""""

-  ``AT+SYSSTORE=1`` 时保存重连间隔和次数。``<reconnect_now>`` 仅对本次设置生效。
-  此命令的参数``<interval_second>``与命令AT+CWJAP的参数``[<reconn_interval>]``相同。
-  此命令适用于被动断开AP连接、Wi-Fi模式切换和上电后Wi-Fi自动连接的场景。

AT+CWLAPOPT
^^^^^^^^^^^
功能：设置AT+CWLAP命令的配置。

查询命令
""""""""

::

    AT+CWLAPOPT?

    +CWLAPOPT:<sort_enable>,<print_mask>,<rssi_filter>,<authmode_mask>,<max_count>
    OK

设置命令
""""""""

**命令：**

::

    AT+CWLAPOPT=[<sort_enable>][,<print_mask>][,<rssi_filter>][,<authmode_mask>][,<max_count>]

**响应：**

::

    OK

或

::

    ERROR

参数
""""""""

-  **<sort_enable>** 为保留参数，取值为 ``0`` 或 ``1``，默认值为 ``0``。扫描结果始终按 RSSI 降序排列。
-  **<print_mask>** 决定扫描结果显示哪些字段。范围为 ``0`` 到 ``0x7FF``，默认值为 ``0x7FF``。设为 ``0`` 时，每个符合筛选条件的 AP 输出一行 ``+CWLAP:()``。

   -  位0: 决定是否显示<ecn>。
   -  位1: 决定是否显示<ssid>。
   -  位2: 决定是否显示<rssi>。
   -  位3: 决定是否显示<mac>。
   -  位4: 决定是否显示<channel>。
   -  位5: 决定是否显示<freq_offset>。
   -  位6: 决定是否显示<freqcal_val>。
   -  位7: 决定是否显示<pairwise_cipher>。
   -  位8: 决定是否显示<group_cipher>。
   -  位9: 决定是否显示<wifi_protocol>。
   -  位10: 决定是否显示<wps>。

-  **<rssi_filter>** 是结果中 AP 的最低 RSSI，单位为 dBm。范围为 ``-100`` 到 ``40``，默认值为 ``-100``。
-  **<authmode_mask>** 用于筛选 AP 认证模式。位 0～15 对应 ``AT+CWLAP`` 响应中相同编号的 ``<ecn>``。取值范围为 ``0``～``0xFFFF``，上电默认值为 ``0xFFFF``。

   -  设置命令省略第四项时，掩码设为 ``0x3FFFF``。
   -  第四项留空且带有第五项时，保留当前掩码。第四项留空且为最后一项时返回 ``ERROR``。

-  **<max_count>** 限制最多输出的 AP 数量，范围为 ``1`` 到 ``50``，上电默认值为 ``50``。省略或留空时沿用当前值。

整数支持十进制和以 ``0x`` 开头的十六进制。前三项省略或留空时使用各自默认值。``AT+CWLAPOPT=`` 等同于省略所有参数。扫描选项在重启后恢复默认值。

示例
""""""""

::

    // 使用默认扫描顺序，仅显示前五个字段。
    AT+CWLAPOPT=,0x1F
    AT+CWLAP

    // 仅显示认证模式为OPEN的AP
    AT+CWLAPOPT=1,31,-100,1
    AT+CWLAP

AT+CWLAP
^^^^^^^^
功能：列出可用AP。

设置命令
""""""""

**功能：**

查询具有指定参数（如SSID、MAC地址或信道）的AP。

**命令：**

::

    AT+CWLAP=[<"ssid">][,<"mac">][,<channel>][,<scan_type>][,<scan_time_min>][,<scan_time_max>][,<2ghz_channel_bitmap>][,<5ghz_channel_bitmap>]

执行命令
""""""""

**功能：**

列出所有可用AP。

**命令：**

::

    AT+CWLAP

**响应：**

::

    +CWLAP:(<ecn>,<"ssid">,<rssi>,<"mac">,<channel>,<freq_offset>,<freqcal_val>,<pairwise_cipher>,<group_cipher>,<wifi_protocol>,<wps>)

    OK

参数
""""""""

-  **<ecn>**: 加密方式。

   -  0: OPEN
   -  1: WEP
   -  2: WPA_PSK
   -  3: WPA2_PSK
   -  4: WPA_WPA2_PSK
   -  5: WPA2_ENTERPRISE
   -  6: WPA3_PSK
   -  7: WPA2_WPA3_PSK
   -  8: WAPI_PSK
   -  9: OWE
   -  10: WPA3_ENT_192
   -  11: WPA3_EXT_PSK
   -  12: WPA3_EXT_PSK_MIXED_MODE
   -  13: DPP
   -  14: WPA3_ENTERPRISE
   -  15: WPA2_WPA3_ENTERPRISE

-  **<scan_type>**: Wi-Fi扫描类型：

   -  0: 主动扫描
   -  1: 被动扫描

-  **<ssid>**: 表示AP的SSID的字符串参数。
-  **<rssi>**: 信号强度。
-  **<mac>**: 表示AP的MAC地址的字符串参数。
-  **<channel>** 指定单个信道。非零时优先于两个信道位图。
-  **<scan_time_min>** 指定主动扫描每个信道的最短时长，范围为 0～1500 毫秒。被动扫描校验范围后忽略此参数。
-  **<scan_time_max>** 指定每个信道的最长扫描时长，范围为 0～1500 毫秒。省略或填 ``0`` 时使用默认时长，主动扫描为 120 毫秒，被动扫描为 360 毫秒。主动扫描显式传入本项时，其取值须大于或等于 ``<scan_time_min>``。
-  **<2ghz_channel_bitmap>** 选择 2.4 GHz 信道，位 1～14 对应信道 1～14。
-  **<5ghz_channel_bitmap>** 选择 5 GHz 信道。位 1～28 依次对应信道 36、40、44、48、52、56、60、64、100、104、108、112、116、120、124、128、132、136、140、144、149、153、157、161、165、169、173、177。
-  **<freq_offset>** 为保留项，输出 ``-1``。
-  **<freqcal_val>** 为保留项，输出 ``-1``。
-  **<pairwise_cipher>**: 成对密码类型。

   -  0: None
   -  1: WEP40
   -  2: WEP104
   -  3: TKIP
   -  4: CCMP
   -  5: TKIP和CCMP
   -  6: AES-CMAC-128
   -  7: SMS4
   -  8: GCMP
   -  9: GCMP-256
   -  10: AES-GMAC-128
   -  11: AES-GMAC-256
   -  12: Unknown

-  **<group_cipher>** 使用与 ``<pairwise_cipher>`` 相同的枚举值。扫描无法识别组密码时输出 ``12``。
-  **<wifi_protocol>** 的各位表示扫描记录识别到的协议。

   -  位0: 标识是否启用802.11b模式
   -  位1: 标识是否启用802.11g模式
   -  位2: 标识是否启用802.11n模式
   -  位3: 802.11 LR，固定为 ``0``。
   -  位4: 802.11ax
   -  位5: 802.11a
   -  位6: 802.11ac

-  **<wps>**: WPS标志。

   - 0: WPS禁用
   - 1: WPS启用

整数参数支持十进制和以 ``0x`` 开头的十六进制。可用空字段跳过可选参数，两个位图均省略或为 ``0`` 时扫描全部可用信道。``AT+CWLAP=`` 使用默认扫描参数。

支持在 Station 或 Station+SoftAP 模式下扫描。可用信道由芯片和当前国家码决定。主动扫描使用固定的单信道扫描时长，``<scan_time_min>`` 须为 ``0`` 或等于实际采用的 ``<scan_time_max>``。违反此条件或在不支持 5 GHz 的芯片上请求扫描 5 GHz 时，返回 ``ERROR``。

示例
""""""""

::

    AT+CWLAP="Wi-Fi","ca:d7:19:d8:a6:44",6,0,0,400

    // 搜索指定SSID的AP:
    AT+CWLAP="Wi-Fi"

    // 只扫描 2.4 GHz 信道 1 和 6
    AT+CWLAP=,,,,,,0x42

AT+CWQAP
^^^^^^^^
功能：断开与AP的连接。

执行命令
""""""""

**命令：**

::

    AT+CWQAP

**响应：**

::

    OK


设置命令
""""""""

**命令：**

::

    AT+CWQAP=<restore>

**响应：**

::

    OK


参数
""""""""

-  **<restore>**: 是否删除 Flash 中保存的普通 STA 连接配置。

   -  0: 与无参执行命令相同，断开连接并保留保存的配置。
   -  1: 删除保存的配置后断开连接。

AT+CWCREDADD
^^^^^^^^^^^^
功能：添加 Wi-Fi 凭据到凭据存储。

设置命令
""""""""

**功能：**

添加指定 SSID 和密码到凭据存储。

**命令：**

::

    AT+CWCREDADD=<ssid>,<pwd>

**响应：**

::

    OK

或

::

    ERROR

参数
""""""""

-  **<ssid>**: 目标 AP 的 SSID，最大长度 32 字节 ASCII。若 SSID 中包含 ``,``, ``"`` 或 ``\\`` 等特殊字符，需要使用转义字符。
-  **<pwd>**: 密码，长度范围：8 ~ 63 字节 ASCII。

注意事项
""""""""

-  AT+SYSSTORE=1 时，凭据保存到 flash；否则仅保存在 RAM 中，重启后丢失。
-  最多可保存 5 组凭据。
-  如果 SSID 已存在，则更新对应密码。
-  当前仓库的 ``at_utils_crypto`` 实现为透传，不执行实际 AES 加密。

示例
""""""""

::

    // 添加 AP "MyWiFi" 的凭据
    AT+CWCREDADD="MyWiFi","12345678"

    // 添加包含特殊字符的 SSID
    AT+CWCREDADD="My\,WiFi","password123"


AT+CWCREDDEL
^^^^^^^^^^^^
功能：从凭据存储中删除 Wi-Fi 凭据。

设置命令
""""""""

**功能：**

删除指定 SSID 对应的 Wi-Fi 凭据。

**命令：**

::

    AT+CWCREDDEL=<ssid>

**响应：**

::

    OK

或

::

    ERROR

参数
""""""""

-  **<ssid>**: 要删除的凭据对应的 SSID。

注意事项
""""""""

-  该凭据会从内存缓存中删除。
-  如果该凭据已保存到 flash，也会同时从 flash 中删除。
-  如果指定 SSID 不存在，则返回 ERROR。

示例
""""""""

::

    AT+CWCREDDEL="MyWiFi"


AT+CWCRED
^^^^^^^^^
功能：查询已存储的 Wi-Fi 凭据。

查询命令
""""""""

**功能：**

列出当前凭据存储中的所有 Wi-Fi 凭据。

**命令：**

::

    AT+CWCRED?

**响应：**

::

    +CWCRED:"<ssid1>"
    +CWCRED:"<ssid2>"
    ...

    OK

或

::

    OK

参数
""""""""

-  **<ssid>**: 已存储凭据的 SSID。

注意事项
""""""""

-  该命令只列出当前内存中的凭据。
-  AT+SYSSTORE=1 时添加的凭据会持久保存到 flash，重启后仍可加载。
-  AT+SYSSTORE=0 时添加的凭据仅保存在 RAM 中，重启后丢失。
-  输出不区分持久凭据和临时凭据。

示例
""""""""

::

    AT+CWCRED?
    +CWCRED:"MyHomeWiFi"
    +CWCRED:"OfficeWiFi"
    +CWCRED:"GuestWiFi"

    OK


AT+CWJAPS
^^^^^^^^^
功能：使用已存储的 Wi-Fi 凭据连接 AP。

设置命令
""""""""

**功能：**

使用凭据存储中指定 SSID 对应的密码连接 AP。

**命令：**

::

    AT+CWJAPS=<ssid>

**响应：**

::

    +CW:CONNECTED
    +CW:GOTIP

    OK

或

::

    +CW:CONNECTING

    OK

    +CW:ERROR,<reason_code>

或

::

    ERROR

参数
""""""""

-  **<ssid>**: 目标 AP 的 SSID，必须已通过 AT+CWCREDADD 预先保存。
-  **<reason_code>**: 含义同 AT+CWJAP 的错误原因码。

注意事项
""""""""

-  使用前需要启用 Station 模式（AT+CWMODE=1 或 3）。
-  SSID 必须已通过 AT+CWCREDADD 添加到凭据存储。
-  当前仓库的 ``at_utils_crypto`` 实现为透传，读取凭据时不会进行实际解密。
-  该命令不会修改 AT+SYSSTORE 配置，只使用已有凭据。

示例
""""""""

::

    // 先添加凭据
    AT+CWCREDADD="MyWiFi","12345678"

    // 再使用已保存的凭据连接
    AT+CWJAPS="MyWiFi"


AT+CWSAP
^^^^^^^^
功能：查询/设置SoftAP的配置。

查询命令
""""""""

**功能：**

查询SoftAP的配置参数。

**命令：**

::

    AT+CWSAP?

**响应：**

::

    +CWSAP:<"ssid">,<"pwd">,<channel>,<ecn>,<max conn>,<ssid hidden>

    OK

设置命令
""""""""

**功能：**

设置SoftAP的配置。

**命令：**

::

    AT+CWSAP=<"ssid">,<"pwd">,<chl>,<ecn>[,<max conn>][,<ssid hidden>]

**响应：**

::

    OK

参数
""""""""

-  **<ssid>**: AP 的 SSID，长度为 1～32 字节。
-  **<pwd>**: 加密热点的密码字段可输入 8～64 字节。FHOST 的 WPA/WPA2 口令支持 8～63 字节。开放热点可填 ``""`` 或留空此字段。
-  **<channel>** 表示 SoftAP 信道。可用信道由设备和国家码决定。BL618DG 的 FHOST 固件支持在允许的 5 GHz 信道上启动 SoftAP。
-  **<ecn>**: 加密方式；不支持WEP。

   -  0: OPEN
   -  2: WPA_PSK
   -  3: WPA2_PSK
   -  4: WPA_WPA2_PSK
   -  6: WPA3_PSK
   -  7: WPA2_WPA3_PSK

-  **[<max conn>]** 表示 SoftAP 允许连接的最大站点数，范围为 1 到设备支持的上限，省略时取上限。
-  **[<ssid hidden>]**:

   -  0: 广播SSID（默认）。
   -  1: 不广播SSID。

注意事项
""""""""

-  此命令仅在 ``AT+CWMODE=2`` 或 ``AT+CWMODE=3`` 时生效。设置成功后，若 ``AT+SYSSTORE=1``，配置将保存到 Flash。
-  Wi-Fi 4 和 WL80211 固件仅支持认证模式 0 和 3。WL80211 仅支持广播 SSID。设置设备不支持的值时返回 ``ERROR``，SoftAP 保持原配置。
-  查询返回密码明文，开放热点返回 ``""``。热点运行时优先返回实际工作信道，AP+STA 模式下该信道随已连接的 STA 工作信道变化。
-  更新运行中的热点会重启 SoftAP，已连接的客户端会断开。

AT+CWLIF
^^^^^^^^
功能：获取连接到SoftAP的站点的IP地址。

执行命令
""""""""

**命令：**

::

    AT+CWLIF

**响应：**

::

    +CWLIF:<ip addr>,<mac>

    OK

参数
""""""""

-  **<ip addr>**: 连接到SoftAP的站点的IP地址。
-  **<mac>**: 连接到SoftAP的站点的MAC地址。

注意事项
""""""""

-  此命令无法获取静态IP。仅在SoftAP和连接的站点均启用DHCP时生效。

AT+CWQIF
^^^^^^^^
功能：从SoftAP断开站点连接。

执行命令
""""""""

**功能：**

断开所有连接到SoftAP的站点。

**命令：**

::

    AT+CWQIF

**响应：**

::

    OK

设置命令
""""""""

**功能：**

从SoftAP断开指定站点。

**命令：**

::

    AT+CWQIF=<mac>

示例
""""""""

::

    AT+CWQIF="18:b9:05:ed:59:cc"

**响应：**

::

    OK

参数
""""""""

-  **<mac>**: 要断开连接的站点的MAC地址。

AT+CWDHCP
^^^^^^^^^
功能：启用/禁用DHCP。

查询命令
""""""""

**命令：**

::

    AT+CWDHCP?

**响应：**

::

    +CWDHCP:<state>

    OK

设置命令
""""""""

**功能：**

启用/禁用DHCP。

**命令：**

::

    AT+CWDHCP=<operate>,<mode>

**响应：**

::

    OK

参数
""""""""

-  **<operate>**:

   -  0: 禁用
   -  1: 启用

-  **<mode>**: 位掩码，取值为 1～7。设置只涉及所选接口。

   -  位0: 站点DHCP
   -  位1: SoftAP DHCP
   -  位2: Ethernet DHCP。包含此位的设置返回 ``ERROR``，查询时此位为 ``0``。

-  **<state>**: DHCP状态

   - 位0:

     - 0: 站点DHCP已禁用。
     - 1: 站点DHCP已启用。

   - 位1:

     - 0: SoftAP DHCP已禁用。
     - 1: SoftAP DHCP已启用。

注意事项
""""""""
-  如果AT+SYSSTORE=1，配置更改将保存在非易失存储区域；保存失败返回ERROR。
-  Station DHCP与AT+CIPSTA设置的静态IP互斥，最后一次配置生效。
-  SoftAP DHCP控制地址分配服务，不修改SoftAP自身的IP地址。
-  FHOST支持已连接Station的DHCP客户端启停；未连接时，配置在后续连接时生效。
-  WiFi4和WL80211仅支持未连接Station时修改DHCP配置；连接中改变其状态返回ERROR。
-  SoftAP运行时立即切换DHCP服务；未启动时，配置在后续启动时生效。

示例
""""""""

::

    // 启用站点DHCP。如果上次DHCP模式为2，当前DHCP模式将为3。
    AT+CWDHCP=1,1

    // 禁用SoftAP DHCP。如果上次DHCP模式为3，当前DHCP模式将为1。
    AT+CWDHCP=0,2


AT+CWDHCPS
^^^^^^^^^^
功能：查询/设置SoftAP DHCP服务器分配的IP地址。

查询命令
""""""""

**命令：**

::

    AT+CWDHCPS?

**响应：**

::

    +CWDHCPS:<lease time>,<start IP>,<end IP>

    OK

设置命令
""""""""

**功能：**

设置SoftAP DHCP服务器的IP地址范围。

**命令：**

::

    AT+CWDHCPS=0
    AT+CWDHCPS=1,<lease time>,<"start IP">,<"end IP">

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   -  1: 自定义DHCP服务器配置，必须提供以下全部参数。
   -  0: 恢复默认租约时间和IP地址范围，不带其他参数。此操作不关闭DHCP服务器。

-  **<lease time>** 表示租约时间配置，范围为 1～2880 分钟，默认值为 120 分钟。此项可设置和查询，实际租约使用 DHCP 服务器的默认值。
-  **<start IP>**: 可从SoftAP DHCP服务器获取的IP地址范围起始IP。
-  **<end IP>**: 可从SoftAP DHCP服务器获取的IP地址范围结束IP。

注意事项
""""""""

-  如果AT+SYSSTORE=1，配置更改将保存在非易失存储中。
-  自定义配置要求处于SoftAP或Station+SoftAP模式。DHCP服务器关闭时可保存配置，重新开启后使用；本命令不改变DHCP开关状态，开关由AT+CWDHCP控制。
-  DHCP服务器关闭时，查询返回FAIL；其他情况下返回已配置的租约时间和地址范围，IP地址不带引号。
-  仅支持 255.255.255.0（/24）子网。地址池须位于 SoftAP 所在子网，排除网络地址、广播地址和 SoftAP 地址。起始地址小于结束地址，起始地址的末字节须大于 1，地址总数最多为 100。
-  默认地址池根据 SoftAP 地址生成。SoftAP 地址为 ``192.168.4.1`` 时，默认范围为 ``192.168.4.2`` 到 ``192.168.4.101``。
-  ``AT+CIPAP`` 修改 /24 地址后，原地址池超出新子网或包含新 SoftAP 地址时，设备重新生成默认地址池。
-  ``OK`` 表示已接受配置。参数解析错误返回 ``ERROR``，地址池校验失败返回 ``FAIL``。

示例
""""""""

::

    AT+CWDHCPS=1,3,"192.168.4.10","192.168.4.15"

    AT+CWDHCPS=0 // 禁用设置并使用默认IP地址范围。

AT+CWAUTOCONN
^^^^^^^^^^^^^
功能：上电时自动连接到AP

设置命令
""""""""

**命令：**

::

    AT+CWAUTOCONN=<enable>

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   -  1: 启用上电自动连接AP（默认）。
   -  0: 禁用上电自动连接AP。

注意事项
""""""""

-  启用配置存储时，此设置会持久保存，不受AT+SYSSTORE影响。

示例
""""""""

::

    AT+CWAUTOCONN=1

AT+CIPSTAMAC
^^^^^^^^^^^^
功能：查询/设置BL61x站点的MAC地址

查询命令
""""""""

**功能：**

查询站点的MAC地址。

**命令：**

::

    AT+CIPSTAMAC?

**响应：**

::

    +CIPSTAMAC:<"mac">

    OK

设置命令
""""""""

**功能：**

设置站点的MAC地址。

**命令：**

::

    AT+CIPSTAMAC=<"mac">

**响应：**

::

    OK

参数
""""""""

-  **<mac>**: 表示站点MAC地址的字符串参数。

注意事项
""""""""

-  如果AT+SYSSTORE=1，配置更改将保存在easyflash区域。
-  站点和SoftAP的MAC地址独立设置，不能设置为相同地址。
-  MAC地址的第0位不能为1。例如，MAC地址可以是"1a:…"，但不能是"15:…"。
-  FF:FF:FF:FF:FF:FF和00:00:00:00:00:00是无效MAC地址，无法设置。

示例
""""""""

::

    AT+CIPSTAMAC="1a:fe:35:98:d3:7b"

AT+CIPAPMAC
^^^^^^^^^^^
功能：查询/设置SoftAP的MAC地址

查询命令
""""""""
**功能：**

查询SoftAP的MAC地址。

**命令：**

::

    AT+CIPAPMAC?

**响应：**

::

    +CIPAPMAC:<"mac">

    OK

设置命令
""""""""

**功能：**

设置SoftAP的MAC地址。

**命令：**

::

    AT+CIPAPMAC=<"mac">

**响应：**

::

    OK

参数
""""""""

-  **<mac>**: 表示SoftAP MAC地址的字符串参数。

注意事项
""""""""

-  如果AT+SYSSTORE=1，配置更改将保存在easyflash区域。
-  站点和SoftAP的MAC地址独立设置，不能设置为相同地址。
-  MAC地址的第0位不能为1。例如，MAC地址可以是"18:…"，但不能是"15:…"。
-  FF:FF:FF:FF:FF:FF和00:00:00:00:00:00是无效MAC地址，无法设置。

示例
""""""""

::

    AT+CIPAPMAC="18:fe:35:98:d3:7b"

AT+CIPSTA
^^^^^^^^^
功能：查询/设置站点的IP地址

查询命令
""""""""

**功能：**

查询站点的IP地址。

**命令：**

::

    AT+CIPSTA?

**响应：**

::

    +CIPSTA:ip:<"ip">
    +CIPSTA:gateway:<"gateway">
    +CIPSTA:netmask:<"netmask">
    +CIPSTA:ip6ll:<"ipv6 addr">
    +CIPSTA:ip6gl:<"ipv6 addr">
    OK

设置命令
""""""""

**功能：**

设置站点的IPv4地址。

**命令：**

::

    AT+CIPSTA=<"ip">[,<"gateway">[,<"netmask">]]

**响应：**

::

    OK

参数
""""""""

-  **<\"ip\">**: 表示站点IPv4地址的字符串参数。
-  **<\"gateway\">**: 网关。省略时取所设IP地址的前三段，末段为1。
-  **<\"netmask\">**: 子网掩码。省略或设为0.0.0.0时使用255.255.255.0。
-  **<”ipv6 addr”>**: 表示BFLB站点IPv6地址的字符串参数。

注意事项
""""""""

-  查询命令仅在站点连接到AP或配置静态IP地址后可查询IP地址。
-  地址须为四段十进制IPv4格式，各段范围为0～255，多位数字不得以0开头；IP和显式指定的网关不能为0.0.0.0或255.255.255.255。
-  参数必须按顺序提供，不支持空参数或第4个DNS参数；DNS通过AT+CIPDNS设置。
-  查询不输出DNS；启用IPv6且网卡已启动时，仅输出有效首选的链路本地地址和首个全局地址。
-  如果AT+SYSSTORE=1，IP配置和DHCP状态将持久保存，重启后恢复。
-  此设置命令与设置DHCP的命令（如AT+CWDHCP）相关联：

   -  启用静态IP地址时，DHCP将被禁用；
   -  启用DHCP时，静态IP地址将被禁用；
   -  最后一次配置将覆盖前一次配置。

示例
""""""""

::

    AT+CIPSTA="192.168.6.100","192.168.6.1","255.255.255.0"

AT+CIPAP
^^^^^^^^
功能：查询/设置SoftAP的IP地址

查询命令
""""""""

**功能：**

查询SoftAP的IP地址。

**命令：**

::

    AT+CIPAP?

**响应：**

::

    +CIPAP:ip:<"ip">
    +CIPAP:gateway:<"gateway">
    +CIPAP:netmask:<"netmask">
    +CIPAP:ip6ll:<"ipv6 addr">
    +CIPAP:ip6gl:<"ipv6 addr">

    OK

设置命令
""""""""

**功能：**

设置SoftAP的IPv4地址。

**命令：**

::

    AT+CIPAP=<"ip">[,<"gateway">[,<"netmask">]]

**响应：**

::

    OK

参数
""""""""

-  **<"ip\">**: 表示SoftAP IPv4地址的字符串参数。
-  **<\"gateway\">**: 网关。
-  **<\"netmask\">**: 子网掩码。

注意事项
""""""""

-  如果AT+SYSSTORE=1，配置更改将掉电保存。
-  参数须连续提供，不支持中间空位。省略gateway时，使用ip的前三段并将末段设为1；省略netmask或设置为0.0.0.0时，使用255.255.255.0。
-  地址必须为四段十进制，每段为0至255，不允许多位前导零。ip和gateway不能为0.0.0.0或255.255.255.255。
-  SoftAP运行时，新地址立即生效，无须重启SoftAP；未运行时，配置用于下次启动。
-  更新地址时临时停止DHCP服务器，完成后按原配置恢复；已关闭的DHCP服务器保持关闭。
-  新掩码为/24时，原DHCP地址池若不属于新网段或包含新的SoftAP地址，则重新生成默认地址池；否则保留原范围。租约时间不变，AT+SYSSTORE=1时一并保存地址池。SoftAP未运行或DHCP关闭时也会更新待用配置。
-  查询运行中的SoftAP时返回网卡的实际地址，否则返回已配置的地址。启用IPv6后，仅在相应地址可用时返回ip6ll和ip6gl。

示例
""""""""

::

    AT+CIPAP="192.168.5.1","192.168.5.1","255.255.255.0"

AT+CWHOSTNAME
^^^^^^^^^^^^^
功能：查询/设置站点的主机名

查询命令
""""""""

**功能：**

查询站点的主机名。

**命令：**

::

    AT+CWHOSTNAME?

**响应：**

::

    +CWHOSTNAME:<hostname>

    OK

设置命令
""""""""

**功能：**

设置站点的主机名。

**命令：**

::

    AT+CWHOSTNAME=<hostname>

**响应：**

::

    OK

若未启用站点模式，命令将返回：

::

    ERROR

参数
""""""""

-  **<hostname>**: 站点的主机名，最大长度32字节。

注意事项
""""""""

-  配置更改不保存到闪存。

示例
""""""""

::

    AT+CWMODE=3
    AT+CWHOSTNAME="my_test"

AT+CWCOUNTRY
^^^^^^^^^^^^
功能：查询/设置Wi-Fi国家代码

查询命令
""""""""

**功能：**

查询Wi-Fi国家代码信息。

**命令：**

::

    AT+CWCOUNTRY?

**响应：**

::

    +CWCOUNTRY:<country_policy>,<"country_code">,<start_channel>,<total_channel_count>

    OK

设置命令
""""""""

**功能：**

设置Wi-Fi国家代码信息。

**命令：**

::

    AT+CWCOUNTRY=<country_policy>,<"country_code">,<start_channel>,<total_channel_count>

**响应：**

::

    OK

参数
""""""""

-  **<country_policy>**:

   -  0: 国家代码将与设备连接的AP所在国家代码一致。
   -  1: 始终使用本命令设置的国家代码和信道范围。

-  **<country_code>**: 国家代码，长度为2或3个字符，使用前两个字符，不区分大小写。
-  **<start_channel>**: 起始信道，范围为1～14。
-  **<total_channel_count>**: 连续信道数量，至少为1，且结束信道（起始信道 + 信道数量 - 1）不能超过14。

注意事项
""""""""

-  配置更改不保存到闪存。
-  查询返回当前生效的国家代码和信道范围。
-  自动策略根据AP国家代码选择本地信道配置，不采用AP宣告的自定义信道范围。
-  非预定义国家代码最多支持5项临时配置。
-  使用 FHOST 的 Wi-Fi 6 设备按已支持的国家码选择已有信道配置。起始信道和信道数量仅用于注册新国家码时设置 2.4 GHz 范围。该命令未提供新国家码的 5 GHz 信道列表。

示例
""""""""

::

    AT+CWMODE=3
    AT+CWCOUNTRY=1,"CN",1,13


AT+CWMONITOR
^^^^^^^^^^^^
功能：设置WiFi进入监控模式

设置命令
""""""""

**功能：**

设置WiFi进入监控模式。

**命令：**

::

    AT+ CWMONITOR=<enable>,<channel>,[<min_pkg_len>],[<max_pkg_len>]

**响应：**

::

    OK

    +CWMONITOR,<channel>,<pkg_len>:<data>
    ...

参数
""""""""

-  **<enable>**:

   -  0: 停止监控模式。
   -  1: 设置WiFi进入监控模式。

-  **<channel>**: 需要监控的信道。
-  **<min_pkg_len>**: 过滤接收的最小数据包长度。
-  **<max_pkg_len>**: 过滤接收的最大数据包长度。
-  **<pkg_len>**: 接收的数据包长度。
-  **<data>**: 接收的原始数据包，以十六进制格式显示。


注意事项
""""""""

-  监控的信道需在通过`AT+CWCOUNTRY`_设置的信道范围内。

示例
""""""""

::

    AT+CWMONITOR=1,6

    OK

    +CWMONITOR,6,177:xxxxxxxxxxxxxx
    ...

AT+CWSTAPROTO
^^^^^^^^^^^^^
功能：查询/设置站点模式的802.11 b/g/n/ax协议标准

查询命令
""""""""

**功能：**

查询站点模式的802.11 b/g/n/ax协议标准。

**命令：**

::

    AT+CWSTAPROTO?

**响应：**

::

    +CWSTAPROTO:<protocol>

    OK

设置命令
""""""""

**功能：**

设置站点模式的802.11 b/g/n/ax协议标准。

**命令：**

::

    AT+CWSTAPROTO=<protocol>

**响应：**

::

    OK

参数
""""""""

-  **<protocol>** 为 2.4 GHz 协议位图。

   - 位0: 802.11b协议标准。

   - 位1: 802.11g协议标准。

   - 位2: 802.11n协议标准。

   - 位3: 802.11 LR。置位时返回 ``ERROR``。

   - 位4: 802.11ax协议标准。

注意事项
""""""""

-  设置成功后，协议在下一次连接时生效。

-  默认情况下，BFLB的PHY模式为802.11bgn/ax模式。

示例
""""""""

::

    AT+CWSTAPROTO=1

    OK

    AT+CWMODE=1

    OK

    AT+CWJAP="SSID","12345678"

    ...


AT+CWAPPROTO
^^^^^^^^^^^^
查询/设置SoftAP模式的802.11 b/g/n/ax协议标准


查询命令
""""""""

**功能：**

查询SoftAP模式的802.11 b/g/n/ax协议标准。

**命令：**

::

    AT+CWAPPROTO?

**响应：**

::

    +CWAPPROTO:<protocol>

    OK

设置命令
""""""""

**功能：**

设置SoftAP模式的802.11 b/g/n/ax协议标准。

**命令：**

::

    AT+CWAPPROTO=<protocol>

**响应：**

::

    OK

参数
""""""""

-  **<protocol>** 为 2.4 GHz 协议位图。

   - 位0: 802.11b协议标准。

   - 位1: 802.11g协议标准。

   - 位2: 802.11n协议标准。

   - 位3: 802.11 LR。置位时返回 ``ERROR``。

   - 位4: 802.11ax协议标准。


注意事项
""""""""

-  仅在下一次连接时生效。

-  默认情况下，BFLB的PHY模式为802.11bgn/ax模式。

示例
""""""""

::

    AT+CWAPPROTO=1

    OK

    AT+CWMODE=2

    OK

    AT+CWSAP="AP_SSID","12345678",1,3,10,0

    ...


AT+CWBANDWIDTH
^^^^^^^^^^^^^^
查询/设置SoftAP带宽。

查询命令
""""""""

::

    AT+CWBANDWIDTH?

**响应：**

::

    +CWBANDWIDTH:1,<bandwidth_2ghz>,<bandwidth_5ghz>

    OK

设置命令
""""""""

::

    AT+CWBANDWIDTH=<netif>,<bandwidth_2ghz>[,<bandwidth_5ghz>]

**响应：**

::

    OK

参数
""""""""

- **<netif>** 选择 0（Station）或 1（SoftAP）。设置 Station 带宽时返回 ``ERROR``。
- **<bandwidth_2ghz>**、**<bandwidth_5ghz>**：对应频段的带宽配置。

  - 0：设置时保持当前配置；查询时表示该频段不支持。
  - 1：20 MHz。
  - 2：40 MHz。

注意事项
""""""""

- 此命令需要启用完整 Wi-Fi 指令。查询返回 SoftAP 的配置带宽。设置非零带宽前，需启用 SoftAP 功能并切换到 SoftAP 或 Station+SoftAP 模式。
- FHOST 默认使用支持的最大带宽，最高为 40 MHz。BL616/BL618 支持 2.4 GHz 的 20 MHz 和 40 MHz。Wi-Fi 4 和 WL80211 固件仅支持 2.4 GHz 的 20 MHz。不支持的频段须填 ``0``。
- 设置 40 MHz 前，固件需在 Wi-Fi 启动时启用 HT40。启用完整 Wi-Fi 指令和 SoftAP 功能的 FHOST UART Wi-Fi 示例已配置 HT40。
- 修改运行中的 SoftAP 带宽会重启 SoftAP，客户端需重新连接。
- 启用配置存储且 ``AT+SYSSTORE=1`` 时保存到系统配置，重启后恢复；恢复出厂设置会清除此配置。

示例
""""""""

::

    AT+CWMODE=2
    OK

    AT+CWBANDWIDTH=1,2
    OK

    AT+CWBANDWIDTH?
    +CWBANDWIDTH:1,2,0
    OK


AT+CWCONFIG
^^^^^^^^^^^
查询/设置Wi-Fi非活动时间和监听间隔。

查询命令
""""""""

**命令：**

::

    AT+CWCONFIG?

**响应：**

::

    +CWCONFIG:<ap_inactive_time>,<sta_inactive_time>,<listen_interval>

    OK

设置命令
""""""""

**命令：**

::

    AT+CWCONFIG=[<ap_inactive_time>][,<sta_inactive_time>][,<listen_interval>]

**响应：**

::

    OK

参数
""""""""

- **<ap_inactive_time>** 表示 SoftAP 客户端非活动超时，范围为 10～3600 秒，默认值为 300 秒。启用 SoftAP 功能的 FHOST 固件支持此项，其他固件查询返回 ``0``、设置返回 ``ERROR``。
- **<sta_inactive_time>** 表示 Station 未收到路由器信标的超时配置，范围为 3～600 秒，默认值为 6 秒。此项可设置和查询，实际断开时间使用设备默认值。
- **<listen_interval>** 表示 Station 的监听间隔，以路由器的信标周期为单位，默认值为 3。Wi-Fi 4 和 WL80211 支持 1～100，FHOST 支持 1～20。

注意事项
""""""""

- 需要启用完整 Wi-Fi 指令。设置监听间隔还需启用 Station 功能。
- 留空的参数保持原值。设置超出设备支持范围的值时，整条命令返回 ``ERROR``。
- 修改运行中的 SoftAP 客户端超时会重启 SoftAP，客户端需重新连接。
- 监听间隔在下一次 Station 连接时生效。``AT+CWJAP`` 和 ``AT+CWJAPS`` 使用当前间隔。通过 ``AT+CWJAP`` 指定间隔时更新同一配置。
- 启用配置存储且 ``AT+SYSSTORE=1`` 时保存到系统配置，重启后恢复；恢复出厂设置会清除此配置。

示例
""""""""

::

    AT+CWCONFIG?
    +CWCONFIG:300,6,3
    OK

    AT+CWCONFIG=600,,5
    OK

    AT+CWCONFIG=,6
    OK


AT+WPS
^^^^^^^^
启用WPS功能

设置命令
""""""""

**功能：**

启用WPS功能。

**命令：**

::

    AT+WPS=1[,<auth floor>]
    AT+WPS=0

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   - 1: 启用使用PBC（按钮配置）模式的WPS（Wi-Fi保护设置）。

   - 0: 取消进行中的WPS配网，保留已建立的STA连接。

-  **<auth floor>**: 配网允许的最低认证模式。当前固件支持0～4。

   - 0: 开放认证（默认）。

   - 1: WEP认证。

   - 2: WPA PSK认证。

   - 3: WPA2 PSK认证。

   - 4: WPA/WPA2 PSK认证。

注意事项
""""""""

-  WPS只能在启用BFLB站点时使用。
-  WPS不支持WEP（有线等效隐私）加密。

示例
""""""""

::

    AT+CWMODE=1

    OK

    AT+WPS=1

    OK

    ...


AT+CWANTENABLE
^^^^^^^^^^^^^^
启用/禁用天线分集功能。

查询命令
""""""""

**功能：**

查询天线分集功能是否启用。
**命令：**

::

    AT+CWANTENABLE?

**响应：**

::

    +CWANTENABLE:<dynamic_enable>,<static_enable>,<pin>

    OK


设置命令
""""""""

**功能：**

启用天线分集功能。

**命令：**

::

    AT+CWANTENABLE=<dynamic_enable>,<static_enable>[,<pin>]

**响应：**

::

    OK

参数
""""""""

-  **<dynamic_enable>**:

   - 1: 启用动态天线分集功能。

   - 0: 禁用动态天线分集功能。

-  **<static_enable>**:

   - 1: 启用静态天线分集功能。

   - 0: 禁用静态天线分集功能。

-  **<pin>**: 引脚编号。

示例
""""""""

::

    AT+CWANTENABLE=1,1,0

    OK

    AT+RST

    OK

    AT+CWMODE=1

    OK

    AT+CWJAP="SSID","password"

    OK

    ...

注意事项
""""""""

-  此参数在重启后生效。


AT+CWANTNUM
^^^^^^^^^^^
获取当前设备的最大天线数量。

查询命令
""""""""

**功能：**

获取当前设备的最大天线数量。

**命令：**

::

    AT+CWANTNUM?

**响应：**

::

    +CWANTNUM:<numbers>

    OK



AT+CWANT
^^^^^^^^
设置/查询当前使用的天线。

查询命令
""""""""

**功能：**

查询当前使用的天线。

**命令：**

::

    AT+CWANT?

**响应：**

::

    +CWANT:<ant_id>

    OK


设置命令
""""""""

**功能：**

启用自动天线分集功能。

**命令：**

::

    AT+CWANT=<ant_id>

**响应：**

::

    OK

参数
""""""""

-  **<ant_id>**:

   - 天线编号ID。

示例
""""""""

::

    AT+CWANT=1

    OK

    AT+CWANT=0

    OK


AT+CWCOEXDUTY
^^^^^^^^^^^^^
功能：设置 Wi-Fi/BLE 共存占空比。

设置命令
""""""""

**功能：**

设置一个 TBTT 周期内 Wi-Fi 的工作时间，单位为毫秒。

**命令：**

::

    AT+CWCOEXDUTY=<active_ms>

**响应：**

::

    OK

参数
""""""""

-  **<active_ms>**: 一个 TBTT 周期（102.4 ms）内 Wi-Fi 的工作时间，范围：10 ~ 90。

   -  10: Wi-Fi 工作 10 ms，BLE 约 92 ms。
   -  50: Wi-Fi 工作 50 ms，BLE 约 52 ms。
   -  90: Wi-Fi 工作 90 ms，BLE 约 12 ms。

注意事项
""""""""

-  TBTT 周期固定为 102.4 ms（102400 us）。
-  该命令用于配置 Wi-Fi/BLE 共存使能后的时间片分配。
-  实际 Wi-Fi 占空比为 ``active_ms / 102.4``。
-  需要先通过 AT+CWCOEXEN=1 启用共存模式。
-  取值范围为 10 ~ 90 ms，以保证 Wi-Fi 和 BLE 都有可用时间片。

示例
""""""""

::

    // Wi-Fi 使用 50 ms，BLE 约使用 52 ms
    AT+CWCOEXDUTY=50

    OK

    // Wi-Fi 使用 80 ms，BLE 约使用 22 ms
    AT+CWCOEXDUTY=80

    OK


AT+CWCOEXEN
^^^^^^^^^^^
功能：启用/禁用 Wi-Fi/BLE 共存模式。

设置命令
""""""""

**功能：**

通过进入或退出 Wi-Fi 省电模式启用或禁用 Wi-Fi/BLE 共存。

**命令：**

::

    AT+CWCOEXEN=<enable>

**响应：**

::

    OK

参数
""""""""

-  **<enable>**:

   -  0: 禁用 Wi-Fi/BLE 共存模式，退出省电模式。
   -  1: 启用 Wi-Fi/BLE 共存模式，进入省电模式。

注意事项
""""""""

-  启用共存时会进入 Wi-Fi 省电模式，禁用共存时会退出 Wi-Fi 省电模式。
-  共存模式启用后，Wi-Fi 和 BLE 根据 AT+CWCOEXDUTY 配置的占空比共享 RF。
-  共存模式要求 Wi-Fi 工作在 Station 模式并已连接 AP。
-  为避免影响 Wi-Fi beacon 间隔，建议蓝牙连接间隔配置为非 100 ms 的整数倍。

示例
""""""""

::

    // 启用 Wi-Fi/BLE 共存
    AT+CWCOEXEN=1

    OK

    // 禁用 Wi-Fi/BLE 共存
    AT+CWCOEXEN=0

    OK


TCP/IP命令
----------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 25 75

   * - 指令
     - 描述
   * - `AT+CIPV6`_
     - 启用/禁用IPv6（互联网协议第6版）网络
   * - `AT+CIFSR`_
     - 获取本地IP地址和MAC地址
   * - `AT+CIPDOMAIN`_
     - 解析域名
   * - `AT+CIPDNS`_
     - 查询/设置DNS服务器信息
   * - `AT+MDNS`_
     - 启动/停止 mDNS 服务广播或查询局域网 mDNS 服务
   * - `AT+CIPSTATE`_
     - 获取TCP/UDP/SSL连接信息
   * - `AT+CIPRECVBUF`_
     - 查询/设置TCP/UDP/SSL接收缓冲区大小
   * - `AT+CIPSTART`_
     - 建立TCP连接、UDP传输或SSL连接
   * - `AT+CIPSTARTEX`_
     - 建立具有自动分配ID的TCP连接、UDP传输或SSL连接
   * - `AT+CIPTCPOPT`_
     - 查询/设置套接字选项
   * - `AT+CIPCLOSE`_
     - 关闭TCP/UDP/SSL连接
   * - `AT+CIPCONNPERSIST`_
     - 查询/设置TCP/SSL连接保持属性
   * - `AT+CIPSEND`_
     - 在正常传输模式或Wi-Fi透传模式下发送数据
   * - `AT+CIPSENDL`_
     - 在正常传输模式下并行发送长数据
   * - `AT+CIPSENDLCFG`_
     - 设置AT+CIPSENDL命令的配置
   * - `AT+CIPSENDEX`_
     - 以扩展方式在正常传输模式下发送数据
   * - `AT+CIPDINFO`_
     - 设置"+IPD"消息模式
   * - `AT+CIPMUX`_
     - 启用/禁用多连接模式
   * - `AT+CIPMODE`_
     - 查询/设置传输模式
   * - `AT+CIPSERVER`_
     - 删除/创建TCP/SSL服务器
   * - `AT+CIPSERVERMAXCONN`_
     - 查询/设置服务器允许的最大连接数
   * - `AT+CIPSTO`_
     - 查询/设置本地TCP服务器超时时间
   * - `AT+SAVETRANSLINK`_
     - 设置上电时是否进入Wi-Fi透传模式
   * - `AT+CIPSNTPCFG`_
     - 查询/设置时区和SNTP服务器
   * - `AT+CIPSNTPTIME`_
     - 查询SNTP时间
   * - `AT+CIPSNTPINTV`_
     - 查询/设置SNTP时间同步间隔
   * - `AT+CIPRECONNINTV`_
     - 查询/设置Wi-Fi透传模式下TCP/UDP/SSL重新连接间隔
   * - `AT+CIPRECVTYPE`_
     - 按连接查询/设置套接字接收模式
   * - `AT+CIPRECVMODE`_
     - 查询/设置套接字接收模式
   * - `AT+CIPRECVDATA`_
     - 在被动接收模式下获取套接字数据
   * - `AT+CIPRECVLEN`_
     - 在被动接收模式下获取套接字数据长度
   * - `AT+PING`_
     - ping远程主机
   * - `AT+CIPEVT`_
     - 打开或关闭以+CIP开头的事件消息通知
   * - `AT+CWEVT`_
     - 打开或关闭以+CW开头的事件消息通知
   * - `AT+CIPSSLCCONF`_
     - 查询/设置SSL客户端
   * - `AT+CIPSSLCCIPHER`_
     - 查询/设置SSL客户端密码套件
   * - `AT+CIPSSLCCN`_
     - 查询/设置SSL客户端证书校验名称
   * - `AT+CIPSSLCSNI`_
     - 查询/设置SSL客户端服务器名称
   * - `AT+CIPSSLCALPN`_
     - 查询/设置SSL客户端应用层协议协商（ALPN）
   * - `AT+CIPSSLCPSK`_
     - 查询/设置字符串格式的SSL客户端预共享密钥（PSK）
   * - `AT+CIPSSLCPSKHEX`_
     - 查询/设置十六进制格式的SSL客户端预共享密钥（PSK）
   * - `AT+CIPSSLSCONF`_
     - 查询/设置 SSL 服务器配置
   * - `AT+CIPSSLSPSK`_
     - 查询/设置字符串格式的 SSL 服务器预共享密钥（PSK）
   * - `AT+CIPSSLSPSKHEX`_
     - 查询/设置十六进制格式的 SSL 服务器预共享密钥（PSK）
   * - `AT+IPERF`_
     - 测试BFLB独立模式下的吞吐量
   * - `AT+IPERFSTOP`_
     - 停止BFLB的吞吐量测试


TCP/IP命令说明
~~~~~~~~~~~~~~
AT+CIPV6
^^^^^^^^
功能：启用/禁用IPv6（互联网协议第6版）网络。

查询命令
""""""""

**功能：**

查询是否启用IPv6。

**命令：**

::

    AT+CIPV6?

**响应：**

::

    +CIPV6:<enable>

    OK

设置命令
""""""""

**功能：**

启用/禁用IPv6网络。

**命令：**

::

    AT+CIPV6=<enable>

**响应：**

::

    OK

参数
""""""""

- **<enable>**: IPv6网络状态。默认值：0。

  - 0: 禁用IPv6网络。
  - 1: 启用IPv6网络。

注意事项
""""""""

- 固件需编入IPv6支持，否则开启时返回 ``ERROR``。
- Wi-Fi环境中，此命令配置STA接口。查询返回IPv6开关状态，已取得的地址可用AT+CIFSR查看。
- AT+SYSSTORE=1且固件启用配置存储时，保存此开关供下次启动恢复。


AT+CIFSR
^^^^^^^^
功能：获取本地IP地址和MAC地址。

执行命令
""""""""

**命令：**

::

    AT+CIFSR

**响应：**

::

    // AP模式
    // AT+CWMODE=2
    +CIFSR:APIP,<"APIP">
    +CIFSR:APIP6LL,<"APIP6LL">
    +CIFSR:APIP6GL,<"APIP6GL">
    +CIFSR:APMAC,<"APMAC">

    // STA模式
    // AT+CWMODE=1
    +CIFSR:STAIP,<"STAIP">
    +CIFSR:STAIP6LL,<"STAIP6LL">
    +CIFSR:STAIP6GL,<"STAIP6GL">
    +CIFSR:STAMAC,<"STAMAC">

    OK

参数
""""""""

- **<\"APIP\">**: Wi-Fi软AP接口的IPv4地址
- **<"APIP6LL">**: Wi-Fi SoftAP接口的链路本地IPv6地址。
- **<"APIP6GL">**: Wi-Fi SoftAP接口的全局IPv6地址。
- **<\"APMAC\">**: Wi-Fi软AP接口的MAC地址
- **<\"STAIP\">**: Wi-Fi站点接口的IPv4地址
- **<”STAIP6LL”>**: Wi-Fi站点接口的链路本地IPv6地址
- **<”STAIP6GL”>**: Wi-Fi站点接口的全局IPv6地址
- **<\"STAMAC\">**: Wi-Fi站点接口的MAC地址

注意事项
""""""""

- AP和STA输出取决于当前Wi-Fi模式及接口是否存在。
- IPv6输出需要AT+CIPV6=1，且接口具有对应类型的有效地址；无有效地址时省略该行。

AT+CIPDOMAIN
^^^^^^^^^^^^
功能：解析域名。

设置命令
""""""""

**命令：**

::

    AT+CIPDOMAIN=<"domain name">[,<ip network>][,<timeout>][,<show_all_ip>]

**响应：**

::

    +CIPDOMAIN:<"IP address">

    OK

参数
""""""""

-  **<\"domain name\">**: 域名。
-  **<ip network>**: 首选IP网络。默认值：1。

   - 1: 优先解析IPv4地址
   - 2: 仅解析IPv4地址
   - 3: 仅解析IPv6地址

-  **<timeout>**: 解析超时时间，单位：毫秒，范围：0～60000，默认值：0。0表示使用默认DNS重试策略；非零值限制整次查询的等待时间，包括重试和IPv6回退。
-  **<show_all_ip>**: 是否输出多个解析地址，默认值：0。

   - 0: 输出第一个地址
   - 1: 输出多个不同地址，每个地址单独输出一行 ``+CIPDOMAIN``，最后返回一次 ``OK``。每次重新查询DNS服务器。数量上限由固件配置 ``CONFIG_AT_CIPDOMAIN_MAX_IP`` 决定，默认4。

-  首选IPv4时，仅在IPv4解析失败后尝试IPv6，不合并两个地址族的结果。IPv6查询需要先通过 ``AT+CIPV6=1`` 启用IPv6。
-  **<\"IP address\">**: 解析出的IPv4地址或IPv6地址。

示例
""""""""

::

    AT+CWMODE=1                       // 设置站点模式
    AT+CWJAP="SSID","password"        // 接入互联网
    AT+CIPDOMAIN="www.google.com"   // 域名解析功能

    // 仅解析IPv4地址的域名解析功能
    AT+CIPDOMAIN="www.google.com",2

    // 仅解析IPv6地址的域名解析功能
    AT+CIPDOMAIN="www.google.com",3

    // 在5秒内解析并输出多个IPv4地址
    AT+CIPDOMAIN="www.google.com",2,5000,1

AT+CIPDNS
^^^^^^^^^
功能：查询/设置当前DNS服务器。

查询命令
""""""""

**命令：**

::

    AT+CIPDNS?

**响应：**

::

    +CIPDNS:<enable>,<"DNS IP1">,<"DNS IP2">,<"DNS IP3">

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPDNS=<enable>[,<"DNS IP1">][,<"DNS IP2">][,<"DNS IP3">]

**响应：**

::

    OK

参数
""""""""

-  **<enable>**: DNS配置模式。

   - 0: 恢复三个默认DNS服务器，后续DHCP过程可更新DNS。此模式不能附带DNS地址参数。
   - 1: 使用手动DNS配置，DHCP不会覆盖；未指定的槽位分别使用对应的默认地址。

-  **<"DNS IP1">**: 第一个DNS服务器的IPv4或IPv6地址，默认值：208.67.222.222。
-  **<"DNS IP2">**: 第二个DNS服务器的IPv4或IPv6地址，默认值：114.114.114.114。
-  **<"DNS IP3">**: 第三个DNS服务器的IPv4或IPv6地址，默认值：8.8.8.8。

注意事项
""""""""

- 三个DNS地址不能重复，也不能为全零地址。IPv6地址需要固件支持IPv6。
- 查询始终返回三个当前DNS地址。
- AT+SYSSTORE=1时保存配置。

示例
""""""""

::

    AT+CIPDNS=0
    AT+CIPDNS=1,"1.1.1.1"

AT+MDNS
^^^^^^^
功能：启动/停止 mDNS 服务广播，或查询局域网 mDNS 服务。

注意事项
""""""""

-  支持服务广播和 PTR、TXT、SRV、A、AAAA 记录查询。
-  使用可用的 Wi-Fi Station、SoftAP 和 Ethernet 接口。协议支持 ``_tcp`` 和 ``_udp``。
-  此命令需启用 ``CONFIG_AT_MDNS_ENABLE``，该选项默认关闭。

设置命令
""""""""

**功能：**

启动或停止 mDNS 服务广播。

**命令：**

::

    AT+MDNS=1,<"hostname">,<"service type">,<port>[,<"instance">][,<"proto">][,<txt number>][,<"key">,<"value">][...]
    AT+MDNS=0

**响应：**

::

    OK

参数
""""""""

- **<"hostname">**: 以 ``<hostname>.local`` 形式广播的主机名，最大长度 63 字节。
- **<"service type">**: 服务类型，例如 ``"_http"``，最大长度 63 字节。
- **<port>**: 服务端口，范围：1 ~ 65535。
- **<"instance">**: 可选的服务实例名，省略时使用 hostname。
- **<"proto">**: 可选的服务协议，支持 ``"_tcp"`` 和 ``"_udp"``，默认值为 ``"_tcp"``。
- **<txt number>**: 可选的 TXT 项数量，范围：1 ~ 20。每项由后续一组 ``<"key">,<"value">`` 配置。

mDNS 服务查询命令
"""""""""""""""""

**功能：**

查询局域网内的 PTR、TXT、SRV、A 或 AAAA 记录。PTR 查询同时获取服务实例的 SRV、TXT 和地址信息；组合查询收集两种记录，达到最大完整结果数量或查询超时后返回已有结果。

**命令：**

::

    AT+MDNS=2,0,<"service type">,<"proto">[,<timeout ms>][,<max results>]
    AT+MDNS=2,<type>,<"instance">,<"service type">,<"proto">[,<timeout ms>][,<max results>]
    AT+MDNS=2,<type>,<"hostname">[,<timeout ms>][,<max results>]

**响应：**

AT 返回一条或多条记录，最后返回 OK：

::

    +MDNS:<data_len>,
    IF=<netif>
    IP=<ip_type>
    PTR=<instance>
    SRV=<hostname>:<port>
    TXT=<key>=<value>
    A=<ip4>
    AAAA=<ip6>

    OK

参数
""""""""

- **<type>**: 查询类型：``0`` PTR、``1`` TXT、``2`` SRV、``3`` TXT + SRV、``4`` A、``5`` AAAA、``6`` A + AAAA。第二种命令形式用于类型 1 ~ 3，第三种用于类型 4 ~ 6。
- **<"instance">**: 服务实例名。
- **<"hostname">**: 主机名，不包含 ``.local``。
- **<"service type">**: 服务类型，例如 ``"_http"``。
- **<"proto">**: 服务协议，支持 ``"_tcp"`` 和 ``"_udp"``。
- **<timeout ms>**: 可选查询超时时间，单位：毫秒，范围：1000 ~ 180000，默认值：5000。
- **<max results>**: 可选最大返回结果块数量，范围：1 ~ 255，默认值：1。

- **<data_len>**: 后续结果块的字节数，包含换行符。
- **<netif>**: 收到响应的接口，``1`` 为 Wi-Fi Station，``2`` 为 SoftAP，``3`` 为 Ethernet。
- **<ip_type>**: 收到响应所用的地址类型，``0`` 表示 IPv4，``1`` 表示 IPv6，与查询的记录类型无关。

查询名称参数取前 64 字节。构造报文时，单个 DNS 标签取前 63 字节。广播名称参数最多 63 字节。

TXT 广播每项 ``key=value`` 最长 63 字节，最多 20 项；命令总长度仍受 256 字节限制。查询结果最多保存 20 项 TXT，每项最长 63 字节，以及各 4 个 IPv4 和 IPv6 地址。AAAA 查询需要固件启用 IPv6 支持。结果块只输出实际收到且与查询相关的字段；未收到任何结果时返回 ERROR。


AT+CIPSTATE
^^^^^^^^^^^
功能：获取TCP/UDP/SSL连接信息。按连接ID升序逐行返回各已建立连接的信息。

查询命令
""""""""

**命令：**

::

    AT+CIPSTATE?

**响应：**

当存在连接时，AT返回：

::

    +CIPSTATE:<link ID>,<"type">,<"remote IP">,<remote port>,<local port>,<tetype>

    OK

当无连接时，AT返回：

::

    OK

参数
""""""""

-  **<link ID>**: 连接ID（0~4）。单连接模式返回ID 0，多连接模式返回所有已建立连接。
-  **<\"type\">**: 表示传输类型的字符串参数："TCP"、"TCPv6"、"UDP"、"UDPv6"、"SSL"或"SSLv6"。
-  **<\"remote IP\">**: 远程IPv4或IPv6地址的字符串参数。
-  **<remote port>**: 远程端口号。
-  **<local port>**: 本地端口号。
-  **<tetype>**:

   -  0: BL61x作为客户端运行。
   -  1: BL61x作为服务器运行。

AT+CIPRECVBUF
^^^^^^^^^^^^^
功能：查询/设置TCP/UDP/SSL接收缓冲区大小。

设置命令
""""""""

**命令：**

::

    // 单连接（AT+CIPMUX=0）:
    AT+CIPRECVBUF=<size>

    // 多连接（AT+CIPMUX=1）:
    AT+CIPRECVBUF=<linkid>,<size>

**响应：**

此命令需在对应ID无连接时使用，否则返回ERROR。

::

    OK

参数
""""""""

-  **<linkid>**: 连接ID（0~4），用于多连接场景。
-  **<size>**: 缓冲区大小，单位字节。须大于0，且设定值加10240字节不得超过命令执行时的可用堆内存。


查询命令
""""""""

**命令：**

::

    // 单连接（AT+CIPMUX=0）:
    AT+CIPRECVBUF?

    // 多连接（AT+CIPMUX=1）:
    AT+CIPRECVBUF=<linkid>?

**响应：**

返回对应 linkid 的 socket 缓冲配置，默认 5760 字节。此扩展设置用于 socket 的 SO_RCVBUF；
TCP 流量控制窗口仍由 SDK lwIP 的 TCP_WND 配置决定。

::

    +CIPRECVBUF:<size>

    OK


AT+CIPSTART
^^^^^^^^^^^
功能：建立TCP连接、UDP传输或SSL连接。

建立连接
""""""""

设置命令
""""""""

**命令：**

::

    // TCP/TCPv6/SSL/SSLv6，单连接（AT+CIPMUX=0）:
    AT+CIPSTART=<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // TCP/TCPv6/SSL/SSLv6，多连接（AT+CIPMUX=1）:
    AT+CIPSTART=<link ID>,<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // UDP/UDPv6，单连接（AT+CIPMUX=0）:
    AT+CIPSTART=<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

    // UDP/UDPv6，多连接（AT+CIPMUX=1）:
    AT+CIPSTART=<link ID>,<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

**响应：**

单连接时返回：

::

    CONNECT

    OK

多连接时返回：

::

    <link ID>,CONNECT

    OK

参数
""""""""

-  **<link ID>**: 网络连接ID（0~4），用于多连接场景。
-  **<\"type\">**: 表示传输类型的字符串参数："TCP"、"TCPv6"、"UDP"、"UDPv6"、"SSL"、"SSLv6"。该参数为必填项。
-  **<\"remote host\">**: 远程主机的IPv4/IPv6地址或域名，最大长度64字节。更长的域名可先用AT+CIPDOMAIN解析，再使用IP地址建立连接。
-  **<remote port>**: 远程端口号，范围：[1,65535]。
-  **<local port>**: UDP/UDPv6本地端口号，范围：[0,65535]。默认值：0，表示自动分配本地端口。
-  **<mode>**: UDP/UDPv6对端地址和端口的更新方式。默认值：0。

   - 0: 保持配置的对端地址和端口不变。
   - 1: 首次收到不同对端的数据时更新地址和端口，此后保持不变。
   - 2: 每次收到数据时更新对端地址和端口。

-  **<keep_alive>**: 为套接字配置 `SO_KEEPALIVE <https://man7.org/linux/man-pages/man7/socket.7.html#SO_KEEPALIVE>`_ 选项，单位：秒。

   - 范围：[0,7200]。

     - 0: 禁用TCP/SSL保活。
     - 1~7200: 启用保活功能。`TCP_KEEPIDLE <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPIDLE>`_ 值为 ``<keep_alive>``，`TCP_KEEPINTVL <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPINTVL>`_ 值为1，`TCP_KEEPCNT <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPCNT>`_ 值为3。

   - 此参数仅适用于TCP/SSL；省略时使用该连接最后一次通过AT+CIPTCPOPT或AT+CIPSTART设置的保活值。显式设置会同步更新AT+CIPTCPOPT。

-  **<"local IP">**: 可选的本地IPv4/IPv6地址，用于绑定本地接口地址；须与远端地址属于同一地址族，地址可用性由协议栈检查。空字符串表示由协议栈选择本地地址。
-  **<timeout>**: 建链超时，单位：毫秒。默认值：0，范围：[0,60000]。0表示使用协议栈超时。非零值用于域名解析、TCP建链和SSL握手共用的等待时间，UDP传输使用此值限制域名解析。

注意事项
""""""""

- 使用AT+CIPEVT=1启用连接通知。上述响应为普通通知格式；AT+SYSMSG可选择输出详细的 ``+LINK_CONN`` 通知。
- 启用AT+SYSLOG=1后，若建连失败且底层返回套接字错误码，会在 ``ERROR`` 前输出 ``+ERRNO:<errno>``。
- 可选参数的位置固定，省略中间参数时需保留逗号。UDP透传模式要求mode为0。
- 基于IPv6网络建立TCP连接需执行以下操作：

    - 确保AP支持IPv6
    - 设置AT+CIPV6=1
    - 通过AT+CWJAP命令获取IPv6地址
    - （可选）使用AT+CIPSTA?命令检查BFLB是否已获取IPv6地址


示例
""""""""

::

    AT+CIPSTART="TCP","192.168.101.110",1000
    AT+CIPSTART="TCP","192.168.101.110",2500,60,,60000
    AT+CIPSTART="UDP","192.168.101.110",1000,1001,0,,60000
    AT+CIPSTART="SSL","192.168.101.110",443,0,,60000
    AT+CIPSTART="TCPv6","fe80::860d:8eff:fe9d:cd90",1000

使用 `AT+CIPSTATE`_ 查询已建立的连接。

AT+CIPSTARTEX
^^^^^^^^^^^^^
功能：建立具有自动分配ID的TCP连接、UDP传输或SSL连接。

设置命令
""""""""

**命令：**

::

    // TCP/TCPv6/SSL/SSLv6，单连接或多连接
    AT+CIPSTARTEX=<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // UDP/UDPv6，单连接或多连接
    AT+CIPSTARTEX=<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

**响应：**

单连接时返回：

::

    CONNECT

    OK

多连接时返回：

::

    <link ID>,CONNECT

    OK

参数
""""""""

-  **<link ID>**: 自动分配的连接ID。单连接模式使用ID 0；多连接模式选择最小的可用ID，连接关闭后其ID可再次分配。
-  其他参数与 `AT+CIPSTART`_ 相同。UDP/UDPv6参数中不包含keep_alive。timeout默认值为0，范围为0～60000毫秒。

注意事项
""""""""

- 多连接模式（AT+CIPMUX=1）下同样不需要在命令中指定连接ID。
- 没有可用连接ID时返回ERROR。
- 使用 `AT+CIPSTATE`_ 查询自动分配后的连接信息；本指令不支持查询形式。
- 连接通知、IPv6使用条件和SSL配置与 `AT+CIPSTART`_ 相同。

示例
""""""""

::

    AT+CIPMUX=1
    AT+CIPSTARTEX="TCP","192.168.101.110",1000,60,,60000
    AT+CIPSTARTEX="UDP","192.168.101.110",1000,1001,0,,60000
    AT+CIPSTATE?

[数据模式专用] +++ : 退出数据模式
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

特殊执行命令
""""""""""""

**功能：**

退出数据模式并进入命令模式。

**命令：**

::

    // 仅用于数据模式
    +++

注意事项
""""""""

- 此特殊执行命令由三个连续的``+``字符（ASCII码0x2b）组成，命令尾部不附加CR-LF。
- 第一个``+``字符前需间隔超过20毫秒，第三个``+``字符后需间隔超过20毫秒，三个``+``字符之间间隔需小于20毫秒，否则``+``字符将作为普通数据发送。
- 退出网络透传时上报``+QUITT``；取消AT+CIPSENDL发送时返回``SEND CANCELLED``。
- 发送下一条AT命令前请至少等待1秒。

AT+CIPTCPOPT
^^^^^^^^^^^^
功能：查询/设置套接字选项。

查询命令
""""""""

**功能：**

无论单连接或多连接模式，均按ID顺序查询全部五个连接的套接字选项，每个ID单独一行。

**命令：**

::

    AT+CIPTCPOPT?

**响应：**

::

    +CIPTCPOPT:<link_id>,<so_linger>,<tcp_nodelay>,<so_sndtimeo>,<keepalive>

    OK

设置命令
""""""""

**命令：**

::

    // 单TCP连接（AT+CIPMUX=0）:
    AT+CIPTCPOPT=[<so_linger>],[<tcp_nodelay>],[<so_sndtimeo>],[<keepalive>]

    // 多TCP连接（AT+CIPMUX=1）:
    AT+CIPTCPOPT=<link ID>,[<so_linger>],[<tcp_nodelay>],[<so_sndtimeo>],[<keepalive>]

**响应：**

::

    OK

或

::

    ERROR

参数
""""""""

-  **<link_id>**: 连接ID（0 ~ max），多连接场景中若值为max，表示所有连接。默认max为5。
-  **<so_linger>**: 为套接字配置``SO_LINGER``选项（参考`SO_LINGER说明 <https://man7.org/linux/man-pages/man7/socket.7.html#SO_LINGER>`_），单位：秒。默认值：-1。

   - = -1: 关闭
   - = 0: 开启，延迟时间=0
   - > 0: 开启，延迟时间=<so_linger>

-  **<tcp_nodelay>**: 为套接字配置``TCP_NODELAY``选项（参考`TCP_NODELAY说明 <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_NODELAY>`_），默认值：0。

   - 0: 禁用TCP_NODELAY
   - 1: 启用TCP_NODELAY

-  **<so_sndtimeo>**: 为套接字配置``SO_SNDTIMEO``选项（参考`SO_SNDTIMEO说明 <https://man7.org/linux/man-pages/man7/socket.7.html#SO_SNDTIMEO>`_），单位：毫秒。默认值：0。
-  **<keepalive>**: 为套接字配置 `SO_KEEPALIVE <https://man7.org/linux/man-pages/man7/socket.7.html#SO_KEEPALIVE>`_ 选项，单位：秒。

   - 范围：[0,7200]。

     - 0: 禁用保活功能（默认）。
     - 1~7200: 启用保活功能。`TCP_KEEPIDLE <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPIDLE>`_ 值为 ``<keepalive>``，`TCP_KEEPINTVL <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPINTVL>`_ 值为1，`TCP_KEEPCNT <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPCNT>`_ 值为3。

   - 此参数与AT+CIPSTART的``<keep_alive>``参数共用配置，后设置的值优先；省略时保留原值。AT+SAVETRANSLINK的TCP/SSL客户端配置也与连接0的保活值联动。

注意事项
""""""""

- 配置这些套接字选项前，**请确保充分理解其功能及配置后的潜在影响**。
- 不建议将SO_LINGER选项设置为较大值。例如，若设置SO_LINGER值为60，当BL61x因网络问题无法接收远程TCP对等端的FIN包时，AT+CIPCLOSE命令将阻塞60秒，导致BL61x无法响应其他AT命令。因此，建议保持SO_LINGER选项的默认值。
- TCP_NODELAY选项适用于吞吐量小但实时性要求高的场景。启用此选项后，LwIP会加速TCP传输，但在网络环境较差时，重传会导致吞吐量下降。因此，建议保持TCP_NODELAY选项的默认值。
- SO_SNDTIMEO控制套接字发送等待时间，不限制等待串口数据的时间或整个AT+CIPSENDL传输时长，也不要求先关闭保活。AT+SYSSTORE=1时保存套接字选项。设置应用于已有和后续TCP/SSL连接，包括服务器接受的连接。
- SO_KEEPALIVE选项用于主动定期检测连接是否断开，通常建议AT作为TCP服务器时配置此选项。配置后会消耗额外网络带宽，建议SO_KEEPALIVE值不小于60秒。低功耗模式下设置较小的保活值会导致功耗增加。

AT+CIPCLOSE
^^^^^^^^^^^
功能：关闭TCP/UDP/SSL连接。

设置命令
""""""""

**功能：**

在多连接模式下关闭TCP/UDP/SSL连接。

**命令：**

::

    AT+CIPCLOSE=<link ID>

**响应：**

::

    <link ID>,CLOSED

    OK

执行命令
""""""""

**功能：**

在单连接模式下关闭TCP/UDP/SSL连接。

::

    AT+CIPCLOSE

**响应：**

::

    CLOSED

    OK

参数
""""""""

-  **<link ID>**: 需关闭的连接ID。若设置为5，将关闭所有连接。

注意事项
""""""""

- 单连接模式下，连接关闭时报告 ``CLOSED``；多连接模式下报告 ``<link_id>,CLOSED``。
- ``OK`` 表示指定连接已关闭。启用连接状态报告时，先报告关闭事件，再返回 ``OK``。
- 等待关闭超时返回 ``ERROR``；已提交的关闭请求仍会继续执行。

AT+CIPCONNPERSIST
^^^^^^^^^^^^^^^^^
功能：查询/设置TCP/SSL连接保持属性。

查询命令
""""""""

**命令：**

::

    AT+CIPCONNPERSIST?

**响应：**

::

    +CIPCONNPERSIST:<persist_link>[,<persist_link>...]

    OK

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPCONNPERSIST=<persist_link>

    // 多连接：(AT+CIPMUX=1)
    AT+CIPCONNPERSIST=<link ID>,<persist_link>

**响应：**

::

    OK

参数
""""""""

-  **<link ID>**: 连接ID，范围：0~4。多连接模式下指定一个连接，不支持以5配置全部连接。
-  **<persist_link>**: 连接保持属性，默认值：0。

   - 0: 网络接口停止、断开或失去本连接使用的IP地址后，主动关闭该接口上的TCP/SSL连接。
   - 1: 不因上述接口事件主动关闭连接，由协议栈处理后续连接状态。

注意事项
""""""""

- 查询时单连接返回一个值，多连接按连接ID顺序返回全部五个值。
- 此属性不控制UDP传输，也不代替AT+CIPRECONNINTV的透传重连机制。
- 配置仅在本次运行期间生效；保持属性不会阻止远端关闭或协议栈超时。


AT+CIPSEND
^^^^^^^^^^
功能：在正常传输模式或Wi-Fi透传模式下发送数据。

设置命令
""""""""

**功能：**

在正常传输模式下设置待发送数据长度。若需发送的数据长度超过8192字节，请使用AT+CIPSENDL命令。

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSEND=<length>

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSEND=<link ID>,<length>

    // UDP传输可设置远程主机和端口：
    AT+CIPSEND=[<link ID>,]<length>[,<"remote host">,<remote port>]

**响应：**

::

    OK

    >

此响应表示AT已准备好接收串口数据。输入数据后，当数据长度达到``<length>``值时，开始传输数据。

若参数错误或连接未建立，在接收串口数据前返回：

::

    ERROR

若数据已成功发送至协议栈（不表示数据已发送至对端），系统返回：

::

    Recv <length> bytes
    SEND OK

接收串口数据后，套接字发送失败时返回：

::

    SEND FAIL

执行命令
""""""""

**功能：**

进入Wi-Fi透传模式。

**命令：**

::

    AT+CIPSEND

**响应：**

::

    OK
    >

或

::

    ERROR

进入Wi-Fi透传模式后，发送缓冲达到2920字节时立即发送；不足时等待AT+TRANSINTVL配置的间隔，默认20毫秒。退出发送模式需按+++专节规定的保护间隔发送三个加号；发送下一条AT命令前请至少等待1秒。

此命令仅在已建立连接、AT+CIPMUX=0、AT+CIPMODE=1且接收模式为主动接收时可用。对于UDP透传，使用AT+CIPSTART时``<mode>``参数需为0。

参数
""""""""

-  **<link ID>**: 连接ID（0~4），用于多连接场景。
-  **<length>**: 数据长度，范围：[1,8192]字节。
-  **<"remote host">**: 远程主机的IPv4地址、IPv6地址或域名，UDP传输时可设置。
-  **<remote port>**: 远程端口号，范围：[1,65535]，与远程主机一起设置。

注意事项
""""""""

- AT+CIPTCPOPT的SO_SNDTIMEO限制TCP/SSL套接字发送等待时间，不限制串口输入等待时间或整个命令的总时长。

AT+CIPSENDL
^^^^^^^^^^^
功能：在正常传输模式下并行发送长数据。

设置命令
""""""""

**功能：**

在正常传输模式下设置待发送数据长度，然后并行向远程主机发送数据（AT命令端口与AT向远程主机发送数据并行接收数据）。可使用AT+CIPSENDLCFG命令配置此命令。若需发送的数据长度小于8192字节，也可使用AT+CIPSEND命令。

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSENDL=<length>

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSENDL=<link ID>,<length>

    // UDP传输可设置远程主机和端口：
    AT+CIPSENDL=[<link ID>,]<length>[,<"remote host">,<remote port>]

**响应：**

::

    OK

    >

此响应表示AT进入数据模式，AT命令端口准备好接收数据。此时可输入数据，端口一旦接收数据，将推送到底层协议栈并开始传输。

若传输开始，系统根据AT+CIPSENDLCFG配置报告消息：

::

    +CIPSENDL:<had sent len>,<port recv len>

若传输被+++命令取消，系统返回：

::

    SEND CANCELLED

若未发送完所有数据，系统最终返回：

::

    SEND FAIL

若数据已成功发送至协议栈（不表示数据已发送至对端），系统最终返回：

::

    SEND OK

当连接断开时，可发送+++命令取消传输，BL61x将退出数据模式；否则数据模式将持续至AT命令端口接收指定``<length>``的全部数据。

参数
""""""""

-  **<link ID>**: 连接ID（0~4），用于多连接场景。
-  **<length>**: 数据长度，范围：[1, 2 :sup:`31` - 1]字节。
-  **<\"remote host\">**: 远程主机的IPv4地址、IPv6地址或域名，UDP传输时可设置。
-  **<remote port>**: 远程端口号，范围：[1,65535]，与远程主机一起设置。
-  **<had sent len>**: 成功发送至底层协议栈的数据长度。
-  **<port recv len>**: AT命令端口接收的数据长度。

注意事项
""""""""

- 此命令仅可在正常传输模式（``AT+CIPMODE=0``）下、连接建立后使用；UDP连接也需先通过AT+CIPSTART建立。
- 发送完成前会报告最后一条``+CIPSENDL:<had sent len>,<port recv len>``；即使总长度小于报告间隔，也会报告实际长度。
- 当剩余输入长度小于3字节时，``+++`` 按普通数据处理。
- 建议使用UART流控制，因为若UART接收数据速率超过网络发送速率，可能发生数据丢失。
- AT+CIPTCPOPT的SO_SNDTIMEO限制TCP/SSL套接字发送等待时间，不限制串口输入等待时间或整个命令的总时长。

AT+CIPSENDLCFG
^^^^^^^^^^^^^^
功能：设置AT+CIPSENDL命令的配置。

查询命令
""""""""

**功能：**

查询AT+CIPSENDL的配置。

**命令：**

::

    AT+CIPSENDLCFG?

**响应：**

::

    +CIPSENDLCFG:<report size>,<transmit size>

    OK

设置命令
""""""""

**功能：**

设置AT+CIPSENDL的配置。

**命令：**

::

    AT+CIPSENDLCFG=<report size>[,<transmit size>]

**响应：**

::

    OK

参数
""""""""

-  **<report size>**: AT+CIPSENDL的报告块大小，默认值：1024，范围：[100, 2 :sup:`20`]。例如，设置``<report size>``为100，AT+CIPSENDL响应中的``<had sent len>``报告序列为（100, 200, 300, 400, ...）。最终的``<had sent len>``报告始终等于已发送的数据长度。
-  **<transmit size>**: AT+CIPSENDL的传输块大小，指定发送至底层协议栈的数据块大小，默认值：2920，范围：[100, 2920]。在UART示例中，若BL61x接收的数据达到或超过``<transmit size>``字节，将立即以``<transmit size>``字节为块发送；不足一块时默认等待20毫秒后发送，收齐指定总长度时立即发送尾块（可通过AT+TRANSINTVL命令配置此间隔）。

省略``<transmit size>``时，保留当前传输块大小。接收完指定长度的数据时，剩余数据立即发送。

注意事项
""""""""

- 对于吞吐量小但实时性要求高的设备，建议设置较小的``<transmit size>``，同时建议通过AT+CIPTCPOPT命令设置``TCP_NODELAY``。
- 对于吞吐量大的设备，建议设置较大的``<transmit size>``。

AT+CIPSENDEX
^^^^^^^^^^^^
功能：以扩展方式在正常传输模式下发送数据。

设置命令
""""""""

**功能：**

在正常传输模式下设置待发送数据长度，或使用``\0``（0x5c, 0x30 ASCII）触发数据传输。

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSENDEX=<length>

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSENDEX=<link ID>,<length>

    // UDP传输可设置远程主机和端口：
    AT+CIPSENDEX=[<link ID>,]<length>[,<"remote host">,<remote port>]

**响应：**

::

    OK

    >

此响应表示AT准备好接收数据。当转义处理后的数据长度达到``<length>``值，或收到结束标记``\0``时，开始传输。

若参数错误或连接未建立，系统返回：

::

    ERROR

若数据已成功发送至协议栈（不表示数据已发送至对端），系统返回：

::

    Recv <actual length> bytes
    SEND OK

若数据发送失败，系统返回：

::

    SEND FAIL

参数
""""""""

-  **<link ID>**: 连接ID（0~4），用于多连接场景。
-  **<length>**: 转义处理后的待发送数据长度，范围：[1,8192]字节。
-  **<\"remote host\">**: 远程主机的IPv4地址、IPv6地址或域名，UDP传输时可设置。
-  **<remote port>**: UDP传输时可设置的远程端口号，范围：[1,65535]。
-  **<actual length>**: 实际发送的数据长度，不包含结束标记；提前结束时可小于``<length>``。

注意事项
""""""""

- 此命令仅可在正常传输模式（``AT+CIPMODE=0``）下、连接建立后使用；UDP连接也需先通过AT+CIPSTART建立。
- 当满足数据长度要求或出现字符串``\0``（ASCII码0x5c、0x30）时，开始传输数据；发送结束后返回正常命令模式，等待下一条AT命令。
- 若数据包含``\<any>``，表示删除反斜杠符号，仅使用``<any>``字符。
- 发送``\0``时，需用反斜杠转义为``\\0``。
- AT+CIPTCPOPT的SO_SNDTIMEO限制TCP/SSL套接字发送等待时间，不限制串口输入等待时间或整个命令的总时长。

AT+CIPDINFO
^^^^^^^^^^^
功能：设置“+IPD”消息模式。

查询命令
""""""""

**命令：**

::

    AT+CIPDINFO?

**响应：**

::

    +CIPDINFO:true

    OK

或

::

    +CIPDINFO:false

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPDINFO=<mode>

**响应：**

::

    OK

参数
""""""""

-  **<mode>**:

   -  0: 在主动接收的“+IPD”和“+CIPRECVDATA”消息中不显示远程主机和端口。
   -  1: 在主动接收的“+IPD”和“+CIPRECVDATA”消息中显示远程主机和端口。

被动接收的“+IPD”通知始终只包含连接 ID（多连接模式）及长度，不受此配置影响。

示例
""""""""

::

    AT+CIPDINFO=1

AT+CIPMUX
^^^^^^^^^
功能：启用/禁用多连接。

查询命令
""""""""

**功能：**

查询连接类型。

**命令：**

::

    AT+CIPMUX?

**响应：**

::

    +CIPMUX:<mode>

    OK

设置命令
""""""""

**功能：**

设置连接类型。

**命令：**

::

    AT+CIPMUX=<mode>

**响应：**

::

    OK

参数
""""""""

-  **<mode>**: 连接模式，默认值：0。

   -  0: 单连接。
   -  1: 多连接。

注意事项
""""""""

- 此模式需在所有连接断开后才能更改。
- 设置多连接模式前，需先设置AT+CIPMODE=0。
- 若TCP/SSL服务器运行时设置单连接模式，需先删除服务器（AT+CIPSERVER=0）。

示例
""""""""

::

    AT+CIPMUX=1

AT+CIPMODE
^^^^^^^^^^
功能：查询/设置传输模式。

查询命令
""""""""

**命令：**

::

    AT+CIPMODE?

**响应：**

::

    +CIPMODE:<mode>

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPMODE=<mode>

**响应：**

::

    OK

参数
""""""""

- **<mode>**: 传输模式，默认值：0。

  - 0: 普通传输模式，收到的网络数据附带+IPD头部。
  - 1: 透传接收模式，收到的网络数据原样输出，串口仍接收AT命令；执行AT+CIPSEND后进入透传发送接收模式。

注意事项
""""""""

- 此配置不保存到Flash。上电自动连接并进入透传需使用AT+SAVETRANSLINK配置。
- 透传接收模式仅支持单连接（AT+CIPMUX=0）和主动接收模式，可在建立连接前设置。
- 网络透传模式下无法使用 Bluetooth LE。
- 支持TCP、SSL客户端连接和UDP传输，包括对应的IPv6类型。UDP的对端地址和端口必须固定，即AT+CIPSTART或AT+CIPSTARTEX的UDP模式参数为0。
- 透传接收模式下，AT+CIPSEND、AT+CIPSENDL和AT+CIPSENDEX的定长发送形式不可用；使用不带参数的AT+CIPSEND开始透传发送。
- 使用+++退出透传发送后，仍保持透传接收模式。发送AT+CIPMODE=0可恢复普通传输模式。

示例
""""""""

::

    AT+CIPMUX=0
    AT+CIPMODE=1
    AT+CIPSTART="TCP","192.168.1.100",8080
    AT+CIPSEND

AT+CIPSERVER
^^^^^^^^^^^^
功能：删除/创建TCP/SSL服务器。

查询命令
""""""""

**功能：**

查询TCP/SSL服务器状态。

**命令：**

::

    AT+CIPSERVER?

**响应：**

::

    +CIPSERVER:<mode>[,<port>,<"type">,<CA enable>,<netif>]

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPSERVER=<mode>[,<param2>][,<"type">][,<CA enable>][,<netif>]

**响应：**

::

    OK

参数
""""""""

-  **<mode>**:

   -  0: 删除服务器。
   -  1: 创建服务器。

-  **<param2>**: 含义随参数``<mode>``不同而变化：

  - 若 ``<mode>`` 为1，``<param2>`` 表示端口号，默认值：333。
  - 若 ``<mode>`` 为0，``<param2>`` 表示服务器是否关闭所有连接，默认值：0。

    - 0: 关闭服务器并保留现有连接。
    - 1: 关闭服务器及其接入的所有连接，不影响主动建立的客户端连接。

-  **<\"type\">**: 服务器类型："TCP", "TCPv6", "SSL", 或 "SSLv6"，默认值："TCP"。
-  **<CA enable>**: SSL服务器是否验证客户端证书，默认值：0。

   -  0: 不验证客户端证书。
   -  1: 使用配置的CA证书验证客户端证书；未配置有效CA证书时，接入连接失败。

-  **<netif>**: 指定服务器监听的网络接口，默认值：0。

   -  0: 所有网络接口。
   -  1: Wi-Fi Station接口。
   -  2: Wi-Fi SoftAP接口。
   -  3: Ethernet接口。

注意事项
""""""""

- 仅在多连接模式（AT+CIPMUX=1）下可创建TCP/SSL服务器。
- 创建服务器时自动创建服务器监控器，最多只能创建一个服务器。
- 客户端连接服务器时将占用一个连接并分配ID。
- 创建IPv6服务器前，需先设置AT+CIPV6=1并获取IPv6地址。
- 指定的网络接口必须已创建；接口不存在时返回ERROR。
- 删除服务器时仅可携带``<mode>``和可选的``<param2>``参数。
- 等待监听套接字和要求关闭的连接处理完成后返回 ``OK``。启用AT+SYSLOG=1时，创建失败且有底层错误码时返回 ``+ERRNO:<errno>`` 和 ``ERROR``。

示例
""""""""

::

    // 创建TCP服务器
    AT+CIPMUX=1
    AT+CIPSERVER=1,80

    // 创建SSL服务器
    AT+CIPMUX=1
    AT+CIPSERVER=1,443,"SSL",1

    // 删除服务器并关闭所有客户端
    AT+CIPSERVER=0,1

AT+CIPSERVERMAXCONN
^^^^^^^^^^^^^^^^^^^
功能：查询/设置服务器允许的最大连接数。

查询命令
""""""""

**功能：**

获取TCP/SSL服务器允许的最大客户端连接数。

**命令：**

::

    AT+CIPSERVERMAXCONN?

**响应：**

::

    +CIPSERVERMAXCONN:<num>

    OK

设置命令
""""""""

**功能：**

设置TCP/SSL服务器允许的最大客户端连接数。

**命令：**

::

    AT+CIPSERVERMAXCONN=<num>

**响应：**

::

    OK

参数
""""""""

-  **<num>**: TCP/SSL服务器允许接入的最大连接数，范围为1～5，默认值为5。

注意事项
""""""""

- 应在创建服务器前调用``AT+CIPSERVERMAXCONN=<num>``命令。

示例
""""""""

::

    AT+CIPMUX=1
    AT+CIPSERVERMAXCONN=2
    AT+CIPSERVER=1,80

AT+CIPSTO
^^^^^^^^^
功能：查询/设置本地TCP/SSL服务器超时时间。

查询命令
""""""""

**功能：**

查询本地TCP/SSL服务器超时时间。

**命令：**

::

    AT+CIPSTO?

**响应：**

::

    +CIPSTO:<time>

    OK

设置命令
""""""""

**功能：**

设置本地TCP/SSL服务器超时时间。

**命令：**

::

    AT+CIPSTO=<time>

**响应：**

::

    OK

参数
""""""""

-  **<time>**: 本地TCP/SSL服务器超时时间，单位：秒，范围：[0,7200]。初始值：0。

注意事项
""""""""

- 若TCP/SSL客户端在``<time>``内未与BL61x服务器通信，服务器将终止该连接。
- 若设置``<time>``为0，禁用服务器空闲超时。
- 成功发送或接收数据后，重新计算该连接的空闲时长。一个连接的通信不会延长其他连接的空闲超时。
- 修改配置对已有及后续服务器连接生效，空闲时长从最后一次通信开始计算。AT+CIPSTART或AT+CIPSTARTEX建立的主动连接不受此配置影响。

示例
""""""""

::

    AT+CIPMUX=1
    AT+CIPSTO=10
    AT+CIPSERVER=1,1001
    AT+CIPSTO?

    // 禁用已有及后续服务器连接的空闲超时
    AT+CIPSTO=0

AT+SAVETRANSLINK
^^^^^^^^^^^^^^^^
功能：设置上电时是否进入网络透传模式。

关闭上电透传
""""""""""""

**命令：**

::

    AT+SAVETRANSLINK=0

**响应：**

::

    OK

注意事项
""""""""

- 所有模式共用一份上电透传配置；新配置替换旧配置。此命令始终写入非易失存储，不受AT+SYSSTORE影响，重启后生效。
- 模式0清除上电透传配置，不关闭当前连接；退出当前透传发送需先发送+++，需要恢复普通接收时再执行AT+CIPMODE=0。
- 网络模式需要预先配置可用的网络接口；Wi-Fi Station应保存连接配置并启用上电自动连接。

针对TCP/SSL客户端连接
""""""""""""""""""""""""""""

**命令：**

::

    AT+SAVETRANSLINK=1,<"remote host">,<remote port>[,<"type">][,<keep_alive>]

**响应：**

::

    OK

参数
""""""""

-  **<"remote host">**: 远程主机的IPv4地址、IPv6地址或域名，最多64字节。
-  **<remote port>**: 保存的远程端口号，范围：0~65535。建立连接时应使用有效的非零端口。
-  **<"type">**: TCP、TCPv6、SSL或SSLv6，默认值：TCP。
-  **<keep_alive>**: 保活间隔，单位：秒，范围：0~7200；0禁用保活。省略时使用连接0当前的AT+CIPTCPOPT保活值。

注意事项
""""""""

- 设置保活值会同步更新连接0的AT+CIPTCPOPT配置。保存的TCP/SSL客户端配置启用期间，再通过AT+CIPTCPOPT修改连接0保活值，也会更新保存的上电配置。
- 上电连接使用主动接收模式。SSL使用客户端TLS配置；IPv6类型需要固件支持IPv6及可用IPv6网络。
- 此命令不支持额外的重试次数参数。重连间隔由AT+CIPRECONNINTV配置。

针对UDP传输
""""""""""""""

**命令：**

::

    AT+SAVETRANSLINK=1,<"remote host">,<remote port>,<"type">[,<local port>]

**响应：**

::

    OK

参数
""""""""

-  **<"remote host">**、**<remote port>**: 与TCP/SSL客户端模式相同。
-  **<"type">**: UDP或UDPv6，需显式指定。
-  **<local port>**: 本地端口号，范围：0~65535；省略或设为0时自动选择。

针对TCP/SSL服务器连接
""""""""""""""""""""""""""""

**命令：**

::

    AT+SAVETRANSLINK=3[,<port>][,<"type">][,<CA enable>][,<netif>]

**响应：**

::

    OK

参数
""""""""

-  **<port>**: 监听端口，保存范围：0~65535，默认值：333；建议使用有效的非零监听端口。
-  **<"type">**: TCP、TCPv6、SSL或SSLv6，默认值：TCP。
-  **<CA enable>**: SSL服务器是否使用CA验证客户端证书，0为不验证，1为验证，默认值：0。
-  **<netif>**: 监听接口，0为所有接口，1为Wi-Fi Station，2为Wi-Fi SoftAP，3为Ethernet，默认值：0。

注意事项
""""""""

- 上电后创建服务器，仅允许一个透传连接。SSL服务器需预先配置服务器证书和私钥，启用CA验证时还需配置CA证书。
- 使用+++退出后，服务器继续以普通模式运行，最大连接数仍为1。接口停止或断开时关闭当前连接，并等待后续连接。

示例
""""""""

::

    AT+SAVETRANSLINK=1,"192.168.6.110",1002,"TCP",60
    AT+SAVETRANSLINK=1,"192.168.6.110",1002,"UDP",1005
    AT+SAVETRANSLINK=3,1002,"TCP",0,1
    AT+SAVETRANSLINK=0

AT+CIPSNTPCFG
^^^^^^^^^^^^^
功能：查询/设置时区和SNTP服务器。

查询命令
""""""""

**命令：**

::

    AT+CIPSNTPCFG?

**响应：**

::

    +CIPSNTPCFG:1,<timezone>,<"SNTP server1">[,<"SNTP server2">][,<"SNTP server3">]

    OK

禁用时不返回服务器列表：

::

    +CIPSNTPCFG:0,<timezone>

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPSNTPCFG=<enable>[,<timezone>][,<"SNTP server1">][,<"SNTP server2">][,<"SNTP server3">]

**响应：**

::

    OK

参数
""""""""

-  **<enable>**: SNTP时间同步开关：

   -  1: 启动SNTP时间同步。
   -  0: 停止SNTP时间同步。

-  **<timezone>**: 省略时为0，支持以下两种格式：

   -  第一种格式范围是[-12,14]，它通过与协调世界时(UTC)的**整小时**偏移量来标记大多数时区(`UTC–12:00 <https://en.wikipedia.org/wiki/UTC%E2%88%9212:00>`__到`UTC+14:00 <https://en.wikipedia.org/wiki/UTC%2B14:00>`_)。
   -  第二种格式是``UTC offset``。``UTC offset``指定了必须添加到UTC时间以获得本地时间值的时间值。它的语法类似于``[+|-][hh]mm``。如果本地时区在本初子午线以西，则为负值；如果在以东，则为正值。小时(hh)必须在-12到14之间，分钟(mm)在0到59之间。例如，如果要将时区设置为新西兰(查塔姆群岛)，即``UTC+12:45``，则应将参数``<timezone>``设置为``1245``。更多信息请参考`UTC offset wiki <https://en.wikipedia.org/wiki/Time_zone#List_of_UTC_offsets>`_。

-  **[<SNTP server1>]**: 第一个SNTP服务器。
-  **[<SNTP server2>]**: 第二个SNTP服务器。
-  **[<SNTP server3>]**: 第三个SNTP服务器。

注意事项
""""""""

-  每次设置未指定任何服务器时，重新使用默认服务器"cn.ntp.org.cn"、"ntp.sjtu.edu.cn"和"us.pool.ntp.org"。服务器名称最多63字节。配置仅在本次运行期间生效。
-  ``OK`` 表示配置成功。启用后的首次同步成功时上报 ``+TIME_UPDATED``。
-  查询只返回偏移的整小时部分，AT+CIPSNTPTIME? 使用完整偏移。正偏移可带前导 ``+``，例如 ``+530`` 与 ``530`` 均为UTC+05:30，查询返回 ``5``。

示例
""""""""

::

    // 启用SNTP服务器，将时区设置为美国纽约(UTC–05:00)
    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"
    或
    AT+CIPSNTPCFG=1,-500,"0.pool.ntp.org","time.google.com"

    // 启用SNTP服务器，将时区设置为新西兰(查塔姆群岛，UTC+12:45)
    AT+CIPSNTPCFG=1,1245,"0.pool.ntp.org","time.google.com"

AT+CIPSNTPTIME
^^^^^^^^^^^^^^
功能：查询SNTP时间。

查询命令
""""""""

**命令：**

::

    AT+CIPSNTPTIME?

**响应：**

::

    +CIPSNTPTIME:<asctime style time>

    OK

注意事项
""""""""

-  asctime风格的时间在`asctime man page <https://linux.die.net/man/3/asctime>`_中定义。
-  启用配置存储时，固件保存 SNTP 同步后的 UTC 时间和时区，并在启动时恢复。首次同步后保存，之后的同步最多每小时写入一次。执行 AT+RST 前保存当前时间。断电期间的时间由下一次同步校准。
-  当BL61x进入轻睡眠或深度睡眠模式然后唤醒时，系统时间可能变得不准确。建议重新发送AT+CIPSNTPCFG命令从NTP服务器获取新时间。

示例
""""""""

::

    AT+CWMODE=1
    AT+CWJAP="AP_TEST","1234567890"
    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"
    AT+CIPSNTPTIME?
    +CIPSNTPTIME:Tue Oct 19 17:47:56 2021

    OK

    或

    AT+CWMODE=1
    AT+CWJAP="AP_TEST","1234567890"
    AT+CIPSNTPCFG=1,530
    AT+CIPSNTPTIME?
    +CIPSNTPTIME:Tue Oct 19 15:17:56 2021

    OK

AT+CIPSNTPINTV
^^^^^^^^^^^^^^
功能：查询/设置SNTP时间同步间隔。

查询命令
""""""""

**命令：**

::

    AT+CIPSNTPINTV?

**响应：**

::

    +CIPSNTPINTV:<interval second>

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPSNTPINTV=<interval second>

**响应：**

::

    OK

参数
""""""""

-  **<interval second>**: SNTP时间同步间隔，单位：秒，范围：[15,4294967]，默认值：300。

注意事项
""""""""

- 设置NTP时间同步请求的间隔；SNTP运行期间修改会重启同步服务。配置仅在本次运行期间生效。

示例
""""""""

::

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    OK

    // 每小时同步一次SNTP时间
    AT+CIPSNTPINTV=3600

    OK

AT+CIPRECONNINTV
^^^^^^^^^^^^^^^^
功能：查询/设置Wi-Fi透传模式下TCP/UDP/SSL的重连间隔。

查询命令
""""""""

**功能：**

查询Wi-Fi透传模式下的自动连接间隔。

**命令：**

::

    AT+CIPRECONNINTV?

**响应：**

::

    +CIPRECONNINTV:<interval>

    OK

设置命令
""""""""

**功能：**

设置Wi-Fi透传模式下TCP/UDP/SSL传输中断时的自动重连间隔。

**命令：**

::

    AT+CIPRECONNINTV=<interval>

**响应：**

::

    OK

参数
""""""""

-  **<interval>**: 自动重连之间的持续时间，单位：100毫秒，默认值：1，范围：[1,36000]。

注意事项
""""""""

-  AT+SYSSTORE=1且固件启用配置存储时，将此配置保存到非易失存储。

示例
""""""""

::

    AT+CIPRECONNINTV=10

AT+CIPRECVTYPE
^^^^^^^^^^^^^^
功能：按连接查询/设置套接字接收模式。

查询命令
""""""""

**命令：**

::

    AT+CIPRECVTYPE?

**响应：**

::

    +CIPRECVTYPE:<link_id>,<mode>

    OK

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPRECVTYPE=<mode>[,<data_len_report_mode>]

    // 多连接：(AT+CIPMUX=1)
    AT+CIPRECVTYPE=<link_id>,<mode>[,<data_len_report_mode>]

**响应：**

::

    OK

参数
""""""""

-  **<link_id>**: 连接ID，范围：0~4；多连接模式下5表示全部连接，包括后续建立的连接。查询时单连接返回ID 0，多连接返回各ID的配置。
-  **<mode>**: 接收模式，默认值：0。可在建立连接前或建立连接后设置。

   - 0: 主动接收，以 +IPD 头部和二进制载荷输出。TCP/SSL 每帧最多 2920 字节。UDP 每个报文对应一帧，载荷最多 5760 字节，超限时整包丢弃。载荷后不额外添加换行。
   - 1: 被动接收，数据保留在套接字接收缓冲区，使用AT+CIPRECVDATA读取。

-  **<data_len_report_mode>**: 被动模式下+IPD和+CIPRECVLEN的长度报告方式，省略时为0。

   - 0: 报告当前缓冲数据总长度。
   - 1: UDP报告下一数据报长度，TCP报告协议栈的首个可读数据块长度。

注意事项
""""""""

- 仅可在AT命令模式下设置。透传接收模式仅允许主动接收，不能切换为被动接收。
- 切换接收模式保留未读数据；切换为主动接收后，未读数据自动输出。AT+CIPDINFO控制主动接收头部是否包含远端地址和端口。
- 被动接收通知为``+IPD,<length>``或``+IPD,<link_id>,<length>``，以CR-LF结束，不包含地址和载荷。同一连接通知后不重复报告；读取后仍有数据时会再次通知。
- 缓冲满时TCP/SSL使用流量控制，UDP可能丢包。TCP窗口由SDK lwIP配置决定，默认套接字接收缓冲配置为5760字节。
- 远端断开后仍可读取缓存数据，读完后报告CLOSED；显式执行AT+CIPCLOSE或AT+CIPSERVER=0,1会丢弃未读数据。
- SSL长度优先采用已解密数据的可读长度，否则采用底层套接字长度，可能与实际可读取的明文长度不同。
- 配置仅在本次运行期间生效。

AT+CIPRECVMODE
^^^^^^^^^^^^^^
保留的全局兼容接口。新程序建议使用 ``AT+CIPRECVTYPE``。

::

    AT+CIPRECVMODE?
    +CIPRECVMODE:<mode>
    OK

    AT+CIPRECVMODE=<mode>
    OK

仅可在命令模式且没有已建立连接时设置。设置为被动接收时，还需满足 ``AT+CIPMODE=0``。
设置成功后统一更新所有连接槽位的接收模式，长度报告模式恢复为 0。
查询返回全局接收模式配置，各连接的实际模式通过 ``AT+CIPRECVTYPE?`` 查询。
AT+SYSSTORE=1且固件启用配置存储时，可保存全局接收模式。

AT+CIPRECVDATA
^^^^^^^^^^^^^^
功能：在被动接收模式下读取套接字数据。

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPRECVDATA=<len>[,<keep_datagram_integrity>]

    // 多连接：(AT+CIPMUX=1)
    AT+CIPRECVDATA=<link_id>,<len>[,<keep_datagram_integrity>]

**响应：**

::

    +CIPRECVDATA:<actual_len>,<data>

    OK

启用AT+CIPDINFO=1时返回：

::

    +CIPRECVDATA:<actual_len>,"<remote_ip>",<remote_port>,<data>

    OK

参数
""""""""

-  **<link_id>**: 多连接模式下的连接ID，范围：0~4。
-  **<len>**: 请求读取的数据长度，范围：1~0x7fffffff。可读数据不足时返回实际长度。
-  **<keep_datagram_integrity>**: 数据报完整性标志，默认值：0。

   - 0: 尽量读取不超过<len>的数据，UDP传输时可合并多个报文，最后一个报文的超出部分可能被丢弃。
   - 1: UDP传输时只读取一个完整报文；<len>不足时返回ERROR且保留报文。TCP按协议栈当前首块可读数据处理；SSL按可读明文处理，不保证TLS记录边界。

-  **<actual_len>**: 实际返回的二进制载荷字节数。
-  **<data>**: 接收到的数据，可包含NUL、逗号、冒号和CR/LF。
-  **<remote_ip>**、**<remote_port>**: 实际发送端地址和端口；合并多个UDP报文时显示第一个报文的来源。

注意事项
""""""""

- 需处于被动接收模式。主动模式、无效连接或无可读数据时返回ERROR。
- 读取前需申请<len>加响应头和结果码的内存；内存不足时返回ERROR且不消费数据。
- 主机应按<actual_len>读取载荷，再解析结果码，不能按行解析载荷。

AT+CIPRECVLEN
^^^^^^^^^^^^^
功能：查询套接字接收缓冲区的可读数据长度。

查询命令
""""""""

**命令：**

::

    AT+CIPRECVLEN?

**响应：**

单连接模式：

::

    +CIPRECVLEN:<data_len>

    OK

多连接模式，按连接ID返回五个字段：

::

    +CIPRECVLEN:<data_len0>,<data_len1>,<data_len2>,<data_len3>,<data_len4>,

    OK

参数
""""""""

-  **<data_len>**、**<data_len0>** ~ **<data_len4>**: 当前可读数据长度，单位：字节。多连接模式下未连接的字段留空，已连接但无数据时返回0。多连接响应以逗号结尾。单连接模式下无连接时返回 ``0``。

注意事项
""""""""

- 长度含义由AT+CIPRECVTYPE的 ``<data_len_report_mode>`` 决定。模式0报告总长度，模式1对UDP报告下一数据报长度，对TCP报告协议栈的首个可读数据块。
- SSL长度可能与实际可读取的明文长度不同。

AT+PING
^^^^^^^
功能：Ping远程主机。

设置命令
""""""""

**命令：**

::

    AT+PING=<"host">

**响应：**

::

    +PING:<time>

    OK

域名解析失败或Ping超时时返回：

::

    +PING:TIMEOUT

    ERROR

参数
""""""""

-  **<"host">**: 远程主机的IPv4地址、IPv6地址或域名，最多127字节。
-  **<time>**: 非负的Ping响应时间，单位：毫秒。

注意事项
""""""""

- 每次命令发送一个含64字节数据的ICMP Echo请求，响应超时为1000毫秒；此超时不包括DNS解析时间。
- 域名先通过DNS解析，优先使用IPv4。使用IPv6前需启用AT+CIPV6=1。
- 仅支持主机参数，不支持附加长度、次数、间隔或超时参数。

示例
""""""""

::

    AT+PING="192.168.1.1"
    AT+PING="www.google.com"
    AT+PING="240c::6666"

AT+CIPEVT
^^^^^^^^^
功能：开启或关闭以 +CIP 为前缀的事件消息通知。

设置命令
""""""""

**功能：**

开启或关闭以 +CIP 为前缀的事件消息通知。

**命令：**

::

    AT+CIPEVT=<enable>

**响应：**

::

    +CIPEVT

    OK

参数
""""""""

- **<enable>**: 开启或关闭以 +CIP 为前缀的事件消息通知。

   -  1: 启用 "+CIP" 事件打印。
   -  0: 禁用 "+CIP" 事件打印。

查询命令
""""""""

**功能：**

查询以 +CIP 为前缀的事件消息通知状态。

**命令：**

::

    AT+CIPEVT?

**响应：**

::

    +CIPEVT:<enable>

    OK


AT+CWEVT
^^^^^^^^
功能：开启或关闭以 +CW 为前缀的事件消息通知。

设置命令
""""""""

**功能：**

开启或关闭以 +CW 为前缀的事件消息通知。

**命令：**

::

    AT+CWEVT=<enable>

**响应：**

::

    +CWEVT

    OK

参数
""""""""

- **<enable>**: 开启或关闭以 +CW 为前缀的事件消息通知。

   -  1: 启用 "+CW" 事件打印。
   -  0: 禁用 "+CW" 事件打印。

查询命令
""""""""

**功能：**

查询以 +CW 为前缀的事件消息通知状态。

**命令：**

::

    AT+CWEVT?

**响应：**

::

    +CWEVT:<enable>

    OK


AT+CIPSSLCCONF
^^^^^^^^^^^^^^
功能：查询/设置 SSL 客户端配置。

查询命令
""""""""

**功能：**

查询 BFLB 作为 SSL 客户端时各连接的配置。

**命令：**

::

    AT+CIPSSLCCONF?

**响应：**

::

    +CIPSSLCCONF:<linkid>,<auth_mode>,<pki_number>,<ca_number>

    OK

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCCONF=<auth_mode>[,<pki_number>][,<ca_number>]

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCCONF=<linkid>,<auth_mode>[,<pki_number>][,<ca_number>]

**响应：**

::

    OK

参数
""""""""

- **<linkid>**: 连接 ID（0~max），用于多连接场景。max 默认为 5；设置为 max 时配置全部连接。查询时单连接返回 ID 0，多连接返回各 ID 的配置。
- **<auth_mode>**:

    - 0: 无认证，此时无需提供 <pki_number> 和 <ca_number>。
    - 1: 客户端提供证书供服务器验证。
    - 2: 客户端加载 CA 证书验证服务器证书。
    - 3: 双向认证。

- **<pki_number>**: 客户端证书和私钥索引，省略时为 0。分别读取 ``client_cert`` 命名空间的 ``client_cert.<pki_number>`` 和 ``client_key`` 命名空间的 ``client_key.<pki_number>``。
- **<ca_number>**: CA 证书索引，省略时为 0。读取 ``client_ca`` 命名空间的 ``client_ca.<ca_number>``。索引须为非负整数，生成的键名不得超过 15 字节。

示例
""""""""

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCCONF=3,0,0

    // 无认证 (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,0

    // 客户端认证 (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,1,0

    // 服务器认证 (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,2,,0

    // 双向认证 (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,3,0,0

    // 配置全部连接 (AT+CIPMUX=1)
    AT+CIPSSLCCONF=5,3,0,0


注意事项
""""""""

- 若需配置立即生效，请在建立 SSL 连接前执行此命令。
- 使用 ``AT+SYSMFG`` 更新 ``user_kv`` 中的证书，也可在构建时预置该分区。建立连接时加载所选证书，所需证书或私钥缺失、类型错误或无效时连接失败。
- 固件启用配置存储时，本命令始终保存配置。升级前保存的文件名配置不适用于索引格式，升级后需重新配置。
- 固件启用 ``CONFIG_MBEDTLS_HAVE_TIME_DATE`` 时，认证模式2或3会检查服务器证书有效期。建连前可通过AT+CIPSNTPCFG同步时间。



AT+CIPSSLCCIPHER
^^^^^^^^^^^^^^^^
功能：查询SSL客户端支持的密码套件并设置连接使用的套件列表。

查询命令
""""""""

**命令：**

::

    AT+CIPSSLCCIPHER?

**响应：**

::

    +CIPSSLCCIPHER:<idx>,<cipher_suite>

    OK

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCCIPHER=<counts>[,<cipher_suite>...]

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCCIPHER=<link ID>,<counts>[,<cipher_suite>...]

**响应：**

::

    OK

参数
""""""""

-  **<idx>**: 固件支持的密码套件序号，从0开始，每个套件单独输出一行。
-  **<link ID>**: 连接ID，范围：0~4；多连接模式下5表示全部连接。
-  **<counts>**: 后续密码套件数量，必须与实际参数个数一致。0表示清除自定义列表并使用默认套件；数量受整条AT命令256字节限制。
-  **<cipher_suite>**: 固件支持的TLS密码套件编号，可用十进制或带0x前缀的十六进制表示，范围：1~65535。

注意事项
""""""""

- 查询返回固件支持的全部套件，不返回某个连接当前选择的套件列表。
- 在建立SSL连接前设置；已建立连接继续使用原有套件。配置仅在本次运行期间生效。


AT+CIPSSLCCN
^^^^^^^^^^^^
功能：查询/设置SSL客户端校验服务器证书时使用的名称。

查询命令
""""""""

**命令：**

::

    AT+CIPSSLCCN?

**响应：**

::

    +CIPSSLCCN:<link ID>,<"common name">

    OK

设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCCN=<"common name">

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCCN=<link ID>,<"common name">

**响应：**

::

    OK

参数
""""""""

-  **<link ID>**: 连接ID，范围：0~4；多连接模式下5表示全部连接。查询时单连接返回ID 0，多连接返回各ID的配置。
-  **<"common name">**: 用于校验服务器证书的名称。空字符串清除此配置；长度最多254字节，并受整条AT命令256字节限制。

注意事项
""""""""

- 在建立SSL连接前设置。服务器证书校验需要AT+CIPSSLCCONF的认证模式为2或3，并配置有效CA证书。
- 此名称与AT+CIPSSLCSNI的SNI可分别设置；未配置此名称时，证书名称校验使用已配置的SNI。
- 配置仅在本次运行期间生效。


AT+CIPSSLCSNI
^^^^^^^^^^^^^
功能：查询/设置 SSL 客户端服务器名称指示（SNI）。

查询命令
""""""""

**功能：**

查询各连接的 SNI 配置。单连接模式返回 ID 0 的配置，多连接模式返回所有连接 ID 的配置；未配置 SNI 时返回空字符串。

**命令：**

::

    AT+CIPSSLCSNI?

**响应：**

::

    +CIPSSLCSNI:<link ID>,<"sni">

    OK


设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCSNI=<"sni">

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCSNI=<link ID>,<"sni">

**响应：**

::

    OK

参数
""""""""

- **<linkid>**: 连接 ID（0~max）。单连接模式下为 0；多连接模式下，max 表示配置全部连接，默认 max 为 5。
- **<"sni">**: ClientHello中的服务器名称指示，最多254字节，并受整条AT命令256字节限制；空字符串清除配置。未单独设置AT+CIPSSLCCN时，证书名称校验也使用此名称。


注意事项
""""""""

- 若需配置立即生效，请在建立 SSL 连接前执行此命令。
- AT+SYSSTORE=1时保存配置；空字符串同时删除已保存的SNI。SNI本身不要求文件系统，服务器证书校验需启用对应认证模式并配置CA证书。



AT+CIPSSLCALPN
^^^^^^^^^^^^^^
功能：查询/设置 SSL 客户端应用层协议协商（ALPN）。

查询命令
""""""""

**功能：**

查询 BFLB 作为 SSL 客户端时各连接的 ALPN 配置。

**命令：**

::

    AT+CIPSSLCALPN?

**响应：**

::

    +CIPSSLCALPN:<link ID>[,<"alpn">...]

    OK


设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCALPN=<counts>[,<"alpn">...]

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCALPN=<link ID>,<counts>[,<"alpn">...]

**响应：**

::

    OK

参数
""""""""

- **<linkid>**: 连接ID，范围：0~4；多连接模式下5表示配置全部连接。
- **<counts>**: ALPN 数量，范围：[0,5]。

    - 0: 清除 ALPN 配置。
    - [1,5]: 设置 ALPN 配置。

- **<"alpn">**: ClientHello 中的应用层协议协商字符串，长度受命令长度限制。


注意事项
""""""""

- 请在建立SSL连接前配置。未配置ALPN时，查询仅输出``+CIPSSLCALPN:<link ID>``。配置仅在本次运行期间生效。


AT+CIPSSLCPSK
^^^^^^^^^^^^^
功能：查询/设置 SSL 客户端预共享密钥（PSK）字符串格式。

查询命令
""""""""

**功能：**

查询 BFLB 作为 SSL 客户端时各连接的 PSK 配置。

**命令：**

::

    AT+CIPSSLCPSK?

**响应：**

::

    +CIPSSLCPSK:<link ID>,<"psk">,<"hint">

    OK


设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCPSK=<"psk">,<"hint">

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCPSK=<link ID>,<"psk">,<"hint">

**响应：**

::

    OK

参数
""""""""

- **<linkid>**: 连接 ID（0~max），用于多连接场景，max 默认为 5。设置为 max 时配置全部连接。查询统一使用 ``AT+CIPSSLCPSK?``；单连接返回 ID 0，多连接返回全部有效 ID。
- **<"psk">**: 字符串格式的预共享密钥，最大长度 32 字节。若包含 \0 字符，请使用 `AT+CIPSSLCPSKHEX`_ 命令。
- **<"hint">**: 预共享密钥标识，最大长度 32 字节。

示例
""""""""""

::

    // 单连接：(AT+CIPMUX=0)，预共享密钥为"psk"，标识为"myhint"
    AT+CIPSSLCPSK="psk","myhint"

    // 多连接：(AT+CIPMUX=1)，设置连接 0
    AT+CIPSSLCPSK=0,"psk","myhint"

    // 单连接模式清空预共享密钥和标识
    AT+CIPSSLCPSK="",""


注意事项
""""""""

- 若需配置立即生效，请在建立 SSL 连接前执行此命令。
- 将 <"psk"> 和 <"hint"> 同时设置为空字符串可清空客户端 PSK 配置。
- 建连时两个参数均为非空才启用PSK。


AT+CIPSSLCPSKHEX
^^^^^^^^^^^^^^^^
功能：查询/设置 SSL 客户端预共享密钥（PSK）十六进制格式。

查询命令
""""""""

**功能：**

查询设备作为 SSL 客户端时各连接的十六进制 PSK 配置。

**命令：**

::

    AT+CIPSSLCPSKHEX?

**响应：**

::

    +CIPSSLCPSKHEX:<link ID>,<"psk">,<"hint">

    OK


设置命令
""""""""

**命令：**

::

    // 单连接：(AT+CIPMUX=0)
    AT+CIPSSLCPSKHEX=<"psk">,<"hint">

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLCPSKHEX=<link ID>,<"psk">,<"hint">

**响应：**

::

    OK

参数
""""""""

- **<linkid>**: 连接 ID（0~max），用于多连接场景，max 默认为 5。设置为 max 时配置全部连接。查询时单连接返回 ID 0，多连接返回全部有效 ID。
- **<"psk">**: 十六进制格式的预共享密钥，最多 64 个十六进制字符（32 字节），字符数必须为偶数，其中 ``00`` 表示一个零字节。
- **<"hint">**: 预共享密钥标识，最大长度 32 字节。

注意事项
""""""""

- 与`AT+CIPSSLCPSK`_功能类似，但密钥只接受十六进制字符；零字节写为``00``，不接受字面字符串``\0``。
- 请在建立SSL连接前配置，仅在本次运行期间生效。二进制密钥含零字节时，字符串查询可能截断，应使用本命令查询完整十六进制值。
- 将 <"psk"> 和 <"hint"> 同时设置为空字符串可清空客户端 PSK 配置。
- 建连时两个参数均为非空才启用PSK。

示例
""""""""

::

    // 单连接：(AT+CIPMUX=0)，预共享密钥为"psk"，标识为"myhint"
    AT+CIPSSLCPSKHEX="70736b","myhint"

    // 多连接：(AT+CIPMUX=1)，预共享密钥为"psk"，标识为"myhint"
    AT+CIPSSLCPSKHEX=0,"70736b","myhint"

    // 单连接模式清空预共享密钥和标识
    AT+CIPSSLCPSKHEX="",""



AT+CIPSSLSCONF
^^^^^^^^^^^^^^
功能：查询/设置 SSL 服务器配置。

查询命令
""""""""

**功能：**

查询设备作为 SSL 服务器时的配置。

**命令：**

::

    AT+CIPSSLSCONF?

**响应：**

::

    +CIPSSLSCONF:<auth_mode>,"<cert_name>","<key_name>","<ca_name>"

    OK

设置命令
""""""""

**命令：**

::

    // 多连接：(AT+CIPMUX=1)
    AT+CIPSSLSCONF=<auth_mode>[,"<cert_name>"][,"<key_name>"][,"<ca_name>"]

**响应：**

::

    OK

参数
""""""""

- **<auth_mode>**:

   - 0: 清除已配置的证书、私钥和CA路径。
   - 1: 服务器加载 CA 证书，用于验证客户端提供的证书。
   - 2: 服务器提供自身证书，供客户端验证。
   - 3: 双向认证。

- **<cert_name>**: 证书文件名。
- **<key_name>**: 私钥文件名。
- **<ca_name>**: 服务器用于验证客户端的 CA 证书文件名。

示例
""""""""

::

    AT+CIPMUX=1

    // 清除证书配置
    AT+CIPSSLSCONF=0

    // 配置用于验证客户端的CA
    AT+CIPSSLSCONF=1,,,"ca_1.crt"

    // 配置服务器证书和私钥
    AT+CIPSSLSCONF=2,"server_1.crt","server_1.key"

    // 配置服务器证书、私钥和CA
    AT+CIPSSLSCONF=3,"server_1.crt","server_1.key","ca_1.crt"

注意事项
""""""""

- 若需配置立即生效，请在启动 SSL 服务器前执行此命令。
- 启动SSL服务器时，使用AT+CIPSERVER或AT+SAVETRANSLINK的 ``<CA enable>`` 参数决定是否验证客户端证书。
- AT+SYSSTORE=1且固件启用配置存储时会保存证书路径。


AT+CIPSSLSPSK
^^^^^^^^^^^^^
功能：查询/设置字符串格式的 SSL 服务器预共享密钥（PSK）。

查询命令
""""""""

**功能：**

查询设备作为 SSL 服务器时的 PSK 配置。

**命令：**

::

    AT+CIPSSLSPSK?

**响应：**

::

    +CIPSSLSPSK:<"psk">,<"hint">

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPSSLSPSK=<"psk">,<"hint">

**响应：**

::

    OK

参数
""""""""

- **<"psk">**: 字符串格式的预共享密钥。服务器缓冲区可完整保存最多31字节。
- **<"hint">**: 预共享密钥标识，最多完整保存31字节。

注意事项
""""""""

- 若需配置立即生效，请在建立 SSL 服务器连接前执行此命令。


AT+CIPSSLSPSKHEX
^^^^^^^^^^^^^^^^
功能：查询/设置十六进制格式的 SSL 服务器预共享密钥（PSK）。

查询命令
""""""""

**功能：**

查询设备作为 SSL 服务器时的十六进制 PSK 配置。

**命令：**

::

    AT+CIPSSLSPSKHEX?

**响应：**

::

    +CIPSSLSPSKHEX:<"psk">,<"hint">

    OK

设置命令
""""""""

**命令：**

::

    AT+CIPSSLSPSKHEX=<"psk">,<"hint">

**响应：**

::

    OK

参数
""""""""

- **<"psk">**: 十六进制格式的预共享密钥。使用偶数个有效十六进制字符，最多62个字符（31字节）。当前服务器实现按字符串保存解码后的密钥，含零字节的密钥无法完整保存。
- **<"hint">**: 预共享密钥标识，最多31字节。


AT+IPERF
^^^^^^^^
功能：测试 BFLB 独立模式下的吞吐量。

设置命令
""""""""

**命令：**

::

    AT+IPERF=<"direct">,<"type">[,<"ipaddr">][,<time>][,<port>]

**响应：**

::

    OK

参数
""""""""

- **<"direct">**: iperf 传输方向。"TX" 启动客户端，"RX" 启动监听服务器。
- **<"type">**: 连接类型，"TCP" 或 "UDP"。
- **<"ipaddr">**: 目标 IP 地址，TX 模式必填。RX 模式指定后续参数时，此位置留空。
- **<time>**: iperf 测试持续时间，默认 10 秒。
- **<port>**: iperf 端口号，默认 5001。


示例
""""""""

::

    AT+IPERF="RX","TCP"

    AT+IPERF="TX","TCP","192.168.1.2",1000

    AT+IPERF="TX","TCP","192.168.1.2",1000,5001


AT+IPERFSTOP
^^^^^^^^^^^^
功能：停止 BFLB 吞吐量测试。

执行命令
""""""""

**命令：**

::

    AT+IPERFSTOP

**响应：**

::

    OK

示例
""""""""

::

    AT+IPERF="TX","TCP","192.168.1.2",1000

    AT+IPERFSTOP


HTTP命令
--------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 25 75

   * - 指令
     - 描述
   * - `AT+HTTPCLIENT`_
     - 发送 HTTP 客户端请求
   * - `AT+HTTPGETSIZE`_
     - 获取 HTTP 资源大小
   * - `AT+HTTPCGET`_
     - 获取 HTTP 资源
   * - `AT+HTTPCPOST`_
     - 发送指定长度的 HTTP POST 数据
   * - `AT+HTTPCPUT`_
     - 发送指定长度的 HTTP PUT 数据
   * - `AT+HTTPURLCFG`_
     - 设置/获取长 HTTP URL
   * - `AT+HTTPCHEAD`_
     - 设置或查询全局 HTTP 请求头
   * - `AT+HTTPCFG`_
     - 按证书索引设置全局 HTTPS 认证
   * - `AT+HTTPCSNI`_
     - 设置或查询 HTTPS 服务器名称指示
   * - `AT+HTTPSSLCFG`_
     - 设置/获取 HTTPS 证书
   * - `AT+HTTPRECVMODE`_
     - 查询/设置套接字接收模式
   * - `AT+HTTPRECVDATA`_
     - 在被动接收模式下获取 HTTP 数据
   * - `AT+HTTPRECVLEN`_
     - 在被动接收模式下获取 HTTP 数据长度
   * - `AT+HTTPRECVBUF`_
     - 查询/设置 HTTP 接收缓冲区大小

HTTP命令说明
~~~~~~~~~~~~

AT+HTTPCLIENT
^^^^^^^^^^^^^
发送 HTTP 客户端请求。

设置命令
""""""""

**命令：**

::

    AT+HTTPCLIENT=<linkid>,<opt>,<content-type>,<"url">[,<"data">]
    AT+HTTPCLIENT=<opt>,[<content-type>],[<"url">],[<"host">],[<"path">],<transport_type>[,<"data">][,<"header">...]

**响应：**

**带连接 ID**

::

    OK

    +HTTPCGET:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>


    或


    +HTTPCPOST:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>


    或


    +HTTPCPUT:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>

**不带连接 ID**

::

    +HTTPCLIENT:<size>,<data>

    OK

HEAD 请求返回响应头。请求失败时返回 ``ERROR``。

参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID，范围 [0~2]。

- **<opt>**: HTTP 客户端请求方法：

  - 1: HEAD
  - 2: GET
  - 3: POST
  - 4: PUT
  - 5: DELETE（仅用于不带连接 ID 的格式）

- **<content-type>**: HTTP 客户端请求的数据类型：

  - 0: application/x-www-form-urlencoded
  - 1: application/json
  - 2: multipart/form-data
  - 3: text/xml

- **<url>**: HTTP/HTTPS 网址。

- **<host>**、**<path>**: 服务器地址和请求路径。使用完整 URL 时可留空。

- **<transport_type>**: 传输类型。1 表示 HTTP，2 表示 HTTPS。URL 非空时，以 URL 的协议为准。

- **<data>**: POST 请求数据。不带连接 ID 的 POST 请求必须填写此参数，其他请求不填写。

- **<header>**: HTTP 请求头，格式为 ``Name: value``。

- **<size>**: 本次返回的数据长度，单位：字节。

- **<err_code>**: 错误原因：
  - 0: 文件成功接收
  - 1: 未知错误
  - 2: 连接服务器失败
  - 3: 服务器主机名解析失败
  - 4: 远程服务器意外关闭连接
  - 5: 连接超时（服务器未及时响应）
  - 6: 服务器返回错误码
  - 7: 本地内存错误
  - 8: 本地中止
  - 9: 内容长度不匹配

注意事项
""""""""

- 若包含 URL 的完整命令长度超过 256 字节，请先使用 AT+HTTPURLCFG 命令预设 URL，再将本命令的 <"url"> 参数设为 ""。

- 不带连接 ID 时，URL 留空且提供主机和路径时使用主机和路径，三者均留空时使用 AT+HTTPURLCFG 设置的全局 URL。

- 不带连接 ID 时，Content-Type 参数可以留空。POST 请求默认使用 application/x-www-form-urlencoded。

- 该命令不支持重定向。从服务器获取状态码 301（永久重定向）或 302（临时重定向）后，AT 不会自动重定向到新 URL 地址。您可使用工具获取实际 URL，再通过本命令访问。

- 若包含 <"data"> 的完整命令长度超过 256 字节，请使用 AT+HTTPCPOST 命令。

- 带连接 ID 且启用被动模式时，数据通知为 +HTTPC:<linkid>,<size>。


示例
""""""""

::

    // HEAD 请求
    AT+HTTPCLIENT=0,1,0,"http://httpbin.org/get"

    // GET 请求
    AT+HTTPCLIENT=0,2,0,"http://httpbin.org/get"

    // POST 请求
    AT+HTTPCLIENT=0,3,0,"http://httpbin.org/post","field1=value1&field2=value2"

    // HTTPS HEAD 请求
    AT+HTTPCLIENT=0,1,0,"https://httpbin.org/get"


AT+HTTPGETSIZE
^^^^^^^^^^^^^^
获取 HTTP 资源大小。

设置命令
""""""""

**命令：**

::

    AT+HTTPGETSIZE=<linkid>,<"url">[,<timeout>]
    AT+HTTPGETSIZE=<"url">[,<tx_size>][,<rx_size>][,<timeout>]

**响应：**

**带连接 ID**

::

    OK

    +HTTPGETSIZE:<linkid>,<size>

    +HTTPSTATUS:<linkid>,<err_code>

**不带连接 ID**

::

    +HTTPGETSIZE:<size>

    OK

参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<url>**: HTTP/HTTPS 网址，字符串参数需用引号包裹。

- **<tx_size>**、**<rx_size>**: 单次发送和接收处理的最大长度，单位：字节，范围：[0,10240]，默认值：2048。0 表示使用默认值。

- **<timeout>**: 网络超时时间，单位：毫秒，默认值：5000，范围：[0,180000]。

- **<size>**: HTTP 资源大小，单位：字节。不带连接 ID 时，长度未知或使用分块传输时返回 0。


注意事项
""""""""

- 若包含 URL 的完整命令长度超过 256 字节，请先使用 AT+HTTPURLCFG 命令预设 URL，再将本命令的 <"url"> 参数设为 ""。

- 不带连接 ID 时，使用 GET 请求，超时时间为 0 表示使用默认值。


示例
""""""""

::

    AT+HTTPGETSIZE=0,"https://www.google.com/images/branding/googlelogo/2x/googlelogo_color_92x30dp.png"

    OK

    // 响应
    +HTTPGETSIZE:0,1575

    +HTTPSTATUS:0,0



AT+HTTPCGET
^^^^^^^^^^^
获取 HTTP 资源。

设置命令
""""""""

**命令：**

::

    AT+HTTPCGET=<linkid>,<"url">[,<timeout>]
    AT+HTTPCGET=<"url">[,<tx_size>][,<rx_size>][,<timeout>]

**响应：**

**带连接 ID**

::

    OK

    +HTTPCGET:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>

**不带连接 ID**

::

    +HTTPCGET:<size>,<data>

    OK

请求失败时返回 ``ERROR``。

参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<url>**: HTTP/HTTPS 网址，字符串参数需用引号包裹。

- **<tx_size>**、**<rx_size>**: 单次发送和接收处理的最大长度，单位：字节，范围：[0,10240]，默认值：2048。0 表示使用默认值。

- **<timeout>**: 网络超时时间，单位：毫秒，默认值：5000，范围：[0,180000]。

- **<size>**: 本次返回的数据长度，单位：字节。


注意事项
""""""""

- 若包含 URL 的完整命令长度超过 256 字节，请先使用 AT+HTTPURLCFG 命令预设 URL，再将本命令的 <"url"> 参数设为 ""。

- 不带连接 ID 时，超时时间为 0 表示使用默认值。

- 带连接 ID 且启用被动模式时，数据通知为 +HTTPC:<linkid>,<size>。


AT+HTTPCPOST
^^^^^^^^^^^^
发送指定长度的 HTTP POST 数据。

设置命令
""""""""

**命令：**

::

    AT+HTTPCPOST=<linkid>,<"url">,<length>
    AT+HTTPCPOST=<"url">,<length>[,<header_count>[,<"header">...]]

**响应：**

::

    OK

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。当输入数据长度达到 <length> 参数指定的长度时，传输开始。

若传输成功，AT 返回：

::

    SEND OK

否则返回：

::

    SEND FAIL

**不带连接 ID**

::

    +HTTPCPOST:<size>,<data>

    SEND OK

参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<url>**: HTTP/HTTPS 网址，字符串参数需用引号包裹。

- **<length>**: 需 POST 的 HTTP 数据长度，最大长度等于系统可分配的堆内存大小。

- **<header_count>**: 请求头个数，须与实际提供的请求头个数一致。默认值：0。

- **<header>**: HTTP 请求头，格式为 ``Name: value``。

- **<size>**: 本次返回的数据长度，单位：字节。

注意事项
""""""""

- 若包含 URL 的完整命令长度超过 256 字节，请先使用 AT+HTTPURLCFG 命令预设 URL，再将本命令的 <"url"> 参数设为 ""。

- 本命令默认的 content-type 类型为 application/x-www-form-urlencoded。

- 带连接 ID 且启用被动模式时，数据通知为 +HTTPC:<linkid>,<size>。

- 不带连接 ID 时，HTTP 状态码大于等于 400 返回 ``ERROR``。


AT+HTTPCPUT
^^^^^^^^^^^
发送指定长度的 HTTP PUT 数据。

设置命令
""""""""

**命令：**

::

    AT+HTTPCPUT=<linkid>,<"url">,<content_type>,<length>
    AT+HTTPCPUT=<"url">,<length>[,<header_count>[,<"header">...]]

**响应：**

::

    OK

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。当输入数据长度达到 <length> 参数指定的长度时，传输开始。

若传输成功，AT 返回：

::

    SEND OK

否则返回：

::

    SEND FAIL

**不带连接 ID**

::

    +HTTPCPUT:<size>,<data>

    SEND OK

参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<url>**: HTTP/HTTPS 网址，字符串参数需用引号包裹。

- **<content_type>**: HTTP 客户端请求的数据类型：
  - 0: application/x-www-form-urlencoded
  - 1: application/json
  - 2: multipart/form-data
  - 3: text/xml

- **<length>**: 需 PUT 的 HTTP 数据长度，最大长度等于系统可分配的堆内存大小。

- **<header_count>**: 请求头个数，须与实际提供的请求头个数一致。默认值：0。

- **<header>**: HTTP 请求头，格式为 ``Name: value``。

- **<size>**: 本次返回的数据长度，单位：字节。

注意事项
""""""""

- 若包含 URL 的完整命令长度超过 256 字节，请先使用 AT+HTTPURLCFG 命令预设 URL，再将本命令的 <"url"> 参数设为 ""。

- 不带连接 ID 时，默认 Content-Type 为 application/x-www-form-urlencoded。

- 带连接 ID 且启用被动模式时，数据通知为 +HTTPC:<linkid>,<size>。

- 不带连接 ID 时，HTTP 状态码大于等于 400 返回 ``ERROR``。


AT+HTTPURLCFG
^^^^^^^^^^^^^
设置/获取长 HTTP URL。

查询命令
""""""""

**命令：**

::

    AT+HTTPURLCFG=<linkid>?
    AT+HTTPURLCFG?

**响应：**

**带连接 ID**

::

    +HTTPURLCFG:<linkid>,<url length>,<url>

    OK

**不带连接 ID**

::

    +HTTPURLCFG:<url length>,<url>

    OK

未设置全局 URL 时，只返回 ``OK``。

设置命令
""""""""

**命令：**

::

    AT+HTTPURLCFG=<linkid>,<url length>
    AT+HTTPURLCFG=<url length>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的 URL，无需附加换行。

**带连接 ID，设置成功**

::

    SEND OK

**带连接 ID，设置失败**

::

    SEND FAIL

不带连接 ID 时，设置成功返回 ``SET OK``，失败返回 ``ERROR``。


参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<url length>**: HTTP URL 长度，单位：字节：

  - 0: 清除对应的 HTTP URL 配置，直接返回 ``OK``。
  - [8,8192]: 设置 HTTP URL 配置。

- **<url>**: HTTP/HTTPS URL 数据。

注意事项
""""""""

- 不带连接 ID 时设置全局 URL。使用全局 URL 时，请求的 URL 参数须留空，AT+HTTPCLIENT 的主机和路径参数也须留空。


AT+HTTPCHEAD
^^^^^^^^^^^^
设置/获取全局 HTTP 请求头。

查询命令
""""""""

**命令：**

::

    AT+HTTPCHEAD?

**响应：**

::

    +HTTPCHEAD:<index>,"<header>"

    OK

无全局请求头时只返回 ``OK``。

设置命令
""""""""

**命令：**

::

    AT+HTTPCHEAD=<length>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的一条请求头，无需附加换行。设置成功返回 ``OK``，失败返回 ``ERROR``。

参数
""""""""

- **<length>**: 请求头长度，单位：字节，范围：[0,65534]。0 表示清除全部全局请求头，并直接返回 ``OK``。
- **<index>**: 请求头序号，从 0 开始。
- **<header>**: HTTP 请求头，格式为 ``Name: value``。

注意事项
""""""""

- 设置时，名称及大小写相同的请求头会被替换。
- HTTP 和 HTTPS 请求优先使用全局配置中的同名请求头。名称匹配不区分大小写，多个同名字段以查询结果中的最后一项为准。
- 定长请求不支持自定义 ``Content-Length`` 和 ``Transfer-Encoding``。


AT+HTTPCFG
^^^^^^^^^^
设置全局 HTTPS 证书认证。

设置命令
""""""""

**命令：**

::

    AT+HTTPCFG=0
    AT+HTTPCFG=<auth_mode>,<pki_number>,<ca_number>

**响应：**

::

    OK

缺少所需凭据时返回 ``NO CERT FOUND``、``NO PRVT_KEY FOUND`` 或 ``NO CA FOUND``，随后返回 ``ERROR``。

参数
""""""""

- **<auth_mode>**: 认证模式。

  - 0: 不使用证书认证，只填写认证模式。
  - 1: 使用客户端证书和私钥。
  - 2: 使用 CA 证书校验服务端证书。
  - 3: 同时使用客户端证书、私钥和 CA 证书。

- **<pki_number>**: 客户端证书和私钥索引，模式 2 时填 0。
- **<ca_number>**: CA 证书索引，模式 1 时填 0。

注意事项
""""""""

- 此命令仅在启用 HTTPS 时可用。
- 使用 `AT+SYSMFG`_ 以二进制类型（8）写入凭据。

  - 客户端证书：命名空间 ``https_cert``，键名 ``https_cert.<pki_number>``。
  - 客户端私钥：命名空间 ``https_key``，键名 ``https_key.<pki_number>``。
  - CA 证书：命名空间 ``https_ca``，键名 ``https_ca.<ca_number>``。

- 模式 2 和 3 允许在服务端证书校验失败后继续连接。
- 配置在本次运行期间有效。`AT+HTTPSSLCFG`_ 仅覆盖指定连接的认证配置。重新设置 AT+HTTPCFG 会更新所有连接的认证配置。


AT+HTTPCSNI
^^^^^^^^^^^
设置/获取 HTTPS 服务器名称指示（SNI）。

查询命令
""""""""

**命令：**

::

    AT+HTTPCSNI?

**响应：**

::

    +HTTPCSNI:"<server_name>"

    OK

未设置时只返回 ``OK``。

设置命令
""""""""

**命令：**

::

    AT+HTTPCSNI=<"server_name">

**响应：**

::

    OK

参数
""""""""

- **<server_name>**: 后续 HTTPS 请求在 TLS 握手时发送的服务器名称。设置为空字符串时清除配置。

注意事项
""""""""

- 此命令仅在启用 HTTPS 时可用。


AT+HTTPSSLCFG
^^^^^^^^^^^^^
设置/获取 HTTPS 证书。

查询命令
""""""""

**命令：**

::

    AT+HTTPSSLCFG=0?

**响应：**

::

    +HTTPSSLCFG:<linkid>,<scheme>,[<"cert_file">][,<"key_file">][,<"ca_file">]

    OK

设置命令
""""""""

**命令：**

::

    AT+HTTPSSLCFG=<linkid>,<scheme>,[<"cert_file">][,<"key_file">][,<"ca_file">]

**响应：**

::

    OK


参数
""""""""
- **<linkid>**: HTTP 客户端请求的连接 ID。

- **<scheme>**:
  - 0: HTTPS 不验证证书。
  - 1: HTTPS 验证服务器证书。
  - 2: HTTPS 提供客户端证书。
  - 3: HTTPS 验证服务器证书并提供客户端证书。

- **<"cert_file">**: 证书文件名。

- **<"key_file">**: 私钥文件名。

- **<"ca_file">**: 客户端用于验证服务器的 CA 文件名。

AT+HTTPRECVMODE
^^^^^^^^^^^^^^^
功能：查询/设置HTTP接收模式。

查询命令
""""""""

**功能：**

查询HTTP接收模式。

**命令：**

::

    AT+HTTPRECVMODE?

**响应：**

::

    +HTTPRECVMODE:<mode>

    OK

设置命令
""""""""

**命令：**

::

    AT+HTTPRECVMODE=<mode>

**响应：**

::

    OK

参数
""""""""

- **<mode>**: HTTP数据的接收模式，默认值：0。
  - 0: 主动模式。BLC-AT会将所有接收到的HTTP数据立即通过“+HTTPC”头部发送至主机MCU。
  - 1: 被动模式。BLC-AT会将接收到的HTTP数据存储在内部缓冲区（HTTP接收缓冲区，默认1024字节），等待主机MCU读取。若缓冲区已满，套接字传输将被阻塞。

注意事项
""""""""

- 该参数适用于所有连接ID。
- <len>为缓冲区中套接字数据的总长度。
- 当收到+HTTPC通知后，需通过AT+HTTPRECVDATA命令读取数据，否则下一条+HTTPC通知将在当前数据读取完成后才会发送至主机MCU。
- 连接断开时，缓存数据仍会保留。

示例
""""""""

::

    AT+HTTPRECVMODE=1


AT+HTTPRECVBUF
^^^^^^^^^^^^^^
功能：查询/设置HTTP接收缓冲区大小。

设置命令
""""""""

**命令：**

::

    AT+HTTPRECVBUF=<size>

**响应：**

::

    +HTTPRECVBUF

    OK

参数
""""""""

- **<size>**: 设置缓冲区大小，单位：字节。

查询命令
""""""""

**命令：**

::

    AT+HTTPRECVBUF?

**响应：**

返回缓冲区大小，默认缓冲区大小为15360（该值不占用系统堆内存）。

::

    +HTTPRECVBUF:<size>

    OK

注意事项
""""""""

- 该值理论上限为lwip堆内存大小。


AT+HTTPRECVDATA
^^^^^^^^^^^^^^^
在被动接收模式下获取HTTP数据。

设置命令
""""""""

**命令：**

::

    AT+HTTPRECVDATA=<linkid>,<len>

**响应：**

::

    +HTTPRECVDATA:<actual_len>,<data>

    OK

参数
""""""""
- **<linkid>**: HTTP客户端请求的连接ID。
- **<len>**: 最大取值为0x7fffffff。若实际接收数据长度小于len，将返回实际长度。
- **<actual_len>**: 实际获取的数据长度。
- **<data>**: 需要获取的数据。

示例
""""""""

::

    AT+HTTPRECVMODE=1

    // 例如，主机MCU在连接0中收到100字节数据的通知，消息为“+HTTPC:0,100”。
    // 可通过以下命令读取这100字节数据：
    AT+HTTPRECVDATA=0,100


AT+HTTPRECVLEN
^^^^^^^^^^^^^^
功能：在被动接收模式下获取HTTP数据长度。

查询命令
""""""""

**功能：**

查询连接中缓存的完整数据长度。

**命令：**

::

    AT+HTTPRECVLEN=0?

**响应：**

::

    +HTTPRECVLEN:<linkid>,<data length of link>

    OK

示例
""""""""

::

    AT+HTTPRECVLEN=0?

    +HTTPRECVLEN:0,100

    OK


MQTT命令
--------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 25 75

   * - 指令
     - 描述
   * - `AT+MQTTUSERCFG`_
     - 获取/设置MQTT用户配置
   * - `AT+MQTTLONGCLIENTID`_
     - 设置长 MQTT 客户端 ID
   * - `AT+MQTTLONGUSERNAME`_
     - 设置长 MQTT 用户名
   * - `AT+MQTTLONGPASSWORD`_
     - 设置长 MQTT 密码
   * - `AT+MQTTCLIENTID`_
     - 获取/设置MQTT客户端ID
   * - `AT+MQTTUSERNAME`_
     - 获取/设置MQTT用户名
   * - `AT+MQTTPASSWORD`_
     - 获取/设置MQTT密码
   * - `AT+MQTTCONNCFG`_
     - 获取/设置MQTT连接配置
   * - `AT+MQTTALPN`_
     - 获取/设置MQTT应用层协议协商（ALPN）
   * - `AT+MQTTSNI`_
     - 获取/设置MQTT服务器名称指示（SNI）
   * - `AT+MQTTCONN`_
     - 连接到MQTT代理服务器
   * - `AT+MQTTPUB`_
     - 以字符串形式发布MQTT消息
   * - `AT+MQTTPUBRAW`_
     - 发布长MQTT消息
   * - `AT+MQTTSUB`_
     - 订阅MQTT主题
   * - `AT+MQTTUNSUB`_
     - 取消订阅MQTT主题
   * - `AT+MQTTCLEAN`_
     - 关闭MQTT连接


MQTT命令说明
~~~~~~~~~~~~
AT+MQTTUSERCFG
^^^^^^^^^^^^^^
获取/设置MQTT用户配置。

查询命令
""""""""

查询MQTT用户配置。

**命令：**

::

    AT+MQTTUSERCFG?

**响应：**

::

    +MQTTUSERCFG:<LinkID>,<scheme>,<"client_id">,<"username">,<"password">,<"cert_file">,<"key_file">,<"ca_file">

    OK


设置命令
""""""""

设置MQTT用户配置。

**命令：**

::

    AT+MQTTUSERCFG=<LinkID>,<scheme>,<"client_id">,<"username">,<"password">,<cert_key_ID>,<CA_ID>,<"path">
    AT+MQTTUSERCFG=<LinkID>,<scheme>,<"client_id">[,<"username">][,<"password">][,<"cert_file">][,<"key_file">][,<"ca_file">]

**响应：**

::

    OK

参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<scheme>**: 使用证书索引时，取值如下。

  - 1: 基于 TCP 的 MQTT。
  - 2: 基于 TLS 的 MQTT，不验证证书。
  - 3: 基于 TLS 的 MQTT，验证服务器证书。
  - 4: 基于 TLS 的 MQTT，提供客户端证书。
  - 5: 基于 TLS 的 MQTT，验证服务器证书并提供客户端证书。
  - 6: 基于 WebSocket（WS）的 MQTT。
  - 7: 基于加密 WebSocket（WSS）的 MQTT，不验证证书。
  - 8: 基于 WSS 的 MQTT，验证服务器证书。
  - 9: 基于 WSS 的 MQTT，提供客户端证书。
  - 10: 基于 WSS 的 MQTT，验证服务器证书并提供客户端证书。

  使用证书文件名时，取值 0 至 4，依次对应上表中的 1 至 5。

- **<client_id>**: MQTT 客户端 ID。使用证书索引时最大长度为 256 字节，使用证书文件名时为 23 字节。
- **<username>**、**<password>**: MQTT 用户名和密码。使用证书索引时最大长度各为 64 字节，使用证书文件名时各为 128 字节。使用证书索引且无需用户名或密码时，填空字符串。
- **<cert_key_ID>**: 客户端证书和私钥索引，仅支持 0。
- **<CA_ID>**: CA 证书索引，仅支持 0。
- **<path>**: WebSocket 请求路径，最大长度为 32 字节。使用 TCP 或 TLS 时填空字符串。
- **<cert_file>**: 客户端证书文件名。
- **<key_file>**: 客户端私钥文件名。
- **<ca_file>**: CA 证书文件名。

注意事项
""""""""

- 整个AT命令长度应小于256字节。
- 使用证书索引时，通过 `AT+SYSMFG`_ 以二进制类型（8）写入凭据。

  - 客户端证书：命名空间 ``mqtt_cert``，键名 ``mqtt_cert`` 或 ``mqtt_cert.0``。
  - 客户端私钥：命名空间 ``mqtt_key``，键名 ``mqtt_key`` 或 ``mqtt_key.0``。
  - CA 证书：命名空间 ``mqtt_ca``，键名 ``mqtt_ca`` 或 ``mqtt_ca.0``。

- 需要验证服务器证书时，请在连接前设置设备时钟。
- 模式 6 至 10 为预留模式。执行 AT+MQTTCONN 时返回 ``ERROR``。


AT+MQTTLONGCLIENTID
^^^^^^^^^^^^^^^^^^^
设置长 MQTT 客户端 ID。

设置命令
""""""""

**命令：**

::

    AT+MQTTLONGCLIENTID=<LinkID>,<length>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的客户端 ID，无需附加换行。设置成功返回 ``OK``。

参数
""""""""

- **<LinkID>**: 当前仅支持连接 ID 0。
- **<length>**: 客户端 ID 长度，单位：字节，范围：[1,1024]。

注意事项
""""""""

- 在 AT+MQTTUSERCFG 成功后、执行 AT+MQTTCONNCFG 或 AT+MQTTCONN 前设置。


AT+MQTTLONGUSERNAME
^^^^^^^^^^^^^^^^^^^
设置长 MQTT 用户名。

设置命令
""""""""

**命令：**

::

    AT+MQTTLONGUSERNAME=<LinkID>,<length>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的用户名，无需附加换行。设置成功返回 ``OK``。

参数
""""""""

- **<LinkID>**: 当前仅支持连接 ID 0。
- **<length>**: 用户名长度，单位：字节，范围：[1,1024]。

注意事项
""""""""

- 在 AT+MQTTUSERCFG 成功后、执行 AT+MQTTCONNCFG 或 AT+MQTTCONN 前设置。


AT+MQTTLONGPASSWORD
^^^^^^^^^^^^^^^^^^^
设置长 MQTT 密码。

设置命令
""""""""

**命令：**

::

    AT+MQTTLONGPASSWORD=<LinkID>,<length>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的密码，无需附加换行。设置成功返回 ``OK``。

参数
""""""""

- **<LinkID>**: 当前仅支持连接 ID 0。
- **<length>**: 密码长度，单位：字节，范围：[1,1024]。

注意事项
""""""""

- 在 AT+MQTTUSERCFG 成功后、执行 AT+MQTTCONNCFG 或 AT+MQTTCONN 前设置。


AT+MQTTCLIENTID
^^^^^^^^^^^^^^^
获取/设置MQTT客户端ID。

查询命令
""""""""

查询MQTT客户端ID。

**命令：**

::

    AT+MQTTCLIENTID?

**响应：**

::

    +MQTTCLIENTID:<LinkID>,<"client_id">

    OK

注意事项
""""""""

- 查询命令最大长度不超过128字节（受AT命令长度限制）。

设置命令
""""""""

设置MQTT客户端ID。

**命令：**

::

    AT+MQTTCLIENTID=<LinkID>,<length>

**响应：**

::

    OK

    >

此响应表示AT已准备好接收MQTT客户端ID，此时应输入客户端ID。当客户端ID长度达到<length>值时，系统返回：

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<length>**: MQTT客户端ID长度，范围：[1,23]。

注意事项
""""""""

  - AT+MQTTUSERCFG命令也可设置MQTT客户端ID，两者区别：
  - AT+MQTTLONGCLIENTID可设置较长的客户端ID（AT+MQTTUSERCFG命令长度受限）。
  - 需在设置AT+MQTTUSERCFG命令后设置AT+MQTTLONGCLIENTID。


AT+MQTTUSERNAME
^^^^^^^^^^^^^^^
获取/设置MQTT用户名。

查询命令
""""""""

查询MQTT用户名。

**命令：**

::

    AT+MQTTUSERNAME?

**响应：**

::

    +MQTTUSERNAME:<LinkID>,<"user_name">

    OK

注意事项
""""""""

- 查询命令最大长度不超过128字节（受AT命令长度限制）。

设置命令
""""""""

设置MQTT用户名。

**命令：**

::

    AT+MQTTUSERNAME=<LinkID>,<length>

**响应：**

::

    OK

    >

此响应表示AT已准备好接收MQTT用户名，此时应输入用户名。当用户名长度达到<length>值时，系统返回：

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<length>**: MQTT用户名长度，范围：[1,128]。

注意事项
""""""""

- AT+MQTTUSERCFG命令也可设置MQTT用户名，两者区别：
  - AT+MQTTLONGUSERNAME可设置较长的用户名（AT+MQTTUSERCFG命令长度受限）。
  - 需在设置AT+MQTTUSERCFG命令后设置AT+MQTTLONGUSERNAME。


AT+MQTTPASSWORD
^^^^^^^^^^^^^^^
获取/设置MQTT密码。

查询命令
""""""""

查询MQTT密码。

**命令：**

::

    AT+MQTTPASSWORD?

**响应：**

::

    +MQTTPASSWORD:<LinkID>,<"password">

    OK

注意事项
""""""""

- 查询命令最大长度不超过128字节（受AT命令长度限制）。

设置命令
""""""""

设置MQTT密码。

**命令：**

::

    AT+MQTTPASSWORD=<LinkID>,<length>

**响应：**

::

    OK

    >

此响应表示AT已准备好接收MQTT密码，此时应输入密码。当密码长度达到<length>值时，系统返回：

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<length>**: MQTT密码长度，范围：[1,128]。

注意事项
""""""""

- AT+MQTTUSERCFG命令也可设置MQTT密码，两者区别：
  - AT+MQTTLONGPASSWORD可设置较长的密码（AT+MQTTUSERCFG命令长度受限）。
  - 需在设置AT+MQTTUSERCFG命令后设置AT+MQTTLONGPASSWORD。

AT+MQTTCONNCFG
^^^^^^^^^^^^^^
获取/设置MQTT连接配置。

查询命令
""""""""

查询MQTT连接配置。

**命令：**

::

    AT+MQTTCONNCFG?

**响应：**

::

    +MQTTCONNCFG:<LinkID>,<keepalive>,<disable_clean_session>,<"lwt_topic">,<"lwt_msg">,<lwt_qos>,<lwt_retain>

    OK


设置命令
""""""""

设置MQTT连接配置。

**命令：**

::

    AT+MQTTCONNCFG=<LinkID>,<keepalive>,<disable_clean_session>,<"lwt_topic">,<"lwt_msg">,<lwt_qos>,<lwt_retain>

**响应：**

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<keepalive>**: MQTT心跳超时时间，单位：秒，范围[0,7200]。默认值为0，会被强制改为120秒。
- **<disable_clean_session>**: 设置MQTT Clean Session。关于此参数的详细信息，请参考MQTT 3.1.1版本中的Clean Session部分。
  - 0: 启用Clean Session
  - 1: 禁用Clean Session
- **<lwt_topic>**: LWT（遗嘱）消息主题，最大长度：128字节。
- **<lwt_msg>**: LWT消息，最大长度：128字节。
- **<lwt_qos>**: LWT QoS等级，可设置为0、1或2，默认：0。
- **<lwt_retain>**: LWT保留标志，可设置为0或1，默认：0。


AT+MQTTALPN
^^^^^^^^^^^
获取/设置MQTT应用层协议协商（ALPN）。

查询命令
""""""""

查询MQTT应用层协议协商（ALPN）。

**命令：**

::

    AT+MQTTALPN?

**响应：**

::

    +MQTTALPN:<LinkID>[,<"alpn">][,<"alpn">][,<"alpn">]

    OK


设置命令
""""""""

设置MQTT应用层协议协商（ALPN）。

**命令：**

::

    AT+MQTTALPN=<LinkID>,<alpn_counts>[,<"alpn">...]

**响应：**

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<alpn_counts>**: ALPN 字符串的数量，范围为 0 到 5，须与传入的字符串数量一致。

  - 0: 清除MQTT ALPN配置。
  - [1,5]: 设置MQTT ALPN配置。
- **<"alpn">**: 可在ClientHello中向服务器发送多个ALPN。

注意事项
""""""""

- 整个AT命令长度应小于256字节。
- MQTT ALPN 在 MQTT over TLS 连接的握手阶段生效。
- 须在成功执行 ``AT+MQTTUSERCFG`` 后、执行 ``AT+MQTTCONNCFG`` 或 ``AT+MQTTCONN`` 前设置 ``AT+MQTTALPN``。
- ``AT+MQTTCLEAN`` 成功后会清除 ALPN 配置。


示例
""""""""

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTALPN=0,2,"mqtt-ca.cn","mqtt-ca.us"

    AT+MQTTCONN=0,"192.168.31.112",8883,1


AT+MQTTSNI
^^^^^^^^^^
获取/设置MQTT服务器名称指示（SNI）。

查询命令
""""""""

查询MQTT服务器名称指示（SNI）。

**命令：**

::

    AT+MQTTSNI?

**响应：**

::

    +MQTTSNI:<LinkID>,<"sni">

    OK


设置命令
""""""""

设置MQTT服务器名称指示（SNI）。

**命令：**

::

    AT+MQTTSNI=<LinkID>,<"sni">

**响应：**

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<"sni">**: MQTT服务器名称指示，可在ClientHello中发送至服务器。

注意事项
""""""""

- 整个AT命令长度应小于256字节。
- MQTT SNI 在 TLS 握手阶段生效。
- 在 ``AT+MQTTUSERCFG`` 成功后，执行 ``AT+MQTTCONNCFG`` 或 ``AT+MQTTCONN`` 前设置。


示例
""""""""

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTSNI=0,"my_specific_prefix.iot.my_aws_region.amazonaws.com"

    AT+MQTTCONN=0,"192.168.31.112",8883,1


AT+MQTTCONN
^^^^^^^^^^^
连接到MQTT代理服务器。

查询命令
""""""""

查询已连接的MQTT代理服务器。

**命令：**

::

    AT+MQTTCONN?

**响应：**

::

    +MQTTCONN:<LinkID>,<state>,<scheme>,<"host">,<"port">,<"path">,<reconnect>

    OK


设置命令
""""""""

连接到MQTT代理服务器。

**命令：**

::

    AT+MQTTCONN=<LinkID>,<"host">,<port>,<reconnect>[,<timeout_ms>]

**响应：**

::

    +MQTTCONNECTED:<LinkID>,<scheme>,<"host">,<"port">,<"path">,<reconnect>

    OK

连接断开时上报：

::

    +MQTTDISCONNECTED:<LinkID>


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<"host">**: MQTT代理服务器域名，最大长度：128字节。
- **<port>**: MQTT代理服务器端口，最大值：65535。
- **<timeout_ms>**: 建连超时时间，单位：毫秒，范围：[3000,60000]，默认值：15000。
- **<reconnect>**:
  - 0: MQTT不会自动重连。若连接建立后断开，无法使用此命令重建连接，需先发送AT+MQTTCLEAN=0清除连接，重新配置参数后再建立新连接。
  - 1: MQTT会自动重连，需占用更多资源。
- **<state>**:
  - 0: MQTT未初始化
  - 1: 已设置AT+MQTTUSERCFG
  - 2: 已设置AT+MQTTCONNCFG
  - 3: 连接已断开
  - 4: 连接已建立
  - 5: 已连接，但未订阅任何主题
  - 6: 已连接，并订阅了MQTT主题
- **<scheme>**: `AT+MQTTUSERCFG`_ 中使用证书索引的传输模式，范围：[1,10]。状态为 0 时返回 0。
- **<path>**: AT+MQTTUSERCFG 中设置的请求路径。连接前查询时主机、端口和路径均为空字符串。

注意事项
""""""""

- 建连失败且查询状态为 2 时，可使用当前配置重试。
- 启用 AT+SYSLOG=1 时，建连超时返回 ``ERR CODE:0x010a6057`` 和 ``ERROR``。
- 启用 AT+SYSLOG=1 时，传输错误或客户端 ID 被拒绝时可上报 ``+MQTTERR``。

  ::

      +MQTTERR:<LinkID>,<error_type>,<connect_return_code>,<reserved>,<tls_err>,<cert_flags>,<sock_errno>

  - **<error_type>**: 1 表示传输错误，2 表示服务器拒绝连接。
  - **<connect_return_code>**: MQTT 建连返回码。服务器拒绝客户端 ID 时为 ``0x2``。
  - **<reserved>**: 保留字段，固定为 ``0x0``。
  - **<tls_err>**: TLS 错误码。
  - **<cert_flags>**: 证书校验标志。
  - **<sock_errno>**: 套接字错误码。


AT+MQTTPUB
^^^^^^^^^^
以字符串形式发布MQTT消息。

设置命令
""""""""

**功能：**

以字符串形式向指定主题发布MQTT消息。若发布数据量较大，单个AT命令长度超过256字节的阈值时，请使用AT+MQTTPUBRAW命令。

**命令：**

::

    AT+MQTTPUB=<LinkID>,<"topic">,<"data">,<qos>,<retain>[,<timeout_ms>]

**响应：**

::

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<"topic">**: MQTT主题，最大长度：128字节。
- **<"data">**: 字符串形式的MQTT消息。
- **<qos>**: 消息QoS等级，可设置为0、1或2，默认：0。
- **<retain>**: 保留标志。
- **<timeout_ms>**: 发布超时时间，单位：毫秒，范围：[3000,60000]，默认值：15000。


注意事项
""""""""

- 整个AT命令长度应小于256字节。
- 此命令无法发送\0数据。若需要发送\0，请使用AT+MQTTPUBRAW命令。


示例
""""""""

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTALPN=0,2,"mqtt-ca.cn","mqtt-ca.us"

    AT+MQTTCONN=0,"192.168.31.112",8883,1

    AT+MQTTPUB=0,"topic","\"{\"timestamp\":\"20201121085253\"}\"",0,0  // 发送此命令时，请注意特殊字符是否需要转义。


AT+MQTTPUBRAW
^^^^^^^^^^^^^
发布长MQTT消息。

设置命令
""""""""

**功能：**

向指定主题发布长MQTT消息。若发布数据量较小，单个AT命令长度不超过256字节的阈值，也可使用AT+MQTTPUB命令。

**命令：**

::

    AT+MQTTPUBRAW=<LinkID>,<"topic">,<length>,<qos>,<retain>[,<timeout_ms>]

**响应：**

::

    OK

    >

符号>表示AT已准备好接收串口数据，此时可输入数据。当达到<length>参数指定的消息长度时，开始传输。

若传输成功，AT返回：

::

    +MQTTPUB:OK

否则返回：

::

    +MQTTPUB:FAIL


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<"topic">**: MQTT主题，最大长度：128字节。
- **<length>**: MQTT 消息长度，最大值取决于可用内存和 MQTT 报文长度上限。
- **<qos>**: 发布消息的QoS等级，可设置为0、1或2，默认：0。
- **<retain>**: 保留标志。
- **<timeout_ms>**: 发布超时时间，单位：毫秒，范围：[3000,60000]，默认值：15000。收齐串口数据后开始计时。


AT+MQTTSUB
^^^^^^^^^^
订阅MQTT主题。

查询命令
""""""""

查询已订阅的MQTT主题。

**命令：**

::

    AT+MQTTSUB?

**响应：**

::

    +MQTTSUB:<LinkID>,<state>,<"topic1">,<qos>

    +MQTTSUB:<LinkID>,<state>,<"topic2">,<qos>

    +MQTTSUB:<LinkID>,<state>,<"topic3">,<qos>

    ...

    OK


设置命令
""""""""

**功能：**

以指定QoS订阅MQTT主题，支持订阅多个主题。

**命令：**

::

    AT+MQTTSUB=<LinkID>,<"topic">,<qos>[,<timeout_ms>]

**响应：**

::

    OK

若主题已被订阅，将提示：

::

    ALREADY SUBSCRIBE

    OK

当AT接收到已订阅主题的MQTT消息时，将提示：

::

    +MQTTSUBRECV:<LinkID>,<"topic">,<data_length>,<data>

参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<state>**:
  - 0: MQTT未初始化
  - 1: 已设置AT+MQTTUSERCFG
  - 2: 已设置AT+MQTTCONNCFG
  - 3: 连接已断开
  - 4: 连接已建立
  - 5: 已连接，但未订阅任何主题
  - 6: 已连接，并订阅了MQTT主题
- **<topic>**: 订阅的主题
- **<qos>**: 订阅的QoS等级
- **<timeout_ms>**: 订阅超时时间，单位：毫秒，范围：[3000,60000]，默认值：15000。

注意事项
""""""""

- QoS 0 在发出订阅报文后返回 ``OK``。QoS 1 和 2 在收到订阅确认后返回 ``OK``。
- 最大接收报文长度为 3072 字节，包括主题和报文头。


AT+MQTTUNSUB
^^^^^^^^^^^^
取消订阅MQTT主题。

设置命令
""""""""

**功能：**

取消客户端对指定主题的订阅。可多次调用此命令取消不同主题的订阅。

**命令：**

::

    AT+MQTTUNSUB=<LinkID>,<"topic">[,<timeout_ms>]

**响应：**

::

    OK

若主题未被订阅，将提示：

::

    NO UNSUBSCRIBE

    OK


参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。
- **<topic>**: MQTT主题，最大长度：128字节。
- **<timeout_ms>**: 退订超时时间，单位：毫秒，范围：[3000,60000]，默认值：15000。

注意事项
""""""""

- 发布、订阅或退订等待 MQTT 确认超时时，命令返回失败，连接仍可使用。


AT+MQTTCLEAN
^^^^^^^^^^^^
关闭MQTT连接。

设置命令
""""""""

**功能：**

关闭MQTT连接并释放资源。

**命令：**

::

    AT+MQTTCLEAN=<LinkID>

**响应：**

::

    OK

参数
""""""""

- **<LinkID>**: 当前仅支持连接ID 0。

WebSocket命令
-------------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 25 75

   * - 指令
     - 描述
   * - `AT+WSCFG`_
     - 设置WebSocket连接配置
   * - `AT+WSHEAD`_
     - 查询/设置WebSocket请求头
   * - `AT+WSOPEN`_
     - 查询/建立WebSocket连接
   * - `AT+WSSEND`_
     - 发送WebSocket数据
   * - `AT+WSDATAFMT`_
     - 设置WebSocket数据上报格式
   * - `AT+WSCLOSE`_
     - 关闭WebSocket连接

WebSocket命令说明
~~~~~~~~~~~~~~~~~
AT+WSCFG
^^^^^^^^
设置WebSocket连接配置。

设置命令
""""""""

**命令：**

::

    AT+WSCFG=<link_id>,<ping_intv_sec>,<ping_timeout_sec>[,<buffer_size>[,<auth_mode>[,<pki_number>,<ca_number>]]]

**响应：**

::

    OK

参数
""""""""

- **<link_id>**: 连接ID，范围：[0,2]。
- **<ping_intv_sec>**: Ping间隔，单位：秒，范围：[1,7200]。
- **<ping_timeout_sec>**: Pong等待时间，单位：秒，范围：[1,7200]。
- **<buffer_size>**: 缓冲区大小，单位：字节，范围：[1,16384]，默认值：1024。
- **<auth_mode>**: WSS证书认证模式，默认值：0。

  - 0: 不使用证书认证。
  - 1: 使用客户端证书和私钥。
  - 2: 使用CA证书校验服务端证书。
  - 3: 使用客户端证书、私钥和CA证书。

- **<pki_number>**: 客户端证书和私钥索引，模式2时填0。
- **<ca_number>**: CA证书索引，模式1时填0。

注意事项
""""""""

- 模式0省略两个证书索引。模式1至3填写两个索引，证书通过 `AT+SYSMFG`_ 写入。
- 认证配置在下一次建立WSS连接时生效。
- Ping间隔、Pong等待时间和缓冲区大小为预留参数。


AT+WSHEAD
^^^^^^^^^
查询/设置全局WebSocket请求头。

查询命令
""""""""

**命令：**

::

    AT+WSHEAD?

**响应：**

::

    +WSHEAD:<index>,"<header>"

    OK

设置命令
""""""""

**命令：**

::

    AT+WSHEAD=<req_header_len>

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的一条请求头，无需附加换行。设置成功返回 ``OK``。

参数
""""""""

- **<req_header_len>**: 请求头长度，单位：字节。0表示清除全部请求头并直接返回 ``OK``。
- **<index>**: 请求头序号，从0开始。
- **<header>**: 请求头，格式为 ``Name: value``。

注意事项
""""""""

- 请求头用于后续建立的WebSocket连接。握手请求受缓冲区大小限制。


AT+WSOPEN
^^^^^^^^^
查询/建立WebSocket连接。

查询命令
""""""""

**命令：**

::

    AT+WSOPEN?

**响应：**

::

    +WSOPEN:<link_id>,<state>,"<uri>"

    OK

设置命令
""""""""

**命令：**

::

    AT+WSOPEN=<link_id>,<"uri">[,<"subprotocol">][,<timeout_ms>][,<"auth">]

**响应：**

::

    +WS_CONNECTED:<link_id>

    OK

参数
""""""""

- **<link_id>**: 连接ID，范围：[0,2]。
- **<state>**: 连接状态。0表示已断开，2表示已连接。
- **<uri>**: WebSocket地址，支持 ``ws://`` 和 ``wss://``。
- **<subprotocol>**: WebSocket子协议。
- **<timeout_ms>**: 连接等待时间，单位：毫秒，范围：[1,180000]，默认值：15000。
- **<auth>**: ``Authorization`` 请求头的值。填写此参数时须指定 ``<timeout_ms>``。


AT+WSSEND
^^^^^^^^^
发送WebSocket数据。

设置命令
""""""""

**命令：**

::

    AT+WSSEND=<link_id>,<length>[,<opcode>][,<timeout_ms>][,<fin>]

**响应：**

::

    OK

    >

收到 ``>`` 后输入指定长度的数据。发送成功返回 ``SEND OK``。

参数
""""""""

- **<link_id>**: 连接ID，范围：[0,2]。
- **<length>**: 发送长度，单位：字节，范围：[0,16384]。长度为0时直接发送空帧。
- **<opcode>**: 帧操作码，范围：[0,15]，默认值：1。0表示连续帧，1表示文本帧，2表示二进制帧。
- **<timeout_ms>**: 发送超时时间，单位：毫秒，范围：[0,60000]，默认值：10000。
- **<fin>**: 结束标志，范围：[0,1]，默认值：1。

注意事项
""""""""

- 操作码大于2时，结束标志须为1。
- 发送最后一个连续帧时，将 ``<length>`` 设为0、``<opcode>`` 设为0、``<fin>`` 设为1。


AT+WSDATAFMT
^^^^^^^^^^^^
设置WebSocket数据上报格式。

设置命令
""""""""

**命令：**

::

    AT+WSDATAFMT=<link_id>,[<meta_data_level>],[<meta_data_mask>]

**响应：**

::

    OK

参数
""""""""

- **<link_id>**: 连接ID，范围：[0,2]。
- **<meta_data_level>**: 上报级别，范围：[0,2]，默认值：0。此参数预留。
- **<meta_data_mask>**: 上报字段掩码，范围：[1,63]，默认值：48（0x30）。

  - 0x01: 操作码，预留。
  - 0x02: FIN结束标志。
  - 0x04: 帧负载总长度，预留。
  - 0x08: 帧负载偏移，预留。
  - 0x10: 本次上报的数据长度，单位：字节。
  - 0x20: 上报末尾附加CR-LF。

注意事项
""""""""

- 恢复默认格式时，将两个可选字段留空并保留逗号。
- 数据上报格式为 ``+WS_DATA:<link_id>[,<fin>][,<length>],<data>``。


AT+WSCLOSE
^^^^^^^^^^
关闭WebSocket连接并清除该连接的配置。

设置命令
""""""""

**命令：**

::

    AT+WSCLOSE=<link_id>

**响应：**

::

    OK

参数
""""""""

- **<link_id>**: 连接ID，范围：[0,2]。

注意事项
""""""""

- 此命令直接断开传输连接。


经典蓝牙命令
------------

开启 ``CONFIG_ATMODULE_BT_CLASSIC`` 编译经典蓝牙命令。
``CONFIG_ATMODULE_BT_SPP`` 控制串口协议（SPP）命令。

.. list-table::
   :header-rows: 1
   :widths: 50 50

   * - 指令
     - 描述
   * - ``AT+BTINIT?``、``AT+BTINIT=<enable>``
     - 查询、启用（1）或停用（0）经典蓝牙。
   * - ``AT+BTNAME?``、``AT+BTNAME="<name>"``
     - 查询或设置设备名称，最长 32 字节。``AT+SYSSTORE=1`` 时保存修改。
   * - ``AT+BTSCANMODE=<mode>``
     - 设置关闭（0）、可连接（1）、可发现且可连接（2）或仅可发现（3）。
   * - ``AT+BTSTARTDISC=<mode>,<duration>,<count>``
     - 搜索附近设备，模式为通用（0）或有限（1）。时长范围为 1 至 48，单位为 1.28 秒。
       结果在 ``OK`` 之前上报，每轮最多 16 条。数量为 0 时使用整个结果缓存。
   * - ``AT+BTCOD=<major>,<minor>,<service>``
     - 设置设备类别。三个字段的范围分别为 0–31、0–63 和 0–2047。
   * - ``AT+BTTXPWR=<br_power>,<edr_power>``
     - 启用经典蓝牙后设置 BR 和 EDR 的目标发射功率，单位为 dBm。
       BR 支持 0–10，EDR 支持 0–8。单个参数取 ``0xFF``（255）时保留该项当前设置。
       两项均为 ``0xFF`` 时返回 ``ERROR``。
   * - ``AT+BTSECPARAM?``、``AT+BTSECPARAM=<io_cap>,<pin_type>,"<pin>"``
     - 查询或设置经典蓝牙配对参数。查询返回 ``+BTSECPARAM:<io_cap>,<pin_type>,"<pin>"``。
   * - ``AT+BTKEYREPLY=0,<passkey>``
     - 收到 ``+BTKEYREQ`` 后，应答 0～999999 的十进制配对密钥。
   * - ``AT+BTPINREPLY=0,"<pin>"``
     - 收到 ``+BTPINREQ`` 后，应答 1～16 字节的传统配对 PIN。
   * - ``AT+BTSECCFM=0,<accept>``
     - 接受（1）或拒绝（0）由 ``+BTCFMREQ`` 上报的配对请求。
   * - ``AT+BTENCDEV?``
     - 查询经典蓝牙绑定，返回 ``+BTENCDEV:<index>,"<address>"``。
   * - ``AT+BTENCCLEAR=<index>``、``AT+BTENCCLEAR``
     - 按索引删除一条经典蓝牙绑定，或清除全部经典蓝牙绑定。
   * - ``AT+BTSPPINIT?``、``AT+BTSPPINIT=<role>``
     - 查询或设置停用（0）、客户端（1）或服务端（2）。切换角色前先停用 SPP。
   * - ``AT+BTSPPSTART``
     - 在服务端角色接受 SPP 连接。可用 ``AT+BTSCANMODE=2`` 使设备可发现、可连接。
   * - ``AT+BTSPPCONN?``、``AT+BTSPPCONN=0,<security>,"<address>"``
     - 查询当前 SPP 连接或由客户端发起连接。安全模式支持 0（无加密要求）、
       0x0036（54，要求链路加密）和 0x3000（12288，要求链路加密和认证）。
       认证需要满足要求的链路密钥或配对方式。
   * - ``AT+BTSPPDISCONN=0``
     - 关闭 SPP 会话，保留共享的经典蓝牙 ACL 链路。
   * - ``AT+BTSPPSEND=0,<length>``、``AT+BTSPPSEND``
     - 在 ``>`` 提示后发送指定字节数，或进入串口透传。

使用安全命令前，先用 ``AT+BTINIT=1`` 启用经典蓝牙。
IO 能力为 0（仅显示）、1（显示并可确认或拒绝）、2（仅键盘输入）或 3（无输入输出）。
PIN 类型为 0 时，在配对时请求输入 PIN，并忽略设置命令中的 PIN 字符串。
类型为 1 时，自动使用设置的 1～16 字节 PIN。需要认证的传统配对要求使用 16 字节 PIN。
关闭经典蓝牙时会重置配对参数。

BLE 和经典蓝牙共用认证回调。两者同时使用时，先初始化 BLE 并配置其 IO 能力，再配置经典蓝牙。
例如，两者均可设置为显示并可确认或拒绝。设置不兼容时返回 ``ERROR``。未设置经典蓝牙 IO 能力时，
查询返回根据当前回调得出的能力值。

收到配对上报后，按以下方式处理。

- ``+BTKEYREQ:"<address>"`` 请求用 ``AT+BTKEYREPLY`` 输入配对密钥。
- ``+BTPINREQ:"<address>"`` 请求用 ``AT+BTPINREPLY`` 输入 PIN。
- ``+BTCFMREQ:"<address>",<passkey>`` 请求用 ``AT+BTSECCFM`` 确认或拒绝。
  Just Works 确认请求的密钥字段为 ``000000``。
- ``+BTKEYNTF:0,<passkey>`` 显示需要在对端输入的配对密钥。

绑定索引从 0 开始，删除后可能发生变化。按索引删除前请先查询列表。
删除绑定时可能会断开对应的经典蓝牙连接。

``AT+BTSPPCONN`` 先返回 ``OK``。客户端达到请求的安全等级后才打开 RFCOMM。
已有同地址的经典蓝牙 ACL 链路时，客户端可复用该链路。收到配对请求后即可通过 AT 应答。
SPP 建连结果异步上报。

SPP 连接索引为 0。建连和断开分别上报 ``+BTSPPCONN:0,"<address>"`` 和
``+BTSPPDISCONN:0,"<address>"``。建连失败时上报 ``+BTSPPCONN:0,-1``。
未建立 SPP 会话时，``AT+BTSPPCONN?`` 返回 ``+BTSPPCONN:-1`` 和 ``OK``。
断开请求提交失败时，``AT+BTSPPDISCONN=0`` 返回 ``ERROR``。
命令模式以 ``+BTDATA:<length>,<data>`` 上报收到的数据。
透传模式直接输出数据。单独发送 ``+++`` 或链路断开时，串口回到命令模式。


A2DP 音频
~~~~~~~~~

开启 ``CONFIG_ATMODULE_BT_A2DP`` 编译 A2DP 命令，然后发送
``AT+BTINIT=1`` 启用经典蓝牙。A2DP 使用 SBC 编码和连接索引 ``0``。

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - 命令
     - 说明
   * - ``AT+BTA2DPINIT?``、``AT+BTA2DPINIT=<role>``
     - 查询或选择角色。查询返回 ``+BTA2DPINIT:<role>``。
       ``0`` 关闭，``1`` 为 Source，``2`` 为 Sink。关闭 A2DP 前先断开经典蓝牙连接，
       切换角色前先关闭 A2DP。
   * - ``AT+BTA2DPCONN?``、``AT+BTA2DPCONN=0,"<address>"``
     - 查询当前连接或连接到指定地址。连接请求先返回 ``OK``，
       成功后上报 ``+BTA2DPCONN:0,"<address>"``，失败上报 ``+BTA2DPCONN:0,-1``。
       查询有连接时返回相同的地址格式，无连接时返回 ``+BTA2DPCONN:-1``。
       对端主动连接也会上报地址。
   * - ``AT+BTA2DPDISCONN=0``
     - A2DP 断开后先上报 ``+BTA2DPDISCONN:0,"<address>"``，再返回 ``OK``。
       等待断开超时返回 ``ERROR``。已有 SPP 连接可以继续收发。
   * - ``AT+BTA2DPSRC?``、``AT+BTA2DPSRC=0,"<url>"``
     - 查询或设置 Source 的 MP3 音源。设置在下次打开音源时生效。
       已设置音源时查询返回 ``+BTA2DPSRC:<url>,mp3``，未设置时返回
       ``+BTA2DPSRC:NULL,NULL``。
   * - ``AT+BTA2DPCTRL=0,<control>``
     - 控制播放。操作编号由当前角色决定。

Source 的 ``<control>`` 为 ``0`` 停止、``1`` 播放或恢复、``2`` 暂停。
支持 ``http://``、``https://`` 和 ``flash://spiffs/<path>``。
网络音源在下载过程中播放，HTTPS 使用固件的根证书包验证服务器。
Flash 音源从已挂载的 AT 文件系统读取，例如 ``flash://spiffs/music.mp3``
对应 ``/music.mp3``。停止后再次播放从文件开头开始。
已连接的对端也可以通过 AVRCP 暂停或恢复播放。

Sink 需要开启 ``CONFIG_ATMODULE_BT_A2DP_SINK`` 并连接本地音频 Codec。
Sink 通过音频输出接口播放收到的 SBC 音频。AVRCP 连接就绪后，
``<control>`` 为 ``0`` 停止、``1`` 播放、``2`` 下一曲、``3`` 上一曲、
``4`` 按下快进键、``5`` 松开快进键。

Source 连接音响并播放文件的示例::

    AT+BTINIT=1
    AT+BTA2DPINIT=1
    AT+BTA2DPCONN=0,"12:34:56:78:9A:BC"
    AT+BTA2DPSRC=0,"http://192.168.1.100/music.mp3"
    AT+BTA2DPCTRL=0,1

将地址和 URL 替换为实际值。收到连接成功上报后发送播放命令。


BLE命令
--------

.. list-table:: 指令列表
   :header-rows: 1
   :widths: 50 100

   * - 指令
     - 描述
   * - `AT+BLEINIT`_
     - 初始化 BLE
   * - `AT+BLEADDR`_
     - BLE 地址
   * - `AT+BLESTATICADDR`_
     - 查询/设置 BLE 静态随机地址
   * - `AT+BLENAME`_
     - 设置 BLE 设备名称
   * - `AT+BLESCANPARAM`_
     - 设置 BLE 扫描参数
   * - `AT+BLESCAN`_
     - 启用 BLE 扫描
   * - `AT+BLESCANRSPDATA`_
     - 设置 BLE 扫描响应数据
   * - `AT+BLEADVPARAM`_
     - 设置 BLE 广播参数
   * - `AT+BLEADVDATA`_
     - 设置 BLE 广播数据
   * - `AT+BLEADVSTART`_
     - 启用 BLE 广播
   * - `AT+BLEADVSTOP`_
     - 停止 BLE 广播
   * - `AT+BLECONN`_
     - 建立 BLE 连接
   * - `AT+BLECONNPARAM`_
     - 更新 BLE 连接参数
   * - `AT+BLEDISCONN`_
     - 断开 BLE 连接
   * - `AT+BLEDATALEN`_
     - 设置 BLE 数据包长度
   * - `AT+BLEEXCHANGEMTU`_
     - 交换 BLE MTU 大小
   * - `AT+BLEGATTSSRV`_
     - GATTS 发现服务
   * - `AT+BLEGATTSSRVCRE`_
     - GATTS 创建服务
   * - `AT+BLEGATTSSRVDEL`_
     - GATTS 删除服务
   * - `AT+BLEGATTSREGISTER`_
     - GATTS 服务注册/注销
   * - `AT+BLEGATTSCHAR`_
     - GATTS 发现特征值
   * - `AT+BLEGATTSCHARCRE`_
     - GATTS 创建特征值
   * - `AT+BLEGATTSNTFY`_
     - GATTS 特征值通知
   * - `AT+BLEGATTSIND`_
     - GATTS 特征值指示
   * - `AT+BLEGATTSRD`_
     - GATTS 特征值读取
   * - `AT+BLEGATTCSRVDIS`_
     - GATTC 发现服务
   * - `AT+BLEGATTCCHARDIS`_
     - GATTC 发现特征值
   * - `AT+BLEGATTCWR`_
     - GATTC 特征值写入
   * - `AT+BLEGATTCRD`_
     - GATTC 特征值读取
   * - `AT+BLEGATTCSUBSCRIBE`_
     - GATTC 订阅服务器
   * - `AT+BLEGATTCUNSUBSCRIBE`_
     - GATTC 取消订阅服务器
   * - `AT+BLETXPWR`_
     - BLE 发射功率
   * - `AT+BLESECPARAM`_
     - 设置/查询 BLE 安全参数
   * - `AT+BLESECCANNEL`_
     - BLE 取消配对
   * - `AT+BLESECPASSKEYCONFIRM`_
     - BLE 配对密钥确认
   * - `AT+BLESECPAIRINGCONFIRM`_
     - BLE 配对确认
   * - `AT+BLESECPASSKEY`_
     - BLE 输入配对密钥
   * - `AT+BLESECGETLTKLIST`_
     - 查询 BLE 已配对设备列表
   * - `AT+BLESECUNPAIR`_
     - BLE 取消配对
   * - `AT+BLESECSTART`_
     - BLE 开始配对
   * - `AT+BLEBASINIT`_
     - BLE BAS 配置文件初始化
   * - `AT+BLEBASDEINIT`_
     - BLE BAS 配置文件反初始化
   * - `AT+BLEBASLVLGET`_
     - 获取 BLE BAS 配置文件等级
   * - `AT+BLEBASLVLSET`_
     - 设置 BLE BAS 配置文件等级
   * - `AT+BLEIASINIT`_
     - BLE IAS 配置文件初始化
   * - `AT+BLEIASDEINIT`_
     - BLE IAS 配置文件反初始化
   * - `AT+BLEDISINIT`_
     - BLE DIS 配置文件初始化
   * - `AT+BLEDISDEINIT`_
     - BLE DIS 配置文件反初始化
   * - `AT+BLEDISSET`_
     - BLE DIS 配置文件设置
   * - `AT+BLESETGAPAPPEARANCE`_
     - 设置 BLE GAP Appearance 值


BLE 使用说明
~~~~~~~~~~~~

用 ``AT+CMD?`` 查询当前固件启用的 BLE 命令和调用形式。

启用 ``CONFIG_ATMODULE_V2_0`` 和 ``CONFIG_BLUETOOTH_APP`` 以使用 BLE 命令。
BLE OTA 和配网分别由 ``CONFIG_ATMODULE_BLE_OTA`` 和 ``CONFIG_ATMODULE_BLUFI`` 启用。
绑定持久化需要 ``CONFIG_BT_SETTINGS``、``CONFIG_PARTITION``、``CONFIG_BFLB_MTD``
和 ``CONFIG_LITTLEFS``。

- ``AT+BLEINIT=0/1/2/3`` 分别为反初始化、客户端、服务端和双角色。连接索引从
  0 开始，上限由 ``CONFIG_BT_MAX_CONN`` 决定。发现的属性和默认 GATT 服务使用从 1 开始的索引。重连后重新发现 GATT 属性。
- ``AT+BLECFGMTU?`` 查询实际协商 MTU。只有一条 BLE 连接时，用
  ``AT+BLECFGMTU=<conn_index>,<mtu>`` 发起交换。可请求的 MTU 上限由构建配置决定。
  透传单次 UART 写入最多为协商后的 ATT MTU 减 3 字节。
- ``AT+BLEGATTSSRVCRE`` 创建默认 GATT 服务。
  ``AT+BLEGATTSSRVSTART[=<srv_index>]`` 和 ``AT+BLEGATTSSRVSTOP[=<srv_index>]``
  启停所有服务或指定服务。``AT+BLESRVCHG=<conn_index>`` 向已订阅的对端发送
  Service Changed 指示。
- 先用 ``AT+BLEGATTCPRIMSRV=<conn_index>`` 发现主服务，再用
  ``AT+BLEGATTCCHAR=<conn_index>,<srv_index>`` 发现特征和描述符。
  ``AT+BLEGATTCINCLSRV=<conn_index>,<srv_index>`` 查询包含服务。
- ``AT+BLEGATTCWR=<conn_index>,<srv_index>,<char_index>,[<desc_index>,]<length>``、
  ``AT+BLEGATTSSETATTR=<srv_index>,<char_index>,[<desc_index>,]<length>``
  和四参数 ``AT+BLEGATTSNTFY`` / ``AT+BLEGATTSIND`` 在 ``>`` 后接收指定长度的
  原始字节，成功后返回 ``OK``。写特征时可省略描述符参数或留空。
- 迁移旧版动态服务脚本时，将通知和指示命令的四参数
  ``<srv_slot>,<char_slot>,<length>,<conn_index>`` 改为
  ``<conn_index>,<srv_index>,<char_index>,<length>``。
  服务索引和特征索引用查询值，分别等于创建时的槽位加 1。
  三参数用法仍使用创建时的槽位，默认连接 0。两种用法成功后均返回
  ``OK``，旧脚本需更新对 ``SEND OK`` 和 ``+BLE:INDICATION`` 的等待逻辑。
- ``AT+BLESPPCFG=1,<tx_srv>,<tx_char>,<rx_srv>,<rx_char>[,<auto_conn>]``
  配置透传使用的 GATT 路径。客户端或服务端模式下执行 ``AT+BLESPP`` 进入透传。
  ``AT+SAVETRANSLINK=2,<role>,<tx_srv>,<tx_char>,<rx_srv>,<rx_char>,"<peer_addr>"``
  保存上电恢复配置，客户端按对端公共地址连接。按保护间隔发送 ``+++`` 退出透传，
  再用 ``AT+SAVETRANSLINK=0`` 清除保存项。
- ``AT+BLEENCDEV?`` 查询绑定列表。用 ``AT+BLEENCCLEAR=<index>`` 删除单条，
  或用 ``AT+BLEENCCLEAR`` 清除全部。

串口上报格式
^^^^^^^^^^^^

文本行以 ``\r\n`` 结束。遇到二进制帧时，按 ``<len>`` 读取原始字节后，再读取
末尾 ``\r\n``。负载允许包含逗号、零字节和换行。

.. code-block:: text

    +BLESCAN:"<addr>",<rssi>,<adv_data>,<scan_rsp_data>,<addr_type>
    +BLESCANDONE
    +BLECONN:<conn_index>,"<addr>"
    +BLEDISCONN:<conn_index>,"<addr>"
    +BLECONN:<conn_index>,-1
    +BLECONNPARAM: <conn_index>,-1
    +READ:<conn_index>,"<addr>"
    +WRITE:<conn_index>,<srv_index>,<char_index>,[<desc_index>],<len>,<value>
    +BLEGATTCRD:<conn_index>,<len>,<value>
    +NOTIFY:<conn_index>,<srv_index>,<char_index>,<len>,<value>
    +INDICATE:<conn_index>,<srv_index>,<char_index>,<len>,<value>
    +BLESECREQ:<conn_index>
    +BLESECNTFYKEY:<conn_index>,<passkey>
    +BLESECKEYREQ:<conn_index>
    +BLEAUTHCMPL:<conn_index>,<result>

默认 GATT 服务使用上述 ``+READ`` 和 ``+WRITE`` 格式。写特征时描述符字段为空。
订阅写包含 CCC 描述符索引和两个小端字节。若 Host 在提交时拒绝连接参数更新请求，
``+BLECONNPARAM: <conn_index>,-1`` 在 ``ERROR`` 前输出。
BLE 透传下，``SYSMSG`` bit 2 控制 ``>`` 前的 ``+BLE_TT_MODE`` 以及订阅写短消息
``+WRITE:<conn_index>``。透传期间屏蔽连接参数、数据长度和 MTU 更新事件。

配网和 OTA
^^^^^^^^^^

- ``AT+BLUFI?`` 查询配网状态。``AT+BLUFI=1[,<auth_floor>]`` 启动 Wi-Fi 配网，
  ``AT+BLUFI=0`` 关闭。使用 Bouffalo BLE 配网客户端。串口输出
  ``+SSID:<ssid>`` 和 ``+PASSWORD:<password>``。入网成功后，凭据通过 Wi-Fi AT
  配置保存以供上电重连。``AT+BLUFINAME?`` 查询配网广播名，
  ``AT+BLUFINAME="<name>"`` 设置下次配网使用的名称。默认 ``BLUFI_DEVICE``，
  最长 26 字节。BluFi 自定义数据和 ``AT+BLUFISEND`` 保留为 TODO。
- ``AT+BLEOTA?`` 查询升级状态。``AT+BLEOTA=1`` 启动 Bouffalo OAD，
  ``AT+BLEOTA=0`` 停止。``AT+BLEOTANAME?`` 查询升级广播名，
  ``AT+BLEOTANAME="<name>"`` 设置下次升级使用的名称。默认名称为 ``BFLB-OTA``，最长 29 字节。
  Bouffalo OAD 客户端传输 ``build/build_out/<firmware>.xz.hash``。
  传输内容为 XZ 镜像和尾部 32 字节 SHA-256。中断重试时从偏移 0 开始。
- 启动 OTA 或初始化普通 BLE 前先关闭配网。配网和 OTA 使用单实例广播。

BLE HID
^^^^^^^

启用 ``CONFIG_BLE_HOGP_DEVICE`` 和 ``CONFIG_ATMODULE_BLE_HID`` 后可使用 HID 命令。
HID 与普通 BLE、Wi-Fi 配网及 BLE OTA 互斥。启用 HID 前请先退出这些模式。

- ``AT+BLEHIDINIT?`` 返回 ``+BLEHIDINIT:0`` 或 ``+BLEHIDINIT:1``，随后返回
  ``OK``。``AT+BLEHIDINIT=1`` 以 ``BFLB-HID`` 为广播名称开始可连接广播，
  同时最多接受一个 HID 主机。``AT+BLEHIDINIT=0`` 停止广播、断开连接并注销服务。
- ``AT+BLEHIDKB=<modifiers>,<key_1>,<key_2>,<key_3>,<key_4>,<key_5>,<key_6>[,<hold>]``
  发送 8 位修饰键掩码和六个 8 位按键编码。空位填 0。
  ``hold=0`` 为默认值，普通键立即释放，修饰键保持原掩码。
  ``hold=1`` 保持整个报告，直到下一条键盘命令。发送
  ``AT+BLEHIDKB=0,0,0,0,0,0,0`` 释放所有普通键和修饰键。
- ``AT+BLEHIDMUS=<buttons>,<x>,<y>,<wheel>`` 发送鼠标报告。``buttons``
  的 bit 0–2 分别表示左键、右键和中键。相对位移和滚轮的取值为 −127 到 127。
  Boot Protocol 下滚轮值须为 0。
- ``AT+BLEHIDCONSUMER=<usage>`` 在 Report Protocol 下发送取值为 0 到 4095 的
  Consumer Page 用途码并自动释放。取值为 0 时发送释放报告。

发送报告前，HID 主机须建立加密连接并订阅对应报告。报告成功排队后返回 ``OK``。
连接和断开 HID 主机时，AT 口分别上报 ``+BLEHIDCONN`` 和 ``+BLEHIDDISCONN``。

BLE命令说明
~~~~~~~~~~~
AT+BLEINIT
^^^^^^^^^^
功能：BLE 初始化。

查询命令
""""""""

**功能：**

检查 BLE 的初始化状态。

**命令：**

::

    AT+BLEINIT?

**响应：**

若 BLE 已初始化，AT 将返回：

::

    +BLEINIT:<role>
    OK

若 BLE 未初始化，AT 将返回：

::

    +BLEINIT:0
    OK

设置命令
""""""""

**功能：**

初始化 BLE。

**命令：**

::

    AT+BLEINIT=<init>

**响应：**

::

    OK

参数
""""""""

- <init>:
  * 0: 反初始化 BLE
  * 1: 客户端角色
  * 2: 服务器角色


AT+BLEADDR
^^^^^^^^^^
功能：查询/设置 BLE 地址。

查询命令
""""""""

**功能：**

查询 BLE 设备地址。

**命令：**

::

    AT+BLEADDR?

**响应：**

::

    +BLEADDR:<BLE_public_addr>
    OK

设置命令
""""""""

**功能：**

设置 BLE 设备地址。

**命令：**

::

    AT+BLEADDR=<BLE_public_addr>

**响应：**

::

    OK

参数
""""""""

- <BLE_public_addr>:


AT+BLESTATICADDR
^^^^^^^^^^^^^^^^
功能：查询/设置 BLE 静态随机地址。

查询命令
""""""""

**功能：**

查询 BLE 静态随机地址。

**命令：**

::

    AT+BLESTATICADDR?

**响应：**

::

    +BLESTATICADDR:"XX:XX:XX:XX:XX:XX"
    OK

设置命令
""""""""

**功能：**

设置 BLE 静态随机地址。该地址会持久保存，并用于后续 BLE 广播和连接等操作。

**命令：**

::

    AT+BLESTATICADDR=<static_random_addr>

**响应：**

::

    OK

参数
""""""""

- <static_random_addr>: 静态随机地址，格式为 ``"XX:XX:XX:XX:XX:XX"``。首字节最高两位必须为 ``0b11``，范围为 C0 ~ FF，用于标识静态随机地址。

示例
""""""""

::

    AT+BLESTATICADDR="C0:22:33:44:55:66"
    OK
    AT+BLESTATICADDR?
    +BLESTATICADDR:"C0:22:33:44:55:66"
    OK


AT+BLENAME
^^^^^^^^^^
功能：查询/设置 BLE 设备名称。

查询命令
""""""""

**功能：**

查询 BLE 设备名称。

**命令：**

::

    AT+BLENAME?

**响应：**

::

    +BLENAME:<device_name>
    OK

设置命令
""""""""

**功能：**

设置 BLE 设备名称。

**命令：**

::

    AT+BLENAME=<device_name>

**响应：**

::

    OK

参数
""""""""

- <device_name>: BLE 设备名称，最大长度为 29。


AT+BLESCANPARAM
^^^^^^^^^^^^^^^
功能：查询/设置 BLE 扫描参数。

查询命令
""""""""

**功能：**

查询 BLE 扫描参数。

**命令：**

::

    AT+BLESCANPARAM?

**响应：**

::

    +BLESCANPARAM:<scan_type>,<own_addr_type>,<filter_policy>,<scan_interval>,<scan_window>
    OK

设置命令
""""""""

**功能：**

设置 BLE 扫描参数。

**命令：**

::

    AT+BLESCANPARAM=<scan_type>,<own_addr_type>,<filter_policy>,<scan_interval>,<scan_window>

**响应：**

::

    OK

参数
""""""""

- <scan_type>:
  * 0: 被动扫描
  * 1: 主动扫描

- <own_addr_type>:
  * 0: 公共地址
  * 1: 随机地址
  * 2: RPA 公共地址
  * 3: RPA 随机地址

- <filter_policy>:
  * 0: BLE_SCAN_FILTER_ALLOW_ALL
  * 1: BLE_SCAN_FILTER_ALLOW_ONLY_WLST
  * 2: BLE_SCAN_FILTER_ALLOW_UND_RPA_DIR
  * 3: BLE_SCAN_FILTER_ALLOW_WLIST_PRA_DIR

地址类型 2 和 3 在有匹配的本地 IRK 时使用可解析私有地址（RPA），否则分别使用公共地址和随机地址。
使用过滤策略 1 或 3 时，需先配置白名单。策略 2 和 3 还会上报目标 RPA 无法解析的定向广播，
此时广播数据和扫描响应数据均为空。不支持的参数返回 ``ERROR`` 并保留原配置。

- <scan_interval>: 扫描间隔，必须大于或等于 <scan_window> 的值。参数范围为 [0x0004,0x4000]，实际扫描间隔为该参数乘以 0.625 ms，因此实际间隔范围为 [2.5,10240] ms。

- <scan_window>: 扫描窗口，必须小于或等于 <scan_interval> 的值。参数范围为 [0x0004,0x4000]，实际扫描窗口为该参数乘以 0.625 ms，因此实际窗口范围为 [2.5,10240] ms。


AT+BLESCAN
^^^^^^^^^^
功能：启用 BLE 扫描。

设置命令
""""""""

**功能：**

启用/禁用扫描。

**命令：**

::

    AT+BLESCAN=<enable>

**响应：**

::

    +BLESCAN:<addr>,<rssi>,<adv_data>,<scan_rsp_data>,<addr_type>
    OK

参数
""""""""

- <enable>:
  * 1: 启用连续扫描
  * 0: 禁用连续扫描

- <addr>: BLE 地址
- <rssi>: 信号强度
- <adv_data>: 广播数据
- <scan_rsp_data>: 扫描响应数据
- <addr_type>: 广播设备的地址类型


示例
""""""""

::

    AT+BLEINIT=1    // 角色：客户端
    AT+BLESCAN=1    // 开始扫描
    AT+BLESCAN=0    // 停止扫描


AT+BLESCANRSPDATA
^^^^^^^^^^^^^^^^^
功能：设置 BLE 扫描响应数据。

设置命令
""""""""

**功能：**

设置扫描响应数据。

**命令：**

::

    AT+BLESCANRSPDATA=<scan_rsp_data>

**响应：**

::

    OK

参数
""""""""

- <scan_rsp_data>: 扫描响应数据为十六进制字符串。例如，若要将响应数据设置为 “02010606095757575757”，命令应为 AT+BLESCANRSPDATA="02010606095757575757"。BT_DATA_NAME_COMPLETE 数据索引必须为 2，如 AT+BLESCANRSPDATA="02010606095757575757"。


示例
""""""""

::

    AT+BLEINIT=2   // 角色：服务器
    AT+BLESCANRSPDATA="02010606095757575757"


AT+BLEADVPARAM
^^^^^^^^^^^^^^
功能：查询/设置 BLE 广播参数。

查询命令
""""""""

**功能：**

查询广播参数。

**命令：**

::

    AT+BLEADVPARAM?

**响应：**

::

    +BLEADVPARAM:<adv_int_min>,<adv_int_max>,<adv_type>,<channel_map>
    OK

设置命令
""""""""

**功能：**

设置广播参数。

**命令：**

::

    AT+BLEADVPARAM=<adv_int_min>,<adv_int_max>,<adv_type>,<channel_map>

**响应：**

::

    OK

参数
""""""""

- <adv_int_min>: 最小广播间隔，参数范围为 [0x0020,0x4000]，实际广播间隔为该参数乘以 0.625 ms，因此实际最小间隔范围为 [20, 10240] ms，且必须小于或等于 <adv_int_max> 的值。

- <adv_int_max>: 最大广播间隔，参数范围为 [0x0020,0x4000]，实际广播间隔为该参数乘以 0.625 ms，因此实际最大间隔范围为 [20, 10240] ms，且必须大于或等于 <adv_int_min> 的值。

- <adv_type>:
  * 0: ADV_TYPE_IND
  * 1: ADV_TYPE_SCAN_IND
  * 2: ADV_TYPE_NONCONN_IND

- <channel_map>: 广播通道
  * 1: ADV_CHNL_37
  * 2: ADV_CHNL_38
  * 4: ADV_CHNL_39
  * 7: ADV_CHNL_ALL

示例
""""""""

::

    AT+BLEINIT=2   // 角色：服务器
    AT+BLEADVPARAM=160,320,0,7

AT+BLEADVDATA
^^^^^^^^^^^^^
功能：设置 BLE 广播数据。

设置命令
""""""""

**功能：**

设置广播数据。

**命令：**

::

    AT+BLEADVDATA=<adv_data>

**响应：**

::

    OK

参数
""""""""

- <adv_data>: 十六进制字符串格式的广播数据。例如，若要将广播数据设置为“02010606095757575757”，命令应为AT+BLEADVDATA="02010606095757575757"，最大长度为31字节。

示例
""""""""

::

    AT+BLEINIT=2   // 角色：服务器
    AT+BLEADVDATA="02010606095757575757"


AT+BLEADVSTART
^^^^^^^^^^^^^^
功能：启动 BLE 广播。

执行命令
""""""""

**功能：**

启动广播。

**命令：**

::

    AT+BLEADVSTART

**响应：**

::

    OK

示例
""""""""

::

    AT+BLEINIT=2   // 角色：服务器
    AT+BLEADVSTART


AT+BLEADVSTOP
^^^^^^^^^^^^^
功能：停止 BLE 广播。

执行命令
""""""""

**功能：**

停止广播。

**命令：**

::

    AT+BLEADVSTOP

**响应：**

::

    OK

示例
""""""""

::

    AT+BLEINIT=2   // 角色：服务器
    AT+BLEADVSTART
    AT+BLEADVSTOP


AT+BLECONN
^^^^^^^^^^
功能：建立 BLE 连接。

查询命令
""""""""

**功能：**

查询蓝牙低功耗连接状态。

**命令：**

::

    AT+BLECONN?

**响应：**

::

    +BLECONN:<conn_index>,<remote_address>

    OK

若尚未建立连接，响应中将不含<conn_index>和<remote_address>。

设置命令
""""""""

**功能：**

建立 BLE 连接。

**命令：**

::

    AT+BLECONN=<conn_index>,<remote_address>[,<addr_type>,<timeout>]

**响应：**

若连接成功，将提示：

::

    +BLECONN:<conn_index>,<remote_address>
    OK

若连接失败，将提示：

::

    +BLECONN:<conn_index>,-1
    ERROR

若因参数错误或其他原因导致连接失败，将提示：

::

    ERROR

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <remote_address>: 对端 BLE 地址。
- <addr_type>: 广播设备的地址类型：
  * 0: 公共地址
  * 1: 随机地址
- <timeout>: 连接请求超时时间（可选），范围：[3,30]。

示例
""""""""
::

    AT+BLEINIT=1   // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10


AT+BLECONNPARAM
^^^^^^^^^^^^^^^
功能：查询/更新 BLE 连接参数。

查询命令
""""""""

**功能：**

查询 BLE 连接参数。

**命令：**

::

    AT+BLECONNPARAM?

**响应：**

::

    +BLECONNPARAM:<conn_index>,<min_interval>,<max_interval>,<cur_interval>,<latency>,<timeout>
    OK

设置命令
""""""""

**功能：**

更新 BLE 连接参数。

**命令：**

::

    AT+BLECONNPARAM=<conn_index>,<min_interval>,<max_interval>,<latency>,<timeout>

**响应：**

::

    OK

若设置失败，将提示以下信息：

::

    +BLECONNPARAM: <conn_index>,-1

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <min_interval>: 最小连接间隔，必须小于或等于<max_interval>的值。参数范围为[0x0006,0x0C80]，实际连接间隔为该参数乘以1.25 ms，因此实际最小间隔范围为[7.5,4000] ms。
- <max_interval>: 最大连接间隔，必须大于或等于<min_interval>的值。参数范围为[0x0006,0x0C80]，实际连接间隔为该参数乘以1.25 ms，因此实际最大间隔范围为[7.5,4000] ms。
- <cur_interval>: 当前连接间隔。
- <latency>: 延迟，范围：[0x0000,0x01F3]。
- <timeout>: 超时时间，参数范围为[0x000A,0x0C80]，实际超时时间为该参数乘以10 ms，因此实际超时范围为[100,32000] ms。

示例
""""""""
::

    AT+BLEINIT=1   // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLECONNPARAM=0,12,14,1,500


AT+BLEDISCONN
^^^^^^^^^^^^^
功能：断开 BLE 连接。

执行命令
""""""""

**功能：**

断开 BLE 连接。

**命令：**

::

    AT+BLEDISCONN=<conn_index>

**响应：**

::

    OK  // 收到 AT+BLEDISCONN 命令。
    +BLEDISCONN:<conn_index>,<remote_address>  // 命令执行成功。

参数
""""""""

- <conn_index>：BLE 连接索引，范围：[0,1]。
- <remote_address>: 对端 BLE 地址。

示例
""""""""
::

    AT+BLEINIT=1   // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEDISCONN=0


AT+BLEDATALEN
^^^^^^^^^^^^^
功能：设置 BLE 数据包长度。

查询命令
""""""""

**功能：**

设置 BLE 数据包长度。

**命令：**

::

    AT+BLEDATALEN=<conn_index>,<tx_octets>,<tx_time>

**响应：**

::

    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <tx_octets>: 数据包长度，范围：[27,251]。
- <tx_time>: 数据包传输时间。

.. note::
    必须先建立 BLE 连接。

示例
""""""""
::

    AT+BLEINIT=1   // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEDATALEN=0,251,2120


AT+BLEEXCHANGEMTU
^^^^^^^^^^^^^^^^^
功能：交换 BLE MTU 长度。

设置命令
""""""""

**功能：**

设置最大传输单元（MTU）长度。

**命令：**

::

    AT+BLEEXCHANGEMTU=<conn_index>

**响应：**

::

    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。

示例
""""""""
::

    AT+BLEINIT=1   // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    BLEEXCHANGEMTU=0


AT+BLEGATTSSRV
^^^^^^^^^^^^^^
功能：GATTS 发现服务。

查询命令
""""""""

**功能：**

GATTS 发现服务。

**命令：**

::

    AT+BLEGATTSSRV?

**响应：**

::

    +BLEGATTSSRV:<srv_index>,<start>,<srv_uuid>,<srv_type>

    OK

参数
""""""""

- <srv_index>：服务索引，从 1 开始。
- <start>：0 表示未启用，1 表示已启用。
- <srv_uuid>：服务 UUID。
- <srv_type>：0 表示次服务，1 表示主服务。

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRV?


AT+BLEGATTSSRVCRE
^^^^^^^^^^^^^^^^^
功能：GATTS 创建服务。

设置命令
""""""""

**功能：**

通用属性服务器（GATTS）创建 BLE 服务。

**命令：**

::

    AT+BLEGATTSSRVCRE=<srv_index>,<srv_uuid>,<srv_type>,<uuid_type>

**响应：**

::

    OK

参数
""""""""

- <srv_index>: 服务索引，从0开始到1
- <srv_uuid>: 服务UUID
- <srv_type>: 服务类型
  * 0: 非主服务
  * 1: 主服务
- <uuid_type>: UUID 类型
  * 0: 16位 UUID
  * 2: 128位 UUID

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2


AT+BLEGATTSSRVDEL
^^^^^^^^^^^^^^^^^
功能：GATTS 删除服务。

设置命令
""""""""

**功能：**

通用属性服务器（GATTS）删除 BLE 服务。

**命令：**

::

    AT+BLEGATTSSRVDEL=<srv_index>

**响应：**

::

    OK

参数
""""""""

- <srv_index>: 服务索引，从0开始到2

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVDEL=0

AT+BLEGATTSREGISTER
^^^^^^^^^^^^^^^^^^^
功能：GATTS 服务注册/注销。

设置命令
""""""""

**功能：**

GATTS 服务注册/注销。

**命令：**

::

    AT+BLEGATTSREGISTER=<enable>

**响应：**

::

    OK

参数
""""""""

- <enable>: 1 表示注册，0 表示注销。

先创建服务和特征，再执行 ``AT+BLEGATTSREGISTER=1``。注册后，创建服务、创建特征和删除服务
会返回 ``ERROR``。要修改服务表，先执行 ``AT+BLEGATTSREGISTER=0``，完成修改后重新注册。

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 // 先创建服务
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",2,3,2 // 写入属性（读取）（读取|写入）
    AT+BLEGATTSREGISTER=1 // 注册服务

AT+BLEGATTSCHAR
^^^^^^^^^^^^^^^
功能：GATTS 发现特征值。

查询命令
""""""""

**功能：**

GATTS 发现特征值。

**命令：**

::

    AT+BLEGATTSCHAR?

**响应：**

::

    +BLEGATTSCHAR:"char",<srv_index>,<char_index>,<char_uuid>,<char_prop>
    +BLEGATTSCHAR:"desc",<srv_index>,<char_index>,<desc_index>,<desc_uuid>

    OK

参数
""""""""

- <srv_index>、<char_index>、<desc_index>：索引从 1 开始。
- <char_uuid>、<desc_uuid>：特征和描述符 UUID。
- <char_prop>：特征属性位掩码。

动态服务的创建、删除和读值配置使用从 0 开始的槽位。查询和四参数发送使用从 1 开始的索引。


AT+BLEGATTSCHARCRE
^^^^^^^^^^^^^^^^^^
功能：GATTS 创建特征值。

设置命令
""""""""

**功能：**

通用属性服务器（GATTS）创建 BLE 服务的特征值。

**命令：**

::

    AT+BLEGATTSCHARCRE=<srv_index>,<char_index>,<char_uuid>,<char_prop>,<char_perm>,<uuid_type>

**响应：**

::

    OK

参数
""""""""

- <srv_index>: 服务索引，从 0 到 2
- <char_index>: 特征值索引，从 0 到 4
- <char_uuid>: 特征值 UUID
- <char_prop>: 特征值属性
  * 2: 特征值可读属性
  * 4: 特征值无响应写入属性
  * 8: 特征值有响应写入属性
  * 16: 特征值通知属性
  * 32: 特征值指示属性
- <char_perm>: 特征值权限
  * 1: 读取权限
  * 2: 写入权限
- <uuid_type>: UUID 类型
  * 0: 16 位 UUID
  * 2: 128 位 UUID

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 // 先创建服务
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",2,3,2 // 写入属性（读取）（读取|写入）


AT+BLEGATTSNTFY
^^^^^^^^^^^^^^^
功能：从服务器向客户端通知特征值。

设置命令
""""""""

**功能：**

从服务器向客户端通知特征值。

**命令：**

::

    AT+BLEGATTSNTFY=<conn_index>,<srv_index>,<char_index>,<length>

动态服务也可使用三参数形式。连接索引默认为 0，服务和特征使用创建时的槽位。
``AT+BLEGATTSNTFY=<srv_slot>,<char_slot>,<length>``

**响应：**

::

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。当达到参数 <length> 指定的数据长度时，通知开始。

若数据传输成功，AT 返回：

::

    OK

参数
""""""""

- <conn_index>：BLE 连接索引，从 0 开始。
- <srv_index>、<char_index>：使用查询返回的索引，从 1 开始。
- <length>：最大为协商后的 ATT MTU 减 3 字节，且不超过 512 字节。

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2// 先创建服务
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",16,2,2 // 通知属性
    AT+BLEGATTSREGISTER=1
    AT+BLEGATTSNTFY=0,1,1,4
    // 出现符号 ">" 后，输入 4 字节数据，如 "1234"，数据将自动传输。


AT+BLEGATTSIND
^^^^^^^^^^^^^^
功能：从服务器向客户端指示特征值。

设置命令
""""""""

**功能：**

从服务器向客户端指示特征值。

**命令：**

::

    AT+BLEGATTSIND=<conn_index>,<srv_index>,<char_index>,<length>

动态服务也可使用三参数形式。连接索引默认为 0，服务和特征使用创建时的槽位。
``AT+BLEGATTSIND=<srv_slot>,<char_slot>,<length>``

**响应：**

::

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。当达到参数 <length> 指定的数据长度时，通知开始。

若数据传输成功，AT 返回：

::

    OK

参数
""""""""

- <conn_index>：BLE 连接索引，从 0 开始。
- <srv_index>、<char_index>：使用查询返回的索引，从 1 开始。
- <length>：最大为协商后的 ATT MTU 减 3 字节，且不超过 512 字节。

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 // 创建服务
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",32,2,2 // 指示属性
    AT+BLEGATTSREGISTER=1
    AT+BLEGATTSIND=0,1,1,4
    // 出现符号 ">" 后，输入 4 字节数据，如 "1234"，数据将自动传输。


AT+BLEGATTSRD
^^^^^^^^^^^^^
功能：设置客户端从服务器读取特征值时的数据。

设置命令
""""""""

**功能：**

设置客户端从服务器读取特征值时的数据。

**命令：**

::

    AT+BLEGATTSRD=<srv_index>,<char_index>,<length>

**响应：**

::

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。当达到参数 <length> 指定的数据长度时，通知开始。

若数据传输成功，AT 返回：

::

    OK

参数
""""""""

- <srv_index>: 服务索引，从 0 到 2
- <char_index>: 特征值索引，从 0 到 4
- <length>: 最大数据长度为 244。

示例
""""""""
::

    AT+BLEINIT=2 // 角色：服务器
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 // 创建服务
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",1,2 // 读取属性
    AT+BLEGATTSRD=0,0,4
    // 出现符号 ">" 后，输入 4 字节数据，如 "1234"，当客户端读取特征值时数据将自动传输。


AT+BLEGATTCSRVDIS
^^^^^^^^^^^^^^^^^
功能：GATTC 发现服务。

设置命令
""""""""

**功能：**

GATTC 发现服务。

**命令：**

::

    AT+BLEGATTCSRVDIS=<conn_index>

**响应：**

::

    +BLESRV=<conn_index>,<srv_index>,<srv_uuid>,<srv_type>,<start_handle>,<end_handle>
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <srv_index>: 服务索引，从 1 开始。
- <srv_uuid>: 服务 UUID。
- <srv_type>: 服务类型
  * 0: 非主服务
  * 1: 主服务

.. note::
    必须先建立 BLE 连接。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0


AT+BLEGATTCCHARDIS
^^^^^^^^^^^^^^^^^^
功能：GATTC 发现特征值。

设置命令
""""""""

**功能：**

GATTC 发现特征值。

**命令：**

::

    AT+BLEGATTCCHARDIS=<conn_index>,<srv_index>

**响应：**

::

    +BLESRVCHAR=<conn_index>,<srv_index>,<char_index>,<char_uuid>,<char_prop>,<char_handle>,<char_value_handle>
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <srv_index>: 服务索引，从 1 开始。
- <char_index>: 特征值索引，从 1 开始。
- <char_uuid>: 特征值 UUID。
- <char_prop>: 特征值属性
  * 1: 特征值可读属性
  * 2: 特征值无响应写入属性
  * 4: 特征值有响应写入属性
  * 8: 特征值通知属性
  * 16: 特征值指示属性

.. note::
    必须先建立 BLE 连接且先发现服务。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1


AT+BLEGATTCWR
^^^^^^^^^^^^^
功能：GATTC 写入特征值。

设置命令
""""""""

**功能：**

GATTC 写入特征值。

**命令：**

::

    AT+BLEGATTCWR=<conn_index>,<srv_index>,<char_index>,[<desc_index>,]<length>

**响应：**

::

    >

符号 > 表示 AT 已准备好接收串口数据，此时可输入数据。收到 <length> 字节后，客户端开始写入。

若数据传输成功，AT 返回：

::

    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围由构建配置决定。
- <srv_index>: 服务索引，从 1 开始。
- <char_index>: 特征值索引，从 1 开始。
- <desc_index>: 可选的描述符索引，从 1 开始。
- <length>: 写入的字节数。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1
    AT+BLEGATTCWR=0,1,2,4
    // 出现符号 ">" 后，输入 4 字节数据，如 "1234"，数据将自动传输。


AT+BLEGATTCRD
^^^^^^^^^^^^^
功能：GATTC 读取特征值。

设置命令
""""""""

**功能：**

GATTC 读取特征值。

**命令：**

::

    AT+BLEGATTCRD=<conn_index>,<srv_index>,<char_index>[,<desc_index>]

**响应：**

::

    +BLEGATTCRD:<conn_index>,<len>,<value>
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围由构建配置决定。
- <srv_index>: 服务索引，从 1 开始。
- <char_index>: 特征值索引，从 1 开始。
- <desc_index>: 可选的描述符索引，从 1 开始。
- <len>: 响应中包含的原始数据字节数。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1
    AT+BLEGATTCRD=0,1,1


AT+BLEGATTCSUBSCRIBE
^^^^^^^^^^^^^^^^^^^^
功能：GATTC 订阅服务器。

设置命令
""""""""

**功能：**

GATTC 订阅服务器。

**命令：**

::

    AT+BLEGATTCSUBSCRIBE=<conn_index>,<ccc_handle>,<value_handle>,<value>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <ccc_handle>: 客户端特征值配置描述符句柄。
- <value_handle>: 特征值句柄。
- <value>: 1 表示通知，2 表示指示。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSUBSCRIBE=0,15,14,1

AT+BLEGATTCUNSUBSCRIBE
^^^^^^^^^^^^^^^^^^^^^^
功能：GATTC 取消订阅服务器。

设置命令
""""""""

**功能：**

GATTC 取消订阅服务器。

**命令：**

::

    AT+BLEGATTCUNSUBSCRIBE=<conn_index>,<value_handle>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <value_handle>: 特征值句柄。

示例
""""""""
::

    AT+BLEINIT=1 // 角色：客户端
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCUNSUBSCRIBE=0,14

AT+BLETXPWR
^^^^^^^^^^^
功能：查询/设置 BLE 发射功率。

查询命令
""""""""

**功能：**

查询 BLE 发射功率。

**命令：**

::

    AT+BLETXPWR?

**响应：**

::

    +BLETXPWR:<tx_power> 范围：[0,20]。
    OK

设置命令
""""""""

**功能：**

设置 BLE 发射功率。

**命令：**

::

    AT+BLETXPWR=<tx_power>

**响应：**

::

    OK

参数
""""""""

- <tx_power>: 发射功率

示例
""""""""
::

    AT+BLEINIT=1 // 或 AT+BLEINIT=2
    AT+BLETXPWR=10

AT+BLESECPARAM
^^^^^^^^^^^^^^
功能：设置/查询 BLE 安全参数

查询命令
""""""""

**功能：**

查询 BLE 安全参数。

**命令：**

::

    AT+BLESECPARAM?

**响应：**

::

    +BLESECPARAM:<security parameter>
    OK

设置命令
""""""""

**功能：**

设置 BLE 安全参数。

**命令：**

::

    AT+BLESECPARAM=<security parameter>

**响应：**

::

    OK

参数
""""""""

- <security parameter>: 安全参数
    - BT_SMP_IO_DISPLAY_ONLY            0
    - BT_SMP_IO_DISPLAY_YESNO           1
    - BT_SMP_IO_KEYBOARD_ONLY           2
    - BT_SMP_IO_NO_INPUT_OUTPUT         3
    - BT_SMP_IO_KEYBOARD_DISPLAY        4

示例
""""""""
::

    AT+BLEINIT=1 // 或 AT+BLEINIT=2
    AT+BLESECPARAM=4 // BT_SMP_IO_KEYBOARD_DISPLAY

AT+BLESECCANNEL
^^^^^^^^^^^^^^^
功能：BLE 取消配对。

设置命令
""""""""

**功能：**

BLE 取消配对。

**命令：**

::

    AT+BLESECCANNEL=<conn_index>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,9]。

示例
""""""""
::
    AT+BLESECCANNEL=0

AT+BLESECPASSKEYCONFIRM
^^^^^^^^^^^^^^^^^^^^^^^
功能：BLE 配对密钥确认。

设置命令
""""""""

**功能：**

BLE 配对密钥确认。

**命令：**

::

    AT+BLESECPASSKEYCONFIRM=<conn_index>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。

示例
""""""""
::
    AT+BLESECPASSKEYCONFIRM=0

AT+BLESECPAIRINGCONFIRM
^^^^^^^^^^^^^^^^^^^^^^^
功能：BLE 配对确认。

设置命令
""""""""

**功能：**

BLE 配对确认。

**命令：**

::

    AT+BLESECPAIRINGCONFIRM=<conn_index>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。

示例
""""""""
::
    AT+BLESECPAIRINGCONFIRM=0

AT+BLESECPASSKEY
^^^^^^^^^^^^^^^^
功能：BLE 输入配对密钥。

设置命令
""""""""

**功能：**

BLE 输入配对密钥。

**命令：**

::

    AT+BLESECPASSKEY=<conn_index>,<passkey>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <passkey>: 配对密钥，范围：[0,999999]。

示例
""""""""
::
    AT+BLESECPASSKEY=0,123456

AT+BLESECGETLTKLIST
^^^^^^^^^^^^^^^^^^^
功能：查询 BLE 已配对设备列表。

查询命令
""""""""

**功能：**

查询 BLE 已配对设备列表。

**命令：**

::

    AT+BLESECGETLTKLIST?

**响应：**

::

    +BTADDR 12:34:56:78:00:11 (public) LTK:01234567890123456789012345678900
    OK

AT+BLESECUNPAIR
^^^^^^^^^^^^^^^
功能：BLE 取消配对。

设置命令
""""""""

**功能：**

BLE 取消配对。

**命令：**

::

    AT+BLESECUNPAIR=<address>,<addrtype>

**响应：**

::
    OK

参数
""""""""

- <addr>: BLE 地址。
- <addr_type>: BLE 地址类型。

示例
""""""""
::
    AT+BLESECUNPAIR="12:34:56:78:00:12",0


AT+BLESECSTART
^^^^^^^^^^^^^^
功能：BLE 开始配对。

设置命令
""""""""

**功能：**

BLE 开始配对。

**命令：**

::

    AT+BLESECSTART=<conn_index>,<sec_level>

**响应：**

::
    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <sec_level>: 安全等级，范围：[0,4]。
    - BT_SECURITY_L0            0  : 仅适用于 BR/EDR 特殊情况，如 SDP。
    - BT_SEC_LEVEL_1               1  : 无加密且无认证。
    - BT_SEC_LEVEL_2               2  : 加密但无认证（无 MITM）。
    - BT_SEC_LEVEL_3               3  : 加密且认证（MITM）。
    - BT_SEC_LEVEL_4               4  : 认证安全连接和 128 位密钥。

示例
""""""""
::
    AT+BLESECSTART=0,4


AT+BLEBASINIT
^^^^^^^^^^^^^
**功能：**

初始化蓝牙 BAS 配置文件。

执行命令
""""""""

**命令：**

::

    AT+BLEBASINIT

**响应：**

::

    OK


AT+BLEBASDEINIT
^^^^^^^^^^^^^^^
**功能：**

反初始化蓝牙 BAS 配置文件。

执行命令
""""""""

**命令：**

::

    AT+BLEBASDEINIT

**响应：**

::

    OK


AT+BLEBASLVLGET
^^^^^^^^^^^^^^^
功能：查询 BLE BAS 等级。

查询命令
""""""""

**功能：**

查询 BLE BAS 等级。

**命令：**

::

    AT+BLEBASLVLGET?

**响应：**

::

    +BLE:BASLEVEL:100 (等级)
    OK


AT+BLEBASLVLSET
^^^^^^^^^^^^^^^
**功能：**

设置 BLE BAS 等级。

设置命令
""""""""

**命令：**

::

    AT+BLEBASLVLSET=<conn idx>,<level>

**响应：**

::

    OK

参数
""""""""

- <conn_index>: BLE 连接索引，范围：[0,1]。
- <level>: 电池等级，范围：[0,100]。


示例
""""""""

::

    AT+BLEBASLVLSET=0,100


AT+BLEIASINIT
^^^^^^^^^^^^^
**功能：**

初始化蓝牙 IAS 配置文件。

执行命令
""""""""

**命令：**

::

    AT+BLEIASINIT

**响应：**

::

    OK


AT+BLEIASDEINIT
^^^^^^^^^^^^^^^
**功能：**

反初始化蓝牙 IAS 配置文件。

执行命令
""""""""

**命令：**

::

    AT+BLEIASDEINIT

**响应：**

::

    OK

AT+BLEDISINIT
^^^^^^^^^^^^^
**功能：**

初始化蓝牙 DIS 配置文件。

设置命令
""""""""

**命令：**

::

    AT+BLEDISINIT=<pnp_vid_src>,<pnp_vid>,<pnp_pid>,<pnp_ver>

**响应：**

::

    OK

参数
""""""""

- **<pnp_vid_src>**
    - 范围：<0,255>
- **<pnp_vid>**
    - 范围：<0,65535>
- **<pnp_pid>**
    - 范围：<0,65535>
- **<pnp_ver>**
    - 范围：<0,65535>

示例
""""""""

::

    AT+BLEDISINIT=100,101,102,103

AT+BLEDISDEINIT
^^^^^^^^^^^^^^^
**功能：**

反初始化蓝牙 DIS 配置文件。

执行命令
""""""""

**命令：**

::

    AT+BLEDISDEINIT

**响应：**

::

    OK

AT+BLEDISSET
^^^^^^^^^^^^
**功能：**

设置蓝牙 DIS 配置文件。

设置命令
""""""""

**命令：**

::

    AT+BLEDISSET=<parameter_name>,<parameter_value>,<parameter_len>

**响应：**

::

    OK

参数
""""""""

- **<parameter_name>**:
    - "manuf" : 制造商名称字符串
    - "model" : 型号字符串
    - "serial" : 序列号字符串
    - "fw" : 固件版本字符串
    - "hw" : 硬件版本字符串
    - "sw" : 软件版本字符串
- **<parameter_value>**
- **<parameter_len>** 范围：[0,21]。


示例
""""""""

::

    AT+BLEDISSET="manuf","BL61x",6

AT+BLESETGAPAPPEARANCE
^^^^^^^^^^^^^^^^^^^^^^
功能：设置 Bluetooth GAP Appearance 值。

设置命令
""""""""

**命令：**

::

    AT+BLESETGAPAPPEARANCE=<parameter_value>

**响应：**

::

    OK

参数
""""""""

- **<parameter_value>**: GAP Appearance 值，范围：[0,65535]。

示例
""""""""

::

    AT+BLESETGAPAPPEARANCE=0

低功耗命令
----------
.. list-table:: 指令列表
   :header-rows: 1
   :widths: 30 70

   * - 指令
     - 描述
   * - `AT+PWR`_
     - 配置电源模式
   * - `AT+PWR_CLEAR`_
     - 清除电源统计计数
   * - `AT+PWR_GET`_
     - 获取当前平均功耗值
   * - `AT+SLEEPWKCFG`_
     - 配置轻度睡眠的 GPIO 唤醒源及触发电平
   * - `AT+SLWKIO`_
     - 配置 GPIO 作为唤醒源
   * - `AT+DEWKIO`_
     - 删除 GPIO 作为唤醒源
   * - `AT+SLWKTIMER`_
     - 配置定时器作为唤醒源
   * - `AT+GET_AP_DTIM`_
     - 查询 STA 从 AP 获取到的 DTIM 值
   * - `AT+GET_TWT_SUPPORTED`_
     - 查询当前固件/平台是否支持 TWT
   * - `AT+SLWKDTIM`_
     - 配置 DTIM
   * - `AT+SLCLDTIM`_
     - 删除 DTIM 配置
   * - `AT+TWT_PARAM`_
     - 设置 TWT 参数
   * - `AT+TWT_SLEEP`_
     - 进入 TWT 低功耗模式
   * - `AT+TWT_TEARDOWN`_
     - 拆除 TWT 会话
   * - `AT+TWT_STATUS`_
     - 查询当前 TWT 会话状态
   * - `AT+LP_INTERVAL_GET`_
     - 查询 Station 省电监听间隔
   * - `AT+START_KEEPALIVE`_
     - 启动周期性 Null data 保活
   * - `AT+STOP_KEEPALIVE`_
     - 停止周期性 Null data 保活
   * - `AT+GET_CLOCK`_
     - 获取当前时钟源
   * - `AT+SET_CLOCK`_
     - 设置系统时钟源

低功耗命令说明
~~~~~~~~~~~~~~
AT+PWR
^^^^^^^^
功能：配置电源模式

执行命令
""""""""

**命令：**

::

    AT+PWR=<power mode>[,<level>]

**响应：**

::

    OK

参数
""""""""

- **<power mode>**:
   -  0: 正常模式
   -  1: 休眠模式
   -  2: 待机模式
- **[<level>]**: 休眠模式下，电源等级 0-2；待机模式下，1 表示启用接收广播包。

示例
""""""""

::

    AT+PWR=0             // 正常模式
    AT+PWR=1,0           // 休眠模式，等级 0
    AT+PWR=2             // 待机模式
    AT+PWR=2,1           // 待机模式，启用接收广播包


AT+PWR_CLEAR
^^^^^^^^^^^^
功能：清除 ``PWR_GET`` 使用的内部电源统计计数。

执行命令
""""""""

**命令：**

::

    AT+PWR_CLEAR

**响应：**

::

    OK

返回码
""""""""

- ``OK``: 操作成功。

示例
""""""""

::

    AT+PWR_CLEAR
    OK


AT+PWR_GET
^^^^^^^^^^
功能：获取当前平均功耗值，单位由具体实现定义。

执行命令
""""""""

**命令：**

::

    AT+PWR_GET

**响应：**

::

    +AVERAGE PWR:<value>
    OK

返回码
""""""""

- ``OK``: 查询成功。

示例
""""""""

::

    AT+PWR_GET
    +AVERAGE PWR:1969
    OK


AT+SLEEPWKCFG
^^^^^^^^^^^^^
功能：配置轻度睡眠的 GPIO 唤醒源及触发电平。需要启用 ``CONFIG_USE_LPAPP=y``，配置后通过 ``AT+SLEEP=2`` 启用轻度睡眠。

设置命令
""""""""

**命令：**

::

    AT+SLEEPWKCFG=<wakeup_source>,<gpio>,<level>

**响应：**

::

    OK

参数
""""""""

- **<wakeup_source>**：唤醒源，固定为 2，表示 GPIO 唤醒。
- **<gpio>**：GPIO 编号。可用范围由芯片封装决定：QFN40/QFN40M 为 GPIO 0～3、10～17、20～22、27～30；QFN56 为 GPIO 0～34。所选引脚不得被 Flash、PSRAM 或其他功能占用；GPIO 16、17 用作外部 32 kHz 晶振时不可用于 GPIO 唤醒。
- **<level>**：触发电平，0 为低电平，1 为高电平。GPIO 16～19 属于 AON GPIO，支持高、低电平；其余 GPIO 属于 PDS GPIO，仅支持高电平。触发电平需保持至少 100 μs。

每次配置一个 GPIO，复位后不保留。此命令与 ``AT+SLWKIO`` 的配置相互覆盖，以最后一次设置为准。

示例
""""""""

::

    AT+SLEEPWKCFG=2,28,1
    OK

    AT+SLEEP=2
    OK


AT+SLWKIO
^^^^^^^^^
功能：配置 GPIO 作为唤醒源。

执行命令
""""""""

**命令：**

::

    AT+SLWKIO=<wakeup io>,<trigger mode>

**响应：**

::

    OK

参数
""""""""

- **<wakeup io>**: GPIO 唤醒 IO 编号，仅支持 GPIO 16 或 GPIO 28
- **<trigger mode>**: 唤醒触发模式
   -  0: 高电平唤醒

**注：** 当前实现使用五线 SPI 低功耗方案，因此唤醒方式不可配置，仅支持高电平唤醒。


AT+DEWKIO
^^^^^^^^^
功能：删除 GPIO 作为唤醒源。

执行命令
""""""""

**命令：**

::

    AT+DEWKIO=<io>

**响应：**

::

    OK

参数
""""""""

- **<io>**: GPIO 唤醒 IO 编号。


AT+SLWKTIMER
^^^^^^^^^^^^
功能：配置定时器作为唤醒源。

设置命令
""""""""

**命令：**

::

    AT+SLWKTIMER=<mode>,<timeouts>

**响应：**

::

    OK

参数
""""""""

-  **<mode>**: 0 为待机模式，1 为休眠模式
-  **<timeouts>**: 设置唤醒持续时间（毫秒），一次性唤醒定时器，唤醒后不再进入睡眠（除非重新配置新的唤醒定时器）

示例
""""""""

::

    AT+SLWKTIMER=0,5000                       // 待机模式，5000ms 后唤醒一次



AT+GET_AP_DTIM
^^^^^^^^^^^^^^
功能：查询 STA 从 AP 获取到的当前 DTIM 配置。

查询命令
""""""""

**命令：**

::

    AT+GET_AP_DTIM?

**响应：**

::

    +DTIM:<dtim>
    OK

返回码
""""""""

- ``OK``: 查询成功。
- ``ERROR``: 查询失败。

示例
""""""""

::

    AT+GET_AP_DTIM?
    +DTIM:3
    OK


AT+GET_TWT_SUPPORTED
^^^^^^^^^^^^^^^^^^^^
功能：查询当前固件或平台是否支持 TWT（Target Wake Time）。

查询命令
""""""""

**命令：**

::

    AT+GET_TWT_SUPPORTED?

**响应：**

::

    +TWT_SUPPORT:<support>
    OK

参数
""""""""

- **<support>**:

   - 0: 不支持。
   - 1: 支持。

返回码
""""""""

- ``OK``: 查询成功。
- ``ERROR``: 查询失败。

示例
""""""""

::

    AT+GET_TWT_SUPPORTED?
    +TWT_SUPPORT:1
    OK


AT+SLWKDTIM
^^^^^^^^^^^
功能：配置 DTIM 作为唤醒源

设置命令
""""""""

**命令：**

::

    AT+SLWKDTIM=<dtim>

**响应：**

::

    OK

参数
""""""""

-  **<dtim>**: 设置唤醒 DTIM 值。

示例
""""""""

::

    AT+SLWKDTIM=10                      // 设置 DTIM10 用于唤醒


AT+SLCLDTIM
^^^^^^^^^^^
功能：删除 DTIM 配置

设置命令
""""""""

**命令：**

::

    AT+SLCLDTIM

**响应：**

::

    OK

示例
""""""""

::

    AT+SLCLDTIM


AT+TWT_PARAM
^^^^^^^^^^^^
功能：设置 TWT 参数。

设置命令
""""""""

**命令：**

::

    AT+TWT_PARAM=<setup type>,<flow type>,<exponent>,<wakeup duration>,<wake interval mantissa>

**响应：**

::

    OK

参数
""""""""

-  **Setup type (s):** 0: 请求，1: 建议，2: 要求
-  **Flow type (t):** 0: 公告式 TWT，1: 非公告式 TWT（仅支持非公告式）
-  **Wake Interval Exponent:** 指定唤醒间隔指数
-  **Wake Duration (n):** 最小唤醒持续时间（微秒）
-  **Wake Interval Mantissa (m):** 用于精确间隔调整的尾数
-  **Service Period (SP):** SP = WakeDuration × 256μs
-  **Wakeup Interval:** 唤醒间隔 = wake_int_mantissa << WakeIntervalExponent μs

示例
""""""""

::

    AT+TWT_PARAM=1,1,13,128,1000                       // SP = 32.768 ms，唤醒间隔 = 8.192 秒


**注**
""""""""

- **REQUEST 类型：** 当响应 STA/AP 指定目标唤醒时间值时，TWT 元素的目标唤醒时间字段设为 0，其他字段由请求 STA 建议。
- **SUGGEST 类型：** 请求 STA 在设置期间建议目标唤醒时间和其他参数，响应 STA 可接受或拒绝，连接仍可能基于请求或响应方参数建立。
- **DEMAND 类型：** 请求 STA 强制要求目标唤醒时间和参数，若响应方不支持则设置失败。
- **服务周期计算公式：** Service Period (SP) = (<wakeup duration>/10) 毫秒
  *示例：* AT+TWT_PARAM=1,1,13,128,1000 → SP = (128/10) = 12.8 毫秒
- **唤醒间隔计算公式：** TWT Wake Interval = ((2^<exponent>)/<wake interval mantissa>) 秒
  *示例：* AT+TWT_PARAM=1,1,13,128,1000 → 唤醒间隔 = ((2^12)/1000) = 8.192 秒


AT+TWT_SLEEP
^^^^^^^^^^^^
功能：进入 TWT 低功耗模式

设置命令
""""""""

**命令：**

::

    AT+TWT_SLEEP

**响应：**

::

    OK

示例
""""""""

::

    AT+TWT_SLEEP


AT+TWT_TEARDOWN
^^^^^^^^^^^^^^^
功能：拆除目标唤醒时间（TWT）会话。

设置命令
""""""""

**命令：**

::

    AT+TWT_TEARDOWN=<neg_type>,<all_twt>[,<flow_id>]

**响应：**

::

    OK

或

::

    ERROR

参数
""""""""

- **<neg_type>**: TWT 协商类型

   - 0: 单独协商（针对指定 TWT 流拆除）
   - 1: 在下一个唤醒 TBTT 协商拆除（当前不支持）
- **<all_twt>**: 是否拆除所有 TWT 流

   - 0: 仅拆除指定 TWT 流（由 <flow_id> 指定）
   - 1: 拆除所有现有 TWT 流
- **<flow_id>**: 待拆除的 TWT 流 ID（<all_twt>=0 时必填）

**注**
""""""""

- 内部 RC 误差可能导致唤醒间隔不准确（如 30 秒内偏差 60 毫秒）。
- **外部振荡器要求：** 测试必须在带外部晶体振荡器的板卡上进行，以最小化 RTC 时钟偏差。
- ***路由器兼容性：** 使用支持 TWT 的路由器测试（如 TP-Link AX5400）。
- 当前仅支持单独协商类型（0）。
- <all_twt>=1 时无需 <flow_id> 参数。
- 使用本命令前设备必须处于 TWT 模式。

示例
""""""""

::

    // 拆除 ID 为 1 的特定 TWT 流
    AT+TWT_TEARDOWN=0,0,1

    // 拆除所有 TWT 流
    AT+TWT_TEARDOWN=0,1


AT+TWT_STATUS
^^^^^^^^^^^^^
功能：查询当前 TWT（Target Wake Time）会话状态。

查询命令
""""""""

**命令：**

::

    AT+TWT_STATUS?

**响应：**

如果存在活动 TWT 会话：

::

    +TWT:ACTIVE:<flow_id>,<flow_type>,<flow_type_str>,<wake_int_exp>,<min_wake_dur>,<wake_int_mantissa>

    OK

如果没有活动 TWT 会话：

::

    +TWT:INACTIVE

    OK

参数
""""""""

- **<flow_id>**: TWT 流 ID。
- **<flow_type>**: TWT 流类型，0 表示公告式，1 表示非公告式。
- **<flow_type_str>**: 流类型字符串，``"ANNOUNCED"`` 或 ``"UNANNOUNCED"``。
- **<wake_int_exp>**: 唤醒间隔指数。
- **<min_wake_dur>**: 最小 TWT 唤醒持续时间。
- **<wake_int_mantissa>**: 唤醒间隔尾数。

示例
""""""""

::

    AT+TWT_STATUS?

    +TWT:ACTIVE:0,1,UNANNOUNCED,10,255,512

    OK


AT+LP_INTERVAL_GET
^^^^^^^^^^^^^^^^^^
功能：查询 Station 省电模式下的 listen interval 值。

查询命令
""""""""

**命令：**

::

    AT+LP_INTERVAL_GET

**响应：**

::

    +LP INTERVAL:<interval>

    OK

参数
""""""""

- **<interval>**: listen interval 值，表示 STA 在省电模式下唤醒监听 beacon 的间隔。


AT+START_KEEPALIVE
^^^^^^^^^^^^^^^^^^
功能：启动周期性发送 Null data 帧，以维持与 AP 的连接。

设置命令
""""""""

**命令：**

::

    AT+START_KEEPALIVE=<period>

**响应：**

::

    OK

参数
""""""""

- **<period>**: Null data 帧发送间隔，单位：秒。

注意事项
""""""""

-  该命令会创建定时器，周期性向已连接的 AP 发送 Null data 帧，避免空闲期间连接超时。
-  该功能仅在已连接 AP 时生效。

示例
""""""""

::

    AT+START_KEEPALIVE=30

    OK


AT+STOP_KEEPALIVE
^^^^^^^^^^^^^^^^^
功能：停止周期性 Null data 帧发送。

执行命令
""""""""

**命令：**

::

    AT+STOP_KEEPALIVE

**响应：**

::

    OK

注意事项
""""""""

-  该命令停止由 AT+START_KEEPALIVE 创建的定时器。
-  如果当前没有活动的 keepalive 定时器，该命令仍返回 OK。

示例
""""""""

::

    AT+STOP_KEEPALIVE

    OK


AT+GET_CLOCK
^^^^^^^^^^^^
功能：获取当前时钟源。

执行命令
""""""""

**命令：**

::

    AT+GET_CLOCK

**响应：**

::

    +GET_CLOCK:<source>

    OK

参数
""""""""

- **<source>**: 当前时钟源 ID
   - 1: RC 作为 RTC 时钟源
   - 2: 无源晶体振荡器作为 RTC 时钟源
   - 3: 有源晶体振荡器作为 RTC 时钟源

示例
""""""""

::

    AT+GET_CLOCK

    // 响应
    +GET_CLOCK:1

    OK

AT+SET_CLOCK
^^^^^^^^^^^^
功能：设置系统时钟源。

执行命令
""""""""

**命令：**

::

    AT+SET_CLOCK=<source>

**响应：**

::

    OK

参数
""""""""

- **<source>**: 待设置的时钟源
   - 1: RC 作为 RTC 时钟源
   - 2: 无源晶体振荡器作为 RTC 时钟源
   - 3: 有源晶体振荡器作为 RTC 时钟源

**注**
""""""""

- 更改时钟源可能影响系统性能和功耗。
- 某些时钟源可能在特定电源模式下不可用。

示例
""""""""

::

    AT+SET_CLOCK=1

    // 响应
    OK



生成 romfs.bin
--------------

首先，需要创建一个新的 romfs 文件夹，并将需要烧录的证书文件放置在 romfs 目录下：

::

    romfs$
    ca_01.crt  cert_01.crt  private_01.key


然后，使用 SDK 目录中的 genromfs 工具生成 romfs.bin。可以在 Makefile 中添加以下命令：

::

    $(shell ./tools/genromfs -d romfs/ -f ./build/build_out/romfs.bin)

在闪存配置文件 "flash_prog_cfg.ini" 中添加下载 romfs 分区的选项：

::

    #media factory
    [romfs]
    filedir = ./build/build_out/romfs.bin
    address = 0x378000

address 字段为实际 media 分区的地址。BL616DK的AT 2.0示例从
``components/net/netbus/atmodule/config/partition_cfg_4M.toml`` 读取该地址。
其他工程按实际使用的分区表填写，例如：

::

    bsp/board/<chip_name>/config/partition_cfg_4M.toml
    或
    bsp/board/<chip_name>/config_8M/partition_cfg_8M.toml

最后，执行命令行固件下载命令后，romfs.bin 文件也会被下载到芯片中：

::

    make flash CHIP=bl616 COMX=<com_port>


HTTPS 本地服务搭建
------------------

https.py

::

    import http.server
    import ssl
    import sys
    from socketserver import ThreadingMixIn
    import threading

    class httpHandler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            response = "Hello World"

            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(response)))
            self.end_headers()

            self.wfile.write(response.encode())
        def do_HEAD(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len("Hello World")))
            self.end_headers()
        def do_POST(self):
            self.send_response(405)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len("POST Method success")))
            self.end_headers()
            self.wfile.write(b"POST Method success")
        def log_message(self, format, *args):
            return

    class ThreadedHTTPServer(ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = True

    class HttpsServer:
        def __init__(self, ip, port, certfile, keyfile, ca_certs=None):
            self.server_address = (ip, port)
            self.certfile = certfile
            self.keyfile = keyfile
            self.ca_certs = ca_certs
            self.httpd = ThreadedHTTPServer(self.server_address, httpHandler)

            # 启用带客户端证书验证的服务器端 SSL
            self.httpd.socket = ssl.wrap_socket(
                self.httpd.socket,
                certfile=self.certfile,
                keyfile=self.keyfile,
                server_side=True,
                cert_reqs=ssl.CERT_REQUIRED,  # 需要客户端证书
                ca_certs=self.ca_certs  # 用于客户端验证的 CA 证书路径
            )
            self.thread = None

        def start_server(self):
            if self.thread is None:
                self.thread = threading.Thread(target=self.httpd.serve_forever)
                self.thread.start()
                print(f"服务器已启动，地址：https://{self.server_address[0]}:{self.server_address[1]}")
            else:
                print("服务器已在运行。")

        def stop_server(self):
            if self.thread is not None:
                self.httpd.shutdown()
                self.thread.join()
                self.thread = None
                print("服务器已停止。")
            else:
                print("服务器未运行。")

    # 示例用法：
    if __name__ == "__main__":
        ip = sys.argv[1]
        port = int(sys.argv[2])
        certfile = sys.argv[3]
        keyfile = sys.argv[4]
        ca_certs = sys.argv[5] if len(sys.argv) > 5 else None  # 可选的客户端验证 CA 证书

        server = HttpsServer(ip, port, certfile, keyfile, ca_certs)
        server.start_server()

        try:
            input("按回车键停止服务器...\n")
        finally:
            server.stop_server()


1. 使用提供的 Python 代码快速搭建本地 HTTPS 服务器。创建新的 https.py 文件，将代码复制到文件中，并运行以下命令：

::

    python3 https.py 192.168.31.112 4443 lfs/lfs/server_1.crt lfs/lfs/server_1.key lfs/lfs/ca_1.crt

2. BL HTTPS 双向认证

::

    AT+HTTPSSLCFG=0,3,"client_1.crt","client_1.key","ca_1.crt"


3. BL HTTPS 服务器认证

在 https.py 代码中注释掉以下行以禁用客户端验证：cert_reqs=ssl.CERT_REQUIRED,  # Require client certificate

::

    AT+HTTPSSLCFG=0,1,,,"ca_1.crt"


4. BL HTTPS 客户端认证

::

    AT+HTTPSSLCFG=0,2,"client_1.crt","client_1.key"

5. BL HTTPS 无认证

在 https.py 代码中注释掉以下行以禁用客户端验证：cert_reqs=ssl.CERT_REQUIRED,  # Require client certificate

::

    AT+HTTPSSLCFG=0,0

6. BL HTTPS Head 请求

::

    AT+HTTPCLIENT=0,1,0,"https://192.168.31.112:4443/"


7. BL HTTPS Get 请求

::

    AT+HTTPCLIENT=0,2,0,"https://192.168.31.112:4443/"



8. BL HTTPS Post 请求

::

    AT+HTTPCLIENT=0,3,0,"https://192.168.31.112:4443/"


9. BL HTTPS Put 请求

::

    AT+HTTPCLIENT=0,4,0,"https://192.168.31.112:4443/"



MQTT 本地服务搭建
-----------------

1. 安装 mosquitto

::

    sudo apt install mosquitto

2. 设置密码

::

    mosquitto_passwd -c /etc/mosquitto/passwd bflb

输入两次密码，例如：

::

    12345678

3. 配置证书

::

    cp {case_path}/lfs/lfs/server_1.crt /etc/mosquitto/server_1.crt

    cp {case_path}/lfs/lfs/server_1.key /etc/mosquitto/server_1.key

    cp {case_path}/lfs/lfs/ca_1.crt /etc/mosquitto/ca_1.crt


4. 启动 MQTT 服务

::

    mosquitto -c /etc/mosquitto/mosquitto.conf

5. PC 订阅主题

::

    mosquitto_sub -h 192.168.31.156 -u bflb -P 12345678 --cafile lfs/lfs/ca_1.crt --cert lfs/lfs/client_1.crt --key lfs/lfs/client_1.key -t "test/topic1" --tls-version tlsv1.2 --insecure


6. BL MQTT 用户配置

::

    AT+MQTTUSERCFG=0,4,"BL001","bflb","12345678","client_1.crt","client_1.key","ca_1.crt"

7. BL 连接到 MQTT 代理

::

    AT+MQTTCONN=0,"192.168.31.156",8883,0

8. BL 发布消息

::

    AT+MQTTPUB=0,"test/topic1","This is a MQTT test",2,0


9. BL 订阅主题

::

    AT+MQTTSUB=0,"test/topic2",0

10. PC 发布消息

::

    mosquitto_pub -h 192.168.31.156 -p 8883 -u bflb -P 12345678 --cafile lfs/lfs/ca_1.crt --cert lfs/lfs/client_1.crt --key lfs/lfs/client_1.key -t "test/topic2" -m "Hello MQTT" --tls-version tlsv1.2 --insecure


使用 HiveMQ 的 MQTT TLS 方案
----------------------------

a. 无服务器版本验证步骤
~~~~~~~~~~~~~~~~~~~~~~~

1. 从 HiveMQ 下载代理根 CA 证书（isrgrootx1.pem），并放置在以下文件夹：

examples/spi_wifi/lfs/lfs/isrgrootx1.pem

2. 在 examples/spi_wifi/ 文件夹中运行 "make" 重新构建项目，并使用 BLonn_Flash 工具烧录镜像。

3. 在 HiveMQ 网络控制台中，根据无服务器计划创建代理，并设置相应凭证（例如，用户名 = BL_test_0，密码 = BL123456，权限设置为发布 & 订阅）。具体步骤请参考 HiveMQ 官方文档。

4. 将 BL 连接到 WiFi AP（根据需要调整 SSID 和密码）：

AT+CWMODE=1

AT+CWJAP="8E88",""

5. 配置 MQTT 用户设置：

AT+MQTTUSERCFG=0,2,"bflb","BL_test_0","BL123456","","","isrgrootx1.pem" （0 表示本地客户端索引；2 表示使用单向 TLS，客户端验证服务器证书；"bflb" 是 MQTT 客户端 ID；"BL_test_0"/"BL123456" 是控制台设置的用户名/密码；isrgrootx1.pem 是代理根 CA。）

6. 配置 MQTT SSL/TLS SNI。实践证明必须设置 SNI，否则连接会失败（可能因为 HiveMQ 代理使用 SNI 识别正确的代理实例）：

AT+MQTTSNI=0,"8f3ef71da5bf445eb0669e56eecef396.s1.eu.hivemq.cloud"

7. 配置 MQTT 连接属性：

AT+MQTTCONNCFG=0,120,0,"","",0,0 （0 表示本地客户端索引；120 是 MQTT 客户端心跳时间（秒）；最后一个 0 表示禁用干净会话。）

8. 发起 MQTT 连接：

AT+MQTTCONN=0,"8f3ef71da5bf445eb0669e56eecef396.s1.eu.hivemq.cloud",8883,0 （注意：此处提供的主机和端口必须与 HiveMQ 代理控制台一致。）

9. 订阅所有主题：

AT+MQTTSUB=0,"#",0

10. 发布主题消息：

AT+MQTTPUB=0,"/test/bflb","What's up guys",0,0


b. 入门版本验证步骤
~~~~~~~~~~~~~~~~~~~

1. 从 HiveMQ 下载代理根 CA 证书（isrgrootx1.pem），并放置在以下文件夹：

examples/spi_wifi/lfs/lfs/isrgrootx1.pem

2. 在 examples/spi_wifi/ 文件夹中运行 "make" 重新构建项目，并使用 BLFlash 工具烧录镜像。

3. 在 HiveMQ 网络控制台中，根据入门计划创建代理，并设置相应凭证（例如，用户名 = BL_test_0，密码 = BL123456，权限设置为发布 & 订阅）。同时，将 ca_1.crt 作为根 CA 添加到代理中以验证设备证书。具体步骤请参考 HiveMQ 官方文档。

4. 将 BL 连接到 WiFi AP（根据需要调整 SSID 和密码）：

AT+CWMODE=1

AT+CWJAP="8E88",""

5. 配置 MQTT 用户设置：

AT+MQTTUSERCFG=0,4,"changeme","BL_test_0","BL123456","client_1.crt","client_1.key","isrgrootx1.pem" （0 表示本地客户端索引；4 表示使用双向 TLS；"changeme" 是 MQTT client_id；"BL_test_0"/"BL123456" 是控制台设置的用户名/密码；client_1.crt 是 ca_1 颁发的设备 x509 证书；client_1.key 是与设备证书匹配的私钥；isrgrootx1.pem 是代理根 CA。）

6. 配置 MQTT SSL/TLS SNI。实践证明必须设置 SNI，否则连接会失败（可能因为 HiveMQ 代理使用 SNI 识别目标代理实例）：

AT+MQTTSNI=0,"indigosquash-2lk628.a02.usw2.aws.hivemq.cloud"

7. 配置 MQTT 连接属性：

AT+MQTTCONNCFG=0,120,0,"","",0,0 （0 表示本地客户端索引；120 是 MQTT 客户端心跳时间；最后一个 0 表示禁用干净会话。）

8. 发起 MQTT 连接：

AT+MQTTCONN=0,"indigosquash-2lk628.a02.usw2.aws.hivemq.cloud",8883,0 （注意：此处主机和端口必须与 HiveMQ 代理控制台信息一致。）

9. 订阅所有主题：

AT+MQTTSUB=0,"#",0

10. 发布主题消息：

AT+MQTTPUB=0,"/test/bflb","What's up guys",0,0
