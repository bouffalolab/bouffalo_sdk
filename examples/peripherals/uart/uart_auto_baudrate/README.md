# uart_auto_baudrate


## Support CHIP

| CHIP        | Remark                                          |
|:-----------:|:-----------------------------------------------:|
| BL616/BL618 |                                                 |
| BL618DG     |                                                 |
| BL616CL     |                                                 |
| BL602P      |                                                 |

## Compile

- BL616/BL618

```
make CHIP=bl616 BOARD=bl616dk
```

- BL618DG

```
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=np
```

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
