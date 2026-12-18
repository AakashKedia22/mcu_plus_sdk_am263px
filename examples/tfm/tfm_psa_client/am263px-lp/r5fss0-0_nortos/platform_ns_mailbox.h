/*
 * R5F (r5fss0-0, nortos) side of the TF-M NS mailbox for the AM263Px HSM.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef AM263PX_PLATFORM_NS_MAILBOX_H
#define AM263PX_PLATFORM_NS_MAILBOX_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Timeouts, milliseconds */
#ifndef TFM_NS_LINK_BOOTED_TIMEOUT_MS
#define TFM_NS_LINK_BOOTED_TIMEOUT_MS   3000u   /* wait for spe_state BOOTED (warn only) */
#endif
#ifndef TFM_NS_LINK_LINKED_TIMEOUT_MS
#define TFM_NS_LINK_LINKED_TIMEOUT_MS   8000u   /* wait for spe_state LINKED (fatal); keep below ~10 s (32 bit cycle counter) */
#endif
#ifndef TFM_NS_CALL_TIMEOUT_MS
#define TFM_NS_CALL_TIMEOUT_MS          5000u   /* one PSA call, then fail it (keep below ~10 s) */
#endif

struct tfm_ns_plat_stats {
    volatile uint32_t reply_irqs;      /* VIM 137 handler invocations */
    volatile uint32_t last_irq_pending;/* pending bits read by the last irq */
    volatile uint32_t notifies;        /* R5->HSM doorbells rung for calls */
    volatile uint32_t call_timeouts;   /* calls failed by the watchdog */
    volatile uint32_t last_rtt_cycles; /* notify -> reply seen, last call */
    volatile uint32_t last_irq_cycles; /* notify -> irq, last call (0 if none) */
};

/* Cycle counter (PMU PMCCNTR, 1 CPU cycle resolution). Wraps at ~10 s at 400 MHz. */
void     tfm_ns_plat_perf_init(void);
uint32_t tfm_ns_plat_cycles(void);
uint32_t tfm_ns_plat_cycles_to_ns(uint32_t cycles);
uint32_t tfm_ns_plat_cpu_mhz(void);

const struct tfm_ns_plat_stats *tfm_ns_plat_get_stats(void);

/* Returns 1 if [p, p+len) lies in OCRAM that the HSM accepts for NS pointers
 * (the NS window of am263px_hsm_link.h), 0 otherwise. */
int tfm_ns_plat_addr_ok(const void *p, size_t len);

/* Decode the HSM log mirror in OCRAM (am263px_log.c ring at TFM_NS_HSM_LOG_ADDR)
 * and print the text not printed before with a "[HSM] " prefix. Prints
 * "HSM log: none" if the region holds no valid ring. */
#ifndef TFM_NS_HSM_LOG_ADDR
#define TFM_NS_HSM_LOG_ADDR 0x70080000u
#endif
void tfm_ns_plat_dump_hsm_log(void);

/* Smoke test: raw doorbell before the handshake, wait for one back. 0 = reply seen. */
int tfm_ns_plat_smoke_doorbell(uint32_t timeout_ms);

/* Print the link block and stats on the console. */
void tfm_ns_plat_dump_link(const char *tag);

#ifdef __cplusplus
}
#endif
#endif /* AM263PX_PLATFORM_NS_MAILBOX_H */
