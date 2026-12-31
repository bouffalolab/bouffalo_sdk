/* SPDX-License-Identifier: Apache-2.0 */
#ifndef DUAL_LVGL_H
#define DUAL_LVGL_H

#include "display.h"
#include "lvgl.h"

int dual_lvgl_open(unsigned index, display_t *panel);
lv_display_t *dual_lvgl_get(unsigned index);
void dual_lvgl_close(unsigned index);
void dual_lvgl_finish(unsigned index);

#endif
