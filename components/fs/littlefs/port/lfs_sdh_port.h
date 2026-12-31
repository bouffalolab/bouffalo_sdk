#ifndef _LFS_SDH_PORT_H
#define _LFS_SDH_PORT_H

#include "lfs.h"

#if defined(CONFIG_LITTLEFS_SDH_SDCARD)

#include <stdbool.h>
#include <stdint.h>

#include "sdh_sd.h"

#ifdef CONFIG_FREERTOS
#include <FreeRTOS.h>
#include <semphr.h>
#endif

/*
 * LittleFS mounted on a TF card through the SD host controller.
 *
 * One LittleFS block covers one or more 512-byte SD sectors. The LittleFS
 * read/prog sizes must therefore be multiples of the SD sector size.
 */
struct lfs_sdh_context {
    lfs_t lfs;
    struct sd_card_s sd_card;
    struct sdh_host_s sdh_host;
    uint32_t sectors_per_block;
    bool inited;
#ifdef CONFIG_FREERTOS
    SemaphoreHandle_t fs_giant_lock;
#endif
};

lfs_t *lfs_sdh_init(struct lfs_sdh_context *ctx, struct lfs_config *cfg);

/* Explicitly format the card and mount the new filesystem. */
int lfs_sdh_format(struct lfs_sdh_context *ctx, struct lfs_config *cfg);
int lfs_sdh_deinit(struct lfs_sdh_context *ctx);

#endif /* CONFIG_LITTLEFS_SDH_SDCARD */

#endif /* _LFS_SDH_PORT_H */
