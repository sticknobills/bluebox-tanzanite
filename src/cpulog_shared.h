/* CPU log (CPU performance build, survey brief B1; 2026-12-08: "Yes, build B1"). Test builds only.
 * The audio side (cm7_cpu.c, after Cobalt's meter) counts every audio block's busy time and period (cycle counter,
 * 399.36 MHz) and publishes one record a second here; the interface's card task (pads_m4.c) appends it as one line
 * to cpulog-<n>.txt in the loaded project's folder while the transport runs.
 * Backup SRAM 0x648-0x660 (24 bytes, one cache line with the gate bank's last 8 bytes, both written by the audio
 * side only); the audio side's running sums in AXI SRAM 0x2404C900 (64 bytes, after Pads view's 4 KB). */
#ifndef CPULOG_SHARED_H
#define CPULOG_SHARED_H
#include <stdint.h>
struct cpulog_rec {
    uint16_t magic;      /* CPULOG_MAGIC */
    uint16_t seq;        /* records published since power-on */
    uint16_t blocks;     /* audio blocks in this second */
    uint16_t avg;        /* busy / period over the second, per mille */
    uint16_t peak;       /* heaviest block, per mille of its own period */
    uint16_t n80, n90, n100;   /* blocks over 80%, 90%, 100% of their period */
    uint16_t pmin, pmax; /* shortest and longest period, in 16-cycle units (one block is 16,640) */
    uint32_t busy_max;   /* heaviest block's busy time, cycles */
};
_Static_assert(sizeof(struct cpulog_rec) == 24, "fits 0x648-0x660");
#define CPULOG_REC ((volatile struct cpulog_rec *)0x38800648u)
#define CPULOG_MAGIC 0xC10Cu
/* c5t timing build (cheaper pad player, 2026-12-09): cycles summed over the current second, written by pads_m7.c, read and
 * reset by cm7_cpu.c (the last 16 bytes of the CPU log's 64-byte span): [0] Pads view player hook, its own work (all
 * tracks, the stock player excluded); [1] render (all pads); [2] the main card-cache read in read_wrap; [3] the stock
 * player inside the hook. Published per block in place of the period and heaviest-block fields (see cm7_cpu.c). */
#define CPULOG_T ((volatile uint32_t *)0x2404c930u)
#define CPULOG_CYC (*(volatile uint32_t *)0xE0001004u)   /* DWT cycle counter, running (the stock profiler uses it) */
#endif
