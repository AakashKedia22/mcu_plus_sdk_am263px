/*
 * R5F (r5fss0-0, nortos) side of the TF-M NS mailbox for the AM263Px HSM.
 *
 * Implements the platform hooks declared in TF-M's tfm_ns_mailbox.h plus the
 * link handshake of am263px_hsm_link.h (shared with the HSM side):
 *
 *  tfm_ns_mailbox_hal_init     write ns_version, ns_queue_size, ns_queue_addr,
 *                              then ns_magic last, ring the R5F->HSM doorbell,
 *                              wait (with timeout) for spe_state LINKED.
 *  tfm_ns_mailbox_hal_notify_peer   R5F->HSM doorbell.
 *  *_enter/exit_critical       mask IRQs. In the non-OS build the reply wait is
 *                              a polling loop in tfm_ns_mailbox.c that passes
 *                              through enter_critical on every iteration, so
 *                              this is also where the per-call watchdog runs.
 *  irq 137 handler             read/clear pending 0x50D0400C, count.
 *
 * The queue and all PSA buffers are in non-cacheable OCRAM (see example.syscfg),
 * so no cache maintenance is done here.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdint.h>
#include <string.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/HwiP.h>
#include <drivers/hw_include/hw_types.h>
#include <drivers/soc.h>

#include "tfm_ns_mailbox.h"
#include "tfm_multi_core_api.h"
#include "psa/error.h"
#include "am263px_hsm_link.h"
#include "platform_ns_mailbox.h"

#define DSB() __asm volatile("dsb" ::: "memory")

/* ------------------------------------------------------------------ perf */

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
    DSB();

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

/* Timeouts are compared as (uint32_t)(now - start) < span, so span must stay
 * below 2^32 cycles (about 10 s at 400 MHz): saturate. */
static uint32_t ms_to_cycles(uint32_t ms)
{
    uint64_t c = (uint64_t)ms * 1000u * gCyclesPerUs;

    return (c > 0xF0000000ull) ? 0xF0000000u : (uint32_t)c;
}

/* ----------------------------------------------------------- NS window */

