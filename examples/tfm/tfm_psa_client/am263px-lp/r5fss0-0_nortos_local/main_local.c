/*
 * Local PSA benchmark on the AM263Px R5F (r5fss0-0, nortos): the same test suite and benchmark as the
 * remote (TF-M mailbox) client, with the PSA calls running on this core in the TF-PSA-Crypto library.
 *   PSA_LIB=sw  CONFIG=A R5-SW  software only (-DTI_PSA_SW_ONLY), test-only entropy source
 *   PSA_LIB=hw  CONFIG=C R5-HW  TI PSA transparent driver on DTHE / PKA / TRNG (needs the crypto-open HSMRt boot)
 * No mailbox, no HSM link.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdlib.h>
#include <stdint.h>
#include <kernel/dpl/DebugP.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"

#include "psa_tests.h"

void tfm_ns_plat_perf_init(void);
int mbedtls_ti_platform_setup(void);       /* mbedtls_ti/ti_platform.c: threading setup, a no-op on NoRTOS */
#if defined(PSA_LIB_sw)
void mbedtls_test_entropy_warn(void);       /* psa_test_entropy.c */
#endif

int main(void)
{
    uint32_t fails;

    System_init();
    Board_init();
    Drivers_open();
    Board_driversOpen();
    tfm_ns_plat_perf_init();

#if defined(PSA_LIB_sw)
    mbedtls_test_entropy_warn();
#else
    DebugP_log("entropy: library source (hardware TRNG)\r\n");
#endif
    (void)mbedtls_ti_platform_setup();
    fails = psa_tests_run_all();

    DebugP_log("[PSA-BENCH] done, failures=%u\r\n", fails);
    Board_driversClose();
    Drivers_close();
    Board_deinit();
    System_deinit();
    return 0;
}
