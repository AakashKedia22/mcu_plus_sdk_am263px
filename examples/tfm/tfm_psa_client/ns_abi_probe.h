/*
 * Compiler-independent ABI probe: the same source is built with TI Arm Clang
 * (R5F, in the app) and with arm-zephyr-eabi-gcc (HSM side flags) by
 * tools/abi_probe_check.py, and the tables compared.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef NS_ABI_PROBE_H
#define NS_ABI_PROBE_H

#include <stdint.h>

#define NSABI_NA 0xFFFFFFFFu

#define NSABI_STR2(x) #x
#define NSABI_STR(x)  NSABI_STR2(x)

extern const uint32_t ns_abi_probe_tab[];
extern const char *const ns_abi_probe_names[];
extern const uint32_t ns_abi_probe_count;

#endif
