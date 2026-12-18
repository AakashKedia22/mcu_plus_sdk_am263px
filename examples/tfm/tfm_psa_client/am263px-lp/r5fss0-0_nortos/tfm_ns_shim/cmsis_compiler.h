/*
 * Minimal replacement for TF-M's CMSIS cmsis_compiler.h on the AM263Px R5F.
 *
 * The CMSIS copy exported with TF-M has no TI Arm Clang R-profile support.
 * The NS mailbox headers only need alignment/barrier helpers, so this shim
 * (first on the include path) provides exactly those and nothing else.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef TFM_NS_SHIM_CMSIS_COMPILER_H
#define TFM_NS_SHIM_CMSIS_COMPILER_H

#include <stdint.h>

#define __ALIGNED(x)      __attribute__((aligned(x)))
#define __PACKED          __attribute__((packed))
#define __STATIC_INLINE   static inline
#define __STATIC_FORCEINLINE static inline __attribute__((always_inline))
#define __NO_RETURN       __attribute__((noreturn))
#define __WEAK            __attribute__((weak))
#define __USED            __attribute__((used))

#define __DSB()           __asm volatile("dsb" ::: "memory")
#define __DMB()           __asm volatile("dmb" ::: "memory")
#define __ISB()           __asm volatile("isb" ::: "memory")

/* No data cache maintenance through CMSIS here: the mailbox and every buffer
 * passed to PSA calls live in a non-cacheable MPU region, and
 * tfm_ns_mailbox.h only calls the cache helpers when MAILBOX_IS_UNCACHED_NS
 * is not 1. */
#endif /* TFM_NS_SHIM_CMSIS_COMPILER_H */
