/*
 * PSA Crypto / ITS test suite run by the R5F against TF-M on the AM263Px HSM.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef PSA_TESTS_H
#define PSA_TESTS_H

#include <stdint.h>

/* Run every test, print "[PASS]/[FAIL] name" per test and the final
 * "PSA SUMMARY: pass=N fail=M" (same line in all four configs). Returns the number of failures. */
uint32_t psa_tests_run_all(void);

/* Prints "CONFIG=..." (psa_tests_run_all does it too). */
void psa_tests_banner(void);

/* Remote builds only: one psa_framework_version() call: the smallest possible round trip. */
uint32_t psa_tests_smoke(void);

#endif
