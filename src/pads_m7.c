/* Pads view, audio processor (M7). Our own code. Phase 2: pads play a WAV file streamed from the card into their
 * track, before the track's strip (FX sends, EQ, fader); starts and stops follow each pad's quantize setting on
 * the transport grid; a track plays either its takes (arrangement) or its pads (pads), never both.
 *
 * Reached through two flash pointers:
 *   TrackPlayer process (0x0806BF5C): the stock player runs (it may clear its bus and play takes), then the
 *     pads assigned to this track are added to the track's bus, then the rest of the strip runs.
 *   Stream cache Read (0x08076B50): stock behaviour, except for the takes of a track on pads (below); a read
 *     that finds a block missing inside an open stream is counted (track_gaps).
 *
 * Timing. The transport counts 960 ticks a beat (position: transport +0x30, int64; running: +0x38). A start or
 * stop request is due at the next multiple of the pad's quantize length; a request up to 384 samples (8 ms)
 * after a grid point acts at once (Pads view - blackbox behaviour spec, Quantized start and stop). Samples until a
 * grid point come from the stock Transport::SamplesUntil, so the grid follows tempo changes and MIDI clock. A
 * start lands on its sample inside the block; a stop begins its 5 ms fade at the block holding the grid point.
 * Transport stopped: a quantized start waits (queued) and is timed at PLAY; quantize None starts at once. When
 * the transport stops, every pad is cut with its 5 ms fade; those that played or waited to start wait for the next PLAY
 * (pad_wait; 2026-12-19).
 *
 * Tracks. Several pads may play on one track (Excl Group decides which stop each other). Starting a pad puts its track on pads: its takes are no longer read from the card (the stock player
 * still runs, so it keeps its place, but its reads return silence without asking the card), and the track
 * hears its playing pad, or its live input when no pad plays on it. Arrangement (PV_CMD_ARRANGE) returns every
 * track to its takes at a bar at least 1 s ahead: from the command on the takes are read again so their blocks
 * are in memory, and at the bar the track's sound crossfades from pads to the stock player's in 5 ms.
 *
 * Speed = file sample rate / 48 kHz, times 2 with the test switch "double speed"; limited to 2.0. Linear
 * interpolation when the speed is not exactly 1. Start, stop and restart fade over 5 ms. With no track on pads
 * and no pad active, the player and the read are stock. */
#include "pads_shared.h"
#include "cpulog_shared.h"

#define PLAYER_NATIVE ((int (*)(uint8_t *, uint8_t *))0x080573a1u)              /* TrackPlayer::Process */
#define READ_NATIVE ((int (*)(void *, uint32_t, int64_t, uint32_t, float *, float *, int))0x0805b2edu)
#define PREFETCH ((void (*)(void *, uint32_t, uint32_t))0x0805b039u)            /* StreamCache::Prefetch (c, stream,
                                                    BLOCK number: 4 blocks from it; measured 5k, 2026-12-01) */
/* StreamCache::WriteById (slot 0): appends n frames to record stream id at its own write position, as
 * Recorder::WriteChannel does; right 0 for a mono stream. */
#define WRITE_BY_ID ((int (*)(void *, uint32_t, const float *, const float *, int))0x0805aed1u)
#define ARGS_BUS ((uint8_t *(*)(uint8_t *, uint32_t))0x080534f5u)              /* BlamArgs::Bus */
#define BUS_STEREO ((void (*)(uint8_t *, float **, float **))0x0804cfa9u)      /* Bus::Stereo */
#define BUS_MONO ((float *(*)(uint8_t *))0x0804ceedu)                           /* Bus::MonoPtr */
#define BUS_FRAMES ((uint32_t (*)(uint8_t *))0x0804ced1u)                       /* Bus::Frames */
#define GET_EVENTS ((void *(*)(void *, unsigned))0x080534adu)                   /* BlamArgs::GetEventList */
#define NEXT_EVENT ((int (*)(void *, unsigned, void *))0x0804e349u)             /* EventList::Get */
#define SAMPLES_UNTIL ((int32_t (*)(uint8_t *, const int64_t *))0x08058c89u)    /* Transport::SamplesUntil */
#define LOCATE ((void (*)(uint8_t *, const int64_t *))0x0805884du)             /* Transport::Locate */
#define T_COUNTIN 0x198u            /* transport: Count In on (setting 0xD6; Transport::Start goes back a bar when
                                       it starts recording: read, decompiled audio program) */
#define T_RECORDING 0x143u          /* transport: stock records (Transport::Start goes back 4 beats itself when this
                                       and Count In are set: read, 0x08058974, 2026-11-27) */
#define SCB_DCCMVAC (*(volatile uint32_t *)0xe000ef68u)
#define TP_NEXT 0x08u               /* TrackPlayer: next block of the strip */
#define TP_BUS 0x1eu                /* TrackPlayer: its channel (16 bits) */
#define TP_STREAM 0x90u             /* TrackPlayer: the stream cache object */
#define T_POS 0x30u                 /* transport: position, int64 ticks (measured: emulator, 1,920 a second at 120 BPM) */
#define T_PLAYING 0x38u             /* transport: playing */
#define B_LEFT 0x08u                /* Bus: left buffer */
#define B_RIGHT 0x0cu               /* Bus: right buffer */
#define BUS_SILENT 0x10u
#define BUS_ISSTEREO 0x11u
#define FADE_STEP (1.0f / 240.0f)   /* 5 ms at 48 kHz */
#define CULL_LEAD 19200u            /* look-ahead read: 0.4 s ahead of the play position */
#define CULL_GRACE 750u             /* blocks after a start before the look-ahead counts (0.5 s) */
#define MAX_FRAMES 32u              /* engine blocks are 32 frames */
#define TMP_FRAMES (2u * MAX_FRAMES + 2u)
#define GRACE_SAMPLES 384           /* 8 ms: a request this late after a grid point acts at once */
#define BAR_TICKS 3840              /* 4/4 */
#define REJOIN_LEAD 48000           /* Arrangement: the bar must be at least 1 s ahead (takes reopen meanwhile) */
#define NO_TRACK 0xffu
/* Dead-man (review 2026-11-18 streamtest I-1): the interface resends each playing pad's play message once a
 * second. If none arrives for 4,500 blocks, the screen task is not running, and the pad fades out, so a load that
 * starves the screen task drops by itself. 4,500 blocks are 3 s in the emulator (1,500 blocks a second) and about
 * 6 s on the unit (750 counted a second, Firmware facts 2026-11-18): under the screen task's 8 s watchdog. */
#define DEADMAN_BLOCKS 4500u

static const uint32_t quant_ticks[PV_QUANTS] = PV_QUANT_TICKS;

struct pv_event { uint8_t type, pad[7]; uint32_t node; uint16_t id, pad2; int32_t value; uint32_t pad3; };

struct pv_pad7 {
    uint8_t track, loop, dbl, excl;         /* settings (PV_MSG_SET); excl: Excl Group, 0 X, 1-4 A-D (PV_MSG_EXCL) */
    uint8_t want, serial, active, prefetched;   /* want: playing asked; active: heard (playing or fading) */
    uint8_t in_gap, quant, pend, timed;     /* pend: 0 none, 1 start (or restart) asked, 2 stop asked;
                                               timed: target holds the grid point it is due at */
    uint8_t tail, from, clip_hold, mon;     /* tail: the previous instance fades out after a restart;
                                               from: frame of this block the pad starts at;
                                               clip_hold: blocks the clip flag stays up after a full-scale sample;
                                               mon: Rec Mon (PV_MON_*; PV_MSG_SET) */
    uint32_t pos;                           /* frame */
    uint32_t frac;                          /* fraction of a frame, 2^-32 */
    float gain;                             /* fade gain, 0-1 */
    uint32_t gaps;
    int64_t target;                         /* tick the pending start or stop is due at */
    uint32_t tpos, tfrac;                   /* tail */
    float tgain;
    float lvl;                              /* level as a linear gain, 0.001-2.0 (-60 to +6 dB; PV_MSG_SET) */
};
struct pv_track7 {
    uint8_t on_pads;                          /* plays its pads (or live input), not its takes */
    uint8_t warm;                           /* on pads, but its takes are read again before rejoining */
    uint8_t ch;                             /* channels its takes read in its last block */
    uint8_t gov;                            /* this block: Pads view decides what it hears (rec_mon) */
    float a;                                /* takes (stock player) share of its sound, 0-1, ramps */
    float ig;                               /* live input share while on pads, 0-1, ramps */
    uint32_t mask[2];                       /* stream ids 0-63 its takes read in this block */
};
struct snap { float l[MAX_FRAMES], r[MAX_FRAMES]; int stereo; };   /* a track's live input, one block */
#define NO_END 0xffu
struct pv_rec7 {                            /* a pad's recording (PV_MSG_REC; phase 3) */
    uint8_t state, serial, quant, stereo;   /* state PV_RS_*; quant: Rec Quant index */
    uint8_t from, to, timed, end_set;       /* this block: first frame written, frame it ends at (NO_END);
                                               timed: start_at is the grid point it waits for */
    uint32_t len;                           /* Length in ticks, 0 Custom */
    uint32_t frames;                        /* frames written */
    int64_t start_at, end_at;               /* ticks */
    uint8_t toplay, spare[3];               /* RecToPlay (PV_MSG_REC bit 24) */
};
/* AXI SRAM 0x2404B900 (Firmware facts: free for hook state), audio processor only. */
struct pv_state7 {
    uint32_t magic;
    uint32_t seq;
    uint32_t track_gaps;
    uint32_t published_seq;
    uint32_t track_in_gap[2];               /* ids 0-63: the last read found a block missing */
    struct pv_pad7 pad[PV_PADS];            /* at +24 (the emulator test reads it) */
    uint32_t track_reads;
    uint32_t last_play[PV_PADS];            /* seq of the pad's last play message (dead-man) */
    struct pv_track7 tr[PV_TRACKS];
    int64_t rejoin;                         /* tick the tracks return to their takes */
    uint8_t rejoin_pending, cmd_serial, was_playing, cur;   /* cur: track whose player runs, or NO_TRACK */
    uint8_t mute, lr_on, lr_pad, lr_mon;    /* mute: cur's take reads return silence; lr_*: PV_MSG_LR */
    uint32_t boot;                          /* the interface start count last seen (PV_MSG_BOOT) */
    struct pv_rec7 rec[PV_PADS];
    float pk[PV_TRACKS][2];                 /* each track's input peak, falling back (meters off the page) */
    uint8_t hold[2][64];                    /* Load and Record track: the last 64 block peaks (enc_db), as the
                                               blackbox meter (largest of the last 64 blocks) */
    uint8_t hold_i, hold_t;                 /* next ring entry; the track the ring holds (NO_HOLD: none) */
    uint8_t focus, lr_track, lr_gov, spare2;   /* PV_MSG_FOCUS; PV_MSG_LR */
    struct snap sn;                         /* here, not on the audio stack */
    uint8_t pr_on, pr_ser, spare6[2];       /* 7a, preview (PV_MSG_PREV): playing; its serial */
    uint32_t pr_pos, pr_seq;                /* frame; seq of its last message */
    float pr_gain;
    void *pr_c;                             /* the stream cache, as the players see it */
    uint16_t trk_pads[PV_TRACKS];           /* c7: bit i, pad i is on the track; set each block after block_begin, as
                                               pad_tracks (in what was spare_mem) */
    uint32_t tm[3];                         /* c12 test build: cycles this second in render's start (to the play call),
                                               pad_direct's gain loop, render's end (from mixed); read and reset by
                                               cm7_cpu.c */
    struct pv_ucache {                      /* c14: each pad's step grid point in samples, as Transport::SamplesUntil
                                               computes it from the transport's clock reference (transport +8, 20
                                               bytes: tick and sample anchors, rate); kept while that reference and
                                               the grid point stay the same */
        uint32_t ref[5];
        uint16_t valid, spare;
        struct { int32_t at; uint32_t smp; } e[PV_PADS];
    } uc;
    uint8_t spare_mem[4u + 20u * PV_PADS - 20u - 2u * PV_TRACKS - 12u - 24u - 8u * PV_PADS];  /* the phase 3 memory copy until 6o (removed; never on
                                               since the Stream bar, 2026-11-29); kept so later offsets stay */
    uint32_t start_seq[PV_PADS];            /* seq the pad last started at: the newest is culled first */
    uint8_t behind[PV_PADS];                /* consecutive look-ahead reads that found the block missing */
    uint32_t cull_until, clear_at;          /* cull_until unused (warn only); seq the overload ends */
    uint8_t cull_count, overload, spare4[2];
    struct pv_hold7 {                       /* a recording's start in held stream-cache blocks (PV_MSG_HOLD) */
        uint16_t blk[2][PV_HOLD_BLOCKS];    /* cache block indices, left (or mono) and right */
        uint8_t n, on, needed, started;     /* blocks per channel; complete; still played; RecToPlay started it */
        uint32_t frames, total;             /* frames held; frames recorded (the loop's length) */
    } hld[PV_PADS];
    uint8_t hacc[2], hsub, hpub;            /* Load and Record meter: the peak of the 4 blocks building one ring
                                               entry (128 frames, a blackbox block); blocks of each; blocks since
                                               the meters were last published (spec Eighth pass) */
    struct pv_ext7 {                        /* phase 4: the part that plays, and the fades (PV_MSG_START, _LEN, _FADE) */
        uint32_t start, len;                /* frames; len 0: to the end of the file */
        uint16_t fin, fout;                 /* Fade In and Fade Out values, 0-1000 */
        float env;                          /* the fade's gain now, 0-1 */
        float ex, edx;                      /* the fade's place on its curve, 0-1, and its step per frame */
        uint8_t emode, soft;                /* emode: E_*; soft: the stop asked fades out with Fade Out */
        uint8_t sync, sact;                 /* phase 5: Sync (PV_SYNC_*); sact: this play runs in steps */
        uint16_t beats, step;               /* Beat Count, 0 Auto; the step playing */
        uint16_t nsteps, scnt;              /* steps in the loop; frames into the main instance's 256-frame S-curve
                                               fade-in (JOIN_N: none) */
        uint16_t tcnt, seam;                /* the tail's S-curve fade-out (JOIN_N: a linear 5 ms fade); seam (6u): this
                                               pass's file-end seam, 0 not decided, SEAM_FADE or SEAM_SMOOTH */
        int32_t next_at, loop_at;           /* ticks: the next step's grid point; the loop's start */
        uint32_t part, step_ticks;          /* frames of the file per step; ticks per step */
    } ext[PV_PADS];
    uint8_t wpad, want[3];                  /* PV_MSG_FOCUS [8:4]: the Waveform screen's pad + 1, 0 none. want (5k,
                                               PV_MSG_WANT): its value + 1 [23:0] (pad [3:0], block [23:4]), 0 none */
    uint16_t armed;                         /* PV_MSG_LR [27:12]: pads armed on the grid (arm model, Roadmap 4) */
    uint16_t pad_tracks;                    /* CPU performance (2026-12-08): bit k, a pad is on track k; set each
                                               block after block_begin; tracks without one skip the pad loops */
};
enum { E_FULL, E_IN, E_OUT };
#define JOIN_N 256u                 /* phase 5: a step join, 256 frames (5.3 ms), S-curve (spec, Sync and Beat Count) */
static const uint32_t sync_ticks[PV_SYNCS] = PV_SYNC_TICKS;
#include <stddef.h>
const uint32_t pads7_ext_offset = offsetof(struct pv_state7, ext);   /* read by the emulator test (phase 4) */
const uint32_t pads7_ext_size = sizeof(struct pv_ext7);            /* read by the emulator test (phase 5) */
const uint32_t pads7_want_offset = offsetof(struct pv_state7, want);   /* read by the emulator test (5k) */
_Static_assert(offsetof(struct pv_state7, tm) == 0x980u, "cm7_cpu.c reads tm at 0x2404C280 (c12)");
#define ST ((volatile struct pv_state7 *)0x2404b900u)
/* 4 KB of the 18 KB free there (Firmware facts); phase 3 grew it past 2 KB; no other payload uses the area. */
#define NO_HOLD 0xffu                  /* hold_t: the meter ring holds no track */
_Static_assert(sizeof(struct pv_state7) <= 0x1000, "state size");
_Static_assert(offsetof(struct pv_state7, start_seq) - offsetof(struct pv_state7, pr_on) == 4u + 20u * PV_PADS, "7a: the preview took 20 bytes of spare_mem; later offsets stay");
_Static_assert(sizeof(struct pv_pad7) == 56, "the emulator test reads pads in steps of 56");

