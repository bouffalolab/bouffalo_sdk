# Wi-Fi station

Build from this directory. The default configuration enables all six features listed below. To disable a feature, set its option to `n` when running Make or use **Station example features** in `make menuconfig`.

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
