/* "has takes" sent only on change (CPU performance c4, survey S1, 2026-12-09). Included by cm4_cpu.c (the Cobalt
 * M4 code block has room; Pads view's blocks are full).
 * Every control change on any node (set_param_ui, 0x08125264, three calls) runs Session::CommitRecording(s, 0), whose
 * track loop calls Session::SendHasTakes for all 12 tracks: setting 0x16D = (take count != 0), 13 messages per knob
 * step in all [read: decompiled; measured: emulator]. The audio side keeps the last value it got [read: 0x080503f2].
 * While a control change commits (ht_commit_ctl), a track's value is sent only when it differs from the last one
 * sent to it, or when that one is not known. Every other caller of CommitRecording (project load's send_full_state,
 * recording, takes import, ...) sends all 12 as stock and refreshes the record. PlaceTakes' own send of 1
 * (0x08123B76) is recorded too. Those are the interface program's only senders of 0x16D to a track [read: every
 * mbox_set_param call with 0x16D, 2026-12-09]; send_full_state's node dump ends with its own CommitRecording.
 * c2's mixer hook (pads_m7.c) stays as the audio side's guard.
 * State: struct pv_iface (pads_shared.h) words ht (0x38800EF4) and ht_on (0x38800EF8), backup SRAM; Pads view's
 * constructor sets ht to HT_MAGIC (nothing known) at each start. */
#ifndef HAS_TAKES_M4_H
#define HAS_TAKES_M4_H
#define HT_WORD (*(volatile uint32_t *)0x38800ef4u)
#define HT_ON_WORD (*(volatile uint32_t *)0x38800ef8u)
#define HT_MAGIC_ 0xA0000000u                                   /* pads_shared.h HT_MAGIC */
#define HT_ON_ 0x5331u                                          /* pads_shared.h HT_ON */
#define HT_COMMIT ((void (*)(uint8_t *, int))0x08124e31u)          /* Session::CommitRecording */
#define HT_SEND ((void (*)(uint8_t *, uint16_t *))0x081236bdu)     /* Session::SendHasTakes */
#define HT_MBOX_SET ((void (*)(uint32_t, unsigned, unsigned, int))0x08108b09u)   /* mbox_set_param */
#define HT_COUNT(s, k) (*(volatile uint16_t *)((s) + 0x5f10u + 0x114u * (k)))   /* as SendHasTakes reads it */
static inline void ht_backup_on(void) {      /* as pads_shared.h pv_backup_on: writes only when a bit is off */
    if (!(*(volatile uint32_t *)0x580244e0u & (1u << 28))) { *(volatile uint32_t *)0x580244e0u |= 1u << 28;
                                                             (void)*(volatile uint32_t *)0x580244e0u; }
    if (!(*(volatile uint32_t *)0x58024800u & (1u << 8))) *(volatile uint32_t *)0x58024800u |= 1u << 8;
}
/* Check, send and record as one step (interrupts masked for a few microseconds), so a send from another task cannot
 * fall between them and leave the record naming a value the audio side no longer has. */
static inline uint32_t ht_irq_off(void) { uint32_t m; __asm volatile("mrs %0, primask\n cpsid i" : "=r"(m) :: "memory"); return m; }
static inline void ht_irq_restore(uint32_t m) { __asm volatile("msr primask, %0" :: "r"(m) : "memory"); }
static void ht_record(unsigned k, unsigned v) {
    uint32_t h = HT_WORD;
    if ((h & 0xf0000000u) != HT_MAGIC_) h = HT_MAGIC_;
    HT_WORD = (h & ~(1u << k)) | (v ? 1u << k : 0u) | (1u << (16u + k));
}
void ht_commit_ctl(uint8_t *s, int a) {                       /* instead of set_param_ui's CommitRecording calls */
    ht_backup_on();
    HT_ON_WORD = HT_ON_;
    HT_COMMIT(s, a);
    HT_ON_WORD = 0;
}
void ht_send(uint8_t *s, uint16_t *trk) {                     /* instead of CommitRecording's SendHasTakes call */
    unsigned k = *trk;
    if (k >= 12u) { HT_SEND(s, trk); return; }                /* stock sends nothing for these */
    ht_backup_on();
    uint32_t m = ht_irq_off();
    unsigned v = HT_COUNT(s, k) != 0u;                        /* what SendHasTakes sends */
    uint32_t h = HT_WORD;
    if (!(HT_ON_WORD == HT_ON_ && (h & 0xf0000000u) == HT_MAGIC_ && ((h >> (16u + k)) & 1u) && ((h >> k) & 1u) == v)) {
        HT_SEND(s, trk);                                      /* else the audio side has it already */
        ht_record(k, v);
    }
    ht_irq_restore(m);
}
void ht_place(uint32_t mb, unsigned node, unsigned pid, int v) {   /* instead of PlaceTakes' send */
    ht_backup_on();
    uint32_t m = ht_irq_off();
    HT_MBOX_SET(mb, node, pid, v);
    if (node < 12u) ht_record(node, v != 0);
    ht_irq_restore(m);
}
#endif
