/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_media.h"
#include "app_sd_monitor.h"
#include "shell.h"

#define DBG_TAG "MSC_READER"
#include "log.h"

static const char *app_cli_card_state_name(
    enum sd_monitor_card_state state)
{
    switch (state) {
        case SD_MONITOR_CARD_ABSENT:
            return "absent";
        case SD_MONITOR_CARD_ATTACHING:
            return "attaching";
        case SD_MONITOR_CARD_READY:
            return "ready";
        default:
            return "unknown";
    }
}

int shell_msc_status(int argc, char **argv)
{
    struct app_msc_media_info info;
    struct app_sd_monitor_status monitor_status;

    (void)argv;
    if (argc != 1) {
        LOG_E("usage: msc_status\r\n");
        return -1;
    }
    if (!app_media_get_info(&info) ||
        !app_sd_monitor_get_status(&monitor_status)) {
        LOG_E("failed to read MSC media status\r\n");
        return -1;
    }

    LOG_I("MSC status: sd_state=%s failures=%u/%u "
          "sd_initialized=%u sd_bus_width=%u sd_clock=%u present=%u "
          "ready=%u write_protected=%u generation=%u blocks=%u "
          "block_size=%u capacity_bytes=%llu\r\n",
          app_cli_card_state_name(monitor_status.card_state),
          (unsigned int)monitor_status.failure_count,
          (unsigned int)SD_MONITOR_REMOVE_FAILURE_LIMIT,
          (unsigned int)monitor_status.sd_initialized,
          (unsigned int)monitor_status.sd_bus_width,
          (unsigned int)monitor_status.sd_bus_clock_hz,
          (unsigned int)info.present, (unsigned int)info.ready,
          (unsigned int)info.write_protected,
          (unsigned int)info.generation, (unsigned int)info.block_count,
          (unsigned int)info.block_size,
          (unsigned long long)info.block_count * info.block_size);
    return 0;
}
SHELL_CMD_EXPORT_ALIAS(shell_msc_status, msc_status, show MSC media status.);
