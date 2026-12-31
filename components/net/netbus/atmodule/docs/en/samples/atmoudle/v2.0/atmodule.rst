==============
AT Command Set
==============

Introduction
============

This document introduces the AT command set and how to use it. The command set includes: basic AT commands, Wi-Fi\ :sup:`®` function AT commands, TCP/IP toolbox AT commands, and Bluetooth\ :sup:`®` LE-related AT commands.

AT command types
================

AT commands are divided into three types

- **Query command**

  - Format: ``AT+<x>?``
  - Description: Retrieves the current value of a parameter.

- **Set command**

  - Format: ``AT+<x>=<···>``
  - Description: Sets user-defined parameters to specified values.

- **Execute command**

  - Format: ``AT+<x>``
  - Description: Executes the function associated with a variable parameter, enforcing immutability within the module.

.. note::

    - Not every AT command has all three types mentioned above.
    - Currently, only strings and integers are supported as input parameters in AT commands.
    - Angle brackets ``< >`` indicate required parameters.
    - Square brackets ``[ ]`` indicate optional parameters that can be omitted. The default value of the parameter will be used instead when you omit it.
    - If the parameter you want to omit is followed by another parameter, you must use a comma to indicate it. For example: ``AT+CWJAP="ssid","password",,1``.
    - String values need to be enclosed in double quotation marks, such as: ``AT+CWSAP="AP-NAME","12345678"``.
    - Each AT command shouldn't exceed 256 bytes in length.
    - AT commands end with a new line (CR-LF), so the serial tool should be set to New Line Mode.
    - The parameter storage in AT commands is implemented using the EasyFlash library.


AT message types
================
Two types of AT messages are returned from the AT command port: responses and reports.

AT response messages
--------------------
Each AT command input returns response messages to inform the sender of the result of the AT command. The final message in a response will always be either 'OK' or 'ERROR'.


- **OK**: AT command processed successfully and returned OK
- **ERROR**: AT command error or an error occurred during execution
- **SEND OK**: Data has been sent to the protocol stack
- **SEND FAIL**: An error occurred while sending the data to the protocol stack
- **SEND CANCELLED**: Cancel sending data in Wi-Fi normal transmission mode
- **+<Command Name>:``...``**: Provides detailed results of the AT command processing to the sender.


AT message reports
------------------
AT will report important state changes or messages in the system.


- **ready**: The AT firmware is ready
- **busy p...**: Busy processing. The system is handling the previous command and can't accept new input
- **ERR CODE:<0x%08x>**: Error code for different commands
- **+CW:CONNECTING**: Wi-Fi station interface is connecting to an AP
- **+CW:CONNECTED**: Wi-Fi station interface has connected to an AP
- **+CW:ERROR,<reason_code>**: Wi-Fi station interface connection to AP failed (<reason_code>: optional failure reason)
- **+CW:GOTIP**: Wi-Fi station interface has obtained the IPv4 address
- **+CW:DISCONNECTED**: Wi-Fi station interface has disconnected from an AP
- **+CW:STA_CONNECTED <sta_mac>**: A station has connected to the Wi-Fi softAP interface of AT (<sta_mac>: MAC address)
- **+CW:STA_DISCONNECTED <sta_mac>**: A station has disconnected from the Wi-Fi softAP interface of AT (<sta_mac>: MAC address)
- **+CWLAP:(<ecn>,<"ssid">,<rssi>,<"mac">,<channel>,<freq_offset>,<freqcal_val>,<pairwise_cipher>,<group_cipher>,<wifi_protocol>,<wps>)**: Wi-Fi scan result for an access point
- **+CW:SCAN_DONE**: Wi-Fi scan completed
- **+CWSTATE:<state>,"<ssid>"**: Response to the `AT+CWSTATE`_ query.
- **+CWJAP:"<ssid>","<bssid>",<channel>,<rssi>,<authmode>**: Wi-Fi join AP result (<ssid>: SSID, <bssid>: MAC, <channel>, <rssi>, <authmode>)
- **+CWRECONNCFG:<interval>,<repeat>**: Wi-Fi reconnect configuration (<interval>: seconds, <repeat>: count)
- **+CWLAPOPT:<sort_enable>,<print_mask>,<rssi_filter>,<authmode_mask>,<max_count>**: Wi-Fi scan options
- **+CWSAP:"<ssid>","<pwd>",<channel>,<authmode>,<maxconn>,<hidden>**: SoftAP configuration
- **+CWLIF:<ip>,<mac>**: List of stations connected to the SoftAP
- **+CWDHCP:<state>**: DHCP state
- **+CWDHCPS:<lease_time>,<start_ip>,<stop_ip>**: DHCP server configuration
- **+CWAUTOCONN:<state>**: Autoconnect state
- **+CIPSTAMAC:"<mac>"**: Station MAC address
- **+CIPAPMAC:"<mac>"**: SoftAP MAC address
- **+CIPSTA:<item>:"<value>"**: Station IP/gateway/netmask/IPv6
- **+CIPAP:<item>:"<value>"**: SoftAP IP/gateway/netmask/IPv6
- **+CWAPPROTO:<proto>**: SoftAP protocol
- **+CWSTAPROTO:<proto>**: Station protocol
- **+CWHOSTNAME:<hostname>**: Host name
- **+CWCOUNTRY:<policy>,"<country>",<start_channel>,<total_channel_count>**: Country configuration
- **+CWEVT:<enable>**: Wi-Fi event enable
- **+CWANTENABLE:<dyn>,<stat>,<pin>**: Antenna configuration
- **+CWANT:<ant>**: Current antenna
- **+CWANTNUM:<num>**: Antenna count
- **+CWNETMODE:<mode>**: Network mode
- **CONNECT / <link_id>,CONNECT**: A network connection has been established. Single-connection mode reports ``CONNECT``; multiple-connection mode reports ``<link_id>,CONNECT``.
- **CLOSED / <link_id>,CLOSED**: A network connection has closed. Single-connection mode reports ``CLOSED``; multiple-connection mode reports ``<link_id>,CLOSED``.
- **+LINK_CONN:<status_type>,<link_id>,"<type>",<terminal_type>,"<remote_ip>",<remote_port>,<local_port>**: Detailed connection info for TCP/UDP/SSL
- **+CIPSTATE:<link_id>,"<type>","<remote_ip>",<remote_port>,<local_port>,<terminal_type>**: Connection status
- **+ERRNO:<errno>**: Socket error from AT+CIPSTART or AT+CIPSERVER when AT+SYSLOG=1 and a socket error code is available
- **+CIPSENDL:<sent_length>,<recv_length>**: Send progress in normal transmission mode
- **+CIPSENDLCFG:<report_size>,<transmit_size>**: AT+CIPSENDL configuration
- **+CIPDINFO:<true|false>**: Data info mode
- **+CIPEVT:<enable>**: Network event enable
- **+CIPMUX:<mode>**: Multiplex mode
- **+CIPRECVMODE:<mode>**: Passive receive mode
- **+CIPRECVBUF:<size>**: Socket receive buffer size
- **+CIPRECVLEN:<data_len>**: Readable data length. Multiple-connection mode returns five comma-separated fields followed by a comma.
- **+CIPSERVER:<enable>,<port>,"<type>",<ca_enable>,<netif>**: Server config
- **+CIPSERVERMAXCONN:<maxconn>**: Maximum server connections
- **+CIPSSLCSNI:<link_id>,"<sni>"**: SSL SNI configuration
- **+CIPSSLCPSK:<link_id>,"<psk>","<hint>"**: SSL client PSK configuration
- **+CIPSTO:<timeout>**: Server timeout
- **+CIPSNTPCFG:<enable>,<timezone>,"<server1>","<server2>","<server3>"**: SNTP configuration
- **+CIPSNTPTIME:<time>**: SNTP time
- **+CIPSNTPINTV:<interval>**: SNTP interval
- **+CIPRECONNINTV:<interval>**: Reconnect interval
- **+MDNS:<data_len>,...**: mDNS query result
- **+PING:<time>|TIMEOUT**: Ping result. Time is reported in milliseconds.
- **+GET_CLOCK:<source>**: Clock source
- **+TWT:ACTIVE:<s>,<t>,<e>,<n>,<m>,<type>**: TWT active information
- **+TWT:INACTIVE**: TWT inactive
- **+SYSRAM:<free>,<minimum_ever_free>**: Current and minimum-ever free heap sizes
- **+SYSMSG:<byte>**: System message configuration
- **+SYSTIMESTAMP:<timestamp>**: System timestamp
- **+SYSLOG:<enable>**: System log enable
- **+SYSSTORE:<enable>**: System store enable
- **+TEMP:<temp>**: Temperature
- **+IOIN=<pin>:<value>**: IO input value
- **+PART:<idx>,<type>,"<name>",<addr>,<size>,<used>,<total>**: Partition information
- **+OTASTART:<flag>**: OTA start
- **+FS:READ,<size>,<data>**: File read
- **+FS:SIZE,<size>**: File size
- **+FS:LIST**: File list
- **+GMACSLOT[0-2]:<mac>**: MAC slot information
- **+VBAT:<vbat_mv>**: Battery voltage
- **+IPD,[<link_id>,]<length>[,"<remote_ip>",<remote_port>][:<data>]**: Data received from the network. Format depends on AT+CIPMUX, AT+CIPRECVTYPE, AT+CIPDINFO (see note below)
- **+MQTTCONNECTED:<LinkID>,<scheme>,<"host">,<"port">,<"path">,<reconnect>**: MQTT connection established
- **+MQTTDISCONNECTED:<LinkID>**: MQTT connection closed
- **+MQTTSUBRECV:<LinkID>,<"topic">,<data_length>,<data>**: MQTT message received on a subscribed topic
- **+WS_CONNECTED:<link_id>**: WebSocket connection established
- **+WS_DISCONNECTED:<link_id>**: WebSocket connection closed
- **+WS_DATA:<link_id>,...**: WebSocket data received in the format set by `AT+WSDATAFMT`_
- **+MQTTUSERCFG:<linkid>,<scheme>,"<client_id>","<username>","<password>","<lwt_topic>","<lwt_msg>","<lwt_qos>"**: MQTT user config
- **+MQTTCLIENTID:<linkid>,"<client_id>"**: MQTT client ID
- **+MQTTUSERNAME:<linkid>,"<username>"**: MQTT username
- **+MQTTPASSWORD:<linkid>,"<password>"**: MQTT password
- **+MQTTCONNCFG:<linkid>,<keepalive>,<clean_session>,"<will_topic>","<will_msg>",<will_qos>,<will_retain>**: MQTT connection config
- **+MQTTSUB:<linkid>,<msg_id>,<topic>,<qos>**: MQTT subscribe
- **+MQTTSUB:ALREADY_SUBSCRIBE**: Already subscribed
- **+MQTTUNSUB:NO_UNSUBSCRIBE**: No unsubscribe
- **+MQTTSNI:<linkid>,<sni>**: MQTT SNI
- **+HTTPSTATUS:<linkid>,<result>**: HTTP status
- **+HTTPSSLCFG:<linkid>,<sslmode>,"<ca>","<cert>","<key>"**: HTTP SSL config
- **+HTTPGETSIZE:<linkid>,<content_len>**: HTTP GET size
- **+HTTPURLCFG:<linkid>,<url_size>,<url>**: HTTP URL config
- **+HTTPRECVMODE:<mode>**: HTTP receive mode
- **+HTTPRECVBUF:<size>**: HTTP receive buffer size
- **+HTTPRECVLEN:<linkid>,<size>**: HTTP receive length
- **Data in passthrough mode**: In passthrough mode, data has been received from the network or Bluetooth
- **SEND CANCELLED**: Cancel sending data in Wi-Fi normal transmission mode
- **+BLECONN:<idx>,"<addr>"**: A Bluetooth LE connection established
- **+BLEDISCONN:<idx>,"<addr>"**: A Bluetooth LE connection ends
- **+BLE:CONNPARAM:<idx>,<min_interval>,<max_interval>,<cur_interval>,<latency>,<timeout>**: Bluetooth LE connection parameters update
- **+BLESCAN:"<addr>",<rssi>,<adv_data>,<scan_rsp_data>,<addr_type>**: Bluetooth LE scan information of nearby devices
- **+BLE:DATALENUPDATED:<idx>,<tx_octets>,<tx_time>,<rx_octets>,<rx_time>**: Bluetooth LE data length updated
- **+BLE:PASSKEYDISPLAY:<passkey>**: Bluetooth pairing passkey display
- **+BLE:PASSKEYCONFIRM:<addr>PASSKEY:<passkey>**: Bluetooth pairing passkey confirm (<addr>: MAC address, <passkey>: 6-digit passkey)
- **+BLE:PASSKEYENTRY:<addr>**: Bluetooth pairing passkey entry (<addr>: MAC address)
- **+BLE:PAIRCANNELED:<addr>**: Bluetooth pairing canceled (<addr>: MAC address)
- **+BLE:PAIRINGCONFIRM:<addr>**: Bluetooth pairing confirm (<addr>: MAC address)
- **+BLE:PAIRINGCOMPLETED:<bonded> BTADDR: <addr> LTK: <ltk>**: Bluetooth pairing completed (<bonded>: Bonded/Paired, <addr>: MAC address, <ltk>: LTK)
- **+BLE:PAIRINGFAILED:<addr>**: Bluetooth pairing failed (<addr>: MAC address)
- **+BLESECGETLTKLIST:BONDADDR<addr>LTK:<ltk>**: Bluetooth LTK list (<addr>: MAC address, <ltk>: LTK)
- **+BLE:GATTWRITE:<idx>,<srv_idx>,<char_idx>,<len>,<data>**: Bluetooth GATT write (<idx>: connection index, <srv_idx>: service index, <char_idx>: characteristic index, <len>: length, <data>: data )
- **+BLE:READPERMISSION:<idx>,<srv_idx>,<char_idx>**: Bluetooth GATT server read permission event (notifies that a remote client issued a read request on characteristic <char_idx> in service <srv_idx> for connection <idx>)
- **+BLE:GATTREAD:<idx>,<srv_idx>,<char_idx>,<len>**: Bluetooth GATT read (<idx>: connection index, <srv_idx>: service index, <char_idx>: characteristic index, <len>: length)
- **+BLE:NOTIFICATION:<status>,<srv_idx>,<char_idx>**: Bluetooth notification (<status>: 0=disable, 1=enable, <srv_idx>, <char_idx>)
- **+BLE:NOTIDATA:<idx>,<srv_idx>,<char_idx>,<len>,<data>**: Bluetooth notification data (<idx>: connection index, <srv_idx>: service index, <char_idx>: characteristic index, <len>: data_length , <data>: data)
- **+BLE:SRV:<idx>,<srv_idx>,<uuid>,<type>,<start_handle>,<end_handle>**: Bluetooth service info
- **+BLE:SRVCHAR:<idx>,<srv_idx>,<char_idx>,<uuid>,<props>,<handle>,<value_handle>**: Bluetooth characteristic info
- **+BLE:MTUSIZE:<idx>,<mtu>**: Bluetooth MTU size
- **+BLE:IAS:<hex>**: Bluetooth Immediate Alert Service
- **+BLEINIT:<role>**: Bluetooth init role
- **+BLEADDR:"<addr>"**: Bluetooth address
- **+BLESTATICADDR:"<addr>"**: Bluetooth static random address
- **+BLENAME:<name>**: Bluetooth name
- **+BLESCANPARAM:<interval>,<window>,<type>,<own_addr_type>,<filter_policy>**: Bluetooth scan params
- **+BLEADVPARAM:<interval_min>,<interval_max>,<type>,<own_addr_type>**: Bluetooth adv params
- **+BLECONN:<idx>,"<addr>"**: Bluetooth connection
- **+BLECONNPARAM:<idx>,<interval>,<latency>,<timeout>,<min_ce>,<max_ce>**: Bluetooth connection params
- **+BLEGATTSSRV:<idx>,"<uuid>",<type>,<uuid_type>**: Bluetooth GATT server service
- **+BLEGATTSCHAR:<idx>,<srv_idx>,"<uuid>",<prop>,<perm>,<uuidtype>**: Bluetooth GATT server char
- **+BLETXPWR:<pwr>**: Bluetooth TX power
- **+BLESECPARAM:<param>,<level>,<bond>**: Bluetooth security param
- **+BLEBASLEVEL:<level>**: Bluetooth battery level
- **+QUITT**: AT quits from the Wi-Fi passthrough mode

.. note::

   - In normal transmission mode, active receive without AT+CIPDINFO reports
     ``+IPD,<length>:<data>`` in single-connection mode or
     ``+IPD,<link_id>,<length>:<data>`` in multiple-connection mode.

   - With AT+CIPDINFO=1, active receive reports
     ``+IPD,<length>,"<remote_ip>",<remote_port>:<data>`` or
     ``+IPD,<link_id>,<length>,"<remote_ip>",<remote_port>:<data>``.
     TCP and SSL frames carry up to 2920 payload bytes. Each UDP datagram is reported in one frame with up to 5760 payload bytes. Larger datagrams are discarded in full. The socket receive buffer and transport interface may impose lower limits. There is no extra line ending after the payload.

   - Passive receive reports ``+IPD,<length>`` or ``+IPD,<link_id>,<length>`` followed by CR-LF. A link reports the next notification after the data is read.

   - Field descriptions:

     - ``link_id``: Connection ID
     - ``length``: Length of the data
     - ``remote_ip``: Remote IP address
     - ``remote_port``: Remote port number
     - ``data``: Actual data content

   - For SSL connections in passive receive mode (``AT+CIPRECVTYPE=1``), the ``length`` returned by the AT command may not match the actual readable SSL data length.
     This is because the AT command prioritizes the readable data length at the SSL layer.
     If the SSL layer has no readable data (for example, length is 0), the AT command will return the readable data length from the socket layer instead.



===================
Basic AT commands
===================

.. table::
    :widths: 30,70
    :width: 100%
    :align: center

    +------------------------+--------------------------------------------------------------------+
    | Command                | Description                                                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT`_                  | Test AT startup                                                    |
    +------------------------+--------------------------------------------------------------------+
    | `AT+GMR`_              | View version information                                           |
    +------------------------+--------------------------------------------------------------------+
    | `AT+CMD?`_             | List all AT commands and types supported in current firmware       |
    +------------------------+--------------------------------------------------------------------+
    | `AT+RST`_              | Restart the module                                                 |
    +------------------------+--------------------------------------------------------------------+
    | `AT+RESTORE`_          | Reset                                                              |
    +------------------------+--------------------------------------------------------------------+
    | `ATE`_                 | Configure AT command echoing                                       |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSRAM?`_          | Query current and minimum-ever free heap sizes                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSMSG?`_          | Query/set system prompt information                                |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSLOG?`_          | Enable or disable the AT error code prompt                         |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSSTORE?`_        | Query/set parameter storage mode                                   |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSMSGFILTER?`_    | Query/set system message filtering                                 |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSMSGFILTERCFG?`_ | Query, add or delete system message filter rules                   |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSREG`_           | Read or write a specified 32-bit system register                   |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSROLLBACK`_      | Roll back to the backup firmware image                             |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSTIMESTAMP?`_    | Query/set the system timestamp                                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+TRANSINTVL?`_      | Query/set the passthrough data aggregation wait time               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+UART_CUR?`_        | Query/set the current UART parameters                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+UART_DEF?`_        | Query/set and save the default UART parameters                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+TEMP?`_            | Query the temperature of the chip                                  |
    +------------------------+--------------------------------------------------------------------+
    | `AT+EFUSE-W`_          | eFuse write operation                                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+EFUSE-R`_          | eFuse read operation                                               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+EFUSE-CFM`_        | eFuse write confirmation will write directly to eFuse              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FLASH-W`_          | Flash write operation                                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FLASH-R`_          | Flash read operation                                               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FLASH-E`_          | Flash erase operation                                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+IOPUPD`_           | Initialize GPIO pins as pull-up/pull-down mode                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+IOOUT`_            | Set GPIO output high/low level                                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+IOIN`_             | Query/set GPIO in the input mode                                   |
    +------------------------+--------------------------------------------------------------------+
    | `AT+IORST`_            | Reset a GPIO's analog input mode                                   |
    +------------------------+--------------------------------------------------------------------+
    | `AT+PART`_             | Get information about the partitions                               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+OTASTART`_         | Start OTA transmission                                             |
    +------------------------+--------------------------------------------------------------------+
    | `AT+OTASEND`_          | Send OTA data                                                      |
    +------------------------+--------------------------------------------------------------------+
    | `AT+OTAFIN`_           | OTA transmission completed                                         |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FS`_               | Filesystem operations                                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+GMAC`_             | Query the MAC addresses of 3 slots in eFuse                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT+PN`_               | Query the part number                                              |
    +------------------------+--------------------------------------------------------------------+
    | `AT+VBAT`_             | Query the voltage value at the supply pin (unit: mV)               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+MINIDUMP`_         | Dump minidump binary by hex                                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT+EFUSE-W-HEX`_      | eFuse write operation with hexadecimal data                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT+EFUSE-R-HEX`_      | eFuse read operation with hexadecimal data                         |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FLASH-W-HEX`_      | Flash write operation with hexadecimal data                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FLASH-R-HEX`_      | Flash read operation with hexadecimal data                         |
    +------------------------+--------------------------------------------------------------------+
    | `AT+FAKEOUTPUT`_       | Query or set the AT output channel                                 |
    +------------------------+--------------------------------------------------------------------+
    | `AT+GSLP`_             | Enter timed deep sleep                                             |
    +------------------------+--------------------------------------------------------------------+
    | `AT+MFG`_              | Restart the module into RF manufacturing test firmware             |
    +------------------------+--------------------------------------------------------------------+
    | `AT+RFCAL`_            | Reload RF parameters and perform full RF calibration               |
    +------------------------+--------------------------------------------------------------------+
    | `AT+RFPOWER`_          | Configure RF transmit power (unsupported)                          |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SLEEP`_            | Query or set the sleep mode                                        |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SLEEPWKCFG`_       | Configure the GPIO wakeup source and trigger level for Light-sleep |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSFLASH`_         | Query, read, write or erase the user partition                     |
    +------------------------+--------------------------------------------------------------------+
    | `AT+SYSMFG`_           | Query, read, write or delete key-value pairs in the user partition |
    +------------------------+--------------------------------------------------------------------+


Basic AT command description
============================


AT
----------
Function: Test AT startup.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT

**Response**

.. container:: screenoutput

 .. code::

    OK

AT+GMR
----------
Function: View version.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+GMR

**Response**

.. container:: screenoutput

 .. code::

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

**Parameters**

-  **<AT version info>**: AT version information
-  **<macsw version info>**: macsw component version information
-  **<phyrf version info>**: phyrf component version information
-  **<fhost version info>**: fhost component version information
-  **<lhal version info>**: LHAL driver version information
-  **<bthost version info>**: bthost component version information
-  **<btblecontroller version info>**: btblecontroller component version information
-  **<SDK version info>**: SDK version information
-  **<compile time>**: Compile time
-  **<Bin version>**: AT firmware version determined at build time.
-  **<module_name>**: Module name specified by ``factory_param/module_name``. Changes take effect on the next query.

Component version information depends on the firmware configuration.

**Example**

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
----------
Function: Restart the module.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+RST

**Response**

.. container:: screenoutput

 .. code::

    OK

AT+RESTORE
----------
Function: Restore factory settings.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+RESTORE

**Response**

.. container:: screenoutput

 .. code::

    OK

AT+CMD?
----------
Function: List all AT commands and types supported in current firmware.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CMD?

**Response**

.. container:: screenoutput

 .. code::

    +CMD:<index>,<AT command name>,<support test command>,<support Query command>,<support Set command>,<support Execute command>

    OK

**Parameters**

-  **<index>**: AT command sequence number.
-  **<AT command name>**: AT command name.
-  **<support test command>**: 0 means not supported, 1 means supported.
-  **<support Query command>**: 0 means not supported, 1 means supported.
-  **<support Set command>**: 0 means not supported, 1 means supported.
-  **<support Execute command>**: 0 means not supported, 1 means supported.

**Example**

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
-------------
Function: Query or set the AT output channel. The setting takes effect immediately. A restart restores the default output channel.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+FAKEOUTPUT?

**Response**

.. container:: screenoutput

 .. code::

    +FAKEOUTPUT:<enable>

    OK

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+FAKEOUTPUT=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<enable>**: Output channel. 0: AT communication port; 1: debug console. The response to this command uses the new channel. The input channel remains unchanged.


AT+GSLP
--------
Function: Enter timed deep sleep. The module boots again after timed wakeup. Runtime state and network connections are not retained.

Set command
^^^^^^^^^^^

**Command**

::

    AT+GSLP=<time>

**Response**

.. container:: screenoutput

 .. code::

    <time>

    OK

**Parameters**

- **<time>**: Sleep duration in milliseconds, from 0 to 2147483647. 0 restarts the module; a positive value enters timed deep sleep.

**Example**

::

    AT+GSLP=1000
    1000

    OK


AT+MFG
--------
Function: Switch to RF manufacturing test firmware. A matching image must be present in the ``mfg`` partition. The module restarts after returning ``OK`` and uses the manufacturing test firmware protocol.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+MFG

**Response**

.. container:: screenoutput

 .. code::

    OK


AT+RFCAL
--------
Function: Reload RF parameters and perform full RF calibration.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+RFCAL

**Response**

.. container:: screenoutput

 .. code::

    OK


AT+RFPOWER
----------
Function: Configure RF transmit power.

This command is not supported in the current version.


AT+SLEEP
--------
Function: Query or set the sleep mode.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SLEEP?

**Response**

.. container:: screenoutput

 .. code::

    +SLEEP:<mode>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SLEEP=<mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<mode>**: Sleep mode, as listed below. The setting is not saved to flash and returns to the default value 0 after restart. When Wi-Fi is enabled, modes 1 and 2 require Station mode.

.. list-table::
   :header-rows: 1

   * - Mode
     - Function
   * - 0
     - Disable Wi-Fi power saving and Light-sleep.
   * - 1
     - Enable Wi-Fi Modem-sleep. The selected power-saving setting is applied when the Station connects or reconnects.
   * - 2
     - Enable tickless low-power operation, allowing Light-sleep while the system is idle. Requires ``CONFIG_USE_LPAPP=y``. Configure GPIO wakeup with ``AT+SLEEPWKCFG``.
   * - 3
     - Listen interval Modem-sleep. Currently unsupported.

**Example**

::

    AT+SLEEP=1
    OK

    AT+SLEEP?
    +SLEEP:1

    OK


ATE
----------
Function: Configure AT command echoing.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    ATE0

or

::

    ATE1

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **ATE0**: Switch echo off.
-  **ATE1**: Switch echo on.

AT+SYSRAM?
----------
Function: Query the current free heap size and the minimum-ever free heap size.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SYSRAM?

**Response**

.. container:: screenoutput

 .. code::

    +SYSRAM:<remaining RAM size>,<minimum_ever_free>
    OK

**Parameters**

-  **<remaining RAM size>**: current system remaining heap size. Unit: byte.
-  **<minimum_ever_free>**: Minimum-ever free heap size. Unit: byte.

**Example**

::

    AT+SYSRAM?
    +SYSRAM:148408,84044
    OK

AT+SYSMSG?
----------
Function: Query/set system prompt information.

Query command
^^^^^^^^^^^^^

**Function**

Query the current system prompt information state.

**Command**

::

    AT+SYSMSG?

**Response**

.. container:: screenoutput

 .. code::

    +SYSMSG:<state>
    OK

Set command
^^^^^^^^^^^

**Function**

Configure system prompt information.

**Command**

::

    AT+SYSMSG=<state>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<state>**: Bitmask ranging from 0 to 7. Default: 0. The bits can be combined.

   - Bit0: Prompt when quitting passthrough mode.

     - 0: Print no exit prompt.
     - 1: Print ``+QUITT`` when quitting passthrough mode using the escape sequence.

   - Bit1: Prompt type when a socket connection is established.

     - 0: Print ``CONNECT`` in single connection mode or ``<link_id>,CONNECT`` in multiple connection mode.
     - 1: Print the detailed prompt ``+LINK_CONN:0,<link_id>,"<ip_type>",<terminal_type>,"<remote_ip>",<remote_port>,<local_port>``.

   - Bit2: Wi-Fi, socket and Bluetooth LE connection status prompts in passthrough mode.

     - 0: Print none of these status prompts in passthrough mode.
     - 1: Allow these status prompts in passthrough mode, including:

       - Socket connection established: ``CONNECT``, ``<link_id>,CONNECT`` or messages prefixed with ``+LINK_CONN:``, depending on Bit1 and the connection mode.
       - Socket disconnected: ``CLOSED`` or ``<link_id>,CLOSED``.
       - Wi-Fi status: ``WIFI CONNECTED``, ``WIFI DISCONNECT``, ``WIFI GOT IP``, ``WIFI GOT IPv6 LL``, ``WIFI GOT IPv6 GL``.
       - SoftAP events: Messages prefixed with ``+STA_CONNECTED:`` or ``+STA_DISCONNECTED:``.
       - Bluetooth LE connected or disconnected: Messages prefixed with ``+BLECONN:`` or ``+BLEDISCONN:``.

.. note::

    - Bit2 only controls the above status prompts in passthrough mode. These prompts are not restricted by Bit2 in command mode.
    - Wi-Fi and SoftAP events are also controlled by ``AT+CWEVT``. Socket events are also controlled by ``AT+CIPEVT``.
    - IPv6 prompts require ``CONFIG_IPV6`` at build time and ``AT+CIPV6=1``. LL prompts also require ``LWIP_NETIF_EXT_STATUS_CALLBACK=1``, enabled by default in the UART, USB and SPI examples. A GL address also requires an IPv6 prefix from the AP.
    - An LL prompt is emitted when a link-local address becomes valid. GL prompts continue to use Wi-Fi manager events. Transitions between valid states of the same address do not produce duplicate LL prompts.
    - The current SDK does not provide DHCP lease assignment events, and does not forward CCCD writes to the AT write callback. Therefore, ``+DIST_STA_IP:`` and the ``+WRITE:`` prompt on notify/indicate subscription are not emitted.
    - BLE SPP passthrough and Ethernet AT events are not implemented, so ``+BLE_TT_MODE`` and ``+ETH_*`` are not emitted.
    - Bit1 only changes the format of the socket connection established prompt. It does not change the disconnection prompt format.
    - When parameter storage is enabled and ``AT+SYSSTORE=1``, the setting is saved to flash and loaded after restart. Otherwise, only the current runtime value is changed.
    - System logs are controlled separately by ``AT+SYSLOG`` and are not included in the three bits of ``<state>``.

**Example**

::

    // Do not print +QUITT when quitting passthrough mode
    // Use detailed prompts when a socket connection is established
    // Suppress the above status prompts in passthrough mode; allow them in command mode
    AT+SYSMSG=2
    OK

    AT+SYSMSG?
    +SYSMSG:2
    OK

AT+SYSLOG?
----------
Function: Enable or disable the AT error code prompt.

Query command
^^^^^^^^^^^^^

**Function**

Query whether the AT error code prompt is enabled or not.

**Command**

::

    AT+SYSLOG?

**Response**

.. container:: screenoutput

 .. code::

    +SYSLOG:<status>

    OK

Set command
^^^^^^^^^^^

**Function**

Enable or disable the AT error code prompt.

**Command**

::

    AT+SYSLOG=<status>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<status>**: enable or disable

   -  0: disable
   -  1: enable

**Example**

::

   // enable AT error code prompt
   AT+SYSLOG=1

   OK
   AT+FAKE
   ERR CODE:0x01090000

   ERROR


::

   // disable AT error code prompt
   AT+SYSLOG=0

   OK
   AT+FAKE
   // No `ERR CODE:0x01090000`

   ERROR

- **Error Code Format**: A 32-bit hexadecimal value structured as:

  - **Category**: bits 32–24 (stationary value `0x01`)
  - **Subcategory**: bits 23–16 (error type)
  - **Extension**: bits 15–0

- **Error types**:

  - ``AT_SUB_OK``: ``0x00`` — OK
  - ``AT_SUB_COMMON_ERROR``: ``0x01`` — Reserved
  - ``AT_SUB_NO_TERMINATOR``: ``0x02`` — Terminator character not found (`\r\n` expected)
  - ``AT_SUB_NO_AT``: ``0x03`` — Starting `AT` not found (or entered as `at`, `At`, or `aT`)
  - ``AT_SUB_PARA_LENGTH_MISMATCH``: ``0x04`` — Parameter length mismatch
  - ``AT_SUB_PARA_TYPE_MISMATCH``: ``0x05`` — Parameter type mismatch
  - ``AT_SUB_PARA_NUM_MISMATCH``: ``0x06`` — Parameter number mismatch
  - ``AT_SUB_PARA_VALUE_INVALID``: ``0x07`` — Parameter value is out of range
  - ``AT_SUB_PARA_PARSE_FAIL``: ``0x08`` — Failed to parse parameter
  - ``AT_SUB_UNSUPPORT_CMD``: ``0x09`` — Command not supported
  - ``AT_SUB_CMD_EXEC_FAIL``: ``0x0A`` — Command execution failed
  - ``AT_SUB_CMD_PROCESSING``: ``0x0B`` — Previous command is still processing
  - ``AT_SUB_CMD_OP_ERROR``: ``0x0C`` — Command operation type error
  - ``AT_SUB_NO_MEMORY``: ``0x0D`` — Memory allocation error
  - ``AT_SUB_NO_RESOURCE``: ``0x0E`` — Resource allocation error
  - ``AT_SUB_TIMEOUT``: ``0x0F`` — Operation timed out
  - ``AT_SUB_NOT_ALLOWED``: ``0x10`` — Operation not allowed
  - ``AT_SUB_NOT_INIT``: ``0x11`` — Operation not initialized
  - ``AT_SUB_IO_ERROR``: ``0x12`` — Device I/O error
  - ``AT_SUB_OP_ADDR_ERROR``: ``0x13`` — Operation address error
  - ``AT_SUB_HANDLE_INVALID``: ``0x14`` — Invalid handle for operation


AT+SYSSTORE?
------------
Function: Query/set parameter storage mode.

Query command
^^^^^^^^^^^^^

**Function**

Query the AT parameter storage mode.

**Command**

::

    AT+SYSSTORE?

**Response**

.. container:: screenoutput

 .. code::

    +SYSSTORE:<store_mode>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSSTORE=<store_mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<store_mode>**:

   -  0: command configuration isn't stored into flash.
   -  1: command configuration is stored into flash. (Default)

.. note::

    - This command affects Set commands only. Query commands are always fetched from RAM.
    - UART_DEF is always saved separately to flash, regardless of the current SYSSTORE value.
    - UART_CUR only changes runtime parameters and is not saved to flash.

**Example**

::

   AT+SYSSTORE=0
   AT+CWMODE=1  // Not stored into flash
   AT+CWJAP="test","1234567890" // Not stored into flash

   AT+SYSSTORE=1
   AT+CWMODE=3  // Stored into flash
   AT+CWJAP="test","1234567890" // Stored into flash


AT+SYSMSGFILTER?
----------------
Function: Query/set system message filtering.

Query command
^^^^^^^^^^^^^

**Function**

Query whether system message filtering is enabled.

**Command**

::

    AT+SYSMSGFILTER?

**Response**

.. container:: screenoutput

 .. code::

    +SYSMSGFILTER:<enable>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSMSGFILTER=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**:

   -  0: Disable filtering.
   -  1: Enable filtering.

.. note::

    - Filter rules are stored only in runtime memory and are cleared after restart.


AT+SYSMSGFILTERCFG?
-------------------
Function: Query, add or delete system message filter rules.

Query command
^^^^^^^^^^^^^

**Function**

Query the currently configured filter rules.

**Command**

::

    AT+SYSMSGFILTERCFG?

**Response**

.. container:: screenoutput

 .. code::

    +SYSMSGFILTERCFG:<index>,"<head>","<tail>"

    OK

Set command
^^^^^^^^^^^

**Function**

Add, delete or clear filter rules.

**Command**

::

    AT+SYSMSGFILTERCFG=0
    AT+SYSMSGFILTERCFG=1,<head_length>,<tail_length>[,<cflags>]
    AT+SYSMSGFILTERCFG=2,<head_length>,<tail_length>[,<cflags>]

After a command to add or delete a rule, AT returns ``>``, then receives the raw bytes of ``head`` followed by ``tail``.

**Parameters**

-  **<operation>**:

   -  0: Clear all rules.
   -  1: Add a rule.
   -  2: Delete a rule.

-  **<head_length>**: Length of the head regular expression. Range: 0 to 64.
-  **<tail_length>**: Length of the tail regular expression. Range: 0 to 64.
-  **<cflags>**: Regular expression flags. Range: 0 to 7.

   -  Bit0: Enable extended regular expressions.
   -  Bit1: Ignore case.
   -  Bit2: Enable newline handling.

.. note::

    - ``<head_length>`` and ``<tail_length>`` cannot both be 0.
    - Adding an identical rule does not insert a duplicate.
    - Deleting a rule that does not exist returns an error.
    - Rules are stored only in runtime memory and are cleared after restart.
    - After configuring rules, execute ``AT+SYSMSGFILTER=1`` to enable filtering.


AT+SYSREG
----------
Function: Read or write a specified 32-bit system register.

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSREG=<direct>,<address>[,<write_value>]

**Response**

When reading a register, the system returns:

.. container:: screenoutput

 .. code::

    +SYSREG:0x<value>

    OK

When writing a register, the system returns:

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<direct>**:

   -  0: Read a register.
   -  1: Write a register.

-  **<address>**: 32-bit register address prefixed with ``0x``.
-  **<write_value>**: Value to write. Used only when ``<direct>=1``.

.. note::

    - The address must be aligned to 4 bytes.
    - Write operations directly modify hardware registers. Use only addresses that have been confirmed safe.
    - This command has no query form ``AT+SYSREG?``.


AT+SYSROLLBACK
--------------
Function: Roll back to the backup firmware image and restart the device.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SYSROLLBACK?

**Response**

.. container:: screenoutput

 .. code::

    +SYSROLLBACK:<table_id>,<active_index>,0x<active_addr>,<active_size>,0x<backup_addr>,<backup_size>

    OK

**Parameters**

-  **<table_id>**: ID of the partition table currently in use, 0 or 1.
-  **<active_index>**: Slot containing the currently running firmware, 0 or 1.
-  **<active_addr>**: Start address of the slot containing the currently running firmware.
-  **<active_size>**: Maximum capacity of the slot containing the currently running firmware. Unit: byte.
-  **<backup_addr>**: Start address of the backup firmware slot.
-  **<backup_size>**: Maximum capacity of the backup firmware slot. Unit: byte.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+SYSROLLBACK

**Response**

.. container:: screenoutput

 .. code::

    OK

.. note::

    - This command is available only when FOTA is enabled and a bootable backup image exists.
    - The device restarts after execution. Use ``AT+GMR`` to verify the currently running firmware version.
    - The query result comes from the current partition table and only describes the layout of the two firmware slots. It does not verify whether the firmware in the backup slot is complete or bootable.


AT+SYSTIMESTAMP?
----------------
Function: Query/set the system timestamp in seconds.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SYSTIMESTAMP?

**Response**

.. container:: screenoutput

 .. code::

    +SYSTIMESTAMP:<timestamp>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSTIMESTAMP=<timestamp>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<timestamp>**: Unix timestamp in seconds. Range: 0 to 2147483647.

.. note::

    - This value is stored only in runtime memory and is not persisted through ``AT+SYSSTORE``.


AT+TRANSINTVL?
---------------
Function: Query/set the data aggregation wait time in passthrough mode.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+TRANSINTVL?

**Response**

.. container:: screenoutput

 .. code::

    +TRANSINTVL:<interval>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+TRANSINTVL=<interval>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<interval>**: Wait time in milliseconds. Range: 0 to 1000. Default: 20.

.. note::

    - This setting applies to UART passthrough data. Data is sent when the buffer is full or the interval expires.
    - 0 means no waiting for subsequent data.
    - The aggregation interval does not affect ``+++`` escape detection. Buffered data is sent before exiting passthrough mode.
    - The setting is saved to flash when ``AT+SYSSTORE=1``.


AT+UART_CUR?
------------
Function: Query/set the current runtime UART parameters.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+UART_CUR?

**Response**

.. container:: screenoutput

 .. code::

    +UART_CUR:<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+UART_CUR=<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<baudrate>**: Baud rate. Range: 80 to 5000000.
-  **<databits>**: Number of data bits. Range: 5 to 8.
-  **<stopbits>**: Stop bits. 1, 2 and 3 indicate 1, 1.5 and 2 stop bits, respectively.
-  **<parity>**: Parity mode. 0: None; 1: Odd; 2: Even.
-  **<flow_control>**: Hardware flow control. Currently, only 0 is supported, which disables hardware flow control.

.. note::

    - ``UART_CUR`` only changes the current runtime parameters. It does not change ``UART_DEF`` or write to flash.
    - The device sends ``OK`` using the old UART parameters before switching to the new parameters.
    - After receiving ``OK``, the host must close the serial port and reopen it using the new parameters.


AT+UART_DEF?
------------
Function: Query/set the default UART parameters.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+UART_DEF?

**Response**

.. container:: screenoutput

 .. code::

    +UART_DEF:<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+UART_DEF=<baudrate>,<databits>,<stopbits>,<parity>,<flow_control>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<baudrate>**: Baud rate. Range: 80 to 5000000.
-  **<databits>**: Number of data bits. Range: 5 to 8.
-  **<stopbits>**: Stop bits. 1, 2 and 3 indicate 1, 1.5 and 2 stop bits, respectively.
-  **<parity>**: Parity mode. 0: None; 1: Odd; 2: Even.
-  **<flow_control>**: Hardware flow control. Currently, only 0 is supported, which disables hardware flow control.

.. note::

    - ``UART_DEF`` is saved to flash and loaded when the device starts.
    - Saving ``UART_DEF`` is not affected by the current ``AT+SYSSTORE`` value.
    - After a successful Set command, the device also uses the new UART parameters. After receiving ``OK``, the host must reopen the serial port using the new parameters.


AT+SYSFLASH
-----------
Function: Query, read, write or erase the user partition.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SYSFLASH?

**Response**

.. container:: screenoutput

 .. code::

    +SYSFLASH:"<partition>",<type>,<subtype>,<address>,<size>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSFLASH=<operation>,"<partition>"[,<offset>,<length>]

**Response**

Successful erase:

.. container:: screenoutput

 .. code::

    OK

Erase the target region before writing. Send exactly the specified number of bytes after ``>`` without an additional line ending. A successful write returns ``OK``.

Successful read:

.. container:: screenoutput

 .. code::

    +SYSFLASH:<length>,<data>

    OK

**Parameters**

- **<operation>**: Operation type. 0: erase; 1: write; 2: read. Omit the offset and length to erase the entire partition.
- **<partition>**: Partition name. Use ``user_kv``. This partition stores factory parameters. After erasing the entire partition, flash a valid ``user_kv.bin`` image.
- **<offset>**: Offset from the partition start in bytes. Must be 0 or greater. Erase offsets must be multiples of 4096 bytes.
- **<length>**: Data length in bytes. Must be greater than 0, and the operation must stay within the partition. Reads and writes require both offset and length. Erase lengths must be multiples of 4096 bytes.
- **<type>**: Partition type. Fixed at 1.
- **<subtype>**: Partition subtype. Fixed at 255.
- **<address>**: Partition start address in hexadecimal.
- **<size>**: Partition capacity in bytes, returned in hexadecimal.
- **<data>**: Raw bytes read from the partition.

Restart the module after writing or erasing before using ``AT+SYSMFG``.

**Example**

::

    AT+SYSFLASH?
    +SYSFLASH:"user_kv",1,255,0x3d9000,0x10000

    OK

    AT+SYSFLASH=2,"user_kv",0,16

AT+SYSMFG
---------
Function: Query, read, write or delete key-value pairs in ``user_kv``. Data is stored independently of ``AT+SYSSTORE``. Custom key-value pairs are not applied as system settings.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+SYSMFG?

**Response**

.. container:: screenoutput

 .. code::

    +SYSMFG:"<namespace>"

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+SYSMFG=1
    AT+SYSMFG=1,"<namespace>"
    AT+SYSMFG=1,"<namespace>","<key>"[,<offset>,<length>]
    AT+SYSMFG=2,"<namespace>","<key>",<type>,<value>
    AT+SYSMFG=0,"<namespace>"[,"<key>"]

Operation 0 deletes the specified key. Omit the key to clear the namespace while retaining its entry. Operation 1 lists all namespaces when no namespace is specified, with the same response as the Query command. Specify a namespace to list its keys, or a namespace and key to read a value. Operation 2 writes a value, creating a missing namespace and overwriting an existing key.

**Response**

Key list for a namespace:

.. container:: screenoutput

 .. code::

    +SYSMFG:"<namespace>","<key>",<type>

    OK

Read a value:

.. container:: screenoutput

 .. code::

    +SYSMFG:"<namespace>","<key>",<type>,<length>,<data>

    OK

Successful write or delete:

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<namespace>**: Namespace name, up to 15 bytes.
- **<key>**: Key name, up to 15 bytes.
- **<offset>**: Read offset in bytes. Must be 0 or greater. Default: 0.
- **<length>**: Read length in bytes. Must be 0 or greater. Specify both offset and length, or omit both to read the complete value. The range must stay within the value.
- **<type>**: Data type, as listed below.

.. list-table::
   :header-rows: 1

   * - type
     - Data type
     - Value range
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
     - String
   * - 8
     - binary
     - Binary data

- **<value>**: Integer value for types 1-6, or the number of data bytes to write for types 7-8, which may be 0. For types 7-8, send the data after ``OK`` and ``>``. A successful write returns another ``OK``.
- **<data>**: Value data. Integers are returned as decimal text; read offsets and lengths apply to that text.

**Factory parameters**

Factory parameters are stored in the ``factory_param`` namespace. BL616DK preset values are listed below.

.. list-table::
   :header-rows: 1

   * - Key
     - Type
     - Preset
     - Description
   * - module_name
     - string
     - bl616dk
     - Module name reported by AT+GMR.
   * - max_tx_power
     - i8
     - -1
     - Maximum Wi-Fi TX power. This version stores the parameter without applying it to the radio.
   * - country_code
     - string
     - CN
     - Country code: CN, JP, US, EU or WW.
   * - start_channel
     - u8
     - 1
     - First 2.4 GHz channel, from 1 to 14.
   * - channel_num
     - u8
     - 13
     - Number of 2.4 GHz channels, from 1 to (15 - start_channel).
   * - uart_port
     - i8
     - 1
     - AT UART port: 0 or 1.
   * - uart_baudrate
     - i32
     - 2000000
     - AT UART baud rate.
   * - uart_tx_pin
     - i32
     - 14
     - UART TX pin; -1 leaves the pin unconfigured.
   * - uart_rx_pin
     - i32
     - 15
     - UART RX pin; -1 leaves the pin unconfigured.
   * - uart_cts_pin
     - i32
     - -1
     - UART CTS pin. This version stores the parameter without configuring the pin.
   * - uart_rts_pin
     - i32
     - -1
     - UART RTS pin. This version stores the parameter without configuring the pin.
   * - sys_store
     - u8
     - 1
     - Parameter storage mode: 0 disables storage; 1 enables storage.

Factory parameters take effect as follows:

- ``module_name`` is read when ``AT+GMR`` is executed. Changes take effect on the next query. If the read fails or the type does not match, the board name specified at build time is used.
- UART parameters are loaded at startup. Saved ``UART_DEF`` parameters take precedence. When no parameters are saved, the factory baud rate is used; a failed factory read uses 2000000. The configured baud rate must be greater than 0. A failed read of the port, TX pin or RX pin uses -1 for that parameter. Port -1 causes initialization to fail; TX/RX -1 leaves the corresponding pin unconfigured.
- The country code and channel range are loaded at startup with a fixed policy (``country_policy=1``). Missing or invalid settings use WW with automatic policy (``country_policy=0``). ``AT+CWCOUNTRY`` changes the current configuration without saving it to flash; a restart reloads the factory configuration.
- On Wi-Fi 6 devices using FHOST, a recognized factory country code is sufficient. The SDK supplies its 2.4 GHz range and its 5 GHz channel list on dual-band devices. A new code requires valid factory channel parameters to register a 2.4 GHz profile.
- ``sys_store`` is loaded at startup. A failed read uses 1. ``AT+SYSSTORE`` changes the current storage mode; a restart reloads the factory value.

``AT+RESTORE`` clears saved runtime settings and preserves data in the ``user_kv`` partition. Flashing ``user_kv.bin`` again overwrites the partition data.

**Certificate and BLE data storage**

Certificates, private keys and BLE GATT attribute definitions can be stored in the ``user_kv`` partition using ``AT+SYSMFG``. Example namespace and key names are listed below.

.. list-table::
   :header-rows: 1

   * - Data category
     - Namespaces
     - Keys
   * - SSL client
     - ``client_cert``, ``client_key``, ``client_ca``
     - ``<namespace>.<index>``, such as ``client_ca.0``
   * - SSL server
     - ``server_cert``, ``server_key``, ``server_ca``
     - Same as the namespace name
   * - MQTT
     - ``mqtt_cert``, ``mqtt_key``, ``mqtt_ca``
     - Same as the namespace name
   * - HTTPS
     - ``https_cert``, ``https_key``, ``https_ca``
     - ``<namespace>.<index>``, such as ``https_ca.0``
   * - WSS
     - ``wss_cert``, ``wss_key``, ``wss_ca``
     - ``<namespace>.<index>``, such as ``wss_ca.0``
   * - OTA
     - ``ota_ca``
     - ``ota_ca.<index>``
   * - Wi-Fi Enterprise
     - ``wpa_ent_cert``, ``wpa_ent_key``, ``wpa_ent_ca``
     - Same as the namespace name
   * - BLE GATTS
     - ``ble_data``
     - ``cfg0``, ``cfg1``, ``cfg2``, etc.

Certificates and private keys use binary type (8). Use ``AT+CIPSSLCCONF``, ``AT+HTTPCFG``, ``AT+MQTTUSERCFG``, and ``AT+WSCFG`` to select certificate indices for SSL clients, HTTPS, MQTT, and WSS, respectively. BLE GATT attribute definitions use string type (7), with one definition per ``cfgN``.

**Preset data**

Preset data is configured in ``config/<chip>/factory_param.csv``. Supported entries are integers, ``data,string``, ``data,hex2bin``, ``data,base64`` and ``file,binary``. Place referenced files within the chip configuration directory; paths are relative to the CSV directory.

Append the following entries to the CSV to include a certificate file and GATT attribute definitions in ``user_kv.bin`` at build time:

.. code-block:: text

    client_ca,namespace,,
    client_ca.0,file,binary,certs/client_ca.pem
    ble_data,namespace,,
    cfg0,data,string,"0,16,0x2800,0x01,2,2,A002"
    cfg1,data,string,"1,16,0x2803,0x01,1,1,02"
    cfg2,data,string,"2,16,0xC300,0x01,1,1,30"

**Certificate read and write**

Write a certificate:

::

    AT+SYSMFG=2,"client_ca","client_ca.0",8,<length>

``<length>`` is the certificate file size in bytes. After receiving ``OK`` and ``>``, send exactly that number of file bytes without appending CR-LF. A successful write returns ``OK``.

Read a certificate:

::

    AT+SYSMFG=1,"client_ca","client_ca.0"

**Example**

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
----------
Function: Query the temperature of the chip.

Query command
^^^^^^^^^^^^^

**Function**

Query the AT parameter storage mode.

**Command**

::

    AT+TEMP?

**Response**

.. container:: screenoutput

 .. code::

    +TEMP:<temperature>

    OK

**Parameters**

-  **<temperature>**: The temperature of the chip (Unit:°C).


AT+EFUSE-W
----------
Function: eFuse write operation. The data will be written into the eFuse after the write confirmation operation is performed.

Set command
^^^^^^^^^^^

**Command**

::

    AT+EFUSE-W=<nbytes>,<addr>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving serial data. You should enter the data and when the data length reaches the ``<nbytes>`` value, the transmission of data starts.

If the connection can't be established or is disrupted during data transmission, the system returns:

.. container:: screenoutput

 .. code::

    ERROR

If the data has been successfully sent to the protocol stack (It doesn't mean that the data has been sent to the opposite end), the system returns:

.. container:: screenoutput

 .. code::

    SEND OK

**Parameters**

-  **<nbytes>**: The number of bytes to be written needs to be aligned to 4 bytes. Maximum: 8192 bytes.

-  **<addr>**: The eFuse address, specified as a string.


AT+EFUSE-R
----------
Function: eFuse read operation.

Set command
^^^^^^^^^^^

**Function**

Read the content of the eFuse at the specified address.

**Command**

::

    AT+EFUSE-R=<nbytes>,<addr>,<reload>

**Response**

.. container:: screenoutput

 .. code::

    +EFUSE-R:<nbytes>,[data]

    OK

.. note::

    -  Among these parameters, 'nbytes' and 'addr' are mandatory inputs, while others are optional.
    -  The number of bytes read needs to be aligned to 4 bytes, up to a maximum length of 8192 bytes.

**Example**

::

    AT+EFUSE-R=4,"0x1c"

**Response**

.. container:: screenoutput

 .. code::

    +EFUSE-R:<nbytes>,[data]

    OK

**Parameters**

-  **<nbytes>**: The number of bytes to be read.
-  **<addr>**: This is the address of eFuse, it needs to be filled in as a string.
-  **<reload>**: The read operation reload from the eFuse address.

   -  0: Indicates no reloading, the read data may be from the eFuse backup area.
   -  1: Indicates reloading.

**Example**

::

    // read eFuse cmd
    AT+EFUSE-R=4,"0x1c"

    // Response
    +EFUSE-R:1234
    OK


    // write eFuse cmd
    AT+EFUSE-W=4,"0x1c"

    // Response
    OK

    // write data
    aaaa

    // Response
    SEND OK

    // read eFuse cmd
    AT+EFUSE-R=4,"0x1c"

    // Response
    +EFUSE-R:4,aaaa
    OK

    // read eFuse cmd
    AT+EFUSE-R=4,"0x1c",1

    // Response
    +EFUSE-R:0000
    OK

AT+EFUSE-CFM
------------
Function: eFuse write confirmation operation.

Set command
^^^^^^^^^^^

**Function**

eFuse write confirmation will write directly to eFuse.

**Command**

::

    AT+EFUSE-CFM

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    // write eFuse cmd
    AT+EFUSE-W=4,"0x1c"

    // Response
    OK

    // write data
    aaaa

    // Response
    SEND OK

    // write eFuse confirmation cmd
    AT+EFUSE-CFM

    // Response
    OK

    // read eFuse cmd
    AT+EFUSE-R=4,"0x1c"

    // Response
    +EFUSE-R:aaaa
    OK


AT+FLASH-W
----------
Function: Flash write operation.

Set command
^^^^^^^^^^^

**Command**

::

    AT+FLASH-W=<nbytes>,<addr>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving serial data. You should enter the data, and when the data length reaches the ``<nbytes>`` value, the transmission of data starts.

If the connection can't be established or is disrupted during data transmission, the system returns:

.. container:: screenoutput

 .. code::

    ERROR

If the data has been successfully sent to the protocol stack (It doesn't mean that the data has been sent to the opposite end), the system returns:

.. container:: screenoutput

 .. code::

    SEND OK

**Parameters**

-  **<nbytes>**: The number of bytes to be written. Maximum: 8192 bytes.

-  **<addr>**: This is the address of Flash, it needs to be filled in as a string.


AT+FLASH-R
----------
Function: Flash read operation.

Set command
^^^^^^^^^^^

**Function**

Read the content of the Flash at the specified address.

**Command**

::

    AT+FLASH-R=<nbytes>,<addr>

**Response**

.. container:: screenoutput

 .. code::

    +FLASH-R:[data]
    OK

**Example**

::

    // flash read cmd
    AT+FLASH-R=4,"0x210000"

    // Response
    +FLASH-R:ffff
    OK

**Parameters**

-  **<nbytes>**: The number of bytes to be read.
-  **<addr>**: This is the address of Flash, it needs to be filled in as a string.

AT+FLASH-E
----------
Function: Flash erase operation.

Set command
^^^^^^^^^^^

**Function**

Erase the content of the Flash at the specified address.

**Command**

::

    AT+FLASH-E=<nbytes>,<addr>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    // flash erase cmd
    AT+FLASH-E=4096,"0x210000"

    // Response
    OK

**Parameters**

-  **<nbytes>**: The number of bytes to be erased.
-  **<addr>**: This is the address of Flash, it needs to be filled in as a string.


AT+IOPUPD
----------
Function: Initialize GPIO pins as pull-up/pull-down mode.

Set command
^^^^^^^^^^^

**Command**

::

    AT+IOPUPD=<pin>,<state>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    // Initialize GPIO cmd
    AT+IOPUPD=15,1

    //Response
    OK

**Parameters**

-  **<pin>**: The GPIO pin number.
-  **<state>**: Requires initialization as pull-up, pull-down or float.

   -  0: float.
   -  1: Pull-up.
   -  2: Pull-down.

AT+IOOUT
----------
Function: Set the GPIO output to high/low level.

Set command
^^^^^^^^^^^

**Command**

::

    AT+IOOUT=<pin>,<state>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    // Set GPIO cmd
    AT+IOOUT=15,1

    //Response
    OK

**Parameters**

-  **<pin>**: The GPIO pin number.
-  **<state>**: The GPIO output to high/low level.

   -  0: low level.
   -  1: high level.

AT+IOIN
----------
Function: Query/set the GPIO input mode.

Set command
^^^^^^^^^^^

**Command**

::

    AT+IOIN=<pin>,<pull_state>

**Response**

.. container:: screenoutput

 .. code::

    OK

Query command
^^^^^^^^^^^^^^

**Command**

::

    AT+IOIN=<pin>?

**Response**

.. container:: screenoutput

 .. code::

    +IOIN=<pin>:<state>
    OK

**Example**

::

    // Set GPIO input cmd
    AT+IOIN=15

    //Response
    OK

    // Query GPIO input state
    AT+IOIN=15?

    //Response
    +IOIN=15:1
    OK

**Parameters**

-  **<pin>**: The GPIO pin number.

-  **<state>**: Requires initialization as pull-up, pull-down or float.

   -  0: float.
   -  1: Pull-up.
   -  2: Pull-down.

AT+IORST
----------
Function: Restore GPIO to floating input state.

Set command
^^^^^^^^^^^

**Command**

::

    AT+IORST=<pin>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    // Reset GPIO cmd
    AT+IORST=15

    //Response
    OK

**Parameters**

-  **<pin>**: The GPIO pin number.


AT+PART
----------
Function: Get information about the partitions.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+PART?

**Response**

.. container:: screenoutput

 .. code::

    +PART:<active_idx>,<age>,<"name">,<addr0>,<addr1>,<len0>,<len1>

    +PART:<active_idx>,<age>,<"name">,<addr0>,<addr1>,<len0>,<len1>

    ...

    OK

**Example**

::

    // Reset GPIO cmd
    AT+PART?

    //Response

    +PART=0,0,"   Boot2",0x00000000,0x00000000,57344,0

    +PART=0,0,"      FW",0x00010000,0x00210000,2097152,1474560

    +PART=0,0,"     mfg",0x00210000,0x00000000,1474560,0

    +PART=0,0,"   media",0x00378000,0x00000000,462848,0

    +PART=0,0,"     PSM",0x003e9000,0x00000000,32768,0

    OK

**Parameters**

-  **<active_idx>**:

    - 0: The current active partition index is 0.
    - 1: The current active partition index is 1.

-  **<age>**: The number of updates for this partition. For example, when the "FW" partition is updated through OTA, the age will increase with each OTA update.
-  **<name>**: The partition name.
-  **<addr0>**: The address of partition index 0.
-  **<addr1>**: The address of partition index 1.
-  **<len0>**: The length of partition index 0.
-  **<len1>**: The length of partition index 1.


AT+OTASTART
-----------
Function: Start OTA transmission.

Set command
^^^^^^^^^^^

**Command**

::

    AT+OTASTART=<enable>

**Parameters**

-  **<enable>**:

    - 0: Terminate OTA transmission.
    - 1: Start OTA transmission.

**Response**

.. container:: screenoutput

 .. code::

    ERROR

or

.. container:: screenoutput

 .. code::

    OK


AT+OTASEND
----------
Function: Send OTA data. This command will write the data to the OTA partition in real time and perform validation.


Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+OTASEND=<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter the data now. When the requirement of message length determined by the parameter <length> is met, the transmission starts.

If the transmission is successful, AT returns:


.. container:: screenoutput

 .. code::

    SEND OK

Otherwise, it returns:

.. container:: screenoutput

 .. code::

    SEND FAIL


**Parameters**

- **<length>**: OTA data length. The length limit range is 0~4096, and the first packet of data for OTA should be greater than 512 bytes.


AT+OTAFIN
----------
Function: Verify and reboot from another partition.

Set command
^^^^^^^^^^^

**Command**

::

    AT+OTAFIN

**Response**

If the OTA has already written to the corresponding partition and verified the integrity successfully, and is about to reboot, return:

.. container:: screenoutput

 .. code::

    OK

If the reboot fails, return:

.. container:: screenoutput

 .. code::

    ERROR


AT+FS
----------
Function: Filesystem operations.

Set command
^^^^^^^^^^^

**Command**

::

    AT+FS=<type>,<operation>[,<filename>][,<offset>,<length>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<type>** must match the filesystem selected at build time in Kconfig.
  The default selection is LittleFS. If the filesystem is unmounted, run
  ``AT+FSMOUNT=1`` before issuing file commands.

    - 0: FatFs, which requires a partition named ``fatfs``.
    - 1: LittleFS.

- **<operation>**:

    - 0: delete file.
    - 1: write file.
    - 2: read file.
    - 3: query the size of the file.
    - 4: list files in the root directory.
    - 5: calculate the file's MD5 hash.
    - 6: query free and total space.

- **<filename>**: file or directory name required by operations 0 through 5.

- **<offset>**: apply to writing and reading operations only.

- **<length>**: data length, applying to writing and reading operations only.

**Example**

::

    // Query the list of files in the current directory '.'
    AT+FS=1,4,"."

    // Response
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
----------
Use ``AT+FSMOUNT=<mount>`` to mount (``1``) or unmount (``0``) the
filesystem selected at build time in Kconfig.


AT+GMAC
----------
Function: Query the MAC addresses of 3 slots in eFuse.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+GMAC?

**Response**

.. container:: screenoutput

 .. code::

    +GMACSLOT0:<mac_addr>

    +GMACSLOT1:<mac_addr>

    +GMACSLOT2:<mac_addr>

    OK

**Parameters**

- **<mac_addr>**: MAC address in eFuse.

**Example**

::

    // Query the MAC addresses of 3 slots in eFuse.
    AT+GMAC?

    // Response
    +GMACSLOT0:9c:b7:93:0c:c1:26
    +GMACSLOT1:00:00:00:00:00:00
    +GMACSLOT2:00:b7:00:00:00:00

    OK


AT+PN
----------
Function: Query the part number.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+PN?

**Response**

.. container:: screenoutput

 .. code::

    +PN:<pn_num>

    OK

**Parameters**

- **<pn_num>**: The part number in eFuse.

**Example**

::

    AT+PN?

    // Response
    +PN:CP90-79196-2

    OK



AT+VBAT
----------
Function: Query the voltage value at the supply pin.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+VBAT?

**Response**

.. container:: screenoutput

 .. code::

    +VBAT:<vbat_val>

    OK

**Parameters**

- **<vbat_val>**: The voltage value at the supply pin (unit: mV).

**Example**

::

    AT+VBAT?

    // Response
    +VBAT:3326

    OK


AT+MINIDUMP
-----------
Function: Dump minidump partition by hex, run ``xxd -r -p hex.output crash.bin``, refer ``examples/crash/README_v1.md`` to use ``crash.bin``

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+MINIDUMP

**Response**

.. container:: screenoutput

 .. code::

    hex dump ......

    OK

**Parameters**

- None

**Example**

::

    AT+MINIDUMP

    // Response
    hex dump ......

    OK


AT+EFUSE-W-HEX
--------------
Function: Write data to eFuse in hexadecimal format. The input data is a hex string, which is converted to binary and written to the specified address. Data is word-aligned (4 bytes), and confirmation (AT+EFUSE-CFM) is required after writing.

Set command
^^^^^^^^^^^^^

**Command**

::

    AT+EFUSE-W-HEX=<nbytes>,"<address>"

    // Followed by sending the hex string data (length = nbytes * 2)

**Response**

.. container:: screenoutput

 .. code::

    OK

    Recv <X> hex chars

    SEND OK

**Parameters**

- **<nbytes>**:  Number of bytes to write (1 to 8192).
- **<address>**: Starting address in hexadecimal format (for example, "0x1c").

**Example**

::

    AT+EFUSE-W-HEX=10,"0x2c"

    // Send hex string: 01020304050607080910

    // Response
    OK

    Recv 20 hex chars

    SEND OK


AT+EFUSE-R-HEX
--------------
Function: Read data from eFuse in hexadecimal format. The output is the hex string representation of the read binary data.

Set command
^^^^^^^^^^^^^

**Command**

::

    AT+EFUSE-R-HEX=<nbytes>,"<address>"

**Response**

.. container:: screenoutput

 .. code::

    +EFUSE-R-HEX:<nbytes>,<hex data>

    OK

**Parameters**

- **<nbytes>**:  Number of bytes to read (1 to 8192).
- **<address>**: Starting address in hexadecimal format (for example, "0x1c").

**Example**

::

    AT+EFUSE-R-HEX=10,"0x2c"

    // Response
    +EFUSE-R-HEX:10,01020304050607080910

    OK


AT+FLASH-W-HEX
--------------
Function: Write data to flash in hexadecimal format. The input data is a hex string, which is converted to binary and written to the specified address.

Set command
^^^^^^^^^^^^^

**Command**

::

    AT+FLASH-W-HEX=<nbytes>,"<address>"

    // Followed by sending the hex string data (length = nbytes * 2)

**Response**

.. container:: screenoutput

 .. code::

    OK

    Recv <X> hex chars

    SEND OK

**Parameters**

- **<nbytes>**:  Number of bytes to write (1 to 8192).
- **<address>**: Starting address in hexadecimal format (for example, "0x210000").

**Example**

::

    AT+FLASH-W-HEX=10,"0x210000"

    // Send hex string: 01020304050607080910

    // Response
    OK

    Recv 20 hex chars

    SEND OK


AT+FLASH-R-HEX
--------------
Function: Read data from flash in hexadecimal format. The output is the hex string representation of the read binary data.

Set command
^^^^^^^^^^^^^

**Command**

::

    AT+FLASH-R-HEX=<nbytes>,"<address>"

**Response**

.. container:: screenoutput

 .. code::

    +FLASH-R-HEX:<nbytes>,<hex data>

    OK

**Parameters**

- **<nbytes>**:  Number of bytes to read (1 to 8192).
- **<address>**: Starting address in hexadecimal format (for example, "0x210000").

**Example**

::

    AT+FLASH-R-HEX=10,"0x210000"

    // Response
    +FLASH-R-HEX:10,01020304050607080910

    OK


==========================
Wi-Fi AT commands
==========================
.. table::
    :widths: 30,70
    :width: 100%
    :align: center

    +----------------------+-------------------------------------------------------------------+
    |  Instruction         | Description                                                       |
    +======================+===================================================================+
    | `AT+WIFISP`_         | Query/set enable/disable WLAN radio                               |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWINIT`_         | Query/set Wi-Fi driver initialization state (unsupported)         |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWMODE`_         | Set Wi-Fi mode                                                    |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWNETMODE`_      | Query device to work in NCP/RCP mode.                             |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWSTATE`_        | Query the Wi-Fi state and Wi-Fi information                       |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWJAP`_          | Connect to AP                                                     |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWRECONNCFG`_    | Query/set the Wi-Fi reconnecting configuration                    |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWLAPOPT`_       | Set AT+CWLAP command scan result attributes                       |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWLAP`_          | Scan nearby AP                                                    |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWQAP`_          | Disconnect AP                                                     |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCREDADD`_      | Add WiFi credentials to secure storage with AES encryption        |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCREDDEL`_      | Delete WiFi credentials from secure storage                       |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCRED`_         | Query stored WiFi credentials                                     |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWJAPS`_         | Connect to AP using securely stored credentials                   |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWSAP`_          | Query/Set the configuration of a SoftAP                           |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWLIF`_          | Obtain IP address of the station that connects to a SoftAP        |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWQIF`_          | Disconnect stations from a SoftAP                                 |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWDHCP`_         | Enable/disable DHCP                                               |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWDHCPS`_        | Query/set the IP addresses allocated by a SoftAP DHCP server      |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWAUTOCONN`_     | Set up automatic reconnection                                     |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CIPSTAMAC`_      | Query/set the MAC address of a station                            |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CIPAPMAC`_       | Query/set the MAC address of a SoftAP                             |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CIPSTA`_         | Query/set the IP address of a station                             |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CIPAP`_          | Query/set the IP address of a SoftAP                              |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWHOSTNAME`_     | Query/set the host name of a station                              |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCOUNTRY`_      | Query/set the Wi-Fi country code                                  |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWMONITOR`_      | Set Wi-Fi to enter monitor mode                                   |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWSTAPROTO`_     | Query/set the 802.11 b/g/n/ax protocol standard of station mode   |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWAPPROTO`_      | Query/set the 802.11 b/g/n/ax protocol standard of SoftAP mode    |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWBANDWIDTH`_    | Query/set the SoftAP bandwidth                                    |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCONFIG`_       | Query/set Wi-Fi inactivity time and listen interval               |
    +----------------------+-------------------------------------------------------------------+
    | `AT+WPS`_            | Enable the WPS function                                           |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWANTENABLE`_    | Enable/disable antenna diversity function                         |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWANTNUM`_       | Get the maximum number of antennas for the current device         |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWANT`_          | Set/query the currently used antenna                              |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCOEXDUTY`_     | Set WiFi/BLE coexistence duty cycle (WiFi active time in ms)      |
    +----------------------+-------------------------------------------------------------------+
    | `AT+CWCOEXEN`_       | Enable/Disable WiFi/BLE coexistence mode                          |
    +----------------------+-------------------------------------------------------------------+

Wi-Fi AT command description
============================

AT+WIFISP
------------
Function: Query/set enable/disable WLAN radio.

Query command
^^^^^^^^^^^^^

**Function**

Query the WLAN radio enablement status.

**Command**

::

    AT+WIFISP?

**Response**

.. container:: screenoutput

 .. code::

    +WIFISP:<enable>

    OK

Set command
^^^^^^^^^^^

**Function**

Enable/disable WLAN radio.

**Command**

::

    AT+WIFISP=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**:

   -  0: Disable WLAN radio.
   -  1: Enable WLAN radio.


AT+CWINIT
---------
The current firmware does not support querying or setting Wi-Fi driver initialization through AT commands.


AT+CWMODE
------------
Function: Query/set Wi-Fi mode.

Query command
^^^^^^^^^^^^^

**Function**

Query the Wi-Fi mode of devices.

**Command**

::

    AT+CWMODE?

**Response**

.. container:: screenoutput

 .. code::

    +CWMODE:<mode>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the Wi-Fi mode of devices.

**Command**

::

    AT+CWMODE=<mode>[,<auto_connect>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**:

   -  0: Null mode. Wi-Fi RF will be disabled.
   -  1: Station mode.
   -  2: SoftAP mode.
   -  3: SoftAP + Station mode.

-  **<auto_connect>**: Enable or disable automatic connection to an AP when you change the mode of the device from the SoftAP mode or null mode to the station mode. Default: 1. If you omit the parameter, the default value will be used, i.e. automatically connecting to an AP.

   -  0: The device won't automatically connect to an AP.
   -  1: The device will automatically connect to an AP if the configuration to connect to the AP has already been saved in flash before.

.. note::

   -  The configuration changes will be saved in the easyflash area if AT+SYSSTORE=1.
   -  SoftAP + Station mode requires AP and STA to be on the same channel

**Example**

::

    AT+CWMODE=1


AT+CWNETMODE
------------
Function: Query device working in NCP/RCP mode.

Query command
^^^^^^^^^^^^^

**Function**

Query whether the device is operating in NCP/RCP mode.

**Command**

::

    AT+CWNETMODE?

**Response**

.. container:: screenoutput

 .. code::

    +CWNETMODE:<netmode>

    OK

**Parameters**

-  **<netmode>**:

   -  0: RCP mode.
   -  1: NCP mode.

.. note::

   -  When the device is in RCP mode, all network, HTTP, and MQTT-related AT commands become invalid.

AT+CWSTATE
----------
Function: Query the Wi-Fi state and Wi-Fi information.

Query command
^^^^^^^^^^^^^

**Function**

Query the Wi-Fi state and Wi-Fi information of devices.

**Command**

::

    AT+CWSTATE?

**Response**

.. container:: screenoutput

 .. code::

    +CWSTATE:<state>,<"ssid">

    OK

**Parameters**

-  **<state>**: current Wi-Fi state.

   -  0: station is idle with no target AP configured.
   -  1: station has connected to an AP, but doesn't get an IPv4 address yet.
   -  2: station has connected to an AP, and got an IPv4 address.
   -  3: station is in Wi-Fi connecting or reconnecting state.
   -  4: station has a target AP configured and is disconnected.

-  **<\"ssid\">**: the configured target AP SSID. It can be returned while disconnected and is empty if no target AP is configured.

.. note::

   - When station isn't connected to an AP, it's recommended to use this command to query Wi-Fi information; after station is connected to an AP, it's recommended to use AT+CWJAP to query Wi-Fi information.

AT+CWJAP
----------------
Function: Connect to an AP.

Query command
^^^^^^^^^^^^^

**Function**

Query the AP to which the station is already connected.

**Command**

::

    AT+CWJAP?

**Response**

.. container:: screenoutput

 .. code::

    +CWJAP:<ssid>,<bssid>,<channel>,<rssi>,<pci_en>,<reconn_interval>,<listen_interval>,<scan_mode>,<pmf>

    OK

Set command
^^^^^^^^^^^

**Function**

Connect a station to a targeted AP.

**Command**

::

    AT+CWJAP=[<"ssid">],[<"pwd">][,<"bssid">][,<authmode>][,<reconn_interval>][,<listen_interval>][,<scan_mode>][,<jap_timeout>][,<pmf>]

.. note::

    -  Omit both SSID and password to reuse the previous credentials, for example ``AT+CWJAP=,``. The command returns ERROR if no previous SSID is available.
    -  A supplied SSID must contain 1 to 32 bytes. To connect to an open network, supply the SSID and omit the password or set it to ``""``.

**Response**

.. container:: screenoutput

 .. code::

    WIFI CONNECTED
    WIFI GOT IP

    OK

or

.. container:: screenoutput

 .. code::

    +CWJAP:<error code>
    ERROR

Execute command
^^^^^^^^^^^^^^^

**Function**

Connect a station to a targeted AP with last Wi-Fi configuration.

**Command**

::

    AT+CWJAP

**Response**

.. container:: screenoutput

 .. code::

    WIFI CONNECTED
    WIFI GOT IP

    OK

or

.. container:: screenoutput

 .. code::

    +CWJAP:<error code>
    ERROR

**Parameters**

-  **<ssid>**: the SSID of the target AP.

   -  Escape character syntax is needed if SSID or password contains special characters, such ``,``, ``"``, or ``\\``.

-  **<pwd>**: password, Maximum: 64-byte ASCII.
-  **<bssid>**: the MAC address of the target AP. It can't be omitted when multiple APs have the same SSID.
-  **<channel>**: channel.
-  **<rssi>**: signal strength.
-  **<pci_en>**: The query reports 1 when the configured minimum security is WPA or higher. Otherwise it reports 0.
-  **<authmode>** sets the minimum authentication mode. The accepted range is 0 to 16. The default is 0 (automatic selection from the credentials).
   WiFi6 FHOST applies 0, 1 or 2 (WPA), 3 (WPA2), and 6 (WPA3). WiFi4 applies 0, 1, and 2. wl80211 applies 0.
   If the device cannot use a value within this range, the command returns ``+CWJAP:4`` followed by ``ERROR``.
-  **<reconn_interval>**: Reconnect interval in seconds, from 0 to 7200. It defaults to 1 when omitted from the setup command. Use 0 to disable retries. The retry count is shared with AT+CWRECONNCFG.
-  **<listen_interval>**: Listen interval in AP beacon periods. AT accepts 1 to 100 and defaults to 3. The WiFi6 FHOST driver supports 1 to 20.
-  **<scan_mode>**: Use 0 for fast scanning (default) or 1 to scan all channels. WiFi4 and standard FHOST connections apply this setting. wl80211 and FHOST connections with static antenna diversity follow their driver scanning policies.
-  **<jap_timeout>** sets the maximum wait for IPv4 from 3 to 600 seconds. The setup command defaults to 15 seconds when this parameter is omitted.
-  **<pmf>**: Use 0 to disable Protected Management Frames, 1 to indicate support (default), or 2 or 3 to require them. The query reports 3 when PMF is required.

-  **<error code>**: (for reference only)

   -  1: connection timeout.
   -  2: wrong password.
   -  3: can't find the target AP.
   -  4: connection failed.
   -  others: unknown error occurred.

.. note::

    -  With AT+SYSSTORE=1, the setup command saves the STA configuration and reconnect interval before connecting. The credential cache is updated after association succeeds.
    -  This command requires Station mode to be enabled.
    -  OK is returned after IPv4 is ready. Use AT+CIPSTA? to query addresses.
    -  The execute command returns OK immediately when IPv4 is ready. Otherwise, it connects using the last configuration and its ``<jap_timeout>``.
    -  A driver failure event can trigger a retry within the remaining command timeout. The driver reason determines the connection error code. A timeout without a specific cause returns 1. Other unclassified failures return 4.
    -  The password is encrypted using AES-128-CBC with eFuse hardware key before storage.
    -  The password is only decrypted in memory when needed for actual connection and immediately cleared after use.

**Example**

::

    // If the target AP's SSID is "abc" and the password is "0123456789", the command should be:
    AT+CWJAP="abc","0123456789"

    // If the target AP's SSID is "ab\,c" and the password is "0123456789"\", the command should be:
    AT+CWJAP="ab\\\,c","0123456789\"\\"

    // If multiple APs all have the SSID of "abc", the target AP can be found by BSSID:
    AT+CWJAP="abc","0123456789","ca:d7:19:d8:a6:44"

    // If it is required that connect to a AP by protected management frame, the command should be:
    AT+CWJAP="abc","0123456789",,,,,,,3

AT+CWRECONNCFG
---------------
Function:  Query/set the Wi-Fi reconnecting configuration.

Query command
^^^^^^^^^^^^^

**Function**

Query the configuration of Wi-Fi reconnect.

**Command**

::

    AT+CWRECONNCFG?

**Response**

.. container:: screenoutput

 .. code::

    +CWRECONNCFG:<interval_second>,<repeat_count>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the configuration of Wi-Fi reconnect.

**Command**

::

    AT+CWRECONNCFG=<interval_second>,<repeat_count>[,<reconnect_now>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<interval_second>**: the interval between Wi-Fi reconnections. Unit: second. Default: 0. Maximum: 7200.

   -  0: The station won't reconnect to the AP when disconnected.
   -  [1,7200]: The station will reconnect to the AP at the specified interval when disconnected.

-  **<repeat_count>**: the number of attempts the device makes to reconnect to the AP. This parameter only works when the parameter ``<interval_second>`` isn't 0. Default: 0. Maximum: 1000.

   -  0: The station will always try to reconnect to AP.
   -  [1,1000]: The station will attempt to reconnect to AP for the specified times.

-  **<reconnect_now>** controls whether applying the settings starts reconnecting. A station already associated with an AP keeps its current connection while waiting for an IPv4 address.

   -  ``0`` applies the settings without starting a reconnect. This is the default.
   -  ``1`` starts reconnecting when the station is disconnected and has an AP configuration. The station makes an initial connection attempt after the configured interval. ``<repeat_count>`` applies to subsequent retries. ``<interval_second>`` must be greater than 0.

**Example**

::

    // The station tries to reconnect to AP at the interval of one second for 100 times.
    AT+CWRECONNCFG=1,100

    // The station won't reconnect to AP when disconnected.
    AT+CWRECONNCFG=0,0

    // Make an initial connection attempt, then retry up to 50 times at 2-second intervals.
    AT+CWRECONNCFG=2,50,1

.. note::

    -  ``AT+SYSSTORE=1`` saves the interval and count. ``<reconnect_now>`` applies only to the current command.
    -  The parameter ``<interval_second>`` of this command is the same as the parameter ``[<reconn_interval>]`` of the command AT+CWJAP.
    -  This command works for passive disconnection from APs, Wi-Fi mode switch, and Wi-Fi auto connect after power on.

AT+CWLAPOPT
-----------
Function:  Set the configuration for the command AT+CWLAP.

Query command
^^^^^^^^^^^^^

::

    AT+CWLAPOPT?

    +CWLAPOPT:<sort_enable>,<print_mask>,<rssi_filter>,<authmode_mask>,<max_count>
    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CWLAPOPT=[<sort_enable>][,<print_mask>][,<rssi_filter>][,<authmode_mask>][,<max_count>]

**Response**

.. container:: screenoutput

 .. code::

    OK

or

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

-  **<sort_enable>** is reserved and accepts ``0`` (default) or ``1``. Scan results are always sorted in descending RSSI order.
-  **<print_mask>** selects the output fields. It accepts values from ``0`` to ``0x7FF`` (default). A mask of ``0`` prints ``+CWLAP:()`` for each matching AP.

   -  bit 0: determine whether <ecn> will be shown.
   -  bit 1: determine whether <ssid> will be shown.
   -  bit 2: determine whether <rssi> will be shown.
   -  bit 3: determine whether <mac> will be shown.
   -  bit 4: determine whether <channel> will be shown.
   -  bit 5: determine whether <freq_offset> will be shown.
   -  bit 6: determine whether <freqcal_val> will be shown.
   -  bit 7: determine whether <pairwise_cipher> will be shown.
   -  bit 8: determine whether <group_cipher> will be shown.
   -  bit 9: determine whether <wifi_protocol> will be shown.
   -  bit 10: determine whether <wps> will be shown.

-  **<rssi_filter>** is the minimum RSSI for a matching AP, in dBm. It accepts values from ``-100`` (default) to ``40``.
-  **<authmode_mask>** filters APs by authentication mode. Bits 0 through 15 correspond to the matching ``<ecn>`` values in the ``AT+CWLAP`` response. The input range is ``0`` through ``0xFFFF``. The power-on default is ``0xFFFF``.

   -  Omitting the fourth field sets the mask to ``0x3FFFF``.
   -  An empty fourth field keeps the current mask when a fifth field is present. An empty final fourth field returns ``ERROR``.

-  **<max_count>** limits the number of results to a value from ``1`` to ``50``. Leaving the field out keeps its current value. The power-on value is ``50``.

Integer parameters accept decimal or ``0x`` hexadecimal. Empty or omitted first, second and third fields use their defaults. ``AT+CWLAPOPT=`` is equivalent to omitting all parameters. Scan options return to their defaults after a restart.

**Example**

::

    // Show the first five fields using the default scan order.
    AT+CWLAPOPT=,0x1F
    AT+CWLAP

    // Just show the AP which authmode is OPEN
    AT+CWLAPOPT=1,31,-100,1
    AT+CWLAP

AT+CWLAP
----------
Function: List available APs.

Set command
^^^^^^^^^^^

**Function**

Query the APs with specified parameters, such as the SSID, MAC address, or channel.

**Command**

::

    AT+CWLAP=[<"ssid">][,<"mac">][,<channel>][,<scan_type>][,<scan_time_min>][,<scan_time_max>][,<2ghz_channel_bitmap>][,<5ghz_channel_bitmap>]

Execute command
^^^^^^^^^^^^^^^

**Function**

List all available APs.

**Command**

::

    AT+CWLAP

**Response**

.. container:: screenoutput

 .. code::

    +CWLAP:(<ecn>,<"ssid">,<rssi>,<"mac">,<channel>,<freq_offset>,<freqcal_val>,<pairwise_cipher>,<group_cipher>,<wifi_protocol>,<wps>)

    OK

**Parameters**

-  **<ecn>**: encryption method.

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

-  **<scan_type>**: Wi-Fi scan type:

   -  0: active scan
   -  1: passive scan

-  **<ssid>**: string parameter showing SSID of the AP.
-  **<rssi>**: signal strength.
-  **<mac>**: string parameter showing MAC address of the AP.
-  **<channel>** selects a single channel. A nonzero value takes precedence over both channel bitmaps.
-  **<scan_time_min>** sets the minimum active scan time per channel, from 0 to 1500 ms. Passive scanning validates the range and ignores the value.
-  **<scan_time_max>** sets the maximum scan time per channel, from 0 to 1500 ms. Omission or ``0`` uses 120 ms for active scanning and 360 ms for passive scanning. An explicit value in active scanning must be at least ``<scan_time_min>``.
-  **<2ghz_channel_bitmap>** selects 2.4 GHz channels. Bits 1 through 14 represent channels 1 through 14.
-  **<5ghz_channel_bitmap>** selects 5 GHz channels. Bits 1 through 28 represent channels 36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165, 169, 173, and 177 in that order.
-  **<freq_offset>** is reserved and returns ``-1``.
-  **<freqcal_val>** is reserved and returns ``-1``.
-  **<pairwise_cipher>**: pairwise cipher type.

   -  0: None
   -  1: WEP40
   -  2: WEP104
   -  3: TKIP
   -  4: CCMP
   -  5: TKIP and CCMP
   -  6: AES-CMAC-128
   -  7: SMS4
   -  8: GCMP
   -  9: GCMP-256
   -  10: AES-GMAC-128
   -  11: AES-GMAC-256
   -  12: Unknown

-  **<group_cipher>** uses the same values as ``<pairwise_cipher>``. It returns ``12`` when the scan cannot identify the group cipher.
-  **<wifi_protocol>** indicates which protocols the scan identifies.

   -  bit 0: bit to identify if 802.11b mode is enabled or not
   -  bit 1: bit to identify if 802.11g mode is enabled or not
   -  bit 2: bit to identify if 802.11n mode is enabled or not
   -  bit 3: 802.11 LR, always ``0``.
   -  bit 4: 802.11ax
   -  bit 5: 802.11a
   -  bit 6: 802.11ac

-  **<wps>**: wps flag.

   - 0: WPS disabled
   - 1: WPS enabled

Integer parameters accept decimal or ``0x`` hexadecimal. Empty fields skip optional parameters. If both bitmaps are omitted or zero, the scan uses all available channels. ``AT+CWLAP=`` uses the default scan parameters.

Scanning is available in Station or Station+SoftAP mode. Available channels depend on the chip and current country code. Active scans use a fixed time per channel. Set ``<scan_time_min>`` to ``0`` or to the effective ``<scan_time_max>``. Requests that violate this requirement or request 5 GHz scanning on a chip without 5 GHz support return ``ERROR``.

**Example**

::

    AT+CWLAP="Wi-Fi","ca:d7:19:d8:a6:44",6,0,0,400

    // Search for APs with a specific SSID:
    AT+CWLAP="Wi-Fi"

    // Scan only 2.4 GHz channels 1 and 6
    AT+CWLAP=,,,,,,0x42

AT+CWQAP
------------
Function: Disconnect from an AP.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+CWQAP

**Response**

.. container:: screenoutput

 .. code::

    OK


Set command
^^^^^^^^^^^

**Command**

::

    AT+CWQAP=<restore>

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

-  **<restore>**: Whether to delete the standard STA connection configuration saved in flash.

   -  0: Disconnect and keep the saved configuration, as with the execute command.
   -  1: Delete the saved configuration and then disconnect.

AT+CWCREDADD
----------------
Function: Add WiFi credentials to secure storage with AES encryption.

Set command
^^^^^^^^^^^

**Function**

Add encrypted WiFi credentials (SSID and password) to secure storage.

**Command**

::

    AT+CWCREDADD=<ssid>,<pwd>

**Response**

.. container:: screenoutput

 .. code:: text

    OK

or

::

    ERROR

Parameters
^^^^^^^^^^

-  **<ssid>**: the SSID of the target AP, MAX: 32-byte ASCII.

   -  Escape character syntax is needed if SSID contains special characters, such ``,``, ``"``, or ``\\``.

-  **<pwd>**: password, range: 8~63 byte ASCII.

   -  The password will be encrypted using AES-128-CBC with hardware key from eFuse before storage.

.. note::

    -  The credentials will be stored in flash if AT+SYSSTORE=1, otherwise only kept in RAM (temporary).
    -  Maximum 5 secure credentials can be stored.
    -  If the SSID already exists, the password will be updated.
    -  Passwords are encrypted using AES-128-CBC mode with a unique hardware key stored in eFuse.

Example
^^^^^^^^

::

    // Add credentials for AP "MyWiFi" with password "12345678"
    AT+CWCREDADD="MyWiFi","12345678"

    // Add credentials with special characters in SSID
    AT+CWCREDADD="My\,WiFi","password123"

AT+CWCREDDEL
----------------
Function: Delete WiFi credentials from secure storage.

Set command
^^^^^^^^^^^

**Function**

Delete specified WiFi credentials from secure storage.

**Command**

::

    AT+CWCREDDEL=<ssid>

**Response**

.. container:: screenoutput

 .. code:: text

    OK

or

::

    ERROR

Parameters
^^^^^^^^^^

-  **<ssid>**: the SSID of the credentials to delete.

.. note::

    -  The credential will be removed from memory cache.
    -  If the credential exists in flash, it will also be removed from flash.
    -  Returns error if the specified SSID is not found.

Example
^^^^^^^^

::

    AT+CWCREDDEL="MyWiFi"

AT+CWCRED
------------
Function: Query stored WiFi credentials.

Query command
^^^^^^^^^^^^^

**Function**

List all WiFi credentials stored in secure storage.

**Command**

::

    AT+CWCRED?

**Response**

.. container:: screenoutput

 .. code:: text

    +CWCRED:"<ssid1>"
    +CWCRED:"<ssid2>"
    ...

    OK

or

::

    OK

Parameters
^^^^^^^^^^

-  **<ssid>**: the SSID of stored credentials.

.. note::

    -  This command lists all credentials currently stored in memory.
    -  Credentials added with AT+SYSSTORE=1 are persistent (saved to flash) and survive reboots.
    -  Credentials added with AT+SYSSTORE=0 are temporary (RAM only) and will be lost after reboot.
    -  The output does not distinguish between persistent and temporary credentials.

Example
^^^^^^^^

::

    AT+CWCRED?
    +CWCRED:"MyHomeWiFi"
    +CWCRED:"OfficeWiFi"
    +CWCRED:"GuestWiFi"

    OK

AT+CWJAPS
------------
Function: Connect to an AP using securely stored credentials.

Set command
^^^^^^^^^^^

**Function**

Connect to a specified AP using encrypted credentials from secure storage.

**Command**

::

    AT+CWJAPS=<ssid>

**Response**

.. container:: screenoutput

 .. code:: text

    +CW:CONNECTED
    +CW:GOTIP

    OK

or

::

    +CW:CONNECTING

    OK

    +CW:ERROR,<reason_code>

or

::

    ERROR

Parameters
^^^^^^^^^^

-  **<ssid>**: the SSID of the target AP. Credentials must be pre-stored using AT+CWCREDADD.

-  **<reason_code>**: Same as AT+CWJAP reason codes.

.. note::

    -  This command requires Station mode to be enabled (AT+CWMODE=1 or 3).
    -  The SSID must exist in secure storage, added via AT+CWCREDADD.
    -  The password is automatically decrypted from secure storage before connection.
    -  The decrypted password is immediately cleared from memory after use.
    -  This command does not affect AT+SYSSTORE - it only uses existing stored credentials.

Example
^^^^^^^^

::

    // First, add credentials to secure storage
    AT+CWCREDADD="MyWiFi","12345678"

    // Then connect using secure credentials
    AT+CWJAPS="MyWiFi"

    // The device will connect to "MyWiFi" using the encrypted stored password

AT+CWSAP
------------
Function: Query/set the configuration of a SoftAP.

Query command
^^^^^^^^^^^^^

**Function**

Query the configuration parameters of a SoftAP.

**Command**

::

    AT+CWSAP?

**Response**

.. container:: screenoutput

 .. code::

    +CWSAP:<"ssid">,<"pwd">,<channel>,<ecn>,<max conn>,<ssid hidden>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the configuration of a SoftAP.

**Command**

::

    AT+CWSAP=<"ssid">,<"pwd">,<chl>,<ecn>[,<max conn>][,<ssid hidden>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<ssid>**: AP SSID, 1 to 32 bytes.
-  **<pwd>**: Password field for a secured AP, 8 to 64 bytes. FHOST supports 8 to 63 byte WPA/WPA2 passphrases. For an open AP, use ``""`` or leave the field empty.
-  **<channel>** specifies the SoftAP channel. Available channels depend on the device and country code. BL618DG FHOST firmware also supports SoftAP operation on permitted 5 GHz channels.
-  **<ecn>**: encryption method; WEP isn't supported.

   -  0: OPEN
   -  2: WPA_PSK
   -  3: WPA2_PSK
   -  4: WPA_WPA2_PSK
   -  6: WPA3_PSK
   -  7: WPA2_WPA3_PSK

-  **[<max conn>]** sets the maximum number of stations from 1 to the device limit. Omission uses the device limit.
-  **[<ssid hidden>]**:

   -  0: broadcasting SSID (default).
   -  1: not broadcasting SSID.

.. note::

    -  This command works only in ``AT+CWMODE=2`` or ``AT+CWMODE=3``. A successful update is saved to Flash when ``AT+SYSSTORE=1``.
    -  Wi-Fi 4 and WL80211 firmware support authentication modes 0 and 3. WL80211 supports broadcast SSIDs only. Unsupported values return ``ERROR`` and retain the current SoftAP configuration.
    -  The query returns the plaintext password, or ``""`` for an open AP. It reports the operating channel when available. In AP+STA mode the AP follows the connected STA's channel.
    -  Updating a running SoftAP restarts it and disconnects its clients.

AT+CWLIF
--------
Function: Obtain IP address of the station that connects to a SoftAP.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+CWLIF

**Response**

.. container:: screenoutput

 .. code::

    +CWLIF:<ip addr>,<mac>

    OK

**Parameters**

-  **<ip addr>**: IP address of the station that connects to the SoftAP.
-  **<mac>**: MAC address of the station that connects to the SoftAP.

.. note::

   -  This command can't get a static IP. It works only when DHCP of both the SoftAP and the connected station are enabled.

AT+CWQIF
---------
Function: Disconnect stations from a SoftAP.

Execute command
^^^^^^^^^^^^^^^

**Function**

Disconnect all stations that are connected to the SoftAP.

**Command**

::

    AT+CWQIF

**Response**

.. container:: screenoutput

 .. code::

    OK

Set command
^^^^^^^^^^^

**Function**

Disconnect a specific station from the SoftAP.

**Command**

::

    AT+CWQIF=<mac>

**Example**

::

    AT+CWQIF="18:b9:05:ed:59:cc"

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mac>**: MAC address of the station to disconnect.

AT+CWDHCP
----------
Function: Enable/disable DHCP.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CWDHCP?

**Response**

.. container:: screenoutput

 .. code::

    +CWDHCP:<state>

    OK

Set command
^^^^^^^^^^^

**Function**

Enable/disable DHCP.

**Command**

::

    AT+CWDHCP=<operate>,<mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<operate>**:

   -  0: disable
   -  1: enable

-  **<mode>** is a bitmask from 1 through 7. The setting applies to the selected interfaces.

   -  Bit0: Station DHCP
   -  Bit1: SoftAP DHCP
   -  Bit2: Ethernet DHCP. Setting this bit returns ``ERROR``. Queries report this bit as ``0``.

-  **<state>**: the status of DHCP

   - Bit0:

     - 0: Station DHCP is disabled.
     - 1: Station DHCP is enabled.

   - Bit1:

     - 0: SoftAP DHCP is disabled.
     - 1: SoftAP DHCP is enabled.

.. note::

    -  If AT+SYSSTORE=1, changes are saved to nonvolatile storage. A save failure returns ERROR.
    -  Station DHCP and the static IP set by AT+CIPSTA are mutually exclusive. The last setting takes effect.
    -  SoftAP DHCP controls address assignment without changing the SoftAP IP address.
    -  FHOST supports starting and stopping the DHCP client on a connected Station. Otherwise, the setting applies on the next connection.
    -  WiFi4 and WL80211 support changing Station DHCP only while disconnected. Changing its state while connected returns ERROR.
    -  A running SoftAP applies the DHCP server setting immediately. Otherwise, it applies on the next start.

**Example**

::

    // Enable Station DHCP. If the last DHCP mode is 2, the current DHCP mode will be 3.
    AT+CWDHCP=1,1

    // Disable SoftAP DHCP. If the last DHCP mode is 3, the current DHCP mode will be 1.
    AT+CWDHCP=0,2

AT+CWDHCPS
-----------------------------------------------------------------------------------------------
Function:Query/set the IP addresses allocated by a SoftAP DHCP server.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CWDHCPS?

**Response**

.. container:: screenoutput

 .. code::

    +CWDHCPS:<lease time>,<start IP>,<end IP>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the IP address range of the SoftAP DHCP server.

**Command**

::

    AT+CWDHCPS=0
    AT+CWDHCPS=1,<lease time>,<"start IP">,<"end IP">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**:

   -  1: Customize the DHCP server configuration. All parameters below are required.
   -  0: Restore the default lease time and IP address range, without additional parameters. This does not stop the DHCP server.

-  **<lease time>** is the configured lease time in minutes. The range is 1 through 2880 and the default is 120. This value can be set and queried. The DHCP server uses its default lease duration.
-  **<start IP>**: start IP address of the IP address range that can be obtained from SoftAP DHCP server.
-  **<end IP>**: end IP address of the IP address range that can be obtained from SoftAP DHCP server.

.. note::

    -  Configuration changes are saved in nonvolatile storage if AT+SYSSTORE=1.
    -  Custom configuration requires SoftAP or Station+SoftAP mode. Settings can be saved while the DHCP server is disabled and used when it is enabled again. This command preserves the DHCP enable state, which is controlled by AT+CWDHCP.
    -  Query returns FAIL when the DHCP server is disabled. Otherwise it returns the configured lease time and address range, without quotes around the IP addresses.
    -  Only 255.255.255.0 (/24) subnets are supported. The pool must be in the SoftAP subnet and exclude the network, broadcast, and SoftAP addresses. The start address must precede the end address and its last octet must be greater than 1. The pool can contain up to 100 addresses.
    -  The default pool depends on the SoftAP address. For a SoftAP address of ``192.168.4.1``, the default pool is ``192.168.4.2`` through ``192.168.4.101``.
    -  When ``AT+CIPAP`` changes a /24 address, the device regenerates the default pool if the previous pool falls outside the new subnet or includes the new SoftAP address.
    -  ``OK`` indicates that the configuration was accepted. Parameter parsing errors return ``ERROR``. Pool validation failures return ``FAIL``.

**Example**

::

    AT+CWDHCPS=1,3,"192.168.4.10","192.168.4.15"

    AT+CWDHCPS=0 // Disable the settings and use the default IP address range.

AT+CWAUTOCONN
--------------------------------------------------------------------------------
Function: Automatically connect to an AP when powered on

Set command
^^^^^^^^^^^

**Command**

::

    AT+CWAUTOCONN=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**:

   -  1: Enable automatic connection to an AP when powered on. (Default)
   -  0: Disable automatic connection to an AP when powered on.

.. note::

   -  When configuration storage is enabled, this setting is saved persistently regardless of AT+SYSSTORE.

**Example**

::

    AT+CWAUTOCONN=1

AT+CIPSTAMAC
----------------------------------------------------------------------------
Function: Query/set the MAC address of a station

Query command
^^^^^^^^^^^^^

**Function**

Query the MAC address of the station.

**Command**

::

    AT+CIPSTAMAC?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSTAMAC:<"mac">

    OK

Set command
^^^^^^^^^^^

**Function**

Set the MAC address of a station.

**Command**

::

    AT+CIPSTAMAC=<"mac">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mac>**: string parameter showing MAC address of a station.

.. note::

    -  The configuration changes will be saved in the easyflash area if AT+SYSSTORE=1.
    -  Station and SoftAP MAC addresses are configured independently and cannot be the same.
    -  Bit 0 of the MAC address can't be 1. For example, a MAC address can be "1a:…" but not "15:…".
    -  FF:FF:FF:FF:FF:FF and 00:00:00:00:00:00 are invalid MAC address and can't be set.

**Example**

::

    AT+CIPSTAMAC="1a:fe:35:98:d3:7b"

AT+CIPAPMAC
--------------------------------------------------------------------------
Function: Query/set the MAC address of a SoftAP

Query command
^^^^^^^^^^^^^
**Function**

Query the MAC address of the SoftAP.

**Command**

::

    AT+CIPAPMAC?

**Response**

.. container:: screenoutput

 .. code::

    +CIPAPMAC:<"mac">

    OK

Set command
^^^^^^^^^^^

**Function**

Set the MAC address of the SoftAP.

**Command**

::

    AT+CIPAPMAC=<"mac">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mac>**: string parameter showing MAC address of the SoftAP.

.. note::

    -  The configuration changes will be saved in the easyflash area if AT+SYSSTORE=1.
    -  Station and SoftAP MAC addresses are configured independently and cannot be the same.
    -  Bit 0 of the MAC address can't be 1. For example, a MAC address can be "18:…" but not "15:…".
    -  FF:FF:FF:FF:FF:FF and 00:00:00:00:00:00 are invalid MAC and can't be set.

**Example**

::

    AT+CIPAPMAC="18:fe:35:98:d3:7b"

AT+CIPSTA
------------------------------------------------------------------------
Function: Query/set the IP address of a station

Query command
^^^^^^^^^^^^^

**Function**

Query the IP address of the station.

**Command**

::

    AT+CIPSTA?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSTA:ip:<"ip">
    +CIPSTA:gateway:<"gateway">
    +CIPSTA:netmask:<"netmask">
    +CIPSTA:ip6ll:<"ipv6 addr">
    +CIPSTA:ip6gl:<"ipv6 addr">
    OK

Set command
^^^^^^^^^^^

**Function**

Set the IPv4 address of the station (static IPv6 not supported).

**Command**

::

    AT+CIPSTA=<"ip">[,<"gateway">[,<"netmask">]]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<\"ip\">**: string parameter showing the IPv4 address of the station.
-  **<\"gateway\">**: gateway. If omitted, the first three octets of the configured IP address are used with a final octet of 1.
-  **<\"netmask\">**: netmask. If omitted or set to 0.0.0.0, 255.255.255.0 is used.
-  **<”ipv6 addr”>**: string parameter showing the IPv6 address of the station.

.. note::

    -  For the Query command, only when the station is connected to an AP or the static IP address is configured can its IP address be queried.
    -  Addresses must contain four decimal IPv4 octets in the range 0–255, without multi-digit leading zeros. The IP address and an explicitly specified gateway cannot be 0.0.0.0 or 255.255.255.255.
    -  Parameters must be supplied in order. Empty parameters and a fourth DNS parameter are not supported; use AT+CIPDNS to configure DNS.
    -  The query omits DNS. When IPv6 is enabled and the interface is up, only the preferred link-local address and the first preferred global address are reported.
    -  If AT+SYSSTORE=1, the IP configuration and DHCP state are saved persistently and restored after restart.
    -  The Set command correlates with the commands that set DHCP, such as AT+CWDHCP.

    -  If static IP address is enabled, DHCP will be disabled;
    -  If DHCP is enabled, static IP address will be disabled;
    -  The last configuration overwrites the previous configuration.

**Example**

::

    AT+CIPSTA="192.168.6.100","192.168.6.1","255.255.255.0"

AT+CIPAP
----------------------------------------------------------------------
Function: Query/set the IP address of a SoftAP

Query command
^^^^^^^^^^^^^

**Function**

Query the IP address of the SoftAP.

**Command**

::

    AT+CIPAP?

**Response**

.. container:: screenoutput

 .. code::

    +CIPAP:ip:<"ip">
    +CIPAP:gateway:<"gateway">
    +CIPAP:netmask:<"netmask">
    +CIPAP:ip6ll:<"ipv6 addr">
    +CIPAP:ip6gl:<"ipv6 addr">

    OK

Set command
^^^^^^^^^^^

**Function**

Set the IPv4 address of the SoftAP.

**Command**

::

    AT+CIPAP=<"ip">[,<"gateway">[,<"netmask">]]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<"ip\">**: string parameter showing the IPv4 address of the SoftAP.
-  **<\"gateway\">**: gateway.
-  **<\"netmask\">**: netmask.

.. note::

    -  Configuration changes are saved across restarts when AT+SYSSTORE=1.
    -  Parameters must be consecutive; empty fields are not supported. If gateway is omitted, it uses the first three octets of ip and a final octet of 1. If netmask is omitted or set to 0.0.0.0, it defaults to 255.255.255.0.
    -  Addresses must contain four decimal octets from 0 to 255, without multi-digit leading zeros. ip and gateway cannot be 0.0.0.0 or 255.255.255.255.
    -  New addresses take effect immediately while the SoftAP is running, without restarting it. Otherwise, the configuration is applied on the next start.
    -  The DHCP server is temporarily stopped while the addresses change and then restored according to its configuration. A disabled DHCP server remains disabled.
    -  With a new /24 mask, the pool is regenerated if the previous pool belongs to another subnet or includes the new SoftAP address. Otherwise, the range is retained. The lease time is preserved, and the pool is also saved when AT+SYSSTORE=1. Pending settings are updated even when the SoftAP is inactive or DHCP is disabled.
    -  Queries return the actual interface addresses while the SoftAP is running, or the configured addresses otherwise. With IPv6 enabled, ip6ll and ip6gl are reported only when the corresponding addresses are available.

**Example**

::

    AT+CIPAP="192.168.5.1","192.168.5.1","255.255.255.0"

AT+CWHOSTNAME
--------------------------------------------------------------------------
Function: Query/set the host name of a station

Query command
^^^^^^^^^^^^^

**Function**

Query the host name of station.

**Command**

::

    AT+CWHOSTNAME?

**Response**

.. container:: screenoutput

 .. code::

    +CWHOSTNAME:<hostname>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the host name of station.

**Command**

::

    AT+CWHOSTNAME=<hostname>

**Response**

.. container:: screenoutput

 .. code::

    OK

If the station mode isn't enabled, the command will return:

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

-  **<hostname>**: the host name of the station. Maximum length: 32 bytes.

.. note::

   -  The configuration changes aren't saved in the flash.

**Example**

::

    AT+CWMODE=3
    AT+CWHOSTNAME="my_test"

AT+CWCOUNTRY
--------------------------------------------------------------------
Function: Query/set the Wi-Fi country code

Query command
^^^^^^^^^^^^^

**Function**

Query Wi-Fi country code information.

**Command**

::

    AT+CWCOUNTRY?

**Response**

.. container:: screenoutput

 .. code::

    +CWCOUNTRY:<country_policy>,<"country_code">,<start_channel>,<total_channel_count>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the Wi-Fi country code information.

**Command**

::

    AT+CWCOUNTRY=<country_policy>,<"country_code">,<start_channel>,<total_channel_count>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<country_policy>**:

   -  0: will change the county code to be the same as the AP that the device is connected to.
   -  1: always use the country code and channel range set by this command.

-  **<country_code>**: country code containing two or three characters. The first two characters are used, and case is ignored.
-  **<start_channel>**: starting channel, ranging from 1 to 14.
-  **<total_channel_count>**: number of consecutive channels, at least 1. The ending channel (starting channel + channel count - 1) must not exceed 14.

.. note::

   -  The configuration changes aren't saved in the flash.
   -  The query returns the active country code and channel range.
   -  The automatic policy selects the local channel configuration by the AP country code. Custom channel ranges advertised by the AP are not applied.
   -  Up to five temporary configurations for country codes outside the predefined list are supported.
   -  On Wi-Fi 6 devices using FHOST, a recognized country code selects its existing channel profile. The start channel and channel count define the 2.4 GHz range only when registering a new code. The command supplies no 5 GHz channels for a new code.

**Example**

::

    AT+CWMODE=3
    AT+CWCOUNTRY=1,"CN",1,13


AT+CWMONITOR
--------------------------------------------------------------------
Function: Set Wi-Fi to enter monitor mode

Set command
^^^^^^^^^^^

**Function**

Set Wi-Fi to enter monitor mode.

**Command**

::

    AT+ CWMONITOR=<enable>,<channel>,[<min_pkg_len>],[<max_pkg_len>],[<output>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    +CWMONITOR,<channel>,<pkg_len>:<data>
    ...

**Parameters**

-  **<enable>**:

   -  0: Stop the monitor mode.
   -  1: Set Wi-Fi to enter monitor mode.

-  **<channel>**: Channels that need to be monitored.
-  **<min_pkg_len>**: Filter and receive packets with the minimum length.
-  **<max_pkg_len>**: Filter and receive packets with the maximum length.
-  **<output>**:

   -  0: Suppress ``+CWMONITOR`` hex data output (monitor is still active).
   -  1: Enable ``+CWMONITOR`` hex data output (default).

-  **<pkg_len>**: Received packet length.
-  **<data>**: Received raw data packet, displayed in hexadecimal format.


.. note::

   -  The monitored channel needs to be within the channel range set by the `AT+CWCOUNTRY`_.

**Example**

::

    AT+CWMONITOR=1,6

    OK

    +CWMONITOR,6,177:xxxxxxxxxxxxxx
    ...


AT+CWSTAPROTO
-----------------------------------------------------------------------
Function: Query/set the 802.11 b/g/n/ax protocol standard of station mode

Query command
^^^^^^^^^^^^^

**Function**

Query the 802.11 b/g/n/ax protocol standard of station mode.

**Command**

::

    AT+CWSTAPROTO?

**Response**

.. container:: screenoutput

 .. code::

    +CWSTAPROTO:<protocol>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the 802.11 b/g/n/ax protocol standard of station mode.

**Command**

::

    AT+CWSTAPROTO=<protocol>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<protocol>** is the 2.4 GHz protocol mask.

   - bit0: 802.11b protocol standard.

   - bit1: 802.11g protocol standard.

   - bit2: 802.11n protocol standard.

   - bit3: 802.11 LR. Setting this bit returns ``ERROR``.

   - bit4: 802.11ax protocol standard.

.. note::

   -  A successful setting takes effect on the next connection.

   -  By default, PHY mode is 802.11 b/g/n/ax mode.

**Example**

::

    AT+CWSTAPROTO=1

    OK

    AT+CWMODE=1

    OK

    AT+CWJAP="SSID","12345678"

    ...



AT+CWAPPROTO
-----------------------------------------------------------------------
Query/set the 802.11 b/g/n/ax protocol standard of softAP mode


Query command
^^^^^^^^^^^^^

**Function**

Query the 802.11 b/g/n/ax protocol standard of softAP mode.

**Command**

::

    AT+CWAPPROTO?

**Response**

.. container:: screenoutput

 .. code::

    +CWAPPROTO:<protocol>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the 802.11 b/g/n/ax protocol standard of softAP mode.

**Command**

::

    AT+CWAPPROTO=<protocol>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<protocol>** is the 2.4 GHz protocol mask.

   - bit0: 802.11b protocol standard.

   - bit1: 802.11g protocol standard.

   - bit2: 802.11n protocol standard.

   - bit3: 802.11 LR. Setting this bit returns ``ERROR``.

   - bit4: 802.11ax protocol standard.


.. note::

   -  It will only take effect on the next connection.

   -  By default, PHY mode is 802.11 b/g/n/ax mode.

**Example**

::

    AT+CWAPPROTO=1

    OK

    AT+CWMODE=2

    OK

    AT+CWSAP="AP_SSID","12345678",1,3,10,0

    ...


AT+CWBANDWIDTH
-------------------------
Query/set the SoftAP bandwidth.

Query command
^^^^^^^^^^^^^

::

    AT+CWBANDWIDTH?

**Response**

::

    +CWBANDWIDTH:1,<bandwidth_2ghz>,<bandwidth_5ghz>

    OK

Set command
^^^^^^^^^^^

::

    AT+CWBANDWIDTH=<netif>,<bandwidth_2ghz>[,<bandwidth_5ghz>]

**Response**

::

    OK

Parameters
^^^^^^^^^^

- **<netif>** selects 0 (Station) or 1 (SoftAP). Setting Station bandwidth returns ``ERROR``.
- **<bandwidth_2ghz>**, **<bandwidth_5ghz>**: Bandwidth configuration for each band.

  - 0: Keep the current configuration when setting; unsupported band when querying.
  - 1: 20 MHz.
  - 2: 40 MHz.

Notes
^^^^^

- This command requires the full Wi-Fi command set. Queries report the configured SoftAP bandwidth. Setting a nonzero bandwidth requires SoftAP support and SoftAP or Station+SoftAP mode.
- FHOST defaults to the maximum supported bandwidth, up to 40 MHz. BL616/BL618 support 20 MHz and 40 MHz on 2.4 GHz. Wi-Fi 4 and WL80211 firmware support only 20 MHz on 2.4 GHz. Set unsupported bands to ``0``.
- Setting 40 MHz requires firmware with HT40 enabled at Wi-Fi startup. The FHOST UART Wi-Fi example enables HT40 when the full Wi-Fi command set and SoftAP support are enabled.
- Changing the bandwidth of a running SoftAP restarts it. Clients must reconnect.
- When configuration storage is enabled and ``AT+SYSSTORE=1``, settings are saved to system storage and restored after reboot. Factory reset clears them.

Example
^^^^^^^

::

    AT+CWMODE=2
    OK

    AT+CWBANDWIDTH=1,2
    OK

    AT+CWBANDWIDTH?
    +CWBANDWIDTH:1,2,0
    OK


AT+CWCONFIG
-------------------------
Query/set Wi-Fi inactivity time and listen interval.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CWCONFIG?

**Response**

::

    +CWCONFIG:<ap_inactive_time>,<sta_inactive_time>,<listen_interval>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CWCONFIG=[<ap_inactive_time>][,<sta_inactive_time>][,<listen_interval>]

**Response**

::

    OK

**Parameters**

- **<ap_inactive_time>** is the SoftAP client inactivity timeout in seconds. The range is 10 through 3600 and the default is 300. FHOST firmware with SoftAP support provides this setting. Other firmware returns ``0`` on query and ``ERROR`` on set.
- **<sta_inactive_time>** is the configured Station timeout for missing router beacons in seconds. The range is 3 through 600 and the default is 6. This value can be set and queried. The device uses its default disconnection timeout.
- **<listen_interval>** is the Station listen interval in router beacon periods. The default is 3. Wi-Fi 4 and WL80211 support 1 through 100. FHOST supports 1 through 20.

**Notes**

- Requires the full Wi-Fi command set. Setting the listen interval also requires Station support.
- Empty parameters retain their current settings. A value outside the device's supported range causes the command to return ``ERROR``.
- Changing the client timeout of a running SoftAP restarts it. Clients must reconnect.
- The listen interval takes effect on the next Station connection. ``AT+CWJAP`` and ``AT+CWJAPS`` use the current interval. An interval specified with ``AT+CWJAP`` updates the same setting.
- When configuration storage is enabled and ``AT+SYSSTORE=1``, settings are saved to system configuration and restored after reboot. Restoring factory settings clears them.

**Example**

::

    AT+CWCONFIG?
    +CWCONFIG:300,6,3
    OK

    AT+CWCONFIG=600,,5
    OK

    AT+CWCONFIG=,6
    OK


AT+WPS
-------------------------
Enable the WPS function

Set command
^^^^^^^^^^^

**Function**

Enable the WPS function.

**Command**

::

    AT+WPS=1[,<auth floor>]
    AT+WPS=0

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**:

   - 1: Enable WPS (Wi-Fi Protected Setup) that uses PBC (Push Button Configuration) mode.

   - 0: Cancel WPS pairing in progress and preserve an established station connection.

-  **<auth floor>**: Minimum authentication mode for pairing. The current firmware supports values 0 to 4.

   - 0: Auth open (Default).

   - 1: Auth WEP.

   - 2: Auth WPA PSK.

   - 3: Auth WPA2 PSK.

   - 4: Auth WPA/WPA2 PSK.

.. note::

      -  WPS can only be used when the station is enabled.
      -  WPS doesn't support WEP (Wired-Equivalent Privacy) encryption.

**Example**

::

    AT+CWMODE=1

    OK

    AT+WPS=1

    OK

    ...


AT+CWANTENABLE
----------------------------------------------------
Enable/disable antenna diversity function.

Query command
^^^^^^^^^^^^^

**Function**

Query whether the antenna diversity function is enabled.

**Command**

::

    AT+CWANTENABLE?

**Response**

.. container:: screenoutput

 .. code::

    +CWANTENABLE:<dynamic_enable>,<static_enable>,<pin>

    OK


Set command
^^^^^^^^^^^

**Function**

Enable antenna diversity function.

**Command**

::

    AT+CWANTENABLE=<dynamic_enable>,<static_enable>[,<pin>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<dynamic_enable>**:

   - 1: Enable dynamic antenna diversity function.

   - 0: Disable dynamic antenna diversity function.

-  **<static_enable>**:

   - 1: Enable static antenna diversity function.

   - 0: Disable static antenna diversity function.

-  **<pin>**: Pin number.

**Example**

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

.. note::

   -  This parameter takes effect after a restart.


AT+CWANTNUM
----------------------------------------------------------
Get the maximum number of antennas for the current device.

Query command
^^^^^^^^^^^^^

**Function**

Get the maximum number of antennas for the current device.

**Command**

::

    AT+CWANTNUM?

**Response**

.. container:: screenoutput

 .. code::

    +CWANTNUM:<numbers>

    OK



AT+CWANT
-------------------------------------
Set/query the currently used antenna.

Query command
^^^^^^^^^^^^^

**Function**

Query the currently used antenna.

**Command**

::

    AT+CWANT?

**Response**

.. container:: screenoutput

 .. code::

    +CWANT:<ant_id>

    OK


Set command
^^^^^^^^^^^

**Function**

Enable automatic antenna diversity function.

**Command**

::

    AT+CWANT=<ant_id>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<ant_id>**:

   - Antenna Number ID.

**Example**

::

    AT+CWANT=1

    OK

    AT+CWANT=0

    OK


AT+CWCOEXDUTY
-------------------------------------
Set WiFi/BLE coexistence duty cycle.

Set command
^^^^^^^^^^^

**Function**

Set the WiFi active time (in milliseconds) within one TBTT period for WiFi/BLE coexistence.

**Command**

::

    AT+CWCOEXDUTY=<active_ms>

**Response**

.. container:: screenoutput

 .. code:: text

    OK

Parameters
^^^^^^^^^^

-  **<active_ms>**:

   - WiFi active time in milliseconds within one TBTT period (102.4ms).
   - Range: 10~90
   - 10: WiFi gets 10ms, BLE gets ~92ms (WiFi ~10% duty cycle)
   - 50: WiFi gets 50ms, BLE gets ~52ms (WiFi ~49% duty cycle)
   - 90: WiFi gets 90ms, BLE gets ~12ms (WiFi ~88% duty cycle)

Note
^^^^

- The TBTT period is fixed at 102.4ms (102400us).
- This command configures the time-slicing between WiFi and BLE when coexistence is enabled.
- The actual duty cycle is: WiFi duty = active_ms / 102.4
- Must enable coexistence mode first using AT+CWCOEXEN=1
- Valid range is 10~90ms to ensure both WiFi and BLE get reasonable time slices

Example
^^^^^^^^

::

    // Set WiFi to use 50ms, BLE uses ~52ms (roughly 50% duty cycle)
    AT+CWCOEXDUTY=50

    OK

    // Set WiFi to use 80ms, BLE uses ~22ms (roughly 78% duty cycle)
    AT+CWCOEXDUTY=80

    OK

    // Set WiFi to use 30ms, BLE uses ~72ms (roughly 29% duty cycle)
    AT+CWCOEXDUTY=30

    OK


AT+CWCOEXEN
-------------------------------------
Enable/Disable WiFi/BLE coexistence mode.

Set command
^^^^^^^^^^^

**Function**

Enable or disable WiFi/BLE coexistence mode by entering or exiting power save mode.

**Command**

::

    AT+CWCOEXEN=<enable>

**Response**

.. container:: screenoutput

 .. code:: text

    OK

Parameters
^^^^^^^^^^

-  **<enable>**:

   - 0: Disable WiFi/BLE coexistence mode (exit power save mode)
   - 1: Enable WiFi/BLE coexistence mode (enter power save mode)

Note
^^^^

- Enabling coexistence calls wifi_mgmr_sta_ps_enter() to enter power save mode.
- Disabling coexistence calls wifi_mgmr_sta_ps_exit() to exit power save mode.
- When coexistence is enabled, WiFi and BLE share RF access based on the duty cycle set by AT+CWCOEXDUTY.
- The duty cycle must be configured using AT+CWCOEXDUTY before or after enabling coexistence.
- Coexistence mode requires WiFi to be in station mode and connected to an AP.
- To avoid interference with WiFi beacon intervals (typically 100 ms multiples), Bluetooth connection intervals should be configured to non-100 ms multiples.

Example
^^^^^^^^

::

    // Enable WiFi/BLE coexistence (enter power save mode)
    AT+CWCOEXEN=1

    OK

    // Disable WiFi/BLE coexistence (exit power save mode)
    AT+CWCOEXEN=0

    OK


===========================
TCP/IP AT commands
===========================
.. table::
    :widths: 25,75
    :width: 100%
    :align: center

    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | Instruction             | Description                                                                                               |
    +=========================+===========================================================================================================+
    | `AT+CIPV6`_             | Enable/disable the network of Internet Protocol Version 6 (IPv6)                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIFSR`_             | Obtain the local IP address and MAC address                                                               |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPDOMAIN`_         | Resolve a domain name                                                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPDNS`_            | Query/set DNS server information                                                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MDNS`_              | Start/stop mDNS service advertising or query a LAN mDNS service                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSTATE`_          | Obtain the TCP/UDP/SSL connection information                                                             |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECVBUF`_        | Query/set the TCP/UDP/SSL receive buffer size                                                             |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSTART`_          | Establish TCP connection, UDP transmission, or SSL connection                                             |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSTARTEX`_        | Establish TCP connection, UDP transmission, or SSL connection with an automatically assigned ID           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPTCPOPT`_         | Query/set the socket options                                                                              |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPCLOSE`_          | Close TCP/UDP/SSL connection                                                                              |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPCONNPERSIST`_    | Query/set TCP/SSL connection persistence                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSEND`_           | Send data in the normal transmission mode or Wi-Fi passthrough mode                                       |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSENDL`_          | Send long data in parallel in the normal transmission mode                                                |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSENDLCFG`_       | Set the configuration for the command AT+CIPSENDL                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSENDEX`_         | Send data in the normal transmission mode in expanded ways                                                |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPDINFO`_          | Set "+IPD" message mode                                                                                   |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPMUX`_            | Enable/disable the multiple connections mode                                                              |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPMODE`_           | Query/set the transmission mode                                                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSERVER`_         | Delete/create a TCP/SSL server                                                                            |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSERVERMAXCONN`_  | Query/set the maximum connections allowed by a server                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSTO`_            | Query/set the local TCP server timeout                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+SAVETRANSLINK`_     | Set whether to enter Wi-Fi passthrough mode on power-up                                                   |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSNTPCFG`_        | Query/set the time zone and SNTP server                                                                   |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSNTPTIME`_       | Query the SNTP time                                                                                       |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSNTPINTV`_       | Query/set the SNTP time synchronization interval                                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECONNINTV`_     | Query/set the TCP/UDP/SSL reconnection interval for the Wi-Fi passthrough mode                            |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECVTYPE`_       | Query/set the receiving mode per connection                                                               |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECVMODE`_       | Query/set socket receiving mode                                                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECVDATA`_       | Obtain socket data in passive receiving mode                                                              |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPRECVLEN`_        | Obtain socket data length in passive receiving mode                                                       |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+PING`_              | Ping the remote host                                                                                      |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPEVT`_            | Turn on or off the event message notification prefixed with +CIP.                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CWEVT`_             | Turn on or off the event message notification prefixed with +CW.                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCCONF`_       | Query/set SSL Clients.                                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCCIPHER`_     | Query/set SSL client cipher suites                                                                        |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCCN`_         | Query/set the SSL client certificate verification name                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLSCONF`_       | Query/set SSL Server.                                                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLSPSK`_        | Query/Set SSL Server Pre-shared Key (PSK) in string format.                                               |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLSPSKHEX`_     | Query/Set SSL Server Pre-shared Key (PSK) in hexadecimal format.                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCSNI`_        | Query/Set SSL Client Server Name.                                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCALPN`_       | Query/set SSL Client Application Layer Protocol Negotiation (ALPN).                                       |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCPSK`_        | Query/set SSL Client Pre-shared Key (PSK) in string format.                                               |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+CIPSSLCPSKHEX`_     | Query/set SSL Client Pre-shared Key (PSK) in hexadecimal format.                                          |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+IPERF`_             | Test throughput of the device in standalone mode.                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+IPERFSTOP`_         | Stop test throughput of the device.                                                                       |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+

TCP/IP AT command description
================================

AT+CIPV6
-----------------------------------------------------------------------
Function: Enable/disable the network of Internet Protocol Version 6 (IPv6).

Query command
^^^^^^^^^^^^^^^

**Function**

Query whether IPv6 is enabled.

**Command**

::

    AT+CIPV6?

**Response**

.. container:: screenoutput

 .. code::

    +CIPV6:<enable>

    OK

Set command
^^^^^^^^^^^^^^^

**Function**

Enable/disable IPv6 network.

**Command**

::

    AT+CIPV6=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<enable>**: status of IPv6 network. Default: 0.

   - 0: disable IPv6 network.
   - 1: enable IPv6 network.

.. note::

    - Enabling IPv6 requires firmware support. Otherwise the command returns ``ERROR``.
    - For Wi-Fi, this command configures the station interface. The query reports the switch state. Use AT+CIFSR to check the addresses assigned to the interface.
    - With configuration storage enabled, AT+SYSSTORE=1 saves the switch for the next boot.


AT+CIFSR
-----------------------------------------------------------------------
Function: Obtain the local IP address and MAC address.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+CIFSR

**Response**

.. container:: screenoutput

 .. code::

    // AP mode
    // AT+CWMODE=2
    +CIFSR:APIP,<"APIP">
    +CIFSR:APIP6LL,<"APIP6LL">
    +CIFSR:APIP6GL,<"APIP6GL">
    +CIFSR:APMAC,<"APMAC">

    // STA mode
    // AT+CWMODE=1
    +CIFSR:STAIP,<"STAIP">
    +CIFSR:STAIP6LL,<"STAIP6LL">
    +CIFSR:STAIP6GL,<"STAIP6GL">
    +CIFSR:STAMAC,<"STAMAC">

    OK

**Parameters**

- **<\"APIP\">**: IPv4 address of Wi-Fi softAP interface
- **<"APIP6LL">**: Link-local IPv6 address of the Wi-Fi softAP interface.
- **<"APIP6GL">**: Global IPv6 address of the Wi-Fi softAP interface.
- **<\"APMAC\">**: MAC address of Wi-Fi softAP interface
- **<\"STAIP\">**: IPv4 address of Wi-Fi station interface
- **<”STAIP6LL”>**: Link local IPv6 address of Wi-Fi station interface
- **<”STAIP6GL”>**: Global IPv6 address of Wi-Fi station interface
- **<\"STAMAC\">**: MAC address of Wi-Fi station interface

.. note::

    - AP and STA output depends on the Wi-Fi mode and available interfaces.
    - IPv6 output requires AT+CIPV6=1 and a valid address of that type on the interface. Unavailable address lines are omitted.

AT+CIPDOMAIN
------------------------------------------------------
Function: Resolve a domain name.

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPDOMAIN=<"domain name">[,<ip network>][,<timeout>][,<show_all_ip>]

**Response**

.. container:: screenoutput

 .. code::

    +CIPDOMAIN:<"IP address">

    OK

**Parameters**

-  **<\"domain name\">**: the domain name.
-  **<ip network>**: preferred IP network. Default: 1.

   - 1: preferred resolution of IPv4 address
   - 2: resolve IPv4 address only
   - 3: resolve IPv6 address only

-  **<timeout>**: resolution timeout in milliseconds, from 0 to 60000. Default: 0, which uses the default DNS retry policy. A nonzero value limits the entire query, including retries and IPv6 fallback.
-  **<show_all_ip>**: whether to output multiple resolved addresses. Default: 0.

   - 0: output the first address
   - 1: output distinct addresses, one ``+CIPDOMAIN`` line per address, followed by one ``OK``. Query the DNS server again on every invocation. The firmware setting ``CONFIG_AT_CIPDOMAIN_MAX_IP`` sets the maximum number of results, which defaults to four.

-  IPv4 preference falls back to IPv6 only if IPv4 resolution fails; results from both address families are not combined. Enable IPv6 with ``AT+CIPV6=1`` before querying IPv6 addresses.
-  **<\"IP address\">**: the resolved IPv4 address or IPv6 address.

**Example**

::

    AT+CWMODE=1                       // set the station mode
    AT+CWJAP="SSID","password"        // access to the internet
    AT+CIPDOMAIN="www.google.com"   // Domain Name Resolution function

    // Domain Name Resolution Function for IPv4 address only
    AT+CIPDOMAIN="www.google.com",2

    // Domain Name Resolution Function for IPv6 address only
    AT+CIPDOMAIN="www.google.com",3

    // Resolve and output multiple IPv4 addresses within 5 seconds
    AT+CIPDOMAIN="www.google.com",2,5000,1

AT+CIPDNS
-----------------------------------------------------------------------
Function: Query/set the current DNS servers.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPDNS?

**Response**

.. container:: screenoutput

 .. code::

    +CIPDNS:<enable>,<"DNS IP1">,<"DNS IP2">,<"DNS IP3">

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPDNS=<enable>[,<"DNS IP1">][,<"DNS IP2">][,<"DNS IP3">]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**: DNS configuration mode.

   - 0: Restore the three default DNS servers and allow subsequent DHCP updates. Do not supply DNS address arguments in this mode.
   - 1: Use manual DNS settings without DHCP overwriting them. Each omitted slot uses its corresponding default address.

-  **<"DNS IP1">**: IPv4 or IPv6 address of the first DNS server. Default: 208.67.222.222.
-  **<"DNS IP2">**: IPv4 or IPv6 address of the second DNS server. Default: 114.114.114.114.
-  **<"DNS IP3">**: IPv4 or IPv6 address of the third DNS server. Default: 8.8.8.8.

.. note::

    - DNS addresses must be distinct and nonzero. IPv6 addresses require IPv6 firmware support.
    - The query always returns all three current DNS addresses.
    - AT+SYSSTORE=1 saves this configuration.

**Example**

::

    AT+CIPDNS=0
    AT+CIPDNS=1,"1.1.1.1"

AT+MDNS
------------------------------------------------------
Function: Start/stop mDNS service advertising or query a LAN mDNS service.

.. note::

    Service advertising and PTR, TXT, SRV, A and AAAA queries use available
    Wi-Fi station, SoftAP and Ethernet interfaces. The supported protocols are
    ``_tcp`` and ``_udp``. The command requires ``CONFIG_AT_MDNS_ENABLE``, which is disabled by default.

Set command
^^^^^^^^^^^

**Function**

Start or stop mDNS service advertising.

**Command**

::

    AT+MDNS=1,<"hostname">,<"service type">,<port>[,<"instance">][,<"proto">][,<txt number>][,<"key">,<"value">][...]
    AT+MDNS=0

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<"hostname">**: Host name advertised as ``<hostname>.local``. The maximum length is 63 bytes.
- **<"service type">**: Service type, such as ``"_http"``. The maximum length is 63 bytes.
- **<port>**: Service port, range 1 ~ 65535.
- **<"instance">**: Optional service instance name. If omitted, the hostname is used.
- **<"proto">**: Optional service protocol. Supported values are ``"_tcp"`` and ``"_udp"``. Default: ``"_tcp"``.
- **<txt number>**: Optional TXT item count, range 1 ~ 20. Each item is configured by a following ``<"key">,<"value">`` pair.

Set command for service query
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

**Function**

Query PTR, TXT, SRV, A or AAAA records on the LAN. PTR queries also resolve
service SRV, TXT and address records. Combined queries collect both record
types and return when the maximum number of complete results is reached or
the query timeout expires.

**Command**

::

    AT+MDNS=2,0,<"service type">,<"proto">[,<timeout ms>][,<max results>]
    AT+MDNS=2,<type>,<"instance">,<"service type">,<"proto">[,<timeout ms>][,<max results>]
    AT+MDNS=2,<type>,<"hostname">[,<timeout ms>][,<max results>]

**Response**

AT returns one or more records, followed by ``OK``:

.. container:: screenoutput

 .. code::

    +MDNS:<data_len>,
    IF=<netif>
    IP=<ip_type>
    PTR=<instance>
    SRV=<hostname>:<port>
    TXT=<key>=<value>
    A=<ip4>
    AAAA=<ip6>

    OK

**Parameters**

- **<type>**: Query type: ``0`` PTR, ``1`` TXT, ``2`` SRV, ``3`` TXT + SRV, ``4`` A, ``5`` AAAA, ``6`` A + AAAA. The second command form accepts types 1 ~ 3; the third accepts types 4 ~ 6.
- **<"instance">**: Service instance name.
- **<"hostname">**: Host name without ``.local``.
- **<"service type">**: Service type, such as ``"_http"``.
- **<"proto">**: Service protocol. Supported values are ``"_tcp"`` and ``"_udp"``.
- **<timeout ms>**: Optional query timeout in milliseconds, range 1000 ~ 180000. Default: 5000.
- **<max results>**: Optional maximum number of returned result blocks, range 1 ~ 255. Default: 1.
- **<data_len>**: Length of the following result block, including line endings.
- **<netif>**: Interface that received the response. ``1`` is Wi-Fi Station, ``2`` is SoftAP, and ``3`` is Ethernet.
- **<ip_type>**: Response transport address type. ``0``: IPv4, ``1``: IPv6. This is independent of the queried record type.

The command keeps the first 64 bytes of each query name. Each DNS label uses
the first 63 bytes in the transmitted packet. Advertised names accept up to
63 bytes.

Each advertised ``key=value`` item is limited to 63 bytes, with up to 20 items.
The command remains limited to 256 bytes in total. Query results store up to
20 TXT items of 63 bytes each and four addresses per address family. AAAA
queries require IPv6 support in the firmware. Only received fields related
to the query are returned. A query with no results returns ``ERROR``.

**Example**

::

    AT+CWMODE=1
    AT+CWJAP="SSID","password"
    AT+MDNS=1,"at-mdns","_http",80,"web","_tcp",1,"path","/"
    AT+MDNS=2,0,"_http","_tcp",5000,4
    AT+MDNS=2,3,"web","_http","_tcp",5000,1
    AT+MDNS=2,6,"at-mdns",5000,1
    AT+MDNS=0


AT+CIPSTATE
----------------------------------------------------------------------------------------
Function: Obtain the TCP/UDP/SSL connection information. Each established connection is reported on a separate line in ascending connection ID order.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+CIPSTATE?

**Response**

When there is a connection, AT returns:

.. container:: screenoutput

 .. code::

    +CIPSTATE:<link ID>,<"type">,<"remote IP">,<remote port>,<local port>,<tetype>

    OK

When there is no connection, AT returns:

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<link ID>**: ID of the connection (0~4). Single-connection mode reports ID 0; multiple-connection mode reports all established connections.
-  **<\"type\">**: string parameter showing the type of transmission: "TCP", "TCPv6", "UDP", "UDPv6", "SSL", or "SSLv6".
-  **<\"remote IP\">**: string parameter showing the remote IPv4 or IPv6 address.
-  **<remote port>**: the remote port number.
-  **<local port>**: the local port number.
-  **<tetype>**:

   -  0: the device runs as a client.
   -  1: the device runs as a server.

AT+CIPRECVBUF
----------------------------------------------------------------------------------------
Function: Query/set the TCP/UDP/SSL receive buffer size.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    // Single connection (AT+CIPMUX=0):
    AT+CIPRECVBUF=<size>

    // Multiple connection (AT+CIPMUX=1):
    AT+CIPRECVBUF=<linkid>,<size>

**Response**

This command needs to be used when there is no connection with this ID; otherwise, it will return an ERROR.

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<linkid>**: ID of the connection (0~4), used for multiple connections.
-  **<size>**: Buffer size in bytes. The value must be positive. The requested size plus 10240 bytes must fit in the available heap when setting it.

.. note::

  - This extension configures socket SO_RCVBUF. The SDK lwIP TCP_WND setting still controls the TCP flow-control window.
    A full TCP/SSL window applies backpressure; UDP may drop packets.


Query command
^^^^^^^^^^^^^^^

**Command**

::

    // Single connection (AT+CIPMUX=0):
    AT+CIPRECVBUF?

    // Multiple connection (AT+CIPMUX=1):
    AT+CIPRECVBUF=<linkid>?

**Response**


Returns the socket buffer setting for the specified link ID. The default setting is 5760 bytes.

.. container:: screenoutput

 .. code::

    +CIPRECVBUF:<size>

    OK


AT+CIPSTART
--------------------------------------------------------------------------------------------
Function: Establish TCP connection, UDP transmission, or SSL connection.

Establish connection
^^^^^^^^^^^^^^^^^^^^

Set command
""""""""""""

**Command**

::

    // TCP/TCPv6/SSL/SSLv6, single connection (AT+CIPMUX=0):
    AT+CIPSTART=<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // TCP/TCPv6/SSL/SSLv6, multiple connections (AT+CIPMUX=1):
    AT+CIPSTART=<link ID>,<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // UDP/UDPv6, single connection (AT+CIPMUX=0):
    AT+CIPSTART=<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

    // UDP/UDPv6, multiple connections (AT+CIPMUX=1):
    AT+CIPSTART=<link ID>,<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

**Response**

For single connection, it returns:

.. container:: screenoutput

 .. code::

    CONNECT

    OK

For multiple connections, it returns:

.. container:: screenoutput

 .. code::

    <link ID>,CONNECT

    OK

**Parameters**

-  **<link ID>**: ID of network connection (0~4), used for multiple connections.
-  **<\"type\">**: string parameter showing the type of transmission: "TCP","TCPv6","UDP","UDPv6","SSL","SSLv6". This parameter is required.
-  **<\"remote host\">**: IPv4/IPv6 address or domain name of the remote host. Maximum length: 64 bytes. For longer names, resolve the name with AT+CIPDOMAIN and connect to the resulting IP address.
-  **<remote port>**: the remote port number. Range: [1,65535].
-  **<local port>**: UDP/UDPv6 local port. Range: [0,65535]. Default: 0, which automatically selects a local port.
-  **<mode>**: UDP/UDPv6 remote endpoint update mode. Default: 0.

   - 0: keep the configured remote address and port.
   - 1: update the remote address and port once when data is received from a different endpoint.
   - 2: update the remote address and port whenever data is received.

-  **<keep_alive>**: It configures the `SO_KEEPALIVE <https://man7.org/linux/man-pages/man7/socket.7.html#SO_KEEPALIVE>`__ option for socket. Unit: second.

   - Range: [0,7200].

     - 0: Disable TCP/SSL keep-alive.
     - 1 ~ 7200: enable keep-alive function. `TCP_KEEPIDLE <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPIDLE>`_ value is **<keep_alive>**, `TCP_KEEPINTVL <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPINTVL>`_ value is 1, and `TCP_KEEPCNT <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPCNT>`_ value is 3.

   - This parameter applies to TCP/SSL only. If omitted, use the link's last AT+CIPTCPOPT or AT+CIPSTART keep-alive setting. An explicit value also updates AT+CIPTCPOPT.

-  **<"local IP">**: Optional local IPv4/IPv6 address to bind. It must use the same address family as the remote address; the stack checks address availability. An empty string lets the stack choose the local address.
-  **<timeout>**: Connection timeout in milliseconds. Default: 0. Range: [0,60000]. A value of 0 uses the network stack timeout. DNS resolution, TCP connection, and the SSL handshake share a nonzero timeout. For UDP, it bounds DNS resolution.

.. note::

    -   Connection notifications must be enabled with AT+CIPEVT=1. The responses above use the normal notification format; AT+SYSMSG can select detailed ``+LINK_CONN`` notifications.
    - With AT+SYSLOG=1, a connection failure with a socket error code reports ``+ERRNO:<errno>`` before ``ERROR``.
    -   Optional parameters keep their positions. Use consecutive commas to omit an intermediate parameter. UDP passthrough requires mode 0.
    -   To establish a TCP connection based on an IPv6 network, do as follows:

        -   Make sure that the AP supports IPv6

        -   Set AT+CIPV6=1

        -   Obtain an IPv6 address through the AT+CWJAP command

        -   (Optional) Check whether the device has obtained an IPv6 address using the AT+CIPSTA? command


**Example**

::

    AT+CIPSTART="TCP","192.168.101.110",1000
    AT+CIPSTART="TCP","192.168.101.110",2500,60,,60000
    AT+CIPSTART="UDP","192.168.101.110",1000,1001,0,,60000
    AT+CIPSTART="SSL","192.168.101.110",443,0,,60000
    AT+CIPSTART="TCPv6","fe80::860d:8eff:fe9d:cd90",1000

Use `AT+CIPSTATE`_ to query established connections.

AT+CIPSTARTEX
--------------------------------------------------------------------------------------------------------------------------------
Function: Establish TCP connection, UDP transmission, or SSL connection with an automatically assigned ID.

Set command
^^^^^^^^^^^

**Command**

::

    // TCP/TCPv6/SSL/SSLv6, single or multiple connections
    AT+CIPSTARTEX=<"type">,<"remote host">,<remote port>[,<keep_alive>][,<"local IP">][,<timeout>]

    // UDP/UDPv6, single or multiple connections
    AT+CIPSTARTEX=<"type">,<"remote host">,<remote port>[,<local port>][,<mode>][,<"local IP">][,<timeout>]

**Response**

For single connection, it returns:

.. container:: screenoutput

 .. code::

    CONNECT

    OK

For multiple connections, it returns:

.. container:: screenoutput

 .. code::

    <link ID>,CONNECT

    OK

**Parameters**

-  **<link ID>**: Automatically assigned connection ID. Single-connection mode uses ID 0. Multiple-connection mode selects the lowest available ID; a closed connection ID can be reused.
-  Other parameters have the same definitions as `AT+CIPSTART`_. UDP/UDPv6 does not include a keep-alive parameter. The timeout defaults to 0 and ranges from 0 to 60000 milliseconds.

.. note::

    - No connection ID is included in the command, including in multiple-connection mode (AT+CIPMUX=1).
    - If no connection ID is available, ERROR is returned.
    - Query the assigned connection information with `AT+CIPSTATE`_. This command does not support a query form.
    - Connection notification settings, IPv6 requirements and SSL settings are the same as for `AT+CIPSTART`_.

**Example**

::

    AT+CIPMUX=1
    AT+CIPSTARTEX="TCP","192.168.101.110",1000,60,,60000
    AT+CIPSTARTEX="UDP","192.168.101.110",1000,1001,0,,60000
    AT+CIPSTATE?

[Data Mode Only] +++ : Exit from Data Mode
-------------------------------------------------------------------

Special Execute command
^^^^^^^^^^^^^^^^^^^^^^^^

**Function**

Exit from Data Mode and enter the Command Mode.

**Command**

::

    // Only for data mode
    +++

.. note::

    -  This special execution command consists of three identical ``+`` characters (0x2b ASCII), and no CR-LF appends to the command tail.
    -  Make sure there is more than 20 ms interval before the first ``+`` character, more than 20 ms interval after the third ``+`` character, less than 20 ms interval among the three ``+`` characters. Otherwise, the ``+`` characters will be sent out as normal data.
    -  Exiting network passthrough reports ``+QUITT``; cancelling AT+CIPSENDL returns ``SEND CANCELLED``.
    -  Please wait for at least one second before sending the next AT command.

AT+CIPTCPOPT
-------------------------------------------------------------
Function: Query/set the socket options.

Query command
^^^^^^^^^^^^^

**Function**

Query all five connection settings in ID order, one line per ID, in both single-connection and multiple-connection modes.

**Command**

::

    AT+CIPTCPOPT?

**Response**

.. container:: screenoutput

 .. code::

    +CIPTCPOPT:<link_id>,<so_linger>,<tcp_nodelay>,<so_sndtimeo>,<keepalive>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single TCP connection (AT+CIPMUX=0):
    AT+CIPTCPOPT=[<so_linger>],[<tcp_nodelay>],[<so_sndtimeo>],[<keepalive>]

    // Multiple TCP Connections (AT+CIPMUX=1):
    AT+CIPTCPOPT=<link ID>,[<so_linger>],[<tcp_nodelay>],[<so_sndtimeo>],[<keepalive>]

**Response**

.. container:: screenoutput

 .. code::

    OK

or

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

-  **<link_id>**: ID of the connection (0 ~ max). For multiple connections, if the value is max, it means all connections. By default, max is 5.
-  **<so_linger>**: configure the ``SO_LINGER`` options for the socket (refer to `SO_LINGER description <https://man7.org/linux/man-pages/man7/socket.7.html#SO_LINGER>`_). Unit: second. Default: -1.

   -  = -1: off
   -  = 0: on, linger time = 0
   -  > 0: on, linger time = <so_linger>

-  **<tcp_nodelay>**: configure the ``TCP_NODELAY`` option for the socket (refer to `TCP_NODELAY description <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_NODELAY>`_). Default: 0.

   -  0: disable TCP_NODELAY
   -  1: enable TCP_NODELAY

-  **<so_sndtimeo>**: configure the ``SO_SNDTIMEO`` option for socket (refer to `SO_SNDTIMEO description <https://man7.org/linux/man-pages/man7/socket.7.html#SO_SNDTIMEO>`_). Unit: millisecond. Default: 0.
-  **<keepalive>**: It configures the `SO_KEEPALIVE <https://man7.org/linux/man-pages/man7/socket.7.html#SO_KEEPALIVE>`__ option for socket. Unit: second.

   - Range: [0,7200].

     - 0: disable keep-alive function (default).
     - 1 ~ 7200: enable keep-alive function. `TCP_KEEPIDLE <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPIDLE>`_ value is **<keepalive>**, `TCP_KEEPINTVL <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPINTVL>`_ value is 1, and `TCP_KEEPCNT <https://man7.org/linux/man-pages/man7/tcp.7.html#TCP_KEEPCNT>`_ value is 3.

   - This setting is shared with ``<keep_alive>`` in AT+CIPSTART; the last explicit value takes effect. Omitted values retain the previous setting. TCP/SSL client profiles in AT+SAVETRANSLINK also share link 0's keep-alive setting.
     Setting a low keepalive value in low-power mode will result in increased power consumption.

.. note::

    -  Before configuring these socket options, make sure you fully understand the function of them and the possible impact after configuration.
    -  The SO_LINGER option isn't recommended to be set to a large value. For example, if you set SO_LINGER value to 60, then AT+CIPCLOSE command will block for 60 seconds if the device can't receive TCP FIN packet from the remote TCP peer due to network issues, so the device is unable to respond to any other AT commands. Therefore, it's recommended to keep the default value of the SO_LINGER option.
    -  The TCP_NODELAY option is used for situations with small throughput but high real-time requirements. If this option is enabled, LwIP will speed up TCP transmission, but in a poor network environment, the throughput will be reduced due to retransmission. Therefore, it's recommended to keep the default value of the TCP_NODELAY option.
    - SO_SNDTIMEO limits socket send waits. It does not limit serial input waits or an entire AT+CIPSENDL transfer and does not require disabling keep-alive. AT+SYSSTORE=1 saves socket options. Settings apply to existing and future TCP/SSL connections, including connections accepted by a server.
    -  The SO_KEEPALIVE option is used for actively and regularly detecting whether the connection is disconnected. It's generally recommended to configure this option when AT is used as a TCP server. After this option is configured, additional network bandwidth will be cost. Recommended value of SO_KEEPALIVE should be not less than 60 seconds. Setting a low keepalive value in low-power mode will result in increased power consumption.


AT+CIPCLOSE
-----------------------------------------------------------
Function: Close TCP/UDP/SSL connection.

Set command
^^^^^^^^^^^^^

**Function**

Close TCP/UDP/SSL connection in the multiple connections mode.

**Command**

::

    AT+CIPCLOSE=<link ID>

**Response**

.. container:: screenoutput

 .. code::

    <link ID>,CLOSED

    OK

Execute command
^^^^^^^^^^^^^^^^^

**Function**

Close TCP/UDP/SSL connection in the single connection mode.

::

    AT+CIPCLOSE

**Response**

.. container:: screenoutput

 .. code::

    CLOSED

    OK

**Parameters**

-  **<link ID>**: ID of the connection that you want to close. If you set it to 5, all connections will be closed.

**Notes**

- When a connection closes, single-connection mode reports ``CLOSED`` and multiple-connection mode reports
  ``<link_id>,CLOSED``.
- ``OK`` means that the specified connections have closed. When connection status reporting is enabled,
  the close events are reported before ``OK``.
- If waiting for closure times out, the command returns ``ERROR``. Submitted close requests continue to run.

AT+CIPCONNPERSIST
-----------------------------------------------------------------------
Function: Query/set TCP/SSL connection persistence.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPCONNPERSIST?

**Response**

.. container:: screenoutput

 .. code::

    +CIPCONNPERSIST:<persist_link>[,<persist_link>...]

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPCONNPERSIST=<persist_link>

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPCONNPERSIST=<link ID>,<persist_link>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<link ID>**: Connection ID, from 0 through 4. Multiple-connection mode configures one link; 5 does not select all links.
-  **<persist_link>**: Connection persistence. Default: 0.

   - 0: Actively close TCP/SSL connections when their network interface stops, disconnects, or loses the IP address used by the connection.
   - 1: Leave connection state handling to the protocol stack after those interface events.

.. note::

    - The query returns one value in single-connection mode or five values in connection-ID order in multiple-connection mode.
    - This setting does not control UDP or replace the passthrough reconnection mechanism configured by AT+CIPRECONNINTV.
    - Settings apply to the current runtime only. Persistence does not prevent remote closure or protocol-stack timeouts.


AT+CIPSEND
-----------------------------------------------------------------------------------------------------------------
Function: Send data in the normal transmission mode or Wi-Fi passthrough mode

Set command
^^^^^^^^^^^

**Function**

Set the data length to be sent in the normal transmission mode. The length range is [1,8192] bytes. For larger payloads, use AT+CIPSENDL.

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSEND=<length>

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSEND=<link ID>,<length>

    // Remote host and port can be set for UDP transmission:
    AT+CIPSEND=[<link ID>,]<length>[,<"remote host">,<remote port>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving serial data. You should enter the data, and when the data length reaches the ``<length>`` value, the transmission of data starts.

Invalid parameters or an unestablished connection return the following before accepting serial data:

.. container:: screenoutput

 .. code::

    ERROR

If the data has been successfully sent to the protocol stack (It doesn't mean that the data has been sent to the opposite end), the system returns:

.. container:: screenoutput

 .. code::

    Recv <length> bytes
    SEND OK

A socket send failure after accepting serial data returns:

.. container:: screenoutput

 .. code::

    SEND FAIL

Execute command
^^^^^^^^^^^^^^^

**Function**

Enter the Wi-Fi passthrough mode.

**Command**

::

    AT+CIPSEND

**Response**

.. container:: screenoutput

 .. code::

    OK
    >

or

.. container:: screenoutput

 .. code::

    ERROR

Enter the Wi-Fi passthrough mode. This command requires an established connection, AT+CIPMUX=0, AT+CIPMODE=1, and active receiving. For UDP passthrough, the UDP mode parameter of AT+CIPSTART must be 0.

**Parameters**

-  **<link ID>**: ID of the connection (0~4), for multiple connections.
-  **<length>**: data length. Range: [1,8192] bytes.
-  **<"remote host">**: IPv4 address, IPv6 address, or domain name of the remote host, for UDP transmission.
-  **<remote port>**: Remote port, from 1 through 65535. Set it together with the remote host.

.. note::

    - SO_SNDTIMEO in AT+CIPTCPOPT limits TCP/SSL socket send waits, excluding serial input waits and the total command duration.

AT+CIPSENDL
--------------------------------------------------------------------------------------------------
Function: Send long data in the normal transmission mode.

Set command
^^^^^^^^^^^

**Function**

In normal transmission mode, set the length of data to be sent, then transmit the data to the remote host. AT+CIPSEND accepts up to 8192 bytes per command. For longer transfers, use AT+CIPSENDL; its length range is listed below.

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSENDL=<length>

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSENDL=<link ID>,<length>

    // Remote host and port can be set for UDP transmission:
    AT+CIPSENDL=[<link ID>,]<length>[,<"remote host">,<remote port>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT enters the Data Mode and AT command port is ready to receive data. You can enter the data now. Once the port receives data, it will be pushed to underlying protocol stack and the transmission starts.

If the transmission starts, the system reports message according to AT+CIPSENDLCFG configuration:

.. container:: screenoutput

 .. code::

    +CIPSENDL:<had sent len>,<port recv len>

If the transmission is cancelled by +++ command, the system returns:

.. container:: screenoutput

 .. code::

    SEND CANCELLED

If not all the data has been sent out, the system finally returns:

.. container:: screenoutput

 .. code::

    SEND FAIL

If the data has been successfully sent to the protocol stack (It doesn't mean that the data has been sent to the opposite end), the system finally returns:

.. container:: screenoutput

 .. code::

    SEND OK

When the connection is disconnected, you can send +++ command to cancel the transmission, then the device will exit from the Data Mode, otherwise, the Data Mode won't end until the AT command port receives all the data of the specified ``<length>``.

**Parameters**

-  **<link ID>**: ID of the connection (0~4), for multiple connections.
-  **<length>**: data length. Range: [1, 2 :sup:`31` - 1] bytes.
-  **<\"remote host\">**: IPv4 address, IPv6 address, or domain name of the remote host. It can be set in UDP transmission.
-  **<remote port>**: remote port number. Range: [1,65535]. Set it together with the remote host.
-  **<had sent len>**: the length of data successfully sent to the underlying protocol stack.
-  **<port recv len>**: data length received by AT command port.

.. note::

    - This command requires normal transmission mode (``AT+CIPMODE=0``) and an established connection. For UDP, first establish the connection with AT+CIPSTART.
    - A final ``+CIPSENDL:<had sent len>,<port recv len>`` report gives the actual lengths before sending finishes, even when the total length is smaller than the report interval.
    - When fewer than three input bytes remain, ``+++`` is treated as normal data.
    - It's recommended to use UART flow control, because if the UART receives data at a faster rate than the network sends, data loss may occur.
    - SO_SNDTIMEO in AT+CIPTCPOPT limits TCP/SSL socket send waits, excluding serial input waits and the total command duration.

**Example**

::

    AT+CIPSENDL=15000
    OK
    >
    // Input exactly 15000 bytes
    ...
    +CIPSENDL:15000,15000
    SEND OK

AT+CIPSENDLCFG
------------------------------------------------------------------------------------------------------
Function: Set the configuration for the command AT+CIPSENDL.

Query command
^^^^^^^^^^^^^

**Function**

Query the configuration of AT+CIPSENDL

**Command**

::

    AT+CIPSENDLCFG?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSENDLCFG:<report size>,<transmit size>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the configuration of AT+CIPSENDL.

**Command**

::

    AT+CIPSENDLCFG=<report size>[,<transmit size>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<report size>**: report block size for AT+CIPSENDL. Default: 1024. Range: [100,2 :sup:`20`]. For example, set ``<report size>`` to 100, ``<had sent len>`` report sequence in the response of AT+CIPSENDL will be (100, 200, 300, 400, ...). The final ``<had sent len>`` report is always equal to the data length that had been sent out.
-  **<transmit size>**: transmit block size of AT+CIPSENDL. It specifies the size of the data block sent to the underlying protocol stack. Default: 2920. Range: [100,2920]. In the UART example, data is sent immediately in blocks of ``<transmit size>`` bytes when enough data has been received. Smaller amounts wait for 20 milliseconds by default. AT+TRANSINTVL configures the wait. Any final partial block is sent as soon as the requested total length arrives.

If ``<transmit size>`` is omitted, the current block size is retained. Any remaining data is sent immediately when the specified total length has been received.

.. note::

    - For devices with small throughput but high real-time requirements, it is recommended to set a smaller ``<transmit size>``. It is also recommended to set ``TCP_NODELAY`` by AT+CIPTCPOPT command.
    - For devices with large throughput, it is recommended to set a larger ``<transmit size>``.

Example
^^^^^^^^

- Progress is reported at each ``<report size>`` boundary, followed by the actual final length if it is not a multiple of the report interval.

::

    AT+CIPSENDLCFG=100,100

    AT+CIPSENDL=250

    >
    // Send 100 bytes
    +CIPSENDL:100,100
    // Send another 100 bytes
    +CIPSENDL:200,200
    // Send the last 50 bytes
    +CIPSENDL:250,250
    SEND OK

AT+CIPSENDEX
----------------------------------------------------------------------------------------------------
Function: Send data in the normal transmission mode in expanded ways.

Set command
^^^^^^^^^^^

**Function**

Set the data length to be sent in the normal transmission mode, or use ``\0`` (ASCII 0x5c, 0x30) to trigger data transmission before the specified length is reached. The length range is [1,8192] bytes.

The differences from AT+CIPSEND are as follows:

::

    //When we know the length of data to be transmitted
    AT+CIPSEND=20

    20 bytes

    //The length of data to be sent is unknown, just fill in a longer length arbitrarily.
    AT+CIPSENDEX=2000

    20 bytes
    \0       //Trigger transmission of the 20 bytes already received.

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSENDEX=<length>

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSENDEX=<link ID>,<length>

    // Remote host and port can be set for UDP transmission:
    AT+CIPSENDEX=[<link ID>,]<length>[,<"remote host">,<remote port>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready to receive data. Transmission starts when the data length after escape processing reaches ``<length>``, or when the terminator ``\0`` is received.

If the parameters are invalid or the connection has not been established, the system returns:

.. container:: screenoutput

 .. code::

    ERROR

If the data has been successfully sent to the protocol stack (It doesn't mean that the data has been sent to the opposite end), the system returns:

.. container:: screenoutput

 .. code::

    Recv <actual length> bytes
    SEND OK

If sending fails, the system returns:

.. container:: screenoutput

 .. code::

    SEND FAIL

**Parameters**

-  **<link ID>**: ID of the connection (0~4), for multiple connections.
-  **<length>**: data length after escape processing. Range: [1,8192] bytes.
-  **<\"remote host\">**: IPv4 address, IPv6 address, or domain name of the remote host. It can be set in UDP transmission.
-  **<remote port>**: remote port for UDP transmission. Range: [1,65535].
-  **<actual length>**: number of bytes actually sent, excluding the terminator. It can be less than ``<length>`` when transmission is triggered early.

.. note::

    - This command requires normal transmission mode (``AT+CIPMODE=0``) and an established connection. For UDP, first establish the connection with AT+CIPSTART.
    - Transmission starts when the required data length is reached or the terminator ``\0`` (ASCII 0x5c, 0x30) is received. After sending finishes, AT returns to command mode and waits for the next AT command.
    - If the data contains the ``\<any>``, it means that drop backslash symbol and only use ``<any>`` character.
    - When sending ``\0``, please use a backslash to escape it as ``\\0``.
    - SO_SNDTIMEO in AT+CIPTCPOPT limits TCP/SSL socket send waits, excluding serial input waits and the total command duration.

AT+CIPDINFO
------------------------------------------------------
Function: Set "+IPD" message mode.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPDINFO?

**Response**

.. container:: screenoutput

 .. code::

    +CIPDINFO:true

    OK

or

.. container:: screenoutput

 .. code::

    +CIPDINFO:false

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPDINFO=<mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**:

   -  0: omit the remote host and port from active "+IPD" and "+CIPRECVDATA" messages.
   -  1: include the remote host and port in active "+IPD" and "+CIPRECVDATA" messages.

Passive "+IPD" notifications contain only the link ID (when enabled) and length, regardless of this setting.

**Example**

::

    AT+CIPDINFO=1

AT+CIPMUX
----------------------------------------------------------------
Function: Enable/disable multiple connections.

Query command
^^^^^^^^^^^^^

**Function**

Query the connection type.

**Command**

::

    AT+CIPMUX?

**Response**

.. container:: screenoutput

 .. code::

    +CIPMUX:<mode>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the connection type.

**Command**

::

    AT+CIPMUX=<mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**: connection mode. Default: 0.

   -  0: single connection.
   -  1: multiple connections.

.. note::

    -  This mode can only be changed after all connections are disconnected.
    -  Set AT+CIPMODE=0 before enabling multiple connections.
    -  If you want to set the single connection mode when the TCP/SSL server is running, you should delete the server first. (AT+CIPSERVER=0).

**Example**

.. container:: screenoutput

 .. code::

    AT+CIPMUX=1


AT+CIPMODE
----------------------------------------------------------------
Function: Query/set the transmission mode.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPMODE?

**Response**

::

    +CIPMODE:<mode>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPMODE=<mode>

**Response**

::

    OK

**Parameters**

- **<mode>**: Transmission mode. Default: 0.

  - 0: Normal transmission mode. Received network data includes a +IPD header.
  - 1: Passthrough receiving mode. Received network data is output unchanged while the serial port still accepts AT commands. Execute AT+CIPSEND to start passthrough sending and receiving.

.. note::

    - This setting is not saved to flash. Use AT+SAVETRANSLINK to configure automatic connection and passthrough on power-up.
    - Passthrough receiving mode requires a single connection (AT+CIPMUX=0) and active receiving. It can be selected before establishing the connection.
    - Bluetooth LE cannot be used in network passthrough mode.
    - TCP and SSL client connections and UDP transmission are supported, including their IPv6 variants. For UDP, the remote host and port must remain fixed: the UDP mode parameter of AT+CIPSTART or AT+CIPSTARTEX must be 0.
    - The fixed-length forms of AT+CIPSEND, AT+CIPSENDL and AT+CIPSENDEX are unavailable in passthrough receiving mode. Execute AT+CIPSEND without parameters to start passthrough sending.
    - After +++ exits passthrough sending, passthrough receiving remains enabled. Send AT+CIPMODE=0 to restore normal transmission mode.

**Example**

::

    AT+CIPMUX=0
    AT+CIPMODE=1
    AT+CIPSTART="TCP","192.168.1.100",8080
    AT+CIPSEND

AT+CIPSERVER
--------------------------------------------------------------
Function: Delete/create a TCP/SSL Server.

Query command
^^^^^^^^^^^^^

**Function**

Query the TCP/SSL server status.

**Command**

::

    AT+CIPSERVER?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSERVER:<mode>[,<port>,<"type">,<CA enable>,<netif>]

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPSERVER=<mode>[,<param2>][,<"type">][,<CA enable>][,<netif>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**:

   -  0: delete a server.
   -  1: create a server.

-  **<param2>**: It means differently depending on the parameter ``<mode>``:

   - If ``<mode>`` is 1, ``<param2>`` represents the port number. Default: 333.
   - If ``<mode>`` is 0, ``<param2>`` represents whether the server closes all connections. Default: 0.

       - 0: shut down the server and keep existing connections.
       - 1: shut down the server and all connections accepted by it; outgoing client connections are preserved.

-  **<\"type\">**: server type: "TCP", "TCPv6", "SSL", or "SSLv6". Default: "TCP".

-  **<CA enable>**: Whether the SSL server verifies client certificates. Default: 0.

   - 0: do not verify client certificates.
   - 1: verify client certificates using the configured CA certificate. Incoming connections fail if no valid CA certificate is configured.

-  **<netif>**: Network interface on which the server listens. Default: 0.

   - 0: all network interfaces.
   - 1: Wi-Fi Station interface.
   - 2: Wi-Fi SoftAP interface.
   - 3: Ethernet interface.

.. note::

    -  A TCP/SSL server can only be created when multiple connections are activated (AT+CIPMUX=1).
    -  A server monitor will be created automatically when the server is created. Only one server can be created at most.
    -  When a client is connected to the server, it will take up one connection and be assigned an ID.
    -  Before creating an IPv6 server, set AT+CIPV6=1 and obtain an IPv6 address.
    -  The selected network interface must exist; otherwise, the command returns ERROR.
    -  Deletion accepts only ``<mode>`` and optional ``<param2>``.
    - Deletion returns ``OK`` after the listener and any requested connections have closed. With AT+SYSLOG=1, creation failures with a socket error code report ``+ERRNO:<errno>`` and ``ERROR``.

**Example**

::

    // To create a TCP server
    AT+CIPMUX=1
    AT+CIPSERVER=1,80

    // To create an SSL server
    AT+CIPMUX=1
    AT+CIPSERVER=1,443,"SSL",1

    // To delete an server and close all clients
    AT+CIPSERVER=0,1

AT+CIPSERVERMAXCONN
---------------------------------------------------------------------------------------------
Function: Query/set the maximum connections allowed by a server.

Query command
^^^^^^^^^^^^^

**Function**

Obtain the maximum number of clients allowed to connect to the TCP/SSL server.

**Command**

::

    AT+CIPSERVERMAXCONN?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSERVERMAXCONN:<num>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the maximum number of clients allowed to connect to the TCP/SSL server.

**Command**

::

    AT+CIPSERVERMAXCONN=<num>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<num>**: Maximum number of clients accepted by the TCP/SSL server, from 1 through 5. Default: 5.

.. note::

   -  You should call the command ``AT+CIPSERVERMAXCONN=<num>`` before creating a server.

**Example**

::

    AT+CIPMUX=1
    AT+CIPSERVERMAXCONN=2
    AT+CIPSERVER=1,80

AT+CIPSTO
-----------------------------------------------------------------------
Function: Query/set the local TCP/SSL server timeout.

Query command
^^^^^^^^^^^^^

**Function**

Query the local TCP/SSL server timeout.

**Command**

::

    AT+CIPSTO?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSTO:<time>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the local TCP/SSL server timeout.

**Command**

::

    AT+CIPSTO=<time>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<time>**: local TCP/SSL server timeout. Unit: second. Range: [0,7200]. Initial value: 0.

.. note::

    -  When a TCP/SSL client doesn't communicate with the server within the ``<time>`` value, the server will terminate this connection.
    -  A value of 0 disables the server idle timeout.
    -  Successful sending or receiving restarts the idle time for that connection. Activity on one connection does not extend the idle timeout of another.
    -  Changes apply to existing and new server connections. The idle duration is measured from the last communication. Connections created by AT+CIPSTART or AT+CIPSTARTEX are not affected.
    -  Setting this parameter while in low-power mode will lead to increased power draw.

**Example**

::

    AT+CIPMUX=1
    AT+CIPSTO=10
    AT+CIPSERVER=1,1001
    AT+CIPSTO?

    // Disable the idle timeout for existing and new server connections
    AT+CIPSTO=0

AT+SAVETRANSLINK
-----------------------------------------------------------------------
Function: Configure network passthrough on power-up.

Disable passthrough on power-up
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

**Command**

::

    AT+SAVETRANSLINK=0

**Response**

.. container:: screenoutput

 .. code::

    OK

.. note::

    - All modes share one boot profile. A new profile replaces the previous one. This command always writes nonvolatile storage, independently of AT+SYSSTORE, and takes effect after reboot.
    - Mode 0 clears the boot profile without closing an existing connection. First send +++ to leave current data mode; use AT+CIPMODE=0 when normal network receiving is also required.
    - Network modes require a usable network interface. For Wi-Fi station mode, save the connection settings and enable automatic connection on power-up.

For TCP/SSL client connections
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

**Command**

::

    AT+SAVETRANSLINK=1,<"remote host">,<remote port>[,<"type">][,<keep_alive>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<"remote host">**: IPv4 address, IPv6 address, or domain name of the remote host. Maximum: 64 bytes.
-  **<remote port>**: Stored remote port, from 0 through 65535. Use a valid nonzero port to establish a connection.
-  **<"type">**: TCP, TCPv6, SSL, or SSLv6. Default: TCP.
-  **<keep_alive>**: Keep-alive interval in seconds, from 0 through 7200. Set 0 to disable it. If omitted, use link 0's current AT+CIPTCPOPT keep-alive value.

.. note::

    - Setting keep-alive also updates link 0's AT+CIPTCPOPT setting. While a TCP/SSL client boot profile is enabled, later AT+CIPTCPOPT keep-alive changes for link 0 also update the saved profile.
    - The boot connection uses active receiving. SSL uses the client TLS configuration. IPv6 types require IPv6 firmware support and a usable IPv6 network.
    - No retry-count argument is supported. AT+CIPRECONNINTV configures the reconnection interval.

For UDP transmission
^^^^^^^^^^^^^^^^^^^^

**Command**

::

    AT+SAVETRANSLINK=1,<"remote host">,<remote port>,<"type">[,<local port>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<"remote host">**, **<remote port>**: As defined for TCP/SSL client mode.
-  **<"type">**: UDP or UDPv6; specify this explicitly.
-  **<local port>**: Local port, from 0 through 65535. Omit it or set 0 to select a port automatically.

For TCP/SSL server connections
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

**Command**

::

    AT+SAVETRANSLINK=3[,<port>][,<"type">][,<CA enable>][,<netif>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<port>**: Listening port. The stored range is 0 through 65535, with default 333. Use a valid nonzero listening port.
-  **<"type">**: TCP, TCPv6, SSL, or SSLv6. Default: TCP.
-  **<CA enable>**: SSL server verification of client certificates: 0 disables it and 1 enables it. Default: 0.
-  **<netif>**: Listening interface: 0 for all interfaces, 1 for Wi-Fi station, 2 for Wi-Fi softAP, and 3 for Ethernet. Default: 0.

.. note::

    - The boot server allows one passthrough connection. An SSL server requires configured server credentials and, when client verification is enabled, a CA certificate.
    - After +++, the server continues in normal mode with a maximum of one connection. Interface shutdown or disconnection closes the current connection and allows subsequent connections.

**Example**

::

    AT+SAVETRANSLINK=1,"192.168.6.110",1002,"TCP",60
    AT+SAVETRANSLINK=1,"192.168.6.110",1002,"UDP",1005
    AT+SAVETRANSLINK=3,1002,"TCP",0,1
    AT+SAVETRANSLINK=0

AT+CIPSNTPCFG
----------------------------------------------------------------------------
Function: Query/set the time zone and the SNTP server.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPSNTPCFG?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSNTPCFG:1,<timezone>,<"SNTP server1">[,<"SNTP server2">][,<"SNTP server3">]

    OK

When disabled, the server list is omitted:

.. container:: screenoutput

 .. code::

    +CIPSNTPCFG:0,<timezone>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPSNTPCFG=<enable>[,<timezone>][,<"SNTP server1">][,<"SNTP server2">][,<"SNTP server3">]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<enable>**: SNTP synchronization switch:

   -  1: Start SNTP synchronization.
   -  0: Stop SNTP synchronization.

-  **<timezone>**: Default: 0 when omitted. Two formats are supported:

   -  The first format range is [-12,14]. It marks most of the time zones by offset from Coordinated Universal Time (UTC) in **whole hours** (`UTC–12:00 <https://en.wikipedia.org/wiki/UTC%E2%88%9212:00>`__ to `UTC+14:00 <https://en.wikipedia.org/wiki/UTC%2B14:00>`_).
   -  The second format is ``UTC offset``. The ``UTC offset`` specifies the time value you must add to the UTC time to get a local time value. It has syntax like ``[+|-][hh]mm``. This is negative if the local time zone is on the west of the Prime Meridian and positive if it's on the east. The hour (hh) must be between -12 and 14, and the minute(mm) between 0 and 59. For example, if you want to set the timezone to New Zealand (Chatham Islands) which is in ``UTC+12:45``, you should set the parameter ``<timezone>`` to ``1245``. Please refer to `UTC offset wiki <https://en.wikipedia.org/wiki/Time_zone#List_of_UTC_offsets>`_ for more information.

-  **[<SNTP server1>]**: the first SNTP server.
-  **[<SNTP server2>]**: the second SNTP server.
-  **[<SNTP server3>]**: the third SNTP server.

.. note::

   -  Each setup without server arguments restores "cn.ntp.org.cn", "ntp.sjtu.edu.cn", and "us.pool.ntp.org". Server names are limited to 63 bytes. Settings apply to the current runtime only.
   -  ``OK`` confirms the configuration. The first successful synchronization after enabling SNTP reports ``+TIME_UPDATED``.
   -  The query reports only the whole-hour part of the offset. AT+CIPSNTPTIME? uses the full offset. Both ``+530`` and ``530`` select UTC+05:30 and return ``5`` in the query.

**Example**

::

    // Enable SNTP server, set timezone to New York of the United States (UTC–05:00)
    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"
    or
    AT+CIPSNTPCFG=1,-500,"0.pool.ntp.org","time.google.com"

    // Enable SNTP server, set timezone to New Zealand (Chatham Islands, UTC+12:45)
    AT+CIPSNTPCFG=1,1245,"0.pool.ntp.org","time.google.com"

AT+CIPSNTPTIME
-----------------------------------------------------
Function: Query the SNTP time.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPSNTPTIME?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSNTPTIME:<asctime style time>

    OK

.. note::

   -  The asctime style time is defined at `asctime man page <https://linux.die.net/man/3/asctime>`_.
   -  With configuration storage enabled, the firmware saves the synchronized UTC time and time zone and restores them at startup. It saves after the first synchronization, updates the saved time at most once per hour during subsequent synchronizations, and saves the current time before AT+RST. The next synchronization corrects any time elapsed while power was off.
   -  When the device enters Light-sleep or Deep-sleep mode and then wakes up, the system time may become inaccurate. It's recommended to resend the AT+CIPSNTPCFG command to obtain the new time from the NTP server.

**Example**

::

    AT+CWMODE=1
    AT+CWJAP="AP_TEST","1234567890"
    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"
    AT+CIPSNTPTIME?
    +CIPSNTPTIME:Tue Oct 19 17:47:56 2021

    OK

or

::

    AT+CWMODE=1
    AT+CWJAP="AP_TEST","1234567890"
    AT+CIPSNTPCFG=1,530
    AT+CIPSNTPTIME?
    +CIPSNTPTIME:Tue Oct 19 15:17:56 2021

    OK

AT+CIPSNTPINTV
----------------------------------------------------------------------------------
Function: Query/set the SNTP time synchronization interval.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPSNTPINTV?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSNTPINTV:<interval second>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPSNTPINTV=<interval second>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<interval second>**: the SNTP time synchronization interval. Unit: second. Range: [15,4294967]. Default: 300.

.. note::

    - Set the interval between NTP synchronization requests. Changing it while SNTP is running restarts synchronization. Settings apply to the current runtime only.

**Example**

::

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    OK

    // synchronize SNTP time every hour
    AT+CIPSNTPINTV=3600

    OK

AT+CIPRECONNINTV
--------------------------------------------------------------------------------------------------------------------------
Function: Query/set the TCP/UDP/SSL reconnection Interval for the Wi-Fi passthrough mode.

Query command
^^^^^^^^^^^^^

**Function**

Query the automatic connect interval for the Wi-Fi passthrough mode.

**Command**

::

    AT+CIPRECONNINTV?

**Response**

.. container:: screenoutput

 .. code::

    +CIPRECONNINTV:<interval>

    OK

Set command
^^^^^^^^^^^

**Function**

Set the automatic reconnecting interval when TCP/UDP/SSL transmission breaks in the Wi-Fi passthrough mode.

**Command**

::

    AT+CIPRECONNINTV=<interval>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<interval>**: the duration between automatic reconnections. Unit: 100 milliseconds. Default: 1. Range: [1,36000].

.. note::

   -  With configuration storage enabled, AT+SYSSTORE=1 saves the interval in nonvolatile storage.

**Example**

::

    AT+CIPRECONNINTV=10


AT+CIPRECVTYPE
-----------------------------------------------------------------------
Function: Query/set the socket receiving mode per connection.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPRECVTYPE?

**Response**

.. container:: screenoutput

 .. code::

    +CIPRECVTYPE:<link_id>,<mode>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPRECVTYPE=<mode>[,<data_len_report_mode>]

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPRECVTYPE=<link_id>,<mode>[,<data_len_report_mode>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<link_id>**: Connection ID, from 0 through 4; 5 selects all links in multiple-connection mode, including future connections. Queries return ID 0 in single-connection mode or one line per ID in multiple-connection mode.
-  **<mode>**: Receiving mode. Default: 0. It may be set before or after establishing a connection.

   - 0: Active receiving. Output a +IPD header and binary payload immediately. TCP and SSL frames carry up to 2920 payload bytes. Each UDP datagram is reported in one frame with up to 5760 payload bytes. Larger datagrams are discarded in full. There is no newline after the payload.
   - 1: Passive receiving. Keep data in the socket receive buffer until AT+CIPRECVDATA reads it.

-  **<data_len_report_mode>**: Length reporting for passive +IPD and +CIPRECVLEN messages. An omitted value selects 0.

   - 0: Report the total buffered length.
   - 1: For UDP, report the next datagram length. For TCP, report the first readable block supplied by the stack.

.. note::

    - Set this in AT command mode. Passthrough receiving requires active receiving and cannot switch to passive receiving.
    - Changing mode preserves unread data. Switching to active mode outputs it. AT+CIPDINFO controls whether active headers include the remote address and port.
    - Passive notifications are ``+IPD,<length>`` or ``+IPD,<link_id>,<length>``, terminated by CR-LF, without an address or payload. Each link suppresses repeated notifications until a read; remaining data then triggers another notification.
    - A full buffer applies TCP/SSL flow control; UDP may drop data. The SDK lwIP configuration controls the TCP window. The default socket receive buffer setting is 5760 bytes.
    - Data remains readable after a remote disconnect, followed by CLOSED after the final read. Explicit AT+CIPCLOSE or AT+CIPSERVER=0,1 discards unread data.
    - SSL reports available decrypted bytes first, otherwise the underlying socket length. This may differ from the readable plaintext length.
    - Settings apply to the current runtime only.

AT+CIPRECVMODE
--------------------------------------------------------------
Legacy global compatibility interface. New applications should use ``AT+CIPRECVTYPE``.

::

    AT+CIPRECVMODE?
    +CIPRECVMODE:<mode>
    OK

    AT+CIPRECVMODE=<mode>
    OK

The setting requires command mode and no established connections. Passive mode also requires ``AT+CIPMODE=0``.
A successful setting updates every link slot's receive mode and resets the length-report mode to 0.
The query returns the global receive-mode configuration; use ``AT+CIPRECVTYPE?`` to query each link's actual mode.
With configuration storage enabled, AT+SYSSTORE=1 saves the global receive mode.

AT+CIPRECVDATA
-----------------------------------------------------------------------
Function: Read socket data in passive receiving mode.

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPRECVDATA=<len>[,<keep_datagram_integrity>]

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPRECVDATA=<link_id>,<len>[,<keep_datagram_integrity>]

**Response**

.. container:: screenoutput

 .. code::

    +CIPRECVDATA:<actual_len>,<data>

    OK

With AT+CIPDINFO=1:

.. container:: screenoutput

 .. code::

    +CIPRECVDATA:<actual_len>,"<remote_ip>",<remote_port>,<data>

    OK

**Parameters**

-  **<link_id>**: Connection ID in multiple-connection mode, from 0 through 4.
-  **<len>**: Requested length, from 1 through 0x7fffffff. Return the actual length if less data is available.
-  **<keep_datagram_integrity>**: Datagram integrity flag. Default: 0.

   - 0: Read as much as possible up to <len>. UDP reads may combine datagrams and discard the excess of the last truncated datagram.
   - 1: Read one complete UDP datagram. If <len> is too small, return ERROR and retain the datagram. TCP uses the next readable block supplied by the stack; SSL reads available plaintext without preserving TLS record boundaries.

-  **<actual_len>**: Number of binary payload bytes returned.
-  **<data>**: Received data, which may contain NUL, commas, colons, and CR/LF.
-  **<remote_ip>**, **<remote_port>**: Actual sender address and port. Combined UDP reads identify the first datagram's sender.

.. note::

    - Passive receiving is required. Active mode, an invalid connection, or no available data returns ERROR.
    - The command allocates <len> plus space for the response header and result. Allocation failure returns ERROR without consuming data.
    - Read exactly <actual_len> payload bytes before parsing the result code; do not parse payloads by line.

AT+CIPRECVLEN
-----------------------------------------------------------------------
Function: Query readable data lengths in the socket receive buffers.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPRECVLEN?

**Response**

Single-connection mode:

.. container:: screenoutput

 .. code::

    +CIPRECVLEN:<data_len>

    OK

Multiple-connection mode returns five fields in connection-ID order:

.. container:: screenoutput

 .. code::

    +CIPRECVLEN:<data_len0>,<data_len1>,<data_len2>,<data_len3>,<data_len4>,

    OK

**Parameters**

-  **<data_len>**, **<data_len0>** through **<data_len4>**: Readable length in bytes. In multiple-connection mode, disconnected fields are empty and connected links with no data return 0. The multiple-connection response ends with a comma. In single-connection mode, no connection returns 0.

.. note::

    - The ``<data_len_report_mode>`` in AT+CIPRECVTYPE selects the length. Mode 0 reports the total. Mode 1 reports the next UDP datagram or the first readable TCP block supplied by the stack.
    - SSL lengths may differ from the readable plaintext length.

AT+PING
-----------------------------------------------------------------------
Function: Ping the remote host.

Set command
^^^^^^^^^^^

**Command**

::

    AT+PING=<"host">

**Response**

.. container:: screenoutput

 .. code::

    +PING:<time>

    OK

If name resolution fails or the ping times out:

.. container:: screenoutput

 .. code::

    +PING:TIMEOUT

    ERROR

**Parameters**

-  **<"host">**: Remote IPv4 address, IPv6 address, or domain name, up to 127 bytes.
-  **<time>**: Nonnegative ping response time in milliseconds.

.. note::

    - Each command sends one ICMP Echo request with a 64-byte payload with a 1000 ms response timeout. This timeout excludes DNS resolution time.
    - Domain names are resolved through DNS with IPv4 preferred. Enable AT+CIPV6=1 before using IPv6.
    - Only the host argument is supported; length, count, interval, and timeout arguments are not accepted.

**Example**

::

    AT+PING="192.168.1.1"
    AT+PING="www.google.com"
    AT+PING="240c::6666"

AT+CIPEVT
-----------------------------------------------
Function: Turn on or off the event message notification prefixed with +CIP.

Set command
^^^^^^^^^^^

**Function**

Turn on or off the event message notification prefixed with +CIP.

**Command**

::

    AT+CIPEVT=<enable>

**Response**

.. container:: screenoutput

 .. code::

    +CIPEVT

    OK

**Parameters**

- **<enable>**: Turn on or off the event message notification prefixed with +CIP.

   -  1: Enable printing of "+CIP" events.
   -  0: Disable printing of "+CIP" events.

Query command
^^^^^^^^^^^^^

**Function**

Query event message notifications with prefix +CIP.

**Command**

::

    AT+CIPEVT?

**Response**

.. container:: screenoutput

 .. code::

    +CIPEVT:<enable>

    OK


AT+CWEVT
-----------------------------------------------
Function: Turn on or off the event message notification prefixed with +CW.

Set command
^^^^^^^^^^^

**Function**

Turn on or off the event message notification prefixed with +CW.

**Command**

::

    AT+CWEVT=<enable>

**Response**

.. container:: screenoutput

 .. code::

    +CWEVT

    OK

**Parameters**

- **<enable>**: Turn on or off the event message notification prefixed with +CW.

   -  1: Enable printing of "+CW" events.
   -  0: Disable printing of "+CW" events.

Query command
^^^^^^^^^^^^^

**Function**

Query event message notifications with prefix +CW.

**Command**

::

    AT+CWEVT?

**Response**

.. container:: screenoutput

 .. code::

    +CWEVT:<enable>

    OK


AT+CIPSSLCCONF
-----------------------------------------------
Function: Query/set SSL clients.

Query command
^^^^^^^^^^^^^

**Function**

Query the configuration of each connection where the device runs as an SSL client.

**Command**

::

    AT+CIPSSLCCONF?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCCONF:<linkid>,<auth_mode>,<pki_number>,<ca_number>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCCONF=<auth_mode>[,<pki_number>][,<ca_number>]

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCCONF=<linkid>,<auth_mode>[,<pki_number>][,<ca_number>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<linkid>**: Connection ID (0~max), used for multiple connections. The default max is 5; setting max configures all connections. Queries return ID 0 in single connection mode and each ID in multiple connection mode.
- **<auth_mode>**:

    - 0: no authentication. In this case <pki_number> and <ca_number> aren't required.
    - 1: the client provides the client certificate for the server to verify.
    - 2: the client loads CA certificate to verify the server's certificate.
    - 3: mutual authentication.

- **<pki_number>**: Client certificate and private key index; defaults to 0 when omitted. Reads ``client_cert.<pki_number>`` from namespace ``client_cert`` and ``client_key.<pki_number>`` from namespace ``client_key``.
- **<ca_number>**: CA certificate index; defaults to 0 when omitted. Reads ``client_ca.<ca_number>`` from namespace ``client_ca``. Indices must be nonnegative integers and generated key names must not exceed 15 bytes.

**Example**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCCONF=3,0,0

    // No auth (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,0

    // Client auth (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,1,0

    // Server auth (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,2,,0

    // Both auth (AT+CIPMUX=1)
    AT+CIPSSLCCONF=0,3,0,0

    // Configure all connections (AT+CIPMUX=1)
    AT+CIPSSLCCONF=5,3,0,0


.. note::

    - If you want this configuration to take effect immediately, run this command before establishing an SSL connection.
    - Use ``AT+SYSMFG`` to update certificates in ``user_kv``, or preset this partition at build time. Selected credentials are loaded when connecting. Missing, incorrectly typed or invalid required credentials cause the connection to fail.
    - This command always saves configuration when firmware configuration storage is enabled. Filename settings saved by older firmware do not match the index format and must be configured again after upgrading.
    - With ``CONFIG_MBEDTLS_HAVE_TIME_DATE`` enabled, authentication modes 2 and 3 check the server certificate validity period. Use AT+CIPSNTPCFG to synchronize the clock before connecting.



AT+CIPSSLCCIPHER
-----------------------------------------------------------------------
Function: Query supported SSL client cipher suites and configure the suites offered by a connection.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPSSLCCIPHER?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCCIPHER:<idx>,<cipher_suite>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCCIPHER=<counts>[,<cipher_suite>...]

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCCIPHER=<link ID>,<counts>[,<cipher_suite>...]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<idx>**: Index of a supported cipher suite, starting at 0. Each suite is reported on a separate line.
-  **<link ID>**: Connection ID, from 0 through 4; 5 selects all links in multiple-connection mode.
-  **<counts>**: Number of following cipher-suite arguments; it must match the number supplied. Set 0 to clear the custom list and use default suites. The list is subject to the 256-byte AT command limit.
-  **<cipher_suite>**: A TLS cipher-suite identifier supported by this firmware, expressed in decimal or hexadecimal with a 0x prefix. Range: 1 through 65535.

.. note::

    - The query lists all suites supported by the firmware; it does not query a connection's selected list.
    - Configure this before establishing an SSL connection. Existing connections retain their negotiated suite. Settings apply to the current runtime only.


AT+CIPSSLCCN
-----------------------------------------------------------------------
Function: Query/set the name used by an SSL client to verify the server certificate.

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+CIPSSLCCN?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCCN:<link ID>,<"common name">

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCCN=<"common name">

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCCN=<link ID>,<"common name">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<link ID>**: Connection ID, from 0 through 4; 5 selects all links in multiple-connection mode. Queries return ID 0 in single-connection mode or one line per ID in multiple-connection mode.
-  **<"common name">**: Name used to verify the server certificate. An empty string clears the setting. The limit is 254 bytes, subject to the 256-byte AT command limit.

.. note::

    - Configure this before establishing an SSL connection. Server certificate verification requires authentication mode 2 or 3 in AT+CIPSSLCCONF and a valid CA certificate.
    - This name can differ from the SNI configured by AT+CIPSSLCSNI. When this name is empty, certificate name verification uses the configured SNI.
    - Settings apply to the current runtime only.


AT+CIPSSLSCONF
-----------------------------------------------
Function: Query/set SSL Server.

Query command
^^^^^^^^^^^^^

**Function**

Query the configuration where the device runs as an SSL server.

**Command**

::

    AT+CIPSSLSCONF?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLSCONF:<auth_mode>,"<cert_name>","<key_name>","<ca_name>"

    OK

Set command
^^^^^^^^^^^

**Command**

::

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLSCONF=<auth_mode>[,"<cert_name>"][,"<key_name>"][,"<ca_name>"]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<auth_mode>**:

    - 0: Clear the configured certificate, private key and CA paths.
    - 1: The server loads the CA certificate to verify the certificate provided by the client.
    - 2: The server provides its own certificate for the client to verify.
    - 3: mutual authentication.

- **<cert_name>**: The file name of the certificate.
- **<key_name>**: The file name of the private key.
- **<ca_name>**: The file name of the CA certificate used by the server to verify the client

**Example**

::

    AT+CIPMUX=1

    // Clear certificate configuration
    AT+CIPSSLSCONF=0

    // Configure the CA used to verify the client
    AT+CIPSSLSCONF=1,,,"ca_1.crt"

    // Configure the server certificate and key
    AT+CIPSSLSCONF=2,"server_1.crt","server_1.key"

    // Configure the server certificate, key and CA
    AT+CIPSSLSCONF=3,"server_1.crt","server_1.key","ca_1.crt"


.. note::

    - If you want this configuration to take effect immediately, run this command before starting the SSL server.
    - Set ``<CA enable>`` in AT+CIPSERVER or AT+SAVETRANSLINK to control client certificate verification.
    - With configuration storage enabled, AT+SYSSTORE=1 saves the certificate paths.
    - When downloading the AT firmware, it's necessary to download the littlefs file system, and the default file system is mounted to /lfs.
    - If you need to dynamically modify the certificate content, you can refer to the command `AT+FS`_ (commands related to file system operations).
    - With ``CONFIG_MBEDTLS_HAVE_TIME_DATE`` enabled, synchronize the clock before verifying client certificate validity periods.



AT+CIPSSLCSNI
-----------------------------------------------
Function: Query/set SSL Client Server Name Indication (SNI).

Query command
^^^^^^^^^^^^^

**Function**

Query the SNI configuration of each connection. Single connection mode returns ID 0; multiple connections mode returns all connection IDs. An empty string is returned when SNI is not configured.

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCSNI?

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCSNI?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCSNI:<link ID>,<"sni">

    OK


Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCSNI=<"sni">

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCSNI=<link ID>,<"sni">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<linkid>**: ID of the connection (0~max). The ID is 0 in single connection mode. For multiple connections, max applies the setting to all connections; max is 5 by default.
- **<"sni">**: Server Name Indication in ClientHello. An empty string clears it. The maximum is 254 bytes, subject to the 256-byte AT command limit. Certificate name verification also uses this name unless AT+CIPSSLCCN sets a separate name.


.. note::

    - If you want this configuration to take effect immediately, run this command before establishing an SSL connection.
    - AT+SYSSTORE=1 saves SNI; an empty string also deletes the stored value. SNI itself does not require a filesystem. Certificate verification requires the appropriate authentication mode and CA certificate.



AT+CIPSSLCALPN
-----------------------------------------------
Function: Query/set SSL Client Application Layer Protocol Negotiation (ALPN).

Query command
^^^^^^^^^^^^^

**Function**

Query the ALPN configuration of each connection where the device runs as an SSL client.

**Command**

::

    AT+CIPSSLCALPN?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCALPN:<link ID>[,<"alpn">...]

    OK


Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCALPN=<counts>[,<"alpn">...]

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCALPN=<link ID>,<counts>[,<"alpn">...]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<linkid>**: Connection ID, from 0 through 4; 5 configures all links in multiple-connection mode.
- **<counts>**: the number of ALPNs. Range: [0,5].

    - 0: clean the ALPN configuration.
    - [1,5]: set the ALPN configuration.

- **<"alpn">**: A string parameter showing the ALPN in ClientHello. The maximum length of alpn is limited by the command length.


.. note::

    - Configure this before establishing an SSL connection. An unconfigured link reports only ``+CIPSSLCALPN:<link ID>``. Settings apply to the current runtime only.



AT+CIPSSLCPSK
-----------------------------------------------
Function: Query/set SSL client pre-shared key (psk) in string format.

Query command
^^^^^^^^^^^^^

**Function**

Query the PSK configuration of each connection where the device runs as an SSL client.

**Command**

::

    AT+CIPSSLCPSK?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCPSK:<link ID>,<"psk">,<"hint">

    OK


Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCPSK=<"psk">,<"hint">

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCPSK=<link ID>,<"psk">,<"hint">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<linkid>**: Connection ID (0~max), used for multiple connections; max defaults to 5. Setting max configures all connections. Queries return ID 0 in single connection mode and all valid IDs in multiple connection mode.
- **<"psk">**: The pre-shared key in string format. Maximum length: 32. Please use `AT+CIPSSLCPSKHEX`_ command if your <"psk"> parameter contains \0 characters.
- **<"hint">**: The pre-shared key identity. Maximum length: 32.

**Example**

::

    // Single connection: (AT+CIPMUX=0), pre-shared key is "psk", pre-shared key identity is "myhint".
    AT+CIPSSLCPSK="psk","myhint"

    // Multiple connections: (AT+CIPMUX=1), configure connection 0.
    AT+CIPSSLCPSK=0,"psk","myhint"

    // Clear the PSK and identity in single-connection mode.
    AT+CIPSSLCPSK="",""


.. note::

    - If you want this configuration to take effect immediately, run this command before establishing an SSL connection.
    - Set both <"psk"> and <"hint"> to empty strings to clear the client PSK configuration.
    - A new connection uses PSK only when both fields are nonempty.


AT+CIPSSLCPSKHEX
-----------------------------------------------
Function: Query/set SSL client pre-shared key (psk) in hexadecimal format.

Query command
^^^^^^^^^^^^^

**Function**

Query the PSK configuration in hexadecimal format of each connection where the device runs as an SSL client.

**Command**

::

    AT+CIPSSLCPSKHEX?

**Response**

.. container:: screenoutput

 .. code::

    +CIPSSLCPSKHEX:<link ID>,<"psk">,<"hint">

    OK


Set command
^^^^^^^^^^^

**Command**

::

    // Single connection: (AT+CIPMUX=0)
    AT+CIPSSLCPSKHEX=<"psk">,<"hint">

    // Multiple connections: (AT+CIPMUX=1)
    AT+CIPSSLCPSKHEX=<link ID>,<"psk">,<"hint">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<linkid>**: Connection ID (0~max), used for multiple connections; max defaults to 5. Setting max configures all connections. Queries return ID 0 in single connection mode and all valid IDs in multiple connection mode.
- **<"psk">**: The pre-shared key in hexadecimal format. Maximum length: 64 hexadecimal characters (32 bytes). The character count must be even; ``00`` represents a zero byte.
- **<"hint">**: The pre-shared key identity. Maximum length: 32.


.. note::

    - Similar to `AT+CIPSSLCPSK`_, but the key accepts hexadecimal characters only. Encode a zero byte as ``00``; the literal string ``\0`` is not accepted.
    - Configure this before establishing an SSL connection. Settings apply to the current runtime only. String queries may truncate a binary key at a zero byte; use this command to query the complete hexadecimal value.
    - Set both <"psk"> and <"hint"> to empty strings to clear the client PSK configuration.
    - A new connection uses PSK only when both fields are nonempty.

**Example**

::

    // Single connection: (AT+CIPMUX=0), pre-shared key is "psk", pre-shared key identity is "myhint".
    AT+CIPSSLCPSKHEX="70736b","myhint"

    // Multiple connections: (AT+CIPMUX=1), pre-shared key is "psk", pre-shared key identity is "myhint".
    AT+CIPSSLCPSKHEX=0,"70736b","myhint"

    // Clear the PSK and identity in single-connection mode.
    AT+CIPSSLCPSKHEX="",""



AT+CIPSSLSPSK
-----------------------------------------------
Function: Query/Set SSL Server Pre-shared Key (PSK) in String Format.

Query command
^^^^^^^^^^^^^

**Function**

Query the PSK configuration of each connection where the device runs as an SSL server.

**Command**

::

    AT+CIPSSLSPSK?

**Response**

.. container:: screenoutput

 .. code:: text

    +CIPSSLSPSK:<"psk">,<"hint">

    OK


Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPSSLSPSK=<"psk">,<"hint">

**Response**

.. container:: screenoutput

 .. code:: text

    OK

Parameters
^^^^^^^^^^

- **<"psk">**: The pre-shared key in string format. The server buffer stores up to 31 bytes without truncation.
- **<"hint">**: The pre-shared key identity. The server buffer stores up to 31 bytes without truncation.


.. note::

    - If you want this configuration to take effect immediately, run this command before establishing an SSL server connection.


AT+CIPSSLSPSKHEX
-----------------------------------------------
Function: Query/Set SSL Server Pre-shared Key (PSK) in Hexadecimal Format.

Query command
^^^^^^^^^^^^^

**Function**

Query the PSK configuration in hexadecimal format where the device runs as an SSL server.

**Command**

::

    AT+CIPSSLSPSKHEX?

**Response**

.. container:: screenoutput

 .. code:: text

    +CIPSSLSPSKHEX:<"psk">,<"hint">

    OK


Set command
^^^^^^^^^^^

**Command**

::

    AT+CIPSSLSPSKHEX=<"psk">,<"hint">

**Response**

.. container:: screenoutput

 .. code:: text

    OK

Parameters
^^^^^^^^^^

- **<"psk">**: The pre-shared key in hexadecimal format. Use an even number of valid hex digits, up to 62 digits (31 bytes). The server stores the decoded key as a string, so keys containing a zero byte cannot be stored intact.
- **<"hint">**: The pre-shared key identity, up to 31 bytes.


.. note::

    - Configure the key and identity before accepting a new SSL connection.

Example
^^^^^^^^

::

    // PSK in hexadecimal format is "70736b" (equivalent to "psk" in ASCII), pre-shared key identity is "myhint".
    AT+CIPSSLSPSKHEX="70736b","myhint"


AT+IPERF
-----------------------------------------------
Function: Test throughput of the device in standalone mode.

Set command
^^^^^^^^^^^

**Command**

::

    AT+IPERF=<"direct">,<"type">[,<"ipaddr">][,<time>][,<port>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<"direct">**: iperf direction. "TX" starts a client and "RX" starts a listening server.
- **<"type">**: The type of connection, "TCP" or "UDP".
- **<"ipaddr">**: Target IP address, required for TX. In RX mode, leave this field empty if specifying a later parameter.
- **<time>**: Test duration in seconds. Default: 10.
- **<port>**: iperf port. Default: 5001.


**Example**

::

    AT+IPERF="RX","TCP"

    AT+IPERF="TX","TCP","192.168.1.2",1000

    AT+IPERF="TX","TCP","192.168.1.2",1000,5001


AT+IPERFSTOP
-----------------------------------------------
Function: Stop test throughput of the device.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+IPERFSTOP

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    AT+IPERF="TX","TCP","192.168.1.2",1000

    AT+IPERFSTOP


=================
HTTP AT commands
=================
.. table::
    :widths: 25,75
    :width: 100%
    :align: center

    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | Instruction             | Description                                                                                               |
    +=========================+===========================================================================================================+
    | `AT+HTTPCLIENT`_        | Send HTTP Client Request                                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPGETSIZE`_       | Get HTTP Resource Size                                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCGET`_          | Get HTTP Resource                                                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCPOST`_         | Post HTTP data of specified length                                                                        |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCPUT`_          | Put HTTP data of specified length                                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPURLCFG`_        | Set/Get long HTTP URL                                                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCHEAD`_         | Set or query global HTTP request headers                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCFG`_           | Set global HTTPS authentication by certificate index                                                      |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPCSNI`_          | Set or query HTTPS Server Name Indication                                                                 |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPSSLCFG`_        | Set/Get HTTPS certificate                                                                                 |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPRECVMODE`_      | Query/set socket receiving mode                                                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPRECVDATA`_      | Obtain HTTP data in passive receiving mode                                                                |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPRECVLEN`_       | Obtain HTTP data length in passive receiving mode                                                         |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+HTTPRECVBUF`_       | Query/set the HTTP receive buffer size                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+

HTTP AT command description
===========================

AT+HTTPCLIENT
---------------------------
Send HTTP Client Request.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCLIENT=<linkid>,<opt>,<content-type>,<"url">[,<"data">]
    AT+HTTPCLIENT=<opt>,[<content-type>],[<"url">],[<"host">],[<"path">],<transport_type>[,<"data">][,<"header">...]

**Response**

**With a link ID**

.. container:: screenoutput

 .. code::

    OK

    +HTTPCGET:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>


or

.. container:: screenoutput

 .. code::


    +HTTPCPOST:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>


or

.. container:: screenoutput

 .. code::


    +HTTPCPUT:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPCLIENT:<size>,<data>

    OK

A HEAD request returns the response headers. A failed request returns ``ERROR``.

**Parameters**

- **<linkid>**: The link ID of the HTTP client request. Range:[0, 2]

- **<opt>**: method of HTTP client request.

   - 1: HEAD
   - 2: GET
   - 3: POST
   - 4: PUT
   - 5: DELETE (available without a link ID)

- **<content-type>**: data type of HTTP client request.

   - 0: application/x-www-form-urlencoded
   - 1: application/json
   - 2: multipart/form-data
   - 3: text/xml

- **<url>**: HTTP/HTTPS URL.

- **<host>**, **<path>**: Server address and request path. These fields can be empty when a complete URL is provided.

- **<transport_type>**: 1 for HTTP or 2 for HTTPS. If the URL is present, its scheme takes precedence.

- **<data>**: POST request data. Required for POST without a link ID. Omit for other methods.

- **<header>**: HTTP request header in the form ``Name: value``.

- **<size>**: Number of bytes in the reported data.

- **<err_code>**: Failure reasons

   - 0: File successfully received
   - 1: Unknown error
   - 2: Connection to server failed
   - 3: Failed to resolve server hostname
   - 4: Connection unexpectedly closed by remote server
   - 5: Connection timed out (server didn't respond in time)
   - 6: Server responded with an error code
   - 7: Local memory ERROR
   - 8: Local abort
   - 9: Content length mismatch

.. note::

    - If the length of the entire command containing the URL exceeds 256 bytes, please use the AT+HTTPURLCFG command to preset the URL first and then set the <"url"> parameter of this command to "".

    - Without a link ID, leave the URL empty to use the supplied host and path. Leave all three fields empty to use the global URL set by AT+HTTPURLCFG.

    - Without a link ID, the Content-Type field can be empty. POST defaults to application/x-www-form-urlencoded.

    - The command doesn't support redirection. After getting the status code 301 (permanent redirection) or 302 (temporary redirection) from the server, AT won't automatically redirect to the new URL address. You can use some tools to get the actual URL, and then access it using this command.

    - If the length of the entire command containing the <"data"> exceeds 256 bytes, please use the AT+HTTPCPOST command.

    - In passive mode, requests with a link ID report data as +HTTPC:<linkid>,<size>.


**Example**

::

    // HEAD Request
    AT+HTTPCLIENT=0,1,0,"http://httpbin.org/get"

    // GET Request
    AT+HTTPCLIENT=0,2,0,"http://httpbin.org/get"

    // POST Request
    AT+HTTPCLIENT=0,3,0,"http://httpbin.org/post","field1=value1&field2=value2"

    // https HEAD Request
    AT+HTTPCLIENT=0,1,0,"https://httpbin.org/get"


AT+HTTPGETSIZE
---------------------------
Get HTTP resource size.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPGETSIZE=<linkid>,<"url">[,<timeout>]
    AT+HTTPGETSIZE=<"url">[,<tx_size>][,<rx_size>][,<timeout>]

**Response**

**With a link ID**

.. container:: screenoutput

 .. code::

    OK

    +HTTPGETSIZE:<linkid>,<size>

    +HTTPSTATUS:<linkid>,<err_code>

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPGETSIZE:<size>

    OK

**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<url>**: HTTP/HTTPS URL. It's a string parameter and should be enclosed with quotes.

- **<tx_size>**, **<rx_size>**: Maximum number of bytes processed at a time when sending and receiving. Range: [0,10240]. Default: 2048. Use 0 for the default.

- **<timeout>**: Network timeout. Unit: millisecond. Default: 5000. Range: [0,180000].

- **<size>**: HTTP resource size in bytes. Without a link ID, an unknown size or a chunked response returns 0.


.. note::

    - If the length of the entire command containing the URL exceeds 256 bytes, please use the AT+HTTPURLCFG command to preset the URL first and then set the <"url"> parameter of this command to "".

    - Without a link ID, the command uses GET. A timeout of 0 selects the default.


**Example**

::

    AT+HTTPGETSIZE=0,"https://www.google.com/images/branding/googlelogo/2x/googlelogo_color_92x30dp.png"

    OK

    // Response
    +HTTPGETSIZE:0,1575

    +HTTPSTATUS:0,0



AT+HTTPCGET
---------------------------
Get HTTP resource.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCGET=<linkid>,<"url">[,<timeout>]
    AT+HTTPCGET=<"url">[,<tx_size>][,<rx_size>][,<timeout>]

**Response**

**With a link ID**

.. container:: screenoutput

 .. code::

    OK

    +HTTPCGET:<linkid>,<size>,<data>

    +HTTPSTATUS:<linkid>,<err_code>

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPCGET:<size>,<data>

    OK

A failed request returns ``ERROR``.

**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<url>**: HTTP/HTTPS URL. It's a string parameter and should be enclosed with quotes.

- **<tx_size>**, **<rx_size>**: Maximum number of bytes processed at a time when sending and receiving. Range: [0,10240]. Default: 2048. Use 0 for the default.

- **<timeout>**: Network timeout. Unit: millisecond. Default: 5000. Range: [0,180000].

- **<size>**: Number of bytes in the reported data.


.. note::

    - If the length of the entire command containing the URL exceeds 256 bytes, please use the AT+HTTPURLCFG command to preset the URL first and then set the <"url"> parameter of this command to "".

    - Without a link ID, a timeout of 0 selects the default.

    - In passive mode, requests with a link ID report data as +HTTPC:<linkid>,<size>.

AT+HTTPCPOST
---------------------------
Post HTTP data of specified length.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCPOST=<linkid>,<"url">,<length>
    AT+HTTPCPOST=<"url">,<length>[,<header_count>[,<"header">...]]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter the data now. When the requirement of message length determined by the parameter <length> is met, the transmission starts.

If the transmission is successful, AT returns:


.. container:: screenoutput

 .. code::

    SEND OK

Otherwise, it returns:

.. container:: screenoutput

 .. code::

    SEND FAIL

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPCPOST:<size>,<data>

    SEND OK

**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<url>**: HTTP/HTTPS URL. It's a string parameter and should be enclosed with quotes.

- **<length>**: HTTP data length to POST. The maximum length is equal to the system allocable heap size.

- **<header_count>**: Number of supplied request headers. Default: 0.

- **<header>**: HTTP request header in the form ``Name: value``.

- **<size>**: Number of bytes in the reported data.

.. note::

    - If the length of the entire command containing the URL exceeds 256 bytes, please use the AT+HTTPURLCFG command to preset the URL first and then set the <"url"> parameter of this command to "".

    - The default type of content-type is application/x-www-form-urlencoded for this command.

    - In passive mode, requests with a link ID report data as +HTTPC:<linkid>,<size>.

    - For requests without a link ID, HTTP status codes of 400 or higher return ``ERROR``.


AT+HTTPCPUT
---------------------------
Put HTTP data of specified length.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCPUT=<linkid>,<"url">,<content_type>,<length>
    AT+HTTPCPUT=<"url">,<length>[,<header_count>[,<"header">...]]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter the data now. When the requirement of message length determined by the parameter <length> is met, the transmission starts.

If the transmission is successful, AT returns:


.. container:: screenoutput

 .. code::

    SEND OK

Otherwise, it returns:

.. container:: screenoutput

 .. code::

    SEND FAIL

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPCPUT:<size>,<data>

    SEND OK

**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<url>**: HTTP/HTTPS URL. It's a string parameter and should be enclosed with quotes.

- **<content_type>**: data type of HTTP client request.

   - 0: application/x-www-form-urlencoded
   - 1: application/json
   - 2: multipart/form-data
   - 3: text/xml

- **<length>**: HTTP data length to PUT. The maximum length is equal to the system allocable heap size.

- **<header_count>**: Number of supplied request headers. Default: 0.

- **<header>**: HTTP request header in the form ``Name: value``.

- **<size>**: Number of bytes in the reported data.

.. note::

    - If the length of the entire command containing the URL exceeds 256 bytes, please use the AT+HTTPURLCFG command to preset the URL first and then set the <"url"> parameter of this command to "".

    - Without a link ID, Content-Type defaults to application/x-www-form-urlencoded.

    - In passive mode, requests with a link ID report data as +HTTPC:<linkid>,<size>.

    - For requests without a link ID, HTTP status codes of 400 or higher return ``ERROR``.


AT+HTTPURLCFG
---------------------------
Set/Get long HTTP URL.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPURLCFG=<linkid>?
    AT+HTTPURLCFG?

**Response**

**With a link ID**

.. container:: screenoutput

 .. code::

    +HTTPURLCFG:<linkid>,<url length>,<url>

    OK

**Without a link ID**

.. container:: screenoutput

 .. code::

    +HTTPURLCFG:<url length>,<url>

    OK

If no global URL is set, the command returns only ``OK``.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPURLCFG=<linkid>,<url length>
    AT+HTTPURLCFG=<url length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After ``>``, send the specified number of URL bytes without a line ending.

**Successful setting with a link ID**

.. container:: screenoutput

 .. code::

    SEND OK

**Failed setting with a link ID**

.. container:: screenoutput

 .. code::

    SEND FAIL

Without a link ID, the command returns ``SET OK`` on success or ``ERROR`` on failure.


**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<url length>**: HTTP URL length. Unit: byte.

   - 0: clear the corresponding HTTP URL configuration and return ``OK`` immediately.

   - [8,8192]: set the HTTP URL configuration.


- **<url>**: HTTP/HTTPS URL data.

.. note::

    - Without a link ID, the command sets the global URL. To use the global URL, leave the request URL empty. For AT+HTTPCLIENT, also leave the host and path empty.

AT+HTTPCHEAD
------------
Set/get global HTTP request headers.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCHEAD?

**Response**

.. container:: screenoutput

 .. code::

    +HTTPCHEAD:<index>,"<header>"

    OK

If no global headers are set, the command returns only ``OK``.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCHEAD=<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After ``>``, send one header of the specified length without a line ending. The command returns ``OK`` on success or ``ERROR`` on failure.

**Parameters**

- **<length>**: Header length in bytes. Range: [0,65534]. Use 0 to clear all global request headers and return ``OK`` immediately.
- **<index>**: Header index, starting at 0.
- **<header>**: HTTP request header in the form ``Name: value``.

.. note::

    - Setting a header replaces an existing entry with the same name and letter case.
    - HTTP and HTTPS requests use the global value for matching header names. Matching is case insensitive. The last matching entry in the query result takes precedence.
    - Fixed length requests do not support custom ``Content-Length`` or ``Transfer-Encoding`` headers.

AT+HTTPCFG
----------
Set global HTTPS certificate authentication.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCFG=0
    AT+HTTPCFG=<auth_mode>,<pki_number>,<ca_number>

**Response**

.. container:: screenoutput

 .. code::

    OK

If a required credential is missing, the command reports ``NO CERT FOUND``, ``NO PRVT_KEY FOUND``, or ``NO CA FOUND``, followed by ``ERROR``.

**Parameters**

- **<auth_mode>**: Authentication mode.

   - 0: No certificate authentication. Specify only the mode.
   - 1: Use a client certificate and private key.
   - 2: Use a CA certificate to verify the server certificate.
   - 3: Use a client certificate, private key, and CA certificate.

- **<pki_number>**: Client certificate and private key index. Use 0 in mode 2.
- **<ca_number>**: CA certificate index. Use 0 in mode 1.

.. note::

    - This command requires HTTPS support.
    - Use `AT+SYSMFG`_ to store credentials as binary values (type 8).

      - Client certificate in namespace ``https_cert``, key ``https_cert.<pki_number>``.
      - Client private key in namespace ``https_key``, key ``https_key.<pki_number>``.
      - CA certificate in namespace ``https_ca``, key ``https_ca.<ca_number>``.

    - Modes 2 and 3 allow the connection to continue if server certificate verification fails.
    - The setting applies until restart. `AT+HTTPSSLCFG`_ overrides the setting for the specified link. Setting AT+HTTPCFG again updates authentication for all links.

AT+HTTPCSNI
-----------
Set/get HTTPS Server Name Indication (SNI).

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCSNI?

**Response**

.. container:: screenoutput

 .. code::

    +HTTPCSNI:"<server_name>"

    OK

If no server name is set, the command returns only ``OK``.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPCSNI=<"server_name">

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<server_name>**: Server name sent in the TLS handshake for subsequent HTTPS requests. Use an empty string to clear it.

.. note::

    - This command requires HTTPS support.

AT+HTTPSSLCFG
---------------------------
Set/Get HTTPS certificate.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPSSLCFG=0?

**Response**

.. container:: screenoutput

 .. code::

    +HTTPSSLCFG:<linkid>,<scheme>,[<"cert_file">][,<"key_file">][,<"ca_file">]

    OK

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPSSLCFG=<linkid>,<scheme>,[<"cert_file">][,<"key_file">][,<"ca_file">]

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

- **<scheme>**:

   - 0: HTTPS no certificate verify.
   - 1: HTTPS verify server certificate.
   - 2: HTTPS provide client certificate.
   - 3: HTTPS verify server certificate and provide client certificate.

- **<"cert_file">**: The file name of the certificate.

- **<"key_file">**: The file name of the private key.

- **<"ca_file">**: The file name of CA used by the client to verify the server.


AT+HTTPRECVMODE
--------------------------------------------------------------------------------------------------------------------------
Function: Query/set HTTP receiving mode.

Query command
^^^^^^^^^^^^^

**Function**

Query the HTTP receiving mode.

**Command**

::

    AT+HTTPRECVMODE?

**Response**

.. container:: screenoutput

 .. code::

    +HTTPRECVMODE:<mode>

    OK

Set command
^^^^^^^^^^^

**Command**

::

    AT+HTTPRECVMODE=<mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**: the receive mode of HTTP data. Default: 0.

    - 0: active mode. The AT firmware will send all the received HTTP data instantly to the host MCU with the header “+HTTPC”.

    - 1: passive mode. The AT firmware will keep the received HTTP data in an internal buffer (HTTP receive buffer), and wait for the host MCU to read. If the buffer is full, the socket transmission will be blocked.

.. note::

   -  This parameter applies to all linkids.

   -  <len> is the total length of socket data in the buffer.

   -  You should read data by running AT+HTTPRECVDATA once there is a +HTTPC reported. Otherwise, the next +HTTPC won't be reported to the host MCU until the previous +HTTPC has been read.

   -  When the connection is disconnected, the cache is still saved.


**Example**

::

    AT+HTTPRECVMODE=1


AT+HTTPRECVBUF
----------------------------------------------------------------------------------------
Function: Query/set the HTTP receive buffer size.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPRECVBUF=<size>


**Response**

.. container:: screenoutput

 .. code::

    +HTTPRECVBUF

    OK

**Parameters**

-  **<size>**: Set the size of the buffer, unit bytes.


Quert Command
^^^^^^^^^^^^^^^

**Command**

::

    AT+HTTPRECVBUF?

**Response**

Return the buffer size, with default buffer size being 15360 (This value won't occupy the heap memory of the system).

.. container:: screenoutput

 .. code::

    +HTTPRECVBUF:<size>

    OK


.. note::

   -  The theoretical upper limit for this value is the size of the lwip heap.


AT+HTTPRECVDATA
--------------------------------------------------------------------------------------------------------------------------
Obtain HTTP data in passive receiving mode.

Set command
^^^^^^^^^^^

**Command**

::

    AT+HTTPRECVDATA=<linkid>,<len>

**Response**

.. container:: screenoutput

 .. code::

    +HTTPRECVDATA:<actual_len>,<data>

    OK

**Parameters**

- **<linkid>**: The link ID of the HTTP client request.

-  **<mode>**: the receive mode of socket data. Default: 0.

-  **<len>**: the max value is 0x7fffffff. If the actual length of the received data is less than len, the actual length will be returned.

-  **<actual_len>**: length of the data you actually obtain.

-  **<data>**: the data you want to obtain.

**Example**

::

    AT+HTTPRECVMODE=1

    // For example, if host MCU gets a message of receiving 100-byte data in connection with No.0,
    // the message will be "+HTTPC:0,100".
    // Then you can read those 100-byte data by using the command below.
    AT+HTTPRECVDATA=0,100


AT+HTTPRECVLEN
--------------------------------------------------------------------------------------------------------------------------
Function: Obtain HTTP data length in passive receiving mode.

Query command
^^^^^^^^^^^^^

**Function**

Query the length of the entire data buffered for the connection.

**Command**

::

    AT+HTTPRECVLEN=0?

**Response**

.. container:: screenoutput

 .. code::


    +HTTPRECVLEN:<linkid>,<data length of link>

    OK

**Example**

::

    AT+HTTPRECVLEN=0?

    +HTTPRECVLEN:0,100

    OK

=================
MQTT AT commands
=================
.. table::
    :widths: 25,75
    :width: 100%
    :align: center

    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | Instruction             | Description                                                                                               |
    +=========================+===========================================================================================================+
    | `AT+MQTTUSERCFG`_       | Get/set MQTT user configuration                                                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTLONGCLIENTID`_  | Set a long MQTT client ID                                                                                 |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTLONGUSERNAME`_  | Set a long MQTT username                                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTLONGPASSWORD`_  | Set a long MQTT password                                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTCLIENTID`_      | Get/set MQTT client ID                                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTUSERNAME`_      | Get/set MQTT username                                                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTPASSWORD`_      | Get/set MQTT password                                                                                     |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTCONNCFG`_       | Get/set configuration of MQTT connection                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTALPN`_          | Get/set MQTT Application Layer Protocol Negotiation (ALPN)                                                |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTSNI`_           | Get/set MQTT Server Name Indication (SNI)                                                                 |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTCONN`_          | Connect to MQTT Brokers                                                                                   |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTPUB`_           | Publish MQTT Messages in string                                                                           |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTPUBRAW`_        | Publish long MQTT messages                                                                                |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTSUB`_           | Subscribe to MQTT topics                                                                                  |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTUNSUB`_         | Unsubscribe from MQTT topics                                                                              |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+
    | `AT+MQTTCLEAN`_         | Close MQTT connections                                                                                    |
    +-------------------------+-----------------------------------------------------------------------------------------------------------+


MQTT AT command description
===========================


AT+MQTTUSERCFG
--------------------------------
Get/set MQTT user configuration.

Query command
^^^^^^^^^^^^^^^

Query MQTT user configuration.

**Command**

::

    AT+MQTTUSERCFG?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTUSERCFG:<LinkID>,<scheme>,<"client_id">,<"username">,<"password">,<"cert_file">,<"key_file">,<"ca_file">

    OK


Set command
^^^^^^^^^^^^^^^

Set MQTT user configuration.

**Command**

::

    AT+MQTTUSERCFG=<LinkID>,<scheme>,<"client_id">,<"username">,<"password">,<cert_key_ID>,<CA_ID>,<"path">
    AT+MQTTUSERCFG=<LinkID>,<scheme>,<"client_id">[,<"username">][,<"password">][,<"cert_file">][,<"key_file">][,<"ca_file">]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<LinkID>**: currently only supports link ID 0.

- **<scheme>**: Transport scheme when using certificate indices.

   - 1: MQTT over TCP.
   - 2: MQTT over TLS without certificate verification.
   - 3: MQTT over TLS with server certificate verification.
   - 4: MQTT over TLS with a client certificate.
   - 5: MQTT over TLS with server certificate verification and a client certificate.
   - 6: MQTT over WebSocket (WS).
   - 7: MQTT over secure WebSocket (WSS) without certificate verification.
   - 8: MQTT over WSS with server certificate verification.
   - 9: MQTT over WSS with a client certificate.
   - 10: MQTT over WSS with server certificate verification and a client certificate.

  When using certificate file names, schemes 0 to 4 correspond to schemes 1 to 5 above.

- **<client_id>**: MQTT client ID. Maximum length is 256 bytes with certificate indices or 23 bytes with certificate file names.

- **<username>**, **<password>**: MQTT username and password. Maximum length is 64 bytes each with certificate indices or 128 bytes each with certificate file names. When using indices, pass empty strings for unused credentials.

- **<cert_key_ID>**: Client certificate and private key index. Only 0 is supported.

- **<CA_ID>**: CA certificate index. Only 0 is supported.

- **<path>**: WebSocket resource path, up to 32 bytes. Use an empty string for TCP or TLS.

- **<cert_file>**: Client certificate file name.

- **<key_file>**: Client private key file name.

- **<ca_file>**: CA certificate file name.

.. note::

    - The length of the entire AT command should be less than 256 bytes.

    - When using certificate indices, store credentials as binary values (type 8) with `AT+SYSMFG`_.

      - Client certificate in namespace ``mqtt_cert``, key ``mqtt_cert`` or ``mqtt_cert.0``.
      - Client private key in namespace ``mqtt_key``, key ``mqtt_key`` or ``mqtt_key.0``.
      - CA certificate in namespace ``mqtt_ca``, key ``mqtt_ca`` or ``mqtt_ca.0``.

    - For server certificate verification, set the device clock before connecting.

    - Schemes 6 to 10 are reserved. AT+MQTTCONN returns ``ERROR`` for these schemes.


AT+MQTTLONGCLIENTID
-------------------
Set a long MQTT client ID.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+MQTTLONGCLIENTID=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After ``>``, send the specified number of client ID bytes without a line ending. AT returns ``OK`` when the setting is complete.

**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<length>**: Client ID length in bytes. Range: [1,1024].

.. note::

    - Send this command after AT+MQTTUSERCFG succeeds and before AT+MQTTCONNCFG or AT+MQTTCONN.


AT+MQTTLONGUSERNAME
-------------------
Set a long MQTT username.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+MQTTLONGUSERNAME=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After ``>``, send the specified number of username bytes without a line ending. AT returns ``OK`` when the setting is complete.

**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<length>**: Username length in bytes. Range: [1,1024].

.. note::

    - Send this command after AT+MQTTUSERCFG succeeds and before AT+MQTTCONNCFG or AT+MQTTCONN.


AT+MQTTLONGPASSWORD
-------------------
Set a long MQTT password.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+MQTTLONGPASSWORD=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After ``>``, send the specified number of password bytes without a line ending. AT returns ``OK`` when the setting is complete.

**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<length>**: Password length in bytes. Range: [1,1024].

.. note::

    - Send this command after AT+MQTTUSERCFG succeeds and before AT+MQTTCONNCFG or AT+MQTTCONN.


AT+MQTTCLIENTID
-----------------------
Get/set MQTT client ID.

Query command
^^^^^^^^^^^^^^^

Query MQTT client ID.

**Command**

::

    AT+MQTTCLIENTID?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTCLIENTID:<LinkID>,<"client_id">

    OK

.. note::

    - The maximum length of the Query command doesn't exceed 128 bytes (limited to AT length).


Set command
^^^^^^^^^^^^^^^

Set MQTT client ID.

**Command**

::

    AT+MQTTCLIENTID=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving MQTT Client ID. You should enter the Client ID, and when the Client ID length reaches the <length> value, the system returns:

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: currently only supports link ID 0.

- **<length>**: MQTT client ID length. Range: [1,23].

.. note::

    - The command AT+MQTTUSERCFG can also set MQTT client ID. The differences between the two commands include:

        - You can use AT+MQTTLONGCLIENTID to set a relatively long client ID since there is a limitation on the length of the AT+MQTTUSERCFG command.

        - You should set AT+MQTTLONGCLIENTID after setting the AT+MQTTUSERCFG command.




AT+MQTTUSERNAME
-----------------------
Get/set MQTT username.

Query command
^^^^^^^^^^^^^^^

Query MQTT username.

**Command**

::

    AT+MQTTUSERNAME?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTUSERNAME:<LinkID>,<"user_name">

    OK

.. note::

    - The maximum length of the Query command doesn't exceed 128 bytes (limited to AT length).

Set command
^^^^^^^^^^^^^^^

Set MQTT username.

**Command**

::

    AT+MQTTUSERNAME=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving MQTT username. You should enter the MQTT username, and when the MQTT username length reaches the <length> value, the system returns:

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: currently only supports link ID 0.

- **<length>**: MQTT username length. Range: [1,128].

.. note::

    - The command AT+MQTTUSERCFG can also set MQTT username. The differences between the two commands include:

        - You can use AT+MQTTLONGUSERNAME to set a relatively long username since there is a limitation on the length of the AT+MQTTUSERCFG command.

        - You should set AT+MQTTLONGUSERNAME after setting the command AT+MQTTUSERCFG.


AT+MQTTPASSWORD
-----------------------
Get/set MQTT password.

Query command
^^^^^^^^^^^^^^^

Query MQTT password.

**Command**

::

    AT+MQTTPASSWORD?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTPASSWORD:<LinkID>,<"password">

    OK

.. note::

    - The maximum length of the Query command doesn't exceed 128 bytes (limited to AT length).

Set command
^^^^^^^^^^^^^^^

Set MQTT password.

**Command**

::

    AT+MQTTPASSWORD=<LinkID>,<length>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

This response indicates that AT is ready for receiving MQTT password. You should enter the MQTT password, and when the MQTT password length reaches the <length> value, the system returns:

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: currently only supports link ID 0.

- **<length>**: MQTT password length. Range: [1,128].

.. note::

    - The command AT+MQTTUSERCFG can also set MQTT password. The differences between the two commands include:

        - You can use AT+MQTTLONGPASSWORD to set a relatively long password since there is a limitation on the length of the AT+MQTTUSERCFG command.

        - You should set AT+MQTTLONGPASSWORD after setting the command AT+MQTTUSERCFG.


AT+MQTTCONNCFG
-----------------------------------------
Get/set configuration of MQTT connection.

Query command
^^^^^^^^^^^^^^^

Query configuration of MQTT connection.

**Command**

::

    AT+MQTTCONNCFG?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTCONNCFG:<LinkID>,<keepalive>,<disable_clean_session>,<"lwt_topic">,<"lwt_msg">,<lwt_qos>,<lwt_retain>

    OK


Set command
^^^^^^^^^^^^^^^

Set configuration of MQTT Connection.

**Command**

::

    AT+MQTTCONNCFG=<LinkID>,<keepalive>,<disable_clean_session>,<"lwt_topic">,<"lwt_msg">,<lwt_qos>,<lwt_retain>

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: currently only supports link ID 0.

- **<keepalive>**: timeout of MQTT ping. Unit: second. Range [0,7200]. The default value is 0, which will be force-changed to 120 s.

- **<disable_clean_session>**: set MQTT clean session. For more details about this parameter, please refer to the section Clean Session in MQTT Version 3.1.1.

   - 0: enable clean session.
   - 1: disable clean session.

- **<lwt_topic>**: LWT (Last Will and Testament) message topic. Maximum length: 128 bytes.

- **<lwt_msg>**: LWT message. Maximum length: 128 bytes.

- **<lwt_qos>**: LWT QoS, which can be set to 0, 1, or 2. Default: 0.

- **<lwt_retain>**: LWT retain, which can be set to 0 or 1. Default: 0.


AT+MQTTALPN
-----------------------------------------------------------
Get/set MQTT Application Layer Protocol Negotiation (ALPN).

Query command
^^^^^^^^^^^^^^^

Query MQTT Application Layer Protocol Negotiation (ALPN).

**Command**

::

    AT+MQTTALPN?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTALPN:<LinkID>[,<"alpn">][,<"alpn">][,<"alpn">]

    OK


Set command
^^^^^^^^^^^^^^^

Set MQTT Application Layer Protocol Negotiation (ALPN).

**Command**

::

    AT+MQTTALPN=<LinkID>,<alpn_counts>[,<"alpn">...]

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<alpn_counts>**: Number of ALPN strings, from 0 to 5. It must match the number of strings supplied.

   - 0: clean the MQTT ALPN configuration.
   - [1,5]: set the MQTT ALPN configuration.

- **<"alpn">**: You can send more than one ALPN in ClientHello to the server.

.. note::

    - The length of the entire AT command should be less than 256 bytes.

    - The MQTT client uses ALPN during the TLS handshake.

    - Set ``AT+MQTTALPN`` after ``AT+MQTTUSERCFG`` succeeds and before running ``AT+MQTTCONNCFG`` or ``AT+MQTTCONN``.

    - A successful ``AT+MQTTCLEAN`` clears the ALPN configuration.


**Example**

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTSNI=0,"server.local"

    AT+MQTTALPN=0,2,"mqtt-ca.cn","mqtt-ca.us"

    AT+MQTTCONN=0,"192.168.31.112",8883,1



AT+MQTTSNI
-------------------------------------------
Get/set MQTT Server Name Indication (SNI).

Query command
^^^^^^^^^^^^^^^

Query MQTT Server Name Indication (SNI).

**Command**

::

    AT+MQTTSNI?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTSNI:<LinkID>,<"sni">

    OK


Set command
^^^^^^^^^^^^^^^

Set MQTT Server Name Indication (SNI).

**Command**

::

    AT+MQTTSNI=<LinkID>,<"sni">

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<"sni">**: MQTT Server Name Indication. You can send it in ClientHello to the server.

.. note::

    - The length of the entire AT command should be less than 256 bytes.

    - MQTT SNI takes effect during the TLS handshake.

    - Set ``AT+MQTTSNI`` after ``AT+MQTTUSERCFG`` and before ``AT+MQTTCONNCFG`` or ``AT+MQTTCONN``.


**Example**

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTSNI=0,"my_specific_prefix.iot.my_aws_region.amazonaws.com"

    AT+MQTTCONN=0,"192.168.31.112",8883,1



AT+MQTTCONN
------------------------
Connect to MQTT Brokers.

Query command
^^^^^^^^^^^^^^^

Query MQTT Brokers that have already been connected.

**Command**

::

    AT+MQTTCONN?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTCONN:<LinkID>,<state>,<scheme>,<"host">,<"port">,<"path">,<reconnect>

    OK


Set command
^^^^^^^^^^^^^^^

Connect to MQTT Brokers.

**Command**

::

    AT+MQTTCONN=<LinkID>,<"host">,<port>,<reconnect>[,<timeout_ms>]

**Response**

.. container:: screenoutput

 .. code::

    +MQTTCONNECTED:<LinkID>,<scheme>,<"host">,<"port">,<"path">,<reconnect>

    OK

.. container:: screenoutput

 .. code::


    +MQTTDISCONNECTED:<LinkID>


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<"host">**: MQTT broker domain. Maximum length: 128 bytes.

- **<port>**: MQTT broker port. Maximum: port 65535.

- **<timeout_ms>**: Connection timeout in milliseconds. Range: [3000,60000]. Default: 15000.

- **<reconnect>**:

    - 0: MQTT won't reconnect automatically. If MQTT connection established and then disconnected, you can't use this command to reestablish MQTT connection. Please send AT+MQTTCLEAN=0 command to clean MQTT connection first, reconfigure the connection parameters, and then establish a new MQTT connection.
    - 1: MQTT will reconnect automatically. It takes more resources.

- **<state>**:

    - 0: MQTT uninitialized.
    - 1: already set AT+MQTTUSERCFG.
    - 2: already set AT+MQTTCONNCFG.
    - 3: connection disconnected.
    - 4: connection established.
    - 5: connected, but did not subscribe to any topic.
    - 6: connected, and subscribed to MQTT topics.

- **<scheme>**: Transport scheme defined for certificate indices in `AT+MQTTUSERCFG`_. Range: [1,10]. State 0 reports scheme 0.

- **<path>**: The path set by AT+MQTTUSERCFG. The query returns empty host, port, and path fields before connection.

.. note::

    - If a connection fails and the query reports state 2, use the current configuration to retry.

    - With AT+SYSLOG=1, a connection timeout reports ``ERR CODE:0x010a6057`` followed by ``ERROR``.

    - With AT+SYSLOG=1, the module can report ``+MQTTERR`` on a transport error or a rejected client ID.

      .. container:: screenoutput

       .. code::

          +MQTTERR:<LinkID>,<error_type>,<connect_return_code>,<reserved>,<tls_err>,<cert_flags>,<sock_errno>

      - **<error_type>**: 1 for transport error, 2 for connection refusal.
      - **<connect_return_code>**: MQTT connection return code. A refused client ID returns ``0x2``.
      - **<reserved>**: Reserved field. Always ``0x0``.
      - **<tls_err>**: TLS error code.
      - **<cert_flags>**: Certificate verification flags.
      - **<sock_errno>**: Socket error code.


AT+MQTTPUB
-------------------------------
Publish MQTT Messages in string.

Set command
^^^^^^^^^^^^^^^

**Function**

Publish MQTT messages in string to a defined topic. If the amount of data you publish is relatively large, and the length of a single AT command has exceeded the threshold of 256, please use the AT+MQTTPUBRAW command.

**Command**

::

    AT+MQTTPUB=<LinkID>,<"topic">,<"data">,<qos>,<retain>[,<timeout_ms>]

**Response**

.. container:: screenoutput

 .. code::

    OK


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<"topic">**: MQTT topic. Maximum length: 128 bytes.

- **<"data">**: MQTT message in string.

- **<qos>**: QoS of message, which can be set to 0, 1, or 2. Default: 0.

- **<retain>**: retain flag.

- **<timeout_ms>**: Publish timeout in milliseconds. Range: [3000,60000]. Default: 15000.


.. note::

    - The length of the entire AT command should be less than 256 bytes.

    - This command can't send data \0. If you need to send \0, please use the command AT+MQTTPUBRAW instead.


**Example**

::

    AT+CWMODE=1

    AT+CWJAP="ssid","password"

    AT+CIPSNTPCFG=1,-5,"0.pool.ntp.org","time.google.com"

    AT+MQTTUSERCFG=0,4,"Bflb","bl","123456789","client_1.crt","client_1.key","ca_1.crt"

    AT+MQTTSNI=0,"server.local"

	AT+MQTTALPN=0,2,"mqtt-ca.cn","mqtt-ca.us"

    AT+MQTTCONN=0,"192.168.31.112",8883,1

    AT+MQTTPUB=0,"topic","\"{\"timestamp\":\"20201121085253\"}\"",0,0  // When sending this command, please pay attention to whether special characters need to be escaped.


AT+MQTTPUBRAW
-------------------------------
Publish long MQTT messages.

Set command
^^^^^^^^^^^^^^^

**Function**

Publish long MQTT messages to a defined topic. If the amount of data you publish is relatively small, and the length of a single AT command isn't greater than the threshold of 256, you also can use the AT+MQTTPUB command.

**Command**

::

    AT+MQTTPUBRAW=<LinkID>,<"topic">,<length>,<qos>,<retain>[,<timeout_ms>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

Wait for ``>`` before sending the payload. Publishing starts after AT receives ``length`` bytes.

If the transmission is successful, AT returns:

.. container:: screenoutput

 .. code::

    +MQTTPUB:OK

Otherwise, it returns:

.. container:: screenoutput

 .. code::

    +MQTTPUB:FAIL


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<"topic">**: MQTT topic. Maximum length: 128 bytes.

- **<length>**: MQTT payload length. The maximum depends on available memory and the MQTT packet size limit.

- **<qos>**: QoS of the published message, which can be set to 0, 1, or 2. Default is 0.

- **<retain>**: retain flag.

- **<timeout_ms>**: Publish timeout in milliseconds. Range: [3000,60000]. Default: 15000. It starts after AT receives the payload.


AT+MQTTSUB
------------------------
Subscribe to MQTT topics.

Query command
^^^^^^^^^^^^^^^
**Function**

Query subscribed MQTT topics.

**Command**

::

    AT+MQTTSUB?

**Response**

.. container:: screenoutput

 .. code::

    +MQTTSUB:<LinkID>,<state>,<"topic1">,<qos>

    +MQTTSUB:<LinkID>,<state>,<"topic2">,<qos>

    +MQTTSUB:<LinkID>,<state>,<"topic3">,<qos>

    ...

    OK


Set command
^^^^^^^^^^^^^^^

**Function**

Subscribe to defined MQTT topics with defined QoS. It supports subscribing to multiple topics.

**Command**

::

    AT+MQTTSUB=<LinkID>,<"topic">,<qos>[,<timeout_ms>]

**Response**

.. container:: screenoutput

 .. code::

    OK

If the topic has been subscribed before, it will prompt:

.. container:: screenoutput

 .. code::

    ALREADY SUBSCRIBE

    OK

When AT receives MQTT messages of the subscribed topic, it will prompt:

.. container:: screenoutput

 .. code::

    +MQTTSUBRECV:<LinkID>,<"topic">,<data_length>,<data>

**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<state>**:

    - 0: MQTT uninitialized.
    - 1: already set AT+MQTTUSERCFG.
    - 2: already set AT+MQTTCONNCFG.
    - 3: connection disconnected.
    - 4: connection established.
    - 5: connected, but subscribe to no topic.
    - 6: connected, and subscribed to MQTT topics.

- **<topic>**: the topic that's subscribed to.

- **<qos>**: the QoS that's subscribed to.

- **<timeout_ms>**: Subscription timeout in milliseconds. Range: [3000,60000]. Default: 15000.

.. note::

    - For QoS 0, AT returns ``OK`` after sending the subscription packet. For QoS 1 and 2, AT returns ``OK`` after receiving the broker's subscription acknowledgement.

    - The maximum received packet length is 3072 bytes, including the topic and headers.


AT+MQTTUNSUB
----------------------------
Unsubscribe from MQTT topics.

Set command
^^^^^^^^^^^^^^^

**Function**

Unsubscribe the client from defined topics. This command can be called multiple times to unsubscribe from different topics.

**Command**

::

    AT+MQTTUNSUB=<LinkID>,<"topic">[,<timeout_ms>]

**Response**

.. container:: screenoutput

 .. code::

    OK

If the topic has no subscription, AT returns the following.

.. container:: screenoutput

 .. code::

    NO UNSUBSCRIBE

    OK


**Parameters**

- **<LinkID>**: Currently only supports link ID 0.

- **<topic>**: MQTT topic. Maximum length: 128 bytes.

- **<timeout_ms>**: Unsubscribe timeout in milliseconds. Range: [3000,60000]. Default: 15000.

.. note::

    - If a publish, subscribe, or unsubscribe command times out waiting for an MQTT acknowledgement, the command fails and the connection remains open.


AT+MQTTCLEAN
----------------------------
Close MQTT connections.

Set command
^^^^^^^^^^^^^^^

**Function**

Close the MQTT connection and release the resource.

**Command**

::

    AT+MQTTCLEAN=<LinkID>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<LinkID>**: Currently only supports link ID 0.


=====================
WebSocket AT commands
=====================
.. table::
    :widths: 40,100
    :width: 100%
    :align: center

    +-----------------------+--------------------------------------------------------+
    | Instruction           | Description                                            |
    +=======================+========================================================+
    | `AT+WSCFG`_           | Set WebSocket connection parameters                    |
    +-----------------------+--------------------------------------------------------+
    | `AT+WSHEAD`_          | Query/set WebSocket request headers                    |
    +-----------------------+--------------------------------------------------------+
    | `AT+WSOPEN`_          | Query/open WebSocket connections                       |
    +-----------------------+--------------------------------------------------------+
    | `AT+WSSEND`_          | Send WebSocket data                                    |
    +-----------------------+--------------------------------------------------------+
    | `AT+WSDATAFMT`_       | Set the WebSocket data report format                   |
    +-----------------------+--------------------------------------------------------+
    | `AT+WSCLOSE`_         | Close a WebSocket connection                           |
    +-----------------------+--------------------------------------------------------+

WebSocket AT command description
================================

AT+WSCFG
--------
Set WebSocket connection parameters.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSCFG=<link_id>,<ping_intv_sec>,<ping_timeout_sec>[,<buffer_size>[,<auth_mode>[,<pki_number>,<ca_number>]]]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<link_id>**: Connection ID. Range: [0,2].
- **<ping_intv_sec>**: Ping interval in seconds. Range: [1,7200].
- **<ping_timeout_sec>**: Pong timeout in seconds. Range: [1,7200].
- **<buffer_size>**: Buffer size in bytes. Range: [1,16384]. Default: 1024.
- **<auth_mode>**: WSS certificate authentication mode. Default: 0.

   - 0: No certificate authentication.
   - 1: Use a client certificate and private key.
   - 2: Verify the server certificate with a CA certificate.
   - 3: Use a client certificate, private key, and CA certificate.

- **<pki_number>**: Client certificate and private key index. Use 0 in mode 2.
- **<ca_number>**: CA certificate index. Use 0 in mode 1.

.. note::

    - Omit both certificate indices in mode 0. Specify both indices in modes 1 to 3. Store certificates with `AT+SYSMFG`_.
    - Authentication settings apply to the next WSS connection.
    - The ping interval, pong timeout, and buffer size parameters are reserved.


AT+WSHEAD
---------
Query/set global WebSocket request headers.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSHEAD?

**Response**

.. container:: screenoutput

 .. code::

    +WSHEAD:<index>,"<header>"

    OK

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSHEAD=<req_header_len>

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After receiving ``>``, send one header of the specified length without a line ending. The command returns ``OK`` on success.

**Parameters**

- **<req_header_len>**: Header length in bytes. Use 0 to clear all request headers and return ``OK`` immediately.
- **<index>**: Header index, starting at 0.
- **<header>**: Request header in the form ``Name: value``.

.. note::

    - Settings apply to subsequent WebSocket connections. The handshake request must fit in the handshake buffer.


AT+WSOPEN
---------
Query/open WebSocket connections.

Query command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSOPEN?

**Response**

.. container:: screenoutput

 .. code::

    +WSOPEN:<link_id>,<state>,"<uri>"

    OK

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSOPEN=<link_id>,<"uri">[,<"subprotocol">][,<timeout_ms>][,<"auth">]

**Response**

.. container:: screenoutput

 .. code::

    +WS_CONNECTED:<link_id>

    OK

**Parameters**

- **<link_id>**: Connection ID. Range: [0,2].
- **<state>**: Connection state. 0 indicates disconnected and 2 indicates connected.
- **<uri>**: WebSocket URI with the ``ws://`` or ``wss://`` scheme.
- **<subprotocol>**: WebSocket subprotocol.
- **<timeout_ms>**: Connection wait time in milliseconds. Range: [1,180000]. Default: 15000.
- **<auth>**: Value of the ``Authorization`` request header. Specify ``<timeout_ms>`` with this parameter.


AT+WSSEND
---------
Send WebSocket data.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSSEND=<link_id>,<length>[,<opcode>][,<timeout_ms>][,<fin>]

**Response**

.. container:: screenoutput

 .. code::

    OK

    >

After receiving ``>``, send the specified number of bytes. The command returns ``SEND OK`` on success.

**Parameters**

- **<link_id>**: Connection ID. Range: [0,2].
- **<length>**: Data length in bytes. Range: [0,16384]. Use 0 to send an empty frame immediately.
- **<opcode>**: Frame opcode. Range: [0,15]. Default: 1. 0 indicates a continuation frame, 1 a text frame, and 2 a binary frame.
- **<timeout_ms>**: Send timeout in milliseconds. Range: [0,60000]. Default: 10000.
- **<fin>**: Final frame flag. Range: [0,1]. Default: 1.

.. note::

    - Set the final frame flag to 1 for opcodes greater than 2.
    - Set ``<length>`` to 0, ``<opcode>`` to 0, and ``<fin>`` to 1 for the final continuation frame.


AT+WSDATAFMT
------------
Set the WebSocket data report format.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSDATAFMT=<link_id>,[<meta_data_level>],[<meta_data_mask>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<link_id>**: Connection ID. Range: [0,2].
- **<meta_data_level>**: Report level. Range: [0,2]. Default: 0. This parameter is reserved.
- **<meta_data_mask>**: Report field mask. Range: [1,63]. Default: 48 (0x30).

   - 0x01: Opcode, reserved.
   - 0x02: Final frame flag.
   - 0x04: Total frame payload length, reserved.
   - 0x08: Frame payload offset, reserved.
   - 0x10: Length of the data in this report, in bytes.
   - 0x20: Append CR-LF to the report.

.. note::

    - To restore the default format, leave both optional fields empty and retain the commas.
    - The data report format is ``+WS_DATA:<link_id>[,<fin>][,<length>],<data>``.


AT+WSCLOSE
----------
Close a WebSocket connection and clear its configuration.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+WSCLOSE=<link_id>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<link_id>**: Connection ID. Range: [0,2].

.. note::

    - This command closes the transport connection directly.


=============================
Classic Bluetooth AT commands
=============================

Enable ``CONFIG_ATMODULE_BT_CLASSIC`` to build the Classic Bluetooth commands.
``CONFIG_ATMODULE_BT_SPP`` enables the Serial Port Profile (SPP) commands.

.. list-table::
   :header-rows: 1
   :widths: 50 50

   * - Command
     - Description
   * - ``AT+BTINIT?``, ``AT+BTINIT=<enable>``
     - Query or enable (1) or disable (0) Classic Bluetooth.
   * - ``AT+BTNAME?``, ``AT+BTNAME="<name>"``
     - Query or set the device name, up to 32 bytes. ``AT+SYSSTORE=1`` saves changes.
   * - ``AT+BTSCANMODE=<mode>``
     - Select disabled (0), connectable (1), discoverable and connectable (2), or discoverable (3).
   * - ``AT+BTSTARTDISC=<mode>,<duration>,<count>``
     - Discover nearby devices using general (0) or limited (1) inquiry.
       Duration is 1 to 48 units of 1.28 seconds. Results are reported before ``OK``, with at most
       16 results per inquiry. A count of 0 uses the full result cache.
   * - ``AT+BTCOD=<major>,<minor>,<service>``
     - Set the Class of Device. The field ranges are 0–31, 0–63, and 0–2047.
   * - ``AT+BTTXPWR=<br_power>,<edr_power>``
     - Set the BR and EDR transmit power targets in dBm after enabling Classic Bluetooth.
       BR accepts 0–10 and EDR accepts 0–8. Use ``0xFF`` (255) to keep the current setting for either
       parameter. Setting both parameters to ``0xFF`` returns ``ERROR``.
   * - ``AT+BTSECPARAM?``, ``AT+BTSECPARAM=<io_cap>,<pin_type>,"<pin>"``
     - Query or set the Classic Bluetooth pairing parameters. The query returns
       ``+BTSECPARAM:<io_cap>,<pin_type>,"<pin>"``.
   * - ``AT+BTKEYREPLY=0,<passkey>``
     - Reply to ``+BTKEYREQ`` with a decimal passkey from 0 to 999999.
   * - ``AT+BTPINREPLY=0,"<pin>"``
     - Reply to ``+BTPINREQ`` with a legacy PIN of 1 to 16 bytes.
   * - ``AT+BTSECCFM=0,<accept>``
     - Accept (1) or reject (0) the pairing request reported by ``+BTCFMREQ``.
   * - ``AT+BTENCDEV?``
     - List Classic Bluetooth bonds as ``+BTENCDEV:<index>,"<address>"``.
   * - ``AT+BTENCCLEAR=<index>``, ``AT+BTENCCLEAR``
     - Remove one Classic Bluetooth bond by index or clear all Classic Bluetooth bonds.
   * - ``AT+BTSPPINIT?``, ``AT+BTSPPINIT=<role>``
     - Query or set disabled (0), client (1), or server (2). Disable SPP before changing roles.
   * - ``AT+BTSPPSTART``
     - Accept SPP connections in server role. Set ``AT+BTSCANMODE=2`` to make the device discoverable and connectable.
   * - ``AT+BTSPPCONN?``, ``AT+BTSPPCONN=0,<security>,"<address>"``
     - Query the current SPP link or connect as a client. Security values are 0 (no encryption
       requirement), 0x0036 (54, link encryption required), and 0x3000 (12288, link encryption and
       authentication required). Authentication requires a suitable link key or pairing method.
   * - ``AT+BTSPPDISCONN=0``
     - Close the SPP session and keep the shared Classic Bluetooth ACL link.
   * - ``AT+BTSPPSEND=0,<length>``, ``AT+BTSPPSEND``
     - Send exactly the specified number of bytes after the ``>`` prompt, or enter serial passthrough.

Enable Classic Bluetooth with ``AT+BTINIT=1`` before issuing security commands.
The IO capability values are 0 (display only), 1 (display with yes/no input),
2 (keyboard only), and 3 (no input or output). PIN type 0 requests a PIN at
pairing time and ignores the configured PIN string. Type 1 automatically
supplies the configured PIN of 1 to 16 bytes. Authenticated legacy pairing
requires a 16-byte PIN. The pairing settings reset when Classic Bluetooth is disabled.

BLE and Classic Bluetooth share authentication callbacks. When both are enabled,
initialize BLE and set its IO capability before configuring Classic Bluetooth.
For example, both can use a display with yes/no input. An incompatible setting returns
``ERROR``. Before configuring Classic Bluetooth, the query reports the IO
capability derived from the current callbacks.

Pairing reports identify the next action.

- ``+BTKEYREQ:"<address>"`` requests ``AT+BTKEYREPLY``.
- ``+BTPINREQ:"<address>"`` requests ``AT+BTPINREPLY``.
- ``+BTCFMREQ:"<address>",<passkey>`` requests ``AT+BTSECCFM``.
  A Just Works confirmation reports a passkey of ``000000``.
- ``+BTKEYNTF:0,<passkey>`` displays the passkey to enter on the peer.

Bond indexes start at 0 and may change after removal. Query the list before
removing a bond by index. Bond removal may disconnect the affected Classic
Bluetooth link.

``AT+BTSPPCONN`` acknowledges the request with ``OK``. The client waits for the
requested security level before opening RFCOMM. The client can reuse an ACL link
to the same peer. Send a pairing reply as soon as its report arrives. The result of the SPP connection attempt arrives
asynchronously.

SPP uses connection index 0. The connection and disconnection events are
``+BTSPPCONN:0,"<address>"`` and ``+BTSPPDISCONN:0,"<address>"``.
A failed connection attempt reports ``+BTSPPCONN:0,-1``.
With no active SPP session, ``AT+BTSPPCONN?`` returns ``+BTSPPCONN:-1`` and ``OK``.
``AT+BTSPPDISCONN=0`` returns ``ERROR`` if the disconnect request fails.
In command mode, received data is framed as ``+BTDATA:<length>,<data>``.
In passthrough mode, the serial port emits the raw payload. Send ``+++`` by itself
to return to command mode. A disconnect also returns the serial port to command mode.


A2DP audio
~~~~~~~~~~

Build with ``CONFIG_ATMODULE_BT_A2DP`` and send ``AT+BTINIT=1`` to enable
Classic Bluetooth. A2DP uses SBC and connection index ``0``.

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Command
     - Description
   * - ``AT+BTA2DPINIT?``, ``AT+BTA2DPINIT=<role>``
     - Query or select the A2DP role. The query returns ``+BTA2DPINIT:<role>``.
       Use ``0`` to disable A2DP, ``1`` for Source, and ``2`` for Sink.
       Disconnect classic Bluetooth links before disabling A2DP. Disable A2DP before switching roles.
   * - ``AT+BTA2DPCONN?``, ``AT+BTA2DPCONN=0,"<address>"``
     - Query or connect to a peer. A connection request returns ``OK``,
       followed by ``+BTA2DPCONN:0,"<address>"`` on success or
       ``+BTA2DPCONN:0,-1`` on failure. An active connection uses the same
       address format in a query. A query with no active connection returns
       ``+BTA2DPCONN:-1``. Inbound connections also report the address.
   * - ``AT+BTA2DPDISCONN=0``
     - Once A2DP disconnects, the command reports ``+BTA2DPDISCONN:0,"<address>"``
       followed by ``OK``. A timeout returns ``ERROR``. Existing SPP links can
       continue transferring data.
   * - ``AT+BTA2DPSRC?``, ``AT+BTA2DPSRC=0,"<url>"``
     - Query or set the Source MP3 URL. Changes take effect the next time
       the source opens. The query returns ``+BTA2DPSRC:<url>,mp3`` when a URL
       is set, or ``+BTA2DPSRC:NULL,NULL`` when no URL is set.
   * - ``AT+BTA2DPCTRL=0,<control>``
     - Control playback. The operation depends on the active role.

For Source, ``<control>`` is ``0`` to stop, ``1`` to play or resume, and
``2`` to pause. The audio URL supports ``http://``, ``https://``, and
``flash://spiffs/<path>``. Network audio plays as it downloads. HTTPS uses
the firmware root certificate bundle to verify the server. Flash audio
uses the mounted AT filesystem. For example, ``flash://spiffs/music.mp3``
opens ``/music.mp3``. Playing after a stop starts at the beginning.
The connected peer can also pause or resume playback using AVRCP.

Sink requires ``CONFIG_ATMODULE_BT_A2DP_SINK`` and a local audio codec.
It plays incoming SBC audio through the audio output. When the AVRCP
connection is ready, ``<control>`` is ``0`` to stop, ``1`` to play, ``2``
to skip forward, ``3`` to skip backward, ``4`` to press fast forward,
and ``5`` to release fast forward.

The following sequence connects a Source to a speaker and plays a file::

    AT+BTINIT=1
    AT+BTA2DPINIT=1
    AT+BTA2DPCONN=0,"12:34:56:78:9A:BC"
    AT+BTA2DPSRC=0,"http://192.168.1.100/music.mp3"
    AT+BTA2DPCTRL=0,1

Replace the address and URL with your own values. Send the playback command
after the connection success report arrives.


=========================
BLE AT commands
=========================

.. table::
    :widths: 60,100
    :width: 100%
    :align: center

    +----------------------------+------------------------------------------------------------------------------------+
    |  Instruction               | Description                                                                        |
    +============================+====================================================================================+
    | `AT+BLEINIT`_              | Initialize BLE                                                                     |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEADDR`_              | BLE address                                                                        |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESTATICADDR`_        | BLE static random address                                                          |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLENAME`_              | Set BLE device name                                                                |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESCANPARAM`_         | Set BLE scanning parameters                                                        |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESCAN`_              | Enable BLE scanning                                                                |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESCANRSPDATA`_       | Set BLE SCAN Response data                                                         |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEADVPARAM`_          | Set BLE advertising parameters                                                     |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEADVDATA`_           | Set BLE advertising data                                                           |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEADVSTART`_          | Enable BLE advertising                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEADVSTOP`_           | Stop BLE advertising                                                               |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLECONN`_              | Establish BLE connection                                                           |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLECONNPARAM`_         | Update BLE connection parameters                                                   |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEDISCONN`_           | End BLE connection                                                                 |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEDATALEN`_           | Set BLE packet length                                                              |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEEXCHANGEMTU`_       | Exchange the size of BLE MTU                                                       |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSSRV`_          | GATTS discover services                                                            |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSSRVCRE`_       | GATTS create services                                                              |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSSRVDEL`_       | GATTS delete services                                                              |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSREGISTER`_     | GATTS services register/unregister                                                 |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSCHAR`_         | GATTS discover characteristics                                                     |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSCHARCRE`_      | GATTS create characteristics                                                       |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSNTFY`_         | GATTS characteristics notify                                                       |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSIND`_          | GATTS characteristics indicate                                                     |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTSRD`_           | GATTS characteristics read                                                         |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCSRVDIS`_       | GATTC discover services                                                            |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCCHARDIS`_      | GATTC discover characteristics                                                     |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCWR`_           | GATTC characteristics write                                                        |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCRD`_           | GATTC characteristics read                                                         |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCSUBSCRIBE`_    | GATTC subscribe server                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEGATTCUNSUBSCRIBE`_  | GATTC unsubscribe server                                                           |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLETXPWR`_             | BLE TX power                                                                       |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECPARAM`_          | Set/query BLE security parameter                                                   |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECCANNEL`_         | BLE cancel pairing                                                                 |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECPASSKEYCONFIRM`_ | BLE pairing passkey confirm                                                        |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECPAIRINGCONFIRM`_ | BLE pairing confirm                                                                |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECPASSKEY`_        | BLE pairing pass entry                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECGETLTKLIST`_     | Query BLE paired device list                                                       |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECUNPAIR`_         | BLE unpairing                                                                      |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESECSTART`_          | BLE start pairing                                                                  |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEBASINIT`_           | BLE BAS profile init                                                               |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEBASDEINIT`_         | BLE BAS profile deinit                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEBASLVLGET`_         | GET BLE BAS profile level                                                          |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEBASLVLSET`_         | SET BLE BAS profile level                                                          |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEIASINIT`_           | BLE IAS profile init                                                               |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEIASDEINIT`_         | BLE IAS profile deinit                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEDISINIT`_           | BLE DIS profile init                                                               |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEDISDEINIT`_         | BLE DIS profile deinit                                                             |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLEDISSET`_            | BLE DIS profile setting                                                            |
    +----------------------------+------------------------------------------------------------------------------------+
    | `AT+BLESETGAPAPPEARANCE`_  | BLE Set GAP APPEARANCE                                                             |
    +----------------------------+------------------------------------------------------------------------------------+

Using BLE
=========

Use ``AT+CMD?`` to list the BLE commands and forms enabled in the installed firmware.

Enable ``CONFIG_ATMODULE_V2_0`` and ``CONFIG_BLUETOOTH_APP`` for BLE commands.
``CONFIG_ATMODULE_BLE_OTA`` enables BLE OTA and ``CONFIG_ATMODULE_BLUFI`` enables
provisioning. Bond persistence requires ``CONFIG_BT_SETTINGS``,
``CONFIG_PARTITION``, ``CONFIG_BFLB_MTD`` and ``CONFIG_LITTLEFS``.

- ``AT+BLEINIT=0/1/2/3`` means deinitialize, client, server and dual role,
  respectively. Connection indices start at zero and follow ``CONFIG_BT_MAX_CONN``.
  Discovered attributes and default GATT services use one-based indices. Rediscover GATT
  attributes after reconnecting.
- ``AT+BLECFGMTU?`` reports the negotiated MTU. With exactly one BLE connection,
  use ``AT+BLECFGMTU=<conn_index>,<mtu>`` to request an MTU. The maximum MTU depends on
  the build configuration. Passthrough data written to UART in one operation must fit in
  the negotiated ATT MTU minus three bytes.
- ``AT+BLEGATTSSRVCRE`` creates the default GATT services. Use
  ``AT+BLEGATTSSRVSTART[=<srv_index>]`` and ``AT+BLEGATTSSRVSTOP[=<srv_index>]``
  to start or stop all services or a specific service. ``AT+BLESRVCHG=<conn_index>``
  sends a Service Changed indication to a subscribed peer.
- Use ``AT+BLEGATTCPRIMSRV=<conn_index>``, then
  ``AT+BLEGATTCCHAR=<conn_index>,<srv_index>`` to discover the attributes.
  ``AT+BLEGATTCINCLSRV=<conn_index>,<srv_index>`` lists included services.
- ``AT+BLEGATTCWR=<conn_index>,<srv_index>,<char_index>,[<desc_index>,]<length>``,
  ``AT+BLEGATTSSETATTR=<srv_index>,<char_index>,[<desc_index>,]<length>`` and
  the four-argument ``AT+BLEGATTSNTFY`` / ``AT+BLEGATTSIND`` forms accept raw
  bytes after ``>`` and return ``OK`` on success. For a characteristic, omit the
  descriptor argument or leave it empty.
- When updating scripts for custom services, change the four notification and indication
  arguments from ``<srv_slot>,<char_slot>,<length>,<conn_index>`` to
  ``<conn_index>,<srv_index>,<char_index>,<length>``. Use the indexes returned by
  the queries, which equal the creation slots plus 1. The three-argument form still
  uses creation slots and defaults to connection 0. Both forms return ``OK`` on success.
  Update any script that waits for ``SEND OK`` or the former ``+BLE:INDICATION`` event.
- ``AT+BLESPPCFG=1,<tx_srv>,<tx_char>,<rx_srv>,<rx_char>[,<auto_conn>]``
  configures the GATT paths. ``AT+BLESPP`` enters passthrough in client or server
  mode. ``AT+SAVETRANSLINK=2,<role>,<tx_srv>,<tx_char>,<rx_srv>,<rx_char>,"<peer_addr>"``
  saves the link for startup. The saved client connects to a public peer address.
  Use ``+++`` with the guard interval to exit passthrough, then
  ``AT+SAVETRANSLINK=0`` to clear the saved link.
- ``AT+BLEENCDEV?`` lists bonded devices. Use ``AT+BLEENCCLEAR=<index>`` to
  remove an entry or ``AT+BLEENCCLEAR`` to remove all entries.

UART event formats
------------------

Text lines end in ``\r\n``. Read exactly ``<len>`` bytes for a binary payload
before consuming the trailing ``\r\n``. The payload can contain commas, NULs
and line endings.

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

``+READ`` and the ``+WRITE`` format above apply to the default GATT services.
A characteristic write leaves the descriptor field empty. A subscription
write includes the CCC descriptor index and two little-endian bytes.
``+BLECONNPARAM: <conn_index>,-1`` precedes ``ERROR`` if the host rejects the
connection parameter request at submission. In BLE passthrough mode, ``SYSMSG``
bit 2 enables ``+BLE_TT_MODE`` before ``>`` and the short ``+WRITE:<conn_index>``
subscription report. The connection-parameter, data-length and MTU update
events are suppressed during passthrough.

Provisioning and OTA
--------------------

- ``AT+BLUFI?`` reports provisioning status. ``AT+BLUFI=1[,<auth_floor>]``
  starts Wi-Fi provisioning and ``AT+BLUFI=0`` stops it. Use a Bouffalo BLE
  provisioning client. The AT port reports ``+SSID:<ssid>`` and
  ``+PASSWORD:<password>``. After a successful connection, credentials use the
  Wi-Fi AT settings for reconnect on startup. ``AT+BLUFINAME?`` queries the
  advertising name and ``AT+BLUFINAME="<name>"`` sets it for the next session.
  The default is ``BLUFI_DEVICE`` and the maximum name length is 26 bytes.
  Custom BluFi data and ``AT+BLUFISEND`` remain TODO.
- ``AT+BLEOTA?`` reports OTA status. ``AT+BLEOTA=1`` starts the Bouffalo OAD
  service and ``AT+BLEOTA=0`` stops it. ``AT+BLEOTANAME?`` queries the OTA
  advertising name and ``AT+BLEOTANAME="<name>"`` sets it for the next session.
  The default name is ``BFLB-OTA``. The maximum name length is 29 bytes.
  Transfer ``build/build_out/<firmware>.xz.hash`` with a Bouffalo OAD
  client. The OAD data consists of the XZ image and its 32-byte SHA-256.
  After an interruption, start a new transfer from offset zero.
- Stop provisioning before starting OTA or initializing ordinary BLE.
  Provisioning and OTA use a single advertising instance.

BLE HID
-------

Enable ``CONFIG_BLE_HOGP_DEVICE`` and ``CONFIG_ATMODULE_BLE_HID`` to build
the HID commands. HID runs in a separate mode from ordinary BLE, Wi-Fi
provisioning and BLE OTA. Stop those modes before enabling HID.

- ``AT+BLEHIDINIT?`` returns ``+BLEHIDINIT:0`` or ``+BLEHIDINIT:1``,
  followed by ``OK``. ``AT+BLEHIDINIT=1`` starts connectable advertising as
  ``BFLB-HID`` and accepts one HID host at a time. ``AT+BLEHIDINIT=0`` stops
  advertising, disconnects the host and unregisters the service.
- ``AT+BLEHIDKB=<modifiers>,<key_1>,<key_2>,<key_3>,<key_4>,<key_5>,<key_6>[,<hold>]``
  sends an 8-bit modifier mask and six 8-bit key usages. Use zero for each
  unused key slot. With ``hold=0`` (default), the six keys are released
  immediately and the modifier mask is retained. With ``hold=1``, the report
  remains in effect until the next keyboard command. Send
  ``AT+BLEHIDKB=0,0,0,0,0,0,0`` to release all keys and modifiers.
- ``AT+BLEHIDMUS=<buttons>,<x>,<y>,<wheel>`` sends a mouse report. Bits 0–2
  represent the left, right and middle buttons. The relative movements and
  wheel value range from −127 to 127. Use a zero wheel value in Boot Protocol.
- ``AT+BLEHIDCONSUMER=<usage>`` sends a Consumer Page usage from 0 to 4095
  in Report Protocol and automatically releases it. A value of 0 sends a
  release report.

Report commands return ``OK`` when the report is queued. They require an
encrypted connection and a host subscription to the corresponding report.
The AT port reports ``+BLEHIDCONN`` when a host connects and
``+BLEHIDDISCONN`` when it disconnects.

BLE AT command description
==========================


AT+BLEINIT
--------------
Function: BLE initialization.

Query command
^^^^^^^^^^^^^

**Function**

Check the initialization status of BLE.

**Command**

::

    AT+BLEINIT?

**Response**

If BLE is initialized, AT will return:

.. container:: screenoutput

 .. code::

    +BLEINIT:<role>
    OK

If BLE isn't initialized, AT will return:

.. container:: screenoutput

 .. code::

    +BLEINIT:0
    OK

Set command
^^^^^^^^^^^

**Function**

Initialize BLE.

**Command**

::

    AT+BLEINIT=<init>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<init>**:

  * 0: deinit BLE
  * 1: client role
  * 2: server role
  * 3: dual role


AT+BLEADDR
-------------
Function: Query/set the BLE address.

Query command
^^^^^^^^^^^^^

**Function**

Query the BLE device address.

**Command**

::

    AT+BLEADDR?

**Response**

.. container:: screenoutput

 .. code::

    +BLEADDR:<BLE_public_addr>
    OK

Set command
^^^^^^^^^^^

**Function**

Set the BLE device address.

**Command**

::

    AT+BLEADDR=<BLE_public_addr>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <BLE_public_addr>:


AT+BLESTATICADDR
-----------------
Function: Query/set the BLE static random address.

Query command
^^^^^^^^^^^^^

**Function**

Query the BLE static random address.

**Command**

::

    AT+BLESTATICADDR?

**Response**

.. container:: screenoutput

 .. code::

    +BLESTATICADDR:"XX:XX:XX:XX:XX:XX"
    OK

Set command
^^^^^^^^^^^

**Function**

Set the BLE static random address. The static random address will persist and be used for all subsequent BLE operations (advertising, connections).

**Command**

::

    AT+BLESTATICADDR=<static_random_addr>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <static_random_addr>: Static random address, format: "XX:XX:XX:XX:XX:XX"
                        The first byte must have top 2 bits set to 0b11 (range: C0-C7).
                        This ensures the address is identified as a static random address.

**Examples**

::

    AT+BLESTATICADDR="C0:22:33:44:55:66"
    OK
    AT+BLESTATICADDR?
    +BLESTATICADDR:"C0:22:33:44:55:66"
    OK


AT+BLENAME
-------------
Function: Query/set the BLE device name.

Query command
^^^^^^^^^^^^^

**Function**

Query the BLE device name.

**Command**

::

    AT+BLENAME?

**Response**

.. container:: screenoutput

 .. code::

    +BLENAME:<device_name>
    OK

Set command
^^^^^^^^^^^

**Function**

Set the BLE device name.

**Command**

::

    AT+BLENAME=<device_name>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <device_name>: the BLE device name. The maximum length is 29.


AT+BLESCANPARAM
--------------------
Function: Query/set the parameters of BLE scanning.

Query command
^^^^^^^^^^^^^

**Function**

Query the parameters of BLE scanning.

**Command**

::

    AT+BLESCANPARAM?

**Response**

.. container:: screenoutput

 .. code::

    +BLESCANPARAM:<scan_type>,<own_addr_type>,<filter_policy>,<scan_interval>,<scan_window>
    OK

Set command
^^^^^^^^^^^

**Function**

Set the parameters of BLE scanning.

**Command**

::

    AT+BLESCANPARAM=<scan_type>,<own_addr_type>,<filter_policy>,<scan_interval>,<scan_window>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <scan_type>:

  * 0: passive scan
  * 1: active scan

- <own_addr_type>:

  * 0: Public address
  * 1: Random address
  * 2: RPA public address
  * 3: RPA random address

- <filter_policy>:

  * 0: BLE_SCAN_FILTER_ALLOW_ALL
  * 1: BLE_SCAN_FILTER_ALLOW_ONLY_WLST
  * 2: BLE_SCAN_FILTER_ALLOW_UND_RPA_DIR
  * 3: BLE_SCAN_FILTER_ALLOW_WLIST_PRA_DIR

Address types 2 and 3 use an RPA with a matching local IRK. Otherwise
they fall back to a public or random address, respectively. Configure
the whitelist before scanning with policy 1 or 3. Policies 2 and 3 also
report directed advertisements with an unresolved target RPA. Both
data fields are empty for these reports. Unsupported settings return
``ERROR`` and leave the previous configuration unchanged.

- <scan_interval>: scan interval. It should be more than or equal to the value of <scan_window>. The range of this parameter is [0x0004,0x4000], which corresponds to [4, 16384] . The scan interval equals this parameter multiplied by 0.625 ms, so the range for the actual scan interval is [2.5,10240] ms.

- <scan_window>: scan window. It should be less than or equal to the value of <scan_interval>. The range of this parameter is [0x0004,0x4000], which corresponds to [4, 16384]. The scan window equals this parameter multiplied by 0.625 ms, so the range for the actual scan window is [2.5,10240] ms.


AT+BLESCAN
--------------------
Function: Enable BLE scanning.

Set command
^^^^^^^^^^^

**Function**

Enable/disable scanning.

**Command**

::

    AT+BLESCAN=<enable>

**Response**

.. container:: screenoutput

 .. code::

    +BLESCAN:"<addr>",<rssi>,<adv_data>,<scan_rsp_data>,<addr_type>
    OK

**Parameters**

- <enable>:

  * 1: enable continuous scanning.
  * 0: disable continuous scanning.

- <addr>: BLE address.

- <rssi>: signal strength.

- <adv_data>: advertising data.

- <scan_rsp_data>: scan response data.

- <addr_type>: the address type of broadcasters.


**Example**

::

    AT+BLEINIT=1    // Role: client
    AT+BLESCAN=1    // start scanning
    AT+BLESCAN=0    // stop scanning


AT+BLESCANRSPDATA
---------------------
Function: Set BLE scan response data.

Set command
^^^^^^^^^^^

**Function**

Set scan response.

**Command**

::

    AT+BLESCANRSPDATA=<scan_rsp_data>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <scan_rsp_data>: scan response data is a HEX string. For example, if you want to set the response data to “02010606095757575757”, the command should be AT+BLESCANRSPDATA="02010606095757575757". BT_DATA_NAME_COMPLETE DATA index must be 2, like AT+BLESCANRSPDATA="02010606095757575757".

  - 02: Command
  - 01: Flag
  - 06: Value
  - 06: Length of data + 1
  - 09: AD type
  - 5757575757: Data in Hex format

**Example**

::

    AT+BLEINIT=2   // Role: server
    AT+BLESCANRSPDATA="02010606095757575757"


AT+BLEADVPARAM
------------------
Function: Query/set parameters of BLE advertising.

Query command
^^^^^^^^^^^^^

**Function**

Query the parameters of advertising.

**Command**

::

    AT+BLEADVPARAM?

**Response**

.. container:: screenoutput

 .. code::

    +BLEADVPARAM:<adv_int_min>,<adv_int_max>,<adv_type>,<channel_map>
    OK

Set command
^^^^^^^^^^^

**Function**

Set the parameters of advertising.

**Command**

::

    AT+BLEADVPARAM=<adv_int_min>,<adv_int_max>,<adv_type>,<channel_map>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <adv_int_min>: minimum advertising interval. The range of this parameter is [0x0020,0x4000] , which corresponds to [32, 16384]. The actual advertising interval equals this parameter multiplied by 0.625 ms, so the range for the actual minimum interval is [20, 10240] ms. It should be less than or equal to the value of <adv_int_max>.

- <adv_int_max>: maximum advertising interval. The range of this parameter is [0x0020,0x4000], which corresponds to [32, 16384]. The actual advertising interval equals this parameter multiplied by 0.625 ms, so the range for the actual maximum interval is [20, 10240] ms. It should be more than or equal to the value of <adv_int_min>.

- <adv_type>:

  * 0: ADV_TYPE_IND
  * 1: ADV_TYPE_SCAN_IND
  * 2: ADV_TYPE_NONCONN_IND

- <channel_map>: channel of advertising.

  * 1: ADV_CHNL_37
  * 2: ADV_CHNL_38
  * 4: ADV_CHNL_39
  * 7: ADV_CHNL_ALL


**Example**

::

    AT+BLEINIT=2   // Role: server
    AT+BLEADVPARAM=160,320,0,7


AT+BLEADVDATA
-------------------
Function: Set BLE advertising data.

Set command
^^^^^^^^^^^

**Function**

Set advertising data.


**Command**

::

    AT+BLEADVDATA=<adv_data>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <adv_data>: advertising data in HEX string. For example, to set the advertising data to “02010606095757575757”, the command should be AT+BLEADVDATA="02010606095757575757". The maximum length is 31 bytes.

  - 02: Command
  - 01: Flag
  - 06: Value
  - 06: Length of data + 1
  - 09: AD type
  - 5757575757: Data in Hex format

**Example**

::

    AT+BLEINIT=2   // Role: server
    AT+BLEADVDATA="02010606095757575757"


AT+BLEADVSTART
---------------------------------
Function: Start BLE advertising.

Execute command
^^^^^^^^^^^^^^^

**Function**

Start advertising.

**Command**

::

    AT+BLEADVSTART

**Response**

.. container:: screenoutput

 .. code::

        OK

**Example**

::

    AT+BLEINIT=2   // Role: server
    AT+BLEADVSTART


AT+BLEADVSTOP
---------------
Function: Stop BLE advertising.

Execute command
^^^^^^^^^^^^^^^

**Function**

Stop advertising.

**Command**

::

    AT+BLEADVSTOP

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    AT+BLEINIT=2   // Role: server
    AT+BLEADVSTART
    AT+BLEADVSTOP


AT+BLECONN
--------------
Function: Establish BLE connection.

Query command
^^^^^^^^^^^^^

**Function**

Query the Bluetooth LE connection.

**Command**

::

    AT+BLECONN?

**Response**

.. container:: screenoutput

 .. code::

    +BLECONN:<conn_index>,<remote_address>

    OK

If the connection has not been established, there will be no <conn_index> and <remote_address> in the response.

Set command
^^^^^^^^^^^

**Function**

Establish the BLE connection.

**Command**

::

    AT+BLECONN=<conn_index>,<remote_address>[,<addr_type>,<timeout>]

**Response**

If the connection is established successfully, it will prompt:

.. container:: screenoutput

 .. code::

   +BLECONN:<conn_index>,"<remote_address>"
    OK

If the connection fails, it will prompt:

.. container:: screenoutput

 .. code::

    ERROR

If the connection fails due to parameters error or other reasons, it will prompt:

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <remote_address>: remote BLE address.

- <addr_type>: the address type of broadcasters:

  * 0: Public address
  * 1: Random address

- <timeout>: connection req timeout (option). Range: [3,30].

**Example**

::

    AT+BLEINIT=1   // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10


AT+BLECONNPARAM
----------------------
Function: Query/update parameters of BLE connection.

Query command
^^^^^^^^^^^^^

**Function**

Query the parameters of BLE connection.

**Command**

::

    AT+BLECONNPARAM?

**Response**

.. container:: screenoutput

 .. code::

    +BLECONNPARAM:<conn_index>,<min_interval>,<max_interval>,<cur_interval>,<latency>,<timeout>
    OK

Set command
^^^^^^^^^^^

**Function**

Update the parameters of BLE connection.

**Command**

::

    AT+BLECONNPARAM=<conn_index>,<min_interval>,<max_interval>,<latency>,<timeout>

**Response**

.. container:: screenoutput

 .. code::

    OK

If the setting fails, it will prompt the message below:

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <min_interval>: minimum connecting interval. It should be less than or equal to the value of <max_interval>. The range of this parameter is [0x0006,0x0C80], which corresponds to [6,3200]. The actual connecting interval equals this parameter multiplied by 1.25 ms, so the range for the actual minimum interval is [7.5,4000] ms.

- <max_interval>: maximum connecting interval. It should be more than or equal to the value of <min_interval>. The range of this parameter is [0x0006,0x0C80], which corresponds to [6,3200]. The actual connecting interval equals this parameter multiplied by 1.25 ms, so the range for the actual maximum interval is [7.5,4000] ms.

- <cur_interval>: current connecting interval.

- <latency>: latency. Range: [0, 499].

- <timeout>: timeout. The range of this parameter is [0x000A,0x0C80], which corresponds to [10,3200] ms. The actual timeout equals this parameter multiplied by 10 ms, so the range for the actual timeout is [100,32000] ms.


**Example**

::

    AT+BLEINIT=1   // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLECONNPARAM=0,12,14,1,500


AT+BLEDISCONN
-----------------
Function: End BLE connection.

Execute command
^^^^^^^^^^^^^^^^

**Function**

End the BLE connection.

**Command**

::

    AT+BLEDISCONN=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    OK  // The AT+BLEDISCONN command is received.
    +BLEDISCONN:<conn_index>,"<remote_address>"  // The command is successful.

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <remote_address>: remote BLE address.

**Example**

::

    AT+BLEINIT=1   // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEDISCONN=0


AT+BLEDATALEN
---------------
Function: Set the length of BLE data packet.

Query command
^^^^^^^^^^^^^

**Function**

Set the length of BLE data packet.

**Command**

::

    AT+BLEDATALEN=<conn_index>,<tx_octets>,<tx_time>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <tx_octets>: data packet's length. Range: [27,251].

- <tx_time>: data packet transition time: Range: [328, 17040] ms.

.. note::

    The BLE connection has to be established first.

**Example**

::

    AT+BLEINIT=1   // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEDATALEN=0,251,2120


AT+BLEEXCHANGEMTU
-----------------
Function: Exchange BLE MTU length.

Set command
^^^^^^^^^^^

**Function**

Set the length of the maximum transmission unit (MTU).

**Command**

::

    AT+BLEEXCHANGEMTU=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    OK
    +BLE:MTUSIZE:<conn_index>,<MTU>

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

**Example**

::

    AT+BLEINIT=1   // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEEXCHANGEMTU=0


AT+BLEGATTSSRV
--------------
Function: GATTS discovers services.

Query command
^^^^^^^^^^^^^

**Function**

GATTS discovers services.

**Command**

::

    AT+BLEGATTSSRV?

**Response**

.. container:: screenoutput

 .. code::

    +BLEGATTSSRV:<srv_index>,<start>,<srv_uuid>,<srv_type>

    OK

**Parameters**

- <srv_index>: Service index starting from 1.
- <start>: 0 for an inactive service and 1 for an active service.
- <srv_uuid>: Service UUID.
- <srv_type>: 0 for a secondary service and 1 for a primary service.

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRV?


AT+BLEGATTSSRVCRE
-----------------------------------------------------------------------
Function: GATTS creates services.

Set command
^^^^^^^^^^^

**Function**

The Generic Attributes Server (GATTS) creates BLE services.

**Command**

::

    AT+BLEGATTSSRVCRE=<srv_index>,<srv_uuid>,<srv_type>,<uuid_type>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <srv_index>: service's index starting from 0 to 2

- <srv_uuid>: service's UUID

- <srv_type>: service's type

  * 0: not primary service
  * 1: primary service

- <uuid_type>: UUID's type

  * 0: 16-bit UUID
  * 2: 128-bit UUID

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2


AT+BLEGATTSSRVDEL
-----------------------------------------------------------------------
Function: GATTS delete services.

Set command
^^^^^^^^^^^

**Function**

The Generic Attributes Server (GATTS) delete BLE services.

**Command**

::

    AT+BLEGATTSSRVDEL=<srv_index>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <srv_index>: service's index starting from 0 to 2

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVDEL=0

AT+BLEGATTSREGISTER
---------------------
Function: GATTS services register/unregister.

Set command
^^^^^^^^^^^

**Function**

GATTS services register/unregister.

**Command**

::

    AT+BLEGATTSREGISTER=<enable>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <enable>: 1: Register; 0: Unregister

Create services and characteristics before issuing ``AT+BLEGATTSREGISTER=1``.
Once registered, commands to create a service, create a characteristic, or delete
a service return ``ERROR``. To edit the service table, run ``AT+BLEGATTSREGISTER=0``
first and register it again after making the changes.

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 //create service first
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",2,3,2 //write property(read) (read|write)
    AT+BLEGATTSREGISTER=1 //Register Service

AT+BLEGATTSCHAR
---------------------
Function: GATTS discovers characteristics.

Query command
^^^^^^^^^^^^^

**Function**

GATTS discovers characteristics.

**Command**

::

    AT+BLEGATTSCHAR?

**Response**

.. container:: screenoutput

 .. code::

    +BLEGATTSCHAR:"char",<srv_index>,<char_index>,<char_uuid>,<char_prop>
    +BLEGATTSCHAR:"desc",<srv_index>,<char_index>,<desc_index>,<desc_uuid>

    OK

**Parameters**

- <srv_index>, <char_index>, <desc_index>: Indexes start at 1.
- <char_uuid>, <desc_uuid>: Characteristic and descriptor UUIDs.
- <char_prop>: Characteristic property bit mask.

Custom service creation, deletion, and read-value configuration use zero-based slots.
Queries and four-argument sends use one-based indexes.


AT+BLEGATTSCHARCRE
-----------------------------------------------------------------------
Function: GATTS creates characteristics.

Set command
^^^^^^^^^^^

**Function**

The Generic Attributes Server (GATTS) creates BLE servic's characteristics.

**Command**

::

    AT+BLEGATTSCHARCRE=<srv_index>,<char_index>,<char_uuid>,<char_prop>,<char_perm>,<uuid_type>

**Response**

.. container:: screenoutput

 .. code::

    Recv <length> bytes
    SEND OK

**Parameters**

- <srv_index>: service's index starting from 0 to 2

- <char_index>: characteristic's index starting from 0 to 4

- <char_uuid>: characteristic's UUID

- <char_prop>: characteristic's property

  * 2: characteristic read property
  * 4: characteristic write without response property
  * 8: characteristic write with response property
  * 16: characteristic notify property
  * 32: characteristic indicate property

- <char_perm>: characteristic's permissions

  * 1: read permissions
  * 2: write permissions

- <uuid_type>: UUID's type

  * 0: 16-bit UUID
  * 2: 128-bit UUID

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 //create service first
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",2,3,2 //write property(read) (read|write)


AT+BLEGATTSNTFY
-----------------------------------------------------------------------------------
Function: Notify the characteristic value from the server to a client.

Set command
^^^^^^^^^^^

**Function**

Notify the characteristic value from the server to a client.

**Command**

::

    AT+BLEGATTSNTFY=<conn_index>,<srv_index>,<char_index>,<length>

Custom services also accept three arguments. The connection defaults to index 0, and the service and characteristic use their creation slots.
``AT+BLEGATTSNTFY=<srv_slot>,<char_slot>,<length>``

**Response**

.. container:: screenoutput

 .. code::

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter data now. When the requirement of data length determined by the parameter <length> is met, the notification starts.

If the data transmission is successful, AT returns:

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: BLE connection index starting from 0.
- <srv_index>, <char_index>: Use the one-based indexes from the query results.
- <length>: At most the negotiated ATT MTU minus 3 bytes, up to 512 bytes.

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2//create service first
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",16,2,2 //notify property
    AT+BLEGATTSREGISTER=1 //Register Service
    AT+BLEGATTSNTFY=0,1,1,4
    // After the symbol ">" shows, enter the 4-byte data, such as "1234". Then the data will be transmitted automatically.


AT+BLEGATTSIND
-----------------------------------------------------------------------------------
Function: Indicate the characteristic value from the server to a client.

Set command
^^^^^^^^^^^

**Function**

Indicate the characteristic value from the server to a client.

**Command**

::

    AT+BLEGATTSIND=<conn_index>,<srv_index>,<char_index>,<length>

Custom services also accept three arguments. The connection defaults to index 0, and the service and characteristic use their creation slots.
``AT+BLEGATTSIND=<srv_slot>,<char_slot>,<length>``

**Response**

.. container:: screenoutput

 .. code::

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter data now. When the requirement of data length determined by the parameter <length> is met, the notification starts.

If the data transmission is successful, AT returns:

::

    OK

**Parameters**

- <conn_index>: BLE connection index starting from 0.
- <srv_index>, <char_index>: Use the one-based indexes from the query results.
- <length>: At most the negotiated ATT MTU minus 3 bytes, up to 512 bytes.

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 //create service first
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",32,2,2 //indicate property
    AT+BLEGATTSREGISTER=1 //Register Service
    AT+BLEGATTSIND=0,1,1,4
    // After the symbol ">" shows, enter the 4-byte data, such as "1234". Then the data will be transmitted automatically.


AT+BLEGATTSRD
-----------------------------------------------------------------------------------
Function: Set the data when client read characteristic from the server.

Set command
^^^^^^^^^^^

**Function**

Set the data when client read characteristic from the server.

**Command**

::

    AT+BLEGATTSRD=<srv_index>,<char_index>,<length>

**Response**

.. container:: screenoutput

 .. code::

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter data now. When the requirement of data length determined by the parameter <length> is met, the notification starts.

If the data transmission is successful, AT returns:

::

    Recv <length> bytes
    SEND OK

**Parameters**

- <srv_index>: service's index starting from 0 to 2

- <char_index>: characteristic's index starting from 0 to 4

- <length>: data length, range 0-244 bytes. When set to 0, it clears the characteristic data (sets read_data_len to 0 and clears the buffer).

.. note::
   When <length> is 0, the command clears the characteristic data immediately without waiting for serial data input. This is useful for resetting the characteristic value to an empty state.

**Example**

::

    AT+BLEINIT=2 // Role: server
    AT+BLEGATTSSRVCRE=0,"01020304010203040102030401020304",1,2 //create service first
    AT+BLEGATTSCHARCRE=0,0,"01020304010203040102030401020305",1,2,2 //read property
    AT+BLEGATTSREGISTER=1 //Register Service
    AT+BLEGATTSRD=0,0,4
    // After the symbol ">" shows, enter the 4-byte data, such as "1234". Then the data will be transmitted automatically when Client read characteristic from the Server.

    // Clear characteristic data:
    AT+BLEGATTSRD=0,0,0
    // This clears the characteristic data buffer and sets length to 0
    // Response: SEND OK


AT+BLEGATTCSRVDIS
-----------------------------------------------------------------------------------
Function: GATTC discover services.

Set command
^^^^^^^^^^^

**Function**

GATTC discover services.

**Command**

::

    AT+BLEGATTCSRVDIS=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    +BLE:SRV:<conn_index>,<srv_index>,<srv_uuid>,<srv_type>,<start_handle>,<end_handle>
    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <srv_index>: service's index starting from 1.

- <srv_uuid>: service's UUID.

- <srv_type>: service's type

  * 0: not primary service
  * 1: primary service

.. note::

    The BLE connection has to be established first.

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0


AT+BLEGATTCCHARDIS
-----------------------------------------------------------------------------------
Function: GATTC discover characteristics.

Set command
^^^^^^^^^^^

**Function**

GATTC discover characteristics.

**Command**

::

    AT+BLEGATTCCHARDIS=<conn_index>,<srv_index>

**Response**

.. container:: screenoutput

 .. code::

    +BLE:SRVCHAR=<conn_index>,<srv_index>,<char_index>,<char_uuid>,<char_prop>,<char_handle>,<char_value_handle>
    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <srv_index>: service's index starting from 1.

- <char_index>: characteristic's index starting from 1.

- <char_uuid>: characteristic's UUID.

- <char_prop>: characteristic's property

  * 1: characteristic read property
  * 2: characteristic write without response property
  * 4: characteristic write with response property
  * 8: characteristic notify property
  * 16: characteristic indicate property

.. note::

    The BLE connection has to be established first and the service needs to be discovered first.

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1


AT+BLEGATTCWR
-----------------------------------------------------------------------------------
Function: GATTC writes characteristics.

Set command
^^^^^^^^^^^

**Function**

GATTC writes characteristics.

**Command**

::

    AT+BLEGATTCWR=<conn_index>,<srv_index>,<char_index>,[<desc_index>,]<length>

**Response**

.. container:: screenoutput

 .. code::

    >

The symbol > indicates that AT is ready for receiving serial data, and you can enter data now. The client starts the write when it receives <length> bytes.

If the data transmission is successful, AT returns:

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. The range depends on the build configuration.

- <srv_index>: service's index starting from 1.

- <char_index>: characteristic's index starting from 1.

- <desc_index>: optional descriptor index starting from 1.

- <length>: number of bytes to write.

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1
    AT+BLEGATTCWR=0,1,2,4
    // After the symbol ">" shows, enter the 4-byte data, such as "1234". Then the data will be transmitted automatically.


AT+BLEGATTCRD
-----------------------------------------------------------------------------------
Function: GATTC read characteristics.

Set command
^^^^^^^^^^^

**Function**

GATTC read characteristics.

**Command**

::

    AT+BLEGATTCRD=<conn_index>,<srv_index>,<char_index>[,<desc_index>]

**Response**

.. container:: screenoutput

 .. code::

    +BLEGATTCRD:<conn_index>,<len>,<value>
    OK

**Parameters**

- <conn_index>: index of BLE connection. The range depends on the build configuration.

- <srv_index>: service's index starting from 1.

- <char_index>: characteristic's index starting from 1.

- <desc_index>: optional descriptor index starting from 1.

- <len>: number of raw value bytes in the response.

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSRVDIS=0
    AT+BLEGATTCCHARDIS=0,1
    AT+BLEGATTCRD=0,1,1


AT+BLEGATTCSUBSCRIBE
-----------------------------------------------------------------------------------
Function: GATTC subscribe server.

Set command
^^^^^^^^^^^

**Function**

GATTC subscribe server.

**Command**

::

    AT+BLEGATTCSUBSCRIBE=<conn_index>,<ccc_handle>,<value_handle>,<value>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <ccc_handle>: Client Characteristic Configuration Descriptor handle.

- <value_handle>: Characteristic value handle.

- <value>: 1: notification; 2: indication

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCSUBSCRIBE=0,15,14,1


AT+BLEGATTCUNSUBSCRIBE
-----------------------------------------------------------------------------------
Function: GATTC unsubscribe server.

Set command
^^^^^^^^^^^

**Function**

GATTC unsubscribe server.

**Command**

::

    AT+BLEGATTCUNSUBSCRIBE=<conn_index>,<value_handle>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

- <value_handle>: Characteristic value handle.

**Example**

::

    AT+BLEINIT=1 // Role: client
    AT+BLECONN=0,"11:22:33:44:55:66",0,10
    AT+BLEGATTCUNSUBSCRIBE=0,14

AT+BLETXPWR
-----------------------------------------------------------------------------------
Function: Query/set BLE TX power.

Query command
^^^^^^^^^^^^^

**Function**

Query BLE TX power.

**Command**

::

    AT+BLETXPWR?

**Response**

.. container:: screenoutput

 .. code::

    +BLETXPWR:<tx_power> Range: [0,20].
    OK

Set command
^^^^^^^^^^^

**Function**

Set BLE TX power.

**Command**

::

    AT+BLETXPWR=<tx_power>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <tx_power>: tx power

**Example**

::

    AT+BLEINIT=1 // or AT+BLEINIT=2
    AT+BLETXPWR=10

AT+BLESECPARAM
-----------------------------------------------------------------------------------
Function: Set/query BLE security parameter

Query command
^^^^^^^^^^^^^

**Function**

Query BLE security parameter.

**Command**

::

    AT+BLESECPARAM?

**Response**

.. container:: screenoutput

 .. code::

    +BLESECPARAM:<security parameter>,<security level>,<bond>
    OK

Set command
^^^^^^^^^^^

**Function**

Set BLE security parameter.

**Command**

::

    AT+BLESECPARAM=<security parameter>[,<security level>[,<bond>]]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <security parameter>: security parameter

    - 0: BT_SMP_IO_DISPLAY_ONLY
    - 1: BT_SMP_IO_DISPLAY_YESNO
    - 2: BT_SMP_IO_KEYBOARD_ONLY
    - 3: BT_SMP_IO_NO_INPUT_OUTPUT
    - 4: BT_SMP_IO_KEYBOARD_DISPLAY

- <security level>: security level (optional)
    - BT_SECURITY_L1   1 : Level 1: No encryption and no authentication.
    - BT_SECURITY_L2   2 : Level 2: Encryption and no authentication (no MITM).
    - BT_SECURITY_L3   3 : Level 3: Encryption and authentication (MITM).
    - BT_SECURITY_L4   4 : Level 4: Authenticated Secure Connections and 128-bit key.
    - For the security level parameter, it is generally recommended to set it to BT_SECURITY_L1 or leave it unset. Once the security level is configured, if the AT+BLESECSTART command needs to be used, the sec_level parameter in AT+BLESECSTART must be greater than or equal to the security level set by AT+BLESECPARAM.

- <bond>: whether to store credentials after pairing (optional, default: 1)
    - 0: Pairing only — establish encrypted connection but do **not** save keys (LTK/IRK) to storage. The peer must re-pair after reconnection.
    - 1: Bonding — save keys to persistent storage so the encrypted connection can be restored after reconnection without re-pairing.

**Example**

::

    AT+BLEINIT=1 // or AT+BLEINIT=2
    AT+BLESECPARAM=4         // BT_SMP_IO_KEYBOARD_DISPLAY, bonding (default)
    AT+BLESECPARAM=4,1,0     // BT_SMP_IO_KEYBOARD_DISPLAY, pairing only (no credential storage)

AT+BLESECCANNEL
-----------------------------------------------------------------------------------
Function: BLE cancel pairing.

Set command
^^^^^^^^^^^

**Function**

BLE cancel pairing.

**Command**

::

    AT+BLESECCANNEL=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

**Example**

::

    AT+BLESECCANNEL=0

AT+BLESECPASSKEYCONFIRM
-------------------------------------------
Function: BLE pairing passkey confirm.

Set command
^^^^^^^^^^^

**Function**

BLE pairing passkey confirm .

**Command**

::


    AT+BLESECPASSKEYCONFIRM=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

**Example**

::

    AT+BLESECPASSKEYCONFIRM=0

AT+BLESECPAIRINGCONFIRM
-------------------------------------------
Function: BLE pairing passkey confirm.

Set command
^^^^^^^^^^^

**Function**

BLE pairing confirm.

**Command**

::

    AT+BLESECPAIRINGCONFIRM=<conn_index>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].

**Example**

::

    AT+BLESECPAIRINGCONFIRM=0

AT+BLESECPASSKEY
-------------------------------------------
Function: BLE pairing pass entry.

Set command
^^^^^^^^^^^

**Function**

BLE pairing pass entry.

**Command**

::

    AT+BLESECPASSKEY=<conn_index>,<passkey>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].
- <passkey>: pairing passkey. Range: [0,999999].

**Example**

::

    AT+BLESECPASSKEY=0,123456

AT+BLESECGETLTKLIST
-------------------------------------------
Function: Query BLE paired deviceList.


Query command
^^^^^^^^^^^^^

**Function**

Query BLE paired deviceList.

**Command**

::

    AT+BLESECGETLTKLIST?

**Response**

.. container:: screenoutput

 .. code::

    +BTADDR 12:34:56:78:00:11 (public) LTK:01234567890123456789012345678900
    OK

AT+BLESECUNPAIR
-------------------------------------------
Function: BLE unpairing.

Set command
^^^^^^^^^^^

**Function**

BLE unpairing.

**Command**

::

    AT+BLESECUNPAIR=<address>,<addrtype>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <addr>: BLE address.
- <addr_type>: BLE address type.

**Example**

::

    AT+BLESECUNPAIR="12:34:56:78:00:12",0


AT+BLESECSTART
-------------------------------------------
Function: BLE start pairing.

Set command
^^^^^^^^^^^

**Function**

BLE start pairing.

**Command**

::

    AT+BLESECSTART=<conn_index>,<sec_level>

**Response**

.. container:: screenoutput

 .. code::

    OK

If error in pairing

.. container:: screenoutput

 .. code::

    +BLE:PAIRINGFAILED: <addr>

    +BLEDISCONN:<conn_index>,<addr>

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].
- <sec_level>: Security level. Range: [0,4].

    - 0: BT_SECURITY_L0, Only for BR/EDR special cases, like SDP.
    - 1: BT_SEC_LEVEL_1, No encryption and no authentication.
    - 2: BT_SEC_LEVEL_2, Encryption and no authentication (no MITM).
    - 3: BT_SEC_LEVEL_3, Encryption and authentication (MITM).
    - 4: BT_SEC_LEVEL_4, Authenticated Secure Connections and 128-bit key.

**Example**

::

    AT+BLESECSTART=0,4


AT+BLEBASINIT
-------------------------------------------
**Function**

Initialize the Bluetooth BAS profile.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEBASINIT

**Response**

.. container:: screenoutput

 .. code::

    OK


AT+BLEBASDEINIT
-------------------------------------------
**Function**

Deinitialize the Bluetooth BAS profile.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEBASDEINIT

**Response**

.. container:: screenoutput

 .. code::

    OK


AT+BLEBASLVLGET
-------------------------------------------
Function: Query BLE BAS level.


Query command
^^^^^^^^^^^^^

**Function**

Query BLE BAS level.

**Command**

::

    AT+BLEBASLVLGET?

**Response**

.. container:: screenoutput

 .. code::

    +BLEBASLEVEL:100 (level)
    OK


AT+BLEBASLVLSET
-------------------------------------------------
**Function**

Set BLE BAS level.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEBASLVLSET=<conn idx>,<level>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- <conn_index>: index of BLE connection. Range: [0,9].
- <level>: battery level. Range: [0,100].


**Example**

::

    AT+BLEBASLVLSET=0,100


AT+BLEIASINIT
-------------------------------------------
**Function**

Initialize the Bluetooth IAS profile.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEIASINIT

**Response**

.. container:: screenoutput

 .. code::

    OK


AT+BLEIASDEINIT
-------------------------------------------
**Function**

Deinitialize the Bluetooth IAS profile.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEIASDEINIT

**Response**

.. container:: screenoutput

 .. code::

    OK

AT+BLEDISINIT
-------------------------------------------------
**Function**

Initialize the Bluetooth DIS profile.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEDISINIT=<pnp_vid_src>,<pnp_vid>,<pnp_pid>,<pnp_ver>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<pnp_vid_src>**
    - Range: <0,255>
- **<pnp_vid>**
    - Range: <0,65535>
- **<pnp_pid>**
    - Range: <0,65535>
- **<pnp_ver>**
    - Range: <0,65535>

**Example**

::

    AT+BLEDISINIT=100,101,102,103


AT+BLEDISDEINIT
-------------------------------------------
**Function**

Deinitialize the Bluetooth DIS profile.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEDISDEINIT

**Response**

.. container:: screenoutput

 .. code::

    OK

AT+BLEDISSET
-------------------------------------------------
**Function**

Set the Bluetooth DIS profile.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLEDISSET=<parameter_name>,<parameter_value>,<parameter_len>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<parameter_name>**:
    - "manuf": Manufacturer Name String
    - "model": Model Number String
    - "serial": Serial Number String
    - "fw": Firmware Revision String
    - "hw": Hardware Revision String
    - "sw": Software Revision String
- **<parameter_value>**
- **<parameter_len>** Range: [0,21].


**Example**

::

    AT+BLEDISSET="manuf","BL61x",5

AT+BLESETGAPAPPEARANCE
-------------------------------------------------
**Function**

SET the Bluetooth GAP APPEARANCE

Setup command
^^^^^^^^^^^^^^^

**Command**

::

    AT+BLESETGAPAPPEARANCE=<parameter_value>

**Response**

.. container:: screenoutput

 .. code:: text

    OK

Parameters
^^^^^^^^^^^^^^

- **<parameter_value>** Range: [0,65535].


Example
^^^^^^^^

::

    AT+BLESETGAPAPPEARANCE=0

======================================================================================
Low power AT commands
======================================================================================
.. table::
    :widths: 30,70
    :width: 100%
    :align: center

    +---------------------------+----------------------------------------------------------------------------------------------+
    | Instruction               | Description                                                                                  |
    +===========================+==============================================================================================+
    | `AT+PWR`_                 | Configure power mode                                                                         |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SLEEPWKCFG`_          | Configure the GPIO wakeup source and trigger level for Light-sleep                           |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SLWKIO`_              | Configure GPIO as wakeup source                                                              |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+DEWKIO`_              | Delete GPIO as wakeup source                                                                 |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SLWKTIMER`_           | Configure timer as wakeup source                                                             |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+GET_AP_DTIM`_         | Query the current DTIM setting obtained by the STA                                           |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+GET_TWT_SUPPORTED`_   | Query whether TWT (Target Wake Time) is supported by the current firmware/platform           |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+PWR_CLEAR`_           | Clear/reset the internal power statistics/counters used by ``PWR_GET``                       |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+PWR_GET`_             | Get the current averaged power value (unit defined by implementation)                        |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SLWKDTIM`_            | Configure DTIM                                                                               |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SLCLDTIM`_            | Delete DTIM config                                                                           |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+TWT_PARAM`_           | Setup TWT parameters                                                                         |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+TWT_SLEEP`_           | Enter TWT low power                                                                          |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+TWT_TEARDOWN`_        | Tear down TWT                                                                                |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+TWT_STATUS`_          | Get TWT status                                                                               |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+LP_INTERVAL_GET`_     | Query the station listen interval value for power saving mode                                |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+START_KEEPALIVE`_     | Start sending keepalive frames                                                               |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+STOP_KEEPALIVE`_      | Stop sending keepalive frames                                                                |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+GET_CLOCK`_           | Get the current clock source                                                                 |
    +---------------------------+----------------------------------------------------------------------------------------------+
    | `AT+SET_CLOCK`_           | Set the system clock source                                                                  |
    +---------------------------+----------------------------------------------------------------------------------------------+


Low power AT command description
================================


AT+PWR
-----------------------------------------------------------------------
Function: Configure power mode

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+PWR=<power mode>[,<level>]

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<power mode>**:
   -  0: normal mode.
   -  1: hibernate mode.
   -  2: standby mode.
- **[<level>]**:
   -  In hibernate mode: power level 0-2;
   -  In standby mode: 1 - enable receive broadcast package.

**Example**

::

    AT+PWR=0             // Normal mode
    AT+PWR=1,0           // Hbn mode, level 0.
    AT+PWR=2             // Standby mode
    AT+PWR=2,1           // Standby mode, enable receive broadcast package


AT+SLEEPWKCFG
-------------
Function: Configure the GPIO wakeup source and trigger level for Light-sleep. Requires ``CONFIG_USE_LPAPP=y``. After configuration, enable Light-sleep with ``AT+SLEEP=2``.

Set command
^^^^^^^^^^^

**Command**

::

    AT+SLEEPWKCFG=<wakeup_source>,<gpio>,<level>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<wakeup_source>**: Wakeup source. Fixed at 2 for GPIO wakeup.
- **<gpio>**: GPIO number. Available pins depend on the chip package: QFN40/QFN40M provides GPIO 0-3, 10-17, 20-22 and 27-30; QFN56 provides GPIO 0-34. The selected pin must not be used by Flash, PSRAM or another function. GPIO 16 and 17 are unavailable for GPIO wakeup when used by an external 32 kHz crystal.
- **<level>**: Trigger level. 0: low; 1: high. GPIO 16-19 are AON GPIOs and support both levels. The remaining GPIOs are PDS GPIOs and support high-level wakeup only. The trigger level must be held for at least 100 μs.

Each command configures one GPIO. The setting is not retained across resets. This command and ``AT+SLWKIO`` override each other; the last setting takes effect.

**Example**

::

    AT+SLEEPWKCFG=2,28,1
    OK

    AT+SLEEP=2
    OK


AT+SLWKIO
-----------------------------------------------------------------------
Function: Configure GPIO as wakeup source.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+SLWKIO=<wakeup io>,<trigger mode>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<wakeup io>**: GPIO wakeup IO number. Supported values: 16 or 28
- **<trigger mode>**: wakeup trigger mode

   -  0: Wakeup by high level

.. note::

    The current implementation uses a five-wire SPI low-power solution, so the wakeup method isn't configurable and only supports high-level wakeup.


AT+DEWKIO
-----------------------------------------------------------------------
Function: Delete GPIO as wakeup source.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+DEWKIO=<io>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<io>**: GPIO wakeup IO number.


AT+SLWKTIMER
------------------------------------------------------
Function: Configure timer as wakeup source.

Set command
^^^^^^^^^^^

**Command**

::

    AT+SLWKTIMER=<mode>,<timeouts>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<mode>**: 0: standby mode; 1: hibernate mode
-  **<timeouts>**: Set the wakeup duration in milliseconds. One-time wakeup timer, doesn't enter sleep again after waking up (unless a new wakeup timer is configured again)

**Example**

::

    AT+SLWKTIMER=0,5000                       //Standby mode, Wake up once next 5000ms


AT+GET_AP_DTIM
------------------------------------------------------
Function: Query the current DTIM setting obtained by the STA (as reported by firmware).

Query command
^^^^^^^^^^^^^

**Command**

::

    AT+GET_AP_DTIM?

**Response**

.. container:: screenoutput

 .. code::

    +DTIM:<dtim>
    OK

**Return codes**

- ``OK`` — Query succeeded.
- ``ERROR`` — Query failed.

**Example**

::

    AT+GET_AP_DTIM?
    +DTIM:3
    OK

AT+GET_TWT_SUPPORTED
------------------------------------------------------
Function: Query whether TWT (Target Wake Time) is supported by the current firmware/platform.

Query Command
^^^^^^^^^^^^^
**Command**

::

    AT+GET_TWT_SUPPORTED?

**Response**

.. container:: screenoutput

 .. code::

    +TWT_SUPPORT:<support>
    OK

Where ``<support>`` is:
- ``0`` — Not supported
- ``1`` — Supported

**Return codes**

- ``OK`` — Query succeeded.
- ``ERROR`` — Query failed.

**Example**

::

    AT+GET_TWT_SUPPORTED?
    +TWT_SUPPORT:1
    OK

AT+PWR_CLEAR
------------------------------------------------------
Function: Clear/reset the internal power statistics/counters used by ``PWR_GET``.

Execute command
^^^^^^^^^^^^^^^
**Command**

::

    AT+PWR_CLEAR

**Response**

.. container:: screenoutput

 .. code::

    OK

**Return codes**

- ``OK`` — Operation succeeded.

**Example**

::

    AT+PWR_CLEAR
    OK

AT+PWR_GET
------------------------------------------------------
Function: Get the current averaged power value (unit defined by implementation).

Execute command
^^^^^^^^^^^^^^^
**Command**

::

    AT+PWR_GET

**Response**

.. container:: screenoutput

 .. code::

    +AVERAGE PWR:<value>
    OK

**Return codes**

- ``OK`` — Query succeeded.

**Example**

::

    AT+PWR_GET
    +AVERAGE PWR:1969
    OK

AT+SLWKDTIM
------------------------------------------------------
Function: Configure DTIM as wakeup source

Set command
^^^^^^^^^^^

**Command**

::

    AT+SLWKDTIM=<dtim>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **<dtim>**: Set the wakeup DTIM.

  - ``0``: Wake at every beacon (default; best compatibility, lowest latency).
  - ``1``: Wake at every DTIM (standards-compliant power save; no broadcast and multicast packet loss expected).
  - ``2…10``: Wake once every N DTIMs (stronger power saving; increased latency; broadcast and multicast packets may be missed).

.. Note::

   - Standards compliance:

    With ``<dtim>=0`` or ``1``, behavior is 100% standards-compliant and shouldn't lose broadcast and multicast packets by design.

   - Average reception ratio:

    For ``<dtim> ≥ 2``, the STA is awake for roughly ``1/<dtim>`` of DTIM opportunities:

     - ``<dtim>=2``: ~50% received on average.
     - ``<dtim>=3``: ~33% received on average.
     - In general, received ≈ 1/N, missed ≈ 1 − 1/N.

   - Broadcast/Multicast impact:

    With ``<dtim> ≥ 2``, Broadcast/Multicast (for example, ARP, mDNS/LLMNR, discovery protocols) may be missed. Ensure the application tolerates this.

   - AP-defined DTIM:

    The DTIM period is configured by the AP, not by the STA.

    Effective wake interval is approximately:

     ::

         WakeInterval ≈ N × (AP's DTIM period in beacons) × BeaconInterval

     Example (BeaconInterval = 100 ms):

     - AP DTIM = 1, ``<dtim>=3`` → ~ ``3 × 1 × 100 ms = 300 ms``
     - AP DTIM = 2, ``<dtim>=3`` → ~ ``3 × 2 × 100 ms = 600 ms``

   - Wake point restriction:

    When ``<dtim> > 0``, firmware must wake only at DTIM, not at arbitrary beacons.

   - Selection guidance:

     - Low latency/high reliability: use ``0`` or ``1``.
     - Power focused and tolerant of delay/loss: consider ``2…3`` (or higher) after validation.

**Return codes**

- ``OK`` — Command accepted.
- ``ERROR`` — Parameter out of range or invalid state.

**Example**

::

    AT+SLWKDTIM=10                      // Set dtim10 for wakeup.


AT+SLCLDTIM
------------------------------------------------------
Function: Delete DTIM config

Set command
^^^^^^^^^^^

**Command**

::

    AT+SLCLDTIM

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    AT+SLCLDTIM


AT+TWT_PARAM
------------------------------------------------------
Function: Setup TWT parameters.

Set command
^^^^^^^^^^^

**Command**

::

    AT+TWT_PARAM=<setup type>,<flow type>,<exponent>,<wakeup duration>,<wake interval mantissa>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

-  **Setup type (s):** 0: REQUEST, 1: SUGGEST, 2: DEMAND.
-  **Flow type (t):** 0: ANNOUNCED TWT, 1: UNANNOUNCED TWT. Only supports unannounced TWT.
-  **Wake Interval Exponent:** Specifies the wake interval
-  **Wake Duration (n):** Minimum wake duration in microseconds.
-  **Wake Interval Mantissa (m):** Mantissa value for precise interval adjustments.
-  **Service Period (SP):** SP = WakeDuration * 256us.
-  **Wakeup Interval:** Wakeup Interval = wake_int_mantissa << WakeIntervalExponent us.

**Example**

::

    AT+TWT_PARAM=1,1,13,128,1000                       //SP = 32.768 ms, Wake Interval = 8.192 seconds:


.. note::

   -  REQUEST setup type: The target wake time field of the TWT element is set to 0 as the responding STA/AP specifies the target wake time value in this case. Other fields are suggested by requesting STA.
   -  SUGGEST setup type: TWT requesting STA will suggest the target wake time and other parameters during setup. Responding STA may / may not accommodate the suggested value. TWT Connection will still be accepted with values suggested by requesting STA or the values provided by responding STA.
   -  DEMAND setup type: TWT requesting STA will demand the target wake time and other parameters during setup. If responding STA can't accommodate the suggested value, TWT setup will fail.

   - Equation to calculate Service Period:

     ``Service Period (SP) = (<wakeup duration>/10) ms``

     - Example:
       ``AT+TWT_PARAM=1,1,13,128,1000`` → ``SP = (128/10) = 12.8 ms``

   - Equation to calculate TWT Wake Interval:

     ``TWT Wake Interval = ((2^<exponent>)/<wake interval mantissa>) s``

     - Example:
       ``AT+TWT_PARAM=1,1,13,128,1000`` → ``TWT Wake Interval = ((2^12)/1000) = 8.192 s``



AT+TWT_SLEEP
------------------------------------------------------
Function: Enter TWT low power

Set command
^^^^^^^^^^^

**Command**

::

    AT+TWT_SLEEP

**Response**

.. container:: screenoutput

 .. code::

    OK

**Example**

::

    AT+TWT_SLEEP


AT+TWT_TEARDOWN
-----------------------------------------------
Function: Tear down the Target Wake Time (TWT) session.

Set command
^^^^^^^^^^^

**Command**

::

    AT+TWT_TEARDOWN=<neg_type>,<all_twt>[,<flow_id>]

**Response**

.. container:: screenoutput

 .. code::

    OK

or

.. container:: screenoutput

 .. code::

    ERROR

**Parameters**

- **<neg_type>**: TWT negotiation type.

   - 0: Individual negotiation (TWT teardown will be performed for the specified TWT flow).
   - 1: Negotiate TWT teardown on the next wake TBTT (Target Beacon Transmission Time). Currently not supported.

- **<all_twt>**: Specifies whether to tear down all TWT flows.

   - 0: Tear down only the specified TWT flow (specified by <flow_id> parameter).
   - 1: Tear down all existing TWT flows.

- **<flow_id>**: The TWT flow ID to be torn down. This parameter is required when <all_twt> is set to 0.

.. note::

    -  Internal RC errors can result in wake interval inaccuracies (for example, 60 ms deviation over 30 seconds).
    -  External Oscillator Requirement: Testing must be conducted on boards with external crystal oscillators to minimize RTC clock deviation.
    -  Router Compatibility: Use a TWT-compatible router for testing (for example, TP-Link AX5400).
    -  Currently, only Individual negotiation type (0) is supported.
    -  When <all_twt>=1, the <flow_id> parameter isn't needed.
    -  The device must be in TWT mode before using this command.

**Example**

::

    // Tear down a specific TWT flow with ID 1
    AT+TWT_TEARDOWN=0,0,1

    // Tear down all TWT flows
    AT+TWT_TEARDOWN=0,1


AT+TWT_STATUS
-----------------------------------------------------------------------
Function: Query current TWT (Target Wake Time) session status.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+TWT_STATUS?

**Response**

If TWT is active:

.. container:: screenoutput

 .. code::

    +TWT:ACTIVE:<flow_id>,<flow_type>,<flow_type_str>,<wake_int_exp>,<min_wake_dur>,<wake_int_mantissa>

    OK

If no active TWT session:

.. container:: screenoutput

 .. code::

    +TWT:INACTIVE

    OK

**Parameters**

- **<flow_id>**: ID of the TWT flow
- **<flow_type>**: Type of TWT flow (0 for Announced, 1 for Unannounced)
- **<flow_type_str>**: Text description of flow type ("ANNOUNCED" or "UNANNOUNCED")
- **<wake_int_exp>**: Wake interval exponent
- **<min_wake_dur>**: Minimum TWT wake duration
- **<wake_int_mantissa>**: Wake interval mantissa

**Example**

::

    AT+TWT_STATUS?

    +TWT:ACTIVE:0,1,UNANNOUNCED,10,255,512

    OK


AT+LP_INTERVAL_GET
-----------------------------------------------------------------------
Function: Query the station listen interval value for power saving mode.

Query Command
^^^^^^^^^^^^^^^

**Command**

::

    AT+LP_INTERVAL_GET

**Response**

.. container:: screenoutput

 .. code::

    +LP INTERVAL:<interval>

    OK

**Parameters**

-  **<interval>**: Listen interval value, specified as how often the STA wakes up to listen to beacon frames when in power save mode.


AT+START_KEEPALIVE
-----------------------------------------------------------------------
Function: Start sending Null data frames at regular intervals to maintain AP connection.

Set command
^^^^^^^^^^^^^^^

**Command**

::

    AT+START_KEEPALIVE=<period>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<period>**: The interval between Null data frame transmissions, in seconds.

.. note::

    - This command creates a timer that periodically sends Null data frames to the connected AP to prevent connection timeout during periods of inactivity.
    - This can be useful for maintaining connection with APs that have aggressive client timeout settings.
    - The feature will only work when connected to an AP.

**Example**

::

    AT+START_KEEPALIVE=30

    OK

AT+STOP_KEEPALIVE
-----------------------------------------------------------------------
Function: Stop the periodic Null data frame transmission.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+STOP_KEEPALIVE

**Response**

.. container:: screenoutput

 .. code::

    OK

.. note::

    - This command stops the timer created by AT+START_KEEPALIVE.
    - If no keepalive timer is active, the command will still return OK.

**Example**

::

    AT+STOP_KEEPALIVE

    OK


AT+GET_CLOCK
-----------------------------------------------------------------------
Function: Get current clock source.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+GET_CLOCK

**Response**

.. container:: screenoutput

 .. code::

    +GET_CLOCK:<source>

    OK

**Parameters**

- **<source>**: Current clock source ID.

   - 1: RC as the RTC clock source
   - 2: Passive crystal oscillator as the RTC clock source
   - 3: Active crystal oscillator as the RTC clock source

**Example**

::

    AT+GET_CLOCK

    // Response
    +GET_CLOCK:1

    OK

AT+SET_CLOCK
-----------------------------------------------------------------------
Function: Set system clock source.

Execute command
^^^^^^^^^^^^^^^

**Command**

::

    AT+SET_CLOCK=<source>

**Response**

.. container:: screenoutput

 .. code::

    OK

**Parameters**

- **<source>**: Clock source to set.

   - 1: RC as the RTC clock source
   - 2: Passive crystal oscillator as the RTC clock source
   - 3: Active crystal oscillator as the RTC clock source

.. note::

    - Changing the clock source may affect system performance and power consumption.
    - Some clock sources may not be available in certain power modes.

**Example**

::

    AT+SET_CLOCK=1

    // Response
    OK


===========================
Set up secure communication
===========================
This section walks you through embedding certificates into firmware using ROMFS, setting up a local HTTPS server, configuring MQTT services with TLS authentication, and verify MQTT TLS connectivity between devices and HiveMQ brokers.


Embed certificates with ROMFS
=============================

Integrate certificate files into the firmware by embedding them within a ROMFS (Read Only Memory File System) partition. This enables the device to securely access essential credentials such as CA certificates and private keys at runtime, supporting secure operations including authentication and encrypted communication.

1. Create the ROMFS directory and add certificate files

   Create a folder named ``romfs``, and place the required certificate files inside it. The directory structure should look like this:

   .. code-block:: bash

      romfs$
        ca_01.crt
        cert_01.crt
        private_01.key

2. Generate ``romfs.bin`` using the ``genromfs`` tool

   Use the ``genromfs`` tool located in the SDK directory to generate the binary file. To automate this step, add the following command to your ``Makefile``:

   .. code-block:: make

      $(shell ./tools/genromfs -d romfs/ -f ./build/build_out/romfs.bin)

3. Configure the flash settings

   Open the ``flash_prog_cfg.ini`` file and add a new section for the ROMFS partition. Include the path to the generated binary and specify the flash address:

   .. code-block:: ini

      #media factory
      [romfs]
      filedir = ./build/build_out/romfs.bin
      address = 0x378000

   Make sure the ``address`` value matches the media partition address defined in the partition table.

4. Locate the partition table

   The AT 2.0 examples use ``config/partition_cfg_4M.toml``.
   Use the ``media`` address from the partition table selected by ``CONFIG_OVERRIDE_PTFILE``.
   Other projects may use a board partition table, for example:

   - ``bsp/board/<chip_name>/config/partition_cfg_4M.toml``
   - ``bsp/board/<chip_name>/config_8M/partition_cfg_8M.toml``

5. Flash the firmware including ``romfs.bin``

   Run the firmware flashing command to download the firmware and the ``romfs.bin`` file into the chip:

   .. code-block:: bash

      make flash CHIP=bl616 COMX=<com_port>



Set up a local HTTPS server
===========================

Set up a local HTTPS server using Python to enable secure communication and demonstrate the configuration of modules for various HTTPS authentication modes. This setup supports testing secure HTTP requests (GET, POST, PUT, HEAD) with different client and server authentication configurations.

Create a file named ``https.py`` and paste the following code:

.. code-block:: python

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

            # Enable server-side SSL with client certificate validation
            self.httpd.socket = ssl.wrap_socket(
                self.httpd.socket,
                certfile=self.certfile,
                keyfile=self.keyfile,
                server_side=True,
                cert_reqs=ssl.CERT_REQUIRED,  # Require client certificate
                ca_certs=self.ca_certs  # Path to CA certs for client verification
            )
            self.thread = None

        def start_server(self):
            if self.thread is None:
                self.thread = threading.Thread(target=self.httpd.serve_forever)
                self.thread.start()
                print(f"Server started at https://{self.server_address[0]}:{self.server_address[1]}")
            else:
                print("Server is already running.")

        def stop_server(self):
            if self.thread isn't None:
                self.httpd.shutdown()
                self.thread.join()
                self.thread = None
                print("Server stopped.")
            else:
                print("Server isn't running.")

    # Example usage:
    if __name__ == "__main__":
        ip = sys.argv[1]
        port = int(sys.argv[2])
        certfile = sys.argv[3]
        keyfile = sys.argv[4]
        ca_certs = sys.argv[5] if len(sys.argv) > 5 else None  # Optional CA certs for client verification

        server = HttpsServer(ip, port, certfile, keyfile, ca_certs)
        server.start_server()

        try:
            input("Press Enter to stop the server...\n")
        finally:
            server.stop_server()


1. Run the HTTPS server with:

   .. code-block:: bash

      python3 https.py 192.168.31.112 4443 lfs/lfs/server_1.crt lfs/lfs/server_1.key lfs/lfs/ca_1.crt


2. HTTPS two-way authentication:

   .. code-block:: bash

      AT+HTTPSSLCFG=0,3,"client_1.crt","client_1.key","ca_1.crt"

3. HTTPS server authentication:

   Comment out the following line in ``https.py`` to disable client verification:

   .. code-block:: python

      cert_reqs=ssl.CERT_REQUIRED  # Require client certificate

   Then use:

   .. code-block:: bash

      AT+HTTPSSLCFG=0,1,,,"ca_1.crt"

4. HTTPS client authentication:

   .. code-block:: bash

      AT+HTTPSSLCFG=0,2,"client_1.crt","client_1.key"

5. HTTPS no authentication:

   Comment out the following line in ``https.py`` to disable client verification:

   .. code-block:: python

      cert_reqs=ssl.CERT_REQUIRED  # Require client certificate

   Then use:

   .. code-block:: bash

      AT+HTTPSSLCFG=0,0


6. HTTPS HEAD request:

   .. code-block:: bash

      AT+HTTPCLIENT=0,1,0,"https://192.168.31.112:4443/"

7. HTTPS GET request:

   .. code-block:: bash

      AT+HTTPCLIENT=0,2,0,"https://192.168.31.112:4443/"

8. HTTPS POST request:

   .. code-block:: bash

      AT+HTTPCLIENT=0,3,0,"https://192.168.31.112:4443/"

9. HTTPS PUT request:

   .. code-block:: bash

      AT+HTTPCLIENT=0,4,0,"https://192.168.31.112:4443/"



Configure MQTT services with TLS authentication
===============================================

Set up a secure local MQTT broker using Mosquitto and demonstrate the configuration of modules for publishing and subscribing to MQTT topics with various authentication options.

1. Install Mosquitto

   Install the Mosquitto MQTT broker on your system:

   .. code-block:: bash

      sudo apt install mosquitto

2. Set MQTT user password

   Create a password file and set a password for the user ``bflb``:

   .. code-block:: bash

      mosquitto_passwd -c /etc/mosquitto/passwd bflb

   Enter the password twice when prompted. For example:

   .. code-block:: text

      12345678

3. Configure certificates

   Copy the required certificate and key files to the Mosquitto configuration directory:

   .. code-block:: bash

      cp {case_path}/lfs/lfs/server_1.crt /etc/mosquitto/server_1.crt
      cp {case_path}/lfs/lfs/server_1.key /etc/mosquitto/server_1.key
      cp {case_path}/lfs/lfs/ca_1.crt /etc/mosquitto/ca_1.crt

4. Start the MQTT service

   Launch the Mosquitto broker with your configuration file:

   .. code-block:: bash

      mosquitto -c /etc/mosquitto/mosquitto.conf

5. Subscribe to a topic from PC

   Use the following command to subscribe to a topic securely:

   .. code-block:: bash

      mosquitto_sub -h 192.168.31.156 -u bflb -P 12345678 \
      --cafile lfs/lfs/ca_1.crt --cert lfs/lfs/client_1.crt --key lfs/lfs/client_1.key \
      -t "test/topic1" --tls-version tlsv1.2 --insecure

6. MQTT user configuration

   Configure the device with user credentials and certificates:

   .. code-block:: bash

      AT+MQTTUSERCFG=0,4,"BL001","bflb","12345678","client_1.crt","client_1.key","ca_1.crt"

7. Connect to MQTT broker

   Connect the device to the MQTT broker:

   .. code-block:: bash

      AT+MQTTCONN=0,"192.168.31.156",8883,0

8. Publish a message

   Publish a message to a topic from the device:

   .. code-block:: bash

      AT+MQTTPUB=0,"test/topic1","This is a MQTT test",2,0

9. Subscribe to a topic

   Subscribe to a topic from the device:

   .. code-block:: bash

      AT+MQTTSUB=0,"test/topic2",0
10. Publish a message from PC

    Use the following command to publish a message to the broker from your PC:

    .. code-block:: bash

       mosquitto_pub -h 192.168.31.156 -p 8883 -u bflb -P 12345678 \
       --cafile lfs/lfs/ca_1.crt --cert lfs/lfs/client_1.crt --key lfs/lfs/client_1.key \
       -t "test/topic2" -m "Hello MQTT" --tls-version tlsv1.2 --insecure



Verify MQTT TLS connectivity between devices and HiveMQ brokers
===================================================================
Verify MQTT TLS connectivity between devices and HiveMQ brokers using both serverless and starter plans. Demonstrate the configuration of one-way and two-way TLS authentication, set up Server Name Indication (SNI), and perform publish/subscribe operations to validate secure communication.

Verification steps for the serverless version
---------------------------------------------

1. Download the broker Root CA certificate from HiveMQ (``isrgrootx1.pem``) and place it in:

   .. code-block:: bash

      examples/spi_wifi/lfs/lfs/isrgrootx1.pem

2. Rebuild the project and flash the image:

   .. code-block:: bash

      cd examples/spi_wifi/
      make

   Flash the image using the firmware flashing command for your chip.

3. Create a broker in the HiveMQ web console under the serverless plan. Set credentials:

   - Username: ``BL_test_0``
   - Password: ``BL123456``
   - Permissions: Publish & Subscribe

   Refer to HiveMQ documentation for detailed steps.

4. Connect the device to the Wi-Fi AP:

   .. code-block:: bash

      AT+CWMODE=1
      AT+CWJAP="8E88",""

5. Configure MQTT user settings (one-way TLS):

   .. code-block:: bash

      AT+MQTTUSERCFG=0,2,"bflb","BL_test_0","BL123456","","","isrgrootx1.pem"

6. Configure MQTT SSL/TLS SNI:

   .. code-block:: bash

      AT+MQTTSNI=0,"8f3ef71da5bf445eb0669e56eecef396.s1.eu.hivemq.cloud"

7. Configure MQTT connection properties:

   .. code-block:: bash

      AT+MQTTCONNCFG=0,120,0,"","",0,0

8. Initiate MQTT connection:

   .. code-block:: bash

      AT+MQTTCONN=0,"8f3ef71da5bf445eb0669e56eecef396.s1.eu.hivemq.cloud",8883,0

9. Subscribe to all topics:

   .. code-block:: bash

      AT+MQTTSUB=0,"#",0

10. Publish a topic message:

    .. code-block:: bash

       AT+MQTTPUB=0,"/test/bflb","What's up guys",0,0

Verification steps for the starter version
------------------------------------------

1. Download the broker Root CA certificate (``isrgrootx1.pem``) and place it in:

   .. code-block:: bash

      examples/spi_wifi/lfs/lfs/isrgrootx1.pem

2. Rebuild the project and flash the image:

   .. code-block:: bash

      cd examples/spi_wifi/
      make

   Flash the image using the firmware flashing command for your chip.

3. Create a broker in the HiveMQ web console under the starter plan. Set credentials:

   - Username: ``BL_test_0``
   - Password: ``BL123456``
   - Permissions: Publish & Subscribe
   - Add ``ca_1.crt`` as the Root CA for verifying device certificates

   Refer to HiveMQ documentation for detailed steps.

4. Connect the device to the Wi-Fi AP:

   .. code-block:: bash

      AT+CWMODE=1
      AT+CWJAP="8E88",""

5. Configure MQTT user settings (two-way TLS):

   .. code-block:: bash

      AT+MQTTUSERCFG=0,4,"changeme","BL_test_0","BL123456","client_1.crt","client_1.key","isrgrootx1.pem"

6. Configure MQTT SSL/TLS SNI:

   .. code-block:: bash

      AT+MQTTSNI=0,"indigosquash-2lk628.a02.usw2.aws.hivemq.cloud"

7. Configure MQTT connection properties:

   .. code-block:: bash

      AT+MQTTCONNCFG=0,120,0,"","",0,0

8. Initiate MQTT connection:

   .. code-block:: bash

      AT+MQTTCONN=0,"indigosquash-2lk628.a02.usw2.aws.hivemq.cloud",8883,0

9. Subscribe to all topics:

   .. code-block:: bash

      AT+MQTTSUB=0,"#",0

10. Publish a topic message:

    .. code-block:: bash

       AT+MQTTPUB=0,"/test/bflb","What's up guys",0,0
