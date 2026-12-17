/* Audio-engine load, not whole-device CPU utilization.
 * Replaces desktop BL 0x0804c672 -> stock profiler exit 0x0804bd48.
 * Stock exit tail-calls 0x0804189c and appends {period,busy} DWT cycles.
 * The ring pointer is engine+0x3e58; its count is engine+0x3e5c.
 */
#include "shared.h"
#include "cpulog_shared.h"
typedef void (*prof_fn)(uint8_t *);
#define STOCK_PROF_END ((prof_fn)0x0804bd49u)
struct accumulator { uint32_t magic, busy, period, last_start; uint16_t peak; };
#define ACC ((volatile struct accumulator *)0x38800f20u)
#define ACC_MAGIC 0x44504143u
#define REPORT_CYCLES 120000000u
/* CPU log (cpulog_shared.h): running sums for the current second, audio side only. */
struct cpulog_acc { uint32_t magic, n, busy, period, busy_max, peak, pmin, pmax, n80, n90, n100, seq; };
#define CLA ((struct cpulog_acc *)0x2404c900u)
#define CLA_MAGIC 0x43504c41u
#define CPU_HZ 399360000u
#ifndef TANZ_CPULOG
#define TANZ_CPULOG 0   /* test builds only (CPULOG=1 ./build.sh; 2026-12-11) */
#endif
#if TANZ_CPULOG
static void cpulog_step(uint32_t period, uint32_t busy) {
    struct cpulog_acc *a = CLA;
    if (a->magic != CLA_MAGIC) {
        a->n = a->busy = a->period = a->busy_max = a->peak = a->pmax = 0;
        a->n80 = a->n90 = a->n100 = 0; a->pmin = 0xffffffffu; a->seq = 0; a->magic = CLA_MAGIC;
        CPULOG_T[0] = CPULOG_T[1] = CPULOG_T[2] = CPULOG_T[3] = 0;   /* c5t: RAM starts random  */
        return;
    }
    if (period == 0u || period > 400000000u) return;          /* the first block, or a stop of over 1 s */
    a->n++; a->busy += busy < period ? busy : period; a->period += period;
    if (busy > a->busy_max) a->busy_max = busy;
    uint32_t pm = busy / (period / 1000u + 1u);          /* per mille, no 64-bit division (no library) */
    if (pm > a->peak) a->peak = pm;
    if (pm > 800u) a->n80++;
    if (pm > 900u) a->n90++;
    if (pm > 1000u) a->n100++;
    if (period < a->pmin) a->pmin = period;
    if (period > a->pmax) a->pmax = period;
    if (a->period < CPU_HZ) return;
    volatile struct cpulog_rec *r = CPULOG_REC;
    a->seq++;
    r->seq = (uint16_t)a->seq;
    r->blocks = (uint16_t)(a->n > 0xffffu ? 0xffffu : a->n);
    r->avg = (uint16_t)(a->busy / (a->period / 1000u + 1u));
    r->peak = (uint16_t)(a->peak > 0xffffu ? 0xffffu : a->peak);
    {                                                         /* c12 test build: n80, n90, n100 carry Pads view's render
                                                                 start, gain loop and render end per block, 16-cycle
                                                                 units (pads_m7.c tm[], AXI state + 0x980); busymax:
                                                                 the hook before | after the stock player (render out) */
        volatile uint32_t *tm = (volatile uint32_t *)0x2404c280u;
        uint32_t nn = a->n ? a->n : 1u, ok = *(volatile const uint32_t *)0x2404b900u == 0x56444150u;
        uint32_t v0 = ok ? tm[0] / nn / 16u : 0u, v1 = ok ? tm[1] / nn / 16u : 0u, v2 = ok ? tm[2] / nn / 16u : 0u;
        r->n80 = (uint16_t)(v0 > 0xffffu ? 0xffffu : v0);
        r->n90 = (uint16_t)(v1 > 0xffffu ? 0xffffu : v1);
        r->n100 = (uint16_t)(v2 > 0xffffu ? 0xffffu : v2);
        tm[0] = tm[1] = tm[2] = 0;
    }
    r->pmin = (uint16_t)((a->pmin >> 4) > 0xffffu ? 0xffffu : a->pmin >> 4);
    r->pmax = (uint16_t)((a->pmax >> 4) > 0xffffu ? 0xffffu : a->pmax >> 4);
    r->busy_max = a->busy_max;
    {                                                         /* c5t: cycles per block of each part, in 16-cycle units
                                                                 (the log prints pmin and pmax x 16); busy_max = hook
                                                                 own work | stock player << 16 */
        uint32_t n = a->n ? a->n : 1u;
        volatile uint32_t *T = CPULOG_T;
        r->pmin = (uint16_t)(T[1] / n / 16u); r->pmax = (uint16_t)(T[2] / n / 16u);
        r->busy_max = (T[0] / n / 16u & 0xffffu) | (T[3] / n / 16u) << 16;
        T[0] = T[1] = T[2] = T[3] = 0;
    }
    r->magic = CPULOG_MAGIC;
    __asm volatile("dsb" ::: "memory");
    SCB_DCCMVAC = 0x38800640u;                                /* the record's cache line, for the interface */
    __asm volatile("dsb\nisb" ::: "memory");
    a->n = a->busy = a->period = a->busy_max = a->peak = a->pmax = 0;
    a->n80 = a->n90 = a->n100 = 0; a->pmin = 0xffffffffu;
}
#endif
void cpu_prof_end(uint8_t *engine) {
    STOCK_PROF_END(engine);
    backup_enable();
    PWR_CR1 |= 1u << 8;
    if (ACC->magic != ACC_MAGIC) {
        ACC->busy = ACC->period = 0;
        ACC->peak = 0;
        ACC->last_start = *(const uint32_t *)(engine + 0x4264);
        ACC->magic = ACC_MAGIC;
        REPORT->magic = 0;
        REPORT->seq = 0;
        return;
    }
    const uint32_t *ring = *(uint32_t *const *)(engine + 0x3e58);
    uint32_t count = *(const uint32_t *)(engine + 0x3e5c);
    if (!ring || !count) return;
    const uint32_t *e = ring + ((count - 1u) & 0x7ffu) * 2u;
    /* Stock ring's period is exit-to-exit and shrinks/grows with load.
     * Use start-to-start for a meaningful recent peak when block load changes.
     * Unsigned subtraction also handles the 32-bit DWT counter wrapping. */
    uint32_t start = *(const uint32_t *)(engine + 0x4264);
    uint32_t period = start - ACC->last_start, busy = e[1];
    ACC->last_start = start;
#if TANZ_CPULOG
    cpulog_step(period, busy);                                /* before the meter's own range check: overruns too */
#endif
    if (period < 1000u || period > 50000000u || busy > period) return;
    unsigned load = busy / (period / 1000u + 1u);
    if (load > ACC->peak) ACC->peak = (uint16_t)load;
    ACC->busy += busy;
    ACC->period += period;
    if (ACC->period >= REPORT_CYCLES) {
        unsigned avg = ACC->busy / (ACC->period / 1000u + 1u);
        REPORT->avg = (uint16_t)(avg > 1000u ? 1000u : avg);
        REPORT->peak = ACC->peak > 1000u ? 1000u : ACC->peak;
        REPORT->seq++;
        REPORT->magic = REPORT_MAGIC;
        __asm volatile("dsb" ::: "memory");
        SCB_DCCMVAC = (uint32_t)REPORT;
        __asm volatile("dsb\nisb" ::: "memory");
        ACC->busy = ACC->period = 0;
        ACC->peak = 0;
    }
}