static volatile struct pv_state7 *st(void) {
    volatile struct pv_state7 *s = ST;
    if (s->magic != PV_MAGIC) {
        volatile uint8_t *b = (volatile uint8_t *)s;
        for (unsigned i = 0; i < sizeof(struct pv_state7); i++) b[i] = 0;
        for (unsigned i = 0; i < PV_PADS; i++) {
            volatile struct pv_pad7 *p = &s->pad[i];
            p->track = PV_TRACK_NONE; p->loop = 1; p->excl = 0; p->quant = PV_QUANT_DEFAULT; p->lvl = 1.0f;
            p->mon = PV_MON_AUTO;
        }
        for (unsigned t = 0; t < PV_TRACKS; t++) { s->tr[t].a = 1.0f; s->tr[t].ig = 1.0f; }
        s->hold_t = NO_HOLD;
        s->cur = NO_TRACK;
        s->magic = PV_MAGIC;
    }
    return s;
}

static void clean_line(volatile void *p) {
    __asm__ volatile("dsb" ::: "memory");
    SCB_DCCMVAC = (uint32_t)p;
    __asm__ volatile("dsb" ::: "memory");
}
/* A cache block's samples (descriptor +0: its SDRAM address; descriptors at cache + 4, 0x18 bytes each: read,
 * StreamCache::Block 0x0810C680 and AllocBlocks 0x0805A858). */
static volatile float *blk_data(void *c, uint16_t idx) {   /* 0 for an index not set (0xFFFF) or an address
                                                                 outside SDRAM (review 2026-11-30 M-2) */
    if (idx >= 288u) return 0;
    uint32_t a = *(volatile uint32_t *)((uint8_t *)c + 4u + (uint32_t)idx * 0x18u);
    return a >= 0xc0000000u && a <= 0xc4000000u - SC_BLOCK_FRAMES * 4u && !(a & 3u) ? (volatile float *)a : 0;
}
static void clean_range(volatile const void *p, uint32_t bytes) {   /* written samples leave no dirty line behind: the
                                                                 block is freed and refilled by the interface later */
    uint32_t a = (uint32_t)p & ~31u, e = (uint32_t)p + bytes;
    __asm__ volatile("dsb" ::: "memory");
    for (; a < e; a += 32u) SCB_DCCMVAC = a;
    __asm__ volatile("dsb" ::: "memory");
}
static void hold_clear(volatile struct pv_state7 *s, unsigned i) {
    volatile struct pv_hold7 *h = &s->hld[i];
    h->on = 0; h->n = 0; h->needed = 0; h->frames = 0; h->total = 0;
    for (unsigned c = 0; c < 2u; c++)                         /* not set: no block (review 2026-11-30 M-2) */
        for (unsigned k = 0; k < PV_HOLD_BLOCKS; k++) h->blk[c][k] = 0xffffu;
}

static int64_t t_pos(uint8_t *t) { return *(volatile int64_t *)(t + T_POS); }

static int32_t until(uint8_t *t, int64_t at);
static uint8_t next_serial(uint8_t v) { return (uint8_t)(v >= 255u ? 1u : v + 1u); }   /* as the interface counts */

/* pos modulo q, 0 to q - 1, in 32 bits (no 64-bit divide in the payload; 2^31 ticks are 13 days at 120 BPM). */
static int32_t grid_off(int64_t pos, uint32_t q) {
    int32_t p = pos > 0x7fffffffLL ? 0x7fffffff : pos < -0x7fffffffLL ? -0x7fffffff : (int32_t)pos;
    int32_t r = p % (int32_t)q;
    return r < 0 ? r + (int32_t)q : r;
}

/* The first grid point of length q at or after pos (q 0: pos). */
static int64_t grid_ceil(int64_t pos, uint32_t q) {
    if (!q) return pos;
    int32_t r = grid_off(pos, q);
    return r ? pos - r + (int64_t)q : pos;
}

/* The tick a request made now is due at, for quantize length q (0: now). Returns 1 with *at set, or 0 to act
 * now (no quantize, exactly on a grid point, or within the 8 ms grace after one). */
static int due_tick(uint8_t *t, uint32_t q, int64_t *at) {
    if (!q) return 0;
    int64_t pos = t_pos(t);
    int64_t r = grid_off(pos, q);
    if (r == 0) return 0;
    int64_t last = pos - r;
    int32_t since = -SAMPLES_UNTIL(t, &last);
    if (since >= 0 && since <= GRACE_SAMPLES) return 0;
    *at = last + (int64_t)q;
    return 1;
}

/* Samples from the start of this block until tick `at`, limited to [0, 1 << 30). */
static int32_t until(uint8_t *t, int64_t at) {
    int32_t d = SAMPLES_UNTIL(t, (const int64_t *)&at);
    return d < 0 ? 0 : d;
}
/* c14: until() for pad i's step grid point at, the same value: SamplesUntil is clock_ticks_to_samples(t + 8, at)'s
 * low word minus the transport's sample counter's low word (read, 0x08058c88); the first part depends only on the
 * 20-byte clock reference and at (read, 0x0804CD38), so it is kept per pad until either changes. */
#define TICKS_TO_SAMPLES ((void (*)(int64_t *, const volatile uint8_t *, const int64_t *))0x0804cd39u)
__attribute__((noinline, section(".cave2"))) static int32_t until_pad(volatile struct pv_state7 *s, unsigned i, uint8_t *t,
                                                                     int64_t at) {
    volatile struct pv_ucache *u = &s->uc;
    const volatile uint32_t *ref = (const volatile uint32_t *)(t + 8);
    if (u->ref[0] != ref[0] || u->ref[1] != ref[1] || u->ref[2] != ref[2] || u->ref[3] != ref[3] || u->ref[4] != ref[4]) {
        for (unsigned k = 0; k < 5u; k++) u->ref[k] = ref[k];
        u->valid = 0;
    }
    uint32_t smp;
    if (((u->valid >> i) & 1u) && (int64_t)u->e[i].at == at) smp = u->e[i].smp;
    else {
        int64_t out;
        TICKS_TO_SAMPLES(&out, t + 8, &at);
        smp = (uint32_t)out;
        if (at >= -0x80000000LL && at <= 0x7fffffffLL) {
            u->e[i].at = (int32_t)at; u->e[i].smp = smp; u->valid = (uint16_t)(u->valid | 1u << i);
        }
    }
    int32_t d = (int32_t)(smp - *(volatile uint32_t *)t);
    return d < 0 ? 0 : d;
}

static void stop_now(volatile struct pv_pad7 *p) { p->want = 0; p->pend = 0; p->timed = 0; }
static void stop_hard(volatile struct pv_state7 *s, unsigned i);   /* the 5 ms fast cut (STOP, Excl Group) */

/* Fade In and Fade Out (phase 4 design): the blackbox's Attack and Release (spec, Pads and pad modes, Envelope timing).
 * Times [read: spec]: Fade In 9 s x (v / 1000)^3, 0 none; Fade Out 256 frames + 38 s x (v / 1000)^3. Curves: the spec
 * gives only points of the blackbox's 1,025-point tables, so these 17-point tables are fitted to them [worked out:
 * Attack 40% at a quarter, 68% at half; Release about straight in dB, -11 dB at a quarter, -22 dB at half, -44 dB at
 * seven eighths, then to silence; the shape between the points is guessed]. Fade In applies when the pad starts, not at
 * a loop restart; Fade Out from below full level continues the curve from that level (spec). */
static const float att_tab[17] = {0.0f, 0.108f, 0.212f, 0.309f, 0.400f, 0.482f, 0.556f, 0.621f, 0.680f, 0.733f, 0.781f,
                                  0.825f, 0.866f, 0.903f, 0.937f, 0.970f, 1.0f};
static const float rel_tab[17] = {1.0f, 0.7286f, 0.5309f, 0.3868f, 0.2818f, 0.2054f, 0.1496f, 0.1090f, 0.0794f, 0.0521f, 0.0341f, 0.0224f, 0.0147f, 0.0096f, 0.0063f, 0.0032f, 0.0000f};   /* dB: -2.75 a step to 8/16, -3.67 a step to 14/16 (-44 dB), then to silence */
static float tab_at(const float *t, float x) {
    if (x <= 0.0f) return t[0];
    if (x >= 1.0f) return t[16];
    float f = x * 16.0f;
    int k = (int)f;
    return t[k] + (t[k + 1] - t[k]) * (f - (float)k);
}
static float cube_frames(uint32_t v, float secs) {           /* secs x (v / 1000)^3, in frames at 48 kHz */
    float a = (float)(v <= PV_FADE_MAX ? v : PV_FADE_MAX) * 0.001f;
    return secs * 48000.0f * a * a * a;
}
static void fade_in_start(volatile struct pv_ext7 *x) {
    float n = cube_frames(x->fin, 9.0f);
    x->soft = 0;
    if (n < 1.0f) { x->emode = E_FULL; x->env = 1.0f; return; }
    x->emode = E_IN; x->ex = 0.0f; x->edx = 1.0f / n; x->env = 0.0f;
}
/* A stop that fades out with Fade Out: from the place on the Release curve where its level is now. */
static void stop_soft(volatile struct pv_state7 *s, unsigned i) {
    volatile struct pv_pad7 *p = &s->pad[i];
    volatile struct pv_ext7 *x = &s->ext[i];
    stop_now(p);
    if (!p->active) return;
    float lv = x->emode == E_FULL ? 1.0f : x->env, at = 1.0f;
    if (x->emode == E_OUT) return;                            /* already fading out */
    for (int k = 0; k < 16; k++)                              /* the curve falls: find the step holding lv */
        if (rel_tab[k + 1] <= lv) {
            float d = rel_tab[k] - rel_tab[k + 1];
            at = ((float)k + (d > 0.0f ? (rel_tab[k] - lv) / d : 0.0f)) * (1.0f / 16.0f);
            break;
        }
    x->emode = E_OUT; x->soft = 1; x->ex = at; x->env = lv;
    x->edx = 1.0f / (256.0f + cube_frames(x->fout, 38.0f));
}
static void stop_hard(volatile struct pv_state7 *s, unsigned i) { stop_now(&s->pad[i]); s->ext[i].soft = 0; }
/* STOP (2026-12-19; until then every pad was cut and nothing stayed queued, as the blackbox): a playing pad stops
 * with the fast cut and waits to start, from its Start, at the next PLAY; one already waiting keeps waiting. Only a tap
 * on the pad ends that. A pad waiting to stop stops. Of an Excl Group, the pad tapped last waits, not the one it was about
 * to replace. */
__attribute__((noinline)) static void pad_wait(volatile struct pv_state7 *s, unsigned i) {
    volatile struct pv_pad7 *p = &s->pad[i];
    unsigned w = p->pend != 2u && (p->want || p->pend);
    if (p->want && p->excl)
        for (unsigned j = 0; j < PV_PADS; j++)
            if (j != i && s->pad[j].excl == p->excl && !s->pad[j].want && s->pad[j].pend) w = 0;
    stop_hard(s, i);
    p->pend = (uint8_t)w;
}
/* The fade's gain for n frames into e; 1 when the fade is done (E_OUT: the pad is silent). */
static int fade_run(volatile struct pv_ext7 *x, float *e, uint32_t n) {
    float v = x->env, ex = x->ex, dx = x->edx;
    unsigned m = x->emode;
    for (uint32_t k = 0; k < n; k++) {
        if (m == E_IN) { ex += dx; if (ex >= 1.0f) { m = E_FULL; v = 1.0f; } else v = tab_at(att_tab, ex); }
        else if (m == E_OUT) { ex += dx; v = ex >= 1.0f ? 0.0f : tab_at(rel_tab, ex); }
        else v = 1.0f;
        e[k] = v;
    }
    x->env = v; x->ex = ex; x->emode = (uint8_t)m;
    return m == E_OUT && ex >= 1.0f;
}

/* A pad starts (or restarts) at frame `from` of this block; the track goes on pads. As the blackbox (Excl Group,
 *  2026-11-30; spec Recording, Eighth pass 4): the other pads of its Excl Group A-D stop at this sample; with
 * Excl X (none) no other pad stops, and pads on one track play together. */
static void start_now(volatile struct pv_state7 *s, unsigned i, uint32_t from) {
    volatile struct pv_pad7 *p = &s->pad[i];
    s->start_seq[i] = s->seq;
    s->behind[i] = 0;
    volatile struct pv_ext7 *x = &s->ext[i];
    if (p->active && p->gain > 0.0f) {                       /* the old instance fades out at its fade's level */
        p->tail = 1; p->tpos = p->pos; p->tfrac = p->frac;
        p->tgain = p->gain * (x->emode == E_FULL ? 1.0f : x->env);
        x->tcnt = JOIN_N;                                     /* a restart: the 5 ms fade */
    }
    x->seam = 0;                                              /* 6u: decided again near the file's end */
    x->scnt = JOIN_N;                                         /* the first start: Fade In and the 5 ms fade, no S-curve
                                                                 (phase 5 design: ours keeps Fade In) */
    x->sact = (uint8_t)(x->sync != PV_SYNC_NONE && p->quant != 0u ? 2u : 0u);   /* steps planned at the first render
                                                                 (phase 5: Sync acts only with Quantize and Sync not None) */
    p->pos = x->start; p->frac = 0; p->gain = 0.0f; p->prefetched = 0; p->in_gap = 0;   /* from Start (phase 4) */
    fade_in_start(x);
    p->want = 1; p->active = 1; p->pend = 0; p->timed = 0;
    p->from = (uint8_t)(from < MAX_FRAMES ? from : 0u);
    if (p->excl)
        for (unsigned j = 0; j < PV_PADS; j++)
            if (j != i && s->pad[j].excl == p->excl && (s->pad[j].want || s->pad[j].pend == 1u)) stop_hard(s, j);
    if (p->track < PV_TRACKS) {
        s->tr[p->track].on_pads = 1;
        s->tr[p->track].warm = 0;
    }
}

static void start_request(volatile struct pv_state7 *s, unsigned i, uint8_t *t) {
    volatile struct pv_pad7 *p = &s->pad[i];
    if (p->excl)                                              /* the last pad tapped wins (2026-12-01; review
                                                                 2026-12-01 I-3): other members of its Excl Group
                                                                 still waiting to start are cancelled */
        for (unsigned j = 0; j < PV_PADS; j++)
            if (j != i && s->pad[j].excl == p->excl && !s->pad[j].want && s->pad[j].pend == 1u) {
                s->pad[j].pend = 0; s->pad[j].timed = 0;
            }
    uint32_t q = quant_ticks[p->quant < PV_QUANTS ? p->quant : 0u];
    if (t && t[T_PLAYING]) {
        int64_t at;
        if (due_tick(t, q, &at)) { p->pend = 1; p->timed = 1; p->target = at; }
        else start_now(s, i, 0);
    } else if (!q) start_now(s, i, 0);                       /* quantize None plays with the transport stopped */
    else { p->pend = 1; p->timed = 0; }                      /* waits for PLAY */
}

static void stop_request(volatile struct pv_state7 *s, unsigned i, uint8_t *t) {
    volatile struct pv_pad7 *p = &s->pad[i];
    if (p->pend == 2u) return;                               /* a stop already waits: it keeps its time */
    if (!p->want) { p->pend = 0; p->timed = 0; return; }     /* waiting to start: cancelled */
    uint32_t q = quant_ticks[p->quant < PV_QUANTS ? p->quant : 0u];
    int64_t at;
    if (t && t[T_PLAYING] && due_tick(t, q, &at)) { p->pend = 2; p->timed = 1; p->target = at; }
    else stop_soft(s, i);                                    /* Fade Out from now (phase 4) */
}

