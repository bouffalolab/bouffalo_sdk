# Wi-Fi station

Build from this directory. The default configuration enables all six features listed below. To disable a feature, set its option to `n` when running Make or use **Station example features** in `make menuconfig`.

To add 5 GHz 80 MHz support to the default BL618DG `wifi_sta` configuration,
pass `CONFIG_WIFI_BW_PROFILE_80=y`. Make uses the application and Kconfig defaults
for options omitted from the command. With those defaults, 5 GHz VHT and HE
support 20, 40 and 80 MHz, 5 GHz HT supports up to 40 MHz, and the default
2.4 GHz HT40/HE40 and HE MCS9 limits still apply.

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap \
    BUILD_DIR=build_80m CONFIG_WIFI_BW_PROFILE_80=y
```

To enable 5 GHz 80 MHz and set the HE MCS limit to MCS11 on BL618DG, use
`CONFIG_WIFI_HE_MCS_MAX=0x2`. HE MCS11 requires LDPC.

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap \
    BUILD_DIR=build_80m_mcs11 CONFIG_WIFI_BW_PROFILE_80=y CONFIG_WIFI_HE_MCS_MAX=0x2
```

Select **Wi-Fi bandwidth profile** in **Wi-Fi capabilities**, or set one
of the following options when building:

| Option | 2.4 GHz | 5 GHz on BL618DG |
| --- | --- | --- |
| `CONFIG_WIFI_BW_PROFILE_20=y` | HT20 / HE20 | HT20 / VHT20 / HE20 |
| `CONFIG_WIFI_BW_PROFILE_40=y` | HT40 / HE40 | HT40 / VHT40 / HE40 |
| `CONFIG_WIFI_BW_PROFILE_80=y` | HT40 / HE40 | HT40 / VHT80 / HE80 |

BL616 defaults to the 20 MHz profile and offers 20 MHz and 40 MHz for 2.4 GHz.
BL618DG defaults to the 40 MHz profile and offers 20 MHz, 40 MHz and 5 GHz
80 MHz profiles. BL616CL uses fixed 20 MHz channels.

Use a fresh build directory for a command-line override if an existing build
directory has saved `menuconfig` settings. When migrating from the previous
per-band options, select a profile in a fresh build directory.

```sh
make CHIP=bl616 BOARD=bl616dk
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
```

| Option | Commands and usage |
| --- | --- |
| `CONFIG_STA_TCP` | [TCP client, echo server and scan callback](tcp/README.md) |
| `CONFIG_STA_UDP` | [UDP echo](udp/README.md) |
| `CONFIG_STA_HTTP` | [HTTP client](http/README.md) and DNS lookup |
| `CONFIG_STA_HTTPS` | [HTTPS client](https/README.md) |
| `CONFIG_STA_MQTT` | [MQTT and MQTTS publish/subscribe](mqtt/README.md) |
| `CONFIG_STA_OTA` | [Firmware updates over HTTP or HTTPS](ota/README.md) |
