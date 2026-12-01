/*
 * Copyright (C) 2016-2020 Bouffalo Lab
 */

#ifndef __PICOLIBC_PORT_H__
#define __PICOLIBC_PORT_H__

/*
 * Initialize the boot TLS block reserved by the linker script and point tp at
 * it. This must run before any libc call that accesses errno or another
 * __thread variable, including the pre-scheduler SYSINIT records.
 */
void bflb_picolibc_init_boot_tls(void);

#endif /* __PICOLIBC_PORT_H__ */
