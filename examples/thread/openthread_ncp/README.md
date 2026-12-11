# OpenThread NCP/RCP example

OpenThread porting is over `components/wireless/lmac154` module. 

This is an example for OpenThread NCP and RCP example.

  - Communicate with HOST side with UART baud-rate 460800 setting
  - Demonstrate OpenThread NCP/RCP with `pyspinel`, `Wireshark` and `ot-br-posix`.

## Support CHIP

| CHIP        | Remark |
|:-----------:|:------:|
| BL616/BL618 |        |
| BL618DG     | RCP (AP core), verified end-to-end with host `ot-cli` |

## Compile

- BL616/BL618
    ```shell
    make CHIP=bl616 BOARD=bl616dk
    ```

    - Build for OpenThread RCP example
        ```shell
        make CHIP=bl616 BOARD=bl616dk CONFIG_OT_RCP=y CONFIG_OT_NCP=n CONFIG_OT_FTD=n CONFIG_OT_MTD=n
        ```

    - Build for OpenThread NCP example with FTD
        ```shell
        make CHIP=bl616 BOARD=bl616dk CONFIG_OT_RCP=n CONFIG_OT_NCP=y CONFIG_OT_FTD=y CONFIG_OT_MTD=n
        ```

    - Build for OpenThread NCP example with MTD
        ```shell
        make CHIP=bl616 BOARD=bl616dk CONFIG_OT_RCP=n CONFIG_OT_NCP=y CONFIG_OT_FTD=n CONFIG_OT_MTD=y
        ```

- BL618DG (RCP on AP core, `CONFIG_OT_RCP` is selected by default)

    ```shell
    # ninja build (faster)
    make ninja CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap

    # or plain make
    make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
    ```

- OpenThread feature options

  Please free modify OpenThread feature options in `openthread-core-proj-config.h`.

## Flash

```
make flash CHIP=chip_name COMX=xxx # xxx is your com name
```

- BL618DG (AP core, note `CPU_ID=ap`):

    ```shell
    make flash CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap COMX=/dev/ttyUSB0 BAUDRATE=2000000
    ```

    > Flash it **twice** with a `sleep 2` in between. The first flash may
    > occasionally not take effect on this board.

## Test with host `ot-cli` (posix FTD) over RCP

This workflow drives the RCP firmware from a Linux PC running the upstream
`ot-cli` (FTD) via the spinel protocol over UART. It has been verified
end-to-end on BL618DG: network formation (leader), attach of a second
device, and ping. See `docs/openthread_rcp_ot_cli_testing.md` for the full
test guide, results and known issues.

There are two separate builds:

- The **RCP firmware** (this example) is built on the host PC inside
  `examples/thread/openthread_ncp` of the SDK, and flashed to the board.
- The **host `ot-cli`** tool runs on the Linux PC. It is built from the
  same OpenThread sources as this firmware
  (`components/wireless/thread/openthread`, i.e. the thread submodule the
  `openthread_ncp` firmware is compiled against), so host and device stay
  protocol-compatible.

### Build host `ot-cli`

```shell
mkdir -p ~/workspace/ot-host-build && cd ~/workspace/ot-host-build
cmake -DOT_PLATFORM=posix -DOT_APP_CLI=ON -DOT_FTD=ON \
      -DOT_COMMISSIONER=ON -DOT_JOINER=ON \
      -DOT_LOG_LEVEL=DEBG -DOT_LOG_OUTPUT=APP -DOT_TREL=OFF \
      <this sdk>/components/wireless/thread/openthread
make ot-cli -j4        # output: src/posix/ot-cli
```

Notes:

- `-DOT_COMMISSIONER=ON -DOT_JOINER=ON` are required for commissioning
  tests; without them `commissioner start` fails with InvalidCommand.
- `-DOT_LOG_OUTPUT=APP` relies on the `otPlatLog` shim in
  `openthread/src/posix/main.c`, which also prints RCP-forwarded logs
  (`RCP => ...` lines) into the CLI terminal.
- After changing host-side sources in the thread repo
  (`src/lib/spinel/spinel_driver.cpp`, `src/posix/main.c`,
  `src/posix/platform/hdlc_interface.cpp`), re-run `make ot-cli` to pick
  them up.
- The build requires an mbedTLS source tree at
  `components/wireless/thread/openthread/third_party/mbedtls/repo`
  (upstream-style layout, 2.28.x). It is not part of the repo - provide it
  by cloning `mbedtls-2.28.8` there, or by copying the SDK's mbedTLS tree
  (`components/crypto/mbedtls/mbedtls`, 2.28.2, verified working).
### Connect to the RCP

```shell
~/workspace/ot-host-build/src/posix/ot-cli \
  "spinel+hdlc+uart:///dev/ttyUSB0?serial_baudrate=460800&uart-dtr-assert&uart-reset"
```

URL parameters:

- `uart-dtr-assert` (bouffalo extension in `hdlc_interface.cpp`): asserts
  DTR / de-asserts RTS on port open, matching the bouffalo download-circuit
  reset gating.
- `uart-reset` (bouffalo extension): resets the RCP when the port opens so
  host and RCP spinel state machines start in sync.

### Bring up a Thread network (host as leader)

```shell
# in ot-cli, RCP on the bl618dg board
ifconfig up
thread start          # wait ~40s, a lone FTD becomes leader
state
dataset active -x     # print the active dataset in hex
ping <peer ML-EID> 20 4
```

Then configure a second Thread device (e.g. another ot-cli or a
CLI-firmware device) with the same dataset and let it attach:

```shell
# on the second device
dataset set active <host dataset hex>
ifconfig up
thread start
state                 # poll until child/router
ipaddr                # pick the ML-EID (fd:: address without ff:fe00:)
```