static void arrange(volatile struct pv_state7 *s, uint8_t *t) {
    if (!(t && t[T_PLAYING])) {                              /* stopped: at once */
        for (unsigned i = 0; i < PV_PADS; i++) stop_hard(s, i);
        for (unsigned k = 0; k < PV_TRACKS; k++) { s->tr[k].on_pads = 0; s->tr[k].warm = 0; }
        s->rejoin_pending = 0;
        return;
    }
    int64_t pos = t_pos(t), r = grid_off(pos, BAR_TICKS);
    int64_t bar = pos - r + BAR_TICKS;
    for (unsigned k = 0; k < 64u && SAMPLES_UNTIL(t, &bar) < REJOIN_LEAD; k++) bar += BAR_TICKS;
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_pad7 *p = &s->pad[i];
        if (p->want) { p->pend = 2; p->timed = 1; p->target = bar; }
        else { p->pend = 0; p->timed = 0; }
    }
    for (unsigned k = 0; k < PV_TRACKS; k++) if (s->tr[k].on_pads) s->tr[k].warm = 1;
    s->rejoin = bar;
    s->rejoin_pending = 1;
}

/* At the Arrangement bar: every track on pads with no pad playing on it returns to its takes. A pad started
 * after the command keeps its track on pads. */
__attribute__((noinline, section(".cave2"))) static void rejoin_now(volatile struct pv_state7 *s) {
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        if (!s->tr[k].on_pads) continue;
        int busy = 0;
        for (unsigned i = 0; i < PV_PADS; i++) if (s->pad[i].track == k && (s->pad[i].want || s->pad[i].pend)) busy = 1;
        if (!busy) { s->tr[k].on_pads = 0; s->tr[k].warm = 0; }
    }
    s->rejoin_pending = 0;
}

/* Recording (phase 3). A recording waits for its Rec Quant point (for PLAY when stopped), then the pad's track
 * writes its input to record stream PV_REC0 + pad from that frame (pads_player_process); it ends after Length,
 * at the Rec Quant point after an END, at once on CUT or STOP. A stop before it started cancels it. */
static const uint32_t len_ticks[PV_LENS] = PV_LEN_TICKS;

static void rec_begin(volatile struct pv_state7 *s, unsigned i, int64_t at, uint32_t from) {
    volatile struct pv_rec7 *r = &s->rec[i];
    /* No other pad stops when a recording starts (blackbox, spec Recording, Eighth pass 4; 2026-11-30): the
     * interface counts the pads that play on (rec_load). */
    r->state = PV_RS_RECORDING;
    r->start_at = at;
    r->from = (uint8_t)(from < MAX_FRAMES ? from : 0u);
    if (r->len && !r->end_set) { r->end_at = at + (int64_t)r->len; r->end_set = 1; }
}

static void rec_end_now(volatile struct pv_rec7 *r) {
    if (r->state == PV_RS_WAITING) r->state = PV_RS_CANCELLED;
    else if (r->state == PV_RS_RECORDING || r->state == PV_RS_STOPPING) r->to = 0;
}

static void rec_end_quant(volatile struct pv_rec7 *r, uint8_t *t) {
    if (r->state == PV_RS_WAITING) { r->state = PV_RS_CANCELLED; return; }
    if (r->state != PV_RS_RECORDING) return;
    int64_t at;
    if (t && t[T_PLAYING] && due_tick(t, quant_ticks[r->quant < PV_QUANTS ? r->quant : 0u], &at)) {
        if (!r->end_set || at < r->end_at) { r->end_at = at; r->end_set = 1; }
        r->state = PV_RS_STOPPING;
    } else r->to = 0;
}

/* Once a block, after the messages: starts and ends due in this block. */
static void rec_block(volatile struct pv_state7 *s, uint8_t *t, int playing, int stopped_now) {
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_rec7 *r = &s->rec[i];
        if (stopped_now) {                                    /* STOP: a recording ends and is kept */
            if (r->state == PV_RS_RECORDING || r->state == PV_RS_STOPPING) r->to = 0;
            else if (r->state == PV_RS_WAITING && r->timed) r->state = PV_RS_CANCELLED;
        }
        if (!playing) continue;
        if (r->state == PV_RS_WAITING) {
            uint32_t q = quant_ticks[r->quant < PV_QUANTS ? r->quant : 0u];
            if (!r->timed) {
                int64_t at;
                if (due_tick(t, q, &at)) { r->timed = 1; r->start_at = at; }
                else { rec_begin(s, i, t_pos(t), 0); }
            }
            if (r->state == PV_RS_WAITING) {
                int32_t d = until(t, r->start_at);
                if (d < (int32_t)MAX_FRAMES) rec_begin(s, i, r->start_at, (uint32_t)d);
            }
        }
        if ((r->state == PV_RS_RECORDING || r->state == PV_RS_STOPPING) && r->end_set && r->to == NO_END) {
            int32_t d = until(t, r->end_at);
            if (d < (int32_t)MAX_FRAMES) r->to = (uint8_t)(d > r->from ? d : r->from);
        }
    }
}

/* A recording held in cache blocks just ended at frame `to` of this block (Stream bar, 2026-11-29): with RecToPlay
 * (transport running: not after STOP, R2) the pad starts at that frame, the end sample, with the next play serial
 * (PV_RS_STARTED tells the interface), and plays its start from the hold until its file's blocks are cached. */
static void hold_finish(volatile struct pv_state7 *s, unsigned i, uint8_t *t, uint32_t to) {
    volatile struct pv_rec7 *r = &s->rec[i];
    volatile struct pv_pad7 *p = &s->pad[i];
    volatile struct pv_hold7 *h = &s->hld[i];
    uint32_t cap = (uint32_t)h->n * SC_BLOCK_FRAMES;
    h->total = r->frames;
    h->frames = r->frames < cap ? r->frames : cap;
    p->quant = r->quant;                                      /* as the interface sets it: the loop's own grid */
    if (r->toplay && t && t[T_PLAYING]) {
        start_now(s, i, to);
        p->serial = next_serial(p->serial);
        s->last_play[i] = s->seq;
        h->started = 1;
        h->needed = 1;
    }
}

/* A new start of the interface: every pad silent, every track on its takes. */
static void reset_all(volatile struct pv_state7 *s) {
    for (unsigned i = 0; i < PV_PADS; i++) {
        s->rec[i].state = PV_RS_IDLE; s->rec[i].serial = 0; hold_clear(s, i);
    }
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_pad7 *p = &s->pad[i];
        p->want = 0; p->pend = 0; p->timed = 0; p->active = 0; p->gain = 0.0f; p->tail = 0; p->from = 0;
        p->serial = 0;                                        /* the interface counts from 1 again (review m-1) */
        s->behind[i] = 0;                                     /* review 2026-11-30 I-1 */
    }
    s->cmd_serial = 0;
    s->pr_on = 0; s->pr_ser = 0;
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        s->tr[k].on_pads = 0; s->tr[k].warm = 0; s->tr[k].a = 1.0f; s->tr[k].ig = 1.0f;
    }
    s->rejoin_pending = 0;
}

/* Messages on node 18. Settings set state absolutely; a start, stop or command acts once per new serial or on a
 * change of state, so reading the same list again changes nothing. */
static void read_messages(volatile struct pv_state7 *s, uint8_t *args, uint8_t *t) {
    struct pv_event ev;
    void *list = GET_EVENTS(args, PV_NODE);
    for (unsigned i = 0; i < 64u; i++) {
        uint32_t *w = (uint32_t *)&ev;
        for (unsigned k = 0; k < sizeof ev / 4; k++) w[k] = 0;
        if (!NEXT_EVENT(list, i, &ev)) break;
        if (ev.type != 0x39) continue;
        uint32_t v = (uint32_t)ev.value;
        unsigned pi = v & 15u;
        volatile struct pv_pad7 *p = &s->pad[pi];
        if (ev.id == PV_MSG_SET) {
            uint32_t track = (v >> 4) & 15u, g = v >> 16, q = (v >> 10) & 15u;   /* gain [31:16], 2^-14 units */
            uint8_t nt = (uint8_t)(track < PV_TRACKS ? track : PV_TRACK_NONE);
            if (nt != p->track && p->want && nt < PV_TRACKS) s->tr[nt].on_pads = 1;   /* moved while playing */
            p->track = nt;
            p->loop = (uint8_t)((v >> 8) & 1u);
            p->dbl = (uint8_t)((v >> 9) & 1u);
            p->quant = (uint8_t)(q < PV_QUANTS ? q : PV_QUANT_DEFAULT);
            p->mon = (uint8_t)((v >> 14) & 3u);
            p->lvl = (float)(g <= 32768u ? g : 32768u) * (1.0f / 16384.0f);   /* at most 2.0 (+6 dB) */
        } else if (ev.id == PV_MSG_START) {                  /* phase 4: the next start begins here */
            s->ext[pi].start = v >> 4;
        } else if (ev.id == PV_MSG_LEN) {
            s->ext[pi].len = v >> 4;
        } else if (ev.id == PV_MSG_FADE) {
            uint32_t a = (v >> 4) & 1023u, b = (v >> 14) & 1023u;
            s->ext[pi].fin = (uint16_t)(a <= PV_FADE_MAX ? a : PV_FADE_MAX);
            s->ext[pi].fout = (uint16_t)(b <= PV_FADE_MAX ? b : PV_FADE_MAX);
        } else if (ev.id == PV_MSG_SYNC) {                   /* phase 5: from the next start */
            uint32_t sy = (v >> 4) & 7u, bc = (v >> 7) & 1023u;
            s->ext[pi].sync = (uint8_t)(sy < PV_SYNCS ? sy : PV_SYNC_NONE);
            s->ext[pi].beats = (uint16_t)(bc <= PV_BEATS_MAX ? bc : 0u);
        } else if (ev.id == PV_MSG_WANT) {                   /* 5k: asked from the next block (the cache is known there) */
            uint32_t w = (v & 0xfffffu) + 1u;                 /* blocks under 65,536 (a 4 GB file: 27,000) */
            s->want[0] = (uint8_t)w; s->want[1] = (uint8_t)(w >> 8); s->want[2] = (uint8_t)(w >> 16);
        } else if (ev.id == PV_MSG_PREV) {                   /* 7a */
            uint8_t serial = (uint8_t)(v >> 8);
            s->pr_seq = s->seq;
            if (!(v & 1u)) { s->pr_on = 0; s->pr_ser = serial; }
            else if (serial != s->pr_ser) { s->pr_ser = serial; s->pr_on = 1; s->pr_pos = 0; s->pr_gain = 0.0f; }
        } else if (ev.id == PV_MSG_EXCL) {
            uint32_t g = (v >> 4) & 7u;
            p->excl = (uint8_t)(g <= PV_EXCL_MAX ? g : 0u);
        } else if (ev.id == PV_MSG_PLAY) {
            uint8_t serial = (uint8_t)(v >> 8);
            if (v & 32u) { stop_hard(s, pi); p->tail = 0; s->hld[pi].needed = 0; }   /* cut: the file is
                                                                 changing (2b) */
            else if (v & 16u) {
                s->last_play[pi] = s->seq;
                if (serial != p->serial) { p->serial = serial; start_request(s, pi, t); }
            } else if (v & 64u) { if (!(t && t[T_PLAYING])) pad_wait(s, pi); }   /* STOP with the transport stopped:
                                                                 a pad that plays there (Quantize None); running, the
                                                                 transport's stop does it */
            else stop_request(s, pi, t);
        } else if (ev.id == PV_MSG_REC) {
            volatile struct pv_rec7 *r = &s->rec[pi];
            unsigned act = (v >> 4) & 7u, rq = (v >> 7) & 15u, ln = (v >> 11) & 15u;
            uint8_t serial = (uint8_t)(v >> 16);
            if (act == PV_RA_ARM) {
                if (serial != r->serial) {
                    r->serial = serial;
                    r->quant = (uint8_t)(rq < PV_QUANTS ? rq : PV_QUANT_DEFAULT);
                    r->len = len_ticks[ln < PV_LENS ? ln : 0u];
                    r->stereo = (uint8_t)((v >> 15) & 1u);
                    r->state = PV_RS_WAITING;
                    r->timed = 0; r->end_set = 0; r->from = 0; r->to = NO_END; r->frames = 0;
                    r->toplay = (uint8_t)((v >> 24) & 1u);
                    s->hld[pi].started = 0; s->hld[pi].needed = 0;
                }
            } else if (serial == r->serial) {
                if (act == PV_RA_CUT) rec_end_now(r);
                else if (act == PV_RA_END) rec_end_quant(r, t);
            }
        } else if (ev.id == PV_MSG_HOLD) {
            volatile struct pv_hold7 *h = &s->hld[pi];
            if (v & (1u << 18)) hold_clear(s, pi);
            else if (v & (1u << 17)) {
                unsigned nb = ((v >> 5) & 3u) + 1u;
                h->n = (uint8_t)(nb < PV_HOLD_BLOCKS ? nb : PV_HOLD_BLOCKS);
                h->on = 1;
            }
            else if (v & (1u << 16)) h->blk[(v >> 4) & 1u][((v >> 5) & 3u) < PV_HOLD_BLOCKS ? (v >> 5) & 3u : 0u] = (uint16_t)((v >> 7) & 511u);
        } else if (ev.id == PV_MSG_LR) {
            s->lr_pad = (uint8_t)(v & 15u);
            s->lr_on = (uint8_t)((v >> 4) & 1u);
            s->lr_gov = (uint8_t)((v >> 5) & 1u);
            s->lr_track = (uint8_t)((v >> 6) & 15u);
            s->lr_mon = (uint8_t)((v >> 10) & 3u);
            s->armed = (uint16_t)((v >> 12) & 0xffffu);
        } else if (ev.id == PV_MSG_FOCUS) {
            s->focus = (uint8_t)(v & 15u);
            s->wpad = (uint8_t)((v >> 4) & 31u);              /* phase 4: the Waveform screen's pad + 1 */
        } else if (ev.id == PV_MSG_BOOT) {
            if (v != s->boot) { reset_all(s); s->boot = v; }
        } else if (ev.id == PV_MSG_CMD) {
            uint8_t serial = (uint8_t)(v >> 8);
            if (serial != s->cmd_serial) {
                s->cmd_serial = serial;
                if ((v & 15u) == PV_CMD_ARRANGE) arrange(s, t);
            }
        }
    }
}

/* Once a block, at track 1's player (the first in the chain): transport start and stop, messages, and the
 * starts, stops and Arrangement bar due in this block. */
static void block_begin(volatile struct pv_state7 *s, uint8_t *args) {
    uint8_t *t = *(uint8_t **)args;                          /* BlamArgs +0: the transport */
    int playing = t && t[T_PLAYING];
    if (!playing && s->was_playing) {                         /* STOP, or a MIDI Stop */
        for (unsigned i = 0; i < PV_PADS; i++) pad_wait(s, i);
        if (s->rejoin_pending) rejoin_now(s);
    }
    int stopped_now = !playing && s->was_playing;
    int started_now = playing && !s->was_playing;
    s->was_playing = (uint8_t)playing;
    for (unsigned i = 0; i < PV_PADS; i++) { s->rec[i].from = 0; s->rec[i].to = NO_END; }
    read_messages(s, args, t);
    int waiting = 0;                                          /* stage 7: a pad recording armed while stopped */
    for (unsigned i = 0; i < PV_PADS; i++) if (s->rec[i].state == PV_RS_WAITING && !s->rec[i].timed) waiting = 1;
    if (started_now)                                          /* phase 5: pads queued while stopped start at PLAY itself,
                                                                 in its first block, whatever Quantize (spec, Quantized
                                                                 start and stop, sixth pass); with Count In too */
        for (unsigned i = 0; i < PV_PADS; i++)
            if (s->pad[i].pend == 1u && !s->pad[i].timed) start_now(s, i, 0);
    if (started_now && waiting) {                             /* PLAY with Count In on: the stock count-in bar, as
                                                                 stock record from a stop; it stays out of the pads */
        if (t[T_COUNTIN]) {                                   /* stock went back already when it also records a
                                                                 take (review I9): once only */
            int64_t back = t_pos(t);
            if (!t[T_RECORDING]) { back -= BAR_TICKS; LOCATE(t, &back); }
            int64_t from = back + BAR_TICKS;                  /* where PLAY was pressed */
            for (unsigned i = 0; i < PV_PADS; i++) {          /* each on its own grid from there (review I3) */
                volatile struct pv_rec7 *r = &s->rec[i];
                if (r->state == PV_RS_WAITING && !r->timed) {
                    r->timed = 1; r->start_at = grid_ceil(from, quant_ticks[r->quant < PV_QUANTS ? r->quant : 0u]);
                }
                volatile struct pv_pad7 *p = &s->pad[i];
                if (p->pend == 1u && !p->timed) {
                    p->timed = 1; p->target = grid_ceil(from, quant_ticks[p->quant < PV_QUANTS ? p->quant : 0u]);
                }
            }
        }
    }
    rec_block(s, t, playing, stopped_now);
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_pad7 *p = &s->pad[i];
        p->from = 0;
        if (!playing || !p->pend) continue;
        if (p->pend == 1u && !p->timed) {                     /* waited for PLAY: timed now */
            uint32_t q = quant_ticks[p->quant < PV_QUANTS ? p->quant : 0u];
            int64_t at;
            if (due_tick(t, q, &at)) { p->timed = 1; p->target = at; }
            else { start_now(s, i, 0); continue; }
        }
        int32_t d = until(t, p->target);
        if (d >= (int32_t)MAX_FRAMES) continue;
        if (p->pend == 1u) start_now(s, i, (uint32_t)d);
        else stop_soft(s, i);                                 /* at the grid point: Fade Out (phase 4) */
    }
    if (playing && s->rejoin_pending && until(t, s->rejoin) < (int32_t)MAX_FRAMES) rejoin_now(s);
}

