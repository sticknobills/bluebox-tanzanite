/* Pads view (our own code): state shared by the audio (M7) and interface (M4) payloads.
 *
 * Pads are 16 file streams with stream ids 0x1F0-0x1FF. Stock allocates ids 0-63 only
 * (Session::AllocStreamId), so the ids never collide; the 64 stream slots are shared with tracks.
 *
 * Interface -> audio: set-parameter messages on node 18 (an unused bus node), ids ours:
 *   PV_MSG_SET  pad settings, value: pad [3:0], track [7:4] (0-11, 15 = none), loop [8], double speed [9],
 *               quantize [13:10] (index into PV_QUANT_TICKS), Rec Mon [15:14] (PV_MON_*),
 *               level [31:16] as a linear gain in 2^-14 units
 *               (at most 32768 = 2.0, +6 dB; the interface sends -60 to +6 dB)
 *   PV_MSG_PLAY value: pad [3:0], play [4], cut [5], serial [15:8]. Cut: the pad stops at once, whatever its
 *               quantize (its file is changing). A play with a new serial is a start request: the pad
 *               starts (or restarts) at its next quantize point. A stop is a stop request at the next quantize
 *               point; a stop of a pad that waits to start cancels it. Repeating a message changes nothing
 *               (each playing pad's message is resent once a second).
 *   PV_MSG_CMD  value: command [3:0], serial [15:8]; acted on once per new serial (resent once a second).
 *               PV_CMD_ARRANGE: every track returns to its takes at the next bar at least 1 s ahead (at once
 *               when the transport is stopped); pads stop there, pads waiting to start are cancelled.
 * Audio -> interface: backup SRAM 0xE60-0xEE0, written only by the audio processor and cleaned from its data
 * cache after each write. 0xEE0-0xF00 is written only by the interface processor (no data cache). */
#include <stdint.h>
#define PV_PADS 16u
#define PV_TRACKS 12u
#define PV_ID0 0x1f0u
#define PV_NODE 18u
#define PV_MSG_SET 0x1d0u
#define PV_MSG_PLAY 0x1d1u
#define PV_MSG_CMD 0x1d2u
#define PV_MSG_BOOT 0x1d3u                  /* value: the interface's start count; a new value resets the audio
                                               side's pads and tracks (its memory outlives a restart) */
/*   PV_MSG_REC  recording into a pad (phase 3), value: pad [3:0], action [6:4] (PV_RA_*), Rec Quant [10:7]
 *               (index into PV_QUANT_TICKS), Length [14:11] (index into PV_LEN_TICKS, 0 Custom), stereo [15],
 *               serial [23:16]. An arm with a new serial starts a recording: it waits for its Rec Quant point
 *               (for PLAY when the transport is stopped) and writes the pad's track's input, as the input router
 *               left it, to record stream PV_REC0 + pad, which the interface opened before sending it. End and
 *               cut act on the recording of that serial. Resent once a second; a repeat changes nothing. */
#define PV_MSG_REC 0x1d4u
#define PV_MSG_FOCUS 0x1d5u                 /* value: the pad whose recording position pv_meters reports */
/*   PV_MSG_LR   the Load and Record page (blackbox "Rec Active"), value: pad [3:0], shown [4], governs [5], track
 *               [9:6], Rec Mon [11:10], armed pads [27:12] (arm model: pads armed on the grid whose track has no
 *               takes; each one's track and Rec Mon come with its PV_MSG_SET). Governs: the page decides what the
 *               track hears (it has no takes). Sent on a change and once a second. */
#define PV_MSG_LR 0x1d6u
/*   PV_MSG_HOLD a recording's start held in stream-cache blocks (Stream bar, 2026-11-29; replaces the 3 MiB
 *               interface-memory copy and its id, PV_MSG_MEM). The interface's card task takes up to PV_HOLD_BLOCKS
 *               cache blocks per channel when the recording is named, tagged with stream id PV_HOLD0 + pad and
 *               marked busy (state 2), so stock never reuses or frees them; it frees them (stock FreeBlocksOf)
 *               once the audio side no longer needs them. Value: pad [3:0]; set [16]: block index [15:7] is
 *               channel [4]'s block [6:5]; on [17]: the pad's hold is complete, blocks per channel [6:5] + 1;
 *               clear [18]: forget the pad's blocks. The audio side copies the first frames of the recording into
 *               them (float, as the cache holds audio) and, with RecToPlay, plays the loop's start from them until
 *               its file's own blocks are cached. */
#define PV_MSG_HOLD 0x1d7u
#define PV_MSG_EXCL 0x1d8u                  /* pad [3:0], Excl Group [6:4]: 0 Excl X (none), 1-4 Excl A-D (blackbox; the owner
                                               2026-11-30; an "Excl Track" value was tried and dropped the same day).
                                               Sent with every PV_MSG_SET */
