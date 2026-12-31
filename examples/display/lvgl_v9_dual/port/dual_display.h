/* SPDX-License-Identifier: Apache-2.0 */
#ifndef DUAL_DISPLAY_H
#define DUAL_DISPLAY_H

#include "display.h"

enum { DUAL_DISPLAY_COUNT = 2 };

int dual_display_init(void);
display_t *dual_display_get(unsigned index);
int dual_display_deinit(void);

#endif
