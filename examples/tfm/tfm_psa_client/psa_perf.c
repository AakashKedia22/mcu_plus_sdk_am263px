/*
 * R5F cycle counter shared by the remote (mailbox) and the local PSA benchmark builds.
 * PMU PMCCNTR, 1 CPU cycle resolution, wraps at ~10.7 s at 400 MHz.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdint.h>
#include <drivers/hw_include/hw_types.h>
#include <drivers/soc.h>

static uint32_t gCyclesPerUs = 400u;

void tfm_ns_plat_perf_init(void)
{
    uint32_t pmcr, cen = 0x80000000u;

    /* PMCR: E=1 (enable), C=1 (reset cycle counter), D=0 (count every cycle) */
    __asm volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(pmcr));
    pmcr |= (1u << 0) | (1u << 2);
    pmcr &= ~(1u << 3);
    __asm volatile("mcr p15, 0, %0, c9, c12, 0" :: "r"(pmcr));
    __asm volatile("mcr p15, 0, %0, c9, c12, 1" :: "r"(cen)); /* PMCNTENSET */
    __asm volatile("dsb" ::: "memory");

    gCyclesPerUs = (uint32_t)(SOC_getSelfCpuClk() / 1000000u);
    if (gCyclesPerUs == 0u) {
        gCyclesPerUs = 400u;
    }
}

uint32_t tfm_ns_plat_cycles(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(v));
    return v;
}

uint32_t tfm_ns_plat_cpu_mhz(void)
{
    return gCyclesPerUs;
}

uint32_t tfm_ns_plat_cycles_to_ns(uint32_t cycles)
{
    return (uint32_t)(((uint64_t)cycles * 1000u) / gCyclesPerUs);
}
