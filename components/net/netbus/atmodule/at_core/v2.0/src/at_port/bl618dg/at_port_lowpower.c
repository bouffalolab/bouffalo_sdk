#include "at_main.h"
#include "at_port.h"
#include "bl618dg_pm.h"
#ifdef CONFIG_LPAPP
#include "bflb_gpio.h"
#include "bl_lp.h"
#endif

void at_port_deep_sleep(uint32_t sleep_time_ms)
{
    pm_hbn_mode_enter(PM_HBN_LEVEL_0, (uint64_t)sleep_time_ms * 32768 / 1000);
}

#ifdef CONFIG_LPAPP
int at_port_sleep_wakeup_config(int gpio, int level)
{
    /* The LP driver retains this configuration pointer. */
    static lp_gpio_cfg_type wake_io_cfg;

    if (gpio < 0 || gpio >= GPIO_PIN_MAX) {
        return -1;
    }

    wake_io_cfg = (lp_gpio_cfg_type) {
        .io_ie = (uint64_t)1 << gpio,
        .io_wakeup_unmask = (uint64_t)1 << gpio,
    };
    if (gpio <= 7) {
        wake_io_cfg.io_0_7_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else if (gpio <= 15) {
        wake_io_cfg.io_8_15_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else if (gpio <= 23) {
        wake_io_cfg.io_16_23_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else if (gpio <= 31) {
        wake_io_cfg.io_24_31_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else if (gpio <= 39) {
        wake_io_cfg.io_32_39_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else if (gpio <= 47) {
        wake_io_cfg.io_40_47_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    } else {
        wake_io_cfg.io_48_52_trig_mode =
            level ? BL_LP_PDS_IO_TRIG_SYNC_HIGH_LEVEL : BL_LP_PDS_IO_TRIG_SYNC_LOW_LEVEL;
    }

    return bl_lp_io_wakeup_cfg(&wake_io_cfg);
}
#endif