#define PV_EXCL_MAX 4u
/* Phase 4 (design note "Pads view - phase 4 design", approved 2026-11-27). Sent on a change; resent four pads a second.
 *   PV_MSG_START  pad [3:0], Start [31:4]: the first frame of the part that plays (P2 (b))
 *   PV_MSG_LEN    pad [3:0], Length [31:4] in frames; 0: to the end of the file
 *   PV_MSG_FADE   pad [3:0], Fade In [13:4], Fade Out [23:14], each 0-1000 (the blackbox's Attack and Release value)
 * PV_MSG_PLAY bit 6 with a stop: STOP while the transport is stopped: a fast cut (5 ms), not Fade Out, and the pad waits
 * for PLAY (2026-12-19). */
#define PV_MSG_START 0x1d9u
#define PV_MSG_LEN 0x1dau
#define PV_MSG_FADE 0x1dbu
#define PV_FADE_MAX 1000u
/* Phase 5 (design note "Pads view - phase 5 design", approved 2026-11-27):
 *   PV_MSG_SYNC   pad [3:0], Sync [6:4] (PV_SYNC_*), Beat Count [16:7] (0 Auto, 1-512) */
#define PV_MSG_SYNC 0x1dcu
/* 5k: PV_MSG_WANT pad [3:0], cache block [27:4]: the Waveform screen needs that block of the pad's file; the audio side
 * asks for it with the stock Prefetch (4 blocks from there), as its playback does (one producer of the request ring) */
#define PV_MSG_WANT 0x1ddu
/* 7a: PV_MSG_PREV the file browser's preview, value: play [0], serial [15:8]: a play with a new serial starts stream
 * PV_PREV0 from its first frame on the CUE bus, once; any other stops it. Resent once a second (dead-man, as pads). It
 * sounds only while the transport is stopped (2026-12-03). */
#define PV_MSG_PREV 0x1deu
#define PV_PREV0 0x1d0u                     /* its stream id (stock uses 0-63; 0x1C0-0x1CF and 0x1E0-0x1FF are ours) */
enum { PV_SYNC_NONE, PV_SYNC_SLICE, PV_SYNC_BAR, PV_SYNC_2, PV_SYNC_4, PV_SYNC_8, PV_SYNC_16, PV_SYNCS };   /* 0 None: what
                                               an older pad loads with (design: pads saved before phase 5) */
#define PV_SYNC_TICKS {0u, 983040u, 3840u, 1920u, 960u, 480u, 240u}   /* Slice: 1,024 beats (spec) */
#define PV_BEATS_MAX 512u
/* PV_MSG_FOCUS bits [8:4]: the pad the Waveform screen shows, plus 1 (0: none). Its play position, audio -> interface: */
struct pv_wpos {                            /* 0xF10 (backup SRAM, free in the ledger; its cache line's other user,
                                               Cobalt's CPU report 0xF00, is written by the audio side too) */
    uint32_t frame;                         /* the pad's play position, a frame of its file */
    uint32_t length;                        /* the file's frames (0: not open) */
    uint8_t pad, heard, spare[2];           /* pad: the pad it is for (PV_PADS: none); heard: the pad sounds */
    uint32_t seq;                           /* audio blocks when written */
};
#define PV_WPOS ((volatile struct pv_wpos *)0x38800f10u)
_Static_assert(sizeof(struct pv_wpos) == 16, "0xF10-0xF1F");
#define PV_HOLD0 0x1c0u                     /* hold stream ids 0x1C0-0x1CF, one per pad (stock uses 0-63) */
#define PV_HOLD_BLOCKS 3u                   /* per channel: 3 x 0.81 s = 2.43 s (Stream bar, worked out 2026-11-29) */
#define PV_RS_NEEDED 0x40u                  /* pv_recpub.state: bit 6, the audio side still plays from the hold */
#define PV_RS_STARTED 0x80u                 /* bit 7: RecToPlay started the pad at the end sample (play serial
                                               advanced by one) */
#define PV_RS_MASK 0x3fu
#define PV_MEM_MARGIN 2621440u              /* the interface allocates the Waveform summary only if 2.5 MiB of its
                                               heap stay free (emulator 2026-11-25: 6,141,872 bytes free with the
                                               Pads page open, unchanged after a recording; the unit not measured) */
enum { PV_MON_OFF, PV_MON_ON, PV_MON_AUTO };   /* Rec Mon (blackbox): On always heard, Off never, Auto while the pad
                                                  waits or records, or while its Load and Record page is shown */
