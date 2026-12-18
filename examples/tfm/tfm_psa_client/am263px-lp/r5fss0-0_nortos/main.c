/*
 * TF-M PSA client on the AM263Px R5F (r5fss0-0, nortos).
 *
 * Calls TF-M running on the HSM Cortex-M4 over the HSM mailbox. Build modes:
 *   default       the PSA test suite (psa_tests.c)
 *   SMOKE=1       hello, link handshake, one PSA call (one doorbell each way)
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <kernel/dpl/DebugP.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"

#include "tfm_ns_mailbox.h"
#include "tfm_multi_core_api.h"
#include "am263px_hsm_link.h"
#include "ns_abi_probe.h"
#include "platform_ns_mailbox.h"
#include "psa_tests.h"

#ifndef TFM_PSA_SMOKE
#define TFM_PSA_SMOKE 0
#endif

/* The NS mailbox queue: OCRAM, non-cacheable (section placed in OCRAM_NC by
 * example.syscfg), inside the window the HSM accepts. */
static struct ns_mailbox_queue_t gNsQueue __attribute__((section(".bss.tfm_ns_shared"), aligned(32)));

static void print_abi(void)
{
    uint32_t i;

    DebugP_log("[ABI] ns_mailbox_queue_t: size=%u slots=%u (slot %u B) mailbox_uncached S/NS=%u/%u\r\n",
               (uint32_t)sizeof(struct ns_mailbox_queue_t), (uint32_t)NUM_MAILBOX_QUEUE_SLOT,
               (uint32_t)sizeof(struct mailbox_slot_t), (uint32_t)MAILBOX_IS_UNCACHED_S, (uint32_t)MAILBOX_IS_UNCACHED_NS);
#ifdef TFM_PSA_PRINT_ABI
    for (i = 0; i < ns_abi_probe_count; i++) {
        DebugP_log("[ABI] %s=%u\r\n", ns_abi_probe_names[i], ns_abi_probe_tab[i]);
    }
#else
    (void)i;
#endif
}

int main(void)
{
    int32_t ret;
    uint32_t fails = 0;

    System_init();
    Board_init();
    Drivers_open();        /* opens UART0: the DebugP UART log needs it */
    Board_driversOpen();
    tfm_ns_plat_perf_init();

    DebugP_log("\r\n[TFM-PSA-CLIENT] AM263Px R5F (r5fss0-0) PSA client, link version %u, %s build, cpu %u MHz\r\n",
               (uint32_t)AM263PX_HSM_LINK_VERSION, TFM_PSA_SMOKE ? "SMOKE" : "test-suite", tfm_ns_plat_cpu_mhz());
    print_abi();
    DebugP_log("[NS] queue @0x%08x, link block @0x%08x\r\n", (uint32_t)(uintptr_t)&gNsQueue,
               (uint32_t)AM263PX_HSM_LINK_ADDR);
    tfm_ns_plat_dump_link("before handshake");

#if TFM_PSA_SMOKE
    /* Smoke HSM image: it answers the first doorbell it sees while it waits for
     * ns_magic, so ring one before the handshake and wait for one back. */
    {
        int rc = tfm_ns_plat_smoke_doorbell(3000u);

        DebugP_log("[SMOKE] raw doorbell round trip: %s\r\n", (rc == 0) ? "PASS" : "FAIL (no reply)");
        tfm_ns_plat_dump_hsm_log();
    }
#endif
    ret = tfm_ns_mailbox_init(&gNsQueue);
    if (ret != MAILBOX_SUCCESS) {
        DebugP_log("[TFM-PSA-CLIENT] FATAL: tfm_ns_mailbox_init failed (%d), not running tests\r\n", (int)ret);
        fails = 1;
        tfm_ns_plat_dump_link("init failed");
        tfm_ns_plat_dump_hsm_log();
    } else if (tfm_ns_wait_for_s_cpu_ready() != 0) {
        DebugP_log("[TFM-PSA-CLIENT] FATAL: HSM not ready\r\n");
        fails = 1;
    } else {
        tfm_ns_plat_dump_hsm_log();
#if TFM_PSA_SMOKE
        fails = psa_tests_smoke();
        DebugP_log("[SMOKE] %s\r\n", (fails == 0u) ? "PASS" : "FAIL");
        tfm_ns_plat_dump_link("after smoke");
#else
        fails = psa_tests_run_all();
#endif
    }

    DebugP_log("[TFM-PSA-CLIENT] done, failures=%u\r\n", fails);
    Board_deinit();
    System_deinit();
    return 0;
}