/* m frames from frame `at` into l, r; past the end the file continues from its start when looping, else
 * silence. Returns 1 if a read found a block missing. */
struct pv_hold7;
/* Phase 4: the part that plays is frames base ... end - 1 of the file (Start and Length); positions are the file's. */
static int read_wrap(void *c, uint32_t id, uint32_t at, uint32_t base, uint32_t end,
                     int loop, float *l, float *r, uint32_t m, volatile struct pv_hold7 *hd, int file_ok, int hst) {
    int gap = 0;
    uint32_t done = 0;
    while (done < m) {
        if (at >= end) {
            if (!loop) {
                for (; done < m; done++) { l[done] = 0.0f; r[done] = 0.0f; }
                break;
            }
            at = base + (at - end) % (end - base);
        }
        uint32_t k = end - at;
        if (k > m - done) k = m - done;
        {
            uint32_t tq = CPULOG_CYC;                          /* c5t timing */
            /* c13: a Read that succeeds writes all k frames (bench/pads_read_full.py); only when it fails (or the file is
             * still opening) are they zeroed, and Read runs again, as on the zeroed buffer until c12 (Read leaves frames
             * unwritten when the stream was closed meanwhile: review I-4). */
            int ok = file_ok && READ_NATIVE(c, 0, (int64_t)at, id, l + done, r + done, (int)k);
            if (!ok) {
                for (uint32_t i = 0; i < k; i++) { l[done + i] = 0.0f; r[done + i] = 0.0f; }
                ok = file_ok && READ_NATIVE(c, 0, (int64_t)at, id, l + done, r + done, (int)k);
            }
            CPULOG_T[2] += CPULOG_CYC - tq;
            if (!ok && hd && at < hd->frames) {               /* the file's block is not cached yet: the hold */
                uint32_t kk = at + k > hd->frames ? hd->frames - at : k;
                for (uint32_t j = 0; j < kk; j++) {
                    uint32_t f = at + j, b = f / SC_BLOCK_FRAMES, o = f - b * SC_BLOCK_FRAMES;
                    volatile float *L = blk_data(c, hd->blk[0][b]), *R = hst ? blk_data(c, hd->blk[1][b]) : 0;
                    float a = L ? L[o] : 0.0f;
                    l[done + j] = a; r[done + j] = R ? R[o] : a;
                }
                if (kk < k) gap = 1;
            } else if (!ok) gap = 1;
        }
        done += k;
        at += k;
    }
    return gap;
}

/* One instance of a file: n frames from *pos at the speed into bl / br (br 0 for a mono bus), gain ramping
 * towards target. Returns 1 if a read found a block missing; *ended when a one-shot passed its end. */
struct inst { uint32_t pos, frac; float gain; };
static int play_inst(void *c, uint32_t id, uint32_t base, uint32_t end, uint32_t inc_i,
                     uint32_t inc_f, int loop, struct inst *in, float target, float *bl, float *br, uint32_t n, int *ended,
                     volatile struct pv_hold7 *hd, int file_ok, int hst, const float *em) {
    float l[TMP_FRAMES], r[TMP_FRAMES];
    uint32_t m;
    if (in->pos >= end) {
        if (loop) { in->pos = base; in->frac = 0; }
        else {                                                /* 6g: at or past the end with no wrap: silence (a step
                                                                 longer than the audio left, a tail from the file's
                                                                 end); until 6f it played from Start again (review
                                                                 2026-12-02 I-1). The gain still moves to its target. */
            float g = in->gain, d = FADE_STEP * (float)n;
            in->gain = g < target ? (g + d > target ? target : g + d) : (g - d < target ? target : g - d);
            in->pos = end; in->frac = 0; *ended = 1;
            return 0;
        }
    }
    int unity = inc_i == 1u && inc_f == 0u && in->frac == 0u;   /* a flag, not m == n (review M-1) */
    if (unity) m = n;
    else {
        uint64_t span = (uint64_t)in->frac + (uint64_t)(n - 1u) * inc_f;
        m = (uint32_t)(span >> 32) + (n - 1u) * inc_i + 2u;
        if (m > TMP_FRAMES) m = TMP_FRAMES;
    }
    int gap = read_wrap(c, id, in->pos, base, end, loop, l, r, m, hd, file_ok, hst);
    float g = in->gain;
    uint32_t idx = 0, frac = in->frac;
    if (unity && g == target) {                               /* c5 (cheaper pad player): speed 1 and the level steady,
                                                                 the usual case. The same arithmetic as the loop below
                                                                 with its ramp and interpolation steps left out: they
                                                                 change nothing here. */
        if (br) {
            if (em) for (uint32_t i = 0; i < n; i++) { float ge = g * em[i]; bl[i] += ge * l[i]; br[i] += ge * r[i]; }
            else for (uint32_t i = 0; i < n; i++) { bl[i] += g * l[i]; br[i] += g * r[i]; }
        } else for (uint32_t i = 0; i < n; i++) { float ge = em ? g * em[i] : g; bl[i] += ge * 0.5f * (l[i] + r[i]); }
    } else
    for (uint32_t i = 0; i < n; i++) {
        float a_l, a_r;
        if (unity) { a_l = l[i]; a_r = r[i]; }
        else {
            float f = (float)(frac >> 8) * (1.0f / 16777216.0f);
            uint32_t j = idx + 1u < m ? idx + 1u : idx;
            a_l = l[idx] + (l[j] - l[idx]) * f;
            a_r = r[idx] + (r[j] - r[idx]) * f;
            uint32_t nf = frac + inc_f;
            idx += inc_i + (nf < frac ? 1u : 0u);
            frac = nf;
            if (idx >= m) idx = m - 1u;
        }
        if (g < target) { g += FADE_STEP; if (g > target) g = target; }
        else if (g > target) { g -= FADE_STEP; if (g < target) g = target; }
        float ge = em ? g * em[i] : g;                        /* with Fade In or Fade Out (phase 4) */
        if (br) { bl[i] += ge * a_l; br[i] += ge * a_r; }
        else bl[i] += ge * 0.5f * (a_l + a_r);
    }
    in->gain = g;
    uint64_t adv = (uint64_t)n * inc_f + in->frac;
    uint32_t pos = in->pos + n * inc_i + (uint32_t)(adv >> 32);
    in->frac = (uint32_t)adv;
    *ended = 0;
    if (pos >= end) {
        if (loop) pos = base + (pos - end) % (end - base);
        else { pos = end; in->frac = 0; *ended = 1; }   /* stays at the end: a loop's join finds it there (5f: the
                                                                 reset to Start hid the end from the join) */
    }
    in->pos = pos;
    return gap;
}

/* Adds pad p (open in slot) into the bus l / r (r 0 for a mono bus), n frames. */
/* Phase 5: the join's S-curve, gain = (1 - cos(pi k / 256)) / 2 = sin^2(pi k / 512) for frame k of 256 (spec, step 4);
 * the fade-out is 1 minus it, so the two sum to 1. sin by its series to z^11: error under 1e-7 on [0, pi/2]. */
static float scurve(uint32_t k) {
    if (k >= JOIN_N) return 1.0f;
    float z = (float)k * (1.57079633f / (float)JOIN_N), z2 = z * z;
    float sn = z * (1.0f - z2 * (1.0f / 6.0f) * (1.0f - z2 * (1.0f / 20.0f) * (1.0f - z2 * (1.0f / 42.0f) *
                    (1.0f - z2 * (1.0f / 72.0f) * (1.0f - z2 * (1.0f / 110.0f))))));   /* CPU performance: no divides */
    return sn * sn;
}
/* 6u (2026-12-02, after loops recorded on the unit clicked at every restart): a loop that plays into the file's
 * end has no audio after it for its join, so until 6t its restart was a hard cut (the fading copy played Start, as the
 * main did; 6l). Decided once a pass, near the end: if the file's end runs on into Start (the seam's second difference
 * no larger than 4 x the audio's own around it, and at most 0.002 of full scale) the restart stays seamless as 6l; else
 * the instances fade out over the last JOIN_N frames before the file's end and the main fades in from Start on the
 * join's S-curve, a 10.7 ms dip (Ableton's Clip Fade does the same, up to 4 ms). Measured on the owner's recordings
 * (our recordings): the seam's high-frequency level 4-7.5 x the audio's before, 0.6-0.8 x
 * with this; 2.7 ms fades left 1.6-2.1 x, so the fade is all or nothing. Test sines 50 Hz-12 kHz stay seamless. */
#define SEAM_FADE 1u
#define SEAM_SMOOTH 2u
#define PRE_LEAD 4096u              /* 6w: frames before Start the loop's prefetch covers */
#define SEAM_PRE 4u                 /* 6w: this pass's restart is pre-rolled (below, in render) */
#define SEAM_TWRAP 8u               /* 6w: the tail of a smooth seam goes on from Start at the file's end */
#define SEAM_N 34u
__attribute__((noinline, section(".cave2"))) static uint16_t seam_decide(void *c, uint32_t id, uint32_t base, uint32_t length) {
    float la[SEAM_N], ra[SEAM_N], lb[SEAM_N], rb[SEAM_N];
    if (length < base + 2u * SEAM_N) return SEAM_FADE;
    if (!READ_NATIVE(c, 0, (int64_t)(length - SEAM_N), id, la, ra, (int)SEAM_N)) return SEAM_FADE;   /* not cached: fade */
    if (!READ_NATIVE(c, 0, (int64_t)base, id, lb, rb, (int)SEAM_N)) return SEAM_FADE;
    for (unsigned ch = 0; ch < 2u; ch++) {
        const float *a = ch ? ra : la, *b = ch ? rb : lb;
        float typ = 0.0f;
        for (unsigned k = 2; k < SEAM_N; k++) {
            float d = a[k] - 2.0f * a[k - 1u] + a[k - 2u], e = b[k] - 2.0f * b[k - 1u] + b[k - 2u];
            typ += (d < 0.0f ? -d : d) + (e < 0.0f ? -e : e);
        }
        typ *= 1.0f / (float)(2u * (SEAM_N - 2u));
        float j = b[0] - 2.0f * a[SEAM_N - 1u] + a[SEAM_N - 2u];
        if (j < 0.0f) j = -j;
        if (j > 4.0f * typ || j > 0.002f) return SEAM_FADE;
    }
    return SEAM_SMOOTH;
}
/* c5: 1 when every one of the n frames from q (frame << 32 | fraction, step st) is at least JOIN_N frames before the
 * file's end, so the fade to the end leaves its gains as they are. Frames only grow over the block, so the last decides. */
static int seam_far(uint64_t q, uint64_t st, uint32_t n, uint32_t length) {
    uint32_t f = (uint32_t)((q + (uint64_t)(n ? n - 1u : 0u) * st) >> 32);
    return f < length && length - f >= JOIN_N;
}
/* 6u: n gains of an instance from file frame pos (and frac) at the speed, times the fade to the file's end: 1 down to 0
 * over its last JOIN_N frames on the S-curve. */
static void seam_env(float *g, uint32_t n, uint32_t pos, uint32_t frac, uint32_t inc_i, uint32_t inc_f, uint32_t length) {
    uint64_t q = (uint64_t)pos << 32 | frac, st = (uint64_t)inc_i << 32 | inc_f;
    if (seam_far(q, st, n, length)) return;                   /* c5: no frame within JOIN_N of the end: nothing to do */
    for (uint32_t k = 0; k < n; k++, q += st) {
        uint32_t f = (uint32_t)(q >> 32), rem = f >= length ? 0u : length - f;
        if (rem < JOIN_N) g[k] *= scurve(rem);
    }
}
static int32_t tick32(int64_t v) { return v > 0x7fffffffLL ? 0x7fffffff : v < -0x7fffffffLL ? -0x7fffffff : (int32_t)v; }
/* Loop length and steps (spec, Loop length on the clock; With Sync active, step 1). Beat Count 1-512, or Auto: the part's
 * length in beats at the tempo now, under 2 beats to whole beats, else to the nearest multiple of the largest power of two
 * not above it. The loop is cut into Sync-length steps (one step when it holds fewer than 2: Slice), the part into as many
 * equal parts. Worked out again at every step, so a tempo change acts from the next step (design question 2, D). */
__attribute__((noinline, section(".cave2"))) static void plan_len(volatile struct pv_ext7 *x, uint8_t *t, uint32_t rl) {
    uint32_t L;
    if (x->beats) L = (uint32_t)x->beats * 960u;
    else {
        int64_t p0 = t_pos(t), p1 = p0 + 960;
        int32_t spb = SAMPLES_UNTIL(t, &p1) - SAMPLES_UNTIL(t, &p0);
        float b = (float)rl / (float)(spb > 0 ? spb : 24000);
        uint32_t nb;
        if (b < 2.0f) nb = (uint32_t)(b + 0.5f);
        else {
            uint32_t pw = 1;
            while (pw * 2u <= (uint32_t)b && pw < PV_BEATS_MAX) pw *= 2u;
            nb = (uint32_t)(b / (float)pw + 0.5f) * pw;
        }
        L = (nb < 1u ? 1u : nb > PV_BEATS_MAX ? PV_BEATS_MAX : nb) * 960u;
    }
    uint32_t S = sync_ticks[x->sync < PV_SYNCS ? x->sync : 0u], n = S && L / S >= 2u ? L / S : 1u;
    x->nsteps = (uint16_t)n;
    x->step_ticks = L / n;
    x->part = rl / n;
}
/* The grid point of the next step; after the last, the loop's restart at the nearest multiple of Quantize, or of the
 * loop's length when that is shorter (spec, step 5). */
__attribute__((noinline, section(".cave2"))) static void next_point(volatile struct pv_state7 *s, unsigned i) {
    volatile struct pv_ext7 *x = &s->ext[i];
    if ((uint32_t)x->step + 1u < x->nsteps) { x->next_at = x->loop_at + (int32_t)((x->step + 1u) * x->step_ticks); return; }
    uint32_t L = x->nsteps * x->step_ticks, q = quant_ticks[s->pad[i].quant < PV_QUANTS ? s->pad[i].quant : 0u];
    uint32_t g = q && q < L ? q : L;
    int64_t e = (int64_t)x->loop_at + (int64_t)L;
    int32_t r = g ? grid_off(e, g) : 0;
    x->next_at = tick32(r * 2 < (int32_t)g ? e - r : e - r + (int64_t)g);
}
__attribute__((noinline, section(".cave2"))) static void step_plan(volatile struct pv_state7 *s, unsigned i, uint8_t *t, uint32_t base, uint32_t rl, int first) {
    volatile struct pv_ext7 *x = &s->ext[i];
    (void)base;
    if (!t || !t[T_PLAYING] || !rl) { x->sact = 0; return; }
    if (first) {                                              /* the loop starts at its quantize point: the nearest */
        uint32_t q = quant_ticks[s->pad[i].quant < PV_QUANTS ? s->pad[i].quant : 0u];
        int64_t pos = t_pos(t);
        int32_t r = q ? grid_off(pos, q) : 0;
        x->loop_at = tick32(q && r * 2 >= (int32_t)q ? pos - r + (int64_t)q : pos - r);
        x->step = 0;
    }
    plan_len(x, t, rl);
    x->sact = 1;
    next_point(s, i);
}
/* At a join in steps: the next step, or the loop's restart; 0 when Loop is off and the last step ended. */
__attribute__((noinline, section(".cave2"))) static int step_next(volatile struct pv_state7 *s, unsigned i, uint8_t *t, uint32_t base, uint32_t rl) {
    volatile struct pv_ext7 *x = &s->ext[i];
    (void)base;
    if ((uint32_t)x->step + 1u < x->nsteps) x->step++;
    else {
        if (!s->pad[i].loop) { x->sact = 0; return 0; }
        x->loop_at = x->next_at; x->step = 0;
    }
    plan_len(x, t, rl);
    if (x->step >= x->nsteps) { x->loop_at = x->next_at; x->step = 0; }   /* fewer steps at the new tempo: the loop
                                                                 restarts here */
    next_point(s, i);
    return 1;
}

