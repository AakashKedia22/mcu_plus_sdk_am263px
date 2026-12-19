/*
 * *** TEST ONLY -- NOT SECURE -- DO NOT USE IN A PRODUCT ***
 *
 * Entropy source of the software-only (A R5-SW) benchmark build. The TF-PSA-Crypto port of the SDK has no
 * entropy source of its own when the hardware TRNG is switched off (TI_PSA_SW_ONLY): the weak
 * mbedtls_platform_get_entropy() of the library fails closed, so psa_crypto_init() would fail. This
 * xorshift generator (mixed with the cycle counter and the 1 us clock) is the same as the SDK PSA test
 * apps use (mbedtls_test_psa/common/ti_test_entropy.c). It only seeds the PSA CTR_DRBG at psa_crypto_init
 * (and on reseed); it is predictable and reports full entropy because the library refuses less.
 * It is part of the "psa_crypto_init" timing of config A and of the DRBG reseed in psa_generate_random.
 */
#include <stddef.h>
#include <stdint.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/CycleCounterP.h>
#include <kernel/dpl/DebugP.h>
#include "psa/crypto.h"
#include "mbedtls/platform.h"

static uint32_t gXs = 0x2545F491u;

void mbedtls_test_entropy_warn(void)
{
    DebugP_log("WARNING: test-only entropy source (xorshift) in this software-only build\r\n");
}

int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, size_t *estimate_bits,
                                 unsigned char *output, size_t output_size)
{
    size_t i;

    (void)flags;
    for (i = 0; i < output_size; i++) {
        if ((i & 3u) == 0u) {
            gXs ^= CycleCounterP_getCount32();
            gXs ^= (uint32_t)ClockP_getTimeUsec();
            if (gXs == 0u) {
                gXs = 0x2545F491u;
            }
        }
        gXs ^= gXs << 13;
        gXs ^= gXs >> 17;
        gXs ^= gXs << 5;
        output[i] = (unsigned char)(gXs >> ((i & 3u) * 8u));
    }
    *estimate_bits = 8 * output_size;
    return 0;
}
