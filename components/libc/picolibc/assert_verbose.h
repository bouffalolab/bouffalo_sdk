/*
 * Make Picolibc's assert() report the source location when
 * CONFIG_ASSERT_VERBOSE is enabled.
 *
 * Picolibc's assert.h expands assert() to __assert_no_args() unless
 * __ASSERT_VERBOSE is defined, while the pinned toolchain's picolibc.h
 * undefines it. Including picolibc.h first consumes its #pragma once so
 * defining __ASSERT_VERBOSE here survives the later include from assert.h.
 *
 * Pre-included with -imacros by cmake/toolchain.cmake.
 */

#ifndef BFLB_PICOLIBC_ASSERT_VERBOSE_H
#define BFLB_PICOLIBC_ASSERT_VERBOSE_H

#include <picolibc.h>

#undef __ASSERT_VERBOSE
#define __ASSERT_VERBOSE 1

#endif /* BFLB_PICOLIBC_ASSERT_VERBOSE_H */