/* c6: 1 when a sample of l (or r) from frame `from` on is at full scale: |x| >= 1, infinity included, NaN not (as the
 * float test it replaces, a >= 1.0f). On the bits: |x| is x without its sign bit; 1.0 is 0x3f800000, infinity
 * 0x7f800000, NaN above it. The float loop compiled to about 25 instructions a sample (c6 emulator profile). */
typedef uint32_t __attribute__((may_alias)) u32a;
__attribute__((noinline)) static int clip_any(const float *l, const float *r, uint32_t from, uint32_t n) {
    const u32a *L = (const u32a *)l, *R = (const u32a *)r;
    uint32_t hit = 0;
    if (R) for (uint32_t k = from; k < n; k++)
        hit |= ((L[k] & 0x7fffffffu) - 0x3f800000u <= 0x40000000u) | ((R[k] & 0x7fffffffu) - 0x3f800000u <= 0x40000000u);
    else for (uint32_t k = from; k < n; k++) hit |= (L[k] & 0x7fffffffu) - 0x3f800000u <= 0x40000000u;
    return hit != 0u;
}
/* c8 (cheaper pad player; the owner approved 2 KB more flash for it, 2026-12-09): the first pad on a track whose bus this
 * block holds only zeros (quiet), stereo, playing steadily. Stock Read writes the samples straight into the bus, then
 * each becomes 0 + g x sample: what play_inst's steady stereo loop gives, bus + g x sample with the bus 0, without its
 * zero-filled scratch copy. Frames Read leaves unwritten stay 0, as the scratch copy's zeros gave. The clip flag is
 * taken in the same pass (as clip_any). Returns Read's result. */
/* c11 (goal A, cutting the player's work, 2026-12-09): the bus is no longer zeroed before (dirty): a Read that
 * succeeds writes all n frames [checked: emulator, bench/pads_read_full.py]; one that fails may leave frames
 * unwritten, so then the bus is zeroed and Read runs again, as the zeroed bus of c8 had it. The clip flag is the
 * largest magnitude reaching 1.0 (vmaxnm skips a NaN, counts an infinity: the same samples as clip_any's test). */
__attribute__((noinline, section(".cave2"))) static int pad_direct(void *c, uint32_t id, uint32_t pos, float *bl, float *br,
                                                                  uint32_t n, float g, int *clip) {
    uint32_t tq = CPULOG_CYC;                                 /* c5t timing, as in read_wrap */
    int ok = READ_NATIVE(c, 0, (int64_t)pos, id, bl, br, (int)n);
    if (!ok) {
        for (uint32_t i = 0; i < n; i++) { bl[i] = 0.0f; br[i] = 0.0f; }
        ok = READ_NATIVE(c, 0, (int64_t)pos, id, bl, br, (int)n);
    }
    uint32_t tl = CPULOG_CYC;
    CPULOG_T[2] += tl - tq;
    float m0 = 0.0f, m1 = 0.0f, m2 = 0.0f, m3 = 0.0f;         /* c14: two frames a pass, four running maxima */
    uint32_t i = 0;
    for (; i + 2u <= n; i += 2u) {
        float a = 0.0f + g * bl[i], b = 0.0f + g * br[i], a2 = 0.0f + g * bl[i + 1u], b2 = 0.0f + g * br[i + 1u];
        bl[i] = a; br[i] = b; bl[i + 1u] = a2; br[i + 1u] = b2;
        m0 = __builtin_fmaxf(m0, __builtin_fabsf(a)); m1 = __builtin_fmaxf(m1, __builtin_fabsf(b));
        m2 = __builtin_fmaxf(m2, __builtin_fabsf(a2)); m3 = __builtin_fmaxf(m3, __builtin_fabsf(b2));
    }
    for (; i < n; i++) {
        float a = 0.0f + g * bl[i], b = 0.0f + g * br[i];
        bl[i] = a; br[i] = b;
        m0 = __builtin_fmaxf(m0, __builtin_fabsf(a)); m1 = __builtin_fmaxf(m1, __builtin_fabsf(b));
    }
    *clip = __builtin_fmaxf(__builtin_fmaxf(m0, m1), __builtin_fmaxf(m2, m3)) >= 1.0f;
    ST->tm[1] += CPULOG_CYC - tl;                             /* c12 */
    return ok;
}
/* c13: n frames of a stereo pad at gain g added to the bus, as play_inst's steady loop (bus + g x sample), read
 * through a scratch buffer as read_wrap does; the clip flag as in pad_direct. Returns Read's result. */
__attribute__((noinline, section(".cave2"))) static int mix_steady(void *c, uint32_t id, uint32_t pos, float *bl, float *br, uint32_t n,
                                               float g, int *clip) {
    float l[MAX_FRAMES], r[MAX_FRAMES];
    uint32_t tq = CPULOG_CYC;
    int ok = READ_NATIVE(c, 0, (int64_t)pos, id, l, r, (int)n);
    if (!ok) {
        for (uint32_t i = 0; i < n; i++) { l[i] = 0.0f; r[i] = 0.0f; }
        ok = READ_NATIVE(c, 0, (int64_t)pos, id, l, r, (int)n);
    }
    uint32_t tl = CPULOG_CYC;
    CPULOG_T[2] += tl - tq;
    float m0 = 0.0f, m1 = 0.0f, m2 = 0.0f, m3 = 0.0f;         /* c14: two frames a pass, four running maxima */
    uint32_t i = 0;
    for (; i + 2u <= n; i += 2u) {
        float a = bl[i] + g * l[i], b = br[i] + g * r[i], a2 = bl[i + 1u] + g * l[i + 1u], b2 = br[i + 1u] + g * r[i + 1u];
        bl[i] = a; br[i] = b; bl[i + 1u] = a2; br[i + 1u] = b2;
        m0 = __builtin_fmaxf(m0, __builtin_fabsf(a)); m1 = __builtin_fmaxf(m1, __builtin_fabsf(b));
        m2 = __builtin_fmaxf(m2, __builtin_fabsf(a2)); m3 = __builtin_fmaxf(m3, __builtin_fabsf(b2));
    }
    for (; i < n; i++) {
        bl[i] += g * l[i]; br[i] += g * r[i];
        m0 = __builtin_fmaxf(m0, __builtin_fabsf(bl[i])); m1 = __builtin_fmaxf(m1, __builtin_fabsf(br[i]));
    }
    *clip = __builtin_fmaxf(__builtin_fmaxf(m0, m1), __builtin_fmaxf(m2, m3)) >= 1.0f;
    ST->tm[1] += CPULOG_CYC - tl;                             /* c12 timer: the gain loops */
    return ok;
}
/* dirty (c11): the bus is the track's quiet stereo bus and not yet zeroed; render writes it whole (pad_direct) or
 * zeroes it before anything else, and then clears *dirty. Left set when render returns before playing anything. */
