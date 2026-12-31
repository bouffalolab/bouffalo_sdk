# WiFi tcp case


## Support CHIP

| CHIP                      | Remark |
|:-------------------------:|:------:|
| BL602/BL616/BL618/BL618DG |        |

## Compile

- BL616/BL618/BL602

```bash
make -C .. CONFIG_STA_TCP=y CHIP=<chipname> BOARD=<boardname>
```

eg:
```bash
make -C .. CONFIG_STA_TCP=y CHIP=bl616 BOARD=bl616dk
```

For BL616/BL618/BL618DG, the default build uses a balanced TCP profile:
`TCP_SND_BUF=96*TCP_MSS`, `LWIP_HEAP_SIZE=64K`, and no-copy TCP TX pbufs.
BL602 keeps the original low-memory profile.

- BL618DG

```bash
make -C .. CONFIG_STA_TCP=y CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CONFIG_ROMAPI=n
```

### Wi-Fi capabilities

Select the bandwidth profile under **Wi-Fi capabilities**. BL616 defaults
to 20 MHz on 2.4 GHz. BL618DG defaults to 40 MHz on both bands. For
command-line options, see the [station example README](../README.md).
The independent `CONFIG_WIFI_HE_MCS_MAX` setting defaults to `0x1` (MCS9).

## Flash

- BL60x/BL61x

```bash
make -C .. flash CHIP=<chipname> COMX=xxx ## xxx is your com name, chipname is bl602/bl616...
```

## How use wifi tcp test


example
```             
              ))    (                            ____________
    \|/      )))    ((   \|/  \|/               |            |
     |______           ___|____|___             |  Host pc   |
    |       |         |            |            |____________|
    | BLDev |         |   Router   |#<-------->#/            /#
    |_______|         |____________|           /____________/#   
   192.168.1.3         192.168.1.1              192.168.1.2    
                      SSID: BL_TEST
                    Password:12345678
```

### tcp client test

On Linux Host pc run netcat command, listen localhost 3365 port

```bash
$ nc -lp 3365
```

On BL Chips, using <wifi_sta_connect> command connect your WiFi router

```bash
bouffalolab />wifi_sta_connect BL_TEST 12345678
bouffalolab />wifi_tcp_test 192.168.1.2 3365
bouffalolab />tcp client task start ...
Server ip Address : 192.168.1.2:3365
TCP client connect server success!
Press CTRL-C to exit.

```
if connect success, Linux Host pc have receive data the BL Chips send.

### tcp server echo test

On BL Chips start tcp server

```bash
bouffalolab />wifi_sta_connect BL_TEST 12345678
bouffalolab />wifi_tcp_echo_test 3365
bouffalolab />tcp server task start ...
Server ip Address : 0.0.0.0:3365
# host pc connected log
new client connected from (192.168.1.2, 57480)
Press CTRL-C to exit.
recv 7 len data

```

On Linux Host pc using <nc> command connect server:

```bash
$ nc -v 192.168.1.3 3365
Connection to 192.168.1.3 3365 port [tcp/*] succeeded!
123456  # enter something
123456  # echo received data

```

### scan frame callback test

On BL616/BL618/BL618DG, start a scan that receives raw Beacon and Probe
Response frames through the scan callback:

```bash
bouffalolab />wifi_scan_callback
```

The callback copies each accepted frame into a non-blocking queue. A separate
task consumes the copied frames and prints their type, BSSID, frequency, RSSI,
and length. The scan completion log also reports queued and dropped frame
counts.
