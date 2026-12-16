/*
 * Host platform settings for Berkeley SoftFloat 3, as its build/<platform>/platform.h:
 * a little-endian 64-bit host with GCC or Clang (x86-64, AArch64, RISC-V 64).
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RISCV_TLM_SOFTFLOAT_PLATFORM_H
#define RISCV_TLM_SOFTFLOAT_PLATFORM_H

#define LITTLEENDIAN 1

#ifdef __GNUC_STDC_INLINE__
#define INLINE static inline
#else
#define INLINE extern inline
#endif

#define SOFTFLOAT_BUILTIN_CLZ 1
#define SOFTFLOAT_INTRINSIC_INT128 1
#include "opts-GCC.h"

#endif