static void render(volatile struct pv_state7 *s, unsigned i, void *c, uint16_t slot, float *bl, float *br, uint32_t n, uint8_t *t,
                   int *dirty) {
    uint32_t r0 = CPULOG_CYC, rm = 0;                         /* c12 */
    struct pv_pad7 *p = (struct pv_pad7 *)&s->pad[i];         /* c14: not volatile here: only the audio processor's
                                                                 one thread touches the state (the interface reaches it
                                                                 through messages only), so the compiler may keep fields
                                                                 in registers between calls */
    uint32_t id = PV_ID0 + i;
    uint32_t length = 0, rate = 48000u;
    volatile struct pv_hold7 *hd = s->hld[i].needed && s->hld[i].frames ? &s->hld[i] : 0;
    int hst = s->rec[i].stereo;
    if (slot < 64u && *SC_SLOT(c, slot)) {
        volatile uint8_t *sl = SC_SLOT(c, slot);
        length = *(volatile uint32_t *)(sl + SC_S_LENGTH); rate = *(volatile uint32_t *)(sl + SC_S_RATE);
    }
    int file_ok = length != 0;
    if (hd && !file_ok) { length = hd->total; rate = 48000u; }   /* the file is still opening: the hold */
    if (length == 0) return;                                  /* still opening */
    struct pv_ext7 *x = (struct pv_ext7 *)&s->ext[i];        /* the part that plays (phase 4): Start ... Start + Length;
                                                                 c14: not volatile, as p */
    uint32_t base = x->start < length ? x->start : length - 1u, end = length;
    if (x->len && x->len < length - base) end = base + x->len;
    float speed = (rate >= 8000u && rate <= 192000u ? (float)rate : 48000.0f) * (1.0f / 48000.0f);
    if (p->dbl) speed *= 2.0f;
    if (speed > 2.0f) speed = 2.0f;
    uint32_t inc_i = (uint32_t)speed, inc_f = (uint32_t)((speed - (float)inc_i) * 4294967296.0f);
    int ended = 0, gap = 0;
    int run = t && t[T_PLAYING];
    if (x->sact == 2u) step_plan(s, i, t, base, end - base, 1);   /* a start: the loop's first step */
    if (x->sact && !run) x->sact = 0;
    uint32_t from = p->from < n ? p->from : 0u;               /* a start inside this block */
    p->from = 0;
    struct inst in;
    uint32_t wrapped;
    int clip_known = 0, clip_hit = 0;                         /* c8: the direct path took the clip flag already */
    /* c6 (cheaper pad player): a pad playing steadily, the usual block. No tail, no start in the block, no hold, speed
     * 1, no fade or join curve, no seam decided, at its level, far from the part's end and from the next join or
     * pre-roll, not a look-ahead block, no loop prefetch due: the code below would play one instance through the
     * block with no envelope and change nothing else, so do just that. The same call as the full path's. */
    {
        uint32_t pos = p->pos, m = JOIN_N + 4u * MAX_FRAMES + n;
        int step_mode = x->sact || p->loop;
        if (!p->tail && !from && !hd && file_ok && inc_i == 1u && !inc_f && !p->frac && x->emode == E_FULL &&
            x->scnt >= JOIN_N && !x->seam && p->want && p->active && p->gain == p->lvl &&
            pos < end && end - pos >= m &&
            !(x->sact && (uint32_t)until_pad(s, i, t, (int64_t)x->next_at) < n + JOIN_N) &&
            !(p->loop && !p->prefetched && end - (pos + n) < 2u * SC_BLOCK_FRAMES)) {
            in.pos = pos; in.frac = 0; in.gain = p->gain; wrapped = pos;
            x->env = 1.0f;
            s->tm[0] += CPULOG_CYC - r0;                      /* c12: render's start, steady */
            if (*dirty && br && *(volatile uint16_t *)(SC_SLOT(c, slot) + SC_S_CHANNELS) >= 2u) {   /* c8 */
                gap = !pad_direct(c, id, pos, bl, br, n, in.gain, &clip_hit);
                *dirty = 0;
                in.pos = pos + n;
                clip_known = 1;
                goto mixed;
            }
            if (*dirty) { for (uint32_t k = 0; k < n; k++) { bl[k] = 0.0f; br[k] = 0.0f; } *dirty = 0; }
            if (br) {                                         /* c13: play_inst's steady stereo case written out here
                                                                 (one Read, no wrap: pos + n stays far from the end;
                                                                 bus += g x sample), with the clip flag in the same
                                                                 pass instead of clip_any over the bus afterwards */
                gap = !mix_steady(c, id, pos, bl, br, n, in.gain, &clip_hit);
                in.pos = pos + n;
                clip_known = 1;
                goto mixed;
            }
            gap = play_inst(c, id, base, step_mode ? length : end, 1u, 0u, step_mode ? 0 : p->loop, &in, p->lvl,
                            bl, br, n, &ended, hd, file_ok, hst, 0);
            if (step_mode) ended = 0;
            goto mixed;
        }
    }
    if (*dirty) { for (uint32_t k = 0; k < n; k++) { bl[k] = 0.0f; br[k] = 0.0f; } *dirty = 0; }   /* c11: the full path */
    if (p->tail) {                                            /* the instance before a restart or a join fades out */
        struct inst tl = {p->tpos, p->tfrac, p->tgain};
        float te[MAX_FRAMES];
        int sc = x->tcnt < JOIN_N;
        for (uint32_t k = 0; k < n; k++) te[k] = sc ? 1.0f - scurve(x->tcnt + k < JOIN_N ? x->tcnt + k : JOIN_N) : 1.0f;
        int tw = (x->seam & SEAM_TWRAP) != 0;
        if (sc && !(x->seam & SEAM_PRE) && !tw) seam_env(te, n, tl.pos, tl.frac, inc_i, inc_f, length);   /* 6u: a tail
                                                                 never stops dead at the file's end (6w: a pre-rolled
                                                                 tail ends at the end by itself; a smooth seam's tail
                                                                 goes on from Start: 6u cut its level from 1 to the
                                                                 curve's value at once when the join came within
                                                                 JOIN_N frames of the end, the click at 127 BPM) */
        gap |= play_inst(c, id, base, sc ? length : end, inc_i, inc_f, sc ? tw : p->loop, &tl, sc ? tl.gain : 0.0f,
                         bl, br, n, &ended, hd, file_ok, hst, te);
        p->tpos = tl.pos; p->tfrac = tl.frac; p->tgain = tl.gain;
        if (sc) x->tcnt = (uint16_t)(x->tcnt + n < JOIN_N ? x->tcnt + n : JOIN_N);
        if ((sc && x->tcnt >= JOIN_N) || (!sc && (ended || tl.gain <= 0.0f))) { p->tail = 0; x->seam &= (uint16_t)~SEAM_TWRAP; }
        ended = 0;
    }
    in.pos = p->pos; in.frac = p->frac; in.gain = p->gain;
    float target = p->want || x->soft ? p->lvl : 0.0f;        /* Fade Out: the level holds while the fade runs */
    wrapped = in.pos;
    /* Phase 5. A join this block: in steps (Sync), the next step's grid point; with Sync None and Loop on, the end of
     * the part. There the instance playing becomes the tail (it plays on, fading out over 256 frames on the S-curve)
     * and the main instance starts its part, fading in on the same curve: the gains sum to 1 (spec, step 4). */
    uint32_t at = n, a0 = from;
    if (x->sact && p->active) {
        int32_t d = until(t, (int64_t)x->next_at);
        if ((uint32_t)d < n) at = (uint32_t)d < from ? from : (uint32_t)d;
    } else if (p->loop) {                                     /* at or past the end now: the join at once (5c: a
                                                                 block ending exactly at the end skipped the join) */
        float fr = in.pos >= end ? 0.0f : ((float)(end - in.pos) - (float)in.frac * (1.0f / 4294967296.0f)) / speed;
        uint32_t k = fr <= 0.0f ? 0u : (uint32_t)fr + ((float)(uint32_t)fr < fr ? 1u : 0u);
        if (from + k < n) at = from + k;
    }
    if ((x->sact || p->loop) && !(x->seam & 7u) && file_ok && in.pos < length && length - in.pos < JOIN_N + 4u * MAX_FRAMES)
        x->seam = seam_decide(c, id, base, length);           /* 6u: once a pass, near the file's end */
    if (x->seam == SEAM_SMOOTH && x->sact && in.pos < length &&
        (float)until(t, (int64_t)x->next_at) * speed > (float)(length - in.pos) + 1.0f)
        x->seam = SEAM_FADE;                                  /* 6x (review 2026-12-02 pads-seam I-1): the step
                                                                 outlasts the audio, so the main stops at the file's
                                                                 end and the next starts after a gap: a smooth seam
                                                                 does not help there; fade at the end (since 6g it
                                                                 stopped dead, and the tail started at full level) */
    /* 6w (the owner's unit test 2026-12-02: Main, Start mid-file, still clicked at every restart on 6v). A loop whose part
     * runs to the file's end has no audio after it, so its restart joined into silence: a dip (6u) or a hole where the
     * last Sync step outlasts the audio. When the file has audio before Start, the restart is pre-rolled instead: the
     * instance playing fades out over JOIN_N frames ending at the restart's grid point or at the file's end, whichever
     * comes first, and the main instance starts there at Start minus the frames left to the grid point, fading in on
     * the same S-curve, so it plays the audio before Start and reaches Start on the grid point at full level. Nothing
     * joins there. Without audio before Start, 6u as before. */
    int pres = 0;
    uint32_t ppos = 0;
    if ((x->seam & SEAM_PRE) && !x->sact && in.pos >= base + JOIN_N && in.pos < end) x->seam = 0;   /* Sync None: past
                                                                 Start, the pre-roll is over (no grid point ends it) */
    if (at >= n && p->active && p->want && file_ok && end == length && !(x->seam & SEAM_PRE) &&
        (x->sact ? p->loop && (uint32_t)x->step + 1u >= x->nsteps : p->loop && in.pos < length)) {
        float rem = in.pos >= length ? 0.0f : ((float)(length - in.pos) - (float)in.frac * (1.0f / 4294967296.0f)) / speed;
        float dj = x->sact ? (float)until(t, (int64_t)x->next_at) : rem;
        /* 6x (review I-2): a gap longer than JOIN_N (the step outlasts the audio) stays silent, as any step's (6g); the
         * pre-roll covers only the last JOIN_N frames before the grid point. The main has faded at the file's end
         * (I-1). 6w filled the whole gap with the audio before Start. */
        float sw = (dj - rem > (float)JOIN_N ? dj : dj < rem ? dj : rem) - (float)JOIN_N;
        if (sw < (float)n) {
            uint32_t k = sw <= (float)from ? from : (uint32_t)sw + ((float)(uint32_t)sw < sw ? 1u : 0u);
            float left = dj - (float)k, pre = left * speed + 0.5f;
            if (k < n && left > (float)JOIN_N - 1.0f && pre < (float)base) {   /* - 1 (review M-1): with Sync None
                                                                 at a speed other than 1, left is JOIN_N less a
                                                                 fraction */
                pres = 1; at = k; ppos = base - (uint32_t)pre;
            }
        }
    }
    for (int seg = 0; seg < 2; seg++) {
        uint32_t a = seg ? at : a0, e = seg ? n : at;
        if (e > a) {
            float em[MAX_FRAMES];
            int step_mode = x->sact || p->loop;               /* the main instance never wraps by itself: a loop
                                                                 restarts only at a join (5d: it wrapped at a block's end) */
            /* c5: no fade, no join curve and not near a fading seam: every gain would be 1, and g x 1 is g, so the
             * player gets none (fade_run's only change in E_FULL is env = 1). */
            int flat = x->emode == E_FULL && x->scnt >= JOIN_N &&
                       !(step_mode && x->seam == SEAM_FADE &&
                         !seam_far((uint64_t)in.pos << 32 | in.frac, (uint64_t)inc_i << 32 | inc_f, e - a, length));
            int faded = 0;
            if (flat) x->env = 1.0f;
            else {
                faded = fade_run(x, em, e - a);
                for (uint32_t k = 0; k < e - a && x->scnt < JOIN_N; k++, x->scnt++) em[k] *= scurve(x->scnt);
                if (step_mode && x->seam == SEAM_FADE) seam_env(em, e - a, in.pos, in.frac, inc_i, inc_f, length);
            }
            gap |= play_inst(c, id, base, step_mode ? length : end, inc_i, inc_f, step_mode ? 0 : p->loop, &in, target,
                             bl + a, br ? br + a : 0, e - a, &ended, hd, file_ok, hst, flat ? 0 : em);
            if (faded && !p->want) { in.gain = 0.0f; x->soft = 0; }   /* Fade Out done: silent */
            if (x->sact || p->loop) ended = 0;                /* a loop never ends by itself: past the file's end in
                                                                 a step, silence until the next; else the join (5e) */
        }
        if (seg || at >= n) break;
        if (pres) {                                           /* 6w: the pre-roll starts at frame `at` */
            p->tail = 1; p->tpos = in.pos; p->tfrac = in.frac; p->tgain = in.gain * (x->emode == E_FULL ? 1.0f : x->env);
            x->tcnt = 0;
            in.pos = ppos; in.frac = 0; x->scnt = 0; x->seam = SEAM_PRE;
            struct inst tl = {p->tpos, p->tfrac, p->tgain};
            float te[MAX_FRAMES];
            for (uint32_t k = 0; k < n - at; k++) te[k] = 1.0f - scurve(k < JOIN_N ? k : JOIN_N);
            int te_end = 0;
            gap |= play_inst(c, id, base, length, inc_i, inc_f, 0, &tl, tl.gain, bl + at, br ? br + at : 0, n - at,
                             &te_end, hd, file_ok, hst, te);
            p->tpos = tl.pos; p->tfrac = tl.frac; x->tcnt = (uint16_t)(n - at);
            continue;                                         /* the main instance plays the rest of the block */
        }
        if ((x->seam & SEAM_PRE) && x->sact) {                /* 6w: the grid point after a pre-roll: the main is at
                                                                 Start already; the loop's first step goes on */
            x->seam = 0;
            if (!step_next(s, i, t, base, end - base)) { p->want = 0; p->pend = 0; }   /* Loop turned off during
                                                                 the pre-roll: a 5 ms fade from the next block. Else
                                                                 step 0: the pre-roll runs on the last step only, so
                                                                 step_next restarts (review M-2) */
            continue;
        }
        /* The join at frame `at`. */
        /* 5i: the tail starts at the level heard now, Fade In or Fade Out included, as a restart does (start_now);
         * 5h used the level without the fade: a 5 ms burst at full level at each step during a fade (the owner's unit
         * test 2026-12-01: clicks). */
        p->tail = 1; p->tpos = in.pos; p->tfrac = in.frac; p->tgain = in.gain * (x->emode == E_FULL ? 1.0f : x->env); x->tcnt = 0;
        if (p->tpos >= length && x->seam != SEAM_FADE) { p->tpos = base; p->tfrac = 0; }   /* 6u: unless the seam fades
                                                                 (then the tail is silent and the main fades in);
                                                                 6l: a tail from the file's end goes on from
                                                                 Start, as on 6e: a whole-file loop joins seamlessly at
                                                                 its restart (2026-12-02: seamless, not 6g's
                                                                 silence; phase 5 design). 6k kept the silence when the
                                                                 main had ended before the join's block, which a loop
                                                                 restart also does (s_level failed). */
        ended = 0;
        x->seam = x->seam == SEAM_SMOOTH && p->tpos < length ? SEAM_TWRAP : 0u;   /* 6u: the next pass decides again;
                                                                 6w: a smooth seam's tail wraps to Start */
        if (x->sact) {
            if (!step_next(s, i, t, base, end - base)) {      /* Loop off: the last step ends; the pad stops */
                p->want = 0; p->pend = 0; in.gain = 0.0f; x->soft = 0;
                {
                    struct inst tl = {p->tpos, p->tfrac, p->tgain};   /* the tail from the join, for this block */
                    float te[MAX_FRAMES];
                    for (uint32_t k = 0; k < n - at; k++) te[k] = 1.0f - scurve(k < JOIN_N ? k : JOIN_N);
                    seam_env(te, n - at, tl.pos, tl.frac, inc_i, inc_f, length);   /* 6w: as every tail */
                    gap |= play_inst(c, id, base, length, inc_i, inc_f, 0, &tl, tl.gain, bl + at, br ? br + at : 0, n - at,
                                     &ended, hd, file_ok, hst, te);
                    p->tpos = tl.pos; p->tfrac = tl.frac; x->tcnt = (uint16_t)(n - at);
                    ended = 0;
                }
                break;
            }
            in.pos = base + (uint32_t)x->step * x->part;
        } else in.pos = base;                                 /* Sync None: the part again, at once */
        in.frac = 0;
        x->scnt = 0;
        {
            struct inst tl = {p->tpos, p->tfrac, p->tgain};   /* the new tail, from the join to the block's end */
            float te[MAX_FRAMES];
            for (uint32_t k = 0; k < n - at; k++) te[k] = 1.0f - scurve(k < JOIN_N ? k : JOIN_N);
            if (!(x->seam & SEAM_TWRAP)) seam_env(te, n - at, tl.pos, tl.frac, inc_i, inc_f, length);   /* 6w: as in
                                                                 the blocks after; 6u left it out here, so a join in
                                                                 the last JOIN_N frames before the file's end played
                                                                 the tail unfaded to the block's end: the owner's click on
                                                                 6v at 127 BPM (up to 31 frames at full level) */
            int te_end = 0;
            gap |= play_inst(c, id, base, length, inc_i, inc_f, (x->seam & SEAM_TWRAP) != 0, &tl, tl.gain, bl + at,
                             br ? br + at : 0, n - at, &te_end, hd, file_ok, hst, te);
            p->tpos = tl.pos; p->tfrac = tl.frac; x->tcnt = (uint16_t)(n - at);
        }
    }
mixed:
    rm = CPULOG_CYC;                                          /* c12 */
    if (hd && file_ok && ((s->seq + i) & 7u) == 0u) {        /* the file's own blocks are cached: the hold is done */
        int all = 1;
        for (uint32_t b = 0; b < hd->n && all; b++) {
            uint32_t at = b * SC_BLOCK_FRAMES;
            float a = 0.0f, b2 = 0.0f;
            if (at < length && at < hd->frames && !READ_NATIVE(c, 0, (int64_t)at, id, &a, &b2, 1)) all = 0;
        }
        if (all) hd->needed = 0;
    }
    if (clip_known ? clip_hit : clip_any(bl, br, from, n)) p->clip_hold = 255;      /* clip flag: the track's input at full scale */
    if (gap && SC_SLOT_OF(c, id) != slot) gap = 0;   /* closed during the read: not a dropout (R-4) */
    if (gap && !p->in_gap) p->gaps++;                        /* one count per dropout (review M-3) */
    p->in_gap = (uint8_t)gap;
    p->pos = in.pos; p->frac = in.frac; p->gain = in.gain;
    if (p->loop && in.pos < wrapped) p->prefetched = 0;       /* passed the loop point (or a step went back) */
    if (ended) { p->want = 0; p->pend = 0; p->active = 0; p->gain = 0.0f; p->tail = 0; }
    /* Culling (Design, Stream bar, 2026-11-29): every 8 blocks, a one-frame read 0.4 s ahead. Playback asks for the
     * next 4 blocks when it enters a block, so a card keeping up has that block well before; a miss means the card
     * is at least that far behind (not established on the unit). Not in the first 0.5 s after a start. */
    if (file_ok && p->want && p->active && ((s->seq + i) & 7u) == 0u && s->seq - s->start_seq[i] > CULL_GRACE) {
        uint32_t ahead = p->pos + CULL_LEAD;
        int skip = 0;
        if (ahead >= end) { if (p->loop) ahead = base + (ahead - end) % (end - base); else skip = 1; }
        if (hd && ahead < hd->frames) skip = 1;               /* that point plays from the held start: not a card
                                                                 delay (unit 2026-11-30: "Card overload" flashed as
                                                                 a RecToPlay loop started); past the hold it counts */
        if (!skip) {
            float a = 0.0f, b = 0.0f;
            int ok = READ_NATIVE(c, 0, (int64_t)ahead, id, &a, &b, 1);
            s->behind[i] = (uint8_t)(ok ? 0u : s->behind[i] < 255u ? s->behind[i] + 1u : 255u);
        }
    }
    if (!p->want) s->behind[i] = 0;
    /* Looping: ask for the start of the file while the end plays (stock keeps a stream's first block only). */
    if (p->loop && !p->prefetched && p->pos < end && end - p->pos < 2u * SC_BLOCK_FRAMES) {
        PREFETCH(c, id, (base > PRE_LEAD ? base - PRE_LEAD : 0u) / SC_BLOCK_FRAMES);   /* 6w: from before Start, for
                                                                 the pre-roll (4 blocks from it) */                /* 5k: a block number (5h-5j passed the frame: with
                                                                 Start above 0 the wrong block was asked for) */
        p->prefetched = 1;
    }
    if (!p->want && p->gain <= 0.0f && !p->tail) { p->active = 0; p->in_gap = 0; }
    if (rm) s->tm[2] += CPULOG_CYC - rm;                     /* c12: render's end */
}

/* Once a block: while any pad's look-ahead read has missed twice running, the card is behind (a slow or worn
 * card: everything started is already within the limit of 12). Warn only (2026-11-29): nothing is stopped;
 * the interface says so once per episode (cull_count counts episodes) and refuses pad starts until the card has
 * kept up for 1 s (pv_meters.card). */
static void cull(volatile struct pv_state7 *s) {
    int behind = 0;
    for (unsigned i = 0; i < PV_PADS; i++)                   /* only pads still playing (review 2026-11-30 I-1: a
                                                                 closed or reset pad's count no longer latches) */
        if (s->behind[i] >= 2u && s->pad[i].active && s->pad[i].want) behind = 1;
    if (!behind) {
        if (s->overload && (int32_t)(s->seq - s->clear_at) >= 0) s->overload = 0;
        return;
    }
    if (!s->overload) s->cull_count = (uint8_t)(s->cull_count + 1u);   /* a new episode */
    s->overload = 1;
    s->clear_at = s->seq + 1500u;                             /* 1 s after the last miss */
}

static uint32_t pad_channels(void *c, unsigned i) {
    uint16_t slot = SC_SLOT_OF(c, PV_ID0 + i);
    if (slot >= 64u) return 0;
    uint32_t n = *(volatile uint16_t *)(SC_SLOT(c, slot) + SC_S_CHANNELS);
    return n >= 2u ? 2u : n;
}

/* A pad's channels as heard (memory or card). */
static uint32_t pad_ch7(volatile struct pv_state7 *s, void *c, unsigned i) {
    uint32_t n = pad_channels(c, i);
    if (!n && s->hld[i].needed) return s->rec[i].stereo ? 2u : 1u;   /* the hold, while its file opens */
    return n;
}

/* (dB + 96) x 2 of a linear level, 0-255; log2 from the float's bits, within 0.5 dB (a meter). */
static uint8_t enc_db(float x) {
    if (x <= 1.6e-5f) return 0;
    union { float f; uint32_t u; } c = {x};
    float l2 = (float)((int)((c.u >> 23) & 255u) - 127) + (float)(c.u & 0x7fffffu) * (1.0f / 8388608.0f);
    int v = (int)((6.0206f * l2 + 96.0f) * 2.0f + 0.5f);
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}
#define PEAK_FALL 0.99694f          /* per block: 40 dB a second at 1,500 blocks a second */
static uint8_t hold_max(volatile struct pv_state7 *s, unsigned c) {
    uint8_t m = 0;
    for (unsigned k = 0; k < 64u; k++) if (s->hold[c][k] > m) m = s->hold[c][k];
    return m;
}

/* c4 (survey O1, 2026-12-09): the status the interface reads (positions, states, meters, counts) is published every
 * PUB_EVERY-th block, not every block: the screen reads it at most 60 times a second (every 25 blocks), so it is at
 * most 5.3 ms older. The two per-block state changes it held run every block in pub_tick: the clip flag's hold
 * count, and dropping a stopped pad's hold (render() reads that, so it is sound state). */