int tfm_ns_plat_addr_ok(const void *p, size_t len)
{
    uint32_t a = (uint32_t)(uintptr_t)p;
    uint32_t e;
    uint32_t bank;

    if (len == 0u) {
        len = 1u;
    }
    e = a + (uint32_t)len;
    if ((e < a) || (a < AM263PX_NS_OCRAM_BASE) ||
        (e > AM263PX_NS_OCRAM_BASE + AM263PX_NS_OCRAM_BANKS * AM263PX_NS_OCRAM_BANK_SIZE)) {
        return 0;
    }
    for (bank = 0; bank < AM263PX_NS_OCRAM_BANKS; bank++) {
        uint32_t b0 = AM263PX_NS_OCRAM_BASE + bank * AM263PX_NS_OCRAM_BANK_SIZE;
        uint32_t b1 = b0 + AM263PX_NS_OCRAM_BANK_SIZE;
        uint32_t tail = b1 - AM263PX_NS_OCRAM_BANK_TAIL;

        if ((bank == AM263PX_NS_OCRAM_EXCLUDED_BANK) && (a < b1) && (e > b0)) {
            return 0;
        }
        if ((a < b1) && (e > tail)) {
            return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ state */

static struct ns_mailbox_queue_t *gQueue;
static HwiP_Object gHwi;
static struct tfm_ns_plat_stats gStats;
static volatile uint32_t gWaiting;       /* a call is in flight */
static volatile uint32_t gNotifyCycles;  /* cycle count when the doorbell rang */
static volatile uint32_t gTimedOut;      /* a call timed out: HSM is considered dead */

const struct tfm_ns_plat_stats *tfm_ns_plat_get_stats(void)
{
    return &gStats;
}

void tfm_ns_plat_dump_link(const char *tag)
{
    struct am263px_hsm_link *l = AM263PX_HSM_LINK;

    DebugP_log("[LINK] %s: spe_state=0x%08x spe_version=%u spe_error=%u ns_magic=0x%08x "
               "ns_queue_addr=0x%08x ns_queue_size=%u irqs=%u notifies=%u timeouts=%u\r\n",
               tag, l->spe_state, l->spe_version, l->spe_error, l->ns_magic,
               l->ns_queue_addr, l->ns_queue_size, gStats.reply_irqs, gStats.notifies,
               gStats.call_timeouts);
}

/* ----------------------------------------------------------- HSM log */

#define HSM_LOG_MAGIC   0x4C4D4654u /* "TFML", am263px_log.h */
struct hsm_log_ring {
    volatile uint32_t magic, version, size, wr;
    volatile uint8_t data[];
};
static uint32_t gHsmLogRd;
static uint32_t gHsmLogSeen;

void tfm_ns_plat_dump_hsm_log(void)
{
    const struct hsm_log_ring *r = (const struct hsm_log_ring *)(uintptr_t)TFM_NS_HSM_LOG_ADDR;
    uint32_t size = r->size, wr = r->wr, rd = gHsmLogRd;
    char line[96];
    uint32_t n = 0;

    if ((r->magic != HSM_LOG_MAGIC) || (r->version != 1u) || (size == 0u) || (size > 0x7FF0u)) {
        DebugP_log("HSM log: none (magic=0x%08x)\r\n", r->magic);
        return;
    }
    gHsmLogSeen = 1;
    if ((uint32_t)(wr - rd) > size) {
        DebugP_log("[HSM] ... %u bytes lost (ring wrapped)\r\n", (uint32_t)(wr - rd - size));
        rd = wr - size;
    }
    while (rd != wr) {
        char c = (char)r->data[rd % size];

        rd++;
        if (c == '\n' || n >= sizeof(line) - 1u) {
            line[n] = '\0';
            DebugP_log("[HSM] %s\r\n", line);
            n = 0;
            if (c != '\n' && c != '\r') line[n++] = c;
        } else if ((c != '\r') && ((uint8_t)c >= 0x20u || c == '\t')) {
            line[n++] = c;
        }
    }
    if (n != 0u) {
        line[n] = '\0';
        DebugP_log("[HSM] %s\r\n", line);
    }
    gHsmLogRd = rd;
}

static const char *state_name(uint32_t s)
{
    if (s == AM263PX_SPE_STATE_BOOTED) return "BOOTED";
    if (s == AM263PX_SPE_STATE_LINKED) return "LINKED";
    if (s == AM263PX_SPE_STATE_ERROR)  return "ERROR";
    return "unknown/none";
}

/* ----------------------------------------------------------- doorbell, irq */

static void ring_hsm(void)
{
    DSB();
    HW_WR_REG32(AM263PX_R5F0_TO_HSM_DOORBELL_REG, AM263PX_R5F0_TO_HSM_DOORBELL_BIT);
    DSB();
}

static void reply_isr(void *args)
{
    uint32_t pend = HW_RD_REG32(AM263PX_R5F0_MBOX_PENDING_REG);

    (void)args;
    HW_WR_REG32(AM263PX_R5F0_MBOX_PENDING_REG, pend); /* clear by writing back */
    DSB();
    gStats.last_irq_pending = pend;
    if (gWaiting != 0u) {
        gStats.last_irq_cycles = tfm_ns_plat_cycles() - gNotifyCycles;
    }
    gStats.reply_irqs++;
}

/* --------------------------------------------------------------- HAL hooks */

static int gIrqReady;

/* Clear whatever the SBL's SIPC left pending (HSM boot-notify), then take the
 * reply interrupt. Level interrupt, like the SDK SIPC driver. */
static int32_t plat_irq_init(void)
{
    HwiP_Params hwiParams;
    int32_t status;

    if (gIrqReady) {
        return SystemP_SUCCESS;
    }
    HW_WR_REG32(AM263PX_R5F0_MBOX_PENDING_REG, HW_RD_REG32(AM263PX_R5F0_MBOX_PENDING_REG));
    HwiP_Params_init(&hwiParams);
    hwiParams.intNum   = AM263PX_R5F_MBOX_IRQ;
    hwiParams.callback = reply_isr;
    hwiParams.args     = NULL;
    hwiParams.isPulse  = 0;
    status = HwiP_construct(&gHwi, &hwiParams);
    if (status != SystemP_SUCCESS) {
        DebugP_log("[NS] FATAL: HwiP_construct(irq %u) failed %d\r\n", AM263PX_R5F_MBOX_IRQ, status);
        return status;
    }
    gIrqReady = 1;
    return SystemP_SUCCESS;
}

/* Smoke test helper: one raw doorbell (before any handshake), wait for one
 * doorbell back. The smoke HSM image answers the first doorbell it sees while
 * it waits for ns_magic. Returns 0 on a reply. */
int tfm_ns_plat_smoke_doorbell(uint32_t timeout_ms)
{
    uint32_t t0, span = ms_to_cycles(timeout_ms), pend = 0;
    const struct am263px_hsm_link *l = AM263PX_HSM_LINK;

    if (plat_irq_init() != SystemP_SUCCESS) {
        return -1;
    }
    t0 = tfm_ns_plat_cycles();
    while ((l->spe_state != AM263PX_SPE_STATE_BOOTED) && ((uint32_t)(tfm_ns_plat_cycles() - t0) < ms_to_cycles(TFM_NS_LINK_BOOTED_TIMEOUT_MS))) {
    }
    DebugP_log("[SMOKE] spe_state=0x%08x (%s) spe_version=%u spe_error=%u\r\n", l->spe_state,
               state_name(l->spe_state), l->spe_version, l->spe_error);
    gStats.reply_irqs = 0;
    ring_hsm();
    t0 = tfm_ns_plat_cycles();
    while ((uint32_t)(tfm_ns_plat_cycles() - t0) < span) {
        pend = HW_RD_REG32(AM263PX_R5F0_MBOX_PENDING_REG);
        if ((gStats.reply_irqs != 0u) || (pend != 0u)) {
            break;
        }
    }
    DebugP_log("[SMOKE] doorbell reply: irqs=%u irq_pending=0x%x pending_now=0x%x after %u us\r\n",
               gStats.reply_irqs, gStats.last_irq_pending, pend,
               (uint32_t)((tfm_ns_plat_cycles() - t0) / gCyclesPerUs));
    return ((gStats.reply_irqs != 0u) || (pend != 0u)) ? 0 : -1;
}

int32_t tfm_ns_mailbox_hal_init(struct ns_mailbox_queue_t *queue)
{
    struct am263px_hsm_link *link = AM263PX_HSM_LINK;
    uint32_t t0, span, lastRing, st;
    int32_t status;

    if (!tfm_ns_plat_addr_ok(queue, sizeof(*queue))) {
        DebugP_log("[NS] FATAL: queue 0x%08x (%u B) is outside the HSM NS window\r\n",
                   (uint32_t)(uintptr_t)queue, (uint32_t)sizeof(*queue));
        return MAILBOX_INIT_ERROR;
    }
    gQueue = queue;

    status = plat_irq_init();
    if (status != SystemP_SUCCESS) {
        return MAILBOX_INIT_ERROR;
    }

    DebugP_log("[NS] link: waiting for HSM (spe_state=0x%08x %s)\r\n", link->spe_state,
               state_name(link->spe_state));

    /* The HSM sets BOOTED after it has sent the SBL boot-notify. The R5F app
     * only runs after that, so BOOTED is expected already; a timeout is only
     * a warning, since the HSM side waits for ns_magic in any case. */
    t0 = tfm_ns_plat_cycles();
    span = ms_to_cycles(TFM_NS_LINK_BOOTED_TIMEOUT_MS);
    while ((link->spe_state != AM263PX_SPE_STATE_BOOTED) &&
           (link->spe_state != AM263PX_SPE_STATE_LINKED) &&
           ((uint32_t)(tfm_ns_plat_cycles() - t0) < span)) {
    }
    st = link->spe_state;
    if ((st != AM263PX_SPE_STATE_BOOTED) && (st != AM263PX_SPE_STATE_LINKED)) {
        DebugP_log("[NS] WARN: spe_state=0x%08x (%s) after %u ms, continuing with the handshake\r\n",
                   st, state_name(st), TFM_NS_LINK_BOOTED_TIMEOUT_MS);
    } else if (st == AM263PX_SPE_STATE_LINKED) {
        DebugP_log("[NS] WARN: HSM already LINKED (stale link from a previous run?)\r\n");
    }
    if (link->spe_version != AM263PX_HSM_LINK_VERSION) {
        DebugP_log("[NS] WARN: spe_version=%u, this app speaks link version %u\r\n",
                   link->spe_version, AM263PX_HSM_LINK_VERSION);
    }

    /* Publish the queue: drop a stale magic first, ns_magic last. */
    link->ns_magic      = 0u;
    DSB();
    link->ns_version    = AM263PX_HSM_LINK_VERSION;
    link->ns_queue_size = (uint32_t)sizeof(*queue);
    link->ns_queue_addr = (uint32_t)(uintptr_t)queue;
    DSB();
    link->ns_magic      = AM263PX_NS_MAGIC;
    DSB();
    ring_hsm();
    DebugP_log("[NS] link: published queue addr=0x%08x size=%u, doorbell rung\r\n",
               link->ns_queue_addr, link->ns_queue_size);

    t0 = lastRing = tfm_ns_plat_cycles();
    span = ms_to_cycles(TFM_NS_LINK_LINKED_TIMEOUT_MS);
    while (link->spe_state != AM263PX_SPE_STATE_LINKED) {
        uint32_t now = tfm_ns_plat_cycles();

        if (link->spe_state == AM263PX_SPE_STATE_ERROR) {
            DebugP_log("[NS] FATAL: HSM link error, spe_error=%u\r\n", link->spe_error);
            tfm_ns_plat_dump_link("link error");
            tfm_ns_plat_dump_hsm_log();
            return MAILBOX_INIT_ERROR;
        }
        if ((uint32_t)(now - t0) >= span) {
            DebugP_log("[NS] FATAL: no LINKED after %u ms\r\n", TFM_NS_LINK_LINKED_TIMEOUT_MS);
            tfm_ns_plat_dump_link("link timeout");
            tfm_ns_plat_dump_hsm_log();
            return MAILBOX_INIT_ERROR;
        }
        if ((uint32_t)(now - lastRing) >= ms_to_cycles(500u)) {
            ring_hsm();           /* in case the first doorbell found the HSM irq disabled */
            lastRing = now;
        }
    }
    DebugP_log("[NS] link: LINKED after %u us (spe_version=%u spe_error=%u)\r\n",
               (uint32_t)((tfm_ns_plat_cycles() - t0) / gCyclesPerUs),
               link->spe_version, link->spe_error);
    return MAILBOX_SUCCESS;
}

int32_t tfm_ns_mailbox_hal_notify_peer(void)
{
    gNotifyCycles = tfm_ns_plat_cycles();
    gStats.last_irq_cycles = 0u;
    gWaiting = 1u;
    if (gTimedOut != 0u) {
        /* HSM already failed to answer once: fail further calls at once */
        gNotifyCycles -= ms_to_cycles(TFM_NS_CALL_TIMEOUT_MS);
        return MAILBOX_SUCCESS;
    }
    gStats.notifies++;
    ring_hsm();
    return MAILBOX_SUCCESS;
}

/*
 * Non-OS wait loop (tfm_ns_mailbox.c): tfm_ns_mailbox_os_wait_reply() is a
 * no-op there and mailbox_wait_reply_signal() enters the critical section on
 * every pass. So this function runs once per poll while a call is in flight,
 * which makes it the place to timestamp the reply and to fail a call that the
 * HSM never answers (otherwise the app would hang here forever).
 */
static void watchdog_poll(void)
{
    struct mailbox_status_t *st = &gQueue->status;
    uint32_t i;

    if (st->replied_slots != 0u) {
        gStats.last_rtt_cycles = tfm_ns_plat_cycles() - gNotifyCycles;
        gWaiting = 0u;
        return;
    }
    if ((uint32_t)(tfm_ns_plat_cycles() - gNotifyCycles) < ms_to_cycles(TFM_NS_CALL_TIMEOUT_MS)) {
        return;
    }
    /* Fail the pending slot(s) as if the HSM had replied with an error. No
     * printing here (IRQs are masked, the console may need them): the caller
     * sees call_timeouts change and reports. */
    gStats.call_timeouts++;
    gTimedOut = 1u;
    gWaiting = 0u;
    for (i = 0; i < NUM_MAILBOX_QUEUE_SLOT; i++) {
        if ((st->pend_slots & (1u << i)) != 0u) {
            uint32_t k;
            gQueue->slots[i].reply.return_val = PSA_ERROR_COMMUNICATION_FAILURE;
            for (k = 0; k < PSA_MAX_IOVEC; k++) {
                gQueue->slots[i].reply.out_vec_len[k] = 0u;
            }
            st->replied_slots |= (1u << i);
        }
    }
    st->pend_slots = 0u;
    DSB();
}

uint32_t tfm_ns_mailbox_hal_enter_critical(void)
{
    uint32_t key = (uint32_t)HwiP_disable();

    if ((gWaiting != 0u) && (gQueue != NULL)) {
        watchdog_poll();
    }
    return key;
}

void tfm_ns_mailbox_hal_exit_critical(uint32_t state)
{
    HwiP_restore((uintptr_t)state);
}

uint32_t tfm_ns_mailbox_hal_enter_critical_isr(void)
{
    return (uint32_t)HwiP_disable();
}

void tfm_ns_mailbox_hal_exit_critical_isr(uint32_t state)
{
    HwiP_restore((uintptr_t)state);
}

/* Called by tfm_ns_wait_for_s_cpu_ready(): the handshake itself is done in
 * tfm_ns_mailbox_hal_init(), so this only reports the state. */
int32_t tfm_platform_ns_wait_for_s_cpu_ready(void)
{
    return (AM263PX_HSM_LINK->spe_state == AM263PX_SPE_STATE_LINKED) ? 0 : -1;
}
