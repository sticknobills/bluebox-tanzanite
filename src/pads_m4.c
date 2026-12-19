/* Pads view, interface processor (M4). Our own code. Phase 2 with the workflow of Roadmap 2b (design note "Pads view -
 * workflow design": the blackbox Pads workflow, blackbox names for every setting).
 *
 * The Pads page: press EDIT on the Edit page to open it, EDIT again to go back.
 *   Grid: 16 pads, 4 x 4, blackbox sizes. Tap an empty pad: it is selected. Tap a loaded pad: select it and launch
 *     it by its Launch Mode (Toggle: start / stop; Trigger: start or restart; Gate: start on touch, stop on
 *     release), timed by its Quant Size on the audio side. Knobs (2 x 2, numbered as the blackbox: K_* below):
 *     top-left steps the selection across, bottom-left down the columns (both wrap); top-right the selected pad's
 *     level (ours); bottom-right swaps the side panel. A pad over the PV_LIMIT_CH budget flashes, a banner says
 *     why. Pad face: the track on top (ours), the file name in the small font, the play strip along the bottom.
 *   A (blackbox INFO): an empty pad opens Load and Record, A again the parameter pages; a loaded pad opens the
 *     parameter pages; A there, or in any other view, returns to the grid.
 *   Parameter pages Main, Pos, Conf (buttons along the bottom). Main is a knob page (Level; fades in phase 4);
 *     Pos (Loop Mode, Quant Size) and Conf (Launch Mode, Track) are lists: top knobs the row, bottom knobs the
 *     value. The bar: grid icon (pad picker), pad-mode slot (one mode), file name (the browser), trigger.
 *   B = the blackbox BACK: from the browser, Load and Record or the parameter pages back to the grid (an empty
 *     pad's pages back to Load and Record); nothing on the grid; never passed to stock on the Pads page. A
 *     pad's file changes through its name in the pad bar (the browser, blackbox WAV File Selection); CLR empties
 *     a pad. The pad-mode slot is blank: Pads view has one pad mode (clip).
 *   Side panel, full height: the level fader, -60 to +6 dB (drag: it follows the finger anywhere, no jump; a
 *     clip light at its top), with the CHANNELS box under it (two taps start the card-streaming test); or the
 *     clipboard CUT, COPY, PSTE, CLR. Arrangement is a column on the Edit
 *     page.
 *   STOP on the front panel, or a MIDI Stop: playing pads stop and wait for the next PLAY, pads waiting to start go on
 *     waiting; only a tap on the pad ends that (2026-12-19; the blackbox cuts them all). REC on the Pads page means pads, and is refused with a banner until phase 3; on every other
 *     page REC is stock (takes).
 * Pads stream their file from the card with the stock streamer (file job 7, stream ids 0x1F0-0x1FF). Settings,
 * starts, stops and commands go to the audio processor as set-parameter messages on node 18 (pads_shared.h).
 * Pads, their settings and the REC target are saved with the project (pads.txt).
 *
 * Reached through:
 *   the Edit page constructor call (0x081351D0): stock constructor, then the Pads page is made once;
 *   the EDIT-again call in Session::OnNodeEvent (0x081241E8, stock: open the takes page, state 0x1A);
 *   the node-event call in ui_event_drain (0x08126E0A): A on the Pads page, STOP, REC; then stock. */
#include "pads_shared.h"
#include "cpulog_shared.h"
#include "usbh_log.h"

/* Stock interface functions (1.5.5; names from the 1.5.2 map). */
#define PUNCH_CTOR ((void (*)(uint8_t *))0x081312f5u)                          /* UIPunchPage::UIPunchPage */
#define SET_STATE ((void (*)(uint8_t *, unsigned, unsigned, unsigned))0x08122b09u) /* Session::SetTransportState */
#define ON_NODE_EVENT ((void (*)(uint8_t *, uint16_t *))0x08123e81u)           /* Session::OnNodeEvent */
#define HANDLE_TRANSPORT ((void (*)(uint8_t *, uint16_t *))0x08124231u)        /* Session::HandleTransportCommand */
#define SET_SCREEN ((void (*)(uint8_t *, uint8_t *))0x08139bd5u)               /* UIRoot::SetScreen */
#define VIEW_CTOR ((void (*)(uint8_t *))0x0813a9d9u)                           /* UIView::UIView */
#define EXT_MEM_FREE ((unsigned (*)(void))0x08103265u)                          /* ext_mem_free: bytes left */
/* Takes (phase 3, stage 6; read from the decompiled interface program, measured: emulator 2026-11-25,
 * bench/pads_p4_probe.py). Assets: 1,024 entries of 0x14 bytes at Session + 0xEF8, a setting list then a
 * FixedString (its first word points at the name; "" when free). Settings 0x164 track, 0x166 start and 0x167 end
 * in ticks, 0x16D play. Each track's take list: a pointer at Session + 0x5F0C + 0x114 t to 6-byte entries (asset,
 * stream id, two flags), their count, a uint16 at + 0x5F10 (Session::SendHasTakes sends "has takes" from it). */
#define TAKE_COUNT(t) (*(volatile uint16_t *)(SESSION + 0x5f10u + (uint32_t)(t) * 0x114u))
#define TAKE_LIST(t) (*(volatile uint8_t *volatile *)(SESSION + 0x5f0cu + (uint32_t)(t) * 0x114u))
#define ASSET_PARAMS(n) (SESSION + 0xef8u + (uint32_t)(n) * 0x14u)
#define ASSET_NAME(n) (*(const char *volatile *)(SESSION + 0xf08u + (uint32_t)(n) * 0x14u))
#define ASSETS 1024u
#define UI_TEXT ((void (*)(uint8_t *, const char *))0x0814051bu)            /* ui_draw_cstring: a UIText's text */
/* Metronome (stage 7b, 2026-11-26: Rec clicks during pad recordings, as the blackbox). Node 22, setting 0xCE:
 * 0 off, 1 while recording (the transport's stock recording flags), 2 while playing (read: decompiled
 * Metronome::Process). Mixer::GetParam reads the stored value. */
#define MIXER_GETPARAM ((int (*)(uint8_t *, uint16_t *, uint16_t *, uint32_t *))0x08122151u)
#define METRO_NODE 22u
#define METRO_MODE 0xceu
#define EXT_MALLOC ((void *(*)(unsigned))0x08103279u)   /* prints "No more extended memory" and stops the unit
                                                               when the heap is short (map; review M-6) */
#define GET_TICK() pv_tick()                       /* ms: the FreeRTOS tick (c4; pads_shared.h), not HAL_GetTick */
__attribute__((noinline)) static uint32_t pv_tick(void) { return PV_TICK_MS(); }   /* one call, as before: smaller */
#define QUEUE_OPEN ((void (*)(void *, unsigned, const char *, unsigned, unsigned))0x0810a903u)  /* PcmStreamer::QueueOpen */
/* PcmStreamer::QueueOpenRecord (stream id, file name, channels, 1 = record): file job 9, as
 * Session::CommitRecording opens a take; the file is created on the first write. PcmStreamer::QueueClose: file
 * job 0xc, flushes and closes (Session::FinishRecording ends a take with it). */
#define QUEUE_OPEN_REC ((void (*)(void *, unsigned, const char *, unsigned, unsigned))0x0810aa17u)
#define QUEUE_CLOSE ((void (*)(void *, unsigned, unsigned, unsigned))0x0810aa7bu)
#define NODE_GET ((int (*)(const void *, unsigned))0x08120849u)            /* NodeParams::Get */
#define SC_CACHE ((void *)0x30044270u)                                     /* the stream cache (mailbox + 0x4270) */
#define BROWSE_WAV ((void (*)(uint8_t *, const char *))0x08124331u)            /* Session::BrowseWav */
#define LIST_GET ((int (*)(void *, unsigned, char *))0x0810212fu)               /* FileList get (sorts first) */
#define MBOX_SET ((void (*)(uint32_t, unsigned, unsigned, int))0x08108b09u)     /* mbox_set_param */
#define FILL ((void (*)(int *, int *, unsigned, void *))0x08136b83u)           /* Gfx::FillRectClipped */
#define LINE ((void (*)(int *, int *, unsigned, void *))0x08136babu)
#define TEXT ((void (*)(const char *, int *, int *, unsigned, void *))0x081376c9u)  /* Font::DrawTextClipped */
#define TEXT2X ((void (*)(const char *, int *, int *, unsigned, void *))0x081373c1u) /* Font::DrawText2xClipped */
#define FONT_W (*(volatile uint16_t *)0x300000d4u)              /* small font: 6 x 8 (2x: 12 x 16) */
/* UIView default slots (method table of UIPanel, 0x0814CA10). */
#define V_HITTEST 0x0813a97bu
#define V_SETRECT 0x081289f5u
#define V_SETTAG 0x08127673u
#define V_FINDTARGET 0x0813a92fu
#define V_SETHIDDEN 0x08127677u
/* Edit page (UIPunchPage): three stock columns (UIPanelTwoButtons) at page +0x3188, +0x338C, +0x3590; the
 * timeline (UITimeline) at page +0x98 (shelved looper build, which ran on the unit; facts 2026-11-16). */
#define PAGE_LAYOUT ((void (*)(uint8_t *))0x0813155du)                         /* UIPunchPage::Layout */
#define COL_RECT ((void (*)(uint8_t *, int *))0x081314ddu)                     /* UIPanelTwoButtons::SetRect */
#define VIEW_RECT ((void (*)(uint8_t *, int *))0x081289f5u)                    /* UIView::SetRect (slot 8) */
#define ADD_CHILD ((void (*)(uint8_t *, uint8_t *))0x0813aa15u)                /* UIView::AddChild */
#define TL_DRAW ((void (*)(uint8_t *, uint8_t *))0x0812fe59u)                  /* UITimeline::Draw */
#define PAGE_COL0 0x3188u
#define PAGE_COL_STEP 0x204u
#define PAGE_TL 0x98u
#define TL_REDRAW 0x30d0u
#define TL_LANES 0x30d8u
#define TL_LANE_H 0x30dcu
#define V_CHILDEVENT 0x0813a9d5u
#define DISPATCH ((void (*)(uint8_t *, uint32_t, uint32_t, uint32_t))0x08120241u)  /* project_request_dispatch */
#define MAIN_ALIVE ((void (*)(void *))0x08105f05u)                              /* Watchdog::MainAlive */
#define NEW_PROJECT ((void (*)(uint8_t *, void *))0x081234a9u)                  /* Session::NewProjectIfAllowed */
#define CSTR ((const char *(*)(void *))0x0810562fu)                             /* FixedString::CStr */
#define PROJECT_DIR ((char *(*)(char *, void *, const char *))0x0811f6f5u)      /* project_dir_path */
#define F_OPEN ((int (*)(void *, const char *, unsigned))0x0811a785u)
#define F_READ ((int (*)(void *, void *, unsigned, unsigned *))0x0811aaa1u)
#define F_WRITE ((int (*)(void *, const void *, unsigned, unsigned *))0x0811ac41u)
#define F_CLOSE ((int (*)(void *))0x0811afb1u)
#define F_LSEEK ((int (*)(void *, uint32_t, uint32_t, uint32_t))0x0811afd1u)   /* f_lseek [read: bluebox map, cm4.carried];
                                                    offset passed in r1 and in r2:r3, so a 32- or 64-bit offset both work */
#define F_UNLINK ((int (*)(const char *))0x0811b67bu)
#define F_RENAME ((int (*)(const char *, const char *))0x0811b8b7u)
#define F_MKDIR ((int (*)(const char *))0x0811b747u)                           /* f_mkdir (SDMgr::MkDir calls it) */
#define F_OPENDIR ((int (*)(void *, const char *))0x0811b331u)                  /* f_opendir (f_findfirst calls it) */
#define F_READDIR ((int (*)(void *, void *))0x0811b3dbu)                        /* f_readdir (f_findnext calls it) */
#define F_CLOSEDIR ((int (*)(void *))0x0811b3c7u)
#define FNO_ATTRIB 12u             /* FILINFO: attributes; long name at +0x1A (f_findnext reads it there) */
#define FNO_NAME 0x1au
#define AM_DIR 0x10u
#define FA_READ 0x01u
#define FA_WRITE 0x02u
#define FA_CREATE_NEW 0x04u
#define FA_CREATE_ALWAYS 0x08u
#define FR_DISK_ERR 1
#define FR_INVALID_OBJECT 9   /* the card was mounted again since the file was opened */
#define FR_NO_FILE 4
#define FR_NO_PATH 5
#define FR_EXIST 8
/* Keyboard: the stock name entry (UINameEntry, app + 0x1D120, built in the app set-up at 0x08135140). The projects
 * page opens it for Rename by setting its text and posting event 0xD0 up the view tree; when it is shown again it
 * asks GetText, which says whether a name was entered (read: 0x0813E92C, 0x0813ED4E). */
#define NE_SET_TEXT ((void (*)(uint8_t *, const char *))0x08140c7du)            /* UINameEntry::SetText */
#define NE_GET_TEXT ((int (*)(uint8_t *, char *))0x0814112du)                   /* UINameEntry::GetText */
#define POST_UP ((void (*)(uint8_t *, void *))0x0813aae5u)                       /* UIView::PostEventUp */
#define EV_KEYBOARD 0xd0u
#define EV_SENDER 0x08148d20u      /* the word stock puts at +4 of the event */
#define NE_IN_APP 0x1d120u
/* Projects page (app + 0x28D60): its File menu is a UIButtonGroup filled by AddButton; Pack (0x22) and Clean
 * (0x23) have handlers in its event handler but no button (facts 2026-11-19). Stock Clean only saves; stock Pack
 * shows "Packing 0%" and waits for a card request that has no handler. */
#define PROJ_IN_APP 0x28d60u
#define ADD_BUTTON ((void (*)(uint8_t *, const char *, unsigned, unsigned))0x0813e461u)
#define SET_ENABLED ((void (*)(uint8_t *, unsigned, unsigned))0x0813e42du)      /* UIButtonGroup::SetEnabledByTag */
#define GROUP_PER_COLUMN 0x1308u   /* buttons per column (stock 4: a fifth starts a second, off the screen's left) */
#define PROJ_MENU 0x6e8u
#define PROJ_SEL 0x614u            /* the highlighted row of the project list (FileList at 0x300176B4) */
#define PROJ_LIST ((void *)0x300176b4u)
#define PROJ_EVENT ((int (*)(uint8_t *, uint16_t *))0x0813e791u)                 /* UIProjectsPage::OnChildEvent */
#define PROJ_BROADCAST ((void (*)(uint8_t *, uint16_t *))0x0813ecb9u)            /* UIProjectsPage::OnBroadcast */
#define PROG_SET ((void (*)(uint8_t *, unsigned))0x0813f609u)                    /* UIProgressDialog::SetPercent */
#define PROJ_DIALOG 0x1f54u
#define REQUEST_SAVE ((void (*)(uint8_t *, uint8_t *, unsigned))0x0811ec55u)   /* PresetMgr::RequestSave */
#define BTN_DELETE 0x1cu
#define BTN_PACK 0x22u
#define BTN_CLEAN 0x23u
#define EV_PACK_PCT 0x147u
#define EV_PACK_DONE 0x148u
#define CUR_PROJECT ((int (*)(uint8_t *, char *))0x0811ea6fu)    /* PresetMgr::GetCurrentName: 1 when one is loaded */
/* Clean: stock's OK on "Del unused WAVs?" saves the current project, then queues request 0x24 with its name, which
 * the card task's dispatcher has no case for (read: Session::IsCurrentPreset 0x08122a78, PresetMgr::Request24
 * 0x0811F334). Pads view serves it: pads_dispatch cleans that project's folder after the save. */
#define REQ_CLEAN 0x24u
/* Stock knob face (UIKnob::Draw, read: 0x081287C4): a 28 x 24 one-bit picture, 4 bytes a row, drawn white
 * through the knob pixel call (Cobalt's theme_knob_pixel colours it); a pointer from 4 to 14 px from the centre,
 * angle (1 - value) x 3 pi / 2 - pi / 4, through the knob line call (theme_knob_line). */
#define KNOB_BITMAP ((const uint8_t *)0x0814baacu)
#define COSF ((float (*)(float))0x08142dc1u)
#define SINF ((float (*)(float))0x08143315u)
extern void theme_knob_pixel(uint8_t *surface, unsigned x, unsigned y, unsigned index);   /* Cobalt cm4 (defsym) */
extern void theme_knob_line(const int *a, const int *b, unsigned index, uint8_t *surface);
#define PRESET_MGR ((uint8_t *)0x30017388u)
#define PM_READ_INDEX 0x120u       /* request ring read index */
#define PM_CODE 0x14u              /* request being served: code */
#define PM_NAME 0x18u              /* request being served: first string (project name) */
#define REQ_SAVE 0x1fu
#define REQ_SAVE_AS 0x20u
#define REQ_LOAD 0x22u
#define LOAD_SETTLE_MS 1500u
#define PAD_OPEN_MS 15000u         /* unit 2026-11-18: with 12 takes opening, 3 s failed every pad on a real card */
#define SESSION ((uint8_t *)0x30017798u)
#define STREAMER ((void *)0x3000abe8u)
/* Stock's card driver counts its errors since start-up (new in 1.5.5) [read: SD_read 0x08104D2C, SD_write 0x08104E74,
 * HAL_SD_ErrorCallback 0x081052F0]. Word numbers: */
#define SD_STATS ((const volatile uint32_t *)0x30009ed4u)
enum { SDS_RFAIL = 4, SDS_WFAIL, SDS_NOTREADY, SDS_NOANSWER, SDS_HAL = 9, SDS_CRC, SDS_TIMEOUT, SDS_OVERRUN, SDS_UNDERRUN,
       SDS_RETRY = 34 };
/* Stock's "the last transfer failed" mark: while set, its card driver gives a transfer one try, not two, and does not
 * stop the one that hangs [read: SD_read]. Cleared before we try a failed job again. */
#define SD_LAST_FAILED (*(volatile uint32_t *)0x30009ed0u)
/* Stock's transfer buffer, 128 KB of internal memory, where all its own card transfers land [read: PcmStreamer's
 * constructor, ReadBlock, WriteBlock: filled and emptied inside one call]. Card task only, and only inside one pass. Ours
 * went to and from external memory, which the screen and both processors share: the card controller holds 64 bytes, has
 * no flow control switched on, and 1.5.5 runs the card four times as fast as 1.5.2, so a wait for that memory can
 * lose data and fail the transfer (inferred, 2026-12-18). On a 32-byte boundary. */
#define CARD_BUF ((char *)((*(const uint32_t *)((const uint8_t *)STREAMER + 8) + 31u) & ~31u))
/* Watchdog::PcmAlive: the card task is at work. Called between the tries of a bounded number of card calls: each can
 * take 10 s on a card that does not answer, and the unit restarts after 15. */
#define WATCHDOG_OBJ ((void *)0x3000a90cu)   /* [read: SDMgr::ProbeRoot] */
#define CARD_ALIVE() ((void (*)(void *))0x08105f0bu)(WATCHDOG_OBJ)
/* A play stream whose card file refuses every read: its file object keeps the error of one failed read (FatFs), or the
 * card was mounted again since it was opened. Stock plays silence from then on. 88 bytes a stream in the streamer, the
 * file object's address at +20 [read: PcmStreamer::ReadBlock, WaveFileFF::PullSamples, f_read 0x0811AAA0, validate]. */
static int stream_dead(unsigned sid) {
    uint16_t slot = SC_SLOT_OF((void *)0x30044270u, sid);
    if (slot >= 64u) return 0;
    const uint8_t *f = *(const uint8_t *const *)((const uint8_t *)STREAMER + slot * 88u + 20u);
    if (!f) return 0;
    const uint8_t *vol = *(const uint8_t *const *)f;          /* 0: not open */
    return vol && (f[49] || *(const uint16_t *)(f + 4) != *(const uint16_t *)(vol + 6));
}
#define CACHE ((volatile uint8_t *)0x30044270u)
#define SC_DESC(k) (CACHE + 4u + (uint32_t)(k) * 0x18u)   /* cache block descriptors (StreamCache::Block) */
#define MBOX_HOLDER (*(volatile uint32_t *)0x3000a930u)
#define FILE_LIST ((void *)0x30017674u)                                         /* PresetMgr scan result */
#define PUNCH_IN_APP 0x126000u                                                  /* Edit page: app + 0x126000 */
#define ROOT_IN_APP 0x280u
#define STATE_TAKES 0x1au
#define STATE_EDIT 0x1du
#define TAKES_VT 0x0814bbe8u        /* UITakesPage method table + 8 (an object's first word; measured: emulator) */
#define EV_KNOB 0x32u
#define EV_SCAN_DONE 0x69u
#define EV_HIDDEN 0xd3u
#define EV_SHOWN 0xd4u
#define GPIO_A 0x0cu
#define GPIO_B 0x07u               /* B press (button table, measured: emulator; hold is 8) */
#define KEY_REC 0xf4u              /* front panel press codes (button table, measured: emulator) */
#define KEY_STOP 0xf6u
#define TRACK_NAME(t) ((const volatile char *)(SESSION + 0xc16u + (uint32_t)(t) * 0x30u))   /* 16 bytes */
/* Colours: indices into the stock 33-entry table. */
#define C_PANEL 1u                 /* R86 G86 B90: stock bars and rows; the blackbox pad grey (spec) */
#define C_BG 2u
#define C_TEXT 3u
#define C_ACCENT 4u
#define C_GREY 9u
#define C_WHITE 15u
#define C_DARK 25u
#define C_BLUE 5u                  /* R9 G215 B245, the blackbox position colour */
#define C_RED 6u
#define C_BLACK 14u

enum { V_GRID, V_BROWSE, V_SETTINGS, V_LOADREC, V_FILE_UNUSED, V_PICK, V_WAVE };   /* numbers read by the tests;
                                                    V_WAVE: the Waveform screen (phase 4) */
/* 2c: what the keyboard and the confirmation box are open for; the file action running; card job kinds. */
enum { KB_NONE, KB_SAVEAS, KB_RENAME, KB_NEWDIR, KB_FRENAME };
#define FN2 __attribute__((noinline, section(".cave2")))   /* 7a: the second code block (pads4.ld) */
#define FN3 __attribute__((noinline, section(".cave3")))   /* the third: MIDI control, card errors, the CPU log (pads4.ld) */
enum { CF_NONE, CF_DELETE, CF_OVERWRITE, CF_TRIM, CF_SAVE, CF_NORM, CF_FDELETE };
enum { ACT_NONE, ACT_SAVEAS, ACT_RENAME, ACT_DELETE, ACT_TOSAMPLES, ACT_PACK, ACT_TRIM, ACT_SAVE, ACT_NORM, ACT_NEWDIR, ACT_FRENAME, ACT_FDELETE, ACT_PASTE, ACT_FCOUNT };   /* read by the tests */
enum { OP_COPY = 1, OP_RENAME, OP_DELETE, OP_MKDIR, OP_TRIM, OP_RMTREE, OP_CPTREE, OP_NEWDIR, OP_COUNT };
#define J_OVERWRITE 1u             /* copy: replace a file of that name */
#define J_UNIQUE 2u                /* copy: a name taken gets -2, -3 ... before its extension */
#define J_KEEP 4u                  /* Trim job: write the new file and keep the source (Save As of the pad's file) */
#define ACT_CLOSE_MS 3000u         /* pads using the file must have closed by then, or the action is dropped */
#define PK_PIECE_BYTES 4096u      /* pads_wave_m4.h PK_PIECE */
#define PV_FILE_MAX 5760u          /* header + 16 lines of up to 300 bytes, each with an X line of up to 52 (phase 4-5) */
/* Settings, blackbox names, on the blackbox's parameter pages (design note "Pads view - workflow design", Setting
 * names). Level stays 0-100 % until the blackbox dB range is built with its level test. */
enum { S_LEVEL, S_LAUNCH, S_TRACK, S_LOOP, S_QUANT, S_RECMON, S_EXCL, S_FADEIN, S_FADEOUT, S_START, S_LEN, S_BEATS, S_SYNC,
       S_COUNT };
enum { P_MAIN, P_POS, P_CONF, P_COUNT };          /* blackbox order (spec): Main, Pos, (LFO, Gran,) Conf */
#define PAGE_ROWS 6u                /* Pos has 6 (phase 5); the list scrolls past 4, as the blackbox's */
static const uint8_t page_rows[P_COUNT][PAGE_ROWS] = {   /* Conf: Rec Mon too, so a recorded pad's track input can
                                                            be heard over it (ours; 2026-11-30) */
    {S_LEVEL, S_COUNT, S_COUNT, S_COUNT, S_COUNT, S_COUNT},
    {S_LOOP, S_BEATS, S_QUANT, S_SYNC, S_START, S_LEN},    /* Pos: the blackbox Clip order Loop Mode, Beat Count, Quant
                                                              Size, Sync (phase 5), then Start and Length, as the blackbox
                                                              Sample Pos page orders them after its loop rows (phase 4) */
    {S_LAUNCH, S_TRACK, S_EXCL, S_RECMON, S_COUNT, S_COUNT},                 /* Excl Group after the track, as the blackbox's after Output
                                                              and Pan (spec, Pads and pad modes) */
};
enum { M_TOGGLE, M_TRIGGER, M_GATE, M_COUNT };   /* stored values (pads.txt); shown in the blackbox order */
static const uint8_t mode_order[M_COUNT] = {M_TRIGGER, M_GATE, M_TOGGLE};
/* Knob numbers in the knob event, as the blackbox numbers its 2 x 2 block (spec, Physical knobs): 0 top-left,
 * 1 bottom-left, 2 top-right, 3 bottom-right. That the bluebox numbers the same way is inferred (the knob-page code
 * is shared); checked on the unit. Pads screen: 0 across, 1 down, 2 level (2026-11-19; blackbox: across
 * too), 3 the side panel. Lists: top knobs the row, bottom knobs the value. Main: the knob in that place. */
enum { K_TL = 0, K_BL = 1, K_TR = 2, K_BR = 3 };
enum { CB_CUT, CB_COPY, CB_PASTE, CB_CLEAR, CB_COUNT };

struct pv_pad4 {
    char path[256];
    char name[24];
    uint8_t state;          /* 0 empty, 1 opening, 2 loaded */
    uint8_t track, loop, dbl, level_old, serial, playing;   /* level_old: the 0-100 % of pads.txt 1-2 */
    uint8_t failed;         /* 1: did not open in time; 2: its file is not on the card */
    uint8_t mode, quant;    /* launch mode (M_*), quantize (index, pads_shared.h) */
    int16_t db10;           /* level, tenths of a dB, -600 to +60 (2026-11-19) */
    uint32_t since;         /* tick when the open was queued */
};
/* Card-streaming test. Tap the readout column of the grid to start (and again to stop early). With the takes
 * playing (it waits until track reads advance), it runs steps of step_ms each: takes alone, then 1, 2, 4, 8, 16
 * loaded pads alongside (grid order; pads already playing go on), then one pad at double speed alone. Then it
 * waits up to recwait_ms for a recording and counts one more step while it records, with the largest pad count
 * that had no dropout, at most T_REC_PADS_MAX. Dropouts per step are counted in memory; the card task writes the
 * log into the loaded project's folder (padtest-<n>.txt, a new n per run) after every step, so a stall or a
 * restart keeps the steps already counted. Guards (review 2026-11-18 streamtest): two taps within 3 s start it;
 * it never starts while recording; a recording that begins during steps 0-6 stops the test and its pads at once;
 * no log is written while recording. The audio side also stops a pad whose play message stopped coming. */
#define T_STEPS 7u
#define T_REC_STEP 7u
#define T_LOG_MAX 3072u
#define T_REC_PADS_MAX 4u      /* emulator: 16 pads + 12 takes + a recording starve the screen task */
/* Record-cycle test (6q, Pads view Roadmap 2: the 30-minute card test on the unit; ours). Set up the recording to
 * repeat (pads armed with ARM, tracks armed in MIXER, loops playing) with the transport running; then two taps
 * within 3 s on the empty part of the ARM panel (below ARM) start it, and two more stop it. It presses REC as the
 * front panel does, records for C_REC_MS, presses REC again (pads end at their next Rec Quant point), waits until
 * nothing records, then C_GAP_MS, re-arms the pads that were armed at the start (a loaded pad: New Rec) and repeats,
 * C_CYCLES times. After each cycle it writes padtest-<n>.txt in the project folder: per cycle the card overload
 * episodes, pad and take dropouts, most streams and card channels, whether anything recorded; the overload count
 * since power-on. STOP or the transport stopping ends it. */
#define C_CYCLES 10u
#define C_REC_MS 8000u
#define C_GAP_MS 5000u        /* 6t: the log is written 3 s into it, with nothing recording */
#define C_END_MS 20000u        /* waiting for the recordings to end longer than this: stop the test */
enum { CY_IDLE, CY_REC, CY_END, CY_GAP, CY_DONE };
enum { T_IDLE, T_WAIT_PLAY, T_RUN, T_WAIT_REC, T_REC, T_DONE };
struct pv_tres {
    uint32_t pads, want, dbl, ms, blocks, reads, tg, tg_settle, pg, pg_settle, streams_max, heard;
    uint32_t expect;        /* pads that can be heard (review pads-p2 I-2): all asked, less one stopped by a later pad
                               of its Excl Group (6f) */
    uint32_t ch_max;        /* most card channels in use after the settle time (takes and pads) */
    uint16_t pgap[16];
};
struct pv_test {
    uint32_t state, step, t0, settled, last_poll, reads_poll, last_secs;
    uint32_t step_ms, settle_ms, recwait_ms;          /* set at construction; the emulator test shortens them */
    uint32_t want, tg0, pg0tot, reads0, seq0, tg_s, pg_s, heard, streams_max;
    uint32_t pg0[16];
    uint32_t nres, best, aborted, log_want;
    struct pv_tres res[T_STEPS + 1u];
    uint32_t run;                                     /* screen task: one per test run */
    volatile uint32_t log_req;                        /* screen task: raised after log_buf is complete */
    uint32_t log_len;
    char log_buf[T_LOG_MAX] __attribute__((aligned(8)));   /* written to the card: aligned, as write_buf */
    volatile uint32_t log_done;                       /* card task: the log_req last written */
    volatile int32_t log_err;                         /* card task: 0, or the failing file call's result */
    uint32_t log_run, log_n;                          /* card task: run and file number in use */
    char ldir[256];                                   /* card task: the loaded project's folder */
    char lpath[256];                                  /* card task: the log file */
    uint32_t arm_until;                               /* screen task: a first tap arms the start for 3 s */
    uint32_t rec_abort;                               /* stopped because a recording began during steps 0-6 */
    uint32_t rec_end;                                 /* screen task: tick the last recording ended (m-2) */
    uint32_t ch_max, best_ch;                         /* channels: this step's most; the best clean step's */
};

struct pv_ui {
    uint8_t view[0x34];    /* UIView; first, so the object is the view */
    uint8_t *root;
    uint32_t shown, dirty, mode, sel, row;
    uint32_t list_count, list_top, scanning, last_send, last_seen_seq, last_draw;
    uint32_t playing, gaps, track_gaps, streams;
    char folder[256];
    char tmp[256];
    struct pv_pad4 pad[PV_PADS];
    uint32_t recording;     /* the transport records (from the audio side) */
    const char *note;       /* unused since the message box (kept: test offsets) */
    uint32_t note_until;
    /* Project file (pads.txt in the project folder). The screen task builds the text into the buffer that is
     * not published, then publishes it; the card task copies the published one when the project is saved. */
    uint32_t save_dirty, save_pub, save_len[2];
    char save_buf[2][PV_FILE_MAX];
    /* The card task reads pads.txt at a project load into load_buf, then raises load_seq; the screen task
     * applies it once the project's takes have had time to open (their slots count against pads). */
    volatile uint32_t load_seq, load_tick;
    uint32_t applied_seq, load_len;
    char load_buf[PV_FILE_MAX] __attribute__((aligned(8)));   /* card reads land here: aligned, as write_buf */
    uint8_t fil[1024] __attribute__((aligned(8)));   /* FatFs file object, card task only */
    char cpath[256];                                 /* card task only */
    uint32_t saves, loads;                           /* counts, for the tests */
    uint32_t reset_seq;                              /* load_seq whose old pads were emptied */
    uint32_t load_bad;                               /* card task: pads.txt exists but could not be read */
    char parse_buf[PV_FILE_MAX + 1];                 /* screen task: a copy of load_buf being parsed */
    char write_buf[PV_FILE_MAX] __attribute__((aligned(8)));   /* card task: the text being written (review M-3);
                                                        also copies and Clean. Aligned: FatFs hands whole 512-byte
                                                        blocks to the card straight from this buffer, and on the unit
                                                        a block from an odd address landed shifted by one byte
                                                        (measured: unit 2026-11-19, pads.txt; the emulator copies
                                                        exactly and cannot show it) */
    char tpath[256];                                 /* card task: pads.tmp */
    struct pv_test t;                                /* card-streaming test (Roadmap 4.1) */
    /* Phase 2 */
    uint32_t rec_target;                             /* unused since 2b (the page decides REC); kept: test offsets */
    uint32_t cmd_serial, cmd_value;                  /* last command to the audio side, resent once a second */
    int32_t knob_acc;                                /* knob turn not yet a step */
    uint32_t flash_pad, flash_until;                 /* a refused pad flashes */
    char banner[48];                                 /* the message box's text (every message, every page) */
    uint32_t banner_until;                           /* GetTick ms it closes; 0 none */
    uint32_t gate_pad;                               /* pad held down in Gate mode, or PV_PADS */
    volatile uint32_t load_missing;                  /* card task: pads of the loaded file whose file is absent */
    volatile uint32_t save_skips;                    /* card task: saves skipped (pads.txt unreadable, M-4) */
    uint32_t save_skips_seen;
    uint8_t pstate[PV_PADS];                         /* pad states last drawn */
    uint16_t ppos[PV_PADS];                          /* positions last drawn */
    uint32_t pads_seen, used_seen, flags_seen;
    /* Edit page */
    uint8_t recv[0x34];                              /* the Arrangement column on the Edit page (a UIView of ours) */
    uint8_t *punch;                                  /* the Edit page */
    uint32_t rec_shown, tl_pads;                    /* last drawn: Arrangement waiting; pads bits on the timeline */
    uint32_t boot;                                   /* this start's count (PV_MSG_BOOT), resent once a second */
    uint32_t rec_skip;                               /* the key code just consumed here (REC, B): skip its
                                                        transport command; 0 for none */
    /* Workflow (Roadmap 2b) */
    uint32_t page;                                   /* parameter page shown (P_*) */
    uint32_t panel;                                  /* right edge: 0 level bar, 1 clipboard, 2 ARM (ours) */
    uint32_t back;                                   /* view to return to from the pad picker and the browser */
    int32_t knob_accs[4];                            /* turn not yet a step, per knob number */
    struct {
        char path[256];
        char name[24];
        uint8_t has, track, loop, level_old, mode, quant;
        int16_t db10;
    } clip;                                          /* the clipboard: one pad's file and settings */
    uint32_t bsel;                                   /* browser: selected row */
    uint32_t menu;                                   /* browser: the File menu is open */
    char want[24];                                   /* browser: the file to select when the scan arrives */
    uint32_t khalf, kfocus;                          /* Main knob page: half with the pink frame; knob changed last */
    uint32_t cb_lit, cb_until;                       /* clipboard button touched; cb_until: 1 while the finger is on
                                                        it (blue while touched, as the blackbox; 2026-12-01) */
    uint32_t drag_on, drag_y0;                       /* level bar: a drag runs; where it began */
    int32_t drag_db0;                                /* level when it began */
    uint32_t clip_until[PV_PADS];                    /* clip light lit until (ms) */
    uint32_t popup;                                  /* unused (the pad-mode popup was removed) */
    uint32_t trig_lit;                               /* the trigger button is held */
    /* 2c: file and project actions (design note "Pads view - workflow design", File and project actions) */
    char last_load[256];                             /* the last folder browsed (loaded from or not; 2026-11-19) */
    uint32_t kb;                                     /* the keyboard is open for: KB_* */
    char kb_src[256];                                /* the file it acts on */
    uint32_t confirm;                                /* the confirmation box is open for: CF_* */
    char confirm_text[24];
    uint32_t act, act_state, act_mask, act_since, act_err;   /* the file action running (ACT_*), its state */
    char act_src[256], act_dst[256];
    uint32_t pack_i, pack_total, pack_done;          /* Pack: next pad to look at; pads to copy; copied */
    uint8_t *pack_page;                              /* Pack: the projects page that asked */
    char pack_dir[256];                              /* Pack: the project's Samples folder */
    struct {                                         /* one card job: the screen task fills it and raises req;
                                                        the card task does it and sets done = req */
        volatile uint32_t req, done;
        uint32_t op, flags;
        char src[256], dst[256];                     /* dst: the name used, after J_UNIQUE */
        volatile int32_t err;
        volatile uint32_t bytes;
    } job;
    uint32_t job_phase;                              /* card task: 1 while a copy is open; Trim 3, 4: the new file
                                                        takes the old one's place */
    uint8_t fil_s[1024] __attribute__((aligned(8))); /* card task: copy source and destination (kept open over */
    uint8_t fil_d[1024] __attribute__((aligned(8))); /* passes; u->fil is the project save's) */
    uint8_t dir[128] __attribute__((aligned(8)));    /* card task: FatFs DIR, FILINFO (Clean) */
    uint8_t fno[296] __attribute__((aligned(8)));
    char cdir[256], apath[256], cfile[256], wpath[256];   /* card task: Clean paths */
    char subs[8][64];                                /* card task: Clean, the project's sub-folders */
    char dels[32][64];                               /* card task: Clean, names to delete in this batch */
    uint32_t samples_made;                               /* card task: the Samples folder exists */
    volatile uint32_t clean_seq, clean_count;        /* card task: Clean results */
    volatile int32_t clean_err;
    uint32_t clean_seen;
    uint32_t kb_seen;                                /* the keyboard page has been shown for this kb */
    /* Phase 3: recording into pads (design note "Pads view - recording design"). */
    struct pv_rec4 {
        uint8_t len, quant, toplay, mon;             /* settings: Length index (0 Custom), Rec Quant index, RecToPlay,
                                                        Rec Mon (REC_MON_*) */
        volatile uint8_t phase;                      /* RP_*: written by the screen task, then the card task */
        uint8_t serial, action, stereo;              /* the arm's serial; the action resent once a second */
        uint8_t play_after, complete, orphan, spare; /* RecToPlay: start the pad once its file is open; complete:
                                                        "Recording complete" shows; orphan: its project was left,
                                                        so it ends and loads into no pad (review I2) */
        uint32_t since;                              /* ms the phase began */
        char path[112];                              /* the file it records */
    } rec[PV_PADS];
    uint8_t rec_serial;                              /* last arm serial given (never 0) */
    volatile uint32_t rec_req;                       /* screen -> card task: name and open the pads in RP_NAMING */
    uint32_t lrow;                                   /* Load and Record: the selected settings row */
    uint32_t focus_sent, complete_until;             /* PV_MSG_FOCUS last sent; the grid's "Recording complete" */
    uint32_t lr_sent;                                /* PV_MSG_LR last sent (stage 3, Rec Mon) */
    uint32_t save_set[4];                            /* Save, Trim, Normalize: the pad's settings to write into the
                                                        file (set_snap); was spare_mem, unused since 6o */
    uint8_t redo[PV_PADS];                           /* 1: the pad's dead stream was opened again, not open yet (was
                                                        spare_mem2) */
    uint8_t wbuf[1536] __attribute__((aligned(32))); /* card task: a file's first 512 bytes; Trim's header */
    const char *msg1, *msg2;                         /* unused since the message box (kept: test offsets) */
    char msgbuf[48];
    uint32_t msg_since, to_edit;                     /* msg_since: asked at (0 none); to_edit: unused since Copy to
                                                        arrangement was removed (6n; kept: test offsets) */
    char col_note[16];                               /* unused since the message box (kept: test offsets) */
    uint32_t col_until, col_lit;
    uint32_t metro_forced, metro_sent;               /* stage 7b: the metronome told to click as Play; when */
    uint32_t bar_next;                               /* next publication of the stream bar's count */
    uint8_t cuts_seen, spare_c[3];                   /* culling: the cut count last reported */
    /* A recording's start held in stream-cache blocks (PV_MSG_HOLD). hold_n: blocks per channel taken (card task);
     * hold_ready: taken, not yet sent to the audio side; hold_free: the screen task asks the card task to free. */
    uint16_t hold_idx[PV_PADS][2 * PV_HOLD_BLOCKS];
    volatile uint8_t hold_n[PV_PADS], hold_ready[PV_PADS], hold_free[PV_PADS], hold_ch[PV_PADS];
    volatile uint8_t fmt_req[PV_PADS], fmt_res[PV_PADS];   /* file format check: screen asks (1), the card task
                                                        answers (2 good, 3 refused) */
    volatile uint32_t resend_i;                      /* CPU performance (2026-12-08): the resend's next step, 0
                                                        none; was spare_mem3, unused since 6o (offsets kept) */
    uint32_t box_shown, box_nudge;                   /* the message box: drawn last frame; last redraw request */
    uint16_t lvl_seen, arm;                          /* Load and Record: the input meter values last drawn; arm: the
                                                        pads armed on the grid (arm model, Roadmap 4), one bit each */
    uint32_t to_pads;                                /* EDIT from another page: stock's next Edit page select shows
                                                        the Pads page instead (tick asked; 0 none) */
    uint8_t excl[PV_PADS];                           /* Excl Group per pad: 0 Excl X, 1-4 Excl A-D (2026-11-30) */
    uint8_t clip_excl, stby, arm_lit, qload;         /* the clipboard's Excl Group; stby: stock's record standby is on
                                                        (6m: ours, set when REC passed to it while stopped); arm_lit:
                                                        ARM touched (red); qload (7d, Quick Load): QL_ON the browser
                                                        was opened by LOAD, QL_LIT LOAD touched (blue) */
    /* Phase 4 (design note "Pads view - phase 4 design", approved 2026-11-27) */
    struct pv_ext4 {
        uint32_t start, len;                         /* Start, Length (0: to the end of the file) */
        uint16_t fin, fout;                          /* Fade In, Fade Out (0-1000) */
        uint8_t sync, beats_len;                     /* phase 5: Sync (PV_SYNC_*); beats_len: Beat Count to be set from the
                                                        recorded file's length once it opens */
        uint16_t beats;                              /* Beat Count, 0 Auto */
    } ext[PV_PADS];
    struct pv_ext4 clip_ext;                         /* the clipboard's */
    uint32_t ext_rr;                                 /* the resend: the next pad's phase 4 settings */
    uint32_t wback;                                  /* Waveform was opened from: V_GRID or V_SETTINGS */
    uint32_t wpad;                                   /* the pad the detail view is set for; PV_PADS none */
    float wspp, wx0;                                 /* detail view: samples per pixel (1-4,096); frame at x 0 */
    uint32_t wfollow;                                /* the view follows the playhead */
    uint32_t whold;                                  /* screen updates left that the view holds still after a touch */
    struct { int32_t id, x, y, on; } wt[2];          /* touches on the detail view (stock passes each one's id) */
    float wx0_t, wspp_t;                             /* at the touch: the view's left frame, its zoom */
    int32_t wpx0, wpd0, wmid0;                       /* at the touch: x; pinch: finger distance and midpoint */
    uint32_t wdrag;                                  /* 1: a drag of more than 8 px runs; 2: a pinch */
    float wvel;                                      /* after a drag: px per screen update, slowing */
    int32_t wlastx;                                  /* the last drag x */
    uint32_t wframe_seen, wlen;                      /* playhead and file length last drawn */
    uint32_t trim_s, trim_n;                         /* Trim: the frames kept (screen task, before the job) */
    uint32_t tskip, tcopy;                           /* card task, Trim: bytes still to pass over; to copy */
    uint32_t tacid, tbytes;                          /* Trim and Save: the Beat Count to write (ACID chunk), 0 none; the
                                                        data's bytes (card task) */
    volatile uint16_t fmt_own[PV_PADS];              /* 1: the user loaded this file, so the settings stored in it apply
                                                        (2026-12-17); 0: a project, a paste, a rename ... */
    /* The Waveform picture's summary (pads_wave_m4.h; PV_WAVE_SUMMARY) */
    uint8_t *pk;                                     /* PK_BYTES, taken at the first Waveform screen; 0 none */
    volatile uint32_t pk_bin, pk_bins, pk_fill;      /* frames a bin; bins in the file; bins done (card task) */
    volatile uint32_t pk_req, pk_ack;                /* screen asks for a file (serial); card task took it */
    uint32_t pk_pad, pk_seen, pk_drawn;              /* screen: the pad it is for; fill last drawn, when */
    char pk_path[256];
    uint32_t pk_open, pk_left, pk_ch, pk_bps, pk_n, pk_max;   /* card task: the file open; bytes left; format; bin */
    int32_t pk_hi, pk_lo;                            /* card task: the bin's highest and lowest sample (5n) */
    uint32_t pk_doff, pk_frames;                     /* card task: the data chunk's offset in the file; its frames */
    uint8_t pk_carry[8]; uint32_t pk_cn;             /* card task: a frame split between two pieces (5l) */
    /* 5j-5k: the detail view's tiles when zoomed in (pads_wave_m4.h, W_TILES), as the blackbox's: each holds 80
     * columns of one fixed stretch of the file at one zoom, computed from the stream cache on the screen task */
    struct wtile {
        uint32_t state;                              /* WT_FREE, WT_WAIT, WT_READY, WT_FAIL */
        int32_t k;                                   /* tile k: columns k x 80 ... k x 80 + 79 at this zoom */
        float spp;                                   /* its zoom */
        uint32_t serial, mean, used, n, at;          /* summary serial (the file); 1: min-max spans (under 16), 0: peaks; last
                                                        needed (screen update); valid columns; asked (update) */
        int8_t v[80];                                /* peak 0..255 as a byte; under 16 a pixel (5m): the column's highest
                                                        sample, -128..127 */
        int8_t lo[80];                               /* 5m, under 16 a pixel: the column's lowest sample */
    } wtl[12];
    uint32_t wupd, wask_upd;                         /* screen updates; the update of the last block asked for */
    int32_t wburst;                                  /* updates left that compute every waiting tile (after a pinch) */
    uint32_t wov, wov_id;                            /* the overview touched, and by which touch */
    uint32_t wpend; float wpspp, wpend_x0;           /* a pinch's zoom waiting for its tiles (blackbox: pending zoom) */
    uint32_t wlpad, wlastf;                          /* the pad and frame of the last playhead heard (shown while stopped) */
    uint8_t fil_p[1024] __attribute__((aligned(8)));          /* card task: FatFs file object for the summary */
    uint8_t pk_buf[PK_PIECE_BYTES] __attribute__((aligned(32)));   /* card task: a piece of the file */
    struct pv_cyc {                                  /* 6q: the record-cycle test (Pads view Roadmap 2; ours) */
        uint32_t state, cycle, t0, t1, arm0, ovl0, pg0, tg0, taps_until, aborted, log_want, start_tick;
        struct pv_cres { uint32_t ms, ovl, pg, tg, files_max, ch_max, rec_seen, pads_rec; } res[C_CYCLES];
        uint32_t nres, ncyc, rec_ms, gap_ms;       /* cycles to run (at most C_CYCLES), record time, gap */
    } cy;
    uint32_t tnorm, tscanned, tscan, tpeak, tso, tbits;   /* 6r, card task: Normalize; the peak scan done; bytes still
                                                        to scan; the largest sample magnitude; n2: the source's kept
                                                        part's first byte mod 8 (T_AL); bits */
    float tgain;                                     /* 6r: the gain Normalize applies (-1 dB peak / tpeak) */
    /* 7a (pads_browse_m4.h): the file clipboard; preview; the keyboard's ^; the card task's folder jobs */
    char fc_path[256]; uint32_t fc_dir;              /* Copy: the file or folder; 1 a folder */
    uint32_t pr_on, pr_st, pr_key, pr_at, pr_since, pr_sent, pr_ms, pr_ser;   /* Play on; 0 idle, 1 opening, 2 playing */
    volatile uint32_t pr_freq, pr_fres;              /* format check: serial asked; result << 8 | serial (card task) */
    char pr_path[256];
    uint8_t *kl_kb; uint32_t kl_at, kl_lock;         /* ^ down since (0 up); CAPS locked */
    char ts[256], td[256];                           /* card task: the folder job's place in source and copy */
    uint32_t tbase, tphase, tdepth; uint16_t tidx[8]; int32_t terr;
    uint32_t tother;                                 /* 7c, card task: files in the folder that are not WAV */
    const uint8_t *kl_page;                          /* 7c: the page shown when ^ went down */
    /* CPU log (cpulog_shared.h; test builds, survey brief B1): card task only */
    uint32_t cl_on, cl_fail, cl_off, cl_secs, cl_lost;
    uint16_t cl_seq; int32_t cl_pos;
    char cl_path[256];
    char cl_line[256] __attribute__((aligned(8)));   /* written to the card: aligned, as write_buf */
    /* Settings read from one loaded file: the card task fills it, then sets full (pad + 1); the screen task applies it
     * and clears full. The card task reads no other file's settings while it is full. */
    struct pv_fset { volatile uint32_t full; uint32_t beats, has, w[4]; } fs;
    uint32_t saveas_set;                             /* Save As writes the pad's settings (saveas_prep), not a copy */
    uint32_t jtry, jwait, jmade;                     /* card task: the job's tries so far, when the last failed; 1: this
                                                        job made job.dst */
    uint32_t redo_n;                                 /* dead pad streams opened again since start-up (CPU log) */
};
static void fset_apply(struct pv_ui *u);
static void set_snap(struct pv_ui *u, int trim);
static int set_write(struct pv_ui *u);
static void wav_sets(struct pv_ui *u, const char *path);
static void saveas_prep(struct pv_ui *u, const char *src);
enum { RP_NONE, RP_NAMING, RP_OPENING, RP_ARMED };   /* a pad's recording, interface side */
enum { REC_MON_OFF = PV_MON_OFF, REC_MON_ON = PV_MON_ON, REC_MON_AUTO = PV_MON_AUTO };
/* Record settings (phase 3): the blackbox defaults for a new pad (recording design, approved 2026-11-25). */
static void rec_defaults(struct pv_rec4 *r) { r->len = 0; r->quant = PV_QUANT_DEFAULT; r->toplay = 1; r->mon = REC_MON_AUTO; }
/* Numbers before the path on a pads.txt pad line, by the file's version digit: 1 pad, track, loop, level; 2-3 also
 * mode, quantize; 4 also Length, Rec Quant, RecToPlay, Rec Mon. Both readers use it. */
static unsigned pads_nums(char ver) { return ver == '5' ? 11u : ver == '4' ? 10u : ver == '2' || ver == '3' ? 6u : 4u; }
static int rec_is_default(const struct pv_rec4 *r) {
    return !r->len && r->quant == PV_QUANT_DEFAULT && r->toplay == 1u && r->mon == REC_MON_AUTO;
}
static void rec_end(struct pv_ui *u, unsigned i, unsigned action);
static void rec_send(struct pv_ui *u, unsigned i);
static int rec_busy(struct pv_ui *u);
/* Phase 4: the Waveform screen (pads_wave_m4.h) and the settings it shares with the pages. */
static void wave_open(struct pv_ui *u, unsigned from);
static void folder_item(struct pv_ui *u, unsigned k);
static void folder_rename(struct pv_ui *u, const char *src, const char *dst);
static void folder_done(struct pv_ui *u, unsigned act, int err);
static void prev_stop(struct pv_ui *u);
static int prev_open(void);
static int prev_allowed(struct pv_ui *u);
static void prev_toggle(struct pv_ui *u);
static void prev_tick(struct pv_ui *u, uint32_t now);
static void kb_tick(struct pv_ui *u, uint32_t now);
static int dir_protected(const char *p);
static int in_projects_root(struct pv_ui *u);
static int hl_dir(struct pv_ui *u, char *b);
static uint32_t pads_under(struct pv_ui *u, const char *dir);
static void draw_wave(struct pv_ui *u, int *clip, void *surf);
static void wave_collect(struct pv_ui *u);
static void wave_press(struct pv_ui *u, int x, int y, unsigned id);
static void wave_drag(struct pv_ui *u, int x, int y, unsigned id);
static void wave_release(struct pv_ui *u, unsigned id);
static void wave_need(struct pv_ui *u, unsigned i);
static void wave_card(struct pv_ui *u);
static uint32_t eff_beats(struct pv_ui *u, unsigned i, uint32_t frames);
static uint32_t pad_frames(unsigned i);

/* Offsets the emulator test reads (our emulator bench). */
#include <stddef.h>
_Static_assert(offsetof(struct pv_ui, mode) == 0x40, "test offset");
_Static_assert(offsetof(struct pv_ui, folder) == 0x74, "test offset");
_Static_assert(offsetof(struct pv_ui, pad) == 0x274, "test offset");
_Static_assert(sizeof(struct pv_pad4) == 296 && offsetof(struct pv_pad4, state) == 280, "test offset");
_Static_assert(offsetof(struct pv_test, step_ms) == 28 && offsetof(struct pv_test, recwait_ms) == 36, "test offset");
const uint32_t pads_test_offset = offsetof(struct pv_ui, t);   /* read by the emulator test */
const uint32_t pads_p2_offset = offsetof(struct pv_ui, rec_target);   /* read by the emulator test */
const uint32_t pads_punch_offset = offsetof(struct pv_ui, punch);     /* read by the emulator test */
const uint32_t pads_fmt_req_offset = offsetof(struct pv_ui, fmt_req);   /* read by the emulator test (g_handover) */
const uint32_t pads_2b_offset = offsetof(struct pv_ui, page);         /* read by the emulator test */
const uint32_t pads_2c_offset = offsetof(struct pv_ui, last_load);    /* read by the emulator test */
const uint32_t pads_p3_offset = offsetof(struct pv_ui, rec);          /* read by the emulator test */
const uint32_t pads_excl_offset = offsetof(struct pv_ui, excl);       /* read by the emulator test */
const uint32_t pads_cy_offset = offsetof(struct pv_ui, cy);           /* 6q: read by the emulator test */
_Static_assert(offsetof(struct pv_cyc, ncyc) == 4 * 12 + 32 * C_CYCLES + 4, "test offset (f_cycles)");
const uint32_t pads_p4_ext_offset = offsetof(struct pv_ui, ext);      /* read by the emulator test (phase 4) */
const uint32_t pads_p4_wave_offset = offsetof(struct pv_ui, wpad);    /* read by the emulator test (phase 4) */
const uint32_t pads_5k_tile_offset = offsetof(struct pv_ui, wtl);   /* read by the emulator test (5k) */
const uint32_t pads_5k_tile_size = sizeof(((struct pv_ui *)0)->wtl[0]);
const uint32_t pads_p4_ext_size = sizeof(struct pv_ext4);          /* read by the emulator test (phase 5: 16) */
const uint32_t pads_p5_pk_offset = offsetof(struct pv_ui, pk);     /* read by the emulator test (the picture) */
const uint32_t pads_arm_offset = offsetof(struct pv_ui, arm);      /* read by the emulator test (arm model) */
const uint32_t pads_banner_offset = offsetof(struct pv_ui, banner); /* read by the emulator test (arm model) */
_Static_assert(sizeof(struct pv_rec4) == 128, "the emulator test reads rec[] in steps of 128");
_Static_assert(offsetof(struct pv_ui, kb) - offsetof(struct pv_ui, last_load) == 256 &&
               offsetof(struct pv_ui, confirm) - offsetof(struct pv_ui, last_load) == 516 &&
               offsetof(struct pv_ui, act) - offsetof(struct pv_ui, last_load) == 544, "test offset");
_Static_assert(offsetof(struct pv_ui, panel) - offsetof(struct pv_ui, page) == 4 &&
               offsetof(struct pv_ui, clip) - offsetof(struct pv_ui, page) == 28 &&
               offsetof(struct pv_ui, clip.has) - offsetof(struct pv_ui, clip) == 280 &&
               offsetof(struct pv_ui, bsel) - offsetof(struct pv_ui, page) == 316, "test offset");
_Static_assert(offsetof(struct pv_ui, banner) - offsetof(struct pv_ui, rec_target) == 24 &&
               offsetof(struct pv_ui, flash_pad) - offsetof(struct pv_ui, rec_target) == 16, "test offset");

static struct pv_ui *ui(void) {
    pv_backup_on();
    volatile struct pv_iface *f = PV_IFACE;
    return f->magic == PV_MAGIC ? (struct pv_ui *)f->ui : 0;
}

/* ------------------------------------------------------------------ small helpers */
static unsigned slen(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
static void scopy(char *d, const char *s, unsigned cap) {
    unsigned i = 0;
    for (; s[i] && i + 1 < cap; i++) d[i] = s[i];
    d[i] = 0;
}
static void sappend(char *d, const char *s, unsigned cap) {
    unsigned n = slen(d);
    if (n < cap) scopy(d + n, s, cap - n);
}
static char *fmt_u(char *p, unsigned v) {
    char b[12];
    int n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 11);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

/* Level: tenths of a dB, LV_MIN to LV_MAX. The audio side gets a linear gain in 2^-14 units (at most 2.0). */
#define LV_MIN (-600)
#define LV_MAX 60
static float exp2_approx(float x) {                  /* 2^x for x in about [-25, 2]; relative error below 1e-5 */
    int i = (int)x;
    if ((float)i > x) i--;                           /* floor */
    float f = x - (float)i;
    float p = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    while (i > 0) { p *= 2.0f; i--; }
    while (i < 0) { p *= 0.5f; i++; }
    return p;
}
static float log2_approx(float x) {                  /* log2 x for x > 0; error below 1e-4 */
    int e = 0;
    while (x >= 2.0f) { x *= 0.5f; e++; }
    while (x < 1.0f) { x *= 2.0f; e--; }
    float t = (x - 1.0f) / (x + 1.0f), t2 = t * t;   /* ln x = 2 atanh t */
    float ln = 2.0f * t * (1.0f + t2 * (0.3333333f + t2 * (0.2f + t2 * 0.1428571f)));
    return (float)e + ln * 1.4426950f;
}
static uint32_t db10_gain14(int db10) {
    if (db10 < LV_MIN) db10 = LV_MIN;
    if (db10 > LV_MAX) db10 = LV_MAX;
    float g = exp2_approx((float)db10 * (0.1f * 0.16609640f)) * 16384.0f;   /* 10^(dB/20) = 2^(dB x 0.1661) */
    uint32_t q = (uint32_t)(g + 0.5f);
    return q > 32768u ? 32768u : q;
}
static int pct_to_db10(unsigned pct) {               /* pads.txt 1-2 stored 0-100 % */
    if (!pct) return LV_MIN;
    if (pct >= 100u) return 0;
    int d = (int)(60.206f * log2_approx((float)pct * 0.01f) - 0.5f);   /* 20 log10 = 6.0206 log2, in tenths */
    return d < LV_MIN ? LV_MIN : d;
}

static void send(unsigned id, uint32_t value) {
    uint32_t mbox = MBOX_HOLDER;
    if (mbox) MBOX_SET(mbox, PV_NODE, id, (int)value);
}
static void send_ext(struct pv_ui *u, unsigned i) {        /* phase 4: Start, Length, the fades */
    struct pv_ext4 *x = &u->ext[i];
    send(PV_MSG_START, i | (x->start & 0x0fffffffu) << 4);
    send(PV_MSG_LEN, i | (x->len & 0x0fffffffu) << 4);
    send(PV_MSG_FADE, i | (uint32_t)(x->fin <= PV_FADE_MAX ? x->fin : PV_FADE_MAX) << 4 |
                      (uint32_t)(x->fout <= PV_FADE_MAX ? x->fout : PV_FADE_MAX) << 14);
    send(PV_MSG_SYNC, i | (uint32_t)(x->sync < PV_SYNCS ? x->sync : PV_SYNC_NONE) << 4 |
                      (uint32_t)(x->beats <= PV_BEATS_MAX ? x->beats : 0u) << 7);   /* phase 5 */
}
static void send_set0(struct pv_ui *u, unsigned i);
static void arm_set(struct pv_ui *u, unsigned i, int on);   /* arm model (Roadmap 4) */
#ifndef PV_CYCLE_TEST
#define PV_CYCLE_TEST 0                                    /* 7g: 1 builds the record-cycle test's touch trigger */
#endif
__attribute__((unused)) static void cy_tap(struct pv_ui *u);   /* 6q: the record-cycle test */
static void cy_tick(struct pv_ui *u, uint32_t now);
static int pad_armable(struct pv_ui *u, unsigned i);
static void send_set(struct pv_ui *u, unsigned i) { send_set0(u, i); send_ext(u, i); }
static void ext_defaults(struct pv_ui *u, unsigned i) {     /* a new pad: Start 0, Length the whole file, no fades */
    struct pv_ext4 *x = &u->ext[i];
    x->start = 0; x->len = 0; x->fin = 0; x->fout = 0;
    x->sync = PV_SYNC_16; x->beats = 0; x->beats_len = 0;      /* phase 5: a new pad Sync 1/16, Beat Count Auto */
}
static void send_set0(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    uint32_t track = p->state == 2 || u->rec[i].phase != RP_NONE || p->playing || ((u->arm >> i) & 1u) ? p->track
                                                                                                         : PV_TRACK_NONE;   /* a
                                       recording pad: its track records into it; an armed
                                       pad: its Rec Mon governs its track (arm model) */
    uint32_t q = p->quant < PV_QUANTS ? p->quant : PV_QUANT_DEFAULT;
    uint32_t mon = u->rec[i].mon < 3u ? u->rec[i].mon : PV_MON_AUTO;   /* REC_MON_* = PV_MON_* */
    send(PV_MSG_SET, i | track << 4 | (uint32_t)p->loop << 8 | (uint32_t)p->dbl << 9 | q << 10 | mon << 14 |
                     db10_gain14(p->db10) << 16);
    send(PV_MSG_EXCL, i | (uint32_t)(u->excl[i] <= PV_EXCL_MAX ? u->excl[i] : 0u) << 4);
}
static void send_play(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    send(PV_MSG_PLAY, i | (uint32_t)(p->playing ? 16u : 0u) | (uint32_t)p->serial << 8);
}


/* ------------------------------------------------------------------ takes (phase 3, stage 6) */
static unsigned take_channels(unsigned sid) {                /* a take's stream: its channels, 2 when not open */
    if (sid >= 512u) return 2u;
    uint16_t slot = SC_SLOT_OF(CACHE, sid);
    if (slot >= 64u) return 2u;
    unsigned n = *(volatile uint16_t *)(SC_SLOT(CACHE, slot) + SC_S_CHANNELS);
    return n >= 2u ? 2u : n ? 1u : 2u;
}
/* The most card channels track t's takes read from tick pos on (takes already over cost nothing): the stream
 * budget from the take list, so a take that starts later is counted now (Design, Stream budget). */
static unsigned take_cost(unsigned t, int32_t pos) {
    unsigned n = TAKE_COUNT(t), c = 0;
    volatile uint8_t *l = TAKE_LIST(t);
    if (!l || n > 255u) return 0;
    for (unsigned k = 0; k < n; k++) {
        unsigned a = (unsigned)l[6u * k] | (unsigned)l[6u * k + 1u] << 8, sid = (unsigned)l[6u * k + 2u] | (unsigned)l[6u * k + 3u] << 8;
        if (a >= ASSETS || !NODE_GET(ASSET_PARAMS(a), 0x16d)) continue;
        if (NODE_GET(ASSET_PARAMS(a), 0x167) <= pos) continue;
        unsigned ch = take_channels(sid);
        if (ch > c) c = ch;
    }
    return c;
}
static int track_has_takes(unsigned t) { return t < PV_TRACKS && TAKE_COUNT(t) != 0u; }
/* Messages (Codebase, Messages, 2026-11-29): every message, on every page, is one box over the page. Its
 * text is banner[] (47 characters at most); it shows for PV_BOX_MS from the call, then closes by itself; a new
 * message replaces the one showing. Nothing takes touches: the page under it stays usable. pads_flip draws it
 * into each frame just before the frame is shown, so it never enters the page's own drawing; pads_tick asks for
 * a redraw while it shows and once after, so it appears and goes away on a page that is not changing. Text:
 * a, then n and b when b is given (a number between two strings). */
#define PV_BOX_MS 2000u
static void banner(struct pv_ui *u, const char *a, unsigned n, const char *b) {
    char *q = u->banner;
    unsigned cap = sizeof u->banner;
    for (unsigned k = 0; a[k] && k + 1 < cap; k++) *q++ = a[k];
    *q = 0;
    if (b) {
        char num[12];
        char *e = num, d[12];
        int m = 0;
        do { d[m++] = (char)('0' + n % 10u); n /= 10u; } while (n && m < 11);
        while (m) *e++ = d[--m];
        *e = 0;
        unsigned len = (unsigned)(q - u->banner);
        for (unsigned k = 0; num[k] && len + 1 < cap; k++, len++) *q++ = num[k];
        for (unsigned k = 0; b[k] && len + 1 < cap; k++, len++) *q++ = b[k];
        *q = 0;
    }
    u->banner_until = GET_TICK() + PV_BOX_MS;
    if (!u->banner_until) u->banner_until = 1;
}
static void msg(struct pv_ui *u, const char *t) { banner(u, t, 0, 0); }
static int box_on(struct pv_ui *u, uint32_t now) { return u->banner_until && (int32_t)(now - u->banner_until) < 0; }

static void send_cmd(struct pv_ui *u, unsigned cmd) {
    u->cmd_serial = (u->cmd_serial + 1u) & 0xffu;
    if (!u->cmd_serial) u->cmd_serial = 1;                     /* serial 0 is the audio side's start value */
    u->cmd_value = cmd | u->cmd_serial << 8;
    send(PV_MSG_CMD, u->cmd_value);
}

/* Card file actions (browse, load, clear) are refused while the transport records: the card task and its
 * request ring are shared with the recorder (review I-3). */
static int card_locked(struct pv_ui *u) {
    volatile struct pv_status *a = PV_STATUS;
    if (a->magic != PV_MAGIC || !a->recording) return 0;
    msg(u, "Not while recording");
    return 1;
}

/* Pad i records (armed, waiting or recording): its file, track and settings stay until it ends (review I4). */
static int rec_locked(struct pv_ui *u, unsigned i) {
    if (u->rec[i].phase == RP_NONE) return 0;
    msg(u, "Pad is recording");
    return 1;
}

static int pad_open(unsigned i) {
    uint16_t slot = SC_SLOT_OF(CACHE, PV_ID0 + i);
    return slot < 64u && SC_SLOT(CACHE, slot)[SC_S_OPEN] && *(volatile uint32_t *)(SC_SLOT(CACHE, slot) + SC_S_LENGTH);
}

/* Stop pad i at once and close its stream; its file and settings stay. */
static void pad_close(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    p->playing = 0;
    u->fmt_own[i] = 0;                               /* settings still being read from its file do not apply */
    send(PV_MSG_PLAY, i | 32u);                      /* cut at once: the old file must not sound again */
    send_play(u, i);
    p->state = 0;
    send_set(u, i);
    QUEUE_OPEN(STREAMER, PV_ID0 + i, 0, 1, 0);       /* empty name: close only (as Session::ReopenTakes) */
    u->dirty = 1;
}
static void pad_clear(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    pad_close(u, i);
    p->path[0] = 0; p->name[0] = 0;
    u->save_dirty = 1;
}
/* New Rec on a loaded pad (6h): its part goes back to the whole file and Beat Count to Auto at once, on both sides, as
 * the recording's end sets them; until 6g the audio side kept the old Start, Length and Beat Count until the new file
 * opened, so a RecToPlay loop began on the old part (review 2026-12-02 I-4). Sync and the fades stay. */
static void newrec_clear(struct pv_ui *u, unsigned i) {
    pad_clear(u, i);
    u->ext[i].start = 0; u->ext[i].len = 0; u->ext[i].beats = 0; u->ext[i].beats_len = 1;
    send_ext(u, i);
}

/* own: the user chose this file for the pad, so the settings stored in it apply (fset_apply). Every other load keeps the
 * pad's settings. */
static void pad_load_own(struct pv_ui *u, unsigned i, const char *path, const char *name, unsigned own) {
    struct pv_pad4 *p = &u->pad[i];
    /* Stream slots are shared with track takes and recordings, and stock fails silently when none is free
     * (review I-1): a pad opens only while PV_SLOTS_FOR_RECORDING slots would stay free. */
    volatile struct pv_status *a = PV_STATUS;
    uint32_t in_use = a->magic == PV_MAGIC ? a->streams : 0u;  /* live count, not the page's copy */
    for (unsigned j = 0; j < PV_PADS; j++)                    /* opens queued but not yet done */
        if (j != i && u->pad[j].state == 1) in_use++;
    if (pad_open(i) && in_use) in_use--;
    int full = in_use + 1u + PV_SLOTS_FOR_RECORDING > 64u;
    if (p->state) pad_clear(u, i);
    scopy(p->path, path, sizeof p->path);                    /* kept even when it does not open (review I-2) */
    unsigned k = 0;
    for (; name[k] && name[k] != '.' && k + 1 < sizeof p->name; k++) p->name[k] = name[k];
    p->name[k] = 0;
    u->save_dirty = 1;
    if (full) { p->failed = 1; msg(u, "Stream slots are full"); return; }
    p->state = 1;
    p->failed = 0;
    p->since = GET_TICK();
    p->playing = 0;
    uint32_t m;                                               /* in one piece: the card task may be answering for the file
                                                                 before this one (review 2026-12-17 I-1) */
    __asm__ volatile("mrs %0, primask\n cpsid i" : "=r"(m) :: "memory");
    u->fmt_res[i] = 0;
    u->fmt_own[i] = (uint16_t)own;
    if (u->fs.full == i + 1u) u->fs.full = 0;                 /* read from the file before this one */
    u->fmt_req[i] = 1;                                        /* the card task reads its header (Stream bar: files) */
    __asm__ volatile("msr primask, %0" :: "r"(m) : "memory");
    u->rec_req = 1;
    QUEUE_OPEN(STREAMER, PV_ID0 + i, p->path, 1, 0);
    u->save_dirty = 1;
}

static void pad_load(struct pv_ui *u, unsigned i, const char *path, const char *name) { pad_load_own(u, i, path, name, 0); }

/* ------------------------------------------------------------------ launching (phase 2) */
static unsigned pad_ch(unsigned i) {
    uint16_t slot = SC_SLOT_OF(CACHE, PV_ID0 + i);
    if (slot >= 64u) return 2u;                               /* not open: counted as stereo */
    unsigned n = *(volatile uint16_t *)(SC_SLOT(CACHE, slot) + SC_S_CHANNELS);
    return n >= 2u ? 2u : n ? 1u : 2u;
}

/* Card channels after pad `start` starts (Pads view Design, Stream budget): each track costs its pad (a track
 * playing or about to play a pad reads no takes), or the channels its takes read now. A pad already playing or
 * waiting on start's track is replaced. Takes that start later in the arrangement are not foreseen. */
static unsigned take_rec_cost(void);
static int take_recording(unsigned k);
/* The card is behind (warn only): a new start or REC is refused with the reason. */
static int card_behind(struct pv_ui *u) {
    if (!(PV_METERS->card & 1u)) return 0;
    msg(u, "Card overload");
    return 1;
}
/* Pads do not start recording with under 256 MB free (2026-12-15): the space stock keeps free for its own
 * recordings (Session::UpdateRecordTime, 0x08123150: free bytes - 0x10000000). Free bytes: the session's 64-bit count,
 * which the card task sends at the mount and after each file closes. A card filled while recording loses the take. */
#define CARD_FREE ((const volatile uint32_t *)(SESSION + 0x73a8u))
#define CARD_KEEP 0x10000000u
static FN2 int card_low(struct pv_ui *u) {
    if (CARD_FREE[1] || CARD_FREE[0] >= CARD_KEEP) return 0;
    msg(u, "Card almost full");
    return 1;
}
/* A launch or REC past the stream limit (Design, Stream bar, 2026-11-29): the header bar turns red and the message
 * box says so. */
static FN2 void limit_refused(struct pv_ui *u) {
    pv_backup_on();
    PV_IFACE->bar_red_until = GET_TICK() + 1500u;
    msg(u, "Stream limit: 12 of 12");
}

/* Card channels written by the pad recordings armed or running now, per track, into c; returns the total (review
 * I6: a recording pad has no file yet, state 0, so the pad loops below do not see it). */
static unsigned rec_chans(struct pv_ui *u, unsigned *c) {
    unsigned n = 0;
    for (unsigned k = 0; k < PV_TRACKS; k++) c[k] = 0;
    for (unsigned j = 0; j < PV_PADS; j++) {
        uint8_t ph = u->rec[j].phase;
        if (ph == RP_NONE) continue;
        unsigned k = u->pad[j].track < PV_TRACKS ? u->pad[j].track : 0u, w = u->rec[j].stereo ? 2u : 1u;
        c[k] += w; n += w;
    }
    return n;
}

static unsigned room_after(struct pv_ui *u, unsigned start) {
    volatile struct pv_tracks *tk = PV_TRK;
    unsigned cost[PV_TRACKS], total = 0;
    unsigned st_excl = start < PV_PADS ? u->excl[start] : 0u; /* start PV_PADS: none (the bar) */
    int32_t pos = PV_XPORT->pos;
    for (unsigned k = 0; k < PV_TRACKS; k++) {               /* takes: what they read now, or later from the take list
                                                                  (stage 6); 0 for a track on pads, unless its takes
                                                                  are read again for Arrangement (review I-3) */
        unsigned later = (((tk->on_pads >> k) & 1u) && !(tk->flags & PV_F_REJOIN)) || take_recording(k) ? 0u : take_cost(k, pos);
        cost[k] = tk->track_ch[k] > later ? tk->track_ch[k] : later;   /* a track recording a take: its new take is
                                                                  in the take list (from the count-in on), counted
                                                                  once, as a recording (take_rec_cost) */
    }
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        unsigned c = 0;
        int any = 0;
        for (unsigned j = 0; j < PV_PADS; j++) {
            struct pv_pad4 *p = &u->pad[j];
            if (p->track != k || p->state != 2) continue;
            unsigned pc = pad_ch(j);
            if (j == start) { any = 1; c += pc; continue; }
            if (st_excl && u->excl[j] == st_excl) continue;   /* stopped by start: its Excl Group (2026-11-30) */
            unsigned ps = tk->pad_state[j];
            if (p->playing || ps == PV_PS_PLAYING || ps == PV_PS_STOPPING || ps == PV_PS_QUEUED) {
                any = 1; c += pc;                             /* pads on one track play together (Excl X) */
            }
        }
        if (any) cost[k] = c + ((tk->flags & PV_F_REJOIN) ? tk->track_ch[k] : 0u);   /* warm takes too (m-E) */
        total += cost[k];
    }
    unsigned rc[PV_TRACKS];
    return total + rec_chans(u, rc) + take_rec_cost();       /* pads recording write too (review I6); and a take
                                                                 being recorded (Stream bar, 2026-11-29) */
}

static void request(struct pv_ui *u, unsigned i, int on) {
    struct pv_pad4 *p = &u->pad[i];
    if (on) {
        p->playing = 1;
        p->serial = (uint8_t)(p->serial >= 255u ? 1u : p->serial + 1u);   /* serial 0 is never sent */
        p->since = GET_TICK();
    } else p->playing = 0;
    send_play(u, i);
}

/* A touch on loaded pad i (press 1, release 0), by its launch mode. */
static void launch(struct pv_ui *u, unsigned i, int press) {
    struct pv_pad4 *p = &u->pad[i];
    volatile struct pv_tracks *tk = PV_TRK;
    unsigned ps = tk->pad_state[i];
    int on = p->playing || ps == PV_PS_PLAYING || ps == PV_PS_QUEUED;
    int start;
    if (p->mode == M_GATE) start = press;
    else if (!press) return;
    else if (p->mode == M_TRIGGER) start = ps != PV_PS_QUEUED || (tk->flags & PV_F_PLAYING);   /* waiting for PLAY: a tap
                                                                 ends that in every mode (2026-12-19) */
    else start = !on;
    if (!start) { request(u, i, 0); return; }
    if (card_behind(u)) {                                     /* the card is behind: no new stream (warn only) */
        u->flash_pad = i;
        u->flash_until = GET_TICK() + 900u;
        if (p->mode == M_GATE) u->gate_pad = PV_PADS;
        return;
    }
    unsigned used = room_after(u, i);
    if (used > PV_LIMIT_CH) {
        u->flash_pad = i;
        u->flash_until = GET_TICK() + 900u;
        limit_refused(u);
        (void)used;
        if (p->mode == M_GATE) u->gate_pad = PV_PADS;
        return;
    }
    request(u, i, 1);
    if (p->mode == M_GATE) u->gate_pad = i;
}

/* Default settings of pad i: as a new pad, on its row's track (blackbox Clr: "all parameters set back to their
 * default values"). */
static void pad_defaults(struct pv_pad4 *p, unsigned i) {
    p->track = (uint8_t)(i >> 2);                             /* pads 1-4 track 1, ... (6p: the bottom row) */
    p->loop = 1; p->db10 = 0; p->dbl = 0;
    p->mode = M_TOGGLE; p->quant = PV_QUANT_DEFAULT;
}

/* ------------------------------------------------------------------ clipboard (blackbox Cut, Copy, Pste, Clr) */
static void cb_copy(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    scopy(u->clip.path, p->path, sizeof u->clip.path);
    scopy(u->clip.name, p->name, sizeof u->clip.name);
    u->clip.track = p->track; u->clip.loop = p->loop; u->clip.db10 = p->db10;
    u->clip.mode = p->mode; u->clip.quant = p->quant;
    u->clip_excl = u->excl[i];
    u->clip_ext = u->ext[i];                         /* phase 4: Start, Length, the fades */
    u->clip.has = 1;
}
static void cb_clear(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    if (p->state) pad_clear(u, i);                     /* stops it, closes its stream */
    p->path[0] = 0; p->name[0] = 0; p->failed = 0;
    pad_defaults(p, i);
    u->excl[i] = 0;                                           /* Excl Group too (review 2026-12-01 I-2) */
    ext_defaults(u, i);
    u->arm &= (uint16_t)~(1u << i);                           /* and its arm (arm model) */
    if (u->rec[i].phase == RP_NONE) rec_defaults(&u->rec[i]);   /* record settings too: all parameters (blackbox Clr) */
    send_set(u, i);
    u->save_dirty = 1;
}
static void cb_paste(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    if (!u->clip.has) { msg(u, "Clipboard is empty"); return; }
    cb_clear(u, i);                                  /* replaces a loaded pad; a playing one stops first */
    p->track = u->clip.track < PV_TRACKS ? u->clip.track : 0u;   /* the track comes with it: it is a setting */
    p->loop = u->clip.loop; p->db10 = u->clip.db10; p->mode = u->clip.mode; p->quant = u->clip.quant;
    u->excl[i] = u->clip_excl;
    u->ext[i] = u->clip_ext;
    if (u->clip.path[0]) pad_load(u, i, u->clip.path, u->clip.name);
    send_set(u, i);
    u->save_dirty = 1;
}
static void clipboard(struct pv_ui *u, unsigned action) {
    unsigned i = u->sel;
    if (action != CB_COPY && (card_locked(u) || rec_locked(u, i))) return;   /* opens or closes a stream: not while
                                                                  recording (I-3); not the recording pad (I4) */
    switch (action) {
    case CB_CUT: if (u->pad[i].path[0]) { cb_copy(u, i); cb_clear(u, i); } break;
    case CB_COPY: if (u->pad[i].path[0]) cb_copy(u, i); break;   /* no message: the blackbox shows none */
    case CB_PASTE: cb_paste(u, i); break;
    case CB_CLEAR: cb_clear(u, i); break;
    default: break;
    }
    u->dirty = 1;
}

/* ------------------------------------------------------------------ card-streaming test */
static const uint8_t t_pads[T_STEPS] = {0, 1, 2, 4, 8, 16, 1};
static const uint8_t t_dbl[T_STEPS] = {0, 0, 0, 0, 0, 0, 1};

static char *fmt_x(char *p, uint32_t v) {
    static const char hx[] = "0123456789abcdef";
    p = put(p, "0x");
    for (int k = 12; k >= 0; k -= 4) *p++ = hx[(v >> k) & 15u];
    *p = 0;
    return p;
}

static void pad_play(struct pv_ui *u, unsigned i, int on, uint32_t now) {
    struct pv_pad4 *p = &u->pad[i];
    if (on) {
        p->playing = 1;
        p->serial = (uint8_t)(p->serial >= 255u ? 1u : p->serial + 1u);
        p->since = now;
    } else p->playing = 0;
    send_play(u, i);
}

/* Pads mask: the first n loaded pads in grid order; the first of them at double speed when dbl. */
static uint32_t t_set_pads(struct pv_ui *u, unsigned n, unsigned dbl, uint32_t now) {
    uint32_t want = 0, first = 1;
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_pad4 *p = &u->pad[i];
        int on = p->state == 2 && n > 0;
        if (on) { want |= 1u << i; n--; }
        uint8_t d = (uint8_t)(on && first && dbl ? 1u : 0u);
        if (on) first = 0;
        if (p->state == 2 && p->dbl != d) { p->dbl = d; send_set(u, i); }
        if (on && !p->playing) pad_play(u, i, 1, now);
        else if (!on && p->playing) pad_play(u, i, 0, now);
    }
    return want;
}

static void t_begin(struct pv_ui *u, unsigned k, unsigned pads, unsigned dbl, uint32_t now) {
    struct pv_test *t = &u->t;
    volatile struct pv_status *a = PV_STATUS;
    volatile struct pv_tracks *g = PV_TRK;
    t->step = k;
    t->want = t_set_pads(u, pads, dbl, now);
    unsigned started = 0;                                    /* loaded pads started, not asked (review m-4) */
    for (uint32_t w = t->want; w; w &= w - 1u) started++;
    t->res[k].pads = started;
    t->res[k].dbl = dbl;
    t->res[k].want = t->want;
    uint32_t expect = 0;                                     /* 6f: pads on one track play together (Excl Group,
                                                                3v); a later pad of the same Excl Group A-D stops
                                                                it (3u and before: one pad per track) */
    for (unsigned i = 0; i < PV_PADS; i++) {
        if (!((t->want >> i) & 1u)) continue;
        int later = 0;
        for (unsigned j = i + 1u; j < PV_PADS; j++)
            if (((t->want >> j) & 1u) && u->excl[i] && u->excl[j] == u->excl[i]) later = 1;
        if (!later) expect |= 1u << i;
    }
    t->res[k].expect = expect;
    t->ch_max = 0;
    t->t0 = now;
    t->settled = 0;
    t->heard = t->want;
    t->streams_max = a->streams;
    t->tg0 = a->track_gaps;
    t->pg0tot = a->pad_gaps;
    t->reads0 = a->track_reads;
    t->seq0 = a->seq;
    for (unsigned i = 0; i < PV_PADS; i++) t->pg0[i] = g->gap[i];
    t->state = k == T_REC_STEP ? T_REC : T_RUN;
    u->dirty = 1;
}

static void t_stop_pads(struct pv_ui *u, uint32_t now) { t_set_pads(u, 0, 0, now); }

static void t_end(struct pv_ui *u, uint32_t now) {
    struct pv_test *t = &u->t;
    volatile struct pv_status *a = PV_STATUS;
    volatile struct pv_tracks *g = PV_TRK;
    struct pv_tres *r = &t->res[t->step];
    r->ms = now - t->t0;
    r->blocks = a->seq - t->seq0;
    r->reads = a->track_reads - t->reads0;
    r->tg = a->track_gaps - t->tg0;
    r->pg = a->pad_gaps - t->pg0tot;
    r->tg_settle = t->settled ? t->tg_s - t->tg0 : r->tg;
    r->pg_settle = t->settled ? t->pg_s - t->pg0tot : r->pg;
    r->streams_max = t->streams_max;
    r->heard = t->settled ? t->heard : 0u;
    r->ch_max = t->ch_max;
    for (unsigned i = 0; i < PV_PADS; i++) {
        uint32_t d = (uint16_t)(g->gap[i] - (uint16_t)t->pg0[i]);   /* 16-bit counters: the difference */
        r->pgap[i] = (uint16_t)(d > 65535u ? 65535u : d);
    }
    t->nres = t->step + 1u;
}

/* Pad steps 1-16 at 1x, up to the first unclean one: no dropout, every pad heard (M-3), at least one pad
 * (review m-4). */
static void t_best(struct pv_test *t) {
    t->best = 0;
    t->best_ch = 0;
    for (unsigned k = 1; k < 6u && k < t->nres; k++) {
        struct pv_tres *r = &t->res[k];
        if (r->tg || r->pg || r->heard != r->expect || !r->pads) break;
        t->best = 0;
        for (uint32_t w = r->expect; w; w &= w - 1u) t->best++;   /* pads that sound, not pads asked (m-C) */
        t->best_ch = r->ch_max;
    }
}

/* The log text, built only when the previous one has been written (the card task copies nothing). */
static void t_build_log(struct pv_ui *u) {
    struct pv_test *t = &u->t;
    if (t->aborted) t_best(t);                               /* an abort log too (review m-6) */
    char *q = put(t->log_buf, "PADTEST 1 build pads-p2\n");
    q = put(q, "step pads x2 ms blocks treads tdrop tdrop_settle pdrop pdrop_settle files_max ch_max want heard expect pad_drops\n");
    for (unsigned k = 0; k < t->nres && k <= T_REC_STEP; k++) {
        struct pv_tres *r = &t->res[k];
        if (k == T_REC_STEP) q = put(q, "R");
        else q = fmt_u(q, k);
        uint32_t v[11] = {r->pads, r->dbl, r->ms, r->blocks, r->reads, r->tg, r->tg_settle, r->pg, r->pg_settle,
                          r->streams_max, r->ch_max};
        for (unsigned j = 0; j < 11; j++) { q = put(q, " "); q = fmt_u(q, v[j]); }
        q = put(q, " "); q = fmt_x(q, r->want);
        q = put(q, " "); q = fmt_x(q, r->heard);
        q = put(q, " "); q = fmt_x(q, r->expect);
        q = put(q, " ");
        for (unsigned i = 0; i < PV_PADS; i++) { if (i) q = put(q, ","); q = fmt_u(q, r->pgap[i]); }
        q = put(q, "\n");
    }
    q = put(q, "best "); q = fmt_u(q, t->best); q = put(q, " channels "); q = fmt_u(q, t->best_ch); q = put(q, "\n");
    q = put(q, "overload_since_power_on "); q = fmt_u(q, (uint32_t)(PV_METERS->card >> 1)); q = put(q, " (6q; wraps at 128)\n");
    q = put(q, t->rec_abort ? "end aborted (recording during the steps)\n" : t->aborted ? "end aborted\n" : t->state == T_DONE ? "end done\n" :
               t->state == T_WAIT_REC ? "end waiting for recording\n" : "end running\n");
    t->log_len = (uint32_t)(q - t->log_buf);
    __asm__ volatile("" ::: "memory");
    t->log_req = t->log_req + 1u;
}

static void t_finish_auto(struct pv_ui *u, uint32_t now) {
    struct pv_test *t = &u->t;
    t_best(t);
    t_stop_pads(u, now);
    t->state = T_WAIT_REC;
    t->t0 = now;
    t->log_want = 1;
}

/* The card-streaming test's start: no touch target since the level bar took the whole column (2026-11-30);
 * the emulator checks call it (kept as a symbol). */
__attribute__((noinline, used)) static void test_toggle(struct pv_ui *u) {
    struct pv_test *t = &u->t;
    uint32_t now = GET_TICK();
    if (t->state == T_IDLE || t->state == T_DONE) {
        volatile struct pv_status *a = PV_STATUS;
        if (a->magic != PV_MAGIC) return;
        if (a->recording) { msg(u, "Not while recording"); return; }          /* never start during a recording (I-1) */
        if (t->log_want || t->log_req != t->log_done) { msg(u, "Writing test log"); return; }   /* keep the last log (m-3) */
        if (!t->arm_until || (int32_t)(now - t->arm_until) >= 0) {   /* two taps within 3 s start it (M-2) */
            t->arm_until = now + 3000u;
            if (!t->arm_until) t->arm_until = 1;
            msg(u, "Tap again to start");
            return;
        }
        t->arm_until = 0;
        t->rec_abort = 0;
        t_stop_pads(u, now);
        send_cmd(u, PV_CMD_ARRANGE);                           /* phase 2: takes play again (it waits for their reads) */
        t->state = T_WAIT_PLAY;
        t->nres = 0; t->best = 0; t->aborted = 0; t->log_want = 0;
        t->run++;
        t->last_poll = now;
        t->reads_poll = a->track_reads;
    } else {                                                   /* stop early: log what was counted */
        if (t->state == T_RUN || t->state == T_REC) t_end(u, now);
        t_stop_pads(u, now);
        t->aborted = 1;
        t->state = T_IDLE;
        if (t->nres) t->log_want = 1;
    }
    u->dirty = 1;
}

static void test_tick(struct pv_ui *u, uint32_t now) {
    struct pv_test *t = &u->t;
    volatile struct pv_status *a = PV_STATUS;
    if (a->magic == PV_MAGIC && a->recording && (t->state == T_WAIT_PLAY || t->state == T_RUN)) {
        /* A recording during steps 0-6: stop the pads now (review I-1: 16 pads, 12 takes and a recording starve
         * the screen task). The log waits until the recording ends (I-2). */
        if (t->state == T_RUN) t_end(u, now);
        t_stop_pads(u, now);
        t->aborted = 1; t->rec_abort = 1;
        t->state = T_IDLE;
        if (t->nres) t->log_want = 1;
        u->dirty = 1;
    }
    if (a->magic == PV_MAGIC) switch (t->state) {
    case T_WAIT_PLAY:
        if (now - t->last_poll >= 1000u) {
            uint32_t r = a->track_reads;
            int playing = r - t->reads_poll > 500u;                /* about 1,500 reads a second per take */
            t->reads_poll = r; t->last_poll = now;
            if (playing) t_begin(u, 0, t_pads[0], t_dbl[0], now);
        }
        break;
    case T_RUN:
    case T_REC: {
        uint32_t el = now - t->t0;
        if (a->streams > t->streams_max) t->streams_max = a->streams;
        if (!t->settled && el >= t->settle_ms) { t->settled = 1; t->tg_s = a->track_gaps; t->pg_s = a->pad_gaps; }
        else if (t->settled) {
            t->heard &= a->playing;
            if (PV_TRK->used > t->ch_max) t->ch_max = PV_TRK->used;
        }
        int over = el >= t->step_ms || (t->state == T_REC && !a->recording);
        if (!over) break;
        t_end(u, now);
        t->log_want = 1;                                         /* the log after every step */
        if (t->state == T_REC) { t_stop_pads(u, now); t->state = T_DONE; }
        else if (t->step + 1u < T_STEPS) t_begin(u, t->step + 1u, t_pads[t->step + 1u], t_dbl[t->step + 1u], now);
        else t_finish_auto(u, now);
        break;
    }
    case T_WAIT_REC:
        if (a->recording) t_begin(u, T_REC_STEP, t->best < T_REC_PADS_MAX ? t->best : T_REC_PADS_MAX, 0, now);
        else if (now - t->t0 >= t->recwait_ms) { t->state = T_DONE; t->log_want = 1; }
        break;
    default: break;
    }
    /* No card write while recording, nor in the 3 s after (stock closes the take then): the card task is the
     * recorder's (review I-2, m-2). */
    int rec_now = a->magic == PV_MAGIC && a->recording;
    if (rec_now) t->rec_end = now;
    if (t->log_want && t->log_req == t->log_done && !rec_now && (!t->rec_end || now - t->rec_end >= 3000u)) {
        t->log_want = 0; t_build_log(u);
    }
    uint32_t secs = (now - t->t0) / 1000u;
    if (t->state != T_IDLE && secs != t->last_secs) { t->last_secs = secs; u->dirty = 1; }
}

/* Readout column text while a test runs. */
static const char *test_label(struct pv_ui *u, char *b) {
    struct pv_test *t = &u->t;
    uint32_t secs = (GET_TICK() - t->t0) / 1000u;
    if (u->cy.state == CY_REC || u->cy.state == CY_END || u->cy.state == CY_GAP) {   /* 6q: "C<cycle> <s>" */
        char *q = put(b, "C"); q = fmt_u(q, u->cy.cycle + 1u); q = put(q, " "); fmt_u(q, (GET_TICK() - u->cy.t0) / 1000u);
        return b;
    }
    switch (t->state) {
    case T_WAIT_PLAY: return "PLAY?";
    case T_RUN: { char *q = put(b, "T"); q = fmt_u(q, t->step); q = put(q, " "); fmt_u(q, secs); return b; }
    case T_WAIT_REC: return "REC?";
    case T_REC: { char *q = put(b, "R "); fmt_u(q, secs); return b; }
    case T_DONE:
        if (t->log_want || t->log_req != t->log_done) return "LOG..";
        return t->log_err ? "LOG!" : "DONE";
    default:
        if (t->aborted && (t->log_want || t->log_req != t->log_done)) return "LOG..";
        if (t->rec_abort && GET_TICK() - t->rec_end < 10000u) return "REC!";   /* why it stopped (m-3) */
        return 0;
    }
}

/* Card task: write the log when a new one is published. */
static void log_write(struct pv_ui *u) {
    struct pv_test *t = &u->t;
    uint32_t req = t->log_req;
    uint32_t len = t->log_len < T_LOG_MAX ? t->log_len : T_LOG_MAX;
    int err = 0;
    if (!t->ldir[0]) err = -4;                                /* no project loaded: never the card root (M-7) */
    else if (t->log_run != t->run || !t->log_n) {             /* a new run: the first free number */
        t->log_run = t->run;
        t->log_n = 0;
        for (unsigned n = 1; n < 100u && !t->log_n; n++) {
            char *q = t->lpath;
            q[0] = 0;
            if (slen(t->ldir) > 230u) { err = -5; break; }
            scopy(q, t->ldir, 256); q += slen(q);
            q = put(q, "/padtest-"); q = fmt_u(q, n); put(q, ".txt");
            int r = F_OPEN(u->fil, t->lpath, FA_READ);
            if (r == 0) { F_CLOSE(u->fil); continue; }
            if (r == FR_NO_FILE) t->log_n = n; else { err = r; break; }
        }
        if (!t->log_n && !err) err = -1;
    }
    if (!err) {
        int r = F_OPEN(u->fil, t->lpath, FA_WRITE | FA_CREATE_ALWAYS);
        if (r) err = r;
        else {
            unsigned done = 0;
            if (F_WRITE(u->fil, t->log_buf, len, &done) != 0 || done != len) err = -2;
            if (F_CLOSE(u->fil) != 0 && !err) err = -3;
        }
    }
    t->log_err = err;
    t->log_done = req;
}

/* ------------------------------------------------------------------ geometry (y counts up from the bottom) */
/* Pads screen grid as the blackbox (spec, Screen measurements): cells 63 x 54 at x 1, 65, 129, 193, rows at y 1,
 * 56, 111, 166 (y up; 6p: pad 1 bottom left), 1 px gaps; the side panel x 257-318. */
#define GRID_W 257
#define CELL_W 63
#define CELL_H 54
static void cell_rect(unsigned i, int *r) {
    unsigned col = i & 3u, row = i >> 2;                      /* 6p: pad 1 bottom left, left to right, then upwards
                                                                 (blackbox, spec Screens and controls, Pad numbering;
                                                                  2026-12-01); y counts up, so row 0 is at y 1 */
    r[0] = 1 + (int)col * 64; r[1] = 1 + (int)row * 55; r[2] = CELL_W; r[3] = CELL_H;
}

static void fill(int x, int y, int w, int h, unsigned c, int *clip, void *surf) { int r[4] = {x, y, w, h}; FILL(r, clip, c, surf); }
static void frame(int x, int y, int w, int h, unsigned c, void *surf) {
    int a[2] = {x, y}, b[2] = {x + w - 1, y}, d[2] = {x + w - 1, y + h - 1}, e[2] = {x, y + h - 1};
    LINE(a, b, c, surf); LINE(b, d, c, surf); LINE(d, e, c, surf); LINE(e, a, c, surf);
}
static void text(const char *t, int x, int y, int w, int h, unsigned c, int *clip, void *surf) {
    int r[4] = {x, y, w, h};
    TEXT(t, r, clip, c, surf);
}
static void text2x(const char *t, int x, int y, int w, int h, unsigned c, int *clip, void *surf) {
    int r[4] = {x, y, w, h};
    TEXT2X(t, r, clip, c, surf);
}

/* ------------------------------------------------------------------ drawing */
/* Right column: Arrangement, the level bar or the clipboard, the CHANNELS meter (y counts up from the bottom). */
#define COL_X 257
#define COL_W 62
/* Side panel as the blackbox (spec, second pass): x 257-318, the full height beside the pads. Level bar: grey,
 * 1 px blue outline, blue fill rising from the bottom, label in the large font near the bottom (blackbox VEL;
 * ours LEVEL). Clipboard: four buttons level with the pad rows. The CHANNELS meter (ours) is a strip at the
 * bottom of the level bar; two taps on it start the card-streaming test. */
#define PANEL_Y 1
#define PANEL_H 219
#define METER_TOP 16
#define LB_Y 1                     /* level bar: y 1-219, the whole column beside the pads (2026-11-30: the
                                      CHANNELS box below it is gone, its count is the header stream bar) */
#define LB_H (220 - LB_Y)
#define LB_CLIP 10                 /* clip light: the top 10 px of the bar (as a stock channel meter) */
static int db10_y(int db10) {      /* level to the arrow's y in the bar (linear in dB) */
    return LB_Y + 1 + (db10 - LV_MIN) * (LB_H - LB_CLIP - 3) / (LV_MAX - LV_MIN);
}
static void line(int xa, int ya, int xb, int yb, unsigned c, void *surf) {
    int a[2] = {xa, ya}, b[2] = {xb, yb};
    LINE(a, b, c, surf);
}
static void hlines(int x, int y, int w, int h, unsigned c, void *surf) {   /* a filled strip of lines (fills
                                                                  thinner than 3 px do not show, facts 2026-11-16) */
    for (int k = 0; k < h; k++) line(x, y + k, x + w - 1, y + k, c, surf);
}

static void track_label(unsigned track, char *b, int prefix) {
    char *q = prefix ? put(b, "T: ") : b;                   /* "T: 3", or "T: BASS" for a named track; the pad
                                                                  face shows the name alone (2026-11-29) */
    *q = 0;
    char num[4];
    fmt_u(num, track + 1u);
    const volatile char *n = TRACK_NAME(track);
    unsigned k = 0;
    while (k < 3u && num[k] && n[k] == num[k]) k++;
    if (!n[0] || (!num[k] && !n[k])) { put(q, num); return; }   /* no name, or the stock name (the number) */
    for (k = 0; k < 15u && n[k]; k++) *q++ = n[k];
    *q = 0;
}

static void draw_pad(struct pv_ui *u, unsigned i, int *clip, void *surf, uint32_t now) {
    struct pv_pad4 *p = &u->pad[i];
    volatile struct pv_tracks *tk = PV_TRK;
    int r[4];
    cell_rect(i, r);
    /* Blackbox look (spec, Pad display): body grey (R86 G86 B90, stock colour 1), the selected pad pink (not in
     * the stock table: the bluebox accent, colour 4, stands in); play state on the strip only. */
    int flash = i == u->flash_pad && (int32_t)(now - u->flash_until) < 0 && ((u->flash_until - now) / 150u) % 2u == 0u;
    unsigned body = flash ? C_RED : i == u->sel ? C_ACCENT : C_PANEL;
    fill(r[0], r[1], r[2], r[3], body, clip, surf);
    char *t = u->tmp;
    track_label(p->track, t, 0);                              /* top line: the assigned track's name */
    text(t, r[0] + 3, r[1] + r[3] - 11, r[2] - 5, 9, C_TEXT, clip, surf);
    unsigned per = (unsigned)(r[2] - 5) / (FONT_W ? FONT_W : 6u);   /* small font characters per line */
    const char *name = p->state == 0 ? (p->failed == 2 ? "missing" : p->failed ? "failed" : 0)
                     : p->state == 1 ? "..." : p->name;
    if (name) {                                               /* an empty pad: its track only */                                                     /* file name, small font, up to two lines */
        unsigned len = slen(name);
        char l1[24];
        unsigned k = 0;
        for (; k < per && k < len && k < 23u; k++) l1[k] = name[k];
        l1[k] = 0;
        text(l1, r[0] + 3, r[1] + 28, r[2] - 5, 9, C_TEXT, clip, surf);
        if (len > per && per) {
            unsigned m = 0;
            for (; m < per && per + m < len && m < 23u; m++) l1[m] = name[per + m];
            l1[m] = 0;
            text(l1, r[0] + 3, r[1] + 17, r[2] - 5, 9, C_TEXT, clip, surf);
        }
    }
    int sx = r[0], sw = r[2], sy = r[1], sh = 10;
    unsigned ph = u->rec[i].phase;
    if (((u->arm >> i) & 1u) || ph != RP_NONE) {   /* armed, waiting or recording: a red outline,
                                                                 2 px (ours, 2026-12-01; the blackbox draws none) */
        frame(r[0], r[1], r[2], r[3], C_RED, surf);
        frame(r[0] + 1, r[1] + 1, r[2] - 2, r[3] - 2, C_RED, surf);
    }
    if (ph != RP_NONE) return;                   /* recording: unchanged, as the blackbox (spec,
                                                                 Recording look); the grid's status line shows it */
    if (p->state != 2) return;
    unsigned ps = tk->pad_state[i];      /* play strip: the bottom 10 px, full width, 2 px outline (spec) */
    if (ps == PV_PS_STOPPING) hlines(sx, sy, sw, sh, C_BLACK, surf);
    else if (ps == PV_PS_QUEUED) { frame(sx, sy, sw, sh, C_WHITE, surf); frame(sx + 1, sy + 1, sw - 2, sh - 2, C_WHITE, surf); }
    else if (ps == PV_PS_PLAYING) {
        frame(sx, sy, sw, sh, C_BLUE, surf); frame(sx + 1, sy + 1, sw - 2, sh - 2, C_BLUE, surf);
        unsigned pm = PV_POS->permille[i];
        int w = (int)((uint32_t)sw * (pm > 1000u ? 1000u : pm) / 1000u);
        if (w > 0) hlines(sx, sy, w, sh, C_BLUE, surf);
    }
}

enum { QL_ON = 1u, QL_LIT = 2u };   /* qload bits (7d) */
#define QL_Y 111                    /* LOAD: under ARM, level with the second pad row (as the clipboard's COPY) */
static void text2c(const char *t, int x, int w, int y, unsigned c, int *clip, void *surf);
static void draw_column(struct pv_ui *u, int *clip, void *surf) {
    int x = COL_X, w = COL_W;
    if (u->panel == 2u) {                                     /* ARM panel (ours, 2026-12-01): one button as a
                                                                 clipboard button, level with the top pad row; red
                                                                 while touched; it arms or disarms the selected pad */
        fill(x, 166, w, CELL_H, u->arm_lit ? C_RED : C_PANEL, clip, surf);
        text2c("ARM", x, w, 166 + 19, C_TEXT, clip, surf);
        fill(x, QL_Y, w, CELL_H, (u->qload & QL_LIT) ? C_BLUE : C_PANEL, clip, surf);   /* 7d Quick Load (the owner,
                                                                 2026-12-04): blue while touched, as the clipboard */
        text2c("LOAD", x, w, QL_Y + 19, C_TEXT, clip, surf);
        return;
    }
    if (u->panel) {                                           /* clipboard, as the blackbox */
        static const char *const cb_name[CB_COUNT] = {"CUT", "COPY", "PSTE", "CLR"};
        for (unsigned k = 0; k < CB_COUNT; k++) {
            int by = 166 - (int)k * 55;
            int lit = k == u->cb_lit && u->cb_until;     /* blue while touched (spec, Screens and controls) */
            fill(x, by, w, CELL_H, lit ? C_BLUE : C_PANEL, clip, surf);
            text2c(cb_name[k], x, w, by + 19, C_TEXT, clip, surf);   /* no disabled look (blackbox) */
        }
        return;
    }
    /* Level fader: dark bar with a grey outline; blue fill up to the level; a white arrow on the left at
     * the level with its value in dB beside it, as a stock channel fader; the top 10 px light red after the pad's
     * signal reaches full scale (as the stock meters). Below it, the CHANNELS box. */
    struct pv_pad4 *p = &u->pad[u->sel];
    unsigned lc = p->path[0] ? C_BLUE : C_GREY;
    uint32_t now = GET_TICK();
    fill(x, LB_Y, w, LB_H, C_BG, clip, surf);
    frame(x, LB_Y, w, LB_H, C_PANEL, surf);
    int ay = db10_y(p->db10);
    if (ay > LB_Y + 1) hlines(x + 1, LB_Y + 1, w - 2, ay - LB_Y - 1, lc, surf);
    if (u->clip_until[u->sel] && (int32_t)(now - u->clip_until[u->sel]) < 0)
        hlines(x + 1, LB_Y + LB_H - LB_CLIP - 1, w - 2, LB_CLIP, C_RED, surf);
    for (int k = 0; k < 5; k++) line(x + 2, ay - k, x + 2 + 5 - k, ay - k, C_WHITE, surf);   /* arrow, pointing right */
    for (int k = 1; k < 5; k++) line(x + 2, ay + k, x + 2 + 5 - k, ay + k, C_WHITE, surf);
    char *q = u->tmp;                                         /* value, whole dB as the stock faders */
    int d = p->db10 < 0 ? -p->db10 : p->db10;
    if (p->db10 < 0 && (d + 5) / 10) q = put(q, "-");
    q = fmt_u(q, (unsigned)((d + 5) / 10));
    put(q, "dB");
    text(u->tmp, x + 10, ay - 4, w - 11, 9, C_TEXT, clip, surf);
    const char *tl = test_label(u, u->tmp);
    if (tl) text(tl, x + 4, LB_Y + 4, w - 6, 9, C_WHITE, clip, surf);
}

static const char *rec_status(struct pv_ui *u, unsigned i, char *buf, unsigned *colour);
#define C_STATUS_RED 6u            /* R255 G0 B0 */
static void draw_status(const char *s, unsigned c, int x, int w, int *clip, void *surf);
static void draw_grid(struct pv_ui *u, int *clip, void *surf) {
    uint32_t now = GET_TICK();
    for (unsigned i = 0; i < PV_PADS; i++) draw_pad(u, i, clip, surf, now);
    draw_column(u, clip, surf);
    for (unsigned i = 0; i < PV_PADS; i++) {                  /* a recording from the grid: the blackbox's status line
                                                                 across the grid (recording design R6) */
        unsigned c;
        const char *s = rec_status(u, i, u->tmp, &c);
        if (s && c == C_STATUS_RED) {                         /* waiting, recording, stopping; not "Recording
                                                                 complete" (shown on Load and Record only) */
            draw_status(s, c, 0, GRID_W, clip, surf);
            break;
        }
    }
}

/* Blackbox names and values (manual 3.0 p. 27-28, 39). */
static const char *const set_name[S_COUNT] = {"Level", "Launch Mode", "Track", "Loop Mode", "Quant Size", "Rec Mon", "Excl Group",
                                              "Fade In", "Fade Out", "Start", "Length", "Beat Count", "Sync"};
/* Sync, in the blackbox list's order (spec, Sync lists by mode), by the value sent (PV_SYNC_*). */
static const uint8_t sync_order[PV_SYNCS] = {PV_SYNC_SLICE, PV_SYNC_BAR, PV_SYNC_2, PV_SYNC_4, PV_SYNC_8, PV_SYNC_16, PV_SYNC_NONE};
static const char *const sync_name[PV_SYNCS] = {"None", "Slice", "1 bar", "1/2", "1/4", "1/8", "1/16"};
static const char *const page_name[P_COUNT] = {"Main", "Pos", "Conf"};
static const char *const mode_name[M_COUNT] = {"Toggle", "Trigger", "Gate"};   /* by stored value */
static const char *const quant_name[PV_QUANTS] = {"None", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars"};
/* ------------------------------------------------------------------ stock look (Roadmap 2b, Look)
 * Measured from emulator screenshots of the stock pages (projects 0x8B, file browser 0x9E, channel settings 0xAB):
 * a button bar 38 px tall across the top in colour 1 with 1 px separators; settings rows 28 px tall every 30 px
 * from 4 px under the bar, colour 1, the selected row colour 4; list rows 20 px, the selected row colour 5, kept
 * in the middle; text in the 2x font (12 x 16). y counts up from the bottom of the page (220 px tall). */
#define TB_H 38
#define TB_Y (220 - TB_H)          /* 182 */
#define SR_H 28                    /* settings row */
#define SR_PITCH 30
#define SR_Y0 (TB_Y - 2 - SR_H)    /* 152: the first row, at the top of the middle area (spec: rows 60-87) */
#define SR_ROWS 4                  /* rows above the bottom page bar */
#define LR_H 20                    /* list row */
#define LR_SEL_Y 70                /* the selected list row */
#define PATH_Y (TB_Y - LR_H)       /* 162: the folder line, right under the bar (spec: rows 58-77) */
#define LR_TOP (PATH_Y - LR_H)     /* 138: highest list row */

static void text2c(const char *t, int x, int w, int y, unsigned c, int *clip, void *surf) {   /* centred, 2x */
    int n = (int)slen(t), tw = n * 12;
    int tx = x + (w - tw) / 2;
    if (tw > w - 4) { text2x(t, x + (w - tw) / 2 > x ? x + (w - tw) / 2 : x, y, w, 16, c, clip, surf); return; }   /* full width */
    if (tx < x + 2) tx = x + 2;
    text2x(t, tx, y, w - (tx - x) - 2, 16, c, clip, surf);
}
/* One bar of buttons (top or bottom), stock style: widths in px; label 0 = blank; disabled labels grey. */
static void bar(int y, const int *w, const char *const *label, uint32_t off, uint32_t lit, int *clip, void *surf) {
    int x = 0;
    for (unsigned k = 0; w[k]; k++) {
        fill(x, y, w[k], TB_H, (lit >> k) & 1u ? C_BLUE : C_PANEL, clip, surf);
        if (label[k]) text2c(label[k], x, w[k], y + 11, (off >> k) & 1u ? C_GREY : C_TEXT, clip, surf);
        x += w[k] + 1;                                         /* 1 px separator in the background colour */
    }
}

/* Pad screens: bar with the grid icon (pick a pad), the pad's file name (opens its file), and a right button. */
static const int pad_bar_w[] = {38, 47, 185, 47, 0};     /* grid icon, pad mode (one mode: blank), name, right */
static void draw_padbar(struct pv_ui *u, const char *right, int *clip, void *surf) {
    struct pv_pad4 *p = &u->pad[u->sel];
    char *q = u->tmp;
    if (p->name[0]) scopy(q, p->name, 10);                  /* cut to 9 characters (spec) */
    else { q = put(q, "PAD "); fmt_u(q, u->sel + 1u); }
    const char *lab[4] = {0, 0, u->tmp, right};             /* pad-mode slot: one pad mode (clip), so a record
                                                                  sign for New Rec (2026-12-01; the blackbox's
                                                                  mode popup later) */
    bar(TB_Y, pad_bar_w, lab, 0, 0, clip, surf);
    for (int dy = -9; dy <= 9; dy++) {                        /* a solid red circle, 19 px, in the middle of the slot */
        int hw = 0;
        while ((hw + 1) * (hw + 1) + dy * dy <= 90) hw++;
        line(62 - hw, TB_Y + 19 + dy, 62 + hw, TB_Y + 19 + dy, C_RED, surf);
    }
    for (unsigned k = 0; k < 16u; k++) {                      /* 4 x 4 icon, the selected pad filled */
        int cx = 6 + (int)(k & 3u) * 7, cy = TB_Y + TB_H - 12 - (3 - (int)(k >> 2)) * 7;   /* 6p: pad 1 bottom left */
        if (k == u->sel) hlines(cx, cy, 6, 6, C_TEXT, surf);
        else frame(cx, cy, 6, 6, C_TEXT, surf);
    }
    if (!right) {                    /* the trigger button: grey, blue playing, white waiting to start, black
                                        waiting to stop, blue while held; a white play triangle 19 x 17 (spec) */
        unsigned ps = PV_TRK->pad_state[u->sel], c = C_PANEL;
        if (u->trig_lit || ps == PV_PS_PLAYING) c = C_BLUE;
        else if (ps == PV_PS_QUEUED) c = C_WHITE;
        else if (ps == PV_PS_STOPPING) c = C_BLACK;
        fill(273, TB_Y, 47, TB_H, c, clip, surf);
        unsigned tc = c == C_WHITE ? C_BLACK : C_WHITE;
        int tx = 273 + 14, ty = TB_Y + 10;                    /* triangle: 19 wide, 17 tall, pointing right */
        for (int k = 0; k < 17; k++) {
            int half = k <= 8 ? k : 16 - k;
            line(tx, ty + k, tx + half * 19 / 8, ty + k, tc, surf);
        }
    }
}

/* Fade value as a time (phase 4, P3; the blackbox shows a percentage): Fade In 9 s x (v / 1000)^3, Fade Out 5.3 ms +
 * 38 s x (v / 1000)^3 (spec, Envelope timing). Below 10 ms one decimal ("5.3 ms"), below 1 s whole ms, else one
 * decimal of a second ("1.1 s"). */
static char *fmt_fade(char *q, unsigned v, int out) {
    float a = (float)(v <= PV_FADE_MAX ? v : PV_FADE_MAX) * 0.001f, ms = (out ? 38000.0f : 9000.0f) * a * a * a;
    if (out) ms += 256.0f / 48.0f;
    unsigned t10 = (unsigned)(ms * 10.0f + 0.5f);
    if (t10 < 100u) { q = fmt_u(q, t10 / 10u); q = put(q, "."); q = fmt_u(q, t10 % 10u); return put(q, " ms"); }
    if (ms < 999.5f) { q = fmt_u(q, (unsigned)(ms + 0.5f)); return put(q, " ms"); }
    unsigned s10 = (unsigned)(ms * 0.01f + 0.5f);
    q = fmt_u(q, s10 / 10u); q = put(q, "."); q = fmt_u(q, s10 % 10u);
    return put(q, " s");
}
static struct pv_ui *ui(void);
static uint32_t pad_frames(unsigned i);
static uint32_t ext_len(struct pv_ui *u, unsigned i);
static void set_value(struct pv_pad4 *p, unsigned s, char *v) {
    v[0] = 0;
    struct pv_ui *u = ui();
    unsigned i = u ? (unsigned)(p - u->pad) : 0u;
    switch (s) {
    case S_FADEIN: if (u) fmt_fade(v, u->ext[i].fin, 0); break;
    case S_FADEOUT: if (u) fmt_fade(v, u->ext[i].fout, 1); break;
    case S_START: if (u) fmt_u(v, u->ext[i].start); break;    /* in samples, as the blackbox */
    case S_LEN: if (u) fmt_u(v, ext_len(u, i)); break;
    case S_BEATS: if (u) { if (u->ext[i].beats) fmt_u(v, u->ext[i].beats); else put(v, "Auto"); } break;
    case S_SYNC: if (u) put(v, sync_name[u->ext[i].sync < PV_SYNCS ? u->ext[i].sync : 0u]); break;
    case S_TRACK: track_label(p->track, v, 0); break;     /* no "T: " (2026-11-30) */
    case S_LAUNCH: put(v, mode_name[p->mode < M_COUNT ? p->mode : 0]); break;
    case S_QUANT: put(v, quant_name[p->quant < PV_QUANTS ? p->quant : 0]); break;
    case S_LOOP: put(v, p->loop ? "On" : "Off"); break;
    case S_LEVEL: {                                         /* blackbox format: sign, one decimal, " dB" */
        int d = p->db10 < 0 ? -p->db10 : p->db10;
        char *e = put(v, p->db10 < 0 ? "-" : "+");
        e = fmt_u(e, (unsigned)d / 10u);
        e = put(e, ".");
        e = fmt_u(e, (unsigned)d % 10u);
        put(e, " dB");
        break;
    }
    default: break;
    }
}

static const int page_bar_w[] = {105, 105, 105, 0};      /* 320 / pages, less 1 px (spec) */

/* Main as a knob page (spec, Knob-array pages): 4 x 2 cells of 80 x 70 px in the middle area (rows 60-199),
 * filled column by column. Ours: Level; Fade In and Fade Out join in phase 4. Each knob: name in capitals (small
 * font, rows 7-14 of the cell), an outline face around (x 40, row 29) and a pointer 4-14 px from the centre
 * sweeping 270 degrees from lower-left (minimum) clockwise to lower-right, the value under it (rows 44-51). The
 * hardware knobs drive the half with the pink 2 px frame (the accent colour stands in for pink); the knob changed
 * last has a 1 px grey frame. The face is drawn as a 24-point outline: the blackbox's bitmap is not reproduced. */
/* By cell, column by column as the blackbox Main page (spec, Pages per mode): Level, Filter, Pitch, Res, Attack, Decay,
 * Sustain, Release. Ours: Level; Fade In in Attack's cell, Fade Out in Release's (phase 4); the rest empty. */
static const uint8_t main_knobs[8] = {S_LEVEL, S_COUNT, S_COUNT, S_COUNT, S_FADEIN, S_COUNT, S_COUNT, S_FADEOUT};
#define MAIN_N 8u
/* The stock knob (UIKnob::Draw, small size) centred on (ox, oy): its face picture in rows downwards from oy + 14,
 * its pointer from 14 to 4 px out. y counts up, as the page. */
static void stock_knob(void *surf, int ox, int oy, float v) {
    const uint8_t *bm = KNOB_BITMAP;
    for (int r = 0; r < 24; r++)
        for (int c = 0; c < 28; c++)
            if ((bm[r * 4 + (c >> 3)] >> (7 - (c & 7))) & 1u)
                theme_knob_pixel((uint8_t *)surf, (unsigned)(ox - 14 + c), (unsigned)(oy + 14 - r), 15u);
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    float a = (1.0f - v) * 4.71238899f - 0.78539816f, cs = COSF(a), sn = SINF(a);
    int p0[2] = {ox + (int)(14.0f * cs), oy + (int)(14.0f * sn)}, p1[2] = {ox + (int)(4.0f * cs), oy + (int)(4.0f * sn)};
    theme_knob_line(p0, p1, 15u, (uint8_t *)surf);
}
static void knob_cell(unsigned k, int *cx, int *top) {     /* cell k: x, and its top screen row */
    *cx = (int)(k >> 1) * 80;
    *top = 60 + (int)(k & 1u) * 70;
}
#define ROW_Y(r) (239 - (r))                               /* screen row (from the top) to page y */
static void text1c(const char *t, int x, int w, int bottom_row, unsigned c, int *clip, void *surf) {   /* small, centred */
    int n = (int)slen(t), tx = x + (w - n * 6) / 2;
    if (tx < x) tx = x;
    text(t, tx, ROW_Y(bottom_row), w - (tx - x), 9, c, clip, surf);
}
static float knob_value(struct pv_pad4 *p, unsigned s) {
    switch (s) {
    case S_LEVEL: return (float)(p->db10 - LV_MIN) / (float)(LV_MAX - LV_MIN);
    case S_FADEIN: case S_FADEOUT: {
        struct pv_ui *u = ui();
        if (!u) return 0.0f;
        unsigned i = (unsigned)(p - u->pad);
        return (float)(s == S_FADEIN ? u->ext[i].fin : u->ext[i].fout) * 0.001f;
    }
    default: return 0.0f;
    }
}
static void set_value(struct pv_pad4 *p, unsigned s, char *v);
static void draw_main(struct pv_ui *u, int *clip, void *surf) {
    struct pv_pad4 *p = &u->pad[u->sel];
    for (unsigned k = 0; k < MAIN_N && k < 8u; k++) {
        unsigned s = main_knobs[k];
        if (s >= S_COUNT) continue;                           /* an empty cell */
        int cx, top;
        knob_cell(k, &cx, &top);
        char *q = u->tmp;                                     /* name in capitals, no colon */
        for (const char *n = set_name[s]; *n && q < u->tmp + 8; n++) *q++ = (char)(*n >= 'a' && *n <= 'z' ? *n - 32 : *n);
        *q = 0;
        text1c(u->tmp, cx, 80, top + 14, C_TEXT, clip, surf);
        stock_knob(surf, cx + 40, ROW_Y(top + 29), knob_value(p, s));   /* the bluebox's own knob */
        set_value(p, s, u->tmp);
        text1c(u->tmp, cx, 80, top + 51, C_TEXT, clip, surf);
        if (k == u->kfocus) frame(cx + 2, ROW_Y(top + 67), 76, 66, C_GREY, surf);
    }
    int hx = u->khalf ? 160 : 0;                              /* pink (accent) 2 px frame on the knobs' half */
    frame(hx, ROW_Y(199), 160, 141, C_ACCENT, surf);
    frame(hx + 1, ROW_Y(198), 158, 139, C_ACCENT, surf);
}
static unsigned list_top(struct pv_ui *u) { return u->row >= SR_ROWS ? u->row - (SR_ROWS - 1u) : 0u; }
static void draw_settings(struct pv_ui *u, int *clip, void *surf) {
    struct pv_pad4 *p = &u->pad[u->sel];
    unsigned pg = u->page < P_COUNT ? u->page : P_MAIN;
    draw_padbar(u, 0, clip, surf);                           /* 0: the trigger button, as the blackbox */
    if (pg == P_MAIN) draw_main(u, clip, surf);               /* Main: knob page; Pos, Conf: lists (spec) */
    else for (unsigned k = 0, top = list_top(u); k <= SR_ROWS && top + k < PAGE_ROWS; k++) {   /* the list scrolls: the
                                                                 selected row stays whole, the next shows in part under
                                                                 the page bar (phase 5: Pos has 6 rows) */
        unsigned s = page_rows[pg][top + k];
        if (s >= S_COUNT) break;
        int y = SR_Y0 - (int)k * SR_PITCH;
        fill(0, y, 320, SR_H, top + k == u->row ? C_ACCENT : C_PANEL, clip, surf);
        char *q = put(u->tmp, set_name[s]);
        put(q, ":");                                          /* stock rows: "Level:" */
        text2x(u->tmp, 6, y + 6, 152, 16, C_TEXT, clip, surf);
        if (s == S_EXCL) {
            static const char *const xn[PV_EXCL_MAX + 1u] = {"Excl X", "Excl A", "Excl B", "Excl C", "Excl D"};
            put(u->tmp, xn[u->excl[u->sel] <= PV_EXCL_MAX ? u->excl[u->sel] : 0u]);
        } else if (s == S_RECMON) {                           /* the pad's record setting (Load and Record) */
            static const char *const mn[3] = {"Off", "On", "Auto"};
            unsigned m = u->rec[u->sel].mon;
            put(u->tmp, mn[m < 3u ? m : REC_MON_AUTO]);
        } else set_value(p, s, u->tmp);
        text2x(u->tmp, 160, y + 6, 158, 16, C_TEXT, clip, surf);
    }
    bar(0, page_bar_w, page_name, 0, 1u << pg, clip, surf);   /* page buttons; the page shown is blue */
}

/* Load and Record (A on an empty pad, or the pad-mode slot; blackbox, spec Recording and Screens and controls):
 * bar grid icon, 1x, Load; two input meters of the pad's track; the record settings list; the status line. */
static const int lr_bar_w[] = {38, 76, 204, 0};
#define LR_ROWS 5u
#define LR_SHOWN 4u                /* whole rows on screen; the list scrolls so the selected row stays whole, and
                                      10 px of the next show (spec, Screens and controls, Parameter-list pages) */
enum { LR_TRACK, LR_TOPLAY, LR_LEN, LR_QUANT, LR_MON };   /* blackbox order without Rec Input, Gain, Mon Output,
                                                             RecThresh, Threshold (the track's own controls). Track
                                                             (ours, the Conf page's setting; 2026-11-30): set
                                                             before recording or loading, first as Rec Input is */
static const char *const lr_name[LR_ROWS] = {"Track:", "RecToPlay:", "Length:", "Rec Quant:", "Rec Mon:"};
static const char *const len_name[PV_LENS] = {"Custom", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars",
                                               "32 bars", "64 bars", "128 bars"};
static const char *const mon_name[3] = {"Off", "On", "Auto"};   /* by stored value (REC_MON_*) */
#define C_METER 11u                /* R34 G187 B34, the blackbox meter green (stock colour table) */
#define C_METER_RED 12u            /* R187 G34 B34 */
static void track_label(unsigned track, char *b, int prefix);
static void lr_value(struct pv_rec4 *r, unsigned track, unsigned k, char *v) {
    v[0] = 0;
    if (k == LR_TRACK) track_label(track, v, 0);
    else if (k == LR_TOPLAY) put(v, r->toplay ? "on" : "off");
    else if (k == LR_LEN) put(v, len_name[r->len < PV_LENS ? r->len : 0]);
    else if (k == LR_QUANT) put(v, quant_name[r->quant < PV_QUANTS ? r->quant : 0]);
    else if (k == LR_MON) put(v, mon_name[r->mon < 3u ? r->mon : REC_MON_AUTO]);
}
/* The status line of pad i: Waiting to start, Recording: bar:beat, Stopping: bar:beat (red), Recording complete
 * (white). 0 when there is none. */
static const char *rec_status(struct pv_ui *u, unsigned i, char *buf, unsigned *colour) {
    struct pv_rec4 *r = &u->rec[i];
    *colour = C_STATUS_RED;
    if (r->phase == RP_NONE) {
        if (r->complete) { *colour = C_TEXT; return "Recording complete"; }   /* R252 G252
                                                                                                    B252 (spec) */
        return 0;
    }
    unsigned st = r->phase == RP_ARMED && PV_RECPUB->serial[i] == r->serial ? PV_RECPUB->state[i] : PV_RS_WAITING;
    if (st != PV_RS_RECORDING && st != PV_RS_STOPPING) return "Waiting to start";
    unsigned beats = PV_METERS->focus == i ? PV_METERS->beats : 0u;
    char *q = put(buf, st == PV_RS_STOPPING ? "Stopping: " : "Recording: ");
    q = fmt_u(q, beats / 4u + 1u);
    q = put(q, ":");
    fmt_u(q, beats % 4u + 1u);
    return buf;
}
static void draw_status(const char *s, unsigned c, int x, int w, int *clip, void *surf) {   /* rows 155-174 */
    fill(x, ROW_Y(174), w, 20, C_BG, clip, surf);
    text2c(s, x, w, ROW_Y(174) + 2, c, clip, surf);
}
static void draw_meter(unsigned code, int top, int *clip, void *surf, char *tmp) {   /* rows top..top+21 */
    int y = ROW_Y(top + 21);
    fill(2, y, 316, 22, C_BG, clip, surf);
    frame(2, y, 316, 22, C_PANEL, surf);
    int db10 = (int)code * 5 - 960;                           /* tenths of a dB */
    int w = db10 <= -600 ? 0 : db10 >= 0 ? 296 : 296 * (db10 + 600) / 600;
    if (w > 0) fill(3, y + 1, w, 20, C_METER, clip, surf);   /* from the bar's left edge (spec) */
    if (db10 >= 0) fill(298, y + 1, 20, 20, C_METER_RED, clip, surf);
    int d = db10 < 0 ? -db10 : db10;                          /* "%3.1f dB" */
    char *q = put(tmp, db10 < 0 ? "-" : "");
    q = fmt_u(q, (unsigned)d / 10u);
    q = put(q, ".");
    q = fmt_u(q, (unsigned)d % 10u);
    put(q, " dB");
    text2x(tmp, 20, y + 3, 290, 16, C_TEXT, clip, surf);
}
static unsigned lr_top(struct pv_ui *u) { return u->lrow >= LR_SHOWN ? u->lrow - (LR_SHOWN - 1u) : 0u; }
static void draw_loadrec(struct pv_ui *u, int *clip, void *surf) {
    const char *lab[3] = {0, "1x", u->rec[u->sel].phase == RP_NONE ? "Load" : 0};
                                                              /* 1x: one file (Multi is not built); Load blank while
                                                                 the pad waits, records or stops (spec) */
    bar(TB_Y, lr_bar_w, lab, 0, 0, clip, surf);
    for (unsigned k = 0; k < 16u; k++) {                      /* grid icon */
        int cx = 6 + (int)(k & 3u) * 7, cy = TB_Y + TB_H - 12 - (3 - (int)(k >> 2)) * 7;   /* 6p: pad 1 bottom left */
        if (k == u->sel) hlines(cx, cy, 6, 6, C_TEXT, surf);
        else frame(cx, cy, 6, 6, C_TEXT, surf);
    }
    unsigned t = u->pad[u->sel].track < PV_TRACKS ? u->pad[u->sel].track : 0u;
    draw_meter(PV_METERS->lvl[t][0], 63, clip, surf, u->tmp);
    draw_meter(PV_METERS->lvl[t][1], 85, clip, surf, u->tmp);
    struct pv_rec4 *r = &u->rec[u->sel];
    unsigned top = lr_top(u);
    for (unsigned k = top; k < LR_ROWS && k <= top + LR_SHOWN; k++) {   /* rows 28 px every 30 from row 110 (spec);
                                                                 the 5th on screen is cut at row 239 */
        int y = ROW_Y(110 + (int)(k - top) * 30 + 27);
        int h = 28, cut = 110 + (int)(k - top) * 30 + 27 - 239;
        if (cut > 0) { y += cut; h -= cut; }
        fill(0, y, 320, h, k == u->lrow ? C_ACCENT : C_PANEL, clip, surf);
        if (cut > 0) continue;
        text2x(lr_name[k], 6, y + 6, 152, 16, C_TEXT, clip, surf);
        lr_value(r, u->pad[u->sel].track, k, u->tmp);
        text2x(u->tmp, 160, y + 6, 158, 16, C_TEXT, clip, surf);
    }
    unsigned c;
    const char *s = rec_status(u, u->sel, u->tmp, &c);
    if (s) draw_status(s, c, 0, 320, clip, surf);
}
static int clampi(int v, int lo, int hi);
static void lr_change(struct pv_ui *u, int d) {
    struct pv_rec4 *r = &u->rec[u->sel];
    if (r->phase != RP_NONE) return;                          /* the knobs do nothing while it records (spec) */
    if (u->lrow == LR_TRACK) {                                /* as the Conf page's Track (change()) */
        struct pv_pad4 *p = &u->pad[u->sel];
        p->track = (uint8_t)clampi((int)p->track + d, 0, (int)PV_TRACKS - 1);
        send_set(u, u->sel);
    } else if (u->lrow == LR_TOPLAY) r->toplay = d > 0;
    else if (u->lrow == LR_LEN) r->len = (uint8_t)clampi((int)r->len + d, 0, (int)PV_LENS - 1);
    else if (u->lrow == LR_QUANT) r->quant = (uint8_t)clampi((int)r->quant + d, 0, (int)PV_QUANTS - 1);
    else if (u->lrow == LR_MON) {                             /* in the blackbox order: On, Auto, Off */
        static const uint8_t ord[3] = {REC_MON_ON, REC_MON_AUTO, REC_MON_OFF};
        int k = 0;
        for (int j = 0; j < 3; j++) if (ord[j] == r->mon) k = j;
        r->mon = ord[clampi(k + d, 0, 2)];
        send_set(u, u->sel);                                  /* a loaded pad's Rec Mon applies while it plays */
    }
    u->save_dirty = 1;                                        /* saved with the project (phase 3) */
    u->dirty = 1;
}

/* ------------------------------------------------------------------ paths (2c) */
static int is_sep(char c) { return c == '\\' || c == '/'; }
/* a and b name the same file: case and the separator kind ignored (FAT). */
static int path_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (!(is_sep(*a) && is_sep(*b)) && lower(*a) != lower(*b)) return 0;
    return !*a && !*b;
}
/* p lies inside folder dir (at any depth). */
static int path_under(const char *p, const char *dir) {
    unsigned n = slen(dir);
    while (n && is_sep(dir[n - 1])) n--;
    for (unsigned k = 0; k < n; k++)
        if (!p[k] || (!(is_sep(p[k]) && is_sep(dir[k])) && lower(p[k]) != lower(dir[k]))) return 0;
    return is_sep(p[n]);
}
static const char *base_name(const char *p) {
    const char *b = p;
    for (; *p; p++) if (is_sep(*p)) b = p + 1;
    return b;
}
/* A stock take file: "NN-<track name>-NNNNN.wav", or "...-NNNNN_START-NNN-NN.wav" (streaming-and-recording.md). */
static int is_take(const char *n) {
    if (!(n[0] >= '0' && n[0] <= '9' && n[1] >= '0' && n[1] <= '9' && n[2] == '-')) return 0;
    for (const char *p = n + 3; *p; p++) {
        if (*p != '-') continue;
        unsigned d = 0;
        while (p[1 + d] >= '0' && p[1 + d] <= '9') d++;
        if (d == 5 && (p[6] == '.' || p[6] == '_')) return 1;
    }
    return 0;
}
/* The highlighted browser row, if it is a file: its name into b, which holds 256 bytes (LIST_GET fills 255:
 * measured, emulator 2026-11-19: a 64-byte buffer was overrun). */
static int hl_file(struct pv_ui *u, char *b) {
    b[0] = 0;
    if (u->scanning || u->bsel >= u->list_count || !LIST_GET(FILE_LIST, u->bsel, b)) return 0;
    return b[0] && b[0] != '\\';
}
static void join(char *d, const char *dir, const char *name) {   /* d = dir \ name, cut to 255 */
    scopy(d, dir, 256);
    sappend(d, "\\", 256);
    sappend(d, name, 256);
}
static uint32_t pads_using(struct pv_ui *u, const char *path) {
    uint32_t m = 0;
    for (unsigned i = 0; i < PV_PADS; i++) if (u->pad[i].path[0] && path_eq(u->pad[i].path, path)) m |= 1u << i;
    return m;
}

/* Browser, as the blackbox WAV File Selection screen (spec, Screen measurements): bar <-, ^ (folder above),
 * File, Play, Load; the folder line under the bar; 7 list rows, 20 px, the highlight fixed on the 4th and the list
 * moving under it. Knobs move the selection; Load opens a folder or loads a file. File opens the File menu (2c):
 * every item acts on the highlighted file, as the blackbox. */
static const int br_bar_w[] = {63, 63, 63, 63, 63, 0};
static const char *const br_bar[5] = {"<-", "^", "File", "Play", "Load"};   /* as the blackbox (spec, second pass) */
static int list_row_y(struct pv_ui *u, unsigned j) { return LR_SEL_Y + ((int)u->bsel - (int)j) * LR_H; }
/* File menu (spec, third pass): 120 x 40 buttons at 44 px pitch, columns x 72 and 196. The blackbox's Load All is
 * left out (2026-11-19: Pads view has one pad mode (clip)); its place goes to the column's first row. To Samples is ours. */
enum { FM_SAVE, FM_SAVEAS, FM_TRIM, FM_NORM, FM_RENAME, FM_DELETE, FM_TOSAMPLES, FM_NEWDIR, FM_COPY, FM_PASTE, FM_COUNT };
static const char *const fm_name[FM_COUNT] = {"Save", "Save As", "Trim", "Normalize", "Rename", "Delete", "To Samples",
                                              "New Folder", "Copy", "Paste"};
static void fm_rect(unsigned k, int *r) {                   /* column 1 four rows (the blackbox's has four: Load All
                                                                 is not built; 6r: Normalize after Trim, as Bento),
                                                                 column 2 three */
    static const uint8_t pos[FM_COUNT] = {0, 1, 2, 3, 6, 7, 4, 5, 8, 9};   /* 7a: five rows a column, 33 px every 36 */
    unsigned p = pos[k];
    int top = 62 + (int)(p % 5u) * 36;
    r[0] = p < 5u ? 72 : 196; r[1] = ROW_Y(top + 32); r[2] = 120; r[3] = 33;
}
/* Items that cannot act now are grey: Save and Trim until the pad has settings stored in a file (phases 4 and
 * 5); every item without a highlighted file, while recording, or while a file action runs; Rename and Delete on a
 * stock take file (a take would lose its audio). */
static int take_uses(const char *path);
static int take_match(const char *path, int dir);
static uint32_t fm_off(struct pv_ui *u) {
    uint32_t off = 1u << FM_SAVE | 1u << FM_TRIM | 1u << FM_NORM;
    char b[256];                                               /* LIST_GET fills 255 bytes */
    volatile struct pv_status *a = PV_STATUS;
    if (u->act || (a->magic == PV_MAGIC && a->recording)) return (1u << FM_COUNT) - 1u;
    int root = in_projects_root(u);                           /* 7a: a folder there would be taken for a project */
    if (root) off |= 1u << FM_NEWDIR;
    if (!u->fc_path[0] || (root && u->fc_dir)) off |= 1u << FM_PASTE;
    if (!hl_file(u, b)) {                                      /* a folder: Rename, Delete, Copy; none: only these two */
        off |= 1u << FM_SAVEAS | 1u << FM_TOSAMPLES;
        char full[256];
        if (!hl_dir(u, b)) return off | 1u << FM_RENAME | 1u << FM_DELETE | 1u << FM_COPY;
        join(full, u->folder, b);
        if (dir_protected(full)) off |= 1u << FM_RENAME | 1u << FM_DELETE;
        return off;
    }
    if (is_take(b)) off |= 1u << FM_RENAME | 1u << FM_DELETE;
    char full[256];
    join(full, u->folder, b);
    if (take_uses(full)) off |= 1u << FM_RENAME | 1u << FM_DELETE;   /* a take uses it (R4) */
    struct pv_pad4 *sp = &u->pad[u->sel];                     /* Trim (phase 4): the selected pad's own open file, not a
                                                                 take's (as Rename and Delete) */
    if (sp->state == 2 && path_eq(sp->path, full) && !((off >> FM_RENAME) & 1u))
        off &= ~(1u << FM_TRIM | 1u << FM_SAVE | 1u << FM_NORM);   /* Save: phase 5, the Beat Count into the file.
                                                                  Normalize on again (n1; 7f-c14 had it off: it wrote
                                                                  noise over the file) */
    return off;
}
/* Confirmation box (spec, third pass): the screen dark, the message box x 20-239 rows 150-189 grey, OK x 240-299;
 * a touch anywhere else cancels. */
static void draw_confirm(struct pv_ui *u, int *clip, void *surf) {
    fill(0, 0, 320, 220, C_BG, clip, surf);
    fill(20, ROW_Y(189), 220, 40, C_PANEL, clip, surf);
    int two = u->confirm == CF_FDELETE && u->tother;          /* 7c: the question moves up for the warning line */
    text2x(u->confirm_text, 26, ROW_Y(189) + (two ? 19 : 12), 210, 16, C_TEXT, clip, surf);
    fill(240, ROW_Y(189), 60, 40, C_PANEL, clip, surf);
    text2c("OK", 240, 60, ROW_Y(189) + 12, C_TEXT, clip, surf);
    if (u->confirm == CF_FDELETE && u->tother) {              /* 7c: warns (2026-12-04) */
        char t[40];
        char *q = fmt_u(put(t, "and "), u->tother > 9999u ? 9999u : u->tother);
        put(q, u->tother == 1u ? " file that is not WAV" : " files that are not WAV");
        text(t, 26, ROW_Y(189) + 4, 210, 9, C_TEXT, clip, surf);
    }
}
static void draw_browse(struct pv_ui *u, int *clip, void *surf) {
    const char *lab[5] = {br_bar[0], br_bar[1], br_bar[2], br_bar[3], br_bar[4]};
    if (!u->folder[0] || (is_sep(u->folder[0]) && !u->folder[1])) lab[1] = "";   /* caret blank at the root */
    bar(TB_Y, br_bar_w, lab, (prev_allowed(u) && u->list_count ? 0u : 1u << 3) | (u->scanning || !u->list_count ? 1u << 4 : 0u), (u->menu ? 1u << 2 : 0u) | (u->pr_on ? 1u << 3 : 0u),
        clip, surf);
    text2x(u->folder[0] ? u->folder : "\\", 0, PATH_Y + 2, 320, 16, C_TEXT, clip, surf);
    if (u->act) text2x(u->act == ACT_TOSAMPLES ? "Copying..." : "Working...", 18, LR_SEL_Y + 2, 290, 16, C_GREY, clip, surf);
    else if (u->scanning) text2x("Reading card...", 18, LR_SEL_Y + 2, 290, 16, C_GREY, clip, surf);
    else if (!u->list_count) text2x("No WAV files", 18, LR_SEL_Y + 2, 290, 16, C_GREY, clip, surf);
    else for (unsigned j = u->bsel >= 4u ? u->bsel - 4u : 0u; j < u->list_count && j <= u->bsel + 4u; j++) {
        int y = list_row_y(u, j);
        if (y < 0 || y > LR_TOP) continue;
        u->tmp[0] = 0;
        if (!LIST_GET(FILE_LIST, j, u->tmp)) break;
        if (j == u->bsel) fill(18, y, 284, LR_H, C_BLUE, clip, surf);
        text2x(u->tmp, 20, y + 2, 280, 16, j == u->bsel ? C_BLACK : C_TEXT, clip, surf);
    }
    if (u->menu) {
        uint32_t off = fm_off(u);
        for (unsigned k = 0; k < FM_COUNT; k++) {
            int r[4];
            fm_rect(k, r);
            fill(r[0], r[1], r[2], r[3], C_PANEL, clip, surf);
            text2c(fm_name[k], r[0], r[2], r[1] + 8, (off >> k) & 1u ? C_GREY : C_TEXT, clip, surf);
        }
    }
    if (u->confirm) draw_confirm(u, clip, surf);
}

/* Pad picker (the grid icon): the grid; a tap selects a pad without launching it. */
static void pick_rect(unsigned i, int *r) {
    r[0] = (int)(i & 3u) * 34; r[1] = ROW_Y(60 + (3 - (int)(i >> 2)) * 34 + 31); r[2] = 32; r[3] = 32;   /* 6p: pad 1
                                                                 bottom left, as the grid */
}
static void draw_pick(struct pv_ui *u, int *clip, void *surf) {
    draw_padbar(u, 0, clip, surf);                           /* the picker lies over the pad pages */
    for (unsigned i = 0; i < PV_PADS; i++) {
        int r[4];
        pick_rect(i, r);
        fill(r[0], r[1], r[2], r[3], i == u->sel ? C_ACCENT : C_PANEL, clip, surf);
        char n[4];
        fmt_u(n, i + 1u);
        text(n, r[0] + 4, r[1] + 20, 26, 9, u->pad[i].path[0] ? C_TEXT : C_GREY, clip, surf);
    }
    fill(0, ROW_Y(239), 136, 32, C_PANEL, clip, surf);        /* the blackbox's blank button, x 0-135, rows 208-239
                                                                 (spec; its purpose is not established: no action) */
}

static void v_draw(uint8_t *view, uint8_t *ctx) {
    struct pv_ui *u = (struct pv_ui *)view;
    if (!ctx[0]) return;
    void *surf = *(void **)(ctx + 4);
    int clip[4] = {*(int *)(view + 4), *(int *)(view + 8), *(int *)(view + 0xc), *(int *)(view + 0x10)};
    if (clip[2] <= 0 || clip[3] <= 0) return;
    fill(clip[0], clip[1], clip[2], clip[3], C_BG, clip, surf);
    if (u->mode == V_BROWSE) draw_browse(u, clip, surf);
    else if (u->mode == V_SETTINGS) draw_settings(u, clip, surf);
    else if (u->mode == V_LOADREC) draw_loadrec(u, clip, surf);
    else if (u->mode == V_PICK) draw_pick(u, clip, surf);
    else if (u->mode == V_WAVE) draw_wave(u, clip, surf);
    else draw_grid(u, clip, surf);
    u->dirty = 0;
}
static void v_nop(void) {}
static int v_zero(void) { return 0; }
static int v_accepts(void) { return 1; }

/* ------------------------------------------------------------------ state each frame */
static void v_collect(uint8_t *view, uint8_t *flags) {
    struct pv_ui *u = (struct pv_ui *)view;
    uint32_t now = GET_TICK();
    volatile struct pv_status *a = PV_STATUS;
    volatile struct pv_tracks *tk = PV_TRK;
    if (a->magic == PV_MAGIC) {
        uint32_t playing = a->playing, gaps = a->pad_gaps, tg = a->track_gaps, streams = a->streams;
        if (a->recording != u->recording) { u->recording = a->recording; u->dirty = 1; }
        if (playing != u->playing) { u->playing = playing; u->dirty = 1; }
        for (unsigned i = 0; i < PV_PADS; i++)                /* clip flags (upper half): light 1.5 s */
            if ((playing >> (16u + i)) & 1u) {
                if (!u->clip_until[i] || (int32_t)(now - u->clip_until[i]) >= 0) u->dirty = 1;
                u->clip_until[i] = now + 1500u;
                if (!u->clip_until[i]) u->clip_until[i] = 1;
            } else if (u->clip_until[i] && (int32_t)(now - u->clip_until[i]) >= 0) { u->clip_until[i] = 0; u->dirty = 1; }
        for (unsigned i = 0; i < PV_PADS; i++) {
            unsigned ps = tk->pad_state[i];
            /* stopped on the audio side (ended, replaced on its track, Arrangement, lost its stream): no longer
             * asked; the 500 ms let a fresh request reach the audio side first */
            if (u->pad[i].playing && ps == PV_PS_STOPPED && now - u->pad[i].since > 500u) u->pad[i].playing = 0;
            if (ps != u->pstate[i]) { u->pstate[i] = (uint8_t)ps; u->dirty = 1; }
            uint16_t pm = PV_POS->permille[i];
            if (ps == PV_PS_PLAYING && (pm > u->ppos[i] + 15u || pm < u->ppos[i])) { u->ppos[i] = pm; u->dirty = 1; }
        }
        if (tk->on_pads != u->pads_seen || tk->used != u->used_seen || tk->flags != u->flags_seen) {
            u->pads_seen = tk->on_pads; u->used_seen = tk->used; u->flags_seen = tk->flags; u->dirty = 1;
        }
        if ((gaps != u->gaps || tg != u->track_gaps || streams != u->streams) && now - u->last_draw > 250u) {
            u->gaps = gaps; u->track_gaps = tg; u->streams = streams; u->dirty = 1;
        }
    }
    if (u->save_skips != u->save_skips_seen) {                /* review M-4: say when a save left pads.txt */
        u->save_skips_seen = u->save_skips;
        msg(u, "Pads file unreadable");
    }
    if (u->banner_until && (int32_t)(now - u->banner_until) >= 0) u->banner_until = 0;
    if (u->mode == V_LOADREC) {                               /* every new value (16 ms, as the blackbox) */   /* the input meters move with the input (unit
                                                                 2026-11-30: they changed only on a knob turn) */
        unsigned t = u->pad[u->sel].track < PV_TRACKS ? u->pad[u->sel].track : 0u;
        uint16_t lv = (uint16_t)(PV_METERS->lvl[t][0] | PV_METERS->lvl[t][1] << 8);
        if (lv != u->lvl_seen) { u->lvl_seen = lv; u->dirty = 1; }
    }
    if (u->flash_until && (int32_t)(now - u->flash_until) < 0 && now - u->last_draw > 140u) u->dirty = 1;
    if (u->mode == V_WAVE) wave_collect(u);                   /* phase 4: playhead, scrolling, the hold after a touch */
    if (u->dirty) { flags[0] = 1; u->last_draw = now; }
}

/* ------------------------------------------------------------------ browsing */
static void browse(struct pv_ui *u) {
    u->menu = 0;
    if (u->scanning) { u->mode = V_BROWSE; u->dirty = 1; return; }   /* one scan at a time (review R-1) */
    u->mode = V_BROWSE;
    scopy(u->last_load, u->folder, sizeof u->last_load);      /* the browser reopens in the last folder browsed */
    u->list_top = 0;
    u->bsel = 0;
    u->list_count = 0;
    u->scanning = 1;
    BROWSE_WAV(SESSION, u->folder);
    u->dirty = 1;
}
static void folder_up(struct pv_ui *u) {
    unsigned n = slen(u->folder);
    while (n && u->folder[n - 1] != '\\') n--;
    if (n) n--;                                                /* drop the separator too */
    u->folder[n] = 0;
}
/* Load: a folder opens, a file loads into the selected pad (blackbox: "Load a directory to see its contents"). */
static void browse_load(struct pv_ui *u) {
    if (u->scanning || u->bsel >= u->list_count) return;
    u->tmp[0] = 0;
    if (!LIST_GET(FILE_LIST, u->bsel, u->tmp)) return;
    if (card_locked(u)) return;
    if (u->tmp[0] != '\\' && rec_locked(u, u->sel)) return;   /* a file: not into the recording pad (review I4) */
    u->want[0] = 0;
    if (u->tmp[0] == '\\') {                                   /* a folder: "\name" */
        sappend(u->folder, u->tmp, sizeof u->folder);
        browse(u);
        return;
    }
    char path[256];
    scopy(path, u->folder, sizeof path);
    sappend(path, "\\", sizeof path);
    sappend(path, u->tmp, sizeof path);
    u->ext[u->sel].start = 0; u->ext[u->sel].len = 0;         /* another file: Start 0, Length the whole file */
    pad_load_own(u, u->sel, path, u->tmp, 1u);
    scopy(u->last_load, u->folder, sizeof u->last_load);      /* the next empty pad's Load opens here (2c) */
    if (u->qload & QL_ON) { u->qload &= (uint8_t)~QL_ON; u->mode = V_GRID; }   /* 7d: Quick Load returns to the pads */
    else wave_open(u, V_GRID);                                /* loading opens Waveform (blackbox; phase 4) */
    u->dirty = 1;
}
/* B, or the file name in a pad screen: the browser in the pad's own folder with its file selected; a pad with
 * no file opens the browser where it was. */
FN2 static void open_file_screen(struct pv_ui *u) {
    struct pv_pad4 *p = &u->pad[u->sel];
    if (card_locked(u)) return;
    u->want[0] = 0;
    u->qload &= (uint8_t)~QL_ON;                              /* 7d: B and the name open the pad's own folder */
    if (p->path[0]) {
        unsigned n = slen(p->path), k = n;
        while (k && p->path[k - 1] != '\\') k--;
        if (k > 1) {                                           /* folder = the path up to its last separator */
            unsigned f = k - 1 < sizeof u->folder ? k - 1 : sizeof u->folder - 1;
            for (unsigned j = 0; j < f; j++) u->folder[j] = p->path[j];
            u->folder[f] = 0;
            scopy(u->want, p->path + k, sizeof u->want);
        }
    }
    browse(u);
}
/* 7d Quick Load (2026-12-04): LOAD under ARM opens the browser for the selected pad, empty or loaded, in
 * the folder last browsed (not the pad's own, unlike B); a file loaded returns to the pads (browse_load). */
FN2 static void qload_open(struct pv_ui *u) {
    u->qload |= QL_LIT;
    if (u->sel >= PV_PADS) u->sel = 0;
    if (card_locked(u) || u->rec[u->sel].phase != RP_NONE) return;   /* as Load and Record's Load */
    scopy(u->folder, u->last_load[0] ? u->last_load : "\\Samples", sizeof u->folder);
    u->want[0] = 0;
    u->qload |= QL_ON;
    browse(u);
}
static int box_hit(int x, int y, int bx, int by, int bw, int bh);
/* ------------------------------------------------------------------ file actions (2c)
 * A file action closes the streams of the pads using its file, waits until they are closed (never a write to a
 * file that a stream reads), then hands one job to the card task (pads_dispatch runs it; a copy runs in pieces
 * over several card passes, so takes and pads keep streaming). pads_tick finishes it. */
static uint8_t *app_of(struct pv_ui *u) { return u->punch ? u->punch - PUNCH_IN_APP : 0; }

static void act_start(struct pv_ui *u, unsigned act, const char *src, const char *dst, uint32_t mask, uint32_t flags) {
    if (rec_busy(u)) { msg(u, "A pad is recording"); u->menu = 0; u->dirty = 1; return; }   /* a pad recording may hold the file's
                                                                  pad (review 2026-11-27 M6) */
    u->act = act;
    scopy(u->act_src, src, sizeof u->act_src);
    scopy(u->act_dst, dst, sizeof u->act_dst);
    u->act_mask = mask;
    for (unsigned i = 0; i < PV_PADS; i++) if (((mask >> i) & 1u) && u->pad[i].state) pad_close(u, i);
    u->job.flags = flags;
    prev_stop(u);
    u->act_state = 1;
    u->act_since = GET_TICK();
    u->menu = 0;
    u->dirty = 1;
}
static void job_publish(struct pv_ui *u, unsigned op, const char *src, const char *dst, uint32_t flags) {
    u->job.op = op;
    u->job.flags = flags;
    scopy(u->job.src, src, sizeof u->job.src);
    scopy(u->job.dst, dst ? dst : "", sizeof u->job.dst);
    u->job.err = 0; u->job.bytes = 0;
    __asm__ volatile("" ::: "memory");
    u->job.req = u->job.req + 1u;                              /* last: the card task reads the job after */
}
static int job_busy(struct pv_ui *u) { return u->job.req != u->job.done; }

/* Pads that kept their file but lost their stream for the action open again on path. */
static void reopen(struct pv_ui *u, uint32_t mask, const char *path) {
    for (unsigned i = 0; i < PV_PADS; i++)
        if ((mask >> i) & 1u) pad_load(u, i, path, base_name(path));
}
static void rescan(struct pv_ui *u, const char *select) {   /* the folder again, select highlighted after */
    if (u->mode != V_BROWSE || u->scanning) return;
    browse(u);
    scopy(u->want, select, sizeof u->want);
}

/* A file action failed: with the number of its error (FatFs: 1 card, 4-5 not found, 7 refused, 8 exists, 9 file no longer
 * valid; ours, 101 on: 102 not all written, 106 not a file a pad plays, 107 file shorter than it says). */
FN3 static void fail_box(struct pv_ui *u, int err) {
    banner(u, "File action failed ", (unsigned)(err < 0 ? 100 - err : err), "");
#if TANZ_CPULOG                                               /* test builds: and stock's card error counts */
    static const char nm[6][5] = {" crc", " to", " rx", " tx", " nr", " na"};
    static const uint8_t at[6] = {SDS_CRC, SDS_TIMEOUT, SDS_OVERRUN, SDS_UNDERRUN, SDS_NOTREADY, SDS_NOANSWER};
    char *q = put(u->banner, "E");
    q = fmt_u(q, (uint32_t)(err < 0 ? 100 - err : err));
    for (unsigned k = 0; k < 6u; k++) { uint32_t n = SD_STATS[at[k]]; q = put(q, nm[k]); q = fmt_u(q, n > 999u ? 999u : n); }
    *q = 0;
#endif
}
#if TANZ_CPULOG
/* Test builds: how long a file action took, the wait for the pads' files to close included. */
FN3 static void time_box(struct pv_ui *u) {
    char *q = fmt_u(u->banner, u->job.bytes / 1024u);
    q = put(q, " KB in ");
    q = fmt_u(q, (GET_TICK() - u->act_since) / 2u);           /* 2,000 ticks a second (Firmware facts) */
    put(q, " ms");
    u->banner_until = (GET_TICK() + 2u * PV_BOX_MS) | 1u;
}
#endif
static void pack_step(struct pv_ui *u);
static void act_finish(struct pv_ui *u) {
    int err = u->job.err;
    unsigned act = u->act;
    u->act_err = (uint32_t)err;
    if (act == ACT_PACK) { pack_step(u); return; }
    u->act = ACT_NONE; u->act_state = 0;
    if (!err && (act == ACT_TRIM || act == ACT_SAVE || act == ACT_NORM || act == ACT_SAVEAS)   /* 6i: a file rewritten
                                                                 under the */
        && (path_eq(u->pk_path, u->act_src) || path_eq(u->pk_path, u->act_dst)))   /* Waveform's path: its picture is */
        u->pk_path[0] = 0;                                    /* read again (until 6h it kept the old file's; review
                                                                 2026-12-02 I-2) */
    switch (act) {
    case ACT_SAVEAS:                       /* the selected pad moves to the copy if it was the file (blackbox) */
        if (err) { reopen(u, u->act_mask, u->act_dst); break; }
        if (u->pad[u->sel].path[0] && path_eq(u->pad[u->sel].path, u->act_src)) u->act_mask |= 1u << u->sel;
        reopen(u, u->act_mask, u->job.dst);
        rescan(u, base_name(u->job.dst));
        break;
    case ACT_RENAME:                       /* every pad using it follows (blackbox) */
        reopen(u, u->act_mask, err ? u->act_src : u->act_dst);
        if (!err) rescan(u, base_name(u->act_dst));
        break;
    case ACT_DELETE:                       /* the selected pad is cleared as CLR; other pads show "missing" */
        if (err) { reopen(u, u->act_mask, u->act_src); break; }
        for (unsigned i = 0; i < PV_PADS; i++) {
            if (!((u->act_mask >> i) & 1u)) continue;
            if (i == u->sel) { u->pad[i].path[0] = 0; u->pad[i].name[0] = 0; u->pad[i].failed = 0; pad_defaults(&u->pad[i], i); u->excl[i] = 0; ext_defaults(u, i); send_set(u, i); }
            else u->pad[i].failed = 2;
        }
        u->save_dirty = 1;
        rescan(u, "");
        break;
    case ACT_TOSAMPLES:
        if (!err) msg(u, "Copied");
        break;
    case ACT_TRIM: case ACT_SAVE: case ACT_NORM:   /* the pads reload the file; after Trim the selected pad plays all
                                              of it (Start 0); after any, Waveform shows (blackbox Save) */
        if (!err && act == ACT_TRIM) { u->ext[u->sel].start = 0; u->ext[u->sel].len = 0; send_ext(u, u->sel); u->save_dirty = 1; }
        reopen(u, u->act_mask, u->act_src);
        if (!err && u->mode == V_BROWSE) wave_open(u, V_GRID);
        break;
    case ACT_NEWDIR: case ACT_FRENAME: case ACT_FDELETE: case ACT_PASTE: case ACT_FCOUNT: folder_done(u, act, err); break;
    default: break;
    }
    if (err == -8 && act == ACT_NORM) msg(u, "Silent file");   /* 6r: nothing to raise; the file is unchanged */
    else if (err) fail_box(u, err);
#if TANZ_CPULOG
    else if (u->job.bytes) time_box(u);
#endif
    u->dirty = 1;
}

#define SET_CHUNK 28u                                          /* our chunk with its 8-byte head (set_write) */
/* Screen task, every pass: start the job once the pads are closed; finish it when the card task is done. */
static void act_tick(struct pv_ui *u, uint32_t now) {
    if (u->act_state == 1) {
        int open = 0;
        for (unsigned i = 0; i < PV_PADS; i++) if (((u->act_mask >> i) & 1u) && pad_open(i)) open = 1;
        if (prev_open()) open = 1;                             /* 7a: the preview may read the file */
        if (open && now - u->act_since < ACT_CLOSE_MS) return;
        if (open) {                                            /* never write a file a stream may still read */
            if (u->act == ACT_FRENAME) folder_done(u, ACT_FRENAME, 1);
            else reopen(u, u->act_mask, u->act_src);
            u->act = ACT_NONE; u->act_state = 0; msg(u, "File action running");
            return;
        }
        u->act_state = 2;
        switch (u->act) {
        case ACT_SAVEAS:                   /* the pad's own file: written with its settings, as Save (2026-12-18) */
            if (u->saveas_set) { u->tnorm = 0; u->tscanned = 0; job_publish(u, OP_TRIM, u->act_src, u->act_dst, J_KEEP); }
            else job_publish(u, OP_COPY, u->act_src, u->act_dst, u->job.flags);
            break;
        case ACT_TOSAMPLES: job_publish(u, OP_COPY, u->act_src, u->act_dst, J_UNIQUE); break;
        case ACT_RENAME: job_publish(u, OP_RENAME, u->act_src, u->act_dst, 0); break;
        case ACT_NEWDIR: job_publish(u, OP_NEWDIR, u->act_dst, 0, 0); break;
        case ACT_FRENAME: job_publish(u, OP_RENAME, u->act_src, u->act_dst, 0); break;
        case ACT_FCOUNT: job_publish(u, OP_COUNT, u->act_src, 0, 0); break;
        case ACT_FDELETE: job_publish(u, OP_RMTREE, u->act_src, 0, 0); break;
        case ACT_PASTE: job_publish(u, u->fc_dir ? OP_CPTREE : OP_COPY, u->act_src, u->act_dst, J_UNIQUE); break;
        case ACT_DELETE: job_publish(u, OP_DELETE, u->act_src, 0, 0); break;
        case ACT_TRIM: case ACT_SAVE: case ACT_NORM:
            u->tnorm = u->act == ACT_NORM; u->tscanned = 0;   /* before the job: the card task reads them */
            job_publish(u, OP_TRIM, u->act_src, u->act_dst, 0);
            break;
        default: u->act_state = 0; u->act = ACT_NONE; break;
        }
        return;
    }
    if (u->act_state == 2 && !job_busy(u)) act_finish(u);
}

/* The keyboard (stock name entry), with text; KB_* says what Enter does. */
static void kb_open(struct pv_ui *u, unsigned purpose, const char *src) {
    uint8_t *app = app_of(u);
    if (!app) return;
    scopy(u->kb_src, src, sizeof u->kb_src);
    const char *n = base_name(src);
    unsigned k = 0, dot = slen(n);
    for (unsigned j = 0; n[j] && purpose != KB_FRENAME; j++) if (n[j] == '.') dot = j;  /* the name without its extension (blackbox) */
    for (; k < dot && k + 1 < 64u; k++) u->tmp[k] = n[k];
    u->tmp[k] = 0;
    NE_SET_TEXT(app + NE_IN_APP, u->tmp);
    uint32_t ev[6] = {EV_KEYBOARD, EV_SENDER, 0, 0, 0, 0};
    u->kb = purpose;
    u->kb_seen = 0;
    u->menu = 0;
    POST_UP(u->view, ev);
}
static int name_exists(struct pv_ui *u, const char *name) {   /* in the folder listed now */
    char b[256];                                               /* LIST_GET fills 255 bytes */
    for (unsigned j = 0; j < u->list_count && j < 512u; j++) {
        b[0] = 0;
        if (!LIST_GET(FILE_LIST, j, b)) break;
        if (path_eq(b, name)) return 1;
    }
    return 0;
}
/* The keyboard closed and the Pads page shows again: Enter with a name acts; Cancel does nothing. */
static void kb_done(struct pv_ui *u) {
    unsigned purpose = u->kb;
    u->kb = KB_NONE;
    uint8_t *app = app_of(u);
    char name[256];                                            /* GetText may fill as much (stock passes 256) */
    name[0] = 0;
    if (!app || !NE_GET_TEXT(app + NE_IN_APP, name) || !name[0]) return;
    name[63] = 0;
    unsigned n = slen(name), lead = 0;                         /* spaces and dots at the ends removed: a name */
    while (n && (name[n - 1] == ' ' || name[n - 1] == '.')) name[--n] = 0;   /* ending in a space left no file */
    while (name[lead] == ' ') lead++;                          /* on the unit (2c-c, 2026-11-19) */
    if (lead) for (unsigned k = 0; k + lead <= n; k++) name[k] = name[k + lead];
    if (!name[0]) return;                                      /* nothing left: as Cancel */
    char dir[256];                                             /* the file's folder */
    scopy(dir, u->kb_src, sizeof dir);
    unsigned cut = (unsigned)(base_name(u->kb_src) - u->kb_src);
    dir[cut ? cut - 1u : 0u] = 0;
    int isdir = purpose == KB_NEWDIR || purpose == KB_FRENAME;
    if (!isdir) sappend(name, ".wav", sizeof name);
    char dst[256];
    if (slen(dir) + 1u + slen(name) > 250u) { msg(u, "Path too long"); return; }
    join(dst, dir, name);
    if (path_eq(dst, u->kb_src)) return;
    if (card_locked(u) || u->act) return;
    if (isdir) {                                               /* 7a */
        char ln[260];
        scopy(ln, "\\", sizeof ln);
        sappend(ln, name, sizeof ln);
        if (name_exists(u, ln)) msg(u, "Name already exists");
        else if (purpose == KB_NEWDIR) act_start(u, ACT_NEWDIR, "", dst, 0, 0);
        else { char src[256]; scopy(src, u->kb_src, sizeof src); folder_rename(u, src, dst); }
        u->dirty = 1;
        return;
    }
    if (purpose == KB_RENAME) {
        if (name_exists(u, name)) { msg(u, "Name already exists"); return; }
        act_start(u, ACT_RENAME, u->kb_src, dst, pads_using(u, u->kb_src), 0);
    } else if (purpose == KB_SAVEAS) {
        if (name_exists(u, name)) {                            /* ours asks first (the blackbox overwrites) */
            scopy(u->act_src, u->kb_src, sizeof u->act_src);
            scopy(u->act_dst, dst, sizeof u->act_dst);
            scopy(u->confirm_text, "Overwrite File?", sizeof u->confirm_text);
            u->confirm = CF_OVERWRITE;
        } else { saveas_prep(u, u->kb_src); act_start(u, ACT_SAVEAS, u->kb_src, dst, 0, 0); }
    }
    u->dirty = 1;
}

static void menu_item(struct pv_ui *u, unsigned k) {
    char name[256], path[256];                                 /* LIST_GET fills 255 bytes */
    if ((fm_off(u) >> k) & 1u) return;
    if (card_locked(u)) return;
    if (k >= FM_NEWDIR || !hl_file(u, name)) { folder_item(u, k); return; }
    join(path, u->folder, name);
    switch (k) {
    case FM_SAVEAS: kb_open(u, KB_SAVEAS, path); break;
    case FM_RENAME: kb_open(u, KB_RENAME, path); break;
    case FM_TRIM:                                              /* phase 4: cuts the file to Start ... Start + Length */
    case FM_SAVE:                                              /* phase 5: the file with its Beat Count (ACID chunk) */
    case FM_NORM:                                              /* 6r: Save, with the whole file's loudest sample at
                                                                 -1 dB (2026-12-02; Bento: whole file) */
        scopy(u->confirm_text, k == FM_TRIM ? "Trim and Save?" : k == FM_NORM ? "Normalize & Save?" : "Overwrite File?",
              sizeof u->confirm_text);
        scopy(u->act_src, path, sizeof u->act_src);
        u->trim_s = k == FM_TRIM ? u->ext[u->sel].start : 0u;   /* read now: the pad's stream closes for the job */
        u->trim_n = k == FM_TRIM ? ext_len(u, u->sel) : pad_frames(u->sel);
        u->tacid = eff_beats(u, u->sel, u->trim_n);
        set_snap(u, k == FM_TRIM);
        u->confirm = k == FM_TRIM ? CF_TRIM : k == FM_NORM ? CF_NORM : CF_SAVE;
        u->menu = 0;
        break;
    case FM_DELETE: {
        char *q = put(u->confirm_text, "Del ");
        unsigned j = 0, dot = slen(name);
        for (unsigned m = 0; name[m]; m++) if (name[m] == '.') dot = m;
        for (; j < dot && j < 12u; j++) q[j] = name[j];        /* the name without extension, 12 characters */
        put(q + j, "?");
        scopy(u->act_src, path, sizeof u->act_src);
        u->confirm = CF_DELETE;
        u->menu = 0;
        break;
    }
    case FM_TOSAMPLES: {
        if (path_eq(u->folder, "\\Samples")) { msg(u, "Already in Samples"); u->menu = 0; break; }   /* already there */
        char dst[256];
        join(dst, "\\Samples", name);
        act_start(u, ACT_TOSAMPLES, path, dst, 0, J_UNIQUE);
        break;
    }
    default: break;
    }
    u->dirty = 1;
}

static void confirm_press(struct pv_ui *u, int x, int y) {
    unsigned what = u->confirm;
    u->confirm = CF_NONE;
    u->dirty = 1;
    if (!(x >= 240 && x < 300 && y >= ROW_Y(189) && y < ROW_Y(189) + 40)) return;   /* elsewhere: cancel */
    if (card_locked(u) || u->act) return;
    if (what == CF_FDELETE) {                                 /* checked again: the pads may have changed */
        if (pads_under(u, u->act_src)) msg(u, "Folder in use");
        else { char src[256]; scopy(src, u->act_src, sizeof src); act_start(u, ACT_FDELETE, src, "", 0, 0); }
    }
    else if (what == CF_DELETE) act_start(u, ACT_DELETE, u->act_src, "", pads_using(u, u->act_src), 0);
    else if (what == CF_TRIM || what == CF_SAVE || what == CF_NORM) {   /* every pad using the file closes first */
        char src[256], dst[256];
        scopy(src, u->act_src, sizeof src);
        scopy(dst, src, sizeof dst);
        sappend(dst, ".tmp", sizeof dst);
        if (slen(dst) > 250u || !u->trim_n) return;
        act_start(u, what == CF_TRIM ? ACT_TRIM : what == CF_NORM ? ACT_NORM : ACT_SAVE, src, dst, pads_using(u, src), 0);
    }
    else if (what == CF_OVERWRITE) {                           /* pads reading the old file close first */
        char src[256], dst[256];
        scopy(src, u->act_src, sizeof src);
        scopy(dst, u->act_dst, sizeof dst);
        saveas_prep(u, src);
        act_start(u, ACT_SAVEAS, src, dst, pads_using(u, dst), J_OVERWRITE);
    }
}

static void browse_press(struct pv_ui *u, int x, int y) {
    if (u->confirm) { confirm_press(u, x, y); return; }
    if (u->act) return;                                        /* a file action runs */
    if (u->menu) {                                             /* an item, or a tap elsewhere closes the menu */
        for (unsigned k = 0; k < FM_COUNT; k++) {
            int r[4];
            fm_rect(k, r);
            if (box_hit(x, y, r[0], r[1], r[2], r[3])) { menu_item(u, k); return; }
        }
        u->menu = 0;
        u->dirty = 1;
        return;
    }
    if (y >= TB_Y) {
        unsigned b = (unsigned)x / 64u;
        if (b == 0) u->mode = V_GRID;                          /* <- */
        else if (b == 1) {                                     /* ^: the folder above (review I-2) */
            if (!u->scanning && !card_locked(u)) {             /* as the blackbox (spec, File browser, fifth */
                const char *leaf = base_name(u->folder);       /* pass): the folder just left is selected; at */
                u->want[0] = 0;                                /* the root the root is listed again, first row */
                if (leaf[0]) { u->want[0] = '\\'; scopy(u->want + 1, leaf, sizeof u->want - 1); }
                folder_up(u);
                browse(u);
            }
        } else if (b == 2) u->menu = 1;                        /* File */
        else if (b == 4) browse_load(u);                       /* Load */
        else if (b == 3 && !u->scanning) prev_toggle(u);       /* Play (7a) */
    } else if (!u->scanning && u->list_count && x >= 18 && x < 302) {   /* a row: select it */
        for (unsigned j = u->bsel >= 4u ? u->bsel - 4u : 0u; j < u->list_count && j <= u->bsel + 4u; j++) {
            int ry = list_row_y(u, j);
            if (ry >= 0 && ry <= LR_TOP && y >= ry && y < ry + LR_H) { u->bsel = j; break; }
        }
    }
    u->dirty = 1;
}

/* ------------------------------------------------------------------ settings */
static unsigned row_setting(struct pv_ui *u) {
    unsigned pg = u->page < P_COUNT ? u->page : P_MAIN;
    return u->row < PAGE_ROWS ? page_rows[pg][u->row] : S_COUNT;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void set_level(struct pv_ui *u, unsigned i, int db10) {
    struct pv_pad4 *p = &u->pad[i];
    int16_t l = (int16_t)clampi(db10, LV_MIN, LV_MAX);
    if (l == p->db10) return;
    p->db10 = l;
    send_set(u, i);
    u->save_dirty = 1;
    u->dirty = 1;
}
/* Phase 4. A fade knob step is 5 of 1,000 (0.5%); the blackbox steps 0.1% with a speed factor. */
static void set_fade(struct pv_ui *u, unsigned i, int out, int d) {
    struct pv_ext4 *x = &u->ext[i];
    uint16_t *v = out ? &x->fout : &x->fin;
    uint16_t nv = (uint16_t)clampi((int)*v + d * 5, 0, (int)PV_FADE_MAX);
    if (nv == *v) return;
    *v = nv;
    send_ext(u, i);
    u->save_dirty = 1;
    u->dirty = 1;
}
/* Start or Length by d knob steps. A step is the detail view's samples per pixel, rounded down (one screen pixel); the
 * first turn snaps the value to a multiple of the step (spec, Waveform screen, Knobs). Start 0 to the file length; Start +
 * Length within the file; Length at least 4 frames (the blackbox's shortest loop). */
static void set_point(struct pv_ui *u, unsigned i, int is_len, int d) {
    struct pv_ext4 *x = &u->ext[i];
    uint32_t flen = pad_frames(i);
    if (!flen) return;                                        /* not open: its length is not known */
    int32_t step = u->wpad == i && u->wspp >= 1.0f ? (int32_t)u->wspp : (int32_t)(flen / 316u ? flen / 316u : 1u);
    int32_t v = is_len ? (int32_t)ext_len(u, i) : (int32_t)x->start;   /* files under 2^31 frames (12 hours) */
    int32_t b = v - v % step;
    v = d > 0 ? b + d * step : (v % step ? b + (d + 1) * step : b + d * step);
    uint32_t start = x->start, len = ext_len(u, i);
    if (is_len) {
        int32_t mx = (int32_t)(flen - start);
        len = (uint32_t)(v < 4 ? (mx < 4 ? mx : 4) : v > mx ? mx : v);
    } else {
        int32_t mx = (int32_t)flen - 4;
        start = (uint32_t)(v < 0 ? 0 : v > mx ? (mx > 0 ? mx : 0) : v);
        if (start + len > flen) len = flen - start;           /* Length shortens so the part stays in the file */
    }
    if (start == x->start && len == ext_len(u, i)) return;
    x->start = start;
    x->len = start == 0 && len >= flen ? 0u : len;            /* the whole file is stored as 0 */
    send_ext(u, i);
    u->save_dirty = 1;
    u->dirty = 1;
}
/* Phase 5: the Beat Count Save writes: the setting, or for Auto the frames' length in beats at the tempo now, rounded as
 * the audio side's Auto (spec, Loop length on the clock). 0 when the tempo is not known. */
static uint32_t eff_beats(struct pv_ui *u, unsigned i, uint32_t frames) {
    if (u->ext[i].beats) return u->ext[i].beats;
    uint32_t spb = PV_XPORT->bar_samples / 4u;
    if (!spb || !frames) return 0;
    float b = (float)frames / (float)spb;
    uint32_t nb;
    if (b < 2.0f) nb = (uint32_t)(b + 0.5f);
    else {
        uint32_t pw = 1;
        while (pw * 2u <= (uint32_t)b && pw < PV_BEATS_MAX) pw *= 2u;
        nb = (uint32_t)(b / (float)pw + 0.5f) * pw;
    }
    return nb < 1u ? 1u : nb > PV_BEATS_MAX ? PV_BEATS_MAX : nb;
}
static void change(struct pv_ui *u, int d) {
    struct pv_pad4 *p = &u->pad[u->sel];
    switch (row_setting(u)) {
    case S_TRACK: if (rec_locked(u, u->sel)) return;          /* its recording keeps its track (review I4) */
        p->track = (uint8_t)clampi((int)p->track + d, 0, (int)PV_TRACKS - 1);
        if ((u->arm >> u->sel) & 1u) arm_set(u, u->sel, 1);    /* arm model: it takes its new track's arm */
        break;
    case S_LAUNCH: {                                       /* in the blackbox order: Trigger, Gate, Toggle */
        int k = 0;
        for (unsigned j = 0; j < M_COUNT; j++) if (mode_order[j] == p->mode) k = (int)j;
        p->mode = mode_order[clampi(k + d, 0, (int)M_COUNT - 1)];
        break;
    }
    case S_QUANT: p->quant = (uint8_t)clampi((int)p->quant + d, 0, (int)PV_QUANTS - 1); break;
    case S_LOOP: p->loop = d > 0; break;
    case S_EXCL: u->excl[u->sel] = (uint8_t)clampi((int)u->excl[u->sel] + d, 0, (int)PV_EXCL_MAX); break;
    case S_RECMON: {                                        /* as Load and Record's Rec Mon: On, Auto, Off */
        if (rec_locked(u, u->sel)) return;
        static const uint8_t ord[3] = {REC_MON_ON, REC_MON_AUTO, REC_MON_OFF};
        struct pv_rec4 *r = &u->rec[u->sel];
        int k = 0;
        for (int j = 0; j < 3; j++) if (ord[j] == r->mon) k = j;
        r->mon = ord[clampi(k + d, 0, 2)];
        break;
    }
    case S_LEVEL: set_level(u, u->sel, (int)p->db10 + d * 5); return;
    case S_FADEIN: case S_FADEOUT: set_fade(u, u->sel, row_setting(u) == S_FADEOUT, d); return;
    case S_START: case S_LEN: set_point(u, u->sel, row_setting(u) == S_LEN, d); return;
    case S_BEATS: {                                       /* Auto, 1-512 (phase 5) */
        struct pv_ext4 *x = &u->ext[u->sel];
        x->beats = (uint16_t)clampi((int)x->beats + d, 0, (int)PV_BEATS_MAX);
        send_ext(u, u->sel);
        u->save_dirty = 1; u->dirty = 1;
        return;
    }
    case S_SYNC: {                                        /* in the blackbox list's order */
        struct pv_ext4 *x = &u->ext[u->sel];
        int k = 0;
        for (unsigned j = 0; j < PV_SYNCS; j++) if (sync_order[j] == x->sync) k = (int)j;
        x->sync = sync_order[clampi(k + d, 0, (int)PV_SYNCS - 1)];
        send_ext(u, u->sel);
        u->save_dirty = 1; u->dirty = 1;
        return;
    }
    default: return;
    }
    send_set(u, u->sel);
    u->save_dirty = 1;
    u->dirty = 1;
}
/* A tap selects a row (as the blackbox and the stock lists); a knob other than knob 1 changes its value. */
static void settings_tap(struct pv_ui *u, int x, int y) {
    if (y < TB_H) {                                        /* page buttons */
        unsigned k = (unsigned)x / 106u;
        if (k < P_COUNT) { u->page = k; u->row = 0; }
        u->dirty = 1;
        return;
    }
    if (u->page == P_MAIN) {                               /* knob page: a tap moves the focus to that knob */
        if (y < ROW_Y(199) || y > ROW_Y(60)) return;
        unsigned col = (unsigned)x / 80u, row = y >= ROW_Y(129) ? 0u : 1u, k = col * 2u + row;
        if (col < 4u && k < MAIN_N && main_knobs[k] < S_COUNT) { u->kfocus = k; u->khalf = col / 2u; }
        u->dirty = 1;
        return;
    }
    if (y > SR_Y0 + SR_H) return;
    int k = (SR_Y0 + SR_H - 1 - y) / SR_PITCH;
    if (k < 0 || k >= SR_ROWS) return;
    k += (int)list_top(u);
    if (k >= (int)PAGE_ROWS) return;
    unsigned pg = u->page < P_COUNT ? u->page : P_MAIN;
    if (page_rows[pg][k] >= S_COUNT) return;
    u->row = (uint32_t)k;
    u->dirty = 1;
}

/* The bar of the pad screens: the grid icon picks a pad, the name opens the pad's file, the right button is
 * Done (parameter pages) or Load (Load and Record). */
static int padbar_tap(struct pv_ui *u, int x, int y) {
    if (y < TB_Y) return 0;
    if (x < 39) { if (u->mode != V_PICK) u->back = u->mode; u->mode = u->mode == V_PICK ? u->back : V_PICK; }
    else if (u->mode == V_LOADREC) {                           /* recording mode x 39-114 (phase 3); Load */
        unsigned ph = u->rec[u->sel].phase;
        if (x >= 116 && !card_locked(u) && ph == RP_NONE) {   /* the last folder browsed, else
                                                                  Samples (2c); not while recording (Load blank) */
            scopy(u->folder, u->last_load[0] ? u->last_load : "\\Samples", sizeof u->folder);
            u->want[0] = 0;
            u->qload &= (uint8_t)~QL_ON;                       /* 7d: Load and Record's Load opens Waveform */
            browse(u);
        }
    }
    else if (x < 87) {                                         /* pad mode: Load and Record, also on a loaded pad: a
                                                                  new recording replaces its file (recording design R3,
                                                                  the blackbox's New Rec; one pad mode, no popup) */
        if (u->pad[u->sel].path[0] && u->rec[u->sel].phase == RP_NONE) {   /* rule (a) dropped (2026-12-01):
                                                                  a track with takes records pads too */
            if (card_locked(u)) return 1;                      /* not while a take records (review I7) */
            newrec_clear(u, u->sel);
        }                              /* New Rec: the pad stops, its file is released and
                                                                  its name cleared at once (blackbox; 2026-11-26) */
        u->mode = V_LOADREC; u->lrow = 0; u->dirty = 1;
    }
    else if (x < 273) open_file_screen(u);
    else if (u->pad[u->sel].state == 2) {                      /* trigger: note-on now, note-off at the lift */
        u->trig_lit = 1;
        launch(u, u->sel, 1);
    }
    u->dirty = 1;
    return 1;
}

#define T_PIECE 64512u            /* a piece of a file job (job_trim) */
/* Pieces of T_PIECE a card-task pass moves: 8 (0.5 MB) while nothing plays or records, else 2, so a stream never waits
 * long for its next block (it holds 3 s ahead). Until 2026-12-19: 8 pieces of 4 KB, and file actions were very slow. */
static unsigned job_pieces(void) {
    return (PV_STATUS->playing & 0xffffu) || PV_STATUS->recording || (PV_TRK->flags & PV_F_PLAYING) ? 2u : 8u;
}
#include "pads_wave_m4.h"                                  /* the Waveform screen (phase 4) */

/* ------------------------------------------------------------------ touch, knobs, page events */
static int box_hit(int x, int y, int bx, int by, int bw, int bh) { return x >= bx && x < bx + bw && y >= by && y < by + bh; }

static void level_drag(struct pv_ui *u, int y) {
    if (!u->drag_on) return;                                  /* also an empty pad's level (2026-11-30) */
    int span = LB_H - LB_CLIP - 3;
    set_level(u, u->sel, u->drag_db0 + ((y - (int)u->drag_y0) * (LV_MAX - LV_MIN)) / span);
}

static void v_press(uint8_t *view, int *pt, unsigned id) {   /* id: the touch (App::HandleTouch passes it, read) */
    struct pv_ui *u = (struct pv_ui *)view;
    int x = pt[0], y = pt[1];
    if (u->mode == V_WAVE) { if (!padbar_tap(u, x, y)) wave_press(u, x, y, id); return; }
    if (u->mode == V_BROWSE) { browse_press(u, x, y); return; }
    if (u->mode == V_SETTINGS) {
        if (!padbar_tap(u, x, y)) settings_tap(u, x, y);
        return;
    }
    if (u->mode == V_LOADREC) {
        if (padbar_tap(u, x, y)) return;
        unsigned top = lr_top(u);
        for (unsigned k = 0; k < LR_SHOWN && top + k < LR_ROWS; k++)   /* a tap selects a row (as the lists) */
            if (y >= ROW_Y(110 + (int)k * 30 + 27) && y <= ROW_Y(110 + (int)k * 30)) { u->lrow = top + k; u->dirty = 1; }
        return;
    }
    if (u->mode == V_PICK) {
        if (padbar_tap(u, x, y)) return;                       /* the grid icon again closes it */
        for (unsigned i = 0; i < PV_PADS; i++) {
            int r[4];
            pick_rect(i, r);
            if (!box_hit(x, y, r[0], r[1], r[2], r[3])) continue;
            u->sel = i;
            u->row = 0;
            u->mode = u->back == V_LOADREC && !u->pad[i].path[0] ? V_LOADREC : V_SETTINGS;
            if (u->back == V_WAVE && u->pad[i].path[0]) wave_open(u, u->wback);   /* Waveform shows the picked pad */
            u->dirty = 1;
            return;
        }
        return;
    }
    if (x >= GRID_W) {                                         /* the side panel */
        if (u->panel == 2u) {                                  /* ARM: the selected pad armed, or disarmed if armed */
            if (y >= 166 && y < 166 + CELL_H) {
                u->arm_lit = 1;
                unsigned i = u->sel < PV_PADS ? u->sel : 0u;
                if ((u->arm >> i) & 1u) arm_set(u, i, 0);
                else if (pad_armable(u, i)) arm_set(u, i, 1);
            } else if (y >= QL_Y && y < QL_Y + CELL_H) {       /* 7d Quick Load (2026-12-04): the selected pad,
                                                                 empty or loaded, takes a file from the folder last
                                                                 browsed (not the pad's own); a load returns here */
                qload_open(u);
            }
#if PV_CYCLE_TEST
            else if (y >= 0 && y < QL_Y) cy_tap(u);           /* 6q: below LOAD, the record-cycle test */
#endif
                                                              /* 7g: the trigger is built only for test builds
                                                                 (Tanzanite alpha 1: users could start it by accident) */
        } else if (u->panel) {                                        /* clipboard buttons, level with the pad rows */
            for (unsigned k = 0; k < CB_COUNT; k++)
                if (y >= 166 - (int)k * 55 && y < 166 - (int)k * 55 + CELL_H) {
                    u->cb_lit = k; u->cb_until = 1u;
                    clipboard(u, k);
                }
        } else { u->drag_on = 1; u->drag_y0 = (uint32_t)y; u->drag_db0 = u->pad[u->sel].db10; }   /* no jump */
        u->dirty = 1;
        return;
    }
    for (unsigned i = 0; i < PV_PADS; i++) {
        int r[4];
        cell_rect(i, r);
        if (!box_hit(x, y, r[0], r[1], r[2], r[3])) continue;
        struct pv_pad4 *p = &u->pad[i];
        u->sel = i;
        if (u->rec[i].phase != RP_NONE) rec_end(u, i, PV_RA_END);   /* a tap on a recording pad ends it */
        else if (p->state == 2) launch(u, i, 1);               /* an empty pad is only selected (blackbox) */
        u->dirty = 1;
        return;
    }
}

/* Drag (slot 5; stock passes the point as for a press, read: UIScrollView::OnDrag; it finds the press target by
 * its id, so the view is a child of the root: pads_construct). The level follows the finger up and down
 * wherever it goes, as a stock fader. */
static void v_drag(uint8_t *view, int *pt, unsigned id) {
    struct pv_ui *u = (struct pv_ui *)view;
    if (u->mode == V_WAVE) wave_drag(u, pt[0], pt[1], id);
    if (u->mode == V_GRID && u->drag_on) level_drag(u, pt[1]);
}

/* Release (slot 6): ends a Gate pad held down. */
static void v_release(uint8_t *view, int *pt, unsigned id) {
    struct pv_ui *u = (struct pv_ui *)view;
    (void)pt;
    if (u->mode == V_WAVE) wave_release(u, id);
    unsigned i = u->gate_pad;
    u->gate_pad = PV_PADS;
    u->drag_on = 0;
    if (u->trig_lit) { u->trig_lit = 0; u->dirty = 1; }
    if (u->cb_until) { u->cb_until = 0; u->dirty = 1; }     /* the clipboard button greys on release */
    if (u->arm_lit) { u->arm_lit = 0; u->dirty = 1; }       /* ARM too */
    if (u->qload & QL_LIT) { u->qload &= (uint8_t)~QL_LIT; u->dirty = 1; }   /* LOAD too (7d) */
    if (i < PV_PADS && u->pad[i].state == 2 && u->pad[i].mode == M_GATE) launch(u, i, 0);   /* grid or trigger */
}

/* Knob turn in steps: about 10 degrees a step (455 units are 20 degrees, measured: emulator), per knob. */
static int knob_steps(struct pv_ui *u, unsigned knob, int d) {
    int32_t *acc = &u->knob_accs[knob & 3u];
    if ((*acc < 0 && d > 0) || (*acc > 0 && d < 0)) *acc = 0;   /* turning back: the first step counts in full */
    *acc += d;
    int k = *acc / 228;
    *acc -= k * 228;
    return k;
}

static void v_broadcast(uint8_t *view, uint16_t *ev) {
    struct pv_ui *u = (struct pv_ui *)view;
    switch (ev[0]) {
    case EV_SHOWN:
        u->shown = 1;
        if (u->kb) kb_done(u);                                  /* back from the keyboard: the browser stays */
        else { u->mode = V_GRID; u->menu = 0; u->confirm = CF_NONE; }
        u->dirty = 1;
        break;
    case EV_HIDDEN: u->shown = 0; break;
    case EV_SCAN_DONE:
        if (u->scanning) {                                      /* in any view (review R-1) */
            u->scanning = 0;
            u->list_count = *(volatile uint32_t *)FILE_LIST;
            u->bsel = 0;
            if (u->want[0])                                     /* opened from a pad: select its file */
                for (unsigned j = 0; j < u->list_count && j < 512u; j++) {
                    u->tmp[0] = 0;
                    if (!LIST_GET(FILE_LIST, j, u->tmp)) break;
                    unsigned k = 0;                         /* card names ignore case (FAT) */
                    while (u->tmp[k] && lower(u->tmp[k]) == lower(u->want[k])) k++;
                    if (!u->tmp[k] && !u->want[k]) { u->bsel = j; break; }
                }
            u->want[0] = 0;
            u->dirty = 1;
        }
        break;
    case EV_KNOB: {
        unsigned knob = ev[6];
        int d = knob_steps(u, knob, (int32_t)((uint32_t)ev[8] | (uint32_t)ev[9] << 16));   /* int32 turn at +16 */
        if (!d) break;
        if (u->mode == V_GRID) {
            if (knob == K_TL) {                                /* across, wrapping (blackbox) */
                u->sel = (uint32_t)(((int)u->sel + d % 16 + 16) % 16);
                u->dirty = 1;
            } else if (knob == K_BL) {                         /* down a column, then the next column, wrapping */
                unsigned k = (u->sel & 3u) * 4u + (3u - (u->sel >> 2));   /* position in column order, top down (6p:
                                                                 row 0 is the bottom row) */
                k = (unsigned)(((int)k + d % 16 + 16) % 16);
                u->sel = (3u - (k & 3u)) * 4u + (k >> 2);
                u->dirty = 1;
            } else if (knob == K_TR) {                         /* the selected pad's level, live */
                if (u->pad[u->sel].path[0]) set_level(u, u->sel, (int)u->pad[u->sel].db10 + d * 5);   /* 0.5 dB a step */
            } else if (knob == K_BR) {                         /* level bar, clipboard (blackbox), ARM (ours) */
                u->panel = (uint32_t)clampi((int)u->panel + (d > 0 ? 1 : -1), 0, 2);
                u->dirty = 1;
            }
        } else if (u->mode == V_WAVE) {                       /* top knobs Start and Length; bottom knobs nothing on a
                                                                 Clip pad (phase 4 design, Knobs) */
            if (knob == K_TL) set_point(u, u->sel, 0, d);
            else if (knob == K_TR) set_point(u, u->sel, 1, d);
        } else if (u->mode == V_BROWSE && u->list_count && !u->scanning) {   /* any knob moves the selection */
            u->bsel = (uint32_t)clampi((int)u->bsel + d, 0, (int)u->list_count - 1);
            u->dirty = 1;
        } else if (u->mode == V_SETTINGS && u->page == P_MAIN) {   /* the knob in that place of the framed half */
            unsigned col = u->khalf * 2u + (knob >= K_TR ? 1u : 0u), row = knob & 1u, k = col * 2u + row;
            if (k < MAIN_N && main_knobs[k] >= S_COUNT && knob >= K_TR) k = (col - 1u) * 2u + row;   /* empty on the
                                                                  right: the one to its left */
            if (k < MAIN_N && main_knobs[k] < S_COUNT) {
                u->kfocus = k;
                if (main_knobs[k] == S_LEVEL) set_level(u, u->sel, (int)u->pad[u->sel].db10 + d * 5);
                else set_fade(u, u->sel, main_knobs[k] == S_FADEOUT, d);
                u->dirty = 1;
            }
        } else if (u->mode == V_LOADREC) {                    /* top knobs the row, bottom knobs its value (spec) */
            if (knob == K_TL || knob == K_TR) { u->lrow = (uint32_t)clampi((int)u->lrow + d, 0, (int)LR_ROWS - 1); u->dirty = 1; }
            else lr_change(u, d > 0 ? 1 : -1);
        } else if (u->mode == V_SETTINGS) {
            if (knob == K_TL || knob == K_TR) {                /* top knobs: the row */
                unsigned pg = u->page < P_COUNT ? u->page : P_MAIN, n = 0;
                while (n < PAGE_ROWS && page_rows[pg][n] < S_COUNT) n++;
                u->row = (uint32_t)clampi((int)u->row + d, 0, n ? (int)n - 1 : 0);
                u->dirty = 1;
            } else change(u, d > 0 ? 1 : -1);                  /* its value */
        }
        break;
    }
    default: break;
    }
}

/* Method table: slots 0-13 as the stock UIView (interface-core.md), 14-16 harmless. */
static const uint32_t pads_vt[17] = {
    (uint32_t)v_collect, (uint32_t)v_draw, (uint32_t)v_nop, V_HITTEST,
    (uint32_t)v_press, (uint32_t)v_drag, (uint32_t)v_release, (uint32_t)v_accepts,
    V_SETRECT, V_SETTAG, V_FINDTARGET, V_SETHIDDEN, V_CHILDEVENT, (uint32_t)v_broadcast,
    (uint32_t)v_zero, (uint32_t)v_zero, (uint32_t)v_zero,
};

/* Instead of PcmStreamer::QueueDelete in Session::DeleteAsset (the takes page's Delete): the take goes, but a file
 * a pad uses stays on the card (review I1; as Clean keeps it, recording design R4). path: as DeleteAsset builds it
 * (project_dir_path; may start with a drive). */
#define QUEUE_DELETE ((void (*)(void *, const char *))0x0810a9c5u)   /* PcmStreamer::QueueDelete */
void pads_take_delete(void *streamer, const char *path) {
    struct pv_ui *u = ui();
    if (u && path) {
        const char *q = path[0] && path[1] == ':' ? path + 2 : path;
        char full[256];
        full[0] = 0;
        if (!is_sep(q[0])) scopy(full, "\\", sizeof full);
        sappend(full, q, sizeof full);
        if (pads_using(u, full)) return;
    }
    QUEUE_DELETE(streamer, path);
}

/* A file a take uses (its asset names it): Delete refuses it (recording design R4). */
static int take_match(const char *path, int in) {           /* in: path is a folder, any file inside it */
    char proj[256], d[256], dir[256];
    proj[0] = 0; dir[0] = 0;
    if (CUR_PROJECT(PRESET_MGR, proj) && proj[0]) {
        PROJECT_DIR(d, PRESET_MGR, proj);
        const char *q = d[0] && d[1] == ':' ? d + 2 : d;
        if (!is_sep(q[0])) scopy(dir, "\\", sizeof dir);
        sappend(dir, q, sizeof dir);
    }
    for (unsigned n = 0; n < ASSETS; n++) {
        const char *nm = ASSET_NAME(n);
        if (!nm || !nm[0]) continue;
        char full[256];
        if (nm[0] == '.' && is_sep(nm[1])) { scopy(full, dir, sizeof full); sappend(full, nm + 1, sizeof full); }
        else scopy(full, nm, sizeof full);
        if (in ? path_under(full, path) : path_eq(full, path)) return 1;
    }
    return 0;
}
static int take_uses(const char *path) { return take_match(path, 0); }

/* ------------------------------------------------------------------ Edit page: Arrangement column, pad tags */
/* The Arrangement column (moved from the Pads page, 2026-11-19, so the side panel can be full height as
 * the blackbox's): title ARRANGE and a curled arrow back to the left; the frame turns the accent colour while
 * tracks wait to return. A tap returns every track on pads to its takes at the next bar (as the Pads page
 * button did). Until the lane tags replace it. */
static void a_collect(uint8_t *view, uint8_t *flags) {
    struct pv_ui *u = ui();
    (void)view;
    if (!u) return;
    uint32_t shown = PV_TRK->flags & PV_F_REJOIN ? 1u : 0u;
    if (shown != u->rec_shown) { u->rec_shown = shown; flags[0] = 1; }
}
static void a_draw(uint8_t *view, uint8_t *ctx) {
    struct pv_ui *u = ui();
    if (!u || !ctx[0]) return;
    void *surf = *(void **)(ctx + 4);
    int clip[4] = {*(int *)(view + 4), *(int *)(view + 8), *(int *)(view + 0xc), *(int *)(view + 0x10)};
    if (clip[2] <= 0 || clip[3] <= 0) return;
    int x = clip[0], y = clip[1], w = clip[2], h = clip[3];
    fill(x, y, w, h, C_BG, clip, surf);
    int by = y + h - 48;                                      /* ARRANGE at the top, 44 px (y counts up) */
    fill(x + 3, by, w - 6, 44, C_PANEL, clip, surf);
    if (u->rec_shown) { frame(x + 3, by, w - 6, 44, C_ACCENT, surf); frame(x + 4, by + 1, w - 8, 42, C_ACCENT, surf); }
    text("ARRANGE", x + 8, by + 33, w - 12, 9, C_TEXT, clip, surf);
    int cx = x + 18, cy = by + 6;
    line(cx + 30, cy, cx + 30, cy + 14, C_TEXT, surf);        /* up */
    line(cx + 30, cy + 14, cx, cy + 14, C_TEXT, surf);        /* back to the left */
    line(cx, cy + 14, cx + 5, cy + 19, C_TEXT, surf);         /* arrow head */
    line(cx, cy + 14, cx + 5, cy + 9, C_TEXT, surf);
}
static void a_press(uint8_t *view, int *pt) {
    struct pv_ui *u = ui();
    if (!u) return;
    int dy = pt[1] - *(int *)(view + 8), h = *(int *)(view + 0x10);   /* from the column's bottom (y counts up) */
    if (dy >= h - 48) send_cmd(u, PV_CMD_ARRANGE);     /* below it nothing: Copy to arrangement and Copy to pad were
                                                          removed (6n, 2026-12-01) */
}
static const uint32_t arr_vt[17] = {
    (uint32_t)a_collect, (uint32_t)a_draw, (uint32_t)v_nop, V_HITTEST,
    (uint32_t)a_press, (uint32_t)v_nop, (uint32_t)v_nop, (uint32_t)v_accepts,
    V_SETRECT, V_SETTAG, V_FINDTARGET, V_SETHIDDEN, V_CHILDEVENT, (uint32_t)v_nop,
    (uint32_t)v_zero, (uint32_t)v_zero, (uint32_t)v_zero,
};

/* Instead of UIPunchPage::Layout (its call at 0x08131658): stock, then the three columns 72 px wide and the
 * Arrangement column in the fourth place (the layout the REC column used, on the unit 2026-11-19). Stock lays the
 * columns out at the page's x and y, 95, 95 and 98 px wide, 144 px tall (read: 0x0813155C); a column keeps its
 * rectangle at +0x90, not in its view rectangle. */
#define COL_H 144
void pads_page_layout(uint8_t *page) {
    PAGE_LAYOUT(page);
    struct pv_ui *u = ui();
    if (!u || page != u->punch) return;
    int x0 = *(int *)(page + 4), y0 = *(int *)(page + 8), h = COL_H;
    for (unsigned i = 0; i < 3u; i++) {
        int r[4] = {x0 + (int)i * 73, y0, 72, h};
        COL_RECT(page + PAGE_COL0 + i * PAGE_COL_STEP, r);
    }
    int r[4] = {x0 + 219, y0, 290 - 219, h};
    VIEW_RECT(u->recv, r);
}

/* Instead of the timeline's Draw (class slot at 0x0814C028): stock, then on the Edit page a blue tag at the
 * start of each lane whose track plays its pads. Lanes are 4 px tall by default, too low for the word PADS: the
 * tag is a 12 x 4 px block at the start of the lane, over its first bar (stock draws a white marker in the 10 px
 * before it). */
void pads_tl_draw(uint8_t *tl, uint8_t *ctx) {
    TL_DRAW(tl, ctx);
    struct pv_ui *u = ui();
    if (!u || !u->punch || tl != u->punch + PAGE_TL || !ctx[0]) return;
    void *surf = *(void **)(ctx + 4);
    uint32_t on_pads = PV_TRK->on_pads;
    int lanes = *(int *)(tl + TL_LANES), lh = *(int *)(tl + TL_LANE_H);
    if (lanes > (int)PV_TRACKS) lanes = PV_TRACKS;
    if (lh < 1 || lh > 40) return;
    int left = *(int *)(tl + 4), top = *(int *)(tl + 8) + *(int *)(tl + 0x10) - 1;
    for (int k = 0; k < lanes; k++) {
        if (!((on_pads >> k) & 1u)) continue;
        int y = top - (k + 1) * (lh + 2);
        for (int j = 0; j < lh; j++) line(left + 10, y + j, left + 21, y + j, C_BLUE, surf);
    }
}

static void build_save(struct pv_ui *u);

/* ------------------------------------------------------------------ projects page: Pack and Clean (2c) */
/* Pack (blackbox preset File, Pack): every pad whose file lies outside the loaded project's folder gets a copy in
 * the project's Samples folder (a name taken gets -2, -3 ...), and opens on the copy (a playing pad stops); pads
 * sharing a file share the copy. Then the project is saved. Progress shows in the stock "Packing" box, through the
 * broadcasts the stock card side would have sent (0x147 percent, 0x148 done; read: UIProjectsPage::OnBroadcast). */
static void pack_post(uint8_t *page, unsigned code, uint32_t v) {
    uint32_t ev[6] = {code, EV_SENDER, 0, v, 0, 0};
    if (page) PROJ_BROADCAST(page, (uint16_t *)ev);
}
static int pack_needs(struct pv_ui *u, unsigned i) {
    struct pv_pad4 *p = &u->pad[i];
    return p->path[0] && p->failed != 2 && !path_under(p->path, u->pack_dir);
}
static void pack_end(struct pv_ui *u, int err) {
    u->act = ACT_NONE; u->act_state = 0;
    pack_post(u->pack_page, EV_PACK_DONE, err ? 1u : 0u);
    u->save_dirty = 0;
    build_save(u);                                            /* the new paths published before the save asks */
    if (!err && u->pack_done) { REQUEST_SAVE(PRESET_MGR, SESSION + 0xc08u, 0); SESSION[0x73a1] = 0; }   /* as stock
                                                                  Session::IsCurrentPreset saves */
    u->dirty = 1;
}
static void pack_step(struct pv_ui *u) {
    int err = u->job.err;
    if (u->job.op == OP_COPY && !err) {                        /* this pad, and every pad using the same file */
        char src[256];
        scopy(src, u->job.src, sizeof src);
        for (unsigned j = 0; j < PV_PADS; j++)
            if (u->pad[j].path[0] && path_eq(u->pad[j].path, src)) pad_load(u, j, u->job.dst, base_name(u->job.dst));
        u->pack_done++;
    }
    if (err) { pack_end(u, err); return; }
    pack_post(u->pack_page, EV_PACK_PCT, u->pack_total ? u->pack_done * 100u / u->pack_total : 100u);
    for (; u->pack_i < PV_PADS; u->pack_i++) {
        if (!pack_needs(u, u->pack_i)) continue;
        char dst[256], dir[256];
        join(dir, u->pack_dir, "Samples");
        join(dst, dir, base_name(u->pad[u->pack_i].path));
        job_publish(u, OP_COPY, u->pad[u->pack_i].path, dst, J_UNIQUE);
        u->pack_i++;
        return;
    }
    pack_end(u, 0);
}
static void pack_start(struct pv_ui *u, uint8_t *page) {
    char name[256];
    volatile struct pv_status *a = PV_STATUS;
    u->pack_page = page;
    u->pack_done = 0;
    if (u->act || job_busy(u) || (a->magic == PV_MAGIC && a->recording) || rec_busy(u) || !CUR_PROJECT(PRESET_MGR, name) ||
        !name[0]) {                                           /* not while pads record either (review 2026-11-27 M6) */
        pack_post(page, EV_PACK_DONE, 1u);                     /* stock shows "<project> Error" */
        return;
    }
    char d[256];
    PROJECT_DIR(d, PRESET_MGR, name);                         /* "Projects/<name>" (read: its format string) */
    const char *q = d[0] && d[1] == ':' ? d + 2 : d;
    u->pack_dir[0] = 0;
    if (!is_sep(q[0])) scopy(u->pack_dir, "\\", sizeof u->pack_dir);   /* pads' paths start "\Projects" */
    sappend(u->pack_dir, q, sizeof u->pack_dir);
    u->pack_total = 0;
    for (unsigned i = 0; i < PV_PADS; i++) if (pack_needs(u, i)) u->pack_total++;
    u->pack_i = 0;
    u->act = ACT_PACK;
    u->act_state = 2;
    char dir[256];
    join(dir, u->pack_dir, "Samples");
    job_publish(u, OP_MKDIR, dir, 0, 0);                       /* then pack_step, once the card task made it */
}

/* Instead of UIButtonGroup::AddButton for the projects page's last File menu item (Delete; its call at
 * 0x0813F2CA): stock, then Pack and Clean, whose handlers stock has but whose buttons it never adds. */
void pads_proj_menu(uint8_t *group, const char *label, unsigned code, unsigned flags) {
    ADD_BUTTON(group, label, code, flags);
    if (code == BTN_DELETE) {
        *(uint32_t *)(group + GROUP_PER_COLUMN) = 6u;           /* one column of six, 29 px each (read: AddButton) */
        ADD_BUTTON(group, "Pack", BTN_PACK, flags);
        ADD_BUTTON(group, "Clean", BTN_CLEAN, flags);
    }
}
/* Instead of UIProjectsPage::OnChildEvent (class slot at 0x0814D224): stock, then on Pack our packing (stock shows
 * the "Packing" box and waits for a card request that has no handler). Clean is stock's: its confirmation, then a
 * save and request 0x24, which pads_dispatch serves. */
int pads_proj_event(uint8_t *page, uint16_t *ev) {
    int r = PROJ_EVENT(page, ev);
    struct pv_ui *u = ui();
    if (u && ev[0] == 2u && (uint16_t)*(uint32_t *)(ev + 6) == BTN_PACK) pack_start(u, page);
    /* Stock greys Pack always and Clean unless a session flag is set, when the menu opens (read: 0x0813EAC4-
     * 0x0813EADE). Ours: both act on the loaded project, so both are enabled when it is the one highlighted. */
    char cur[256], hl[256];
    cur[0] = hl[0] = 0;
    int on = CUR_PROJECT(PRESET_MGR, cur) && LIST_GET(PROJ_LIST, *(uint32_t *)(page + PROJ_SEL), hl) && cur[0] && path_eq(cur, hl);
    SET_ENABLED(page + PROJ_MENU, BTN_PACK, on ? 1u : 0u);
    SET_ENABLED(page + PROJ_MENU, BTN_CLEAN, on ? 1u : 0u);
    return r;
}

/* ------------------------------------------------------------------ entry points */
void pads_construct(uint8_t *punch) {
    PUNCH_CTOR(punch);
    pv_backup_on();
    volatile struct pv_iface *f = PV_IFACE;
    f->magic = 0;                                               /* a pointer from an earlier boot is stale */
    f->bar_used = 0; f->bar_red_until = 0;                      /* nor the bar's values (review 2026-11-30 I-3) */
    f->ht_on = 0; f->ht = HT_MAGIC;                             /* c4: nothing sent yet, so nothing known
                                                                   (the filter: has_takes_m4.h) */
    struct pv_ui *u = (struct pv_ui *)EXT_MALLOC(sizeof(struct pv_ui));
    if (!u) return;
    uint8_t *b = (uint8_t *)u;
    for (unsigned i = 0; i < sizeof *u; i++) b[i] = 0;
    VIEW_CTOR(u->view);
    *(const uint32_t **)u->view = pads_vt;
    u->root = punch - PUNCH_IN_APP + ROOT_IN_APP;
    ADD_CHILD(u->root, u->view);    /* as every stock page: App::HandleTouch finds a drag's and a lift's target
                                       by id among the root's children (read: 0x08134520, UIView::FindById); the
                                       root draws and hit-tests only the page shown */
    scopy(u->folder, "\\Samples", sizeof u->folder);         /* until a pad loads from somewhere (2c) */
    for (unsigned i = 0; i < PV_PADS; i++) pad_defaults(&u->pad[i], i);   /* each row of pads on tracks 1-4 */
    for (unsigned i = 0; i < PV_PADS; i++) {                  /* record settings: the blackbox defaults (approved
                                                                  2026-11-25) */
        rec_defaults(&u->rec[i]);
    }
    u->gate_pad = PV_PADS;
    u->t.step_ms = 60000u; u->t.settle_ms = 5000u; u->t.recwait_ms = 180000u;
    u->cy.ncyc = C_CYCLES; u->cy.rec_ms = C_REC_MS; u->cy.gap_ms = C_GAP_MS;   /* 6q; the emulator check shortens them */
    build_save(u);                                             /* an empty text until pads load */
    VIEW_CTOR(u->recv);                                        /* the Arrangement column on the Edit page */
    *(const uint32_t **)u->recv = arr_vt;
    ADD_CHILD(punch, u->recv);
    for (unsigned i = 0; i < 3u; i++)                          /* "Enable" in 72 px columns: the small font (any
                                                                  text size below 16; the looper build did this) */
        punch[PAGE_COL0 + i * PAGE_COL_STEP + 0x164u + 0x88u] = 12;
    u->punch = punch;
    f->boots = f->boots + 1u;                                  /* the audio side resets on a new count */
    if (!f->boots) f->boots = 1;
    u->boot = f->boots;
    f->ui = u;
    f->magic = PV_MAGIC;
}

/* ------------------------------------------------------------------ project file: pads.txt
 * "PADS 3", then one line per pad with a file:
 * "P <pad> <track 0-11> <loop 0/1> <level> <launch 0-2> <quantize 0-8> <path>" (level: tenths of a dB; 0-100 % in
 * versions 1 and 2, headed "CLIPS 1" and "CLIPS 2" before the rename to Pads view), and since 2c one line per
 * empty pad whose settings are not a new pad's: the same without
 * the path, starting "E". A version 1 file (phase 1: no launch and quantize) loads with Toggle and 1 bar. The REC
 * target is not saved (review 2026-11-18 pads-p2 I-1); nor is the speed test switch. */
static void build_save(struct pv_ui *u) {
    unsigned w = u->save_pub ^ 1u;
    char *b = u->save_buf[w], *q = put(b, "PADS 5\n");       /* 4: record settings after quantize (phase 3);
                                                                 5: Excl Group last (2026-11-30) */
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_pad4 *p = &u->pad[i];
        struct pv_rec4 *r = &u->rec[i];
        if (!p->path[0]) {                 /* an empty pad: its settings, when not a new pad's (2c; as the blackbox,
                                              which keeps every pad's settings; older builds skip "E" lines) */
            if (p->track == (i >> 2) && p->loop == 1u && !p->db10 && p->mode == M_TOGGLE && p->quant == PV_QUANT_DEFAULT &&
                rec_is_default(r) && !u->excl[i] && !u->ext[i].start && !u->ext[i].len && !u->ext[i].fin && !u->ext[i].fout &&
                u->ext[i].sync == PV_SYNC_16 && !u->ext[i].beats) continue;
            q = put(q, "E ");
        } else q = put(q, "P ");                              /* a pad that failed to open keeps its line (I-2) */
        q = fmt_u(q, i); q = put(q, " "); q = fmt_u(q, p->track); q = put(q, " ");
        q = fmt_u(q, p->loop); q = put(q, " ");
        if (p->db10 < 0) q = put(q, "-");
        q = fmt_u(q, (unsigned)(p->db10 < 0 ? -p->db10 : p->db10)); q = put(q, " ");
        q = fmt_u(q, p->mode); q = put(q, " "); q = fmt_u(q, p->quant); q = put(q, " ");
        q = fmt_u(q, r->len); q = put(q, " "); q = fmt_u(q, r->quant); q = put(q, " ");   /* Length, Rec Quant, */
        q = fmt_u(q, r->toplay); q = put(q, " "); q = fmt_u(q, r->mon);                 /* RecToPlay, Rec Mon */
        q = put(q, " "); q = fmt_u(q, u->excl[i]);                                       /* Excl Group (5) */
        if (p->path[0]) { q = put(q, " "); q = put(q, p->path); }
        q = put(q, "\n");
        struct pv_ext4 *x = &u->ext[i];                       /* phase 4: "X pad start length fadein fadeout", only
                                                                 when not the defaults; older builds skip the line */
        if (x->start || x->len || x->fin || x->fout || x->sync || x->beats) {   /* phase 5: "... sync beats" */
            q = put(q, "X "); q = fmt_u(q, i); q = put(q, " "); q = fmt_u(q, x->start); q = put(q, " ");
            q = fmt_u(q, x->len); q = put(q, " "); q = fmt_u(q, x->fin); q = put(q, " "); q = fmt_u(q, x->fout);
            q = put(q, " "); q = fmt_u(q, x->sync); q = put(q, " "); q = fmt_u(q, x->beats);
            q = put(q, "\n");
        }
    }
    u->save_len[w] = (uint32_t)(q - b);
    __asm__ volatile("" ::: "memory");
    u->save_pub = w;                                          /* the card task copies only the published one */
}

static unsigned parse_u(const char **pp) {
    const char *p = *pp;
    unsigned v = 0;
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9') v = v * 10u + (unsigned)(*p++ - '0');
    *pp = p;
    return v;
}

static int parse_i(const char **pp) {
    const char *p = *pp;
    while (*p == ' ') p++;
    int neg = *p == '-';
    if (neg) p++;
    *pp = p;
    int v = (int)parse_u(pp);
    return neg ? -v : v;
}

static void pads_reset(struct pv_ui *u) {
    u->stby = 0;                                              /* 6m: another project: no standby carried over */
    for (unsigned i = 0; i < PV_PADS; i++) {                  /* recordings of the old project end and load into
                                                                 no pad (review I2) */
        struct pv_rec4 *r = &u->rec[i];
        if (r->phase == RP_NONE) continue;
        r->orphan = 1;
        if (r->phase == RP_ARMED) { r->action = PV_RA_CUT; rec_send(u, i); }   /* waiting: cancelled; recording:
                                                                  ended at once, its file kept */
        r->play_after = 0;                                    /* naming or opening: dropped once open (rec_tick) */
        rec_defaults(r);                                      /* the new project's settings apply (M1) */
    }
    for (unsigned i = 0; i < PV_PADS; i++) u->rec[i].play_after = 0;   /* no RecToPlay start in the new project (M2) */
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_pad4 *p = &u->pad[i];
        if (p->state) pad_clear(u, i);
        p->path[0] = 0; p->name[0] = 0;                       /* also a pad kept after a failed open */
        p->failed = 0;
        pad_defaults(p, i);
        ext_defaults(u, i);
        u->excl[i] = 0;
        if (u->rec[i].phase == RP_NONE) rec_defaults(&u->rec[i]);   /* another project: its own record settings */
        u->arm &= (uint16_t)~(1u << i);                      /* arms are not saved (arm model) */
    }
    if (u->mode != V_BROWSE) u->mode = V_GRID;               /* a pad screen of the old project closes */
    send_cmd(u, PV_CMD_ARRANGE);                              /* another project: every track on its takes */
    u->save_dirty = 1;
    u->dirty = 1;
}

static void apply_load(struct pv_ui *u) {
    char *buf = u->parse_buf;
    uint32_t n = u->load_len < PV_FILE_MAX ? u->load_len : PV_FILE_MAX;
    for (uint32_t k = 0; k < n; k++) buf[k] = u->load_buf[k];
    buf[n] = 0;
    pads_reset(u);
    const char *p = buf;
    if (p[0] != 'P' || p[1] != 'A') return;                   /* no file or not ours: empty pads (a "CLIPS" file:
                                                                 converted on the Mac, tools/pads_card_migrate.py) */
    unsigned nums = pads_nums(p[5]);
    int v2 = nums >= 6u, v3 = p[5] == '3' || p[5] == '4' || p[5] == '5', v4 = nums >= 10u, v5 = nums >= 11u;
    uint32_t missing = u->load_missing;
    while (*p) {
        while (*p && *p != '\n') p++;                        /* to the next line */
        if (*p) p++;
        if (p[0] == 'X' && p[1] == ' ') {                    /* phase 4 settings of a pad read above */
            const char *r = p + 2;
            unsigned i = parse_u(&r), st0 = parse_u(&r), ln = parse_u(&r), fi = parse_u(&r), fo = parse_u(&r);
            unsigned sy = parse_u(&r), bc = parse_u(&r);       /* phase 5; absent (phase 4 lines): None, Auto */
            if (i < PV_PADS) {
                struct pv_ext4 *x = &u->ext[i];
                x->start = st0; x->len = ln;
                x->sync = (uint8_t)(sy < PV_SYNCS ? sy : PV_SYNC_NONE);
                x->beats = (uint16_t)(bc <= PV_BEATS_MAX ? bc : 0u);
                x->fin = (uint16_t)(fi <= PV_FADE_MAX ? fi : PV_FADE_MAX);
                x->fout = (uint16_t)(fo <= PV_FADE_MAX ? fo : PV_FADE_MAX);
                send_ext(u, i);
            }
            continue;
        }
        if ((p[0] != 'P' && p[0] != 'E') || p[1] != ' ') continue;
        int empty = p[0] == 'E';                             /* an empty pad's settings (2c) */
        p += 2;
        unsigned i = parse_u(&p), track = parse_u(&p), loop = parse_u(&p);
        int level = parse_i(&p);                              /* 3: tenths of a dB; 1-2: 0-100 % */
        unsigned mode = M_TOGGLE, quant = PV_QUANT_DEFAULT;
        if (v2) { mode = parse_u(&p); quant = parse_u(&p); }
        struct pv_rec4 rs;
        rec_defaults(&rs);
        if (v4) {                                             /* record settings (phase 3) */
            unsigned ln = parse_u(&p), rq = parse_u(&p), tp = parse_u(&p), mn = parse_u(&p);
            rs.len = (uint8_t)(ln < PV_LENS ? ln : 0u);
            rs.quant = (uint8_t)(rq < PV_QUANTS ? rq : PV_QUANT_DEFAULT);
            rs.toplay = (uint8_t)(tp ? 1u : 0u);
            rs.mon = (uint8_t)(mn < 3u ? mn : REC_MON_AUTO);
        }
        unsigned ex = v5 ? parse_u(&p) : 0u;                  /* files before 5: Excl X */
        while (*p == ' ') p++;
        char path[256];
        unsigned k = 0;
        while (*p && *p != '\n' && *p != '\r' && k + 1 < sizeof path) path[k++] = *p++;
        path[k] = 0;
        if (i >= PV_PADS || (!k && !empty) || (empty && !v3)) continue;
        struct pv_pad4 *pd = &u->pad[i];
        u->ext[i].sync = PV_SYNC_NONE;                        /* phase 5: a pad saved before it loads with Sync None
                                                                 (design); its X line, read next, says otherwise */
        pd->track = (uint8_t)(track < 12u ? track : 0u);
        pd->loop = (uint8_t)(loop ? 1u : 0u);
        pd->db10 = (int16_t)(v3 ? clampi(level, LV_MIN, LV_MAX) : pct_to_db10(level < 0 ? 0u : (unsigned)level));
        pd->mode = (uint8_t)(mode < M_COUNT ? mode : M_TOGGLE);
        pd->quant = (uint8_t)(quant < PV_QUANTS ? quant : PV_QUANT_DEFAULT);
        u->excl[i] = (uint8_t)(ex <= PV_EXCL_MAX ? ex : 0u);
        if (u->rec[i].phase == RP_NONE || u->rec[i].orphan) {   /* an orphan belongs to the old project (M1) */
            struct pv_rec4 *rr = &u->rec[i];
            rr->len = rs.len; rr->quant = rs.quant; rr->toplay = rs.toplay; rr->mon = rs.mon;
        }
        if (empty) { send_set(u, i); continue; }
        const char *name = path;
        for (const char *q = path; *q; q++) if (*q == '\\' || *q == '/') name = q + 1;
        if ((missing >> i) & 1u) {                            /* file not on the card: kept, shown "missing" */
            scopy(pd->path, path, sizeof pd->path);
            unsigned k2 = 0;
            for (; name[k2] && name[k2] != '.' && k2 + 1 < sizeof pd->name; k2++) pd->name[k2] = name[k2];
            pd->name[k2] = 0;
            pd->failed = 2;
            continue;
        }
        pad_load(u, i, path, name);
    }
}

/* Screen task, every pass (instead of Watchdog::MainAlive in ui_event_drain, which it still calls): the pads'
 * open / closed state, the once-a-second resend, a project's pads after its load, the project-file text. */
/* ------------------------------------------------------------------ recording into pads (phase 3)
 * REC on the Pads page: each armed track records into its own next empty pad in grid order (Pads view Design,
 * Recording). The screen task picks the pads; the card task names each file (Samples folder of the project,
 * "NN-<track>-Pnnnn.wav", a number not yet used) and opens its record stream; the screen task then arms the
 * audio side, which waits for the pad's Rec Quant point, writes the track's input and ends after Length, at the
 * next Rec Quant point after REC or a tap on the pad, or at once on STOP. At the end the stream is closed and
 * the file loaded into the pad; with RecToPlay the pad then starts at its next quantize point. */
#define CH_PARAMS(t) (SESSION + 0xc08u + (uint32_t)(t) * 0x30u)             /* a channel's NodeParams */
static const char *rec_label(unsigned t, char *out) {        /* a track's name as a file name part */
    unsigned k = 0;
    for (; k < 15u; k++) {
        char c = TRACK_NAME(t)[k];
        if (!c) break;
        out[k] = (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
                  c == '|') ? '_' : c;
    }
    out[k] = 0;
    while (k && out[k - 1] == ' ') out[--k] = 0;
    if (!k) fmt_u(out, t + 1u);
    return out;
}
static void rec_send(struct pv_ui *u, unsigned i) {
    struct pv_rec4 *r = &u->rec[i];
    send(PV_MSG_REC, i | (uint32_t)r->action << 4 | (uint32_t)r->quant << 7 | (uint32_t)r->len << 11 |
                     (uint32_t)r->stereo << 15 | (uint32_t)r->serial << 16 | (uint32_t)(r->toplay ? 1u : 0u) << 24);
}
static int rec_busy(struct pv_ui *u) {
    for (unsigned i = 0; i < PV_PADS; i++) if (u->rec[i].phase != RP_NONE) return 1;
    return 0;
}
/* REC again, or a tap on the recording pad: ends at its next Rec Quant point (cancels one still waiting). */
static void rec_end(struct pv_ui *u, unsigned i, unsigned action) {
    struct pv_rec4 *r = &u->rec[i];
    if (r->phase == RP_ARMED) { r->action = (uint8_t)action; rec_send(u, i); }
    else if (r->phase != RP_NONE) r->orphan = 1;              /* not armed yet: nothing was written; the card task
                                                                 may be naming it, so the screen task drops it once
                                                                 its stream is open (review 2026-11-27 M3) */
    u->dirty = 1;
}
/* Pad i records its track's input (src: the track's source setting): a file name, then the stream, then the arm. */
static void rec_arm(struct pv_ui *u, unsigned i, int src) {
    struct pv_rec4 *r = &u->rec[i];
    u->rec_serial = (uint8_t)(u->rec_serial >= 255u ? 1u : u->rec_serial + 1u);
    r->serial = u->rec_serial;
    r->stereo = (uint8_t)((src - 1) % 3 == 0);
    r->action = PV_RA_ARM;
    r->play_after = 0;
    r->complete = 0;
    r->orphan = 0;
    r->path[0] = 0;
    r->since = GET_TICK();
    r->phase = RP_NAMING;
    u->rec_req = 1;
}
/* Stage 6: the stream budget at REC (Design, Stream budget). Card channels once the tracks with rch[t] > 0 record:
 * each costs its input's channels (stock does not play a recording track's takes; a pad on it stops); every other
 * track its pad playing or waiting or its takes, from the take list. The reserve of stream
 * slots to keep for recording is not measured yet (Roadmap phase 3): none. */
#define PV_REC_RESERVE 0u
static unsigned rec_load(struct pv_ui *u, const unsigned *rch, uint32_t skip) {   /* skip: the pads that will record, one
                                                                 bit each
                                                                 (stopped first: not counted as playing; review
                                                                 2026-12-01 I-1), or PV_PADS */
    volatile struct pv_tracks *tk = PV_TRK;
    int32_t pos = PV_XPORT->pos;
    unsigned total = PV_REC_RESERVE, rc[PV_TRACKS];
    rec_chans(u, rc);                                         /* pads recording already (review I6) */
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        total += rch[k] + rc[k];                              /* a new recording, and those armed already; the pads
                                                                 on its track play on (blackbox, 2026-11-30) */
        unsigned c = 0;
        int on = 0;
        for (unsigned j = 0; j < PV_PADS; j++) {
            struct pv_pad4 *p = &u->pad[j];
            unsigned ps = tk->pad_state[j];
            if (((skip >> j) & 1u) || p->track != k || p->state != 2) continue;
            if (p->playing || ps == PV_PS_PLAYING || ps == PV_PS_STOPPING || ps == PV_PS_QUEUED) { on = 1; c += pad_ch(j); }
        }
        if (!on) {
            unsigned later = ((tk->on_pads >> k) & 1u) && !(tk->flags & PV_F_REJOIN) ? 0u : take_cost(k, pos);
            c = tk->track_ch[k] > later ? tk->track_ch[k] : later;
        }
        total += c;
    }
    return total;
}
static unsigned src_channels(int src) { return (src - 1) % 3 == 0 ? 2u : 1u; }   /* 0x112: 3 x pair + kind (0 stereo) */
/* Card streams a stock take recording writes now: each record-enabled track with an input (Stream bar, 2026-11-29:
 * everything started counts in the 12). */
static int take_recording(unsigned k) {
    volatile struct pv_status *a = PV_STATUS;
    return a->magic == PV_MAGIC && a->recording && NODE_GET(CH_PARAMS(k), 0x162);
}
static unsigned take_rec_cost(void) {
    volatile struct pv_status *a = PV_STATUS;
    if (a->magic != PV_MAGIC || !a->recording) return 0;
    unsigned n = 0;
    for (unsigned t = 0; t < PV_TRACKS; t++) {
        if (!NODE_GET(CH_PARAMS(t), 0x162)) continue;
        int src = NODE_GET(CH_PARAMS(t), 0x112);
        if (src > 0) n += src_channels(src);
    }
    return n;
}

static int track_has_pads(struct pv_ui *u, unsigned t);
/* ------------------------------------------------------------------ arm model (2026-12-01; Pads view Roadmap 4)
 * The arm decides where a recording goes: an armed pad records into that pad, an armed track (stock arm, MIXER or
 * TRACK) into takes; REC on any page records everything armed, nothing armed records nothing. A pad is armed by
 * its Load and Record page while it is shown (blackbox: leaving disarms it), or on the grid with the ARM panel's
 * button, which arms or disarms the selected pad as the clipboard buttons act on it (ours; stays armed). Empty and loaded pads arm (a loaded one plays on until REC, then New Rec); one armed pad per track (arming another moves the arm); a pad disarms
 * when its recording starts. Arms are not saved; another project clears them. */
static int pad_armable(struct pv_ui *u, unsigned i) {      /* empty or loaded (2026-12-01); not while its file
                                                                  loads, nor while it records */
    return u->pad[i].state != 1 && u->rec[i].phase == RP_NONE;
}
static unsigned lr_arm(struct pv_ui *u) {                  /* the pad its open Load and Record page arms, or PV_PADS */
    unsigned i = u->sel;                                      /* an empty pad only: after its recording the page shows
                                                                 "Recording complete" on a loaded pad, disarmed (blackbox) */
    return u->shown && u->mode == V_LOADREC && i < PV_PADS && !u->pad[i].path[0] && u->pad[i].state == 0 &&
           u->rec[i].phase == RP_NONE ? i : PV_PADS;
}
static void arm_set(struct pv_ui *u, unsigned i, int on) {
    uint32_t old = u->arm;
    if (on) {
        for (unsigned j = 0; j < PV_PADS; j++)                /* one per track: the arm moves */
            if (j != i && ((u->arm >> j) & 1u) && u->pad[j].track == u->pad[i].track) u->arm &= (uint16_t)~(1u << j);
        u->arm |= (uint16_t)(1u << i);
    } else u->arm &= (uint16_t)~(1u << i);
    for (unsigned j = 0; j < PV_PADS; j++) if (((old ^ u->arm) >> j) & 1u) send_set0(u, j);   /* its track for Rec Mon */
    u->dirty = 1;
}
static void arm_prune(struct pv_ui *u) {                   /* screen task, every pass: a loaded or recording pad */
    for (unsigned j = 0; j < PV_PADS; j++)
        if (((u->arm >> j) & 1u) && !pad_armable(u, j)) arm_set(u, j, 0);
}
static uint32_t armed_pads(struct pv_ui *u) {              /* every arm now: the grid's and the open page's */
    uint32_t m = u->arm;
    unsigned l = lr_arm(u);
    if (l < PV_PADS) {
        for (unsigned j = 0; j < PV_PADS; j++) if (u->pad[j].track == u->pad[l].track) m &= ~(1u << j);
        m |= 1u << l;
    }
    return m;
}
/* A pad recording that has not been asked to end: waiting, recording, or about to be armed. */
static int rec_running(struct pv_ui *u, unsigned i) {
    struct pv_rec4 *r = &u->rec[i];
    if (r->phase == RP_NONE || r->orphan) return 0;
    if (r->phase != RP_ARMED) return 1;
    if (r->action != PV_RA_ARM) return 0;                     /* ended by REC, a tap or STOP */
    volatile struct pv_recpub *rp = PV_RECPUB;
    return rp->serial[i] != r->serial || (rp->state[i] & PV_RS_MASK) <= PV_RS_RECORDING;   /* Length reached: stopping */
}
/* REC on any page. Stock's REC toggles its record flag (stopped: record standby, PLAY starts it; playing: punch in
 * or out) and needs an armed track. One REC, one state (6m): while pads or takes wait or record, REC cancels or ends
 * all of them (pads at their next Rec Quant point, then RecToPlay; one still waiting is cancelled); otherwise it
 * starts everything armed. Returns 1 when stock must not see it. */
static int rec_key(struct pv_ui *u) {
    int playing = (PV_TRK->flags & PV_F_PLAYING) != 0;
    if (playing) u->stby = 0;                                 /* PLAY turned stock's standby into recording */
    int stock_on = (PV_TRK->flags & PV_F_RECARM) != 0;
    int pads_on = 0;
    for (unsigned i = 0; i < PV_PADS; i++) if (rec_running(u, i)) pads_on = 1;
    if (stock_on || pads_on || u->stby) {                     /* one REC, one state (2026-12-02; 6m): anything
                                                                 waiting or recording, pads or takes: this REC cancels
                                                                 or ends all of it, whatever was armed since */
        for (unsigned i = 0; i < PV_PADS; i++) if (rec_running(u, i)) rec_end(u, i, PV_RA_END);
        u->dirty = 1;
        if (!playing) {                                       /* stopped: stock's standby is not in its flag
                                                                 (measured: emulator, 6a a_flag), so ours says whether
                                                                 stock must see this REC to turn it off; until 6l a
                                                                 track armed since the first REC decided (review
                                                                 2026-12-02 I-3) */
            int pass = u->stby;
            u->stby = 0;
            return !pass;
        }
        return !stock_on;
    }
    uint32_t am = armed_pads(u);
    unsigned tracks = 0, rch[PV_TRACKS], pick[PV_TRACKS];
    int srcs[PV_TRACKS];
    for (unsigned t = 0; t < PV_TRACKS; t++) { rch[t] = 0; pick[t] = PV_PADS; srcs[t] = 0; }
    for (unsigned i = 0; i < PV_PADS; i++)
        if ((am >> i) & 1u) pick[u->pad[i].track < PV_TRACKS ? u->pad[i].track : 0u] = i;
    if (am && (u->act || job_busy(u))) { msg(u, "File action running"); return 1; }   /* a file action may reload or
                                                                  clear pads when it ends (review 2026-11-27 3l m2) */
    if (card_behind(u) || (am && card_low(u))) return 1;
    unsigned streaming = 0;                                   /* pads playing from the card */
    for (unsigned j = 0; j < PV_PADS; j++)
        if (u->pad[j].state == 2 && (u->pad[j].playing || PV_TRK->pad_state[j] != PV_PS_STOPPED)) streaming = 1;
    for (unsigned t = 0; t < PV_TRACKS; t++) {                /* armed tracks: takes (stock) */
        if (!NODE_GET(CH_PARAMS(t), 0x162)) continue;
        tracks++;                                             /* rule (a) dropped (2026-12-01): a track with
                                                                 pads, or an armed pad, records a take as well; one
                                                                 input into a pad and a take is two streams */
        int src = NODE_GET(CH_PARAMS(t), 0x112);
        if (src > 0) rch[t] = src_channels(src);
    }
    unsigned noinput = PV_TRACKS;
    for (unsigned t = 0; t < PV_TRACKS; t++) {                /* armed pads */
        if (pick[t] >= PV_PADS) continue;
        int src = NODE_GET(CH_PARAMS(t), 0x112);              /* 0 none; v - 1 = 3 x pair + kind (0 stereo) */
        if (src <= 0) { noinput = t; pick[t] = PV_PADS; continue; }
        rch[t] += src_channels(src); srcs[t] = src;          /* a take on the same track counts too */
    }
    if (!am && !tracks) {                                     /* nothing armed: nothing records */
        if (!u->shown) return 0;                              /* stock's own "No tracks enabled for recording" */
        msg(u, "No tracks enabled for recording");            /* the Pads page: our box (Codebase, Messages) */
        return 1;
    }
    uint32_t rec_pads = 0;
    for (unsigned t = 0; t < PV_TRACKS; t++) if (pick[t] < PV_PADS) rec_pads |= 1u << pick[t];
    if ((am || streaming || rec_busy(u)) && rec_load(u, rch, rec_pads) > PV_LIMIT_CH) {   /* without pads stock behaves
                                                                  as always; over the limit nothing records */
        limit_refused(u); u->dirty = 1; return 1;
    }
    for (unsigned t = 0; t < PV_TRACKS; t++) {
        if (pick[t] >= PV_PADS) continue;
        unsigned i = pick[t];
        if (u->pad[i].path[0] || u->pad[i].state) newrec_clear(u, i);   /* a loaded pad: New Rec (recording design R3;
                                                                  blackbox): stopped, its file released; the file
                                                                  stays on the card */
        rec_arm(u, i, srcs[t]);
    }
    if (noinput < PV_TRACKS) banner(u, "Track ", noinput + 1u, " has no input");
    u->dirty = 1;
    if (tracks && !(PV_TRK->flags & PV_F_PLAYING)) u->stby = 1;   /* stock's standby goes on with this REC (6m) */
    return tracks ? 0 : 1;                                    /* armed tracks: stock records their takes too */
}
/* Card task: pad files are 48 kHz WAV, 16 or 24-bit (Design, Stream bar, 2026-11-29). 1 good, 0 refused, -1 not
 * established here (unreadable, or no fmt chunk in the first 512 bytes): left to stock. */
static uint32_t le(const uint8_t *b, unsigned n) { uint32_t v = 0; while (n--) v = v << 8 | b[n]; return v; }
static int wav_ok(struct pv_ui *u, const char *path) {
    unsigned got = 0;
    if (F_OPEN(u->fil, path, FA_READ) != 0) return -1;
    int r = F_READ(u->fil, CARD_BUF, 512u, &got);
    F_CLOSE(u->fil);
    const uint8_t *b = (const uint8_t *)CARD_BUF;
    if (r || got < 12u) return -1;
    if (le(b, 4) != 0x46464952u || le(b + 8, 4) != 0x45564157u) return 0;   /* "RIFF", "WAVE" */
    for (unsigned o = 12; o + 8u <= got;) {
        uint32_t id = le(b + o, 4), len = le(b + o + 4, 4);
        if (id == 0x20746d66u) {                              /* "fmt " */
            if (o + 24u > got) return -1;
            uint32_t code = le(b + o + 8, 2), rate = le(b + o + 12, 4), bits = le(b + o + 22, 2);
            int good = (code == 1u || code == 0xfffeu) && rate == 48000u && (bits == 16u || bits == 24u);
            return good;
        }
        if (len > 0x10000u) return -1;
        o += 8u + len + (len & 1u);
    }
    return -1;
}
static void fmt_card(struct pv_ui *u) {
    uint32_t pq = u->pr_freq;                                  /* 7a: the preview's file */
    if ((u->pr_fres & 0xffu) != pq) {
        char path[256];
        scopy(path, u->pr_path, sizeof path);
        u->pr_fres = (wav_ok(u, path) == 0 ? 3u : 2u) << 8 | pq;
    }
    for (unsigned i = 0; i < PV_PADS; i++) {
        if (u->fmt_req[i] != 1u) continue;
        unsigned own = u->fmt_own[i];
        if (own && u->fs.full) continue;                      /* the last file's settings are not applied yet */
        u->fmt_req[i] = 0;                                    /* before the path is read: a load from here on asks
                                                                 again, and this answer is then dropped */
        __asm__ volatile("" ::: "memory");
        char path[256];
        scopy(path, u->pad[i].path, sizeof path);
        int ok = wav_ok(u, path);
        if (own && ok) wav_sets(u, path);
        uint32_t m;
        __asm__ volatile("mrs %0, primask\n cpsid i" : "=r"(m) :: "memory");
        if (!u->fmt_req[i]) {
            u->fmt_res[i] = (uint8_t)(ok == 0 ? 3u : 2u);
            if (own && ok) u->fs.full = i + 1u;
        }
        __asm__ volatile("msr primask, %0" :: "r"(m) : "memory");
    }
}
/* Card task: the hold of a recording's start (Stream bar, 2026-11-29; PV_MSG_HOLD). Stock changes cache block
 * descriptors only on this task (AllocBlock, MapBlock, Prefetch, FreeBlocksOf: read 2026-11-29), so taking and
 * freeing here never races it. A held block: stream id PV_HOLD0 + pad (no slot: no lookup reaches it, and only
 * FreeBlocksOf of that id frees it), state 2 (AllocBlock skips states 2 and 3). Taken only while 32 blocks besides
 * stay free or reusable, so stock never runs short. Descriptor (cache + 4 + 0x18 index): +0 SDRAM address,
 * +4 block number, +8 last use, +0xC valid samples, +0x10 stream id, +0x12 partner, +0x14 state, +0x15 right half. */
#define ALLOC_BLOCK ((uint16_t (*)(volatile uint8_t *))0x0810c421u)          /* StreamCache::AllocBlock */
#define FREE_BLOCKS_OF ((void (*)(volatile uint8_t *, unsigned))0x0810c3a7u)  /* StreamCache::FreeBlocksOf */
static unsigned cache_spare(void) {
    unsigned n = 0;
    for (unsigned k = 0; k < 288u; k++) {
        volatile uint8_t *d = SC_DESC(k);
        uint8_t st = d[0x14];
        if (st == 0u || (st == 1u && !d[0x15] && *(volatile uint32_t *)(d + 4))) n++;
    }
    return n;
}
static void hold_take(struct pv_ui *u, unsigned i) {
    u->hold_ready[i] = 0;
    if (u->hold_n[i] || u->hold_free[i]) return;              /* the last one's blocks are not free yet: none */
    unsigned ch = u->rec[i].stereo ? 2u : 1u;
    if (cache_spare() < ch * PV_HOLD_BLOCKS + 32u) return;    /* recorded without a hold: a gap is possible */
    for (unsigned c = 0; c < ch; c++)
        for (unsigned k = 0; k < PV_HOLD_BLOCKS; k++) {
            uint16_t idx = ALLOC_BLOCK(CACHE);
            if (idx >= 288u) { FREE_BLOCKS_OF(CACHE, PV_HOLD0 + i); return; }
            volatile uint8_t *d = SC_DESC(idx);
            *(volatile uint32_t *)(d + 4) = k + 1u;
            *(volatile uint32_t *)(d + 8) = 0;
            *(volatile uint32_t *)(d + 0xc) = SC_BLOCK_FRAMES;
            *(volatile uint16_t *)(d + 0x10) = (uint16_t)(PV_HOLD0 + i);
            *(volatile uint16_t *)(d + 0x12) = 0xffffu;
            d[0x15] = 0;
            d[0x14] = 2u;                                     /* busy: never taken by AllocBlock */
            u->hold_idx[i][c * PV_HOLD_BLOCKS + k] = idx;
        }
    u->hold_ch[i] = (uint8_t)ch;
    u->hold_n[i] = PV_HOLD_BLOCKS;
    __asm__ volatile("" ::: "memory");
    u->hold_ready[i] = 1;                                     /* last: the screen task sends them at the arm */
}
static void hold_card(struct pv_ui *u) {
    for (unsigned i = 0; i < PV_PADS; i++)
        if (u->hold_free[i]) {
            FREE_BLOCKS_OF(CACHE, PV_HOLD0 + i);
            u->hold_n[i] = 0;
            u->hold_free[i] = 0;
        }
}
/* Card task: a free name and the record stream for each pad being named. */
static void rec_card(struct pv_ui *u) {
    if (!u->rec_req) return;
    u->rec_req = 0;
    fmt_card(u);
    char proj[256], dir[256], path[256], lab[16];
    proj[0] = 0;
    int have = CUR_PROJECT(PRESET_MGR, proj) && proj[0];
    if (have) {
        char d[256];
        PROJECT_DIR(d, PRESET_MGR, proj);                     /* "Projects/<name>" (read: its format string) */
        const char *q = d[0] && d[1] == ':' ? d + 2 : d;
        dir[0] = 0;
        if (!is_sep(q[0])) scopy(dir, "\\", sizeof dir);
        sappend(dir, q, sizeof dir);
        sappend(dir, "\\Samples", sizeof dir);
        int r = F_MKDIR(dir);
        have = r == 0 || r == FR_EXIST;
    }
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_rec4 *r = &u->rec[i];
        if (r->phase != RP_NAMING) continue;
        if (!have) { r->phase = RP_NONE; continue; }
        if (r->orphan) { r->phase = RP_NONE; r->orphan = 0; continue; }   /* cancelled while waiting to be named;
                                                                  only this task moves a pad out of RP_NAMING (M3) */
        hold_take(u, i);                                      /* its start's hold, before the stream opens */
        unsigned t = u->pad[i].track < PV_TRACKS ? u->pad[i].track : 0u;
        rec_label(t, lab);
        unsigned n = 1;
        for (; n < 10000u; n++) {
            char *q = path;
            scopy(path, dir, sizeof path);
            q += slen(path);
            q = put(q, "\\");
            if (t + 1u < 10u) q = put(q, "0");
            q = fmt_u(q, t + 1u);
            q = put(q, "-"); q = put(q, lab); q = put(q, "-P");
            if (n < 1000u) q = put(q, "0");
            if (n < 100u) q = put(q, "0");
            if (n < 10u) q = put(q, "0");
            q = fmt_u(q, n);
            put(q, ".wav");
            int e = F_OPEN(u->fil, path, FA_READ);
            if (e == 0) { F_CLOSE(u->fil); continue; }
            if (e == FR_NO_FILE) break;
            n = 10000u;                                       /* a card error: give up */
        }
        if (n >= 10000u || slen(path) >= sizeof r->path) { r->phase = RP_NONE; continue; }
        scopy(r->path, path, sizeof r->path);
        QUEUE_OPEN_REC(STREAMER, PV_REC0 + i, r->path, r->stereo ? 2u : 1u, 1u);
        r->phase = RP_OPENING;
    }
}
/* Rec Mon (stage 3): the Load and Record page is the blackbox's "Rec Active", on while shown. The page decides what
 * the track hears only where the track has no takes: a track with pads has none (rule (a)). */
static int track_has_pads(struct pv_ui *u, unsigned t) {
    for (unsigned i = 0; i < PV_PADS; i++)
        if (u->pad[i].track == t && (u->pad[i].path[0] || u->rec[i].phase != RP_NONE)) return 1;
    return 0;
}
static uint32_t lr_value_msg(struct pv_ui *u) {
    unsigned i = u->sel & 15u, t = u->pad[i].track < PV_TRACKS ? u->pad[i].track : 0u;
    uint32_t shown = u->shown && u->mode == V_LOADREC;
    uint32_t gov = track_has_pads(u, t);
    uint32_t mon = u->rec[i].mon < 3u ? u->rec[i].mon : PV_MON_AUTO;
    uint32_t armed = 0;                                       /* arm model: grid arms on tracks with no takes */
    for (unsigned j = 0; j < PV_PADS; j++)
        if (((u->arm >> j) & 1u) && !track_has_takes(u->pad[j].track)) armed |= 1u << j;   /* a track with takes: stock
                                                                  monitoring until the pad records (its takes keep
                                                                  playing while the pad is only armed) */
    return i | shown << 4 | gov << 5 | (uint32_t)t << 6 | mon << 10 | armed << 12;
}
/* Screen task, every pass. */
static unsigned rec_focus(struct pv_ui *u) {             /* the pad whose position the status line shows */
    if (u->mode == V_LOADREC) return u->sel;
    for (unsigned i = 0; i < PV_PADS; i++) if (u->rec[i].phase != RP_NONE) return i;
    return u->sel;
}
static void rec_tick(struct pv_ui *u, uint32_t now) {
    volatile struct pv_recpub *rp = PV_RECPUB;
    arm_prune(u);
    if (PV_TRK->flags & PV_F_PLAYING) u->stby = 0;            /* 6m: PLAY started stock's standby recording */
    unsigned f = rec_focus(u) | (u->mode == V_WAVE && u->shown ? (u->sel + 1u) << 4 : 0u);   /* phase 4: the Waveform
                                                                  screen's pad, for its playhead */
    if (f != u->focus_sent) { u->focus_sent = f; send(PV_MSG_FOCUS, f); }
    uint32_t lr = lr_value_msg(u);
    if (lr != u->lr_sent) { u->lr_sent = lr; send(PV_MSG_LR, lr); }
    if (u->mode != V_LOADREC && (int32_t)(now - u->complete_until) >= 0)
        for (unsigned i = 0; i < PV_PADS; i++) u->rec[i].complete = 0;   /* "Recording complete" until the page is
                                                                  left (blackbox), on the grid for 2 s */
    for (unsigned i = 0; i < PV_PADS; i++)
        if (u->rec[i].phase == RP_ARMED && rp->serial[i] == u->rec[i].serial && (rp->state[i] & PV_RS_MASK) >= PV_RS_RECORDING) u->dirty = 1;
    for (unsigned i = 0; i < PV_PADS; i++)                    /* a hold no longer played: the card task frees it.
                                                                 Also one taken for a recording that ended before it
                                                                 armed (cancelled, not opened, no name): only the
                                                                 card task moves a pad out of RP_NAMING, after its
                                                                 hold_take (review 2026-11-30 I-2) */
        if (u->hold_n[i] && !u->hold_free[i] && u->rec[i].phase == RP_NONE && !(rp->state[i] & PV_RS_NEEDED)) {
            u->hold_ready[i] = 0;
            send(PV_MSG_HOLD, i | 1u << 18);
            u->hold_free[i] = 1;
            u->rec_req = 1;                                   /* wakes rec_card's pass */
        }
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_rec4 *r = &u->rec[i];
        struct pv_pad4 *p = &u->pad[i];
        if (r->play_after && p->state == 2) { r->play_after = 0; request(u, i, 1); }   /* RecToPlay */
        if (r->phase == RP_OPENING) {
            int open = SC_SLOT_OF(SC_CACHE, PV_REC0 + i) < 64u;   /* read once (review 2026-11-27 3l m1) */
            if (r->orphan && open) {   /* cancelled or its project left before it
                                                                  was armed: close, nothing recorded (M3) */
                QUEUE_CLOSE(STREAMER, PV_REC0 + i, 0, 0);
                r->phase = RP_NONE; r->orphan = 0; u->dirty = 1;
                continue;
            }
            if (r->orphan) {                                  /* not open yet: wait, or give up after 3 s */
                if (now - r->since > 3000u) { r->phase = RP_NONE; r->orphan = 0; QUEUE_CLOSE(STREAMER, PV_REC0 + i, 0, 0); }
                continue;
            }
            if (open) {
                if (u->hold_ready[i]) {                       /* its hold first, then the arm */
                    for (unsigned c = 0; c < u->hold_ch[i]; c++)
                        for (unsigned k = 0; k < u->hold_n[i]; k++)
                            send(PV_MSG_HOLD, i | c << 4 | k << 5 | (uint32_t)u->hold_idx[i][c * PV_HOLD_BLOCKS + k] << 7 | 1u << 16);
                    send(PV_MSG_HOLD, i | (uint32_t)(u->hold_n[i] - 1u) << 5 | 1u << 17);
                    u->hold_ready[i] = 0;
                } else send(PV_MSG_HOLD, i | 1u << 18);
                r->phase = RP_ARMED; r->since = now; send_set(u, i); rec_send(u, i); u->dirty = 1; }
            else if (now - r->since > 3000u) { r->phase = RP_NONE; QUEUE_CLOSE(STREAMER, PV_REC0 + i, 0, 0); msg(u, "Recording file error"); }
            continue;
        }
        if (r->phase != RP_ARMED || rp->serial[i] != r->serial) continue;
        unsigned st = rp->state[i] & PV_RS_MASK, started = rp->state[i] & PV_RS_STARTED;
        if (st == PV_RS_DONE || st == PV_RS_CANCELLED || st == PV_RS_SHORT) {
            QUEUE_CLOSE(STREAMER, PV_REC0 + i, 0, 0);         /* the file is complete once the streamer closes it
                                                                 (a short one leaves none; "Recording too short") */
            r->phase = RP_NONE;
            if (r->orphan) {                                  /* its project was left: the file stays in that
                                                                 project's Samples folder; no pad loads it, and
                                                                 the audio side drops any RecToPlay start (review
                                                                 I2) */
                r->orphan = 0;
                r->play_after = 0;
                if (started) send(PV_MSG_PLAY, i | 32u);   /* started: from its hold
                                                                  (review 2026-11-30 M-4) */
                u->dirty = 1;
                continue;
            }
            if (st == PV_RS_SHORT) msg(u, "Recording too short");
            else if (st == PV_RS_DONE) {
                p->quant = r->quant;                         /* the loop restarts on the grid it was cut to */
                u->ext[i].start = 0; u->ext[i].len = 0;              /* a new file: the whole file plays (phase 4) */
                u->ext[i].beats_len = 1;                              /* phase 5: Beat Count from its length */
                pad_load(u, i, r->path, base_name(r->path));
                if (started) {                                /* the audio side started it at the end sample from the
                                                                  hold, with the next play serial: take it over */
                    p->playing = 1;
                    p->serial = (uint8_t)(p->serial >= 255u ? 1u : p->serial + 1u);
                    p->since = now;
                    r->play_after = 0;
                } else r->play_after = (uint8_t)(r->toplay && (PV_TRK->flags & PV_F_PLAYING));   /* not after STOP (R2) */
                r->complete = 1;
                u->complete_until = now + 2000u;
                u->save_dirty = 1;
            }
            u->dirty = 1;
        }
    }
}

/* The message box (Codebase, Messages; matched to the stock confirmation box, 2026-11-29): drawn into the
 * frame about to be shown, after every other overlay, just before the stock flip (cm4_cpu.c calls pads_flip
 * instead of the flip: make_release.py points its flip word here). As the stock box ("Del unused WAVs?",
 * measured: emulator screenshots bench/pads-2c c2pack-clean-confirm, k-projdel-confirm): grey x 20-299, rows
 * 150-189, the whole width (the stock OK button's place too; no button); white text from x 26, the large font's
 * 16-row cell at rows 162-177; the small font, centred on that cell, when the large does not fit; cut at a whole
 * character. Colours from the stock palette (the theme's): 1 the box, 15 the text (the screenshot's ink reads
 * 255). Font: the stock one (descriptor 0x300000D0: data, width, height; rows of (width + 7) / 8 bytes, most
 * significant bit first, from the top; 2x draws each dot 2 x 2. Read: Font::DrawChar2x 0x0813706C, Font::DrawChar
 * 0x08136EA0). Frame buffer rows run top-down (as Cobalt's cm4_cpu.c draws). */
#define STOCK_FLIP ((void (*)(void *, int, int, int))0x08101431u)                /* Display::FlipBuffer */
#define BACK_BUFFER ((const uint8_t *(*)(void *, int))0x0810147fu)               /* Display::BackBuffer */
#define STOCK_FONT ((const volatile uint8_t *)0x300000d0u)
#define STOCK_PALETTE ((const volatile uint32_t *)0x0814d918u)                   /* blue, green, red, alpha */
#define BOX_X 20u
#define BOX_Y 150u
#define BOX_W 280u
#define BOX_H 40u
#define BOX_TEXT_X 26u
#define BOX_CELL_Y 162u            /* top row of the large font's cell */
static int fb_ok(uint32_t a, uint32_t n) {
    return (a >= 0xc0000000u && n <= 0x4000000u && a <= 0xc4000000u - n) ||
           (a >= 0x24000000u && n <= 0x80000u && a <= 0x24080000u - n) ||
           (a >= 0x30000000u && n <= 0x48000u && a <= 0x30048000u - n);
}
static void fb_pixel(uint8_t *p, unsigned fmt, uint32_t c) {
    unsigned r = (c >> 16) & 255u, g = (c >> 8) & 255u, b = c & 255u;
    switch (fmt) {
    case 1: *(uint32_t *)p = 0xff000000u | c; break;
    case 2: p[0] = (uint8_t)b; p[1] = (uint8_t)g; p[2] = (uint8_t)r; break;
    case 3: *(uint16_t *)p = (uint16_t)(0x8000u | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)); break;
    case 4: *(uint16_t *)p = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); break;
    default: break;
    }
}
static void box_draw(const uint8_t *d, const char *t) {
    if (!d) return;
    uint8_t *px = *(uint8_t *const *)d;
    unsigned w = *(const uint16_t *)(d + 4), h = *(const uint16_t *)(d + 6), fmt = d[8], bpp = *(const uint16_t *)(d + 10);
    if (w != 320u || h != 240u) return;
    if (!((fmt == 1u && bpp == 4u) || (fmt == 2u && bpp == 3u) || ((fmt == 3u || fmt == 4u) && bpp == 2u))) return;
    if (!fb_ok((uint32_t)px, w * h * bpp)) return;
    uint32_t grey = STOCK_PALETTE[1] & 0xffffffu, ink = STOCK_PALETTE[15] & 0xffffffu;
    for (unsigned y = BOX_Y; y < BOX_Y + BOX_H; y++) {
        uint8_t *p = px + (y * w + BOX_X) * bpp;
        for (unsigned x = 0; x < BOX_W; x++, p += bpp) fb_pixel(p, fmt, grey);
    }
    const uint8_t *data = *(const uint8_t *const volatile *)STOCK_FONT;
    unsigned fw = *(const volatile uint16_t *)(STOCK_FONT + 4), fh = *(const volatile uint16_t *)(STOCK_FONT + 6);
    if (fw == 0u || fw > 16u || fh == 0u || fh > 10u) return;          /* the stock font is 6 x 8 (measured); 10
                                                                          rows at 2x still end inside the box (M-6) */
    unsigned cb = (fw + 7u) >> 3, gsz = cb * fh;
    uint32_t da = (uint32_t)data;
    if (!((da >= 0x08100000u && da <= 0x08200000u - 96u * gsz) || fb_ok(da, 96u * gsz))) return;
    unsigned room = BOX_X + BOX_W - BOX_TEXT_X, n = 0;
    while (n < 47u && t[n]) n++;
    unsigned k = n * fw * 2u <= room ? 2u : 1u;
    if (n * fw * k > room) n = room / (fw * k);                        /* cut at a whole character */
    unsigned y0 = k == 2u ? BOX_CELL_Y : BOX_CELL_Y + fh / 2u;         /* the small cell centred on the large */
    for (unsigned c = 0; c < n; c++) {
        unsigned ch = (uint8_t)t[c];
        if (ch < 0x20u || ch > 0x7fu) ch = '?';
        const uint8_t *g = data + (ch - 0x20u) * gsz;
        unsigned xc = BOX_TEXT_X + c * fw * k;
        for (unsigned r = 0; r < fh; r++, g += cb) {
            uint32_t bits = 0;
            for (unsigned j = 0; j < cb; j++) bits = bits << 8 | g[j];
            for (unsigned col = 0; col < fw; col++) {
                if (!(bits >> (cb * 8u - 1u - col) & 1u)) continue;
                for (unsigned dy = 0; dy < k; dy++)
                    for (unsigned dx = 0; dx < k; dx++)
                        fb_pixel(px + ((y0 + r * k + dy) * w + xc + col * k + dx) * bpp, fmt, ink);
            }
        }
    }
}
void pads_flip(void *display, int layer, int a2, int a3) {
    struct pv_ui *u = ui();                               /* the object is in external memory (EXT_MALLOC); a
                                                             pointer outside it is not read */
    if (u && (uint32_t)u >= 0xc0000000u && fb_ok((uint32_t)u, sizeof *u) && *(const uint32_t *const *)u->view == pads_vt &&
        box_on(u, GET_TICK()))                                /* our object, not a stale pointer's old memory (I-4) */
        box_draw(BACK_BUFFER(display, layer), u->banner);
    STOCK_FLIP(display, layer, a2, a3);
}

void pads_tick(void *watchdog) {
    MAIN_ALIVE(watchdog);
    struct pv_ui *u = ui();
    if (!u) return;
    uint32_t now = GET_TICK();
    uint8_t cuts = (uint8_t)(PV_METERS->card >> 1);          /* the card fell behind (warn only, 2026-11-29):
                                                                  say so once per episode */
    if (cuts != u->cuts_seen) {
        u->cuts_seen = cuts;
        msg(u, "Card overload");
        u->dirty = 1;
    }
    fset_apply(u);                                            /* a loaded file's own settings */
    for (unsigned i = 0; i < PV_PADS; i++) {                  /* the file format check's answer */
        uint8_t res = u->fmt_res[i];
        if (!res) continue;
        u->fmt_res[i] = 0;
        if (res != 3u) continue;
        struct pv_pad4 *p = &u->pad[i];
        if (p->state) pad_close(u, i);                        /* not playable; its line stays in pads.txt */
        p->failed = 1;
        banner(u, "Pad ", i + 1u, ": wrong format");
        u->dirty = 1;
    }
    for (unsigned i = 0; i < PV_PADS; i++) {
        struct pv_pad4 *p = &u->pad[i];
        if (p->state == 1) {
            if (pad_open(i)) {
                p->state = 2;
                struct pv_ext4 *x = &u->ext[i];
                uint32_t spb = PV_XPORT->bar_samples / 4u;    /* phase 5: a recording's Beat Count, its length in beats
                                                                  (design: as the file's beat count) */
                if (x->beats_len && spb) {
                    uint32_t nb = (pad_frames(i) + spb / 2u) / spb;
                    x->beats = (uint16_t)(nb < 1u ? 1u : nb > PV_BEATS_MAX ? PV_BEATS_MAX : nb);
                    u->save_dirty = 1;
                }
                x->beats_len = 0;
                send_set(u, i); u->dirty = 1;
            }
            else if (now - p->since > PAD_OPEN_MS) {         /* close it, in case it opens late (review M-7) */
                p->state = 0; p->failed = 1; u->dirty = 1;
                QUEUE_OPEN(STREAMER, PV_ID0 + i, 0, 1, 0);
            }
        } else if (p->state == 2 && !pad_open(i)) {
            if (now - p->since > (u->redo[i] ? PAD_OPEN_MS : 3000u)) {
                p->state = 0; p->playing = 0; p->failed = 1; u->dirty = 1;   /* closed elsewhere; path kept */
                send_set(u, i);
            }
        } else if (p->state == 2 && now - p->since > 2000u) {  /* a card error left its file dead: stock would play
                                                                  silence from there until a restart. Opened again, with
                                                                  the silence read into memory dropped; a playing pad
                                                                  plays on. At most once in 2,000 ticks a pad, about a
                                                                  second */
            u->redo[i] = 0;
            if (stream_dead(PV_ID0 + i)) {
                u->redo[i] = 1; u->redo_n++;
                p->since = now;
                QUEUE_OPEN(STREAMER, PV_ID0 + i, p->path, 1, 0);
            }
        }
    }
    if (now - u->last_send > 1000u) {                         /* resend: a dropped message is repaired */
        u->last_send = now;
        u->resend_i = 1;
    }
    if (u->resend_i) {                                        /* CPU performance (2026-12-08): one pad per screen
                                                                  pass, not all at once: a burst of messages made one
                                                                  audio block a second about 25% heavier (emulator) */
        unsigned i = u->resend_i - 1u;
        if (i < PV_PADS) {
            if (u->pad[i].state == 2 || u->pad[i].playing) { send_set0(u, i); send_play(u, i); }   /* a
                                                                  pad playing its hold while its file opens (dead-man) */
            if (u->rec[i].phase == RP_ARMED) { send_set0(u, i); rec_send(u, i); }   /* the track comes with the
                                                                  settings: the audio side records that track */
        } else if (i < PV_PADS + 4u) {                        /* phase 4 settings: four pads a second (the node takes
                                                                  64 messages a block; Firmware facts) */
            unsigned j = u->ext_rr++ & 15u;
            if (u->pad[j].state == 2 || u->pad[j].playing) send_ext(u, j);
        } else {
            if (u->cmd_value) send(PV_MSG_CMD, u->cmd_value); /* same serial: acted on once */
            send(PV_MSG_FOCUS, u->focus_sent);
            send(PV_MSG_LR, u->lr_sent);
            send(PV_MSG_BOOT, u->boot);
        }
        u->resend_i = i + 2u > PV_PADS + 5u ? 0u : i + 2u;
    }
    uint32_t seq = u->load_seq;
    if (seq != u->reset_seq) { u->reset_seq = seq; pads_reset(u); }   /* the old project's pads stop at once */
    if (seq != u->applied_seq && (int32_t)(now - u->load_tick) >= (int32_t)LOAD_SETTLE_MS) {   /* M-C */
        apply_load(u);
        u->save_dirty = 0;
        build_save(u);                                        /* publish first, then release the save guard */
        u->applied_seq = seq;                                 /* (fourth review, M-B) */
        u->loads++;
    }
    if (u->save_dirty) {
        u->save_dirty = 0;
        build_save(u);
        if (u->load_seq == u->applied_seq) SESSION[0x73a1] = 1;   /* a pad change is an unsaved change: stock enables
                                                                  Save on it (Session::IsDirty reads it; read) */
    }
    if (u->banner_until && (int32_t)(now - u->banner_until) >= 0) u->banner_until = 0;   /* the box closes on
                                                                  every page (review 2026-11-30 I-4) */
    if (PV_IFACE->bar_red_until && (int32_t)(now - PV_IFACE->bar_red_until) >= 0) PV_IFACE->bar_red_until = 0;   /* I-3 */
    if ((int32_t)(now - u->bar_next) >= 0) {                  /* the header stream bar (cm4_cpu.c draws it) */
        u->bar_next = now + 100u;
        pv_backup_on();
        PV_IFACE->bar_used = room_after(u, PV_PADS);
    }
    {                                                         /* the message box: a redraw while it shows, every
                                                                  40 ms, and once after it closes (the frame is
                                                                  only sent when something is dirty: read, Cobalt
                                                                  pc_m4.c; root + 0x38 / 0x39 per layer, as gr_m4.h) */
        uint32_t on = (uint32_t)box_on(u, now);
        if ((on || u->box_shown) && (!on || !u->box_shown || now - u->box_nudge >= 40u)) {
            u->root[0x38] = 1; u->root[0x39] = 1;
            u->box_nudge = now;
            u->box_shown = on;
        }
    }
    if (u->to_pads && (int32_t)(now - u->to_pads) > 1000) u->to_pads = 0;   /* no Edit select followed: forget it */
    {                                                         /* stage 7b: Metronome Rec clicks while a pad records */
        int armed = 0;
        for (unsigned i = 0; i < PV_PADS; i++) if (u->rec[i].phase == RP_ARMED) armed = 1;
        uint16_t node = METRO_NODE, pid = METRO_MODE;
        uint32_t mode = 0;
        MIXER_GETPARAM(SESSION, &node, &pid, &mode);
        uint32_t mbox = MBOX_HOLDER;
        int want = armed && mode == 1u;
        if (mbox && want && (!u->metro_forced || now - u->metro_sent > 1000u)) {
            MBOX_SET(mbox, METRO_NODE, METRO_MODE, 2);      /* resent: stock may send its own value meanwhile */
            u->metro_forced = 1; u->metro_sent = now;
        } else if (mbox && !want && u->metro_forced) {
            MBOX_SET(mbox, METRO_NODE, METRO_MODE, (int)mode);   /* the stored setting again */
            u->metro_forced = 0;
        }
    }
    prev_tick(u, now);                                        /* 7a */
    kb_tick(u, now);
    act_tick(u, now);                                         /* a file action (2c) */
    rec_tick(u, now);                                         /* recording into pads (phase 3) */
    if (u->kb && !u->shown) {         /* the keyboard closes to the stock page (Edit), not to ours (measured:
                                         emulator 2026-11-19): show the Pads page again; its shown event reads the name */
        uint8_t *cur = *(uint8_t **)(u->root + 0x34), *app = app_of(u);
        if (app && cur == app + NE_IN_APP) u->kb_seen = 1;
        else if (u->kb_seen && cur) SET_SCREEN(u->root, u->view);
    }
    if (u->clean_seq != u->clean_seen) {                      /* Clean finished: say so on the projects page */
        u->clean_seen = u->clean_seq;
        if (u->clean_err == -5) msg(u, "A pad is recording");   /* also project Delete and Rename refused */
        else if (u->clean_err) msg(u, "Clean failed");
        else banner(u, "Deleted ", u->clean_count, u->clean_count == 1u ? " WAV" : " WAVs");
    }
    uint32_t on_pads = PV_TRK->on_pads;                           /* the Edit page's pad tags */
    if (on_pads != u->tl_pads && u->punch) { u->tl_pads = on_pads; u->punch[PAGE_TL + TL_REDRAW] = 1; }
    test_tick(u, now);
    cy_tick(u, now);
}

static void project_file(struct pv_ui *u, const char *project) {
    PROJECT_DIR(u->cpath, PRESET_MGR, project);
    sappend(u->cpath, "/pads.txt", sizeof u->cpath);
}

/* Card task, at a load: pads in load_buf whose file is not on the card (open says no file or no path). */
static uint32_t find_missing(struct pv_ui *u) {
    uint32_t n = u->load_len < PV_FILE_MAX ? u->load_len : PV_FILE_MAX, mask = 0;
    const char *b = u->load_buf;
    if (n < 8u || b[0] != 'P' || b[1] != 'A') return 0;
    unsigned nums = pads_nums(b[5]);
    uint32_t k = 0;
    while (k < n) {
        while (k < n && b[k] != '\n') k++;                   /* to the next line */
        if (k < n) k++;
        if (k + 2u > n || b[k] != 'P' || b[k + 1] != ' ') continue;
        k += 2;
        unsigned pad = 0;
        for (unsigned j = 0; j < nums; j++) {
            unsigned val = 0;
            while (k < n && b[k] == ' ') k++;
            if (k < n && b[k] == '-') k++;                    /* version 3 levels can be negative */
            while (k < n && b[k] >= '0' && b[k] <= '9') val = val * 10u + (unsigned)(b[k++] - '0');
            if (j == 0) pad = val;
        }
        while (k < n && b[k] == ' ') k++;
        unsigned m = 0;
        while (k < n && b[k] != '\n' && b[k] != '\r' && m + 1u < sizeof u->tpath) u->tpath[m++] = b[k++];
        u->tpath[m] = 0;
        if (pad >= PV_PADS || !m) continue;
        int r = F_OPEN(u->fil, u->tpath, FA_READ);
        if (r == 0) F_CLOSE(u->fil);
        else if (r == FR_NO_FILE || r == FR_NO_PATH) mask |= 1u << pad;
    }
    return mask;
}

/* ------------------------------------------------------------------ card task: file jobs and Clean (2c) */
/* d = base with "-n" before its extension. */
static void unique_name(char *d, const char *base, unsigned n) {
    unsigned len = slen(base), dot = len;
    for (unsigned k = len; k > 0; k--) { if (is_sep(base[k - 1])) break; if (base[k - 1] == '.') { dot = k - 1; break; } }
    char num[8] = "-";
    fmt_u(num + 1, n);
    unsigned m = 0;
    for (unsigned k = 0; k < dot && m + 1 < 256u; k++) d[m++] = base[k];
    for (unsigned k = 0; num[k] && m + 1 < 256u; k++) d[m++] = num[k];
    for (unsigned k = dot; k < len && m + 1 < 256u; k++) d[m++] = base[k];
    d[m] = 0;
}
/* A copy: opened on the first pass, then job_pieces() pieces a pass (through CARD_BUF, inside one
 * pass). Returns 1 when finished; a failed copy removes what it wrote. */
static int job_copy(struct pv_ui *u, char *src, char *dst, uint32_t flags, int *err) {
    if (!u->job_phase) {
        char base[256];
        if (u->jmade) { F_UNLINK(dst); u->jmade = 0; }        /* tried again: what the last try wrote */
        scopy(base, dst, sizeof base);
        int r = F_OPEN(u->fil_s, src, FA_READ);
        if (r) { *err = r; return 1; }
        for (unsigned n = 1; n < 100u; n++) {
            if (n > 1u) unique_name(dst, base, n);
            r = F_OPEN(u->fil_d, dst, FA_WRITE | ((flags & J_OVERWRITE) ? FA_CREATE_ALWAYS : FA_CREATE_NEW));
            if (r != FR_EXIST || !(flags & J_UNIQUE)) break;
        }
        if (r) { F_CLOSE(u->fil_s); *err = r; return 1; }
        u->job_phase = 1;
        u->jmade = u->job.op == OP_COPY;
        u->job.bytes = 0;
        return 0;
    }
    for (unsigned k = job_pieces(); k--;) {
        unsigned got = 0, wrote = 0;
        int r = F_READ(u->fil_s, CARD_BUF, T_PIECE, &got);
        if (!r && got) { r = F_WRITE(u->fil_d, CARD_BUF, got, &wrote); if (!r && wrote != got) r = -2; }
        if (!r) u->job.bytes = u->job.bytes + got;
        if (r || got < T_PIECE) {
            CARD_ALIVE();
            int c = F_CLOSE(u->fil_d);
            F_CLOSE(u->fil_s);
            if (!r && c) r = c;
            CARD_ALIVE();
            if (r && !F_UNLINK(dst)) u->jmade = 0;
            u->job_phase = 0;
            *err = r;
            return 1;
        }
    }
    return 0;
}
/* 6r, Normalize: every sample times tgain, rounded, held to the format's range; n bytes of whole frames. */
static void norm_buf(struct pv_ui *u, uint8_t *b, uint32_t n) {
    float g = u->tgain;
    if (u->tbits == 16u)
        for (uint32_t j = 0; j + 2u <= n; j += 2u) {
            float x = (float)(int16_t)(b[j] | b[j + 1] << 8) * g;
            int32_t v = (int32_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
            v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
            b[j] = (uint8_t)v; b[j + 1] = (uint8_t)(v >> 8);
        }
    else
        for (uint32_t j = 0; j + 3u <= n; j += 3u) {
            int32_t v0 = (int32_t)((uint32_t)b[j] << 8 | (uint32_t)b[j + 1] << 16 | (uint32_t)b[j + 2] << 24) >> 8;
            float x = (float)v0 * g;
            int32_t v = (int32_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
            v = v > 8388607 ? 8388607 : v < -8388608 ? -8388608 : v;
            b[j] = (uint8_t)v; b[j + 1] = (uint8_t)(v >> 8); b[j + 2] = (uint8_t)(v >> 16);
        }
}
static void norm_peak(struct pv_ui *u, const uint8_t *b, uint32_t n) {
    uint32_t pk = u->tpeak;
    if (u->tbits == 16u)
        for (uint32_t j = 0; j + 2u <= n; j += 2u) {
            int32_t v = (int16_t)(b[j] | b[j + 1] << 8);
            uint32_t a = (uint32_t)(v < 0 ? -v : v);
            if (a > pk) pk = a;
        }
    else
        for (uint32_t j = 0; j + 3u <= n; j += 3u) {
            int32_t v = (int32_t)((uint32_t)b[j] << 8 | (uint32_t)b[j + 1] << 16 | (uint32_t)b[j + 2] << 24) >> 8;
            uint32_t a = (uint32_t)(v < 0 ? -v : v);
            if (a > pk) pk = a;
        }
    u->tpeak = pk;
}
#define NORM_TARGET 0.891250938f   /* -1 dB of full scale (2026-12-02) */
/* n2: Trim's card transfers. FatFs moves the whole blocks of a read or write straight between the card and the
 * caller's buffer, at buffer + (bytes to the file's next block boundary); the card DMA puts a transfer on an address
 * that is not a multiple of 4 one to three bytes early (2026-11-19). 6r-7f read 4,095-byte pieces from the
 * source's data start: most blocks landed at odd addresses, and Normalize wrote noise (2026-12-04). So each piece is
 * read to CARD_BUF + (its file position mod 8) and written from CARD_BUF + (that position mod 8): the whole blocks
 * then sit on 8-byte boundaries. T_PIECE is whole frames of every format (2, 3, 4, 6, 8 bytes) and whole sectors, so
 * the source stays at tso mod 8 and the destination at 44 mod 8 = 4 (T_AL) piece after piece. */
#define T_AL 4u
/* Card task: job.dst, a whole new file, takes job.src's place: phase 3 deletes the old file, 4 renames the new one. One
 * card call a pass, tried again on a card error. Until 2026-12-18 an error in either ended the action at once, and one
 * that came after the old file's entry was already gone deleted the new file too: the audio was lost. Now the new file is
 * deleted only while the old one is known to be there; else it stays, as <name>.wav.tmp, and the error is 103. */
FN3 static int job_swap(struct pv_ui *u, int *err) {
    int card, r = u->job_phase == 3u ? F_UNLINK(u->job.src) : F_RENAME(u->job.dst, u->job.src);
    card = r == FR_DISK_ERR || r == FR_INVALID_OBJECT;
    if (u->jtry && r == FR_NO_FILE) r = 0;                    /* done by the try before */
    if (!r) {
        u->jtry = 0;
        if (u->job_phase++ == 3u) return 0;
    } else if (card && u->jtry < 5u) { u->jtry++; u->jwait = GET_TICK(); SD_LAST_FAILED = 0; return 0; }
    else if (u->job_phase == 3u && !card) F_UNLINK(u->job.dst);
    else r = -3;
    u->job_phase = 0;
    *err = r;
    return 1;
}
/* Card task, Trim (phase 4): frames trim_s ... trim_s + trim_n - 1 of job.src into job.dst (a new PCM WAV of the same
 * format, then the chunks of set_write), then job.dst replaces job.src. Done over passes of up to 32 KB, as a copy. The audio before
 * the kept part is passed over with a seek. Save is Trim of the whole file. Normalize (6r)
 * is Save in two runs over the file: phase 2 finds the largest sample, then the copy multiplies every sample so that
 * one sits at -1 dB; the source is opened again for each run, and reads are whole frames. */
static int job_trim(struct pv_ui *u, int *err) {
    if (u->job_phase >= 3u) return job_swap(u, err);
    if (u->job_phase == 2u) {                                 /* 6r: the peak scan */
        int r = 0;
        for (unsigned k = job_pieces(); k-- && !r && u->tscan;) {
            unsigned got = 0;
            uint32_t want = u->tscan < T_PIECE ? u->tscan : T_PIECE;
            uint8_t *b = (uint8_t *)CARD_BUF + u->tso;
            r = F_READ(u->fil_s, b, want, &got);
            if (!r && got != want) r = -7;
            if (r) break;
            norm_peak(u, b, got);
            u->tscan -= got;
        }
        if (!r && u->tscan) return 0;
        F_CLOSE(u->fil_s);
        if (!r && !u->tpeak) r = -8;                          /* silent: nothing to raise, the file stays */
        if (r) { u->job_phase = 0; *err = r; return 1; }
        u->tgain = NORM_TARGET * (u->tbits == 16u ? 32768.0f : 8388608.0f) / (float)u->tpeak;
        u->tscanned = 1;
        u->job_phase = 0;                                     /* the copy, from the header again */
        return 0;
    }
    if (!u->job_phase) {
        unsigned got = 0;
        int r = F_OPEN(u->fil_s, u->job.src, FA_READ);
        if (r) { *err = r; return 1; }
        r = F_READ(u->fil_s, CARD_BUF, 4096u, &got);
        const uint8_t *b = (const uint8_t *)CARD_BUF;
        uint32_t ch = 0, bits = 0, code = 0, doff = 0, dlen = 0, rate = 0, sub = 1;
        if (!r && got >= 12u && le(b, 4) == 0x46464952u && le(b + 8, 4) == 0x45564157u)
            for (unsigned o = 12; o + 8u <= got;) {
                uint32_t id = le(b + o, 4), len = le(b + o + 4, 4);
                if (id == 0x20746d66u && o + 24u <= got) {
                    code = le(b + o + 8, 2); ch = le(b + o + 10, 2); rate = le(b + o + 12, 4); bits = le(b + o + 22, 2);
                    sub = code == 0xfffeu ? (len >= 40u && o + 34u <= got ? le(b + o + 32, 2) : 0u) : 1u;   /* extensible:
                                                                  its SubFormat's first 2 bytes, 1 = PCM */
                }
                if (id == 0x61746164u) { doff = o + 8u; dlen = len; break; }   /* "data" */
                if (len > 0x100000u) break;
                o += 8u + len + (len & 1u);
            }
        uint32_t ba = ch * (bits / 8u);
        if (r || !doff || !ba || ba > 8u || (code != 1u && code != 0xfffeu)
            || rate != 48000u || (bits != 16u && bits != 24u) || sub != 1u) {   /* 6j: only what a pad plays (48 kHz,
                                                                  16 or 24-bit PCM); the header written below says so,
                                                                  so any other file was changed for good (review
                                                                  2026-12-02 I-5) */
            F_CLOSE(u->fil_s); *err = r ? r : -6; return 1;
        }
        uint32_t n = u->trim_n, avail = dlen / ba;
        if (u->trim_s >= avail) { F_CLOSE(u->fil_s); *err = -7; return 1; }
        if (n > avail - u->trim_s) n = avail - u->trim_s;
        uint32_t at = doff + u->trim_s * ba;                  /* byte of the source where the kept part begins */
        u->tso = at & 7u;
        r = F_LSEEK(u->fil_s, at, at, 0);                     /* until 2026-12-19 opened again and read up to there */
        if (r) { F_CLOSE(u->fil_s); *err = r; return 1; }
        if (u->tnorm && !u->tscanned) {                       /* 6r: the scan first */
            u->tbits = bits; u->tpeak = 0;
            u->tscan = n * ba;
            u->job_phase = 2;
            return 0;
        }
        r = F_OPEN(u->fil_d, u->job.dst, FA_WRITE | FA_CREATE_ALWAYS);
        if (r) { F_CLOSE(u->fil_s); *err = r; return 1; }
        uint8_t *w = u->wbuf;                                 /* the header: PCM, as stock writes a take */
        uint32_t bytes = n * ba, extra = (bytes & 1u) + (u->tacid ? 32u : 0u) + SET_CHUNK;   /* set_write: the chunks after the data */
        static const char hd[4][4] = {{'R', 'I', 'F', 'F'}, {'W', 'A', 'V', 'E'}, {'f', 'm', 't', ' '}, {'d', 'a', 't', 'a'}};
        unsigned k = 0;
        #define T8(v) (w[k++] = (uint8_t)(v))
        #define T32(v) do { uint32_t x_ = (v); T8(x_); T8(x_ >> 8); T8(x_ >> 16); T8(x_ >> 24); } while (0)
        for (unsigned j = 0; j < 4u; j++) T8(hd[0][j]);
        T32(36u + bytes + extra);
        for (unsigned j = 0; j < 4u; j++) T8(hd[1][j]);
        for (unsigned j = 0; j < 4u; j++) T8(hd[2][j]);
        T32(16u); T8(1); T8(0); T8(ch); T8(0); T32(48000u); T32(48000u * ba); T8(ba); T8(0); T8(bits); T8(0);
        for (unsigned j = 0; j < 4u; j++) T8(hd[3][j]);
        T32(bytes);
        #undef T8
        #undef T32
        unsigned done = 0;
        if (F_WRITE(u->fil_d, w, k, &done) || done != k) { F_CLOSE(u->fil_d); F_CLOSE(u->fil_s); F_UNLINK(u->job.dst); *err = -2; return 1; }
        u->tcopy = bytes;
        u->tbytes = bytes;
        u->job_phase = 1;
        return 0;
    }
    int r = 0;
    for (unsigned k = job_pieces(); k-- && !r && u->tcopy;) {
        unsigned got = 0, done = 0;
        uint32_t want = u->tcopy < T_PIECE ? u->tcopy : T_PIECE;
        uint8_t *b = (uint8_t *)CARD_BUF, *s = b + u->tso;
        r = F_READ(u->fil_s, s, want, &got);
        if (!r && got != want) r = -7;                        /* the file is shorter than its header says */
        if (r) break;
        if (u->tnorm) norm_buf(u, s, got);
        if (u->tso < T_AL) for (uint32_t j = got; j--;) b[T_AL + j] = s[j];   /* n2: to T_AL, as the destination */
        else if (u->tso > T_AL) for (uint32_t j = 0; j < got; j++) b[T_AL + j] = s[j];
        r = F_WRITE(u->fil_d, b + T_AL, got, &done);
        if (!r && done != got) r = -2;
        u->tcopy -= got;
    }
    if (!r && u->tcopy) return 0;               /* more next pass */
    if (!r) { r = set_write(u); u->job.bytes = u->tbytes; }
    CARD_ALIVE();
    int c = F_CLOSE(u->fil_d);
    F_CLOSE(u->fil_s);
    if (!r && c) r = c;
    CARD_ALIVE();
    if (!r && !(u->job.flags & J_KEEP)) { u->job_phase = 3; u->jtry = 0; return 0; }   /* whole on the card: job_swap,
                                                                 from the next pass */
    if (r) F_UNLINK(u->job.dst);                              /* the source is untouched; J_KEEP: the new file stays */
    u->job_phase = 0;
    *err = r;
    return 1;
}
#include "pads_browse_m4.h"
/* A job ended with err. After a card error it runs again from its start, up to 3 more times; 1: it will. On a later try,
 * what the failed one had already done on the card is not an error. */
#define JOB_WAIT 400u                                          /* ticks, about 0.2 s (Firmware facts: 2,000 a second) */
FN3 static int job_again(struct pv_ui *u, int *err) {
    unsigned op = u->job.op;
    int e = *err;
    if ((e == FR_DISK_ERR || e == FR_INVALID_OBJECT) && u->jtry < 3u) {
        u->jtry++; u->jwait = GET_TICK();
        u->job_phase = 0; u->tphase = 0; u->tscanned = 0;
        SD_LAST_FAILED = 0;
        return 1;
    }
    if (u->jtry) {
        int gone = e == FR_NO_FILE || e == FR_NO_PATH;
        if ((op == OP_DELETE || op == OP_RMTREE) && gone) e = 0;
        else if (op == OP_NEWDIR && e == FR_EXIST) e = 0;
        else if (op == OP_RENAME && gone) {                    /* a file or a folder, there under its new name */
            if (!F_OPEN(u->fil_s, u->job.dst, FA_READ)) { F_CLOSE(u->fil_s); e = 0; }
            else if (!F_OPENDIR(u->dir, u->job.dst)) { F_CLOSEDIR(u->dir); e = 0; }
        }
        *err = e;
    }
    u->jtry = 0; u->jmade = 0;
    return 0;
}
static void job_run(struct pv_ui *u) {
    if (u->job.req == u->job.done) return;
    if (u->jtry && GET_TICK() - u->jwait < JOB_WAIT) return;
    int err = 0;
    switch (u->job.op) {
    case OP_COPY: if (!job_copy(u, u->job.src, u->job.dst, u->job.flags, &err)) return; break;
    case OP_RENAME: err = F_RENAME(u->job.src, u->job.dst); break;
    case OP_DELETE: err = F_UNLINK(u->job.src); break;
    case OP_MKDIR: err = F_MKDIR(u->job.src); if (err == FR_EXIST) err = 0; break;
    case OP_NEWDIR: err = F_MKDIR(u->job.src); break;
    case OP_RMTREE:
        if (!u->tphase) { scopy(u->ts, u->job.src, sizeof u->ts); u->tbase = slen(u->ts); u->tphase = 1; }
        if (!tree_rm(u, &err)) return;
        u->tphase = 0;
        break;
    case OP_COUNT: if (!tree_count(u, &err)) return; break;
    case OP_CPTREE: if (!tree_cp(u, &err)) return; break;
    case OP_TRIM: if (!job_trim(u, &err)) return; break;
    default: err = -1; break;
    }
    if (job_again(u, &err)) return;
    u->job.err = err;
    __asm__ volatile("" ::: "memory");
    u->job.done = u->job.req;
}

/* 1: the file at path holds needle (case ignored); 0: it does not, or there is no such file; -1: it could not be
 * read. Read in 2 KB pieces into CARD_BUF, each keeping the needle's length less one from the piece before. n2:
 * every piece lands at CARD_BUF + 256, the kept bytes just before it (7a-c14 read to write_buf + keep: the card
 * DMA put those blocks up to 3 bytes early , which could lose a name across a piece's start and let Clean
 * delete a file in use). */
static int file_has(struct pv_ui *u, const char *path, const char *needle) {
    int r = F_OPEN(u->fil, path, FA_READ);
    if (r == FR_NO_FILE || r == FR_NO_PATH) return 0;
    if (r) return -1;
    unsigned nl = slen(needle), keep = 0, found = 0;
    char *const r0 = CARD_BUF + 256;                       /* 8-byte aligned; keep is at most 254 */
    if (!nl || nl > 255u) { F_CLOSE(u->fil); return -1; }
    for (;;) {
        unsigned got = 0;
        if (F_READ(u->fil, r0, 2048u, &got)) { F_CLOSE(u->fil); return -1; }
        char *b = r0 - keep;
        unsigned n = keep + got;
        for (unsigned k = 0; k + nl <= n && !found; k++) {
            unsigned m = 0;
            while (m < nl && lower(b[k + m]) == lower(needle[m])) m++;
            if (m == nl) found = 1;
        }
        if (found || !got) break;
        keep = nl - 1u < n ? nl - 1u : n;
        for (unsigned k = 0; k < keep; k++) (r0 - keep)[k] = b[n - keep + k];   /* forward: the source lies above */
    }
    F_CLOSE(u->fil);
    return (int)found;
}
/* src as stock writes names in assets.xml: & as &amp;, ' as &apos; (FAT names cannot hold " < >); 0 when it fits
 * in cap, -1 when not (Clean then stops, deleting nothing). */
static int xml_escape(char *dst, const char *src, unsigned cap) {
    unsigned n = 0;
    for (; *src; src++) {
        const char *e = *src == '&' ? "&amp;" : *src == '\'' ? "&apos;" : 0;
        do {
            if (n + 2u > cap) return -1;
            dst[n++] = e ? *e++ : *src;
        } while (e && *e);
    }
    dst[n] = 0;
    return 0;
}
static int is_wav(const char *n) {
    unsigned l = slen(n);
    return l > 4u && n[l - 4] == '.' && lower(n[l - 3]) == 'w' && lower(n[l - 2]) == 'a' && lower(n[l - 1]) == 'v';
}
/* A file the pads hold now, in memory: a pad's file, a recording's file, the clipboard's. Clean keeps it whether or
 * not the saved pads.txt names it yet (review 2026-11-27 3m I1: a recording that ends between Clean's save and its
 * deletes). dir may start with a drive and need not start with a separator. */
static int pads_hold(struct pv_ui *u, const char *dir, const char *name) {
    const char *q = dir[0] && dir[1] == ':' ? dir + 2 : dir;
    char full[256];
    full[0] = 0;
    if (!is_sep(q[0])) scopy(full, "\\", sizeof full);
    sappend(full, q, sizeof full);
    sappend(full, "\\", sizeof full);
    sappend(full, name, sizeof full);
    for (unsigned i = 0; i < PV_PADS; i++)
        if ((u->pad[i].path[0] && path_eq(u->pad[i].path, full)) ||
            (u->rec[i].phase != RP_NONE && u->rec[i].path[0] && path_eq(u->rec[i].path, full)))   /* a recording's file
                                                                  until it ends; then its pad holds it (3n I2) */
            return 1;
    if (prev_open() && path_eq(u->pr_path, full)) return 1;   /* 7c: the preview may still read it (review m-5) */
    return u->clip.has && u->clip.path[0] && path_eq(u->clip.path, full);
}

/* One folder of the project: delete its WAV files that neither assets.xml (takes) nor pads.txt (pads) names, in
 * batches of 32 (no file is deleted while the folder is being read). sub: the sub-folder name, or "" for the
 * project folder itself, whose sub-folders are listed into subs. Names starting with '-' (stock's recording in
 * progress) are kept. Returns 0, or the error that stopped it; nothing is deleted after a read error. */
static int clean_dir(struct pv_ui *u, const char *sub, unsigned *nsub) {
    char *folder = u->wpath;
    scopy(folder, u->cdir, 256);
    if (sub[0]) { sappend(folder, "\\", 256); sappend(folder, sub, 256); }
    for (unsigned round = 0; round < 64u; round++) {
        unsigned n = 0;
        int r = F_OPENDIR(u->dir, folder);
        if (r) return r;
        for (;;) {
            r = F_READDIR(u->dir, u->fno);
            const char *nm = (const char *)(u->fno + FNO_NAME);
            if (r || !nm[0]) break;
            if (u->fno[FNO_ATTRIB] & AM_DIR) {
                if (!sub[0] && round == 0 && nm[0] != '.' && *nsub < 8u) scopy(u->subs[(*nsub)++], nm, 64);
                continue;
            }
            if (!is_wav(nm) || nm[0] == '-' || slen(nm) > 62u) continue;
            char needle[136];
            needle[0] = 0;
            if (sub[0]) { put(needle, "\\"); sappend(needle, sub, sizeof needle); }
            sappend(needle, "\\", sizeof needle);
            sappend(needle, nm, sizeof needle);
            char esc[256];                                     /* stock writes assets.xml names escaped (& as &amp;,
                                                                  ' as &apos;): search it for that form (review
                                                                  2026-12-11 trunk C1: Clean deleted such takes) */
            int ka = xml_escape(esc, needle, sizeof esc) ? -1 : file_has(u, u->apath, esc);
            int kc = file_has(u, u->cfile, needle);
            if (ka < 0 || kc < 0) { r = -1; break; }
            if (ka || kc || pads_hold(u, folder, nm)) continue;
            scopy(u->dels[n++], nm, 64);
            if (n == 32u) break;
        }
        F_CLOSEDIR(u->dir);
        if (r) return r;
        for (unsigned k = 0; k < n; k++) {
            char *path = u->tpath;
            scopy(path, folder, 256);
            sappend(path, "\\", 256);
            sappend(path, u->dels[k], 256);
            if (F_UNLINK(path) == 0) u->clean_count = u->clean_count + 1u;
        }
        if (n < 32u) return 0;
    }
    return 0;
}
/* Clean (request 0x24, after stock saved the project): the project folder and its sub-folders, one level deep. */
static void clean_project(struct pv_ui *u, const char *project) {
    volatile struct pv_status *a = PV_STATUS;
    int err = 0;
    u->clean_count = 0;
    PROJECT_DIR(u->cdir, PRESET_MGR, project);
    if (a->magic == PV_MAGIC && a->recording) err = -3;        /* never while recording: the card is the recorder's */
    else if (rec_busy(u)) err = -5;                           /* nor while a pad records: its file is in no list
                                                                 yet (review 2026-11-27 3l I1) */
    else if (slen(u->cdir) > 200u) err = -4;
    else {
        scopy(u->apath, u->cdir, 256); sappend(u->apath, "\\assets.xml", 256);
        scopy(u->cfile, u->cdir, 256); sappend(u->cfile, "\\pads.txt", 256);
        unsigned nsub = 0;
        err = clean_dir(u, "", &nsub);
        for (unsigned k = 0; k < nsub && !err; k++) err = clean_dir(u, u->subs[k], &nsub);
    }
    u->clean_err = err;
    __asm__ volatile("" ::: "memory");
    u->clean_seq = u->clean_seq + 1u;
}

#ifndef TANZ_CPULOG
#define TANZ_CPULOG 0   /* the CPU log: test builds only (CPULOG=1 ./build.sh); none in releases (2026-12-11,
                           review 2026-12-11 trunk I1) */
#endif
#if TANZ_CPULOG
/* CPU log (cpulog_shared.h; survey brief B1). Card task, each pass: when the audio side has published a new second
 * and the transport position moved since the last one (the transport runs), append one line to cpulog-<n>.txt in
 * the loaded project's folder; a new file (first free n) each time the transport starts. A failed card call stops
 * the log until the transport starts again. */
FN3 static int cl_append(struct pv_ui *u, const char *txt, uint32_t len) {
    int r = F_OPEN(u->fil, u->cl_path, FA_WRITE);
    if (r) return r;
    unsigned done = 0;
    r = F_LSEEK(u->fil, u->cl_off, u->cl_off, 0);
    if (!r && (F_WRITE(u->fil, txt, len, &done) != 0 || done != len)) r = -2;
    if (F_CLOSE(u->fil) != 0 && !r) r = -3;
    if (!r) u->cl_off += len;
    return r;
}
/* A new file cpulog-<n>.txt (first free n) with its header line; 0 when done. */
FN2 static int cl_newfile(struct pv_ui *u) {
    if (slen(u->t.ldir) > 230u) return -1;
    unsigned n = 1;
    for (; n < 1000u; n++) {                                  /* until 2026-12-19 99, all used in `2027` */
        char *q = u->cl_path; scopy(q, u->t.ldir, 256); q += slen(q);
        q = put(q, "/cpulog-"); q = fmt_u(q, n); put(q, ".txt");
        int e = F_OPEN(u->fil, u->cl_path, FA_READ);
        if (e == 0) { F_CLOSE(u->fil); continue; }
        if (e != FR_NO_FILE) return e;
        break;
    }
    if (n >= 1000u) return -1;
    if (F_OPEN(u->fil, u->cl_path, FA_WRITE | FA_CREATE_ALWAYS) != 0) return -1;
    F_CLOSE(u->fil);
    u->cl_off = 0; u->cl_secs = 0; u->cl_lost = 0; u->cl_on = 1;
    static const char hdr[] = "sec blocks avg peak usb_irq usb_refused usb_failed usb_unplug t_part1 t_part2 lost "
                               "sd_rfail sd_wfail sd_notready sd_noanswer sd_crc sd_timeout sd_overrun sd_underrun sd_retry dead reopened\n";
                                                              /* avg, peak: tenths of a percent; t_*: the c12 timers in
                                                                 cycles per block (render start, gain loop, render end;
                                                                 hook before | after the stock player << 16; c5t parts
                                                                 1 and 2); the old names (n80 ... pmax) did not say this
                                                                 (review 2026-12-11 trunk I1) */
    return cl_append(u, hdr, sizeof hdr - 1u);
}
FN3 static void cpulog_card(struct pv_ui *u) {
    volatile struct cpulog_rec *v = CPULOG_REC;
    if (v->magic != CPULOG_MAGIC) return;
    uint16_t seq = v->seq;
    if (seq == u->cl_seq) return;
    struct cpulog_rec r;
    r.blocks = v->blocks; r.avg = v->avg; r.peak = v->peak;
    r.pmin = v->pmin; r.pmax = v->pmax;
    if (v->seq != seq) return;                               /* published while copying: next pass */
    uint32_t lost = (uint16_t)(seq - u->cl_seq - 1u);
    u->cl_seq = seq;
    int32_t pos = PV_XPORT->pos;
    int moving = pos != u->cl_pos;
    u->cl_pos = pos;
    if (!moving || !u->t.ldir[0]) { u->cl_on = 0; u->cl_fail = 0; return; }
    if (u->cl_fail) return;
    char *q;
    if (!u->cl_on) {                                          /* the transport started: a new file */
        if (cl_newfile(u)) { u->cl_fail = 1; return; }
        lost = 0;
    }
    u->cl_lost += lost;
    uint32_t dead = 0;                                        /* pads whose stream is dead */
    for (unsigned k = 0; k < PV_PADS; k++) dead += (uint32_t)stream_dead(PV_ID0 + k);
    const volatile uint32_t *sd = SD_STATS;
    uint32_t f[22] = {++u->cl_secs, r.blocks, r.avg, r.peak, USBH_LOG->irqs, USBH_LOG->naks, USBH_LOG->errs, USBH_LOG->drops,   /* usbh_log.h */
                      (uint32_t)r.pmin << 4, (uint32_t)r.pmax << 4, lost,
                      sd[SDS_RFAIL], sd[SDS_WFAIL], sd[SDS_NOTREADY], sd[SDS_NOANSWER], sd[SDS_CRC], sd[SDS_TIMEOUT],
                      sd[SDS_OVERRUN], sd[SDS_UNDERRUN], sd[SDS_RETRY], dead, u->redo_n};
    q = u->cl_line;
    for (unsigned k = 0; k < 22u; k++) { q = fmt_u(q, f[k]); *q++ = k < 21u ? ' ' : '\n'; }
    if (cl_append(u, u->cl_line, (uint32_t)(q - u->cl_line))) u->cl_fail = 1;
}
#endif

/* Card task (instead of project_request_dispatch in PcmStreamer::Run, which it calls first): after a project
 * save, write pads.txt into the project folder; after a project load, read it for the screen task. */
void pads_dispatch(uint8_t *pm, uint32_t a, uint32_t b, uint32_t c) {
    uint32_t before = *(volatile uint32_t *)(pm + PM_READ_INDEX);
    DISPATCH(pm, a, b, c);
    struct pv_ui *u = ui();
    if (u && u->t.log_req != u->t.log_done) log_write(u);   /* card-streaming test log */
    if (u && pm == PRESET_MGR) job_run(u);                   /* a file action's job (2c) */
    if (u && pm == PRESET_MGR) rec_card(u);                  /* recording names and streams (phase 3) */
    if (u && pm == PRESET_MGR) hold_card(u);                 /* held recording starts: free (Stream bar) */
    if (u && pm == PRESET_MGR) wave_card(u);                 /* the Waveform picture's summary (phase 4) */
#if TANZ_CPULOG
    if (u && pm == PRESET_MGR) cpulog_card(u);               /* CPU log (test builds only, survey brief B1) */
#endif
    if (*(volatile uint32_t *)(pm + PM_READ_INDEX) == before) return;   /* no request served */
    if (!u || pm != PRESET_MGR) return;
    uint8_t code = pm[PM_CODE];
    if (code != REQ_SAVE && code != REQ_SAVE_AS && code != REQ_LOAD && code != REQ_CLEAN) return;
    const char *project = CSTR(pm + PM_NAME);
    if (!project || !project[0]) return;
    if (code == REQ_CLEAN) { clean_project(u, project); return; }   /* stock has no case for it (2c) */
    if (code == REQ_LOAD && !u->samples_made) {                   /* the card is mounted: make the Samples folder */
        int r = F_MKDIR("\\Samples");
        u->samples_made = r == 0 || r == FR_EXIST;
    }
    project_file(u, project);
    if (code == REQ_LOAD || code == REQ_SAVE_AS) PROJECT_DIR(u->t.ldir, PRESET_MGR, project);   /* test log */
    if (slen(u->cpath) > 245u) return;                        /* truncated path: neither load nor save (M-F) */
    unsigned done = 0;
    if (code == REQ_LOAD) {
        u->load_len = 0;
        int r = F_OPEN(u->fil, u->cpath, FA_READ), opened = r == 0;
        u->load_bad = 0;
        if (r != 0 && r != FR_NO_FILE && r != FR_NO_PATH) u->load_bad = 1;   /* exists, unreadable (M-A) */
        if (r == FR_NO_FILE) {                                /* a save cut between delete and rename */
            scopy(u->tpath, u->cpath, sizeof u->tpath);
            unsigned n = slen(u->tpath);
            if (n >= 4) { u->tpath[n - 3] = 't'; u->tpath[n - 2] = 'm'; u->tpath[n - 1] = 'p'; }
            opened = n >= 4 && F_OPEN(u->fil, u->tpath, FA_READ) == 0;
        }
        if (opened) {
            if (F_READ(u->fil, CARD_BUF, PV_FILE_MAX, &done) == 0) {
                for (unsigned k = 0; k < done; k++) u->load_buf[k] = CARD_BUF[k];
                u->load_len = done;
            }
            else u->load_bad = 1;
            F_CLOSE(u->fil);
        }
        u->load_missing = find_missing(u);
        u->load_tick = GET_TICK();
        u->load_seq = u->load_seq + 1u;                       /* last: the screen task reads the buffer after */
        return;
    }
    /* A save while a loaded project's pads are not yet applied keeps the file as it is (review I-1). */
    if (u->load_seq != u->applied_seq) return;
    if (u->load_bad) {                /* never replace a file that exists but failed to read (fourth review, M-A) */
        u->save_skips = u->save_skips + 1u;                   /* the page says so (review M-4) */
        return;
    }
    /* Copy the published text first: the screen task may publish again while the card waits (review M-3). */
    unsigned w = u->save_pub & 1u, len = u->save_len[w];
    if (len > PV_FILE_MAX) return;
    for (unsigned k = 0; k < len; k++) CARD_BUF[k] = u->save_buf[w][k];
    /* Write pads.tmp, then replace pads.txt with it: a full card or a power loss during the write leaves the
     * old file (review M-2). A load reads pads.tmp when pads.txt is missing. */
    scopy(u->tpath, u->cpath, sizeof u->tpath);
    unsigned n = slen(u->tpath);
    if (n < 4) return;
    u->tpath[n - 3] = 't'; u->tpath[n - 2] = 'm'; u->tpath[n - 1] = 'p';
    if (F_OPEN(u->fil, u->tpath, FA_WRITE | FA_CREATE_ALWAYS) != 0) return;
    int bad = F_WRITE(u->fil, CARD_BUF, len, &done) != 0 || done != len;
    bad |= F_CLOSE(u->fil) != 0;
    if (bad) { F_UNLINK(u->tpath); return; }
    F_UNLINK(u->cpath);                                       /* f_rename refuses an existing target */
    if (F_RENAME(u->tpath, u->cpath) == 0) u->saves++;
}

/* Instead of Session::NewProjectIfAllowed from the projects page: a new project starts with empty pads, before
 * stock saves it (so the old project's pads are not written into it). */
void pads_new_project(uint8_t *session, void *name) {
    struct pv_ui *u = ui();
    if (u && session[0x73a2]) {                               /* stock's own test: a new project is allowed */ pads_reset(u); u->save_dirty = 0; build_save(u); }
    NEW_PROJECT(session, name);
}

/* Instead of Session::HandleTransportCommand in ui_event_drain (its call at 0x08126E12, right after the node event
 * call with the same event): skipped for a key pads_node_event consumed (REC refused on the Pads page; B on the
 * Pads page), so stock neither records, opens its "No tracks enabled for recording" screen, nor acts on B
 * (fixes review 2026-11-19 I-A). */
void pads_transport_cmd(uint8_t *session, uint16_t *ev) {
    struct pv_ui *u = ui();
    if (u && u->rec_skip) {
        uint32_t k = u->rec_skip;
        u->rec_skip = 0;
        if (ev[0] == k) return;
    }
    HANDLE_TRANSPORT(session, ev);
}

/* Instead of SetTransportState(session, 0x1A, 0) when EDIT is pressed on the Edit page. */
/* Instead of the stock EDIT's SetTransportState(Edit) call in Session::OnNodeEvent (0x081241DC, when the page shown
 * is not Edit): Pads view opens first (2026-11-30), with the Edit state set as before; EDIT there opens the
 * stock Edit page (pads_edit_again), and EDIT on the Edit page Pads view again. */
void pads_edit_first(uint8_t *session, unsigned state, unsigned a, unsigned b) {
    struct pv_ui *u = ui();
    if (u && state == STATE_EDIT) { u->mode = V_GRID; u->menu = 0; u->confirm = CF_NONE; u->to_pads = GET_TICK() | 1u; u->dirty = 1; }
    SET_STATE(session, state, a, b);                         /* stock then selects the Edit page (page command 0xCE),
                                                                 which pads_select_edit turns into the Pads page */
}
/* Instead of UIRoot::SetScreen in BlueboxApp::Update's page command 0xCE (0x08134EE2; the one place stock shows the
 * Edit page, measured: emulator trace 2026-11-30): after EDIT from another page, the Pads page in its place, the way
 * stock shows any page, so no frame of Edit is drawn (unit 2026-11-30: one frame showed when the Pads page followed
 * a pass later). Every other route to the Edit page is stock's. */
void pads_select_edit(uint8_t *root, uint8_t *page) {
    struct pv_ui *u = ui();
    if (u && u->to_pads) { u->to_pads = 0; SET_SCREEN(root, u->view); return; }
    SET_SCREEN(root, page);
}
void pads_edit_again(uint8_t *session, unsigned state, unsigned a, unsigned b) {
    struct pv_ui *u = ui();
    if (!u || state != STATE_TAKES) { SET_STATE(session, state, a, b); return; }
    if (u->shown && u->mode != V_GRID) {                       /* EDIT in a pad screen, the browser or the picker:
                                                                  back to the pads (the owner; as stock FX pages) */
        u->mode = V_GRID; u->menu = 0; u->confirm = CF_NONE; u->dirty = 1;
    } else if (u->shown) SET_STATE(session, STATE_EDIT, 0, 0);  /* EDIT on the pads: back to Edit */
    else SET_SCREEN(u->root, u->view);
}

/* A on the Pads page, as the blackbox INFO: an empty pad opens Load and Record, then the parameter pages; a
 * loaded pad (or one whose file is missing) opens the parameter pages; from them, or any other view, the grid. */
static void key_a(struct pv_ui *u) {
    if (u->mode == V_BROWSE) return;                           /* INFO does nothing on the blackbox's file screen */
    struct pv_pad4 *p = &u->pad[u->sel];
    int has_file = p->state == 2 || p->path[0];
    /* Phase 4 (design, Getting there; blackbox INFO): a loaded pad opens Waveform; A there opens the parameter page
     * used last; A on a parameter page goes back to Waveform. An empty pad: Load and Record, then the pages. */
    if (u->mode == V_GRID) { if (has_file) wave_open(u, V_GRID); else u->mode = V_LOADREC; }
    else if (u->mode == V_LOADREC) { u->mode = V_SETTINGS; u->page = P_MAIN; u->row = 0; }
    else if (u->mode == V_WAVE) { u->mode = V_SETTINGS; u->row = 0; }   /* the page used last (u->page) */
    else if (u->mode == V_SETTINGS && has_file) wave_open(u, V_SETTINGS);
    else u->mode = V_GRID;
    u->dirty = 1;
}

/* Instead of the projects page's calls of Session's project Delete (0x0812357C, request 0x16) and Rename
 * (0x08122a68, request 0x13): refused while a pad records; the page then says "Pad recording" (review 2026-11-27
 * 3m I2: a delete removed the open recording's file and left lost clusters). */
/* Stock's addresses; tools/make_release.py writes Cobalt's pc_delete / pc_rename here (they call stock after their
 * scene-map work), since Cobalt patches the same two calls. */
const volatile uint32_t pads_pc_delete_target = 0x0812357du;
const volatile uint32_t pads_pc_rename_target = 0x08122a69u;
#define PROJ_DELETE ((void (*)(uint8_t *, const char *))pads_pc_delete_target)
#define PROJ_RENAME ((void (*)(uint8_t *, const char *, const char *))pads_pc_rename_target)
static int proj_refused(void) {
    struct pv_ui *u = ui();
    if (!u || !rec_busy(u)) return 0;
    u->clean_err = -5;                                        /* shown as Clean's refusal: "Pad recording" */
    u->clean_seq = u->clean_seq + 1u;
    return 1;
}
void pads_proj_delete(uint8_t *session, const char *name) {
    if (proj_refused()) return;
    PROJ_DELETE(session, name);
}
#define REQUEST_BUILD_LIST ((void (*)(uint8_t *))0x0811eaa5u)   /* PresetMgr::RequestBuildList (request 0xF) */
void pads_proj_rename(uint8_t *session, const char *old, const char *name) {
    if (proj_refused()) {                                     /* stock emptied the list rows when the keyboard closed
                                                                  and refills them after a rename: ask for the list,
                                                                  as stock does after a cancelled keyboard (review
                                                                  2026-11-28 3n I1) */
        REQUEST_BUILD_LIST(PRESET_MGR);
        return;
    }
    PROJ_RENAME(session, old, name);
}

/* ------------------------------------------------------------------ record-cycle test (6q) */
void pads_node_event(uint8_t *session, uint16_t *ev);
void pads_transport_cmd(uint8_t *session, uint16_t *ev);
/* REC as the front panel sends it: the same two calls ui_event_drain makes for each event, with the two events a
 * REC press brings (measured: emulator, 6p, the 24 bytes pads_node_event received: f4 00 14 08 64 86 14 08, 0, 8,
 * 0, 0; then the same with f5). */
static void cy_key(uint32_t code) {
    uint32_t ev[6] __attribute__((aligned(4))) = {0x08140000u | code, 0x08148d20u, 0, 8u, 0, 0};   /* as received:
                                                    code; the next three words as the REC press carried them */
    pads_node_event(SESSION, (uint16_t *)ev);
    pads_transport_cmd(SESSION, (uint16_t *)ev);
}
static void cy_rec(void) { cy_key(KEY_REC); cy_key(KEY_REC + 1u); }   /* press (0xF4), release (0xF5) */
static uint32_t cy_ovl(void) { return (uint32_t)(PV_METERS->card >> 1); }
static int cy_running(struct pv_ui *u) {                       /* 6t: what rec_key ends (else a REC starts what is armed) */
    if ((PV_TRK->flags & PV_F_RECARM) || u->stby) return 1;
    for (unsigned i = 0; i < PV_PADS; i++) if (rec_running(u, i)) return 1;
    return 0;
}
static int cy_quiet(struct pv_ui *u) {                         /* nothing waits or records, pads or takes */
    volatile struct pv_status *a = PV_STATUS;
    if (a->magic == PV_MAGIC && a->recording) return 0;
    if (PV_TRK->flags & PV_F_RECARM) return 0;
    for (unsigned i = 0; i < PV_PADS; i++) if (u->rec[i].phase != RP_NONE) return 0;
    return 1;
}
static void cy_row(struct pv_ui *u, uint32_t now) {
    struct pv_cyc *c = &u->cy;
    volatile struct pv_status *a = PV_STATUS;
    if (c->cycle >= C_CYCLES) return;
    struct pv_cres *r = &c->res[c->cycle];
    if (c->nres > c->cycle) return;                           /* this cycle's row is written */
    r->ms = now - c->t0;
    r->ovl = (cy_ovl() - c->ovl0) & 127u;
    r->pg = a->pad_gaps - c->pg0;
    r->tg = a->track_gaps - c->tg0;
    c->nres = c->cycle + 1u;
    c->log_want = 1;
}
static void cy_watch(struct pv_ui *u) {
    struct pv_cyc *c = &u->cy;
    volatile struct pv_status *a = PV_STATUS;
    if (c->cycle >= C_CYCLES) return;
    struct pv_cres *r = &c->res[c->cycle];
    if (a->streams > r->files_max) r->files_max = a->streams;
    if (PV_TRK->used > r->ch_max) r->ch_max = PV_TRK->used;
    if (a->magic == PV_MAGIC && a->recording) r->rec_seen = 1;   /* takes (stock's flag) */
    volatile struct pv_recpub *rp = PV_RECPUB;
    uint32_t n = 0;
    for (unsigned i = 0; i < PV_PADS; i++)                    /* pads recording now (6s: 6q counted only takes here) */
        if (u->rec[i].phase == RP_ARMED && rp->serial[i] == u->rec[i].serial
            && ((rp->state[i] & PV_RS_MASK) == PV_RS_RECORDING || (rp->state[i] & PV_RS_MASK) == PV_RS_STOPPING)) n++;
    if (n) r->rec_seen = 1;
    if (n > r->pads_rec) r->pads_rec = n;
}
static void cy_begin(struct pv_ui *u, uint32_t now) {
    struct pv_cyc *c = &u->cy;
    volatile struct pv_status *a = PV_STATUS;
    struct pv_cres *r = &c->res[c->cycle];
    r->ms = 0; r->ovl = 0; r->pg = 0; r->tg = 0; r->files_max = 0; r->ch_max = 0; r->rec_seen = 0; r->pads_rec = 0;
    c->ovl0 = cy_ovl(); c->pg0 = a->pad_gaps; c->tg0 = a->track_gaps;
    c->t0 = now;
    c->state = CY_REC;
    banner(u, "Cycle ", c->cycle + 1u, "");
    cy_rec();
}
static void cy_stop(struct pv_ui *u, uint32_t now, int abort) {
    struct pv_cyc *c = &u->cy;
    if (c->state == CY_REC || c->state == CY_END || c->state == CY_GAP) cy_row(u, now);
    if (abort && (PV_TRK->flags & PV_F_PLAYING) && cy_running(u)) cy_rec();   /* end what runs (stopped: STOP ended
                                                                 it; a REC would put stock in record standby). 6t: only
                                                                 when something runs, else REC would start a recording
                                                                 (review 2026-12-02 pads-final I-2) */
    c->aborted = abort ? 1u : 0u;
    c->state = abort ? CY_IDLE : CY_DONE;
    c->log_want = 1;
    msg(u, abort ? "Cycle test stopped" : "Cycle test done");
    u->dirty = 1;
}
/* Two taps within 3 s on the ARM panel's empty part: start, or stop a running test. */
static void cy_tap(struct pv_ui *u) {
    struct pv_cyc *c = &u->cy;
    uint32_t now = GET_TICK();
    if (!c->taps_until || (int32_t)(now - c->taps_until) >= 0) {
        c->taps_until = (now + 3000u) | 1u;
        msg(u, c->state == CY_REC || c->state == CY_END || c->state == CY_GAP ? "Tap again to stop the test"
                                                                               : "Tap again: record-cycle test");
        return;
    }
    c->taps_until = 0;
    if (c->state == CY_REC || c->state == CY_END || c->state == CY_GAP) { cy_stop(u, now, 1); return; }
    if (u->t.state != T_IDLE && u->t.state != T_DONE) { msg(u, "Card test running"); return; }
    if (!(PV_TRK->flags & PV_F_PLAYING)) { msg(u, "Press PLAY first"); return; }
    if (!cy_quiet(u)) { msg(u, "Recording: end it first"); return; }
    if (c->log_want || u->t.log_req != u->t.log_done) { msg(u, "Writing test log"); return; }
    int any = armed_pads(u) != 0;
    for (unsigned t = 0; t < PV_TRACKS && !any; t++) if (NODE_GET(CH_PARAMS(t), 0x162)) any = 1;
    if (!any) { msg(u, "Arm pads or tracks first"); return; }
    c->arm0 = u->arm;
    c->cycle = 0; c->nres = 0; c->aborted = 0;
    c->start_tick = now;
    u->t.run++;                                              /* a new log file */
    cy_begin(u, now);
}
static void cy_build_log(struct pv_ui *u) {
    struct pv_cyc *c = &u->cy;
    struct pv_test *t = &u->t;
    char *q = put(t->log_buf, "PADCYC 1\n");
    q = put(q, "started_ms_after_power_on "); q = fmt_u(q, c->start_tick); q = put(q, "\n");
    q = put(q, "cycle ms overload pdrop tdrop files_max ch_max recorded pads_recording\n");
    for (unsigned k = 0; k < c->nres && k < C_CYCLES; k++) {
        struct pv_cres *r = &c->res[k];
        q = fmt_u(q, k + 1u);
        uint32_t v[8] = {r->ms, r->ovl, r->pg, r->tg, r->files_max, r->ch_max, r->rec_seen, r->pads_rec};
        for (unsigned j = 0; j < 8; j++) { q = put(q, " "); q = fmt_u(q, v[j]); }
        q = put(q, "\n");
    }
    q = put(q, "overload_since_power_on "); q = fmt_u(q, cy_ovl()); q = put(q, " (wraps at 128)\n");
    q = put(q, c->aborted ? "end stopped\n" : c->state == CY_DONE ? "end done\n" : "end running\n");
    t->log_len = (uint32_t)(q - t->log_buf);
    __asm__ volatile("" ::: "memory");
    t->log_req = t->log_req + 1u;
}
static void cy_tick(struct pv_ui *u, uint32_t now) {
    struct pv_cyc *c = &u->cy;
    struct pv_test *t = &u->t;
    if (c->state == CY_REC || c->state == CY_END || c->state == CY_GAP) {
        cy_watch(u);
        if (!(PV_TRK->flags & PV_F_PLAYING)) cy_stop(u, now, 1);   /* STOP: the test ends */
    }
    switch (c->state) {
    case CY_REC:
        if (now - c->t0 >= c->rec_ms) {                       /* 6t: REC only when something runs (a refused start,
                                                                 or pads ended by their Length, would have it start
                                                                 a recording; review 2026-12-02 pads-final I-2) */
            c->t1 = now; c->state = CY_END;
            if (cy_running(u)) cy_rec();
        }
        break;
    case CY_END:
        if (cy_quiet(u)) { c->t1 = now; c->state = CY_GAP; }
        else if (now - c->t1 >= C_END_MS) cy_stop(u, now, 1);
        break;
    case CY_GAP:
        if (now - c->t1 < c->gap_ms) break;
        cy_row(u, now);
        for (unsigned i = 0; i < PV_PADS; i++)
            if (((c->arm0 >> i) & 1u) && pad_armable(u, i)) arm_set(u, i, 1);   /* again: a loaded pad, New Rec */
        if (c->cycle + 1u < (c->ncyc < C_CYCLES ? c->ncyc : C_CYCLES)) { c->cycle++; cy_begin(u, now); }
        else cy_stop(u, now, 0);
        break;
    default: break;
    }
    /* 6t: the log only with nothing recording, pads or takes: 3 s into a gap, or once the test has ended (6q looked
     * at stock's take flag only, so it wrote while pads recorded; review 2026-12-02 pads-final I-1). The row of the
     * cycle before is written then; the last at the end. */
    int calm = cy_quiet(u) && ((c->state == CY_GAP && now - c->t1 >= 3000u) || c->state == CY_IDLE || c->state == CY_DONE);
    int rec_now = PV_STATUS->magic == PV_MAGIC && PV_STATUS->recording;
    if (c->log_want && calm && t->log_req == t->log_done && !rec_now && (!t->rec_end || now - t->rec_end >= 3000u)) {
        c->log_want = 0; cy_build_log(u);
    }
}

/* MIDI control (2026-12-16): the MIDI side (pc_m4.c, ml_*) asks for what a touch does. v for PR_PLAY: press 1,
 * release 0; PR_STEP: pads to move the selection; PR_LEVEL: tenths of a dB. Returns 1 when done (PR_LEVELOF: the
 * level; PR_GRID: the selected pad + 1 while the grid with the level bar is shown, + 256 beside another panel). */
enum { PR_PLAY, PR_STEP, PR_RECORD, PR_CLEAR, PR_LEVEL, PR_LEVELOF, PR_GRID, PR_SELECT, PR_WAITS, PR_SEL };
static FN3 void remote_play(struct pv_ui *u, unsigned i, int press) {
    struct pv_pad4 *p = &u->pad[i];
    uint32_t g = u->gate_pad;                                  /* the pad a finger holds stays its own */
    if (p->playing && PV_TRK->pad_state[i] == PV_PS_STOPPED && GET_TICK() - p->since > 500u) p->playing = 0;   /* as
                                                                  v_collect, which runs only while the page shows */
    if (press && u->rec[i].phase != RP_NONE) rec_end(u, i, PV_RA_END);
    else if (p->state == 2 && (press || p->mode == M_GATE)) launch(u, i, press);
    u->gate_pad = g;
}
/* Record into pad i, an empty one only; again: end at the next Rec Quant point (blackbox). Only this pad, whatever else
 * is armed. Refusals as REC's (rec_key). */
static FN3 void remote_record(struct pv_ui *u, unsigned i) {
    u->sel = i;
    if (u->rec[i].phase != RP_NONE) { rec_end(u, i, PV_RA_END); return; }
    if (u->pad[i].path[0] || u->pad[i].state || (u->t.state != T_IDLE && u->t.state != T_DONE)) return;
    if (u->act || job_busy(u)) { msg(u, "File action running"); return; }
    if (card_behind(u) || card_low(u)) return;
    unsigned t = u->pad[i].track < PV_TRACKS ? u->pad[i].track : 0u, rch[PV_TRACKS];
    int src = NODE_GET(CH_PARAMS(t), 0x112);
    if (src <= 0) { banner(u, "Track ", t + 1u, " has no input"); return; }
    for (unsigned j = 0; j < PV_PADS; j++)                    /* one pad per track records, as one arms (review
                                                                 2026-12-16 M2) */
        if (u->rec[j].phase != RP_NONE && u->pad[j].track == u->pad[i].track) { rec_locked(u, j); return; }
    for (unsigned k = 0; k < PV_TRACKS; k++) {
        int in = u->stby && NODE_GET(CH_PARAMS(k), 0x162) ? NODE_GET(CH_PARAMS(k), 0x112) : 0;   /* stock's standby is
                                                                 on: PLAY starts its takes too (M1) */
        rch[k] = (k == t ? src_channels(src) : 0u) + (in > 0 ? src_channels(in) : 0u);
    }
    if (rec_load(u, rch, 1u << i) + take_rec_cost() > PV_LIMIT_CH) { limit_refused(u); return; }
    rec_arm(u, i, src);
}
/* ------------------------------------------------------------------ settings stored in the sample (2026-12-17)
 * Save, Trim and Normalize write two chunks after the audio: "acid" with the Beat Count, as the blackbox, and "tanz" with
 * Loop Mode, Quant Size, Sync, the fades, Start and Length. A file the user loads into a pad brings what it holds; what
 * it does not hold stays as the pad has it. Level, Launch Mode, Track, Excl Group and Rec Mon are the pad's alone.
 * "tanz" body, 20 bytes: w[0] version 1, loop, quantize, sync (a byte each); w[1] Fade In, Fade Out (16 bits each);
 * w[2] Start, w[3] Length (frames; 0 to the end); then the audio's bytes: Start and Length apply only to audio of that
 * size (another program may have cut the file). */
#define ID_TANZ 0x7a6e6174u
static FN3 void set_snap(struct pv_ui *u, int trim) {        /* screen task: the selected pad's, when Save is asked */
    const struct pv_ext4 *x = &u->ext[u->sel];
    const struct pv_pad4 *p = &u->pad[u->sel];
    u->save_set[0] = 1u | (uint32_t)(p->loop ? 1u : 0u) << 8 | (uint32_t)p->quant << 16 | (uint32_t)x->sync << 24;
    u->save_set[1] = x->fin | (uint32_t)x->fout << 16;
    u->save_set[2] = trim ? 0u : x->start;                    /* Trim: the kept part is the whole new file */
    u->save_set[3] = trim ? 0u : x->len;
}
static FN3 int set_write(struct pv_ui *u) {                   /* card task: after the audio, into fil_d */
    uint32_t v[15];
    unsigned n = 0, k = 0, done = 0;
    if (u->tacid) {                                           /* "acid": loop, root 60, beats, 4/4, the tempo they give */
        union { float f; uint32_t w; } bpm = {u->trim_n ? (float)u->tacid * 2880000.0f / (float)u->trim_n : 120.0f};   /*
                                                                 beats x 60 x 48,000 / frames */
        v[n++] = 0x64696361u; v[n++] = 24u; v[n++] = 0u; v[n++] = 60u | 0x80000000u; v[n++] = 0u;
        v[n++] = u->tacid; v[n++] = 4u | 4u << 16; v[n++] = bpm.w;
    }
    v[n++] = ID_TANZ; v[n++] = SET_CHUNK - 8u;
    for (unsigned j = 0; j < 4u; j++) v[n++] = u->save_set[j];
    v[n++] = u->tbytes;
    uint8_t *w = u->wbuf;
    if (u->tbytes & 1u) w[k++] = 0;                           /* a chunk starts on an even byte */
    for (unsigned j = 0; j < n; j++) for (unsigned b = 0; b < 4u; b++) w[k++] = (uint8_t)(v[j] >> (8u * b));
    int r = F_WRITE(u->fil_d, w, k, &done);
    return !r && done != k ? -2 : r;
}
/* Card task: what the file at path holds, into u->fs. Walks the chunks, passing over the audio with a seek: the blackbox,
 * other programs and our own Save put theirs after it (until alpha 2 only the first 512 bytes were read, so a Beat Count
 * we saved never came back). */
static FN3 void wav_sets(struct pv_ui *u, const char *path) {
    struct pv_fset *f = &u->fs;
    const uint8_t *b = u->wbuf;
    uint32_t pos = 12u, dlen = 0, ba = 0;                     /* ba: bytes a frame */
    f->beats = 0; f->has = 0;
    if (F_OPEN(u->fil, path, FA_READ) != 0) return;
    for (unsigned n = 0; n < 64u; n++) {                      /* at most 64 chunks */
        unsigned got = 0;
        if (F_LSEEK(u->fil, pos, pos, 0) != 0 || F_READ(u->fil, u->wbuf, 32u, &got) != 0 || got < 8u) break;
        uint32_t id = le(b, 4), len = le(b + 4, 4), next = pos + 8u + len + (len & 1u);
        if (id == 0x20746d66u && got >= 22u) ba = le(b + 20, 2);   /* "fmt " */
        else if (id == 0x61746164u) dlen = len;               /* "data" */
        else if (id == 0x64696361u && len >= 24u && got >= 24u) {   /* "acid": beats at +12 of its body */
            uint32_t nb = le(b + 20, 4);
            if (nb <= PV_BEATS_MAX) f->beats = nb;
        } else if (id == ID_TANZ && len >= 20u && got >= 28u && b[8] == 1u) {
            f->has = 1;
            for (unsigned j = 0; j < 4u; j++) f->w[j] = le(b + 8u + 4u * j, 4);
            /* Start inside the audio, Length none or at least 4 (set_point) and not past the end; else the whole file
             * (review 2026-12-17 I-2) */
            uint32_t fr = ba ? dlen / ba : 0u;
            if (fr > 0x0fffffffu) fr = 0x0fffffffu;           /* what send_ext can carry */
            if (le(b + 24, 4) != dlen || f->w[2] >= fr || (f->w[3] && f->w[3] < 4u)) f->w[2] = f->w[3] = 0;
            if (f->w[3] > fr - f->w[2]) f->w[3] = 0;
        }
        if (len > 0xfffffff0u || next <= pos) break;
        pos = next;
    }
    F_CLOSE(u->fil);
}
static FN3 void fset_apply(struct pv_ui *u) {                 /* screen task, every pass */
    struct pv_fset *f = &u->fs;
    unsigned i = f->full;
    if (!i) return;
    __asm__ volatile("" ::: "memory");                       /* the rest only after full (M-3) */
    i--;
    if (i < PV_PADS && u->fmt_own[i] && u->pad[i].path[0] && !u->pad[i].failed) {
        struct pv_ext4 *x = &u->ext[i];
        struct pv_pad4 *p = &u->pad[i];
        if (f->beats) x->beats = (uint16_t)f->beats;
        if (f->has) {
            uint32_t q = (f->w[0] >> 16) & 255u, sy = f->w[0] >> 24, fi = f->w[1] & 0xffffu, fo = f->w[1] >> 16;
            p->loop = (uint8_t)((f->w[0] >> 8) & 1u);
            if (q < PV_QUANTS) p->quant = (uint8_t)q;
            if (sy < PV_SYNCS) x->sync = (uint8_t)sy;
            if (fi <= PV_FADE_MAX) x->fin = (uint16_t)fi;
            if (fo <= PV_FADE_MAX) x->fout = (uint16_t)fo;
            x->start = f->w[2]; x->len = f->w[3];
        }
        if (f->beats || f->has) { send_set(u, i); u->save_dirty = 1; u->dirty = 1; }
        u->fmt_own[i] = 0;
    }
    __asm__ volatile("" ::: "memory");
    f->full = 0;
    u->rec_req = 1;                                           /* the card task: a file that waited for this one */
}
/* Save As (2026-12-18): when the highlighted file is the selected pad's own, the new file gets the pad's
 * settings, written as Save writes them; any other file is copied as it is. Read before act_start closes the pad. */
static FN3 void saveas_prep(struct pv_ui *u, const char *src) {
    unsigned i = u->sel;
    uint32_t n = i < PV_PADS && u->pad[i].path[0] && path_eq(u->pad[i].path, src) ? pad_frames(i) : 0u;
    u->saveas_set = n != 0;
    if (!n) return;
    u->trim_s = 0; u->trim_n = n;
    u->tacid = eff_beats(u, i, n);
    set_snap(u, 0);
}
FN3 int pads_remote(unsigned op, unsigned i, int v) {
    struct pv_ui *u = ui();
    if (!u || i >= PV_PADS) return 0;
    if (op == PR_LEVELOF) return u->pad[i].db10;
    if (op == PR_GRID) return u->shown && u->mode == V_GRID ? (int)(u->sel + 1u + (u->panel ? 256u : 0u)) : 0;
    if (op == PR_SEL) return (int)(u->sel + 1u);
    if (op == PR_WAITS) return u->rec[i].phase == RP_NONE ? 0 : u->rec[i].phase == RP_ARMED ? 2 : 1;
    if (op == PR_STEP || op == PR_SELECT) {
        if (op == PR_STEP) i = (unsigned)((int)u->sel + v) & 15u;
        u->sel = i;
    } else {
        if (op == PR_PLAY) remote_play(u, i, v);
        else if (op == PR_RECORD) remote_record(u, i);
        else if (op == PR_LEVEL) set_level(u, i, v);
        else if (op == PR_CLEAR && !card_locked(u) && !rec_locked(u, i)) { u->sel = i; cb_clear(u, i); }
    }
    u->dirty = 1;
    return (int)(u->sel + 1u);
}

/* Instead of Session::OnNodeEvent in ui_event_drain. On the Pads page: A as key_a; B opens the browser on the
 * selected pad's file and is not passed to stock (stock B would open the takes page); REC is refused until phase
 * 3 (the page decides what REC records: on the Pads page pads, on every other page takes, stock). STOP, on any
 * page, makes playing pads wait for PLAY (2026-12-19). Otherwise stock runs as always. */
void pads_node_event(uint8_t *session, uint16_t *ev) {
    struct pv_ui *u = ui();
    if (u) u->rec_skip = 0;
    if (u && u->shown && ev[0] == GPIO_A) key_a(u);
    if (u && u->shown && ev[0] == GPIO_B) {                   /* B = the blackbox BACK (2026-11-19) */
        unsigned m = u->mode == V_PICK ? u->back : u->mode;    /* a picker or popup goes with its screen */
        int empty = !u->pad[u->sel].path[0];
        u->menu = 0;
        u->confirm = CF_NONE;
        if (m == V_SETTINGS && empty) u->mode = V_LOADREC;
        else if (m == V_WAVE) u->mode = u->wback == V_SETTINGS ? V_SETTINGS : V_GRID;   /* phase 4: back where it came
                                                                  from (blackbox BACK) */
        else if (m != V_GRID) u->mode = V_GRID;
        u->dirty = 1;
        u->rec_skip = GPIO_B;                                 /* nor its transport command */
        return;
    }
    if (u && !u->shown && ev[0] == GPIO_B) {                 /* B on the takes page: back to the Edit page (the owner;
                                                                 stock B does nothing there, measured: emulator) */
        uint8_t *cur = *(uint8_t **)(u->root + 0x34);
        if (cur && *(uint32_t *)cur == TAKES_VT) {
            SET_STATE(session, STATE_EDIT, 0, 0);
            u->rec_skip = GPIO_B;
            return;
        }
    }
    if (u && ev[0] == KEY_STOP) u->stby = 0;                 /* 6m: STOP cancels stock's standby (measured: emulator,
                                                                 a_stopstby on 6l) */
    if (u && ev[0] == KEY_STOP) {                            /* the audio side acts at the transport's stop; this
                                                                 message is for a pad that plays while it is stopped */
        for (unsigned i = 0; i < PV_PADS; i++)
            if (PV_TRK->pad_state[i] == PV_PS_PLAYING) {
                send(PV_MSG_PLAY, i | 64u | (uint32_t)u->pad[i].serial << 8);   /* its request stays */
            }
        for (unsigned i = 0; i < PV_PADS; i++)               /* a pad recording ends and is kept; one waiting is
                                                                 cancelled (recording design R2) */
            if (u->rec[i].phase != RP_NONE) rec_end(u, i, PV_RA_CUT);
    }
    /* REC on any page records everything armed (arm model, Roadmap 4): armed pads into pads, armed tracks into takes
     * (stock). Not while the card-streaming test runs: its last step measures a take recording made from the Pads
     * page. Stock sees the key only when it records takes, so it never shows its "No tracks enabled" screen while
     * pads record. */
    if (u && ev[0] == KEY_REC && (u->t.state == T_IDLE || u->t.state == T_DONE)) {
        if (rec_key(u)) { u->rec_skip = KEY_REC; return; }   /* nor its transport command (fixes review I-A) */
    }
    ON_NODE_EVENT(session, ev);
}