> Ordering matters: bring the leader up first and keep it online, then let
> the second device attach. Starting both simultaneously may leave two
> competing leaders.

### Automated regression scripts

`tools/thread_rcp_test/` (requires `python3 + pyserial`) automates the flow
above, including the DTR reset pulse and ot-cli-over-pty handling:

| Script | Purpose |
|---|---|
| `rcp_attach_ping_test.py` | Main regression: leader up, peer injects dataset, attach, ping (N rounds) |
| `commissioning_join_test.py` | Commissioner/Joiner flow (needs ot-cli built with COMMISSIONER/JOINER) |
| `port_probe.py` | Re-locate a USB dongle CLI port after `factoryreset` re-enumeration |

### bl618dg RCP implementation notes

- Do **not** call `lmac154_disableFrameTypeFiltering()`,
  `lmac154_disableRx()` or `lmac154_enableRxPromiscuousMode()` in the RCP
  init on BL618DG: they modify `M154_INT_EN` bits whose layout differs from
  BL616, and reception then silently dies (no `RX_END` events at all). The
  default frame-type filtering already accepts all frame types.
- To receive frames with a foreign source PAN ID (e.g. joiner Discovery
  Requests), set `M154_RX_02.RX_FILTER_BYPASS_SEL` (bit17 @ `0x2C0000C8`)
  directly. Do **not** use the promiscuous-mode APIs for this purpose -
  they break reception on BL618DG as well.

## Test with `pyspinel`

Pyspinel, available on the [pyspinel GitHub repository](https://github.com/openthread/pyspinel), is a Python CLI for the [Spinel](https://openthread.io/platforms/co-processor#spinel_protocol) protocol, used to configure and manage [OpenThread NCPs or RCPs](https://openthread.io/platforms/co-processor). 

> Please refer to [official guide](https://openthread.google.cn/guides/pyspinel) for more detail. 
> **Note:** Pyspinel is only supported for NCP and RCP builds of OpenThread on Linux or MacOS.

- Setup environment and  clone  `pyspinel` 

  ```shell
  # Install python modules
  pip3 install --user pyserial ipaddress
  
  # Clone pyspinel
  git clone https://github.com/openthread/pyspinel.git
  ```

- Run with `pyspinel` 

  ```shell
  # Run with UART device /dev/ttyACM0 and baud-rate 460800
  python3 spinel-cli.py -b 460800 -u /dev/ttyACM0
  
  # Check the device version
  spinel-cli > version
  OpenThread/7e32165be; BL616; Jan 13 2024 00:57:10
  Done
  
  # Check the device mode
  spinel-cli > mode
  rdn
  Done
  ```
  More operations are available with NCP as below.
  
- Attach to a Thread network.

  - Setup a Thread network with a OpenThread command line example

    ```shell
    # Setup active dataset for Thread network as below:
    # Channel: 15
    # PAN ID: 0x6677
    # Network Key: 00112233445566778899aabbccddeeff
    otc dataset set active 0e080000000000000000000300000f35060004001fffe00208dead00beef00cafe0708fddead00beef0000051000112233445566778899aabbccddeeff030a4f70656e54687265616404109ce7b658f9eb6d53275154280792d3df0c0402a0f7f801026677
    
    # Enable interface and start Thread network.
    otc ifconfig up
    otc thread start
    ```

    After this OpenThread command line becomes leader, then operates under `pyspinel` command line

  - Attach NCP to Thread network PAN ID: 0x6677 and ping Leader

    ```shell
    # Configure NCP Thread network information
    spinel-cli > panid 0x6677
    Done
    spinel-cli > networkkey 00112233445566778899aabbccddeeff
    Done
    spinel-cli > channel 15
    Done
    
    # Enable interface and attch to Thread network PAN ID: 0x6677
    spinel-cli > ifconfig up
    Done
    spinel-cli > thread start
    Done
    
    # After a while, NCP attaches to Thread network.
    spinel-cli > state
    child
    Done
    
    # Show IP addresses
    spinel-cli > ipaddr
    fdde:ad00:beef::ff:fe00:801
    fdde:ad00:beef:0:341c:558f:b78d:71f9
    fe80::7062:2b0c:b541:e9be
    Done
    
    # Ping IP address of Leader
    spinel-cli > ping fdde:ad00:beef:0:0:ff:fe00:fc00
    56 bytes from fdde:ad00:beef::ff:fe00:fc00: icmp_seq=30577 hlim=64 time=83ms
    ```


## Configure Wireshark as sniffer with RCP

Wireshark also uses `pyspinel` to communicate with OpenThread RCP, please refer to two pages as below to setup

- [Install and Configure Wireshark](https://openthread.google.cn/guides/pyspinel/wireshark)
- [Packet Sniffing using Extcap](https://openthread.google.cn/guides/pyspinel/sniffer-extcap)

## OpenThread Border Router with RCP

Please refer to these two official guides as below to setup OpenThread Border Router

- [OpenThread Border Router Build and Configuration](https://openthread.google.cn/guides/border-router/build)
- [OpenThread Border Router Web GUI](https://openthread.google.cn/guides/border-router/web-gui)

Since `ot-br-posix` uses UART baud-rate 115200 by default, it needs change `/etc/default/otbr-agent` configuration to use UART baud-rate 460800
```shell
# Default settings for otbr-agent. This file is sourced by systemd

# Options to pass to otbr-agent
OTBR_AGENT_OPTS="-I wpan0 -B wlp4s0 spinel+hdlc+uart:///dev/ttyACM0?uart-baudrate=460800 trel://wlp4s0"
OTBR_NO_AUTO_ATTACH=0
```