#define PUB_EVERY 8u
_Static_assert(24u % PUB_EVERY == 0u, "the Load and Record meter's hold is sent every 24 blocks");
static void pub_tick(volatile struct pv_state7 *s) {
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_pad7 *p = &s->pad[i];
        volatile struct pv_hold7 *h = &s->hld[i];
        if (p->clip_hold) p->clip_hold--;
        if (h->needed && !p->want && !p->active) h->needed = 0;   /* stopped: no longer played */
    }
}

static void publish(volatile struct pv_state7 *s, void *c, uint32_t recording, int playing, uint8_t *t) {
    pv_backup_on();
    volatile struct pv_status *a = PV_STATUS;
    volatile struct pv_pos *ps = PV_POS;
    volatile struct pv_tracks *tk = PV_TRK;
    uint32_t heard = 0, pad_gaps = 0, streams = 0, used = 0;
    uint16_t on_pads = 0;
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_pad7 *p = &s->pad[i];
        uint16_t pm = 0;
        uint16_t slot = SC_SLOT_OF(c, PV_ID0 + i);
        if (slot < 64u && *(volatile uint32_t *)(SC_SLOT(c, slot) + SC_S_LENGTH)) {
            uint32_t length = *(volatile uint32_t *)(SC_SLOT(c, slot) + SC_S_LENGTH);
            pm = (uint16_t)((float)p->pos / (float)length * 1000.0f);
        } else if (s->hld[i].needed && s->hld[i].total)
            pm = (uint16_t)((float)p->pos / (float)s->hld[i].total * 1000.0f);
        if (p->active) { heard |= 1u << i; used += pad_channels(c, i); }
        if (p->clip_hold) heard |= 1u << (16u + i);           /* clip flags in the upper half; held in pub_tick */
        ps->permille[i] = pm;
        tk->gap[i] = (uint16_t)p->gaps;
        pad_gaps += p->gaps;
        tk->pad_state[i] = (uint8_t)(p->want ? (p->pend == 2u ? PV_PS_STOPPING : PV_PS_PLAYING)
                                             : (p->pend == 1u ? PV_PS_QUEUED : PV_PS_STOPPED));
    }
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        tk->track_ch[k] = s->tr[k].ch;
        used += s->tr[k].ch;
        if (s->tr[k].on_pads) on_pads |= (uint16_t)(1u << k);
    }
    for (uint32_t s2 = 0; s2 < 64u; s2++) streams += *SC_SLOT(c, s2) != 0;
    tk->on_pads = on_pads;
    tk->flags = (uint8_t)((playing ? PV_F_PLAYING : 0u) | (s->rejoin_pending ? PV_F_REJOIN : 0u) |
                          (t && t[T_RECORDING] ? PV_F_RECARM : 0u));
    tk->used = (uint8_t)(used < 255u ? used : 255u);
    a->seq = s->seq;
    a->playing = heard;
    a->track_gaps = s->track_gaps;
    a->streams = streams;
    a->pad_gaps = pad_gaps;
    a->recording = recording;
    a->track_reads = s->track_reads;
    a->magic = PV_MAGIC;
    volatile struct pv_recpub *rp = PV_RECPUB;
    for (unsigned i = 0; i < PV_PADS; i++) {
        volatile struct pv_hold7 *h = &s->hld[i];             /* a stopped pad's hold dropped in pub_tick */
        rp->state[i] = (uint8_t)(s->rec[i].state | (h->needed ? PV_RS_NEEDED : 0u) | (h->started ? PV_RS_STARTED : 0u));
        rp->serial[i] = s->rec[i].serial;
    }
    clean_line(rp);
    volatile struct pv_meters *me = PV_METERS;
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        if (s->lr_on && s->hold_t == k) {                     /* sent every 768 frames (24 blocks, 16.0 ms), as
                                                                 the blackbox (spec Eighth pass) */
            if (s->hpub == 0u) { me->lvl[k][0] = hold_max(s, 0); me->lvl[k][1] = hold_max(s, 1); }
        }
        else { me->lvl[k][0] = enc_db(s->pk[k][0]); me->lvl[k][1] = enc_db(s->pk[k][1]); }
    }
    s->hpub = (uint8_t)(s->hpub + PUB_EVERY >= 24u ? 0u : s->hpub + PUB_EVERY);   /* in blocks */
    volatile struct pv_rec7 *fr = &s->rec[s->focus & 15u];
    me->focus = s->focus;
    me->card = (uint8_t)((uint8_t)(s->cull_count << 1) | (s->overload ? 1u : 0u));
    if (fr->state == PV_RS_RECORDING || fr->state == PV_RS_STOPPING) {
        int64_t d = t ? t_pos(t) - fr->start_at : 0;
        int32_t d32 = d <= 0 ? 0 : d > 0x7fffffffLL ? 0x7fffffff : (int32_t)d;   /* no 64-bit divide in the payload */
        me->beats = (uint16_t)(d32 / 960 > 65535 ? 65535 : d32 / 960);
    } else if (fr->state == PV_RS_WAITING || fr->state == PV_RS_IDLE) me->beats = 0;
    me->frames = fr->frames;
    clean_line(me);
    volatile struct pv_wpos *wp = PV_WPOS;                    /* the Waveform screen's playhead (phase 4) */
    unsigned wi = s->wpad ? s->wpad - 1u : PV_PADS;
    if (wi < PV_PADS) {
        uint16_t slot = SC_SLOT_OF(c, PV_ID0 + wi);
        wp->length = slot < 64u ? *(volatile uint32_t *)(SC_SLOT(c, slot) + SC_S_LENGTH) : 0u;
        wp->frame = s->pad[wi].pos;
        wp->heard = s->pad[wi].active;
    } else { wp->length = 0; wp->frame = 0; wp->heard = 0; }
    wp->pad = (uint8_t)wi;
    wp->seq = s->seq;
    clean_line(wp);
    volatile struct pv_xport *xp = PV_XPORT;                  /* the playhead, for the budget and Beat Count */
    if (t) {
        int64_t p0 = t_pos(t), p1 = p0 + BAR_TICKS;
        xp->pos = p0 > 0x7fffffffLL ? 0x7fffffff : p0 < -0x7fffffffLL ? -0x7fffffff : (int32_t)p0;
        int32_t a0 = SAMPLES_UNTIL(t, &p0), a1 = SAMPLES_UNTIL(t, &p1);
        xp->bar_samples = a1 > a0 ? (uint32_t)(a1 - a0) : 0u;
        clean_line(xp);
    }
    clean_line(a);
    clean_line(ps);
    clean_line(tk);
    clean_line((volatile uint8_t *)tk + 32);
}

/* The bus as the input router left it, before the player runs (zeros if silent; right = left if mono). */
static void snapshot(uint8_t *bus, uint32_t n, volatile struct snap *sn) {
    int silent = bus[BUS_SILENT] || *(volatile uint32_t *)(bus + 4) == 0;
    sn->stereo = !silent && bus[BUS_ISSTEREO];
    const float *l = *(float **)(bus + B_LEFT), *r = *(float **)(bus + B_RIGHT);
    for (uint32_t i = 0; i < n; i++) {
        sn->l[i] = silent || !l ? 0.0f : l[i];
        sn->r[i] = silent || !l ? 0.0f : (sn->stereo && r ? r[i] : sn->l[i]);
    }
}

/* Rec Mon (blackbox; recording design R1). A track Pads view governs hears its live input as one pad decides:
 * the pad that waits to record or records on it, else the pad whose Load and Record page is shown, else the pad
 * playing on it. On: heard. Off: not heard. Auto: heard while that pad waits or records, or while its page is
 * shown; not while it only plays. With no such pad the track hears its input (Design, Tracks). Governed: on pads,
 * a pad recording on it, or the page shown for one of its pads when it has no takes. Returns heard; *gov. */
static int rec_waits_or_records(volatile struct pv_state7 *s, unsigned i) {
    unsigned st2 = s->rec[i].state;
    return st2 == PV_RS_WAITING || st2 == PV_RS_RECORDING || st2 == PV_RS_STOPPING;
}
static int rec_mon(volatile struct pv_state7 *s, unsigned k, int *gov) {
    int rec = -1, play = -1, arm = -1;
    for (uint32_t pm = s->trk_pads[k]; pm; pm &= pm - 1u) {   /* several pads may play on a track (Excl Group): any
                                                                 with Rec Mon On lets the input through (review
                                                                 2026-12-01 m-6). c7: the track's pads, in order */
        unsigned i = (unsigned)__builtin_ctz(pm);
        if (rec < 0 && rec_waits_or_records(s, i)) rec = (int)i;
        if (arm < 0 && ((s->armed >> i) & 1u)) arm = (int)i;   /* armed: the blackbox's "Rec Active" (spec Recording:
                                                                 Auto hears the input while the pad is armed) */
        if (s->pad[i].want && (play < 0 || s->pad[i].mon == PV_MON_ON)) play = (int)i;
    }
    int page = s->lr_on && s->lr_track == k;
    *gov = s->tr[k].on_pads || rec >= 0 || (page && s->lr_gov) || arm >= 0;
    unsigned m;
    if (rec >= 0) m = s->pad[rec].mon;
    else if (page) m = s->lr_mon;
    else if (arm >= 0) m = s->pad[arm].mon;
    else if (play >= 0) m = s->pad[play].mon;
    else return 1;
    if (m == PV_MON_ON) return 1;
    if (m == PV_MON_AUTO) return rec >= 0 || page || arm >= 0;
    return 0;
}

/* A track on pads (or crossfading): sound = a * stock player + (1 - a) * ig * live input; pads are added after. */
__attribute__((noinline, section(".cave2"))) static void mix_track(volatile struct pv_track7 *tr, uint8_t *bus, uint32_t n, const volatile struct snap *sn, int heard, int gov) {
    float a = tr->a, ig = tr->ig;
    float at = gov ? 0.0f : 1.0f, it = heard ? 1.0f : 0.0f;
    int pl_stereo = !bus[BUS_SILENT] && *(volatile uint32_t *)(bus + 4) && bus[BUS_ISSTEREO];
    int stereo = sn->stereo || (pl_stereo && (a > 0.0f || at > 0.0f));
    float *bl, *br = 0;
    if (stereo) BUS_STEREO(bus, &bl, &br);
    else bl = BUS_MONO(bus);
    if (!bl) return;
    if (a == at && ig == it) {                                /* c13: no ramp in this block: the loop below with its
                                                                 ramp steps left out (they change nothing) */
        float k = (1.0f - a) * ig;
        if (br) for (uint32_t i = 0; i < n; i++) { bl[i] = a * bl[i] + k * sn->l[i]; br[i] = a * br[i] + k * sn->r[i]; }
        else for (uint32_t i = 0; i < n; i++) bl[i] = a * bl[i] + k * sn->l[i];
        *(uint32_t *)(bus + 4) = n;
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (a < at) { a += FADE_STEP; if (a > at) a = at; }
        else if (a > at) { a -= FADE_STEP; if (a < at) a = at; }
        if (ig < it) { ig += FADE_STEP; if (ig > it) ig = it; }
        else if (ig > it) { ig -= FADE_STEP; if (ig < it) ig = it; }
        float k = (1.0f - a) * ig;
        bl[i] = a * bl[i] + k * sn->l[i];
        if (br) br[i] = a * br[i] + k * sn->r[i];
    }
    *(uint32_t *)(bus + 4) = n;
    tr->a = a; tr->ig = ig;
}