enum { PV_RA_NONE, PV_RA_ARM, PV_RA_END, PV_RA_CUT };   /* END: at the next Rec Quant point; CUT: at once */
#define PV_REC0 0x1e0u                      /* record stream ids 0x1E0-0x1EF, one per pad (stock uses 0-63) */
#define PV_LENS 11u                         /* Custom, 1/4, 1/2, 1 bar, 2, 4, 8, 16, 32, 64, 128 bars (blackbox) */
#define PV_LEN_TICKS {0u, 960u, 1920u, 3840u, 7680u, 15360u, 30720u, 61440u, 122880u, 245760u, 491520u}
/* Recording state of a pad, audio -> interface: */
enum { PV_RS_IDLE, PV_RS_WAITING, PV_RS_RECORDING, PV_RS_STOPPING, PV_RS_DONE, PV_RS_CANCELLED, PV_RS_SHORT };
/* PV_RS_SHORT: ended under one stream-cache block (0.81 s). Stock writes a record stream to the card a full block
 * at a time and, at close, saves the last part only after a first full block (read: PcmStreamer::CloseStream), so
 * such a recording would leave no file. Dropped: "Recording too short" (since 6o the interface never writes it). */
#define PV_CMD_ARRANGE 1u
#define PV_TRACK_NONE 15u
#define PV_MAGIC 0x56444150u                /* "PADV" */
#define PV_SLOTS_FOR_RECORDING 12u          /* a pad never opens if fewer stream slots than this would stay free */
#define PV_LIMIT_CH 12u                     /* card streams at once (Pads view Design, Stream bar, 2026-11-29: headroom below
                                               the measured edge of about 16, unit 2026-11-18) */
#define PV_QUANTS 9u                        /* None, 1/16, 1/8, 1/4, 1/2, 1 bar, 2, 4, 8 bars (960 ticks a beat, 4/4) */
#define PV_QUANT_DEFAULT 5u                 /* 1 bar */
#define PV_QUANT_TICKS {0u, 240u, 480u, 960u, 1920u, 3840u, 7680u, 15360u, 30720u}
enum { PV_PS_STOPPED, PV_PS_QUEUED, PV_PS_PLAYING, PV_PS_STOPPING };   /* pad state as the bar shows it */
#define PV_F_PLAYING 1u                     /* pv_tracks.flags: the transport runs */
#define PV_F_REJOIN 2u                      /* pv_tracks.flags: tracks return to their takes at the next bar */
#define PV_F_RECARM 4u                      /* pv_tracks.flags: stock's record flag (REC toggles it: record standby
                                               while stopped, recording while playing); arm model, Roadmap 4 */

struct pv_status {                          /* 0xE60, audio -> interface */
    uint32_t magic;
    uint32_t seq;                           /* audio blocks */
    uint32_t playing;                       /* pads heard (playing or fading out), bits 0-15; bits 16-31: the
                                               pad's signal reached full scale in the last 255 blocks (clip) */
    uint32_t track_gaps;                    /* track dropouts: a stream's first read that found a block missing
                                               after a good read (each dropout counts once, however long) */
    uint32_t streams;                       /* stream slots open (tracks and pads) */
    uint32_t pad_gaps;                      /* sum of the pads' dropouts */
    uint32_t recording;                     /* 1 while the transport records */
    uint32_t track_reads;                   /* reads of track streams (ids 0-63, stock Read), for the
                                               card-streaming test: proves the takes are being played */
};
struct pv_pos { uint16_t permille[16]; };   /* 0xE80: play position of each pad, 0-1000 */
struct pv_tracks {                          /* 0xEA0, audio -> interface */
    uint16_t gap[16];                       /* per pad, dropouts (counted as track_gaps); wraps at 65,536 */
    uint16_t on_pads;                         /* tracks playing pads instead of their takes, one bit each */
    uint8_t flags;                          /* PV_F_* */
    uint8_t used;                           /* channels read from the card in the last block: takes and pads */
    uint8_t track_ch[12];                   /* channels each track read from its takes in the last block */
    uint8_t pad_state[16];                  /* PV_PS_* */
};
struct pv_iface { uint32_t magic; void *ui; uint32_t boots; uint32_t bar_used, bar_red_until, ht, ht_on, spare; };
                                            /* 0xEE0, interface only. bar_used: card streams committed (pads playing or
                                               queued, pads recording, takes); bar_red_until: tick ms the header
                                               stream bar shows red after a refusal (Design, Stream bar).
                                               ht (c4, survey S1): "has takes" last sent to each track, bits 0-11,
                                               and which of them are known, bits 16-27; HT_MAGIC in bits 28-31 when
                                               the word is valid. ht_on: HT_ON while a control change commits. */
#define HT_MAGIC 0xA0000000u
#define HT_ON 0x5331u
/* The interface's tick in ms (c4, 2026-12-09): the FreeRTOS tick count, which counts 1,000 a second on the unit.
 * HAL_GetTick counts about 2,000 a second there (TIM2 and SysTick both increment it), so every interval timed with
 * it lasted half its written length [read: 0x081056c8, 0x0810D8EC; worked out: unit logs]. The emulator counts both
 * at 1,000. xTaskGetTickCount (0x0811CE7C) returns this word [read]; a 32-bit read, safe from any task. */
