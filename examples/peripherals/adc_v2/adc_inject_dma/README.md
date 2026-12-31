# adc_inject_dma


## Support CHIP

| CHIP    | Remark |
|:-------:|:------:|
| BL616CL |        |
| BL602P  |        |

## Compile

- BL616CL

```
make CHIP=bl616cl BOARD=bl616cldk
```

- BL602P

```
make CHIP=bl602p BOARD=bl602pdk
```

## Flash

```
make flash CHIP=chip_name COMX=xxx # xxx is your com name
```