int pads_player_process(uint8_t *tp, uint8_t *args) {
    uint32_t t0 = CPULOG_CYC;                                 /* c5t timing */
    volatile struct pv_state7 *s = st();
    uint32_t ch = *(uint16_t *)(tp + TP_BUS);
    void *c = *(void **)(tp + TP_STREAM);
    if (ch == 0u) {
        s->pr_c = c; block_begin(s, args);
        uint32_t pt = 0;
        uint16_t tm[PV_TRACKS];
        for (unsigned k = 0; k < PV_TRACKS; k++) tm[k] = 0;
        for (unsigned i = 0; i < PV_PADS; i++) {
            unsigned k = s->pad[i].track;
            if (k < PV_TRACKS) { pt |= 1u << k; tm[k] = (uint16_t)(tm[k] | 1u << i); }
        }
        s->pad_tracks = (uint16_t)pt;
        for (unsigned k = 0; k < PV_TRACKS; k++) s->trk_pads[k] = tm[k];
    }
    uint32_t want = (uint32_t)s->want[0] | (uint32_t)s->want[1] << 8 | (uint32_t)s->want[2] << 16;
    if (want && c) {                                          /* 5k: the Waveform screen's block (PV_MSG_WANT) */
        s->want[0] = 0; s->want[1] = 0; s->want[2] = 0;
        want -= 1u;
        PREFETCH(c, PV_ID0 + (want & 15u), want >> 4);
    }
    /* The stock player, without the rest of the strip; pads are added between them. */
    uint8_t *next = *(uint8_t **)(tp + TP_NEXT);
    volatile struct pv_track7 *tr = ch < PV_TRACKS ? &s->tr[ch] : 0;
    int gov = 0, heard = tr ? rec_mon(s, ch, &gov) : 1;
    if (tr) tr->gov = (uint8_t)gov;
    int involved = tr && c && (gov || tr->a < 1.0f);
    uint8_t *bus = 0;
    uint32_t n = 0;
    volatile struct snap *sn = &s->sn;
    int quiet = 0;
    if (involved) {
        bus = ARGS_BUS(args, ch);
        n = bus ? BUS_FRAMES(bus) : 0u;
        if (!bus || n == 0 || n > MAX_FRAMES) involved = 0;
        else if (gov && !heard && tr->a == 0.0f && tr->ig == 0.0f) {   /* c5: player and input both silent and staying
                                                                 so: mix_track's sum is 0 x player + 0 x input; only the
                                                                 snapshot's stereo flag is needed, not its samples */
            quiet = 1;
            sn->stereo = !(bus[BUS_SILENT] || *(volatile uint32_t *)(bus + 4) == 0) && bus[BUS_ISSTEREO];
        } else snapshot(bus, n, sn);
    }
    if (ch < PV_TRACKS && !(s->lr_on && s->lr_track == ch)) {   /* CPU performance (2026-12-08): the meters are
                                                                  drawn only on the Load and Record page, for its
                                                                  track; the others are not measured */
        s->pk[ch][0] = 0.0f; s->pk[ch][1] = 0.0f;
        if (s->hold_t == ch) s->hold_t = NO_HOLD;
    } else if (ch < PV_TRACKS) {                              /* the input meter (phase 3), before the player */
        uint8_t *b = ARGS_BUS(args, ch);
        uint32_t m = b ? BUS_FRAMES(b) : 0u;
        float pl = 0.0f, pr = 0.0f;
        if (b && m && m <= MAX_FRAMES && !b[BUS_SILENT] && *(volatile uint32_t *)(b + 4)) {
            const float *l = *(float **)(b + B_LEFT), *r = *(float **)(b + B_RIGHT);
            int st2 = b[BUS_ISSTEREO] && r;
            for (uint32_t k = 0; l && k < m; k++) {
                float a = l[k] < 0.0f ? -l[k] : l[k];
                float e = st2 ? (r[k] < 0.0f ? -r[k] : r[k]) : a;
                if (a > pl) pl = a;
                if (e > pr) pr = e;
            }
        }
        float ol = s->pk[ch][0] * PEAK_FALL, or_ = s->pk[ch][1] * PEAK_FALL;
        s->pk[ch][0] = pl > ol ? pl : ol;
        s->pk[ch][1] = pr > or_ ? pr : or_;
        if (s->lr_on && s->lr_track == ch) {                  /* the page's meters: the last 64 block peaks */
            if (s->hold_t != ch) {
                for (unsigned k = 0; k < 64u; k++) { s->hold[0][k] = 0; s->hold[1][k] = 0; }
                s->hacc[0] = 0; s->hacc[1] = 0; s->hsub = 0;  /* review 2026-12-01 m-10 */
                s->hold_t = (uint8_t)ch;
                s->hold_i = 0;
            }
            uint8_t el = enc_db(pl), er = enc_db(pr);         /* as the blackbox: one entry per 128 frames (4 of
                                                                 our 32-frame blocks), 64 entries: 170.7 ms */
            if (el > s->hacc[0]) s->hacc[0] = el;
            if (er > s->hacc[1]) s->hacc[1] = er;
            if (++s->hsub >= 4u) {
                s->hold[0][s->hold_i & 63u] = s->hacc[0];
                s->hold[1][s->hold_i & 63u] = s->hacc[1];
                s->hold_i = (uint8_t)((s->hold_i + 1u) & 63u);
                s->hacc[0] = 0; s->hacc[1] = 0; s->hsub = 0;
            }
        }
    }
    if (c && ch < PV_TRACKS && ((s->pad_tracks >> ch) & 1u)) {   /* recordings of this track's pads (phase 3) */
        int snapped = involved && !quiet;
        for (uint32_t pm = s->trk_pads[ch]; pm; pm &= pm - 1u) {   /* c7: the track's pads, in order */
            unsigned i = (unsigned)__builtin_ctz(pm);
            volatile struct pv_rec7 *r = &s->rec[i];
            if (r->state != PV_RS_RECORDING && r->state != PV_RS_STOPPING) continue;
            if (!snapped) {
                uint8_t *b = ARGS_BUS(args, ch);
                uint32_t m = b ? BUS_FRAMES(b) : 0u;
                if (!b || m == 0 || m > MAX_FRAMES) break;
                snapshot(b, m, sn);
                n = m;
                snapped = 1;
            }
            uint32_t from = r->from < n ? r->from : n, to = r->to == NO_END ? n : (r->to < n ? r->to : n);
            uint32_t rch = r->stereo ? 2u : 1u;
            if (to > from) {
                WRITE_BY_ID(c, PV_REC0 + i, (const float *)sn->l + from, r->stereo ? (const float *)sn->r + from : 0,
                            (int)(to - from));
                volatile struct pv_hold7 *hd = &s->hld[i];
                if (hd->on && hd->n) {                        /* and the start into the held cache blocks */
                    uint32_t cap = (uint32_t)hd->n * SC_BLOCK_FRAMES;
                    for (uint32_t k = from; k < to; k++) {
                        uint32_t f = r->frames + (k - from);
                        if (f >= cap) break;
                        uint32_t b = f / SC_BLOCK_FRAMES, o = f - b * SC_BLOCK_FRAMES;
                        volatile float *L = blk_data(c, hd->blk[0][b]), *R = rch == 2u ? blk_data(c, hd->blk[1][b]) : 0;
                        if (L) { L[o] = sn->l[k]; if ((o & 7u) == 7u || k + 1u == to) clean_range(L + (o & ~7u), 32u); }
                        if (R) { R[o] = sn->r[k]; if ((o & 7u) == 7u || k + 1u == to) clean_range(R + (o & ~7u), 32u); }
                    }
                }
                r->frames += to - from;
            }
            if (r->to != NO_END) {                            /* nothing written: no file; under a block: stock
                                                                 writes no file (PV_RS_SHORT) */
                r->state = !r->frames ? PV_RS_CANCELLED : r->frames < SC_BLOCK_FRAMES ? PV_RS_SHORT : PV_RS_DONE;
                if (r->state == PV_RS_DONE && s->hld[i].on && s->hld[i].n) hold_finish(s, i, *(uint8_t **)args, to);
            }
            r->from = 0;
        }
    }
    s->cur = (uint8_t)(tr ? ch : NO_TRACK);
    s->mute = (uint8_t)(involved && gov && !tr->warm);
    *(uint8_t **)(tp + TP_NEXT) = 0;
    uint32_t tp0 = CPULOG_CYC, trs = 0;                       /* c12: trs, render's time in this call */
    CPULOG_T[0] += tp0 - t0;                                  /* c12: T[0] the hook before the stock player */
    int ret = PLAYER_NATIVE(tp, args);
    uint32_t tpl = CPULOG_CYC - tp0;
    *(uint8_t **)(tp + TP_NEXT) = next;
    s->mute = 0;
    s->cur = NO_TRACK;
    if (tr) {                                                 /* channels its takes read in this block */
        uint32_t chans = 0;
        for (unsigned w = 0; w < 2u; w++) {
            uint32_t m = tr->mask[w];
            tr->mask[w] = 0;
            for (unsigned b = 0; m && b < 32u; b++, m >>= 1) {
                if (!(m & 1u) || !c) continue;
                uint16_t slot = SC_SLOT_OF(c, w * 32u + b);
                if (slot < 64u) chans += *(volatile uint16_t *)(SC_SLOT(c, slot) + SC_S_CHANNELS) >= 2u ? 2u : 1u;
            }
        }
        uint8_t *tt = *(uint8_t **)args;
        if (tt && tt[T_PLAYING]) tr->ch = (uint8_t)(chans < 255u ? chans : 255u);   /* stopped: the last count stays,
                                                    so the budget counts the takes PLAY will read (review I-3) */
    }
    if (c && ch < PV_TRACKS) {
        float *ql = 0, *qr = 0;                               /* c8: the zeroed stereo bus, for the first pad */
        if (quiet) {                                          /* c5: mix_track with a = at = 0 and ig = it = 0 */
            if (sn->stereo) BUS_STEREO(bus, &ql, &qr);
            else ql = BUS_MONO(bus);
            if (ql) {
                if (!qr) for (uint32_t i = 0; i < n; i++) ql[i] = 0.0f;   /* c11: a stereo bus is zeroed later, or not */
                *(uint32_t *)(bus + 4) = n;
            }
        } else if (involved) mix_track(tr, bus, n, sn, heard, gov);
        int dirty = quiet && ql && qr, none = 0;
        float *bl = 0, *br = 0;
        for (uint32_t pm = s->trk_pads[ch]; pm; pm &= pm - 1u) {   /* c7: the track's pads, in order */
            unsigned i = (unsigned)__builtin_ctz(pm);
            volatile struct pv_pad7 *p = &s->pad[i];
            if (!p->active) continue;
            if (p->want && s->seq - s->last_play[i] > DEADMAN_BLOCKS) { p->want = 0; p->pend = 0; }   /* fades out */
            uint16_t slot = SC_SLOT_OF(c, PV_ID0 + i);
            if (!s->hld[i].needed && (slot >= 64u || !*SC_SLOT(c, slot))) {
                p->active = 0; p->want = 0; p->pend = 0; p->gain = 0.0f; p->tail = 0; s->behind[i] = 0; continue;
            }
            if (!bl) {
                if (!bus) bus = ARGS_BUS(args, ch);
                if (!bus) break;
                n = BUS_FRAMES(bus);
                if (n == 0 || n > MAX_FRAMES) break;
                int stereo = bus[BUS_ISSTEREO] && !bus[BUS_SILENT];  /* any active stereo pad here (review M-2) */
                for (uint32_t qm = pm; qm && !stereo; qm &= qm - 1u) {   /* c7: this pad and the track's later ones */
                    unsigned j = (unsigned)__builtin_ctz(qm);
                    if (s->pad[j].active && pad_ch7(s, c, j) >= 2u) stereo = 1;
                }
                if (stereo) BUS_STEREO(bus, &bl, &br);
                else { bl = BUS_MONO(bus); br = 0; }
                if (!bl) break;
                *(uint32_t *)(bus + 4) = n;
            }
            uint32_t tr = CPULOG_CYC;
            if (dirty && !(bl == ql && br == qr)) { for (uint32_t k = 0; k < n; k++) { ql[k] = 0.0f; qr[k] = 0.0f; } dirty = 0; }
            render(s, i, c, slot, bl, br, n, *(uint8_t **)args, dirty ? &dirty : &none);
            uint32_t rd = CPULOG_CYC - tr;
            CPULOG_T[1] += rd; trs += rd;
        }
        if (dirty) for (uint32_t k = 0; k < n; k++) { ql[k] = 0.0f; qr[k] = 0.0f; }   /* c11: no pad wrote it */
        if (ch == 0u) {
            uint8_t *t = *(uint8_t **)args;                    /* BlamArgs +0: the transport */
            cull(s);
            s->seq++;
            pub_tick(s);
            if ((s->seq & (PUB_EVERY - 1u)) == 0u)
                publish(s, c, t && t[T_PLAYING] && t[T_RECORDING] ? 1u : 0u, t && t[T_PLAYING], t);
        }
    }
    CPULOG_T[3] += CPULOG_CYC - tp0 - tpl - trs;               /* c12: T[3] the hook after the stock player, render
                                                                 excluded (until c11: the stock player) */
    if (next) {
        int (*fn)(uint8_t *, uint8_t *) = *(int (**)(uint8_t *, uint8_t *))(*(uint8_t **)next + 0xc);
        return fn(next, args);
    }
    return ret;
}

/* Stock Read, counting track dropouts: a read inside an open stream (ids 0-63, the ones stock allocates) that
 * finds a block missing after the stream's last read did not. Every such read is also counted (track_reads).
 * While the player of a track on pads runs (mute), its take reads return silence without asking the card. */
int pads_cache_read(void *c, uint32_t r1, int64_t pos, uint32_t id, float *l, float *r, int n) {
    volatile struct pv_state7 *s = ST;
    if (s->magic == PV_MAGIC && id < 64u && s->cur < PV_TRACKS) {
        if (s->mute) {
            for (int i = 0; i < n; i++) { if (l) l[i] = 0.0f; if (r) r[i] = 0.0f; }
            return 0;
        }
        s->tr[s->cur].mask[id >> 5] |= 1u << (id & 31u);
    }
    int ok = READ_NATIVE(c, r1, pos, id, l, r, n);
    if (id < 64u && n > 0 && pos >= 0) {
        s = st();
        s->track_reads++;
        uint32_t bit = 1u << (id & 31u);
        volatile uint32_t *w = &s->track_in_gap[id >> 5];
        int gap = 0;
        if (!ok) {
            uint16_t slot = SC_SLOT_OF(c, id);
            if (slot < 64u) {
                volatile uint8_t *sl = SC_SLOT(c, slot);
                uint32_t length = *(volatile uint32_t *)(sl + SC_S_LENGTH);
                gap = sl[SC_S_OPEN] && length && pos < (int64_t)length;
            }
        }
        if (gap && !(*w & bit)) s->track_gaps++;
        if (gap) *w |= bit; else *w &= ~bit;
    }
    return ok;
}

/* 7a: instead of Cobalt's output-node process (pointer 0x0806B3A0, Phones Src AUTO): the preview is added to the CUE
 * bus, then Cobalt's, then stock. While it sounds, AUTO hears CUE (Cobalt's hold count, 100 ms). */
const volatile uint32_t pads_out_target = 0x0804e3adu;        /* tools/make_release.py writes Cobalt's cue_out_process */
#define CUE_BUS 15u
#define CUE_STATE ((volatile uint32_t *)0x38800660u)          /* Cobalt's struct cue_state: magic, src, hold */
__attribute__((noinline, section(".cave2"))) static void prev_render(volatile struct pv_state7 *s, uint8_t *ctx) {
    void *c = s->pr_c;
    uint8_t *t = *(uint8_t **)ctx, *bus = ARGS_BUS(ctx, CUE_BUS);
    uint32_t n = bus ? BUS_FRAMES(bus) : 0u;
    uint16_t slot = c ? SC_SLOT_OF(c, PV_PREV0) : 64u;
    if (!n || n > MAX_FRAMES || slot >= 64u || !*SC_SLOT(c, slot)) { s->pr_on = 0; s->pr_gain = 0.0f; return; }
    if ((t && t[T_PLAYING]) || s->seq - s->pr_seq > DEADMAN_BLOCKS) s->pr_on = 0;
    uint32_t length = *(volatile uint32_t *)(SC_SLOT(c, slot) + SC_S_LENGTH);
    float *l = 0, *r = 0, em[MAX_FRAMES];
    BUS_STEREO(bus, &l, &r);
    if (!l || !r) return;
    *(uint32_t *)(bus + 4) = n;
    for (uint32_t k = 0; k < n; k++) em[k] = 1.0f;
    struct inst in = {s->pr_pos, 0, s->pr_gain};
    int ended = 0;
    play_inst(c, PV_PREV0, 0, length, 1u, 0u, 0, &in, s->pr_on ? 1.0f : 0.0f, l, r, n, &ended, 0, 1, 0, em);
    s->pr_pos = in.pos; s->pr_gain = in.gain;
    if (ended) { s->pr_on = 0; s->pr_gain = 0.0f; }
    pv_backup_on();
    if (CUE_STATE[0] == 0x43554534u) CUE_STATE[2] = 4800u;
}
__attribute__((section(".cave2"))) unsigned pads_out_process(uint8_t *obj, uint8_t *ctx) {
    volatile struct pv_state7 *s = ST;
    if (s->magic == PV_MAGIC && (s->pr_on || s->pr_gain > 0.0f)) prev_render(s, ctx);
    return ((unsigned (*)(uint8_t *, uint8_t *))pads_out_target)(obj, ctx);
}

/* 7b: instead of Cobalt's mixer-node process (pointer 0x0806B8D8). Stock mixes a strip only when its track has an input
 * (strip + 6, setting 0x112) or takes (strip + 0xA, setting 0x16D: read, 0x0804FF0E; measured: emulator 2026-12-03), so a
 * pad on a track with neither was silent (the owner's unit, 2026-12-03). While a track is on pads, or a pad on it still
 * fades, its takes byte is 2 for this call. Mixer::Process reads its settings first and stores 0 or 1, so a 2 left
 * afterwards is ours and goes back to 0; anything else is stock's new value and stays. */
const volatile uint32_t pads_mix_target = 0x0804fd5du;        /* tools/make_release.py writes Cobalt's cue_mixer_process */
#define MX_STRIP(m, k) ((volatile uint8_t *)(m) + 0x20u + (uint32_t)(k) * 0x130u)
#define MX_TAKES 0xau
__attribute__((section(".cave2"))) unsigned pads_mixer_process(uint8_t *mixer, uint8_t *ctx) {
    volatile struct pv_state7 *s = ST;
    uint32_t on = 0;
    if (s->magic == PV_MAGIC) {
        for (unsigned k = 0; k < PV_TRACKS; k++) if (s->tr[k].on_pads) on |= 1u << k;
        for (unsigned i = 0; i < PV_PADS; i++) if (s->pad[i].active && s->pad[i].track < PV_TRACKS) on |= 1u << s->pad[i].track;
    }
    for (unsigned k = 0; k < PV_TRACKS; k++)
        if (((on >> k) & 1u) && !MX_STRIP(mixer, k)[MX_TAKES]) MX_STRIP(mixer, k)[MX_TAKES] = 2;
    /* c2 (2026-12-08): every control change on any track makes the interface send setting 0x16D (has takes) for all
     * 12 tracks [measured: emulator, the stock setter]; Mixer::Process stores it before its mix loop, so a 0 there
     * overwrote the 2 above and the track was skipped for that block: a 32-frame silence per knob step on every
     * track playing only pads (the owner's unit, captured 2026-12-08). Such a 0 becomes 1 here (stock stores any non-zero
     * value as 1: read, 0x080503f2); after the call those tracks go back to 0, stock's value. Events: 24 bytes,
     * +0 command (0x39 set), +8 node, +12 setting, +16 value; count at +0x600 (EventList::Get, read). */
    uint32_t conv = 0;
    if (on) {
        volatile uint8_t *el = (volatile uint8_t *)GET_EVENTS(ctx, *(volatile uint32_t *)(mixer + 24));
        uint32_t cnt = *(volatile uint32_t *)(el + 0x600);
        for (uint32_t i = 0; i < cnt && i < 64u; i++) {
            volatile uint8_t *e = el + 24u * i;
            uint32_t node = *(volatile uint32_t *)(e + 8);
            if (e[0] != 0x39u || *(volatile uint16_t *)(e + 12) != 0x16du || node >= PV_TRACKS || !((on >> node) & 1u))
                continue;
            if (*(volatile int32_t *)(e + 16) == 0) { *(volatile int32_t *)(e + 16) = 1; conv |= 1u << node; }
            else conv &= ~(1u << node);                       /* the last value for the track wins, as in stock */
        }
    }
    unsigned r =((unsigned (*)(uint8_t *, uint8_t *))pads_mix_target)(mixer, ctx);
    for (unsigned k = 0; k < PV_TRACKS; k++)
        if (MX_STRIP(mixer, k)[MX_TAKES] == 2u || ((conv >> k) & 1u)) MX_STRIP(mixer, k)[MX_TAKES] = 0;
    return r;
}
