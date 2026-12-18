/*
 * See ns_abi_probe.h. Builds a table of sizeof/offsetof/config values that is
 * identical in meaning on every compiler it is built with.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "ns_abi_probe.h"

/* SPE builds: take the configuration the way the secure partition sources do
 * (config_tfm.h first), so MAILBOX_IS_UNCACHED_* are known before
 * tfm_mailbox.h decides on MAILBOX_ALIGN. */
#ifdef NSABI_SPE_CONFIG_FIRST
#  include "config_tfm.h"
#endif

#if __has_include("tfm_ns_mailbox.h")
#  define NSABI_HAVE_MBOX 1
#  include "tfm_ns_mailbox.h"
#endif
#if __has_include("tfm_crypto_defs.h") && (__has_include("psa/crypto_config.h") || defined(TF_PSA_CRYPTO_CONFIG_FILE))
#  define NSABI_HAVE_CRYPTO 1
#  include "tfm_crypto_defs.h"
#  include "psa/crypto.h"
#endif
#if __has_include("psa/internal_trusted_storage.h")
#  define NSABI_HAVE_ITS 1
#  include "psa/internal_trusted_storage.h"
#endif

/* configuration macros that decide the layout, as seen by this compile */
#ifdef MAILBOX_IS_UNCACHED_S
#define NSABI_CFG_UNCACHED_S  ((uint32_t)(MAILBOX_IS_UNCACHED_S))
#else
#define NSABI_CFG_UNCACHED_S  NSABI_NA
#endif
#ifdef MAILBOX_IS_UNCACHED_NS
#define NSABI_CFG_UNCACHED_NS ((uint32_t)(MAILBOX_IS_UNCACHED_NS))
#else
#define NSABI_CFG_UNCACHED_NS NSABI_NA
#endif
#ifdef TFM_MULTI_CORE_NS_OS
#define NSABI_CFG_NS_OS 1u
#else
#define NSABI_CFG_NS_OS 0u
#endif
#ifdef TFM_MULTI_CORE_NS_OS_MAILBOX_THREAD
#define NSABI_CFG_NS_OS_THREAD 1u
#else
#define NSABI_CFG_NS_OS_THREAD 0u
#endif
#ifdef TFM_MULTI_CORE_TEST
#define NSABI_CFG_TEST 1u
#else
#define NSABI_CFG_TEST 0u
#endif

/* The expression of an unavailable group is dropped before compilation. */
#ifdef NSABI_HAVE_MBOX
#define NSABI_E_MBOX(e) ((uint32_t)(e))
#else
#define NSABI_E_MBOX(e) NSABI_NA
#endif
#ifdef NSABI_HAVE_CRYPTO
#define NSABI_E_CRYPTO(e) ((uint32_t)(e))
#else
#define NSABI_E_CRYPTO(e) NSABI_NA
#endif
#ifdef NSABI_HAVE_ITS
#define NSABI_E_ITS(e) ((uint32_t)(e))
#else
#define NSABI_E_ITS(e) NSABI_NA
#endif

#define X(group, name, expr) NSABI_E_##group(expr),
__attribute__((section(".rodata.nsabi"), used))
const uint32_t ns_abi_probe_tab[] = {
#include "ns_abi_probe_list.h"
};
#undef X

#define X(group, name, expr) #name,
const char *const ns_abi_probe_names[] = {
#include "ns_abi_probe_list.h"
};
#undef X

const uint32_t ns_abi_probe_count = sizeof(ns_abi_probe_tab) / sizeof(ns_abi_probe_tab[0]);
