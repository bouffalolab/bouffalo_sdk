#ifndef TICKLESS_DEBUG_H
#define TICKLESS_DEBUG_H

#ifdef TICKLESS_DEBUG
#include <stdio.h>
#include "FreeRTOS.h"

#define tickless_debugf(fmt, ...) printf("[TICKLESS]: " fmt "\r\n", ##__VA_ARGS__)

void tickless_debug_who_wake_me(const char *name, TickType_t ticks);
#else
#define tickless_debugf(...)
#endif

#endif