#define PV_TICK_MS() (*(volatile const uint32_t *)0x3001727cu)
struct pv_recpub {                          /* 0x180, audio -> interface (phase 3) */
    uint8_t state[16];                      /* PV_RS_* of each pad's recording */
    uint8_t serial[16];                     /* the arm serial that state belongs to */
};
#define PV_RECPUB ((volatile struct pv_recpub *)0x38800180u)
struct pv_meters {                          /* 0x1A0, audio -> interface (phase 3) */
    uint8_t lvl[12][2];                     /* each track's input peak, left and right: (dB + 96) x 2, 0 = -96 dB
                                               or below; the peak falls back by about 40 dB a second */
    uint8_t focus;                          /* the pad PV_MSG_FOCUS names */
    uint8_t card;                           /* card overload (Stream bar, 2026-11-29; warn only): bit 0 the card is
                                               behind now; bits 1-7 overload episodes so far (wraps) */
    uint16_t beats;                         /* beats it has recorded (960 ticks each) */
    uint32_t frames;                        /* frames it has recorded */
};
#define PV_METERS ((volatile struct pv_meters *)0x388001a0u)
struct pv_xport {                           /* 0x0E8, audio -> interface (phase 3, stage 6) */
    int32_t pos;                            /* transport position, ticks (960 a beat) */
    uint32_t bar_samples;                   /* samples in one bar (3,840 ticks) at the tempo now */
};
#define PV_XPORT ((volatile struct pv_xport *)0x388000e8u)   /* in the cache line 0x0E0, whose other user (Cobalt's
                                                               tape low-cut state, 0x0B0-0x0E4) is the audio side too */
_Static_assert(sizeof(struct pv_recpub) == 32, "one cache line");
_Static_assert(sizeof(struct pv_meters) == 32, "one cache line");
#define PV_STATUS ((volatile struct pv_status *)0x38800e60u)
#define PV_POS ((volatile struct pv_pos *)0x38800e80u)
#define PV_TRK ((volatile struct pv_tracks *)0x38800ea0u)
#define PV_IFACE ((volatile struct pv_iface *)0x38800ee0u)
_Static_assert(sizeof(struct pv_status) == 32, "one cache line");
_Static_assert(sizeof(struct pv_pos) == 32, "one cache line");
_Static_assert(sizeof(struct pv_tracks) == 64, "two cache lines");
_Static_assert(sizeof(struct pv_iface) == 32, "one cache line");
_Static_assert(__builtin_offsetof(struct pv_iface, bar_used) == 12 && __builtin_offsetof(struct pv_iface, bar_red_until) == 16,
               "cm4_cpu.c reads them at 0x38800EEC and 0x38800EF0");
_Static_assert(__builtin_offsetof(struct pv_iface, ht) == 20 && __builtin_offsetof(struct pv_iface, ht_on) == 24,
               "c4: has-takes filter state in the former spare words");

/* Backup SRAM access: clock on (RCC AHB4ENR BKPRAMEN), write protection of the backup domain off (PWR CR1
 * DBP), as the other payloads of this firmware do. Neither touches the power-supply configuration. */
#define PV_RCC_AHB4ENR (*(volatile uint32_t *)0x580244e0u)
#define PV_PWR_CR1 (*(volatile uint32_t *)0x58024800u)
static inline void pv_backup_on(void) {     /* writes only when a bit is off (review 2026-11-18 streamtest M-1) */
    if (!(PV_RCC_AHB4ENR & (1u << 28))) { PV_RCC_AHB4ENR |= 1u << 28; (void)PV_RCC_AHB4ENR; }
    if (!(PV_PWR_CR1 & (1u << 8))) PV_PWR_CR1 |= 1u << 8;
}

/* Stream cache (D2 SRAM, shared; read from both programs' disassembly). 1.5.5: slots 0x38 bytes (0x30 in 1.5.2; a
 * new word at +0x18 counts the silence owed to a record stream), the id table at 0x2908. */
#define SC_SLOT_OF(c, id) (*(volatile uint16_t *)((volatile uint8_t *)(c) + 0x2908u + (uint32_t)(id) * 2u))
#define SC_SLOT(c, s) ((volatile uint8_t *)(c) + 0x1b08u + (uint32_t)(s) * 0x38u)
#define SC_S_OPEN 0x00u                     /* uint8: slot open */
#define SC_S_LENGTH 0x20u                   /* uint32: length in frames (low word of 64) */
#define SC_S_RATE 0x28u                     /* uint32: the file's sample rate */
#define SC_S_CHANNELS 0x34u                 /* uint16 */
#define SC_BLOCK_FRAMES 38912u
