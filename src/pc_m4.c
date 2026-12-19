/* Scenes experiment (bluebox-scenes), built on the PC-map experiment.
 * - Scenes: up to 16 snapshots of the mixer + FX state per project, saved and
 *   recalled from the PROJ File menu or by MIDI Program Change (program 0 =
 *   scene 1). Recall replays changed values through the native knob path, so
 *   sound and screen follow without loading anything. Stored as <scenes> in
 *   the project XML. See ../SCENES.md.
 * - Banks: MIDI Bank Select (CC 0) loads the project with that number (value 0
 *   = Bank 1), numbers assigned on PROJ > B, Bank # (PC-map machinery: FNV-1a
 *   hashes of the lower-cased project name in settings.tml tags 0x20c+n,
 *   attributes pcmap0..pcmap127; see ../../bluebox-pc-map/INVESTIGATION.md).
 * Built as its own payload, so Cobalt's M4 code layout is unchanged. */
#include "shared.h"
typedef int (*get_fn)(void *,unsigned);
#define fw_get ((get_fn)0x08120849u)
typedef void (*def_fn)(void *,unsigned,unsigned,const char *,int,int,const char *);
#define STOCK_DEF ((def_fn)0x081353c1u)
typedef void (*add_fn)(void *,unsigned,int);
#define STOCK_ADD ((add_fn)0x081208a3u)
void sat_defs(void *table,unsigned id,unsigned type,const char *label,int min,int max,const char *key);
static void sc_boot(void);
#define PC_TAG0 0x20cu   /* 1.5.5 itself has 0x20c ids, one more than 1.5.2 */
#define PC_SLOTS 128u
#define PC_EVT 0x1f0u /* A-menu items 0x1f0 Bank #, 0x1f1 Save Scene, 0x1f2 Scene */
#define PC_BANK_CC 0x28cu /* settings tag "bankcc": 0 = Bank Select MSB (CC 0), 1 = LSB (CC 32) */
#define PC_SCENE_ROW 0x28du /* scene page rows; values live in the scene bank */
#define PC_SAVE_ROW 0x28eu
#define PC_BANKNUM_ROW 0x28fu
#define PC_CH 0x290u /* settings "PC Ch" (key scenech): 0 All, 1 None, 2..17 = MIDI channel 1..16;
                         filters both Bank Select and Program Change */
#define PC_PADS_CH 0x291u /* MIDI page "Pads Ch" (key padsch; the id was Cobalt's unused Bank Ch): as PC Ch, default None */
#define PC_MIDI_ROW 0x292u /* Tools row "MIDI Settings": a tap, or B with the row selected, opens the MIDI page */
#define PC_DIN_OUT 0x293u /* m3 MIDI page "DIN Out" (key dinout): 0 Default, 1 USB Thru, 2 All Thru */
#define PC_CC_SYNC 0x294u /* m8 MIDI page "Map CC Sync" (key ccsync, was m3 dinsync): 0 Off, 1 USB, 2 USB+MIDI Out, 3 MIDI Out */
#define PC_CLK_SRC 0x295u /* m6 MIDI page "Clock Src" (key clksrc): 0 MIDI In first, 1 USB first */
#define PC_PAD_REC 0x296u /* MIDI page "Pad Record" (key padrec): 0 Off, 1 On: record and clear notes */
#define PC_PICKUP 0x297u /* MIDI page "MIDI Pickup" (key midipick): 0 Jump, 1 Pickup */
#define PC_LAST_TAG 0x297u /* the definition table holds ids below 0x298 (make_release.py) */
#define PC_CELL_PROJSET 0x16u /* stock project settings (B on PROJ); Bank # row appended */
#define PC_CELL_SCENES 0x17u /* edit page (B page) cells of our own */
#define PC_CELL_MIDI 0x1bu
#define PC_PAGE_MAIN 8u
#define PC_PAGE_PROJ 0x18u
#define PC_PAGE_PROJSET 0x19u /* B on PROJ: edit page for cell 0x16 */
#define PC_MSG 0x1000u /* IRQ messages: 0x1000 | channel<<8 | value */
#define PC_SETTLE_MS 300u /* Bank Selects closer together than this: only the last one loads */
#define PC_RESTART_MS 300u /* after a load completes, before restarting playback */
#define PC_CLOCK_MS 500u /* MIDI realtime seen this recently = external clock */
/* pending: Program Change from the IRQ (PC_MSG). want: Bank Select waiting to
 * load (PC_MSG), since: UI ms clock of its arrival. page: 0x100|page to return
 * to after a bank load. kb/kb_hash/kp_mode: unused since s3. */
struct pc_state {uint32_t magic,pending,kb,kb_hash,want,since,page,kp_mode;};
#define PC_STATE ((volatile struct pc_state *)0x38800fe0u)
#define PC_MAGIC 0x50434d31u
_Static_assert(0xfe0+sizeof(struct pc_state)<=0x1000,"PC state inside backup SRAM");
/* clock_ms: UI ms clock of the last MIDI realtime byte (IRQ). phase: bank load
 * sequence (PC_PHASE_*, plus PC_RESTART when Play follows); posted: phase
 * start; quiet: last time a load was still running. pos/moved: engine
 * position sample, last time it moved. bank / bank_lsb: Bank Select MSB (CC 0)
 * / LSB (CC 32) from the IRQ (0x100|value). The 32-byte line 0xfa0..0xfbf is M4-only (the M7 caches
 * backup SRAM; Cobalt's M7 saturation state owns the 0xf80 line). */
struct pc_transport {uint32_t clock_ms,phase,posted,quiet,pos,moved,bank,bank_lsb;};
#define PC_TRANSPORT ((volatile struct pc_transport *)0x38800fa0u)
_Static_assert(sizeof(struct pc_transport)==32,"PC transport fills exactly the 0xfa0 cache line");
_Static_assert(__builtin_offsetof(struct pc_transport,bank)==0x18 && __builtin_offsetof(struct pc_transport,bank_lsb)==0x1c,"CC stub writes 0x38800fb8 / 0x38800fbc");
#define PC_PHASE_POSTED 2u /* Load event posted, load not seen running yet */
#define PC_PHASE_LOADING 3u /* load seen running */
#define PC_RESTART 0x10u
#define PC_SESSION ((uint8_t *)0x30017798u)
#define PC_SETTINGS (PC_SESSION+0x737c)
#define PC_LIST ((void *)0x300176b4u)
#define PC_LIST_NAME ((int (*)(void *,unsigned,char *))0x0810212fu)
#define PC_TAG_SET ((void (*)(void *,unsigned,int))0x08120879u)
#define PC_SAVE_FILE ((void (*)(void *,const char *,void *))0x0811ef35u)
#define PC_POST ((void (*)(void *,void *))0x0813aae5u)
#define PC_KB_SET ((void (*)(void *,const char *))0x08140c7du)
#define PC_KB_GET ((int (*)(void *,char *))0x0814112du)
#define PC_MENU_ADD ((void (*)(void *,const char *,unsigned,unsigned))0x0813e461u)
#define PC_KP_SET ((void (*)(void *,const char *))0x0813d165u)
#define PC_KP_GET ((int (*)(void *,char *))0x0813d249u)
#define PC_CYCLES (*(volatile uint32_t *)0xe0001004u) /* this processor's cycle counter, 199.68 MHz; stock reads it but never starts it: 0 on the unit until sc_boot does (2026-12-19) */
#define PC_UI_NOW (*(volatile uint32_t *)0x3001ef04u) /* native UI millisecond clock */
#define PC_PAGE (PC_SESSION[0x739a]) /* current page (0x08122b08 bookkeeping) */
/* 0x73d6 record requested, 0x73d7 recording (start 0x08123cc0; both cleared on stop and by LoadBank) */
#define PC_RECORDING (PC_SESSION[0x73d6]!=0 || PC_SESSION[0x73d7]!=0)
#define PC_ENGINE (*(volatile uint32_t *)0x3000a930u)
#define PC_APP (*(volatile uint32_t *)0x3000ddb0u)
struct pc_event {uint16_t id,pad0;uint32_t vtable;uint16_t sub,pad1;uint32_t a,b,c;};

static volatile struct pc_state *pc_state(void) {
    backup_enable();PWR_CR1|=1u<<8;
    volatile struct pc_state *s=PC_STATE;
    if(s->magic!=PC_MAGIC){
        s->pending=0;s->kb=0;s->kb_hash=0;s->want=0;s->since=0;s->page=0;s->kp_mode=0;
        volatile struct pc_transport *t=PC_TRANSPORT;
        t->clock_ms=0;t->phase=0;t->posted=0;t->quiet=0;t->pos=0;t->moved=0;t->bank=0;t->bank_lsb=0;
        s->magic=PC_MAGIC;
    }
    return s;
}
static uint32_t pc_hash(const char *s) {
    uint32_t h=2166136261u;
    for(;*s;s++){unsigned c=(uint8_t)*s;if(c>='A'&&c<='Z')c+=32u;h=(h^c)*16777619u;}
    return h?h:1u;
}
static int pc_slot_of(uint32_t h) {
    for(unsigned i=0;i<PC_SLOTS;i++)if((uint32_t)fw_get(PC_SETTINGS,PC_TAG0+i)==h)return (int)i;
    return -1;
}
static void pc_save(void) {PC_SAVE_FILE((void *)0x30017388u,(const char *)0x08146fc0u,PC_SETTINGS);}
static int pc_loading(void) {
    const char *name=*(const char *const *)0x30017704u; /* LoadBank's pending-load name */
    return name && *name;
}
static int pc_ram(uint32_t a,uint32_t n) {
    return (a>=0x24000000u && n<=0x80000u && a<=0x24080000u-n) ||
           (a>=0x30000000u && n<=0x48000u && a<=0x30048000u-n) ||
           (a>=0xc0000000u && n<=0x4000000u && a<=0xc4000000u-n);
}
static int pc_forget(uint32_t h) {
    int changed=0;
    for(unsigned i=0;i<PC_SLOTS;i++)
        if((uint32_t)fw_get(PC_SETTINGS,PC_TAG0+i)==h){PC_TAG_SET(PC_SETTINGS,PC_TAG0+i,0);changed=1;}
    return changed;
}

/* Name table entries so settings.tml keeps the slots (unnamed tags are dropped). */
static const char *const pc_keys[PC_SLOTS]={
    "pcmap0", "pcmap1", "pcmap2", "pcmap3", "pcmap4", "pcmap5", "pcmap6", "pcmap7",
    "pcmap8", "pcmap9", "pcmap10", "pcmap11", "pcmap12", "pcmap13", "pcmap14", "pcmap15",
    "pcmap16", "pcmap17", "pcmap18", "pcmap19", "pcmap20", "pcmap21", "pcmap22", "pcmap23",
    "pcmap24", "pcmap25", "pcmap26", "pcmap27", "pcmap28", "pcmap29", "pcmap30", "pcmap31",
    "pcmap32", "pcmap33", "pcmap34", "pcmap35", "pcmap36", "pcmap37", "pcmap38", "pcmap39",
    "pcmap40", "pcmap41", "pcmap42", "pcmap43", "pcmap44", "pcmap45", "pcmap46", "pcmap47",
    "pcmap48", "pcmap49", "pcmap50", "pcmap51", "pcmap52", "pcmap53", "pcmap54", "pcmap55",
    "pcmap56", "pcmap57", "pcmap58", "pcmap59", "pcmap60", "pcmap61", "pcmap62", "pcmap63",
    "pcmap64", "pcmap65", "pcmap66", "pcmap67", "pcmap68", "pcmap69", "pcmap70", "pcmap71",
    "pcmap72", "pcmap73", "pcmap74", "pcmap75", "pcmap76", "pcmap77", "pcmap78", "pcmap79",
    "pcmap80", "pcmap81", "pcmap82", "pcmap83", "pcmap84", "pcmap85", "pcmap86", "pcmap87",
    "pcmap88", "pcmap89", "pcmap90", "pcmap91", "pcmap92", "pcmap93", "pcmap94", "pcmap95",
    "pcmap96", "pcmap97", "pcmap98", "pcmap99", "pcmap100", "pcmap101", "pcmap102", "pcmap103",
    "pcmap104", "pcmap105", "pcmap106", "pcmap107", "pcmap108", "pcmap109", "pcmap110", "pcmap111",
    "pcmap112", "pcmap113", "pcmap114", "pcmap115", "pcmap116", "pcmap117", "pcmap118", "pcmap119",
    "pcmap120", "pcmap121", "pcmap122", "pcmap123", "pcmap124", "pcmap125", "pcmap126", "pcmap127"
};
/* Chained after Cobalt's sat_defs on the same stock call (0x081366d2), so the
 * Cobalt M4 code keeps its hardware-tested layout. */
void pc_defs_hook(void *table,unsigned id,unsigned type,const char *label,int min,int max,const char *key) {
    sat_defs(table,id,type,label,min,max,key);
    for(unsigned i=0;i<PC_SLOTS;i++)STOCK_DEF(table,PC_TAG0+i,1,"PC slot:",-2147483647-1,2147483647,pc_keys[i]);
    typedef void (*enum_fn)(void *,unsigned,const char *,const char *const *,unsigned,const char *);
    enum_fn def_enum=(enum_fn)0x0813536du;
    static const char *const bank_cc[]={"MSB CC0","LSB CC32"};
    static const char *const channels[18]={"All","None","1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16"};
    static const char *const midi_open[1]={""};
    static const char *const bank_num[PC_SLOTS+1]={
    "None", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
    "16", "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30", "31",
    "32", "33", "34", "35", "36", "37", "38", "39", "40", "41", "42", "43", "44", "45", "46", "47",
    "48", "49", "50", "51", "52", "53", "54", "55", "56", "57", "58", "59", "60", "61", "62", "63",
    "64", "65", "66", "67", "68", "69", "70", "71", "72", "73", "74", "75", "76", "77", "78", "79",
    "80", "81", "82", "83", "84", "85", "86", "87", "88", "89", "90", "91", "92", "93", "94", "95",
    "96", "97", "98", "99", "100", "101", "102", "103", "104", "105", "106", "107", "108", "109", "110", "111",
    "112", "113", "114", "115", "116", "117", "118", "119", "120", "121", "122", "123", "124", "125", "126", "127",
    "128"
    };
    def_enum(table,PC_BANK_CC,"Bank CC:",bank_cc,2,"bankcc");
    STOCK_DEF(table,PC_SCENE_ROW,1,"Load Scene:",1,16,"scenesel");
    STOCK_DEF(table,PC_SAVE_ROW,1,"Save Scene:",1,16,"scenesave");
    def_enum(table,PC_BANKNUM_ROW,"Bank #:",bank_num,PC_SLOTS+1,"bankassign"); /* 0 shows "None" */
    def_enum(table,PC_CH,"PC Ch:",channels,18,"scenech");
    def_enum(table,PC_PADS_CH,"Pads Ch:",channels,18,"padsch");
    static const char *const off_on[2]={"Off","On"},*const pick[2]={"Jump","Pickup"};
    def_enum(table,PC_PAD_REC,"Pad Record:",off_on,2,"padrec");
    def_enum(table,PC_PICKUP,"MIDI Pickup:",pick,2,"midipick");
    def_enum(table,PC_MIDI_ROW,"MIDI Settings",midi_open,1,"midimenu"); /* one value: turning does nothing */
    static const char *const din_out[3]={"Default","USB Thru","All Thru"};
    static const char *const cc_sync[4]={"Off","USB","USB+MIDI Out","MIDI Out"};
    def_enum(table,PC_DIN_OUT,"MIDI Out:",din_out,3,"dinout");
    def_enum(table,PC_CC_SYNC,"Map CC Sync:",cc_sync,4,"ccsync");
    static const char *const clk_src[2]={"MIDI In","USB"};
    def_enum(table,PC_CLK_SRC,"Clock Src:",clk_src,2,"clksrc");
    sc_boot(); /* runs once per boot, before the main loop */
}
/* settings.tml defaults: the reader only fills tags present here. */
/* The set holds 144 (make_release.py, settings capacity) and a full one drops an addition silently: 7 stock, the slots, 9 below. */
_Static_assert(7+PC_SLOTS+9<=144,"settings defaults fit the set");
void pc_settings_defaults(void *set,unsigned id,int value) {
    STOCK_ADD(set,id,value);
    for(unsigned i=0;i<PC_SLOTS;i++)STOCK_ADD(set,PC_TAG0+i,0);
    STOCK_ADD(set,PC_BANK_CC,0);   /* MIDI page */
    STOCK_ADD(set,PC_CH,0);        /* All */
    STOCK_ADD(set,PC_PADS_CH,1);   /* None */
    STOCK_ADD(set,PC_PAD_REC,0);   /* Off */
    STOCK_ADD(set,PC_PICKUP,0);    /* Jump */
    STOCK_ADD(set,PC_MIDI_ROW,0);  /* Tools row; a tap opens the MIDI page */
    STOCK_ADD(set,PC_DIN_OUT,0);   /* MIDI page: Default */
    STOCK_ADD(set,PC_CC_SYNC,1);   /* MIDI page: USB */
    STOCK_ADD(set,PC_CLK_SRC,0);   /* MIDI page: MIDI In first */
}

/* MIDI poll (TIM4 IRQ) at 0x08103502: r0=status, r4=message (data1 at +1).
 * Program Change stores 0x1000|channel<<8|program for a scene recall (the
 * channel is filtered in the main loop); stock forwarding is unchanged. */
__attribute__((naked)) void pc_midi_isr(void) {
    __asm volatile(
    "cmp r0,#0xc0\n"
    "bne 1f\n"
    "ldrb r1,[r4,#1]\n"
    "and r1,r1,#0x7f\n"
    "ldrb r2,[r4]\n"
    "and r2,r2,#0x0f\n"
    "orr r1,r1,r2,lsl #8\n"
    "orr r1,r1,#0x1000\n"
    "movw r2,#0x0fe4\n"
    "movt r2,#0x3880\n"
    "str r1,[r2]\n"
    "b.w 0x0810346e\n"
    "1: b.w 0x081034a2\n");
}

/* MIDI poll at 0x08103460 (cmp r0,#0xb0; beq 0x0810346e): Bank Select MSB
 * (CC 0) and LSB (CC 32), any channel, store their values (the Tools "Bank CC"
 * setting picks one in the main loop); flags of the replayed cmp are kept for
 * the stock bhi at 0x08103464. */
__attribute__((naked)) void pc_midi_cc(void) {
    __asm volatile(
    "cmp r0,#0xb0\n"
    "bne.w 0x08103464\n"
    "ldrb r1,[r4,#1]\n"
    "movw r2,#0x0fb8\n"
    "cbz r1,2f\n"
    "cmp r1,#32\n"
    "bne 1f\n"
    "movw r2,#0x0fbc\n"
    "2: movt r2,#0x3880\n"
    "ldrb r1,[r4,#2]\n"
    "and r1,r1,#0x7f\n"
    "ldrb r3,[r4]\n"
    "and r3,r3,#0x0f\n"
    "orr r1,r1,r3,lsl #8\n"
    "orr r1,r1,#0x1000\n"
    "str r1,[r2]\n"
    "1: b.w 0x0810346e\n");
}

/* MIDI poll realtime path (clock, Start/Continue/Stop) at 0x081034c8: replay
 * movs r3,#0; str.w r3,[sp,#0x11], stamp the UI ms clock, resume at 0x081034ce. */
__attribute__((naked)) void pc_midi_realtime(void) {
    __asm volatile(
    "movs r3,#0\n"
    "str.w r3,[sp,#0x11]\n"
    "movw r1,#0xef04\n"
    "movt r1,#0x3001\n"
    "ldr r1,[r1]\n"
    "movw r2,#0x0fa0\n"
    "movt r2,#0x3880\n"
    "str r1,[r2]\n"
    "b.w 0x081034ce\n");
}

/* Front-panel event ring (0x30000180): same producer pattern as the knob scan. */
static void pc_post_load(unsigned index) {
    uint8_t *base=(uint8_t *)0x30000180u;
    unsigned k=*(volatile uint32_t *)(base+0x1488)&0x3fu;
    uint8_t *e=base+k*24u;
    *(volatile uint16_t *)(e+0xe84)=0x18;
    *(volatile uint16_t *)(e+0xe8c)=0;
    *(volatile uint32_t *)(e+0xe90)=index;
    *(volatile uint32_t *)(e+0xe94)=0;
    *(volatile uint32_t *)(e+0xe98)=0;
    ((void (*)(void *))0x08100b19u)(base+0x1488);
}
/* Engine transport position (as read by 0x081225c4): moving = playing. */
static int pc_playing(volatile struct pc_transport *t,uint32_t now) {
    uint32_t e=PC_ENGINE;
    if(!pc_ram(e,0x7e00u))return 0;
    uint32_t pos=*(volatile uint32_t *)(e+0x7db0u)^*(volatile uint32_t *)(e+0x7db8u);
    if(pos!=t->pos){t->pos=pos;t->moved=now;}
    return now-t->moved<100u;
}
/* PLAY key (event 0xf5 at 0x081242ee): engine command 0x7a/0x18, record=0. */
static void pc_play(void) {
    uint32_t e=PC_ENGINE;
    if(pc_ram(e,0x2000u))((void (*)(void *,unsigned,unsigned,unsigned,unsigned))0x08108b6du)((void *)e,0x7a,0x18,0,0);
}
static void pc_sequence(volatile struct pc_transport *t,uint32_t now) {
    uint32_t phase=t->phase&0xfu;
    if(pc_loading()){t->phase=(t->phase&PC_RESTART)|PC_PHASE_LOADING;t->quiet=now;}
    else if(phase==PC_PHASE_LOADING && now-t->quiet>=PC_RESTART_MS){
        if(t->phase&PC_RESTART)pc_play();
        t->phase=0;
        return;
    }
    if(now-t->posted>15000u)t->phase=0;
}
static void sc_main(int busy);
static void xf_cc_main(void);
static void ml_main(void);
static void sc_request(unsigned program);
static void pc_page_left(void);
static void pc_autosave(int busy);
static void pc_band_refresh(uint32_t now);
static void pc_list_scroll(uint32_t now);
static void pc_bpm(uint32_t now);
static void mo_main(uint32_t now);
#define MO_TO_USB 1u /* dump targets */
#define MO_TO_DIN 2u
static void mo_request(uint32_t now,uint32_t delay,unsigned to);
static char *mo_message(char *d,unsigned n);
static int pc_channel_ok(unsigned tag,uint32_t msg) {
    unsigned v=(unsigned)fw_get(PC_SETTINGS,tag);
    return v==0u || (v>=2u && ((msg>>8)&0xfu)==v-2u);
}
/* Hash of the project with Bank # value+1, 0 if unassigned or already loaded. */
static uint32_t pc_bank_target(unsigned value) {
    uint32_t h=(uint32_t)fw_get(PC_SETTINGS,PC_TAG0+(value&0x7fu));
    if(!h)return 0;
    char cur[256];cur[0]=0;
    ((void (*)(void *,char *))0x08122a59u)(PC_SESSION,cur); /* current project name */
    return cur[0] && pc_hash(cur)==h ? 0 : h;
}
/* Main loop 0x08127110: knob scan, then
 * - Bank Select (channel per Tools > MIDI): after PC_SETTLE_MS without another
 *   one, post a Load (event 0x18 = LoadBank(index), what the browser's Load
 *   button posts) for the project with that Bank #. Ignored while recording,
 *   while a load runs, and for the project already loaded. If the internal
 *   transport was playing, Play follows once the load is done (external clock:
 *   wait for the master's Start).
 * - Program Change (its channel): recall a scene; deferred until a bank load
 *   is done.
 * - Hold A on MAIN: quick save; a scene save then saves the project.
 * - Keeps the message band on screen (pc_band_refresh). */
static void pc_key_poll(void);
void pc_main(void *inputs) {
    ((void (*)(void *))0x08100731u)(inputs);
    volatile struct pc_state *s=pc_state();
    volatile struct pc_transport *t=PC_TRANSPORT;
    uint32_t primask;
    __asm volatile("mrs %0,primask\ncpsid i":"=r"(primask)::"memory");
    uint32_t p=s->pending,msb=t->bank,lsb=t->bank_lsb;s->pending=0;t->bank=0;t->bank_lsb=0;
    __asm volatile("msr primask,%0"::"r"(primask):"memory");
    uint32_t now=PC_UI_NOW;
    int playing=pc_playing(t,now);
    if(t->phase)pc_sequence(t,now);
    int busy=PC_RECORDING || pc_loading() || t->phase;
    uint32_t bank=fw_get(PC_SETTINGS,PC_BANK_CC)==1 ? lsb : msb;
    if((bank&PC_MSG) && pc_channel_ok(PC_CH,bank)){
        if(busy || !pc_bank_target(bank))s->want=0;
        else {s->want=bank;s->since=now;}
    }
    if((p&PC_MSG) && pc_channel_ok(PC_CH,p))sc_request(p&0x7fu);
    if(s->want&PC_MSG){
        if(busy)s->want=0;
        else if(now-s->since>=PC_SETTLE_MS){
            uint32_t h=pc_bank_target(s->want);
            s->want=0;
            char name[256];
            if(h)for(unsigned i=0;PC_LIST_NAME(PC_LIST,i,name);i++)
                if(pc_hash(name)==h){
                    int external=t->clock_ms && now-t->clock_ms<PC_CLOCK_MS;
                    s->page=0x100u|PC_PAGE;
                    t->posted=now;t->quiet=now;
                    t->phase=PC_PHASE_POSTED|(playing && !external ? PC_RESTART : 0u);
                    pc_post_load(i);
                    break;
                }
        }
    }
    sc_main(pc_loading() || t->phase || (s->want&PC_MSG));
    xf_cc_main();
    ml_main();
    pc_page_left();
    pc_key_poll();
    pc_autosave(PC_RECORDING || pc_loading() || t->phase || (s->want&PC_MSG));
    pc_band_refresh(now);
    pc_list_scroll(now);
    pc_bpm(now);
    mo_main(now);
}
/* Load event 0x18 then shows MIXER (0x08126562). After a PC load, show the
 * page that was current instead (keyboard 0x0a / keypad 0x1e overlays excepted). */
void pc_after_load(void *session,unsigned page,unsigned a,unsigned b) {
    volatile struct pc_state *s=pc_state();
    uint32_t back=s->page;s->page=0;
    if(back&0x100u){unsigned p=back&0xffu;if(p && p!=0x0au && p!=0x1eu)page=p;}
    ((void (*)(void *,unsigned,unsigned,unsigned))0x08122b09u)(session,page,a,b);
}
/* Tools (settings) panel lists every settings tag (0x08122482): keep the PC slots out. */
void pc_tools_append(void *list,unsigned id,int value) {
    if(id>=PC_TAG0 && id<=PC_LAST_TAG && id!=PC_MIDI_ROW)return; /* Bank # slots and the MIDI page settings */
    if(id==0x117u)return; /* MIDIStopRcv: moved to the MIDI page */
    ((void (*)(void *,unsigned,int))0x08138c17u)(list,id,value);
}

/* ------------------------------------------------- Scene page, MIDI page
 * Both are the stock edit page (the B page: view at app+0x1e978, event 0xab
 * with a cell) showing cells of our own: rows from pc_page_rows (builder call
 * 0x0813d8da), edits caught in pc_knob (event 0x6e -> knob path, 0x0812653c).
 * - Scene page: A on PROJ opens it as page 0x19 (the project-settings page)
 *   with cell 0x17 instead of 0x16 (pc_projset_post at 0x08122df8). Rows
 *   Load Scene / Save Scene; encoders pick numbers, the Select button
 *   confirms the selected row, A leaves.
 * - MIDI page: a tap on the Tools "MIDI Settings" row, or B on Tools, opens
 *   it with cell 0x1b. Its edits are applied as settings (cell 0x18) and
 *   saved. */
/* Pads view's entry for MIDI (pads_m4.c). */
enum {PR_PLAY,PR_STEP,PR_RECORD,PR_CLEAR,PR_LEVEL,PR_LEVELOF,PR_GRID,PR_SELECT,PR_WAITS,PR_SEL};
int pads_remote(unsigned op,unsigned i,int v);
#define PV_FLAGS (*(volatile uint8_t *)0x38800ec2u) /* pv_tracks.flags: bit 0 the transport runs */
struct sc_bank;
static struct sc_bank *sc_bank(void);
static unsigned sc_current(void);
static int sc_used(unsigned scene);
static uint32_t *sc_field(unsigned which);
static void sc_clear(void);
static void xf_assign(unsigned side,unsigned scene);
static int pc_scene_page_shown(void);
static void pg_load(unsigned side);
static void pg_knob(int knob,int turn);
struct pc_canvas;
enum {F_SEL_SCENE,F_SEL_SAVE,F_SEL_BANK,F_BANK_HASH,F_PAGE,F_ABTN,F_HELD,F_DONE,F_TOAST,F_TOAST_UNTIL,
      F_AUTOSAVE,F_BAND,F_REDRAWN,F_SCROLL_KEY,F_SCROLL_AT,F_SCROLL_OFF};
#define PC_TOAST(kind,n) (((kind)<<8)|(n))
/* Message codes (numbers kept). The scene page shows none (2026-12-10):
 * 1-4 and 10-17 are retired. */
enum {T_BANK=5,T_BANK_CLEAR,T_BANK_USED,T_MOUT,T_CLOCK};
static void pc_toast(unsigned kind,unsigned n) {
    uint32_t *t=sc_field(F_TOAST),*u=sc_field(F_TOAST_UNTIL);
    if(t && u){*t=PC_TOAST(kind,n);*u=PC_UI_NOW+2000u;}
}
#define PC_EDIT_VT 0x0814d0f0u
static uint8_t *pc_app_view(uint32_t offset,uint32_t vtable) {
    uint32_t app=PC_APP;
    if(!pc_ram(app,0x150cb0u))return 0;
    uint8_t *v=(uint8_t *)(app+offset);
    return *(uint32_t *)v==vtable ? v : 0;
}
static void pc_post_ui(unsigned id,unsigned sub) {
    struct pc_event e={(uint16_t)id,0,0x08148d20u,(uint16_t)sub,0,0,0,0};
    ((void (*)(void *,void *))0x0813ca55u)(PC_SESSION,&e);
}
/* Page 0x19's case posts {0xab, cell 0x16}: show our cell while the scene page is open. */
void pc_projset_post(void *session,struct pc_event *e) {
    uint32_t *page=sc_field(F_PAGE);
    if(page && *page && e->id==0xabu)e->sub=PC_CELL_SCENES;
    ((void (*)(void *,void *))0x0813ca55u)(session,e);
}
static void pc_open_midi(void) {pc_post_ui(0xabu,PC_CELL_MIDI);}
/* Hash of the loaded project's name, 0 when none is loaded. */
static uint32_t pc_current_hash(void) {
    char cur[256];cur[0]=0;
    ((void (*)(void *,char *))0x08122a59u)(PC_SESSION,cur);
    return cur[0] ? pc_hash(cur) : 0u;
}
/* Bank # of the loaded project: 1-128, 0 = None. */
static unsigned pc_current_bank(void) {
    uint32_t h=pc_current_hash();
    return h ? (unsigned)(pc_slot_of(h)+1) : 0u;
}
/* The edit page's bottom bar (view+0x34) holds one button (view+0x888, id at
 * +0x14) that stock leaves empty, full width. The scene page labels it
 * "Select" at the right, where the browser's Load button sits; a tap posts
 * event 2 with the id (caught in pc_edit_event). */
#define PC_LEARN_ID 0x2a0u
/* The MIDI page shows it as "Learn", in the place and with the job of the takes
 * browser's Learn button (2026-12-16): blue while learn mode is on. */
static void pc_select_button(int on) {
    uint8_t *edit=pc_app_view(0x1e978u,PC_EDIT_VT);
    if(!edit)return;
    uint8_t *b=edit+0x888u;
    ((void (*)(void *,const char *))0x081388ddu)(b,on ? "Learn" : "");
    *(uint32_t *)(b+0x14u)=on ? PC_LEARN_ID : 0u;
    if(!on)((void (*)(void *,unsigned))0x081388f1u)(b,0); /* UIButton::SetOn */
    int32_t r[4]={on ? 226 : 0,182,on ? 93 : 320,38};
    ((void (*)(void *,int32_t *))*(uint32_t *)(*(uint32_t *)b+0x20u))(b,r);
    /* The rest of the header as the takes browser's, its three other places
     * empty (2026-12-16): three of the bar's own unused buttons
     * (bar+0x3c, 0xa0 bytes each), hidden on every other page. */
    static const int16_t at[3][2]={{0,38},{39,92},{132,93}};
    for(unsigned i=0;i<3u;i++){
        uint8_t *c=edit+0x34u+0x3cu+i*0xa0u;
        int32_t q[4]={at[i][0],182,at[i][1],38};
        ((void (*)(void *,void *))0x0813aa15u)(edit+0x34u,c); /* UIView::AddChild: nothing when it is one already */
        ((void (*)(void *,int32_t *))*(uint32_t *)(*(uint32_t *)c+0x20u))(c,q);
        c[0x30]=!on;c[0x31]=1;
    }
}
#define PC_LEARN_ON (PC_SESSION[0x73b3]==1u)
static void pc_learn_button(void) {
    uint8_t *edit=pc_app_view(0x1e978u,PC_EDIT_VT);
    pc_select_button(1);
    if(edit)((void (*)(void *,unsigned))0x081388f1u)(edit+0x888u,PC_LEARN_ON);
}
/* Edit page builder (0x0813d8da). */
int pc_page_rows(void *session,uint16_t *cell,void *list) {
    typedef void (*append_fn)(void *,unsigned,int);
    append_fn append=(append_fn)0x08138c17u;
    pc_select_button(0);
    if(*cell==PC_CELL_PROJSET){
        /* Project settings (B on PROJ): the stock rows, then Bank # of the
         * loaded project. */
        int r=((int (*)(void *,uint16_t *,void *))0x081222f5u)(session,cell,list);
        append(list,PC_BANKNUM_ROW,(int)pc_current_bank());
        return r;
    }
    if(*cell==PC_CELL_MIDI){
        static const uint16_t ids[]={PC_PADS_CH,PC_PAD_REC,PC_PICKUP,PC_BANK_CC,PC_CH,0x117,PC_DIN_OUT,PC_CC_SYNC,PC_CLK_SRC};
        pc_learn_button();
        *(uint32_t *)list=0;
        for(unsigned i=0;i<sizeof ids/sizeof ids[0];i++)append(list,ids[i],fw_get(PC_SETTINGS,ids[i]));
        return 1;
    }
    return ((int (*)(void *,uint16_t *,void *))0x081222f5u)(session,cell,list);
}
/* Bank # n (1-128) already belongs to a project other than h. */
static int pc_bank_taken(unsigned n,uint32_t h) {
    if(!n || n>PC_SLOTS)return 0;
    uint32_t owner=(uint32_t)fw_get(PC_SETTINGS,PC_TAG0+n-1u);
    return owner && owner!=h;
}
static unsigned pc_clamp(int v,unsigned lo,unsigned hi) {return v<(int)lo ? lo : v>(int)hi ? hi : (unsigned)v;}
/* Event 0x6e -> knob path (0x0812653c): our cells never reach the engine. */
static void pc_key_turned(unsigned cell,unsigned id);
void pc_knob(void *session,uint16_t *cell,unsigned id,int value,int extra) {
    typedef void (*knob_fn)(void *,uint16_t *,unsigned,int,int);
    knob_fn knob=(knob_fn)0x08125265u;
    pc_key_turned(*cell,id); /* a scene key held: a lock, not a tap */
    if(*cell==PC_CELL_SCENES){
        if(!sc_bank())return;
        if(id==PC_SCENE_ROW)*sc_field(F_SEL_SCENE)=pc_clamp(value,1,16);
        else if(id==PC_SAVE_ROW)*sc_field(F_SEL_SAVE)=pc_clamp(value,1,16);
        return;
    }
    if(*cell==PC_CELL_PROJSET && id==PC_BANKNUM_ROW){
        /* Bank # on project settings: a free number is the loaded project's
         * at once (settings.tml saved); a number another project has is
         * refused ("BANK n IN USE"). Never reaches the engine. */
        uint32_t h=pc_current_hash();
        unsigned n=pc_clamp(value,0,PC_SLOTS);
        if(!h)return;
        if(pc_bank_taken(n,h)){pc_toast(T_BANK_USED,n);return;}
        if(sc_bank() && *sc_field(F_TOAST)>>8==T_BANK_USED)*sc_field(F_TOAST_UNTIL)=PC_UI_NOW; /* review scenes M2 */
        if(n && (uint32_t)fw_get(PC_SETTINGS,PC_TAG0+n-1u)==h)return; /* already its number */
        int changed=pc_forget(h);
        if(n){PC_TAG_SET(PC_SETTINGS,PC_TAG0+n-1u,(int)h);changed=1;}
        if(changed)pc_save();
        return;
    }
    if(*cell==PC_CELL_MIDI){
        uint16_t settings=0x18;
        knob(session,&settings,id,value,extra);
        pc_save();
        return;
    }
    knob(session,cell,id,value,extra);
}
/* Tools view event method (vtable 0x0814c114, stock 0x08131948): the "MIDI:"
 * row has no value to change; swallow its edits (0x3c/0x3d, id at +0x10). */
int pc_tools_event(void *view,struct pc_event *e) {
    if((e->id==0x3cu || e->id==0x3du) && e->b==PC_MIDI_ROW)return 0;
    return ((int (*)(void *,void *))0x08131949u)(view,e);
}
/* List widget event method (vtable slot 0x0814d1a4, stock 0x0813df6c, shared by
 * every row list): a tap posts 0x145 with the row index. After the stock
 * selection, a tap on the MIDI row (only the Tools list has one) opens the
 * MIDI page. Rows: list+0xe8+i*0x330, id at +0x32c; count at list+0x99e8. */
int pc_list_event(uint8_t *list,struct pc_event *e) {
    int r=((int (*)(void *,void *))0x0813df6du)(list,e);
    if(e->id==0x145u && e->a<*(uint32_t *)(list+0x99e8u) &&
       *(uint16_t *)(list+0xe8u+e->a*0x330u+0x32cu)==PC_MIDI_ROW)pc_open_midi();
    return r;
}
/* Edit page event method (vtable slot 0x0814d120, stock 0x0813d688): the
 * MIDI page's Learn button. */
int pc_edit_event(void *view,struct pc_event *e) {
    if(e->id==2u && e->a==PC_LEARN_ID){                /* learn mode on or off, as the takes browser's button */
        uint16_t node=0x19u;
        ((void (*)(void *,uint16_t *,unsigned,int,int))0x08125265u)(PC_SESSION,&node,0xedu,!PC_LEARN_ON,0);
        pc_learn_button();
        return 0;
    }
    return ((int (*)(void *,void *))0x0813d689u)(view,e);
}
/* A-button default path 0x08123f2e (bl 0x08123e44, r1=0) for every page:
 * PROJ opens the scene page; on the scene page A leaves it (back to PROJ). */
void pc_button_a(void *session,unsigned arg) {
    ((void (*)(void *,unsigned))0x08123e45u)(session,arg);
    if(sc_bank() && pc_scene_page_shown())pg_load(0); /* A on the scenes page: the selected scene onto A */
}
/* B on page 0x19 (0x08124062, bl SetScreen(PROJ) in the B handler's page
 * switch): on the scene page B puts the selected pad's scene on B and the
 * page stays; on project settings it goes back to PROJ as stock. */
/* B on the project browser (the B table's SetTransportState(project settings)
 * call, 0x08124056): on the scenes page, the selected scene onto B; else stock. */
void pc_projset_b(void *session,unsigned page,unsigned a,unsigned b) {
    if(sc_bank() && pc_scene_page_shown()){pg_load(1);return;}
    ((void (*)(void *,unsigned,unsigned,unsigned))0x08122b09u)(session,page,a,b);
}
/* B-button default path 0x0812400c (bl 0x08123e44, r1=0). The root view
 * (app+0x280) keeps the shown view at +0x34; Tools is app+0x119a88 (its row
 * list at +0x590), the edit page app+0x1e978 (cell at +0xa3e0).
 * - Tools with the "MIDI Settings" row selected: open the MIDI page.
 * - MIDI page: back to Tools (UI event 0xcb shows the Tools view). */
static int pc_midi_row_on(void) { /* Tools shown, its "MIDI Settings" row selected */
    uint32_t app=PC_APP;
    if(!pc_ram(app,0x150cb0u) || *(uint32_t *)(app+0x2b4u)!=app+0x119a88u)return 0;
    uint8_t *list=(uint8_t *)(app+0x119a88u+0x590u);
    uint32_t sel=*(uint32_t *)(list+0x99ecu);
    return sel<*(uint32_t *)(list+0x99e8u) && *(uint16_t *)(list+0xe8u+sel*0x330u+0x32cu)==PC_MIDI_ROW;
}
void pc_button_b(void *session,unsigned arg) {
    uint32_t app=PC_APP;
    unsigned go=0;
    if(pc_ram(app,0x150cb0u)){
        uint32_t shown=*(uint32_t *)(app+0x2b4u);
        if(pc_midi_row_on())go=1;
        else if(shown==app+0x1e978u && *(uint16_t *)(app+0x1e978u+0xa3e0u)==PC_CELL_MIDI)go=2; /* as pc_tools_again */
    }
    ((void (*)(void *,unsigned))0x08123e45u)(session,arg);
    if(go==1)pc_open_midi();
    else if(go==2)pc_post_ui(0xcbu,0);
}
/* TOOLS pressed in Tools' state (Session::OnNodeEvent's call for the Tuner,
 * 0x08124226): on the MIDI page, which keeps that state, back to Tools, as FX
 * on its settings page (2026-12-16); else stock, the Tuner. */
void pc_tools_again(void *session,unsigned state,unsigned a,unsigned c) {
    uint32_t app=PC_APP;
    if(pc_ram(app,0x150cb0u) && *(uint32_t *)(app+0x2b4u)==app+0x1e978u && *(uint16_t *)(app+0x1e978u+0xa3e0u)==PC_CELL_MIDI){pc_post_ui(0xcbu,0);return;}
    ((void (*)(void *,unsigned,unsigned,unsigned))0x08122b09u)(session,state,a,c);
}
/* Quick save: hold A for 2 s on MAIN (page 8). A's button entry is the one
 * whose press id is 0x0c in the debounced button table 0x30009d88 (13
 * buttons of 24 B, set up at 0x08104888: 0-7 track keys 0xf9, 8 REC 0xf4,
 * 9 PLAY 0xf6, 10 STOP 0xf7, 11 B 0x07, 12 A 0x0c; level at +0x0e); idle
 * level = majority of the eight track keys. */
#define PC_BTN(k) (*(volatile uint8_t *)(0x30009d88u+24u*(k)+0x0eu))
#define PC_BTN_PRESS(k) (*(volatile uint16_t *)(0x30009d88u+24u*(k)+0x08u))
/* Quick save (hold A 2 s on MAIN) is gone (2026-12-10): a full
 * snapshot does not fit scenes that hold locks. */
static void pc_page_left(void) {
    uint32_t *page=sc_field(F_PAGE);
    if(page && *page && PC_PAGE!=PC_PAGE_PROJSET)*page=0; /* left the scene page */
}
/* A scene save is followed by a project save (scenes live in the project
 * XML): SessionMgr::Save (0x08122ad4, what PROJ Save calls) queues the SD
 * write. Deferred while recording or loading. */
static void pc_autosave(int busy) {
    uint32_t *a=sc_field(F_AUTOSAVE);
    if(!a || !*a || busy)return;
    *a=0;
    ((void (*)(void *))0x08122ad5u)(PC_SESSION);
}
/* The band is drawn at the screen flip, which only runs when the UI is dirty:
 * while it shows (and once after, to clear it), mark the root view's layer 1
 * dirty (app+0x280, +0x39) every 40 ms. */
static int pc_band_on(uint32_t now) {
    uint32_t toast=*sc_field(F_TOAST);
    return toast && (int32_t)(now-*sc_field(F_TOAST_UNTIL))<0;
}
static void pc_band_refresh(uint32_t now) {
    if(!sc_bank())return;
    uint32_t on=(uint32_t)pc_band_on(now),*last=sc_field(F_BAND),*at=sc_field(F_REDRAWN);
    if(!on && !*last)return;
    if(on && *last && now-*at<40u)return;
    uint32_t app=PC_APP;
    if(pc_ram(app,0x150cb0u))*(volatile uint8_t *)(app+0x2b9u)=1;
    *last=on;*at=now;
}

/* On-screen feedback: the message box (pc_box), drawn before Cobalt's flip
 * hook (cpu_present). */
void cpu_present(void *display,int layer,int a2,int a3);
struct pc_canvas {uint8_t *px;unsigned w,h,fmt,bpp;};
static void pc_pixel(struct pc_canvas *c,unsigned x,unsigned y,uint32_t rgb) {
    if(x>=c->w || y>=c->h)return;
    uint8_t *p=c->px+(y*c->w+x)*c->bpp;
    unsigned r=(rgb>>16)&255u,g=(rgb>>8)&255u,b=rgb&255u;
    switch(c->fmt){
    case 1: *(uint32_t *)p=0xff000000u|rgb; break;
    case 2: p[0]=(uint8_t)b;p[1]=(uint8_t)g;p[2]=(uint8_t)r; break;
    case 3: *(uint16_t *)p=(uint16_t)(0x8000u|((r>>3)<<10)|((g>>3)<<5)|(b>>3)); break;
    case 4: *(uint16_t *)p=(uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3)); break;
    }
}
/* 5x7 glyphs (descenders below), scaled k times. */static char *pc_cat(char *d,const char *s) {while(*s)*d++=*s++;*d=0;return d;}
static char *pc_num(char *d,unsigned n) {
    char t[4];unsigned i=0;
    do{t[i++]=(char)('0'+n%10u);n/=10u;}while(n && i<3u);
    while(i)*d++=t[--i];
    *d=0;return d;
}
static int pc_message(char *out,unsigned *fill) {
    uint32_t now=PC_UI_NOW;
    *fill=0;out[0]=0;
    uint32_t t=*sc_field(F_TOAST);
    if(!t || (int32_t)(now-*sc_field(F_TOAST_UNTIL))>=0)return 0;
    unsigned kind=t>>8,n=t&0xffu;
    char *d=out;
    switch(kind){
    case T_BANK: d=pc_num(pc_cat(d,"BANK "),n); break;
    case T_BANK_CLEAR: d=pc_cat(d,"BANK CLEARED"); break;
    case T_BANK_USED: d=pc_cat(pc_num(pc_cat(d,"BANK "),n)," IN USE"); break;
    case T_MOUT: d=mo_message(d,n); break;
    case T_CLOCK: d=pc_cat(d,n ? "CLOCK SRC: USB-B > USB-A > MIDI IN" : "CLOCK SRC: MIDI IN > USB-B > USB-A"); break;
    default: return 0;
    }
    return 1;
}

/* Messages (Codebase rule, 2026-11-29): one box over the page, as the
 * stock confirmation box and Pads view's box: x 20-299, rows 150-189, stock
 * grey, white text from x 26 in the stock font (2x, or 1x when it does not
 * fit), no button; it closes by itself after 2 s and takes no touches. */
#define PC_STOCK_FONT ((const volatile uint8_t *)0x300000d0u)
#define PC_STOCK_PALETTE ((const volatile uint32_t *)0x0814d918u) /* blue, green, red, alpha */
static void pc_box(struct pc_canvas *c,const char *t) {
    uint32_t grey=PC_STOCK_PALETTE[1]&0xffffffu,ink=PC_STOCK_PALETTE[15]&0xffffffu;
    for(unsigned y=150u;y<190u;y++)for(unsigned x=20u;x<300u;x++)pc_pixel(c,x,y,grey);
    const uint8_t *data=*(const uint8_t *const volatile *)PC_STOCK_FONT;
    unsigned fw=*(const volatile uint16_t *)(PC_STOCK_FONT+4),fh=*(const volatile uint16_t *)(PC_STOCK_FONT+6);
    if(fw==0u || fw>16u || fh==0u || fh>10u)return;
    unsigned cb=(fw+7u)>>3,gsz=cb*fh;
    uint32_t da=(uint32_t)data;
    if(!((da>=0x08100000u && da<=0x08200000u-96u*gsz) || pc_ram(da,96u*gsz)))return;
    unsigned room=300u-26u,n=0;
    while(n<47u && t[n])n++;
    unsigned k=n*fw*2u<=room ? 2u : 1u;
    if(n*fw*k>room)n=room/(fw*k);
    unsigned y0=k==2u ? 162u : 162u+fh/2u;
    for(unsigned i=0;i<n;i++){
        unsigned ch=(uint8_t)t[i];
        if(ch<0x20u || ch>0x7fu)ch='?';
        const uint8_t *g=data+(ch-0x20u)*gsz;
        unsigned xc=26u+i*fw*k;
        for(unsigned r=0;r<fh;r++,g+=cb){
            uint32_t bits=0;
            for(unsigned j=0;j<cb;j++)bits=bits<<8|g[j];
            for(unsigned col=0;col<fw;col++){
                if(!(bits>>(cb*8u-1u-col)&1u))continue;
                for(unsigned dy=0;dy<k;dy++)for(unsigned dx=0;dx<k;dx++)pc_pixel(c,xc+col*k+dx,y0+r*k+dy,ink);
            }
        }
    }
}
void pc_present(void *display,int layer,int a2,int a3) {
    char msg[48];unsigned fill; /* longest: "CLOCK SRC: MIDI IN > USB-B > USB-A" */
    int band=layer==1 && sc_bank() && pc_message(msg,&fill);
    if(band){
        const uint8_t *d=((const uint8_t *(*)(void *,int))0x0810147fu)(display,layer);
        if(d){
            struct pc_canvas c={*(uint8_t *const *)d,*(const uint16_t *)(d+4),*(const uint16_t *)(d+6),d[8],*(const uint16_t *)(d+10)};
            if(c.w==320u && c.h==240u && pc_ram((uint32_t)c.px,c.w*c.h*c.bpp) &&
               ((c.fmt==1u && c.bpp==4u) || (c.fmt==2u && c.bpp==3u) || ((c.fmt==3u||c.fmt==4u) && c.bpp==2u))){
                pc_box(&c,msg);
            }
        }
    }
    cpu_present(display,layer,a2,a3);
}
/* PROJ list rows (0x0813e68a, project list name for each visible row): the
 * loaded project gets a "* " in front. */
int pc_list_row(void *list,unsigned index,char *out) {
    int r=((int (*)(void *,unsigned,char *))0x0810212fu)(list,index,out);
    if(!r || !out[0])return r;
    char cur[256];cur[0]=0;
    ((void (*)(void *,char *))0x08122a59u)(PC_SESSION,cur);
    if(!cur[0] || pc_hash(cur)!=pc_hash(out))return r;
    unsigned n=0;while(out[n] && n<250u)n++;
    out[n+2]=0;
    for(;n;n--)out[n+1]=out[n-1];
    out[0]='*';out[1]=' ';
    return r;
}
/* PROJ list: a selected name longer than a row shows (about 23 characters)
 * scrolls in the middle row (browser+0x3ac+3*0x58, text set by 0x0814051a as
 * the stock fill does; browser+0x6e5 = its layer-1 dirty flag). It waits
 * PC_SCROLL_HOLD_MS at each end. Another selection, or leaving the list, puts
 * the start of the name back. The name is read only when a step is due. */
#define PC_SCROLL_VIS 23u
#define PC_SCROLL_HOLD_MS 1500u
#define PC_SCROLL_STEP_MS 250u
static void pc_list_scroll(uint32_t now) {
    uint32_t *key=sc_field(F_SCROLL_KEY),*at=sc_field(F_SCROLL_AT),*off=sc_field(F_SCROLL_OFF);
    uint8_t *browser=pc_app_view(0x28d60u,0x0814d1f4u);
    if(!key || !browser)return;
    int shown=PC_PAGE==PC_PAGE_PROJ && *(uint32_t *)(PC_APP+0x2b4u)==(uint32_t)browser;
    uint32_t k=shown ? *(uint32_t *)(browser+0x614)+1u : 0u;
    unsigned o=*off;
    if(k==*key && (!k || now-*at<(o ? PC_SCROLL_STEP_MS : PC_SCROLL_HOLD_MS)))return;
    char name[256];
    unsigned n=0;
    if(pc_list_row(PC_LIST,*(uint32_t *)(browser+0x614),name))while(name[n])n++;
    if(k!=*key)o=0; /* another selection or view: back to the start */
    else if(n<=PC_SCROLL_VIS)o=0;
    else if(o<n-PC_SCROLL_VIS)o++;
    else if(now-*at>=PC_SCROLL_HOLD_MS)o=0;
    else return;
    if(o!=*off && o<=n){
        ((int (*)(void *,const char *))0x0814051bu)(browser+0x3acu+3u*0x58u,name+o);
        browser[0x6e5]=1;
    }
    *key=k;*at=now;*off=o;
}
/* PROJ File > New (0x0813ef72) and LoadBank with no projects (0x08126434)
 * create the project through 0x08123468 without the project reader, so the
 * scene bank is cleared here: a new project starts at scene 1. */
void pc_new_project(void *session,const char *name) {
    sc_clear();
    ((void (*)(void *,const char *))0x08123469u)(session,name);
}
/* Rename 0x0813eef2 / delete 0x0813ec90: keep assignments following the name. */
void pc_rename(void *session,const char *old,const char *name) {
    ((void (*)(void *,const char *,const char *))0x08122a69u)(session,old,name);
    if(!old||!name)return;
    int slot=pc_slot_of(pc_hash(old));
    if(slot<0)return;
    PC_TAG_SET(PC_SETTINGS,PC_TAG0+(unsigned)slot,(int)pc_hash(name));
    pc_save();
}
void pc_delete(void *session,const char *name) {
    if(name && pc_forget(pc_hash(name)))pc_save();
    ((void (*)(void *,const char *))0x0812357du)(session,name);
}

/* ---------------------------------------------------------------- Scenes
 * Template: the (cell,id) pairs a scene holds, built from the live tables
 * (tracks 0-11, master 0x0c, aux buses 0x0d-0x12, FX 0x14-0x16; cell map from
 * the panel list builder 0x081222f4). Values: one row per scene. The bank is
 * allocated once per boot from the stock heap; its pointer lives in the
 * M4-only backup-SRAM line 0xfc0 (after Cobalt's 14-byte GR tick). */
#define SC_SCENES 16u
#define SC_MAX 640u
#define SC_BATCH 8u /* values sent per main-loop pass: each pass lands in one audio block; 8 adds about 3.5
                       points to it [estimated: CPU survey B4] (2026-12-10, to revisit after the unit test) */
#define SC_CELL_MAX 64u
#define SC_LOCK_WORDS (SC_MAX/32u)
#define XF_MAX 1000u /* crossfader position: 0 = B, XF_MAX = A */
struct sc_item {uint8_t cell,pad;uint16_t id;};
struct sc_entry {uint16_t id,pad;int32_t value;}; /* native tag-table entry */
struct sc_bank {
    uint32_t magic,n,used,current,recall,cursor,want,spare;
    struct sc_item item[SC_MAX];
    int32_t value[SC_SCENES][SC_MAX];
    struct sc_entry scratch[SC_CELL_MAX]; /* project writer/reader only */
    uint16_t index[SC_CELL_MAX];
    /* s3: scene page selections, quick save, on-screen messages */
    uint32_t sel_scene,sel_save,sel_bank,bank_hash,page;
    uint32_t abtn,held_since,hold_done,toast,toast_until;
    /* s3.3: project save after a scene save; band redraw state */
    uint32_t autosave,band,redrawn;
    /* s3.4: name of the project the scene page was opened for */
    char name[32];
    /* s3.6: PROJ list scrolling of the selected row */
    uint32_t scroll_key,scroll_at,scroll_off;
    /* m1/m2: USB MIDI feedback (mo_main) */
    uint32_t mo_attached,mo_loading,mo_pending,mo_at,mo_flip,mo_mark,mo_count;
    uint32_t mo_dumping,mo_cursor,mo_busy_since;
    /* m3: DIN Out mode (copy of the setting for the TIM4 IRQ), dump targets */
    uint32_t mo_din,mo_to;
    /* m5: clock owner (mo_next, TIM4 IRQ): input rank (0 none), its last tick */
    uint32_t mo_clk_src,mo_clk_at;
    /* m6: copy of the Clock Src setting (1 = USB inputs outrank MIDI in) */
    uint32_t mo_clk_usb;
    /* m7: Clock Src value last seen + 1 (0 before the first look), for the band */
    uint32_t mo_clk_seen;
    /* Crossfader scenes (locks, as the Octatrack; 2026-12-10). xf_a /
     * xf_b: scene (1-16) on position A / B, 0 = empty. xf_pos: 0 = all B (top
     * of the bar) .. XF_MAX = all A (bottom). xf_edit: scene being edited (EDIT
     * on), 0 none. xf_dirty: the state changed; xf_scan / xf_cursor: the pass
     * that sends what differs, SC_BATCH per main loop. base: each item's
     * normal value (what it has when no scene locks it). */
    uint32_t xf_a,xf_b,xf_pos,xf_dirty,xf_scan,xf_cursor,xf_edit;
    int32_t base[SC_MAX];
    /* Fader MIDI CC: xf_cc 0x10000|channel<<8|controller (0 none, saved in the
     * project), xf_cc_in 0x100|value from the IRQ, xf_learn armed by a touch on
     * the bar in learn mode. */
    uint32_t xf_cc,xf_cc_in,xf_learn;
    /* Scene page: selected pad (1-16), copied pad, right column (0 bar, 1
     * clipboard), panel button held (1-4), bar drag, knob remainders, our view. */
    uint32_t pg_sel,pg_clip,pg_panel,pg_btn,pg_drag,pg_view_ok;
    int32_t pg_turn[4];
    uint32_t pg_view[16]; /* a UIView (0x34 bytes) */
    uint32_t pg_vt[17];
    /* Lock state. xf_last: the state the last finished pass put the sound in
     * (A, B, position, edit); xf_next: the state the running pass sends.
     * lock: one bit per scene and item, set = the scene holds that item. */
    uint32_t xf_last[4],xf_next[4];
    /* xf_skip 1: the moves are taken in and a scene changed (xf_change), so
     * the next pass takes the sound as ours; 2: that pass is running. */
    uint32_t xf_skip;
    uint32_t lock[SC_SCENES][SC_LOCK_WORDS];
    /* Scene page drawn as Pads view (2026-12-10 rework after the unit test):
     * pg_sig the state last drawn, pg_redraw a redraw asked for; pg_y0 /
     * pg_pos0 the touch and fader position when a bar drag started. */
    uint32_t pg_sig,pg_redraw;
    int32_t pg_y0,pg_pos0;
    /* EDIT without a jump (2026-12-10): one bit per item moved during
     * the EDIT running; only those follow the edited scene (80 bytes). */
    uint32_t xf_touch[SC_LOCK_WORDS];
    /* A and B as scene keys (2026-12-10, the Octatrack workflow):
     * k_side the key held (1 A, 2 B, 0 none), k_btn its button-table entry;
     * k_turned a control changed while held (no tap then); k_combo the other
     * key pressed too, or the unit sent to sleep (no tap); k_new the blank
     * scene made for an empty side; k_skip the key code whose transport call
     * is skipped; k_ev the press event, replayed as a tap on release. */
    uint32_t k_side,k_btn,k_turned,k_combo,k_new,k_skip,k_moved;
    /* k_t0 when the key went down; k_active scene mode on (held 1 s, or a
     * control turned while held:  2026-12-10). */
    uint32_t k_t0,k_active;
    uint32_t k_ev[6];
    uint32_t pg_cut; /* COPY or CUT: 1 when the copied pad is cut (emptied on paste) */
    uint32_t k_cleared; /* a lock was cleared by touch-hold: the project is saved when the hold's pass ends */
    /* MIDI control of Pads view (ml_*, 2026-12-16). ml_key: the learned
     * source of pad 1-16 (0-15) and of their levels (16-31): 0x10000 | 0x1000
     * for a note | channel<<8 | number, 0 none; saved in the project. ml_arm:
     * the target + 1 waiting for a source, ml_got: the source the IRQ took.
     * ml_held: the source holding each pad down, and [16] note 102's. ml_q: notes and pads
     * for the main loop; ml_lev: 0x100 | the last value of each level. */
    uint32_t ml_key[32],ml_arm,ml_got,ml_held[17],ml_w,ml_r,ml_lev[16];
    uint16_t ml_q[64];
    uint32_t ml_ch,ml_rec,ml_pick;                     /* copies of the settings for the IRQ */
    uint32_t ml_touch,ml_touch_at,ml_sig,ml_play,ml_play_at,ml_sel; /* ml_sel: the pad note 102 pressed + 1 */
    struct ml_pk {uint32_t key,at;uint8_t last,sent,seen,on;} ml_pk[128+1+16]; /* pickup, per stock map slot, the fader, the levels */
    uint32_t pg_map,pg_map_at; /* the bar touched in learn mode, and when: learn or un-map on release, as stock */
    /* Incoming MIDI clock (pc_bpm, 2026-12-19). ck_n ticks taken since
     * start-up, ck_t the cycle count at the last (both from the IRQ); ck_hn,
     * ck_ht the same at the last ck_k looks; ck_at the last look; ck_x the
     * tempo shown, in 1/100 BPM, 0: stock's own number shows. Last in the
     * struct: the emulator checks count from its start. */
    volatile uint32_t ck_n,ck_t;
    uint32_t ck_hn[8],ck_ht[8],ck_k,ck_at,ck_x;
};
struct sc_ptr {uint32_t magic;struct sc_bank *bank;};
#define SC_PTR ((volatile struct sc_ptr *)0x38800fd0u)
_Static_assert(0xfd0+sizeof(struct sc_ptr)<=0xfe0,"scene pointer between Cobalt's GR tick (0xfc0..0xfcd) and the PC state (0xfe0)");
#define SC_MAGIC 0x53434e31u
/* Header of a native tag table: vtable[0] returns the type byte at +8. */
struct sc_table {uint32_t vtable;struct sc_entry *data;uint8_t type,pad;uint16_t count,cap,pad2;};
#define SC_NO_TYPE 0xffu /* no "type" attribute, so the table reader never re-initialises it */
#define SC_ITER ((int (*)(void *,unsigned,uint16_t *,int32_t *))0x08121021u)
#define SC_KNOB ((void (*)(void *,uint16_t *,unsigned,int,int))0x08125265u)
#define SC_ALLOC ((void *(*)(unsigned,unsigned))0x08103211u)
#define X_NEW ((void *(*)(void *,const char *))0x08107e9bu)
#define X_INSERT ((void *(*)(void *,void *))0x08107017u)
#define X_FIRST ((void *(*)(void *,const char *))0x08106e6du)
#define X_NEXT ((void *(*)(void *,const char *))0x08106eafu)
#define X_ATTR ((void *(*)(void *,const char *))0x08107861u)
#define X_SETINT ((void (*)(void *,int))0x0810714bu)
#define X_FIND ((void *(*)(void *,const char *))0x08107801u)
#define X_QUERY ((int (*)(void *,int *))0x08107123u)
#define X_TABLE_WRITE ((void (*)(void *,void *,void *))0x08121181u)
#define X_TABLE_READ ((void (*)(void *,void *))0x08121239u)
#define X_DOC_FREE ((void (*)(void *))0x08107d45u)

static uint8_t *sc_table(unsigned cell) {
    if(cell<12u)return PC_SESSION+0xc08u+cell*0x30u;
    if(cell>=0x0cu && cell<=0x12u)return PC_SESSION+0xe78u+(cell-0x0cu)*0x10u;
    if(cell>=0x14u && cell<=0x16u)return PC_SESSION+0xe48u+(cell-0x14u)*0x10u;
    return 0;
}
/* Mixer + FX: track level/pregain/pan/sends/mute/solo/comp/EQ/gate;
 * master compressor/EQ/level/mute/saturation; aux level/mute; every FX1/FX2
 * parameter (cells 0x14/0x15); BPM from the project settings (cell 0x16). */
static int sc_mode(unsigned id);
static int sc_allowed(unsigned cell,unsigned id) {
    /* 0x12f, the EQ band shown on the page, is no sound setting: a scene must not turn the page (2026-12-15). */
    int eq=id>=0x119u && id<=0x12eu;
    if(cell<12u)return eq || id==0x4u || id==0x3u || id==0x63u || id==0xdau || id==0xdbu ||
        (id>=0x15du && id<=0x161u) || id==0x163u || id==0x1aeu;
    if(cell==0x0cu)return eq || id==0x4u || id==0x160u || id==0xb5u || (id>=0x130u && id<=0x13bu) ||
        id==0x43u || (id>=0x1b6u && id<=0x1b8u);
    if(cell<=0x12u)return id==0x4u || id==0x160u;
    if(cell==0x16u)return 0; /* project settings: the tempo stays out of scenes */
    /* Delay mode and reverb style are not in scenes (2026-12-11): a change
     * of style makes the audio side reset the effect's other settings, which the
     * scene passes took for hand moves (review 2026-12-11 scenes I1). */
    return !sc_mode(id);
}
static int sc_mode(unsigned id) {return id==0x1a0u || id==0x155u;} /* FX type first */
static struct sc_bank *sc_bank(void) {
    backup_enable();PWR_CR1|=1u<<8;
    volatile struct sc_ptr *p=SC_PTR;
    struct sc_bank *b=p->magic==SC_MAGIC ? p->bank : 0;
    return b && pc_ram((uint32_t)b,sizeof *b) && b->magic==SC_MAGIC ? b : 0;
}
/* Crossfader state at rest: no scene on A or B, fader at A, no EDIT, no locks. */
static void xf_reset(struct sc_bank *b) {
    b->xf_a=0;b->xf_b=0;b->xf_pos=XF_MAX;b->xf_dirty=0;b->xf_scan=0;b->xf_cursor=0;b->xf_edit=0;
    for(unsigned i=0;i<4u;i++){b->xf_last[i]=0;b->xf_next[i]=0;}
    b->xf_last[2]=XF_MAX;b->xf_next[2]=XF_MAX;b->xf_skip=0;
    for(unsigned k=0;k<SC_SCENES;k++)for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->lock[k][w]=0;
    for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->xf_touch[w]=0;
    b->k_side=0;b->k_new=0;b->k_turned=0;b->k_combo=0;b->k_active=0;b->k_cleared=0; /* review scenes M3: a held key ends with a load */
}
static void sc_boot(void) {
    backup_enable();PWR_CR1|=1u<<8;
    volatile struct sc_ptr *p=SC_PTR;
    p->magic=0;
    struct sc_bank *b=SC_ALLOC(sizeof(struct sc_bank),1);
    if(!pc_ram((uint32_t)b,sizeof *b))return;
    /* The allocation is not zeroed on the unit: every field starts at zero
     * here, then the ones that need another value get it (x9 restarted in a
     * loop on the unit: a key field held a leftover value; the emulator's
     * memory starts at zero, lesson). */
    {volatile uint32_t *w=(volatile uint32_t *)b;for(unsigned i=0;i<sizeof *b/4u;i++)w[i]=0;}
    /* Start this processor's cycle counter (pc_bpm), as stock does on the audio one: trace on, then the counter. */
    *(volatile uint32_t *)0xe000edfcu|=1u<<24;
    *(volatile uint32_t *)0xe0001000u|=1u;
    b->n=0;b->used=0;b->current=0;b->recall=0;b->cursor=0;b->want=0;b->spare=0;
    b->sel_scene=1;b->sel_save=1;b->sel_bank=0;b->bank_hash=0;b->page=0;
    b->abtn=0;b->held_since=0;b->hold_done=0;b->toast=0;b->toast_until=0;
    b->autosave=0;b->band=0;b->redrawn=0;b->name[0]=0;
    b->scroll_key=0;b->scroll_at=0;b->scroll_off=0;
    b->mo_attached=0;b->mo_loading=0;b->mo_pending=0;b->mo_at=0;b->mo_flip=0;b->mo_mark=0;b->mo_count=0;
    b->mo_dumping=0;b->mo_cursor=0;b->mo_busy_since=0;b->mo_din=0;b->mo_to=0;b->mo_clk_src=0;b->mo_clk_at=0;b->mo_clk_usb=0;b->mo_clk_seen=0;
    xf_reset(b);
    b->xf_cc=0;b->xf_cc_in=0;b->xf_learn=0;
    b->pg_sel=1;b->pg_clip=0;b->pg_panel=0;b->pg_btn=0;b->pg_drag=0;b->pg_view_ok=0;
    for(unsigned i=0;i<4u;i++)b->pg_turn[i]=0;
    b->magic=SC_MAGIC;
    p->bank=b;p->magic=SC_MAGIC;
}
static int sc_get(unsigned cell,unsigned id) {return fw_get(sc_table(cell),id);}
static void sc_template(struct sc_bank *b) {
    /* The project settings table (0x16, tempo) is not captured. */
    static const uint8_t cells[]={0,1,2,3,4,5,6,7,8,9,10,11,0x0c,0x0d,0x0e,0x0f,0x10,0x11,0x12,0x14,0x15};
    unsigned n=0;
    for(unsigned c=0;c<sizeof cells;c++){
        unsigned cell=cells[c];
        uint8_t *t=sc_table(cell);
        if(!*(void *const *)(t+4))continue;
        for(unsigned pass=0;pass<2u;pass++){
            uint16_t id;int32_t v;
            for(unsigned i=0;SC_ITER(t,i,&id,&v);i++){
                if(!sc_allowed(cell,id) || (cell>=0x14u && (pass==0)!=sc_mode(id)) || (cell<0x14u && pass))continue;
                if(n<SC_MAX){b->item[n].cell=(uint8_t)cell;b->item[n].pad=0;b->item[n].id=id;n++;}
            }
        }
    }
    b->n=n;
}
static void ml_clear(struct sc_bank *b);
static void sc_clear(void) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    b->used=0;b->current=0;b->recall=0;b->cursor=0;b->want=0;b->n=0;
    b->sel_scene=1;b->sel_save=1;
    xf_reset(b);
    b->xf_cc=0;b->xf_cc_in=0;b->xf_learn=0;b->pg_sel=1;b->pg_clip=0;
    ml_clear(b);
}
/* No learned pad sources, nothing waiting. */
static void ml_clear(struct sc_bank *b) {
    for(unsigned i=0;i<32u;i++)b->ml_key[i]=0;
    for(unsigned i=0;i<16u;i++)b->ml_lev[i]=0;
    for(unsigned i=0;i<17u;i++)b->ml_held[i]=0;
    b->ml_sel=0;b->ml_arm=0;b->ml_got=0;b->ml_r=b->ml_w;b->ml_touch=0;b->ml_play=0;
}
static unsigned sc_current(void) {struct sc_bank *b=sc_bank();return b ? b->current : 0;}
static int sc_used(unsigned scene) {struct sc_bank *b=sc_bank();return b && scene>=1u && scene<=SC_SCENES && (b->used>>(scene-1u)&1u);}
static uint32_t *sc_field(unsigned which) {
    struct sc_bank *b=sc_bank();
    if(!b)return 0;
    uint32_t *f[]={&b->sel_scene,&b->sel_save,&b->sel_bank,&b->bank_hash,&b->page,&b->abtn,&b->held_since,&b->hold_done,&b->toast,&b->toast_until,
                   &b->autosave,&b->band,&b->redrawn,&b->scroll_key,&b->scroll_at,&b->scroll_off};
    return f[which];
}
static void xf_ready(struct sc_bank *b);
static void xf_change(struct sc_bank *b,unsigned scene);
/* Program Change: recall in the main loop, after any bank load in progress. */
static void sc_request(unsigned program) {
    struct sc_bank *b=sc_bank();
    if(b && program<SC_SCENES)b->want=0x100u|program;
}
static void xf_far(unsigned scene);
static void xf_main(struct sc_bank *b,unsigned batch);
static void sc_main(int busy) {
    struct sc_bank *b=sc_bank();
    if(!b || busy)return;
    if(b->want&0x100u){
        unsigned scene=(b->want&0x7fu)+1u;
        b->want=0;
        xf_far(scene); /* Program Change: onto the side the fader is furthest from */
    }
    xf_main(b,SC_BATCH);
}
/* ------------------------------------------------------ Crossfader scenes
 * Every value a scene holds sits between its A and B values: settings with
 * a range are interpolated, on/off and list settings (mute, solo, effect and
 * insert types) take A's value from the middle of the fader on, B's before. */
#define XF_DEFS (*(uint8_t *volatile *)0x3001eef8u) /* parameter definitions, 28 bytes per id: +0 id, +2 type */
static int xf_stepped(unsigned id) {
    uint8_t *d=XF_DEFS;
    if(!pc_ram((uint32_t)d,(id+1u)*28u))return 1;
    const uint8_t *e=d+id*28u;
    if(*(const uint16_t *)e!=id)return 1; /* unknown: never interpolate */
    return e[2]==4u || e[2]==5u || e[2]==6u; /* 4 on/off, 5 list, 6 list (EQ filter type: it slid through the types between, 2026-12-15) */
}
static int xf_locked(struct sc_bank *b,unsigned scene,unsigned j) {
    return scene>=1u && scene<=SC_SCENES && (b->lock[scene-1u][j>>5]>>(j&31u)&1u);
}
static void xf_set_lock(struct sc_bank *b,unsigned scene,unsigned j,int on) {
    uint32_t m=1u<<(j&31u),*w=&b->lock[scene-1u][j>>5];
    *w=on ? *w|m : *w&~m;
}
/* The value item j has in state st (A, B, position, edit). EDIT on: an
 * item moved during it as below; the rest as the fader. A side that locks the
 * item gives its lock, a side that does not gives the normal value; ranges
 * are interpolated, on/off and list settings switch at the middle (A's from
 * the middle on). An item no side locks keeps its normal value. */
static int32_t xf_value(struct sc_bank *b,const uint32_t *st,unsigned j) {
    int32_t home=b->base[j];
    /* EDIT on: an item moved during it has the edited scene's lock, or its
     * normal value when unlocked; every other item stays where the fader
     * puts it (no jump when EDIT starts, 2026-12-10). */
    if(st[3] && (b->xf_touch[j>>5]>>(j&31u)&1u))return xf_locked(b,st[3],j) ? b->value[st[3]-1u][j] : home;
    int la=xf_locked(b,st[0],j),lb=xf_locked(b,st[1],j);
    if(!la && !lb)return home;
    int32_t va=la ? b->value[st[0]-1u][j] : home,vb=lb ? b->value[st[1]-1u][j] : home;
    uint32_t t=st[2]>XF_MAX ? XF_MAX : st[2];
    if(xf_stepped(b->item[j].id))return 2u*t>=XF_MAX ? va : vb;
    int64_t d64=(int64_t)va-vb;
    if(d64>0x3fffffff || d64<-0x3fffffff)return 2u*t>=XF_MAX ? va : vb;
    /* No 64-bit division here: split d into whole thousands and the rest. */
    int32_t d=(int32_t)d64,q=d/(int32_t)XF_MAX,r=d%(int32_t)XF_MAX;
    return vb+q*(int32_t)t+(r*(int32_t)t+(r<0 ? -(int32_t)XF_MAX/2 : (int32_t)XF_MAX/2))/(int32_t)XF_MAX;
}
/* What item j was last set to: the running pass's state for items it has
 * passed, else the last finished pass's state. */
static int32_t xf_was(struct sc_bank *b,unsigned j) {
    return xf_value(b,b->xf_scan && j<b->xf_cursor ? b->xf_next : b->xf_last,j);
}
/* Item j now holds live, not what we last set: someone moved it (a knob, a
 * touch, MIDI, a project load). During an EDIT it is locked into the edited
 * scene at that value, or unlocked when it is back at its normal value;
 * otherwise it becomes the item's normal value. */
static void xf_moved(struct sc_bank *b,unsigned j,int32_t live) {
    unsigned e=b->xf_scan && j<b->xf_cursor ? b->xf_next[3] : b->xf_last[3];
    /* Only a control turned or touched while the key is held is locked (its
     * mark set at the turn); a change by MIDI or by the audio side during the
     * hold is a normal-value change (review 2026-12-11 scenes I3). */
    if(e && sc_used(e) && (b->xf_touch[j>>5]>>(j&31u)&1u)){
        if(live==b->base[j])xf_set_lock(b,e,j,0);
        else{b->value[e-1u][j]=live;xf_set_lock(b,e,j,1);}
    } else b->base[j]=live;
}
static void xf_state(struct sc_bank *b,uint32_t *st) {st[0]=b->xf_a;st[1]=b->xf_b;st[2]=b->xf_pos;st[3]=b->xf_edit;}
/* The template exists (built with the normal values from the sound as it is). */
static void xf_ready(struct sc_bank *b) {
    if(b->used && b->n)return;
    sc_template(b);
    for(unsigned j=0;j<b->n;j++)b->base[j]=sc_get(b->item[j].cell,b->item[j].id);
    for(unsigned k=0;k<SC_SCENES;k++)for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->lock[k][w]=0;
    b->xf_scan=0;b->xf_cursor=0;xf_state(b,b->xf_last);
}
/* Before a scene's values or locks change (SAVE, PSTE, CLR, a new EDIT): take
 * in every move made since the last pass (a running pass is finished first).
 * When the scene is one the last pass used, the change makes that pass's
 * values unknowable, so the next pass takes the sound as ours: a move made
 * between now and when that pass reaches its item (a fraction of a second)
 * is not taken in. */
static void xf_finish(struct sc_bank *b);
static void xf_change(struct sc_bank *b,unsigned scene) {
    xf_finish(b);
    for(unsigned j=0;j<b->n;j++){
        int32_t live=sc_get(b->item[j].cell,b->item[j].id);
        int touched=b->xf_last[3] && (b->xf_touch[j>>5]>>(j&31u)&1u);
        if(live!=xf_was(b,j) || touched)xf_moved(b,j,live);
    }
    if(scene==b->xf_last[0] || scene==b->xf_last[1] || scene==b->xf_last[3])b->xf_skip=1;
    b->xf_dirty=1;
}
/* An EDIT has ended and its moves are in: a scene left with no lock is empty.
 * Either way the project is saved (scenes live in it). */
static void xf_end_edit(struct sc_bank *b,unsigned e) {
    uint32_t moved=0;
    for(unsigned w=0;w<SC_LOCK_WORDS;w++){moved|=b->xf_touch[w];b->xf_touch[w]=0;} /* the pass that ended it sent the moved items back */
    if(!sc_used(e)){b->k_cleared=0;return;}
    uint32_t any=0;
    for(unsigned w=0;w<SC_LOCK_WORDS;w++)any|=b->lock[e-1u][w];
    if(!any){
        b->used&=~(1u<<(e-1u));
        if(b->xf_a==e)b->xf_a=0;
        if(b->xf_b==e)b->xf_b=0;
        if(b->current==e)b->current=0;
        xf_state(b,b->xf_last); /* it held nothing: the last state may drop it (no stale scene number left there) */
    }
    if(moved || b->k_cleared)*sc_field(F_AUTOSAVE)=1; /* scenes live in the project file */
    b->k_cleared=0;
}
/* A running pass finished at once without sending: every item is taken as at
 * the pass's state, and the next pass (in batches of SC_BATCH) sends what
 * differs without taking anything as a hand move. Sending them all at once
 * overflowed the audio side's 64-message queue (review 2026-12-11 scenes I4). */
static void xf_finish(struct sc_bank *b) {
    if(!b->xf_scan)return;
    for(unsigned i=0;i<4u;i++)b->xf_last[i]=b->xf_next[i];
    b->xf_scan=0;b->xf_cursor=0;
    b->xf_skip=1;b->xf_dirty=1;
}
static void xf_main(struct sc_bank *b,unsigned batch) {
    if(b->xf_dirty && !b->xf_scan){
        b->xf_scan=1;b->xf_cursor=0;b->xf_dirty=0;xf_state(b,b->xf_next);
        if(b->xf_skip)b->xf_skip=2;
    }
    if(!b->xf_scan)return;
    unsigned done=0;
    while(b->xf_cursor<b->n && done<batch){
        unsigned j=b->xf_cursor;
        uint16_t cell=b->item[j].cell;
        unsigned id=b->item[j].id;
        int32_t live=sc_get(cell,id);
        int touched=(j<b->xf_cursor ? b->xf_next[3] : b->xf_last[3]) && (b->xf_touch[j>>5]>>(j&31u)&1u);
        if((b->xf_skip!=2u && live!=xf_was(b,j)) || touched)xf_moved(b,j,live); /* a turned control is always taken in, even in a pass that takes the sound as ours */
        b->xf_cursor++;
        int32_t v=xf_value(b,b->xf_next,j);
        if(live!=v){SC_KNOB(PC_SESSION,&cell,id,v,0);done++;}
    }
    if(b->xf_cursor>=b->n){
        unsigned e=b->xf_last[3];
        for(unsigned i=0;i<4u;i++)b->xf_last[i]=b->xf_next[i];
        b->xf_scan=0;
        if(b->xf_skip==2u)b->xf_skip=0;
        if(e && e!=b->xf_last[3])xf_end_edit(b,e);
        if(!b->xf_dirty)mo_request(PC_UI_NOW,50u,MO_TO_USB|MO_TO_DIN);
    }
}
static void xf_set_pos(unsigned pos) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    if(pos>XF_MAX)pos=XF_MAX;
    if(pos!=b->xf_pos){b->xf_pos=pos;b->xf_dirty=1;}
}
/* A scene leaves a side (emptied, replaced, cleared): the controls it held stay
 * where they are, their values now the normal ones (2026-12-10). */
static void xf_leave(struct sc_bank *b,unsigned scene) {
    if(!scene || !sc_used(scene))return;
    xf_change(b,scene);
    for(unsigned j=0;j<b->n;j++)
        if(xf_locked(b,scene,j))b->base[j]=sc_get(b->item[j].cell,b->item[j].id);
}
/* A scene onto position A (side 0) or B (side 1). A scene is on one side at
 * a time: on the other side it moves, and that side empties (2026-12-10). */
static void xf_assign(unsigned side,unsigned scene) {
    struct sc_bank *b=sc_bank();
    if(!b || !sc_used(scene) || side>1u)return;
    uint32_t *on=side ? &b->xf_b : &b->xf_a;
    if(*on && *on!=scene)xf_leave(b,*on);
    if(side){b->xf_b=scene;if(b->xf_a==scene)b->xf_a=0;}
    else{b->xf_a=scene;if(b->xf_b==scene)b->xf_b=0;}
    b->current=scene;
    b->xf_dirty=1;
}
static void xf_far(unsigned scene) {
    struct sc_bank *b=sc_bank();
    if(b)xf_assign(2u*b->xf_pos<XF_MAX ? 0u : 1u,scene);
}
/* A blank scene on pad n (no locks). */
static void xf_blank(struct sc_bank *b,unsigned n) {
    xf_ready(b);
    xf_change(b,n);
    for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->lock[n-1u][w]=0;
    b->used|=1u<<(n-1u);
}
/* Locking into a scene (A or B held): the moves made from now are locked into
 * it; nothing heard changes when it starts (2026-12-10). Stopping it
 * locks the moves in and sends the moved controls to where the fader puts
 * them. */
static void xf_edit_start(struct sc_bank *b,unsigned scene) {
    if(scene<1u || scene>SC_SCENES)return;
    xf_ready(b);
    if(!sc_used(scene))xf_blank(b,scene);
    for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->xf_touch[w]=0;
    xf_finish(b);                                     /* a pass running (the fader moving): finished, not sent */
    b->xf_edit=scene;
    xf_state(b,b->xf_last);                           /* in place before the first turn: it sends nothing */
    b->xf_dirty=1;
}
static void xf_edit_stop(struct sc_bank *b) {
    if(b->xf_edit){b->xf_edit=0;b->xf_dirty=1;}
}
/* CLR: the scene leaves its pad; a side holding it is emptied, and what it
 * held stays where it is (xf_leave). */
static void xf_clear(unsigned scene) {
    struct sc_bank *b=sc_bank();
    if(!b || !sc_used(scene))return;
    if(b->xf_a==scene || b->xf_b==scene)xf_leave(b,scene);
    else xf_change(b,scene);
    unsigned k=scene-1u;
    for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->lock[k][w]=0;
    if(b->xf_a==scene)b->xf_a=0;
    if(b->xf_b==scene)b->xf_b=0;
    if(b->xf_edit==scene)b->xf_edit=0;
    b->used&=~(1u<<k);
    if(b->current==scene)b->current=0;
    if(b->pg_clip==scene)b->pg_clip=0;
    b->xf_dirty=1;
}
/* Main loop: the fader CC's latest value (0-127 over the whole fader). */
static void pg_dirty(void);
#define PC_UNSAVED (*(volatile uint8_t *)(PC_SESSION+0x73a1u)) /* stock's unsaved-change flag: MIDI learn and unassign set it */
static void ml_claim(struct sc_bank *b,uint32_t key,unsigned keep);
/* The value the IRQ left, taken: read and emptied with no interrupt between (review 2026-12-16 M4: one that came between was lost). */
static uint32_t irq_take(uint32_t *at) {
    uint32_t primask;
    __asm volatile("mrs %0,primask\ncpsid i":"=r"(primask)::"memory");
    uint32_t v=*(volatile uint32_t *)at;
    *(volatile uint32_t *)at=0;
    __asm volatile("msr primask,%0"::"r"(primask):"memory");
    return v;
}
static void xf_cc_main(void) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    if(b->xf_learn==2u){b->xf_learn=0;ml_claim(b,b->xf_cc,32u);PC_UNSAVED=1;pg_dirty();} /* learned: the bar shows its CC */
    /* Waiting for a CC ends when the scenes page or learn mode is left (review
     * 2026-12-11 scenes I2: any later CC became the fader's). */
    if(b->xf_learn==1u && (!pc_scene_page_shown() || PC_SESSION[0x73b3]!=1u)){b->xf_learn=0;pg_dirty();}
    uint32_t in=irq_take(&b->xf_cc_in);
    if(!(in&0x100u))return;
    xf_set_pos(((in&0x7fu)*XF_MAX+63u)/127u);
}

/* ------------------------------------------------------------ Scene page
 * PROJ > A. Built and drawn as Pads view's grid (pads_m4.c), after the first
 * unit test (2026-12-10: touches inverted, the panel over the fader,
 * sluggish): a view of ours, a child of the edit page, whose collect and draw
 * methods draw with the stock calls into the page's surface only when the
 * scene state changed. Page coordinates as Pads view: y counts up from the
 * bottom of the page (220 px tall), for drawing and for touches [read:
 * pads_m4.c; measured: on the unit, Pads view]. Grid as Pads view: cells 63 x
 * 54 at x 1, 65, 129, 193 and y 1, 56, 111, 166; pad 1 bottom left, left to
 * right, then upwards. Right column x 257-318, y 1-219: the fader bar (dark;
 * blue B three quarters up, blue A a quarter up, a grey middle line, the fader
 * as a white line) or the clipboard (EDIT, COPY, PSTE, CLR level with the pad
 * rows, top down), chosen by the bottom-right knob as Pads view's panel. */
#define PG_CELL_W 63
#define PG_CELL_H 54
#define PG_COL_X 257
#define PG_COL_W 62
#define PG_LB_Y 1
#define PG_LB_H 219
#define PC_LONG_TOUCH_MS 500u /* stock UITapArea::OnRelease (0x0812bcac): longer is a touch-hold */
#define PG_FADER_TURN 6144 /* knob units for the whole fader (about 270 degrees) */
enum {PG_C_PANEL=1,PG_C_BG=2,PG_C_TEXT=3,PG_C_ACCENT=4,PG_C_BLUE=5,PG_C_GREY=9,PG_C_WHITE=15,PG_C_DARK=25,PG_C_TEAL=26};
#define PG_FILL ((void (*)(int *,int *,unsigned,void *))0x08136b83u)  /* Gfx::FillRectClipped */
#define PG_LINE ((void (*)(int *,int *,unsigned,void *))0x08136babu)  /* Gfx::DrawLine (not clipped) */
#define PG_TEXT ((void (*)(const char *,int *,int *,unsigned,void *))0x081376c9u)   /* Font::DrawTextClipped */
#define PG_TEXT2X ((void (*)(const char *,int *,int *,unsigned,void *))0x081373c1u) /* Font::DrawText2xClipped */
static void pg_cell(unsigned k,int *r) { /* scene k+1 */
    r[0]=1+(int)(k&3u)*64;r[1]=1+(int)(k>>2)*55;r[2]=PG_CELL_W;r[3]=PG_CELL_H;
}
static int pg_hit(int x,int y,const int *r) {return x>=r[0] && x<r[0]+r[2] && y>=r[1] && y<r[1]+r[3];}
static void pg_dirty(void) {struct sc_bank *b=sc_bank();if(b)b->pg_redraw=1;}
/* A or B on the scenes page: the selected pad's scene onto that side; if it
 * is already there, that side empties, back to the normal values (the owner
 * 2026-12-10). */
static void pg_load(unsigned side) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    unsigned n=b->pg_sel;
    if(n<1u || n>SC_SCENES)return;
    if(!sc_used(n)){xf_blank(b,n);*sc_field(F_AUTOSAVE)=1;} /* an empty pad: a blank scene (2026-12-10) */
    uint32_t *on=side ? &b->xf_b : &b->xf_a;
    if(*on==n){xf_leave(b,n);*on=0;b->xf_dirty=1;}
    else xf_assign(side,n);
    pg_dirty();
}
static void pg_action(struct sc_bank *b,unsigned k) {
    unsigned sel=b->pg_sel;
    if(sel<1u || sel>SC_SCENES)return;
    if(k<=1u){                                 /* CUT, COPY (as Pads view's clipboard) */
        if(sc_used(sel)){b->pg_clip=sel;b->pg_cut=k==0u;}
    } else if(k==2u){
        unsigned from=b->pg_clip;
        if(!from || !sc_used(from) || from==sel)return;
        xf_change(b,sel);
        for(unsigned j=0;j<b->n;j++)b->value[sel-1u][j]=b->value[from-1u][j];
        for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->lock[sel-1u][w]=b->lock[from-1u][w];
        b->used|=1u<<(sel-1u);
        b->xf_dirty=1;
        if(b->pg_cut){xf_clear(from);b->pg_cut=0;} /* a cut pad empties when it is pasted (no copy kept in memory) */
        *sc_field(F_AUTOSAVE)=1;
    } else if(k==3u){
        if(!sc_used(sel))return;
        xf_clear(sel);*sc_field(F_AUTOSAVE)=1;
    }
}
/* View methods (slots 4-7: press, drag, release, accepts touch). Points are
 * page coordinates, y up. */
static void pg_press(void *view,const int32_t *pt,unsigned id) {
    struct sc_bank *b=sc_bank();
    (void)view;(void)id;
    if(!b || !pc_scene_page_shown())return;
    int x=pt[0],y=pt[1];
    if(x>=PG_COL_X){
        if(b->pg_panel){                               /* clipboard buttons, level with the pad rows */
            for(unsigned k=0;k<4u;k++)
                if(y>=166-(int)k*55 && y<166-(int)k*55+PG_CELL_H){b->pg_btn=k+1u;pg_action(b,k);}
        } else if(PC_SESSION[0x73b3]==1u){
            b->pg_map=1;b->pg_map_at=PC_UI_NOW;        /* learn mode: learn or un-map, decided on release */
        } else {b->pg_drag=1;b->pg_y0=y;b->pg_pos0=(int32_t)b->xf_pos;} /* no jump, as Pads view's level bar */
        pg_dirty();
        return;
    }
    for(unsigned k=0;k<SC_SCENES;k++){
        int r[4];
        pg_cell(k,r);
        if(pg_hit(x,y,r)){b->pg_sel=k+1u;pg_dirty();return;}
    }
}
/* The fader follows the finger up and down from where it was, as Pads view's
 * level bar: up towards B (the top), the bar's height for the whole fader. */
static void pg_drag(void *view,const int32_t *pt,unsigned id) {
    struct sc_bank *b=sc_bank();
    (void)view;(void)id;
    if(!b || !b->pg_drag)return;
    int32_t pos=b->pg_pos0-(pt[1]-b->pg_y0)*(int32_t)XF_MAX/(PG_LB_H-4);
    xf_set_pos(pos<0 ? 0u : pos>(int32_t)XF_MAX ? XF_MAX : (unsigned)pos);
}
static void pg_release(void *view,const int32_t *pt,unsigned id) {
    struct sc_bank *b=sc_bank();
    (void)view;(void)pt;(void)id;
    if(!b)return;
    b->pg_drag=0;
    if(b->pg_btn){b->pg_btn=0;pg_dirty();}
    if(!b->pg_map)return;
    b->pg_map=0;
    if(PC_SESSION[0x73b3]!=1u || !pc_scene_page_shown())return;
    if(PC_UI_NOW-b->pg_map_at<=PC_LONG_TOUCH_MS){
        /* The next CC moves the fader, not the last stock target. */
        *(volatile uint16_t *)(PC_SESSION+0x73ba)=0;
        b->xf_learn=1;
    } else {                                           /* held: the fader's CC is removed (2026-12-16) */
        b->xf_learn=0;
        if(b->xf_cc){b->xf_cc=0;b->xf_cc_in=0;PC_UNSAVED=1;}
    }
    pg_dirty();
}
static int pg_accepts(void *view) {(void)view;return pc_scene_page_shown();}
static void pg_fill(int x,int y,int w,int h,unsigned c,int *clip,void *surf) {int r[4]={x,y,w,h};PG_FILL(r,clip,c,surf);}
static void pg_line(int xa,int ya,int xb,int yb,unsigned c,void *surf) {int a[2]={xa,ya},e[2]={xb,yb};PG_LINE(a,e,c,surf);}
static void pg_hlines(int x,int y,int w,int h,unsigned c,void *surf) { /* fills thinner than 3 px do not show */
    for(int k=0;k<h;k++)pg_line(x,y+k,x+w-1,y+k,c,surf);
}
static void pg_frame(int x,int y,int w,int h,unsigned c,void *surf) {
    pg_line(x,y,x+w-1,y,c,surf);pg_line(x+w-1,y,x+w-1,y+h-1,c,surf);
    pg_line(x+w-1,y+h-1,x,y+h-1,c,surf);pg_line(x,y+h-1,x,y,c,surf);
}
static void pg_text(const char *t,int x,int y,int w,unsigned c,int *clip,void *surf) {int r[4]={x,y,w,9};PG_TEXT(t,r,clip,c,surf);}
static void pg_text2c(const char *t,int x,int w,int y,unsigned c,int *clip,void *surf) { /* centred, 2x */
    int n=0;while(t[n])n++;
    int tw=n*12,tx=x+(w-tw)/2;
    if(tx<x+2)tx=x+2;
    int r[4]={tx,y,w-(tx-x)-2,16};
    PG_TEXT2X(t,r,clip,c,surf);
}
static void pg_draw_view(struct sc_bank *b,int *clip,void *surf) {
    for(unsigned k=0;k<SC_SCENES;k++){
        int r[4];
        pg_cell(k,r);
        unsigned n=k+1u;
        int sel=b->pg_sel==n,used=sc_used(n);
        /* a scene lit grey, an empty pad dark; the selected pad the accent
         * colour, as Pads view (2026-12-10) */
        pg_fill(r[0],r[1],r[2],r[3],sel ? PG_C_ACCENT : used ? PG_C_PANEL : PG_C_DARK,clip,surf);
        char t[4];pc_num(t,n);
        pg_text(t,r[0]+3,r[1]+r[3]-11,r[2]-5,used || sel ? PG_C_TEXT : PG_C_GREY,clip,surf);
        const char *side=b->xf_a==n && b->xf_b==n ? "AB" : b->xf_a==n ? "A" : b->xf_b==n ? "B" : 0;
        if(side)pg_text2c(side,r[0],r[2],r[1]+19,sel ? PG_C_WHITE : PG_C_BLUE,clip,surf);
    }
    int x=PG_COL_X,w=PG_COL_W;
    if(b->pg_panel){                                   /* clipboard, as Pads view's */
        static const char *const label[4]={"CUT","COPY","PSTE","CLR"};
        for(unsigned k=0;k<4u;k++){
            int by=166-(int)k*55;
            int lit=b->pg_btn==k+1u;                              /* blue while touched */
            pg_fill(x,by,w,PG_CELL_H,lit ? PG_C_BLUE : PG_C_PANEL,clip,surf);
            pg_text2c(label[k],x,w,by+19,PG_C_TEXT,clip,surf);
        }
        return;
    }
    pg_fill(x,PG_LB_Y,w,PG_LB_H,PG_C_DARK,clip,surf);
    pg_text2c("B",x,w,PG_LB_Y+3*PG_LB_H/4-8,PG_C_BLUE,clip,surf);
    pg_text2c("A",x,w,PG_LB_Y+PG_LB_H/4-8,PG_C_BLUE,clip,surf);
    pg_line(x,PG_LB_Y+PG_LB_H/2,x+w-1,PG_LB_Y+PG_LB_H/2,PG_C_PANEL,surf); /* the middle */
    unsigned pos=b->xf_pos>XF_MAX ? XF_MAX : b->xf_pos;
    pg_hlines(x,PG_LB_Y+(int)((XF_MAX-pos)*(PG_LB_H-4)/XF_MAX),w,4,PG_C_WHITE,surf);
    /* MIDI learn, the stock look (no messages, 2026-12-10): with learn
     * mode on, a 2 px teal outline (stock colour 26) round the bar, blue
     * while it waits for a control; a learned CC as channel:controller. */
    if(PC_SESSION[0x73b3]==1u){
        unsigned o=b->xf_learn ? PG_C_BLUE : PG_C_TEAL;
        pg_frame(x,PG_LB_Y,w,PG_LB_H,o,surf);
        pg_frame(x+1,PG_LB_Y+1,w-2,PG_LB_H-2,o,surf);
        if(b->xf_cc){
            char l[8];
            pc_num(pc_cat(pc_num(l,((b->xf_cc>>8)&0xfu)+1u),":"),b->xf_cc&0x7fu);
            pg_text(l,x+4,PG_LB_Y+PG_LB_H-13,w-6,PG_C_BLUE,clip,surf);
        }
    }
}
/* What the page shows, as one number: a change asks for a redraw. */
static uint32_t pg_signature(struct sc_bank *b) {
    uint32_t h=2166136261u;
    uint32_t v[]={b->xf_pos,b->xf_a,b->xf_b,b->used,b->pg_sel,b->pg_panel,b->pg_btn,b->xf_edit,
                  PC_SESSION[0x73b3],b->xf_learn,b->xf_cc};
    for(unsigned i=0;i<sizeof v/sizeof v[0];i++)h=(h^v[i])*16777619u;
    return h;
}
/* Collect (slot 0), each frame: ask for a draw when the state changed. */
static void pg_collect(uint8_t *view,uint8_t *flags) {
    struct sc_bank *b=sc_bank();
    (void)view;
    if(!b || !pc_scene_page_shown())return;
    uint32_t sig=pg_signature(b);
    if(sig!=b->pg_sig || b->pg_redraw){b->pg_sig=sig;b->pg_redraw=0;flags[0]=1;}
}
/* Draw (slot 1): the page's surface, clipped to the view, as Pads view. */
static void pg_draw_m(uint8_t *view,uint8_t *ctx) {
    struct sc_bank *b=sc_bank();
    if(!b || !ctx[0] || !pc_scene_page_shown())return;
    void *surf=*(void **)(ctx+4);
    int clip[4]={*(int *)(view+4),*(int *)(view+8),*(int *)(view+0xc),*(int *)(view+0x10)};
    if(clip[2]<=0 || clip[3]<=0)return;
    pg_fill(clip[0],clip[1],clip[2],clip[3],PG_C_BG,clip,surf);
    pg_draw_view(b,clip,surf);
}
/* Broadcast (slot 13), as Pads view's page: knob turns (event 0x32: knob at
 * +12, the turn an int32 at +16). */
static void pg_knob(int knob,int turn);
static void pg_broadcast(uint8_t *view,struct pc_event *e) {
    (void)view;
    if(e->id==0x32u && pc_scene_page_shown())pg_knob((int16_t)e->a,*(int32_t *)((uint8_t *)e+16));
}
/* Scenes page shown: our page is the one the screen root shows (root at app
 * +0x280, its shown page at +0x34). */
static int pc_scene_page_shown(void) {
    struct sc_bank *b=sc_bank();
    uint32_t app=PC_APP;
    return b && b->pg_view_ok && pc_ram(app,0x150cb0u) && *(uint32_t *)(app+0x2b4u)==(uint32_t)b->pg_view;
}
#define PC_ROOT (PC_APP+0x280u)
#define PC_SET_SCREEN ((void (*)(uint32_t,void *))0x08139bd5u) /* UIRoot::SetScreen */
/* The scenes page (2026-12-10: its own page, PROJ pressed again on the
 * project browser), built as Pads view's page: a view of ours added to the
 * screen root as every stock page (so a touch's drag and lift find it: facts,
 * Interface) and shown with UIRoot::SetScreen. The session state stays
 * PROJ's, as Pads view keeps Edit's. */
static void pg_open(void) {
    struct sc_bank *b=sc_bank();
    uint32_t app=PC_APP;
    if(!b || !pc_ram(app,0x150cb0u))return;
    if(!b->pg_view_ok){
        uint8_t *v=(uint8_t *)b->pg_view;
        ((void (*)(void *))0x0813a9d9u)(v); /* UIView constructor */
        const uint32_t *base=*(const uint32_t *const *)v;
        for(unsigned i=0;i<17u;i++)b->pg_vt[i]=i<14u ? base[i] : 0u;
        b->pg_vt[0]=(uint32_t)pg_collect;b->pg_vt[1]=(uint32_t)pg_draw_m;
        b->pg_vt[4]=(uint32_t)pg_press;b->pg_vt[5]=(uint32_t)pg_drag;
        b->pg_vt[6]=(uint32_t)pg_release;b->pg_vt[7]=(uint32_t)pg_accepts;
        b->pg_vt[13]=(uint32_t)pg_broadcast;
        *(uint32_t *)v=(uint32_t)b->pg_vt;
        int32_t *rect=(int32_t *)(v+4);
        rect[0]=0;rect[1]=0;rect[2]=320;rect[3]=220; /* the page, y up (as Pads view) */
        ((void (*)(void *,void *))0x0813aa15u)((void *)PC_ROOT,v); /* UIView::AddChild */
        b->pg_view_ok=1;
    }
    unsigned cur=sc_current();
    if(cur)b->pg_sel=cur;
    if(b->pg_sel<1u || b->pg_sel>SC_SCENES)b->pg_sel=1;
    b->pg_drag=0;b->pg_btn=0;b->pg_map=0;b->pg_redraw=1;
    for(unsigned i=0;i<4u;i++)b->pg_turn[i]=0;
    PC_SET_SCREEN(PC_ROOT,b->pg_view);
}
/* PROJ (Session::OnNodeEvent's SetTransportState(PROJ) call, 0x081241F4):
 * on the project browser, the scenes page; on the scenes page, the browser
 * again; from anywhere else, stock (the browser). Stock's second press did
 * nothing [measured: emulator, stock 1.5.2]. */
void pc_proj_button(void *session,unsigned state,unsigned a,unsigned c) {
    uint32_t app=PC_APP;
    uint8_t *browser=pc_app_view(0x28d60u,0x0814d1f4u);
    if(sc_bank() && browser && PC_PAGE==PC_PAGE_PROJ){
        uint32_t shown=*(uint32_t *)(app+0x2b4u);
        if(shown==(uint32_t)browser){pg_open();return;}
        if(pc_scene_page_shown()){PC_SET_SCREEN(PC_ROOT,browser);return;}
    }
    ((void (*)(void *,unsigned,unsigned,unsigned))0x08122b09u)(session,state,a,c);
}
/* Knob turn in steps, as Pads view: about 10 degrees a step (228 units),
 * and turning back counts in full from the first step. */
static int pg_steps(struct sc_bank *b,unsigned knob,int d) {
    int32_t *acc=&b->pg_turn[knob&3u];
    if((*acc<0 && d>0) || (*acc>0 && d<0))*acc=0;
    *acc+=d;
    int k=*acc/228;
    *acc-=k*228;
    return k;
}
/* Knobs on the scene page, as Pads view's grid (2 x 2 block: 0 top-left, 1
 * bottom-left, 2 top-right, 3 bottom-right): 0 steps through the pads in
 * order, 1 down a column then the next column (both wrap), 2 moves the fader
 * (clockwise up, towards B), 3 the right column: clockwise the clipboard,
 * counter-clockwise the fader bar; it stops at each end. */
static void pg_knob(int knob,int turn) {
    struct sc_bank *b=sc_bank();
    if(!b || knob<0 || knob>3)return;
    if(knob==2){
        int32_t *acc=&b->pg_turn[2];
        /* acc in thousandths of a knob unit, so no turn is lost to rounding */
        *acc+=turn*(int32_t)XF_MAX;
        int32_t steps=*acc/PG_FADER_TURN;
        if(!steps)return;
        *acc-=steps*PG_FADER_TURN;
        int32_t pos=(int32_t)b->xf_pos-steps;
        xf_set_pos(pos<0 ? 0u : pos>(int32_t)XF_MAX ? XF_MAX : (unsigned)pos);
        return;
    }
    int d=pg_steps(b,(unsigned)knob,turn);
    if(!d)return;
    unsigned sel=b->pg_sel>=1u && b->pg_sel<=SC_SCENES ? b->pg_sel-1u : 0u;
    if(knob==0)sel=(unsigned)(((int)sel+d%16+16)%16);
    else if(knob==1){
        unsigned k=(sel&3u)*4u+(3u-(sel>>2));   /* position in column order, top down */
        k=(unsigned)(((int)k+d%16+16)%16);
        sel=(3u-(k&3u))*4u+(k>>2);
    } else b->pg_panel=d>0 ? 1u : 0u;
    b->pg_sel=sel+1u;
    pg_dirty();
}
static int xf_item(struct sc_bank *b,unsigned cell,unsigned id) {
    for(unsigned j=0;j<b->n;j++)if(b->item[j].cell==cell && b->item[j].id==id)return (int)j;
    return -1;
}
/* Item j is locked in the scene being edited, a move made while the key is held included. */
static int xf_edit_holds(struct sc_bank *b,unsigned j) {
    int32_t live=sc_get(b->item[j].cell,b->item[j].id);
    int touched=b->xf_touch[j>>5]>>(j&31u)&1u;
    return touched || live!=xf_was(b,j) ? live!=b->base[j] : xf_locked(b,b->xf_edit,j);
}
/* Lock marks while A or B is held, in the stock MIDI-learn style (the owner
 * 2026-12-10). Every page that shows controls asks Session::GetMidiMapInfo
 * (0x08124344) per control when it loads (and some pages again after a
 * change): info[0] = learn on (teal outline), [1] = mapped (label at +4, 16
 * bytes, shown on the control), [2] = the current learn target. While a
 * scene key is held: a control a scene can hold gets the outline; one held
 * by the scene on A shows A, on B shows B, both AB (a move made while the key
 * is held counts at once). Otherwise stock answers unchanged. */
int pc_map_info(void *session,uint16_t *cell,unsigned id,uint8_t *info) {
    int r=((int (*)(void *,uint16_t *,unsigned,uint8_t *))0x08124345u)(session,cell,id,info);
    struct sc_bank *b=sc_bank();
    if(!b || !b->k_side || !b->k_active || !b->n)return r;
    int item=xf_item(b,*cell,id);
    info[1]=0;info[2]=0;
    if(item<0){info[0]=0;return r;}
    unsigned j=(unsigned)item;
    info[0]=1;
    int la=xf_locked(b,b->xf_a,j),lb=xf_locked(b,b->xf_b,j);
    if(b->xf_edit){
        int on=xf_edit_holds(b,j);
        if(b->k_side==1u)la=on; else lb=on;
    }
    char *t=(char *)info+4;
    if(lb)*t++='B'; /* B then A, as the keys sit on the unit (B left, A right; 2026-12-10) */
    if(la)*t++='A';
    *t=0;
    if(la || lb)info[1]=1;
    return r;
}
/* Channel columns (both MIXER pages, the Outputs page's master column) under
 * the marks. Stock's UIChannelColumn::SetSelected (0x0812de86) hides the
 * column's knob and on/off box in MIDI-learn mode, and a hidden knob ignores
 * turns (UIKnob::OnEncoder): with a scene key held the control did not move
 * and nothing was locked (the owner, unit, x11, 2026-12-15). While a key is held
 * both stay shown, under the outline. */
void pc_column_marks(uint8_t *column,const uint8_t *info) {
    ((void (*)(uint8_t *,const uint8_t *))0x0812de87u)(column,info);
    struct sc_bank *b=sc_bank();
    if(b && b->k_side && b->k_active){column[0x6c]=0;column[0x920]=0;}
}
/* After the marks the MIXER pages put the column's knob or on/off box in front
 * (UIChannelColumn::ShowKnob, 0x0812de66), and the one in front takes the
 * touches: a hold on a knob never reached its lock. With a key held the
 * outline goes in front of it (2026-12-16). */
void pc_column_front(uint8_t *column,int box) {
    ((void (*)(uint8_t *,int))0x0812de67u)(column,box);
    struct sc_bank *b=sc_bank();
    if(b && b->k_side && b->k_active)((void (*)(void *,void *))0x0813aa61u)(column,column+0xcc4u); /* UIView::BringToFront, the tap area */
}
/* A touch on an outlined control. The outline is stock's MIDI-learn touch
 * area, over the control: it asks to learn (0x13e) or, held 0.5 s, to remove
 * the control's MIDI mapping (0x13f). While a scene key is held neither is
 * meant: an on/off control is switched, as its button does, and so locked; a
 * touch on a knob chooses its group of four. Held 0.5 s, the control's lock in
 * the held key's scene is cleared (2026-12-16); with no lock there, the
 * hold is a touch. */
static void pc_refresh_page(void);
static int xf_unlock(struct sc_bank *b,unsigned cell,unsigned id) {
    int item=xf_item(b,cell,id);
    if(b->k_combo || !b->xf_edit || item<0 || !xf_edit_holds(b,(unsigned)item))return 0;
    unsigned e=b->xf_edit,n=1;
    int it[2]={item,-1};
    /* Quad locks Ping with it (pc_key_turned), so it clears Ping with it. */
    if(cell==0x14u && id==0x37u && (it[1]=xf_item(b,cell,0x36u))>=0)n=2;
    xf_change(b,e);                                    /* every other move made so far is taken in */
    for(unsigned i=0;i<n;i++){
        unsigned j=(unsigned)it[i];
        xf_set_lock(b,e,j,0);
        b->xf_touch[j>>5]&=~(1u<<(j&31u));             /* not a move any more: the next pass puts it where the fader does */
    }
    b->xf_skip=1;b->xf_dirty=1;b->k_cleared=1;
    pc_refresh_page();
    return 1;
}
static int pc_mark_touched(void *session,uint16_t *cell,unsigned id,int held) {
    struct sc_bank *b=sc_bank();
    if(!b || !b->k_side || !b->k_active)return 0;
    if(held && xf_unlock(b,*cell,id))return 1;
    const uint8_t *d=XF_DEFS;
    if(!b->k_combo && sc_allowed(*cell,id) && pc_ram((uint32_t)d,(id+1u)*28u) && *(const uint16_t *)(d+id*28u)==id && d[id*28u+2u]==4u)
        pc_knob(session,cell,id,!sc_get(*cell,id),0);
    else{
        /* A knob: the touch chooses the four knobs the encoders turn, as with no
         * key held (stock UIKnob: a tap gives its page child event 0x16a). */
        uint32_t page=*(uint32_t *)(PC_APP+0x2b4u);
        uint32_t ev[6]={0x16au,0x08148d20u,*cell,id,0,0};
        if(PC_PAGE==2u || PC_PAGE==3u){ev[0]=3u;ev[3]=0;} /* MIXER: a tap on a column's knob selects the channel (UIChannelColumn, event 3) */
        if(pc_ram(page,64u))(*(unsigned (**)(uint32_t,void *))(*(uint32_t *)page+48u))(page,ev);
    }
    return 1;
}
void pc_learn_touch(void *session,uint16_t *cell,unsigned id) {
    if(!pc_mark_touched(session,cell,id,0))((void (*)(void *,uint16_t *,unsigned))0x0812458du)(session,cell,id);
}
void pc_unlearn_touch(void *session,uint16_t *cell,unsigned id) {
    if(!pc_mark_touched(session,cell,id,1))((void (*)(void *,uint16_t *,unsigned))0x081243e1u)(session,cell,id);
}
/* TRACK page, eighth knob: the page asks for OUT3 (0x15f), but the knob there is Gate (gate_track_bind). */
int pc_map_info_gate(void *session,uint16_t *cell,unsigned id,uint8_t *info) {
    (void)id;return pc_map_info(session,cell,0x1aeu,info);
}
/* The page shown loads its controls again, so its marks follow the key:
 * broadcast 0x67, on which stock pages reload every control (the main page
 * its columns, the mixer at its next draw) [read: UIMainPage::OnBroadcast,
 * UIMixerPage::OnBroadcast]. Re-showing the page did not reload them
 * [measured: emulator, x8]. */
static void pc_refresh_page(void) {pc_post_ui(0x67u,0);}
/* ------------------------------------------------------- A and B: scene keys
 * (2026-12-10, the Octatrack workflow.) A press of A (code 0x0C) or B
 * (0x07) is held back: while the key is down, a control turned or touched on
 * any page is locked into that side's scene (a blank scene on the first empty
 * pad when the side has none); you hear the turn, and on release the control
 * goes to where the fader puts it. Released with nothing turned, the key does
 * its stock job then (a tap, about 0.1 s later than stock). Stock B held
 * (code 0x08) sleeps the unit: only with A held too. Neither key sends a
 * release event [read: the button table], so the main loop watches the level.
 * ui_event_drain's two calls (node event 0x08126E0A, transport command
 * 0x08126E12) come here first, then to Pads view's hooks. */
#define PC_KEY_A 0x0cu
#define PC_KEY_B 0x07u
#define PC_KEY_BHOLD 0x08u
void pads_node_event(void *session,uint16_t *ev);
void pads_transport_cmd(void *session,uint16_t *ev);
static int pc_btn_of(unsigned code) {
    for(unsigned k=0;k<13u;k++)if(PC_BTN_PRESS(k)==code)return (int)k;
    return -1;
}
static int pc_btn_down(int k) { /* level against the idle level of the eight page keys */
    if(k<0 || k>12)return 0;
    unsigned ones=0;
    for(unsigned i=0;i<8u;i++)ones+=PC_BTN(i)!=0;
    unsigned idle=ones>=4u;
    return (PC_BTN((unsigned)k)!=0)!=idle;
}
static void pc_key_start(struct sc_bank *b,unsigned side) {
    b->k_active=1;
    unsigned n=side==1u ? b->xf_a : b->xf_b;
    b->k_new=0;
    if(!n){
        for(unsigned k=0;k<SC_SCENES;k++)if(!(b->used>>k&1u)){n=k+1u;break;}
        b->k_new=n;
    }
    if(n)xf_edit_start(b,n);
    pc_refresh_page();
}
static void pc_key_end(struct sc_bank *b) {
    unsigned side=b->k_side,was=b->k_active;
    if(b->k_new && b->k_turned && !b->k_combo && sc_used(b->k_new)){xf_assign(side==1u ? 0u : 1u,b->k_new);*sc_field(F_AUTOSAVE)=1;}
    xf_edit_stop(b);
    b->k_side=0;b->k_new=0;b->k_active=0;
    if(was)pc_refresh_page();
}
void pc_key_event(void *session,uint16_t *ev) {
    struct sc_bank *b=sc_bank();
    unsigned code=ev[0];
    if(b && (code==PC_KEY_A || code==PC_KEY_B)){
        b->k_skip=code;
        if(b->k_side){                               /* the other key too: no taps, no locks */
            b->k_combo=1;
            for(unsigned w=0;w<SC_LOCK_WORDS;w++)b->xf_touch[w]=0; /* turns so far are normal-value changes */
            return;
        }
        b->k_side=code==PC_KEY_A ? 1u : 2u;
        b->k_btn=(uint32_t)pc_btn_of(code);
        b->k_turned=0;b->k_combo=0;b->k_active=0;b->k_t0=PC_UI_NOW;
        const uint32_t *w=(const uint32_t *)ev;
        for(unsigned i=0;i<6u;i++)b->k_ev[i]=w[i];
        return;                                      /* scene mode only after 1 s held, or at a turn */
    }
    if(b && code==PC_KEY_BHOLD){
        if(pc_btn_down(pc_btn_of(PC_KEY_A)) && pc_btn_down(pc_btn_of(PC_KEY_B)))b->k_combo=1; /* A and B held: sleep */
        else{b->k_skip=code;return;}
    }
    pads_node_event(session,ev);
}
void pc_transport_cmd(void *session,uint16_t *ev) {
    struct sc_bank *b=sc_bank();
    if(b && b->k_skip && ev[0]==b->k_skip){b->k_skip=0;return;}
    pads_transport_cmd(session,ev);
}
/* A control changed while a scene key is held: no tap, and the control is
 * marked moved at once, so its final value decides lock or unlock even when
 * it ends where it started (turned back to its normal value). */
static void pc_key_turned(unsigned cell,unsigned id) {
    struct sc_bank *b=sc_bank();
    if(!b || !b->k_side || b->k_combo)return;
    b->k_turned=1;
    if(!b->k_active)pc_key_start(b,b->k_side);     /* a turn before the 1 s: scene mode at once (before the value moves) */
    if(!b->xf_edit)return;
    for(unsigned j=0;j<b->n;j++)
        if(b->item[j].cell==cell && b->item[j].id==id){b->xf_touch[j>>5]|=1u<<(j&31u);break;}
    /* Stock turns the delay's Ping on with Quad (set_param_ui, cell 0x14): part of the same turn, so it is locked with
     * it and its normal value stays (2026-12-15). */
    if(cell==0x14u && id==0x37u)pc_key_turned(cell,0x36u);
}
/* Main loop: the held key let go. */
#define PC_KEY_HOLD_MS 1000u /* held this long: scene mode (2026-12-10) */
static void pc_key_poll(void) {
    struct sc_bank *b=sc_bank();
    if(!b || !b->k_side)return;
    if(pc_btn_down((int)b->k_btn)){
        if(!b->k_active && !b->k_combo && PC_UI_NOW-b->k_t0>=PC_KEY_HOLD_MS)pc_key_start(b,b->k_side);
        return;
    }
    int tap=!b->k_active && !b->k_turned && !b->k_combo; /* under 1 s, nothing turned: a tap */
    pc_key_end(b);
    if(tap){                                         /* the key's stock job, as a tap */
        uint32_t ev[6] __attribute__((aligned(4)));
        for(unsigned i=0;i<6u;i++)ev[i]=b->k_ev[i];
        if((ev[0]&0xffffu)==PC_KEY_A && pc_midi_row_on()){pc_open_midi();return;} /* A opens MIDI Settings as B does (stock A does nothing on Tools; 2026-12-16) */
        pads_node_event(PC_SESSION,(uint16_t *)ev);
        pads_transport_cmd(PC_SESSION,(uint16_t *)ev);
    }
}
static void *x_el(void *node) {return node ? (*(void *(**)(void *))*(void **)node)(node) : 0;}
static void x_setint(void *el,const char *name,int v) {void *a=X_ATTR(el,name);if(a)X_SETINT(a,v);}
static int x_getint(void *el,const char *name,int *v) {void *a=X_FIND(el,name);return a && X_QUERY(a,v)==0;}
static void sc_header(struct sc_table *h,unsigned cell,struct sc_entry *data,unsigned m) {
    h->vtable=*(const uint32_t *)sc_table(cell);h->data=data;h->type=SC_NO_TYPE;h->pad=0;
    h->count=(uint16_t)m;h->cap=(uint16_t)m;h->pad2=0;
}
/* Cells of scene k (only the items it locks), or with k = SC_SCENES the normal
 * values that differ from the live ones. */
static void sc_write_cells(struct sc_bank *b,void *doc,void *parent,unsigned k) {
    for(unsigned j=0;j<b->n;){
        unsigned cell=b->item[j].cell,m=0;
        while(j<b->n && b->item[j].cell==cell && m<SC_CELL_MAX){
            int keep;int32_t v;
            if(k<SC_SCENES){keep=xf_locked(b,k+1u,j);v=b->value[k][j];}
            else{v=b->base[j];keep=v!=sc_get(cell,b->item[j].id);}
            if(keep){b->scratch[m].id=b->item[j].id;b->scratch[m].pad=0;b->scratch[m].value=v;m++;}
            j++;
        }
        if(!m)continue;
        void *el=x_el(X_INSERT(parent,X_NEW(doc,"cell")));
        if(!el)continue;
        x_setint(el,"row",(int)cell);
        struct sc_table h;
        sc_header(&h,cell,b->scratch,m);
        X_TABLE_WRITE(doc,el,&h);
    }
}
/* <padmidi p1..p16 l1..l16>: the learned sources of the pads and their levels. */
static const char *ml_name(char *t,unsigned i) {t[0]=i<16u ? 'p' : 'l';pc_num(t+1,(i&15u)+1u);return t;}
static void ml_write(struct sc_bank *b,void *session,void *doc) {
    uint32_t any=0;char t[6];
    for(unsigned i=0;i<32u;i++)any|=b->ml_key[i];
    void *el=any ? x_el(X_INSERT(session,X_NEW(doc,"padmidi"))) : 0;
    if(el)for(unsigned i=0;i<32u;i++)if(b->ml_key[i])x_setint(el,ml_name(t,i),(int)(b->ml_key[i]&0x1fffu));
}
/* Project writer 0x0812169a: InsertEndChild(session, <cvmap>) with r6 = the
 * document. Append <scenes current=..><scene n=..><cell row=..><params ../>. */
void *sc_write(void *session,void *child,void *doc) {
    void *r=X_INSERT(session,child);
    struct sc_bank *b=sc_bank();
    if(b)ml_write(b,session,doc);
    if(!b || !b->n || (!b->used && !b->xf_cc))return r; /* review scenes M7: the fader CC alone is kept */
    void *scenes=x_el(X_INSERT(session,X_NEW(doc,"scenes")));
    if(!scenes)return r;
    x_setint(scenes,"current",(int)b->current);
    x_setint(scenes,"a",(int)b->xf_a);
    x_setint(scenes,"b",(int)b->xf_b);
    x_setint(scenes,"xfader",(int)b->xf_pos);
    if(b->xf_cc)x_setint(scenes,"xfcc",(int)(b->xf_cc&0xfffu));
    for(unsigned k=0;k<SC_SCENES;k++){
        if(!(b->used>>k&1u))continue;
        void *scene=x_el(X_INSERT(scenes,X_NEW(doc,"scene")));
        if(!scene)continue;
        x_setint(scene,"n",(int)k+1);
        sc_write_cells(b,doc,scene,k);
    }
    /* The normal values that differ from the saved sound (what a locked item
     * returns to), as one more set of cells. */
    void *home=x_el(X_INSERT(scenes,X_NEW(doc,"home")));
    if(home)sc_write_cells(b,doc,home,SC_SCENES);
    return r;
}
__attribute__((naked)) void sc_write_hook(void) {
    __asm volatile("mov r2,r6\nb.w sc_write\n");
}
/* Read the cells under parent into scene k: an item present in the file is
 * locked at its value (files from before locks hold every item, so every item
 * is locked). k = SC_SCENES: normal values. */
#define SC_ABSENT ((int32_t)0x80000000)
static void sc_read_cells(struct sc_bank *b,void *parent,unsigned k) {
    for(void *el=X_FIRST(parent,"cell");el;el=X_NEXT(el,"cell")){
        int row=-1;
        if(!x_getint(el,"row",&row) || !sc_table((unsigned)row))continue;
        unsigned m=0;
        for(unsigned j=0;j<b->n && m<SC_CELL_MAX;j++)
            if(b->item[j].cell==(unsigned)row){
                b->scratch[m].id=b->item[j].id;b->scratch[m].pad=0;b->scratch[m].value=SC_ABSENT;
                b->index[m++]=(uint16_t)j;
            }
        if(!m)continue;
        struct sc_table h;
        sc_header(&h,(unsigned)row,b->scratch,m);
        X_TABLE_READ(el,&h);
        for(unsigned i=0;i<m;i++){
            int32_t v=b->scratch[i].value;
            if(v==SC_ABSENT)continue;
            unsigned j=b->index[i];
            if(k<SC_SCENES){b->value[k][j]=v;xf_set_lock(b,k+1u,j,1);}
            else b->base[j]=v;
        }
    }
}
/* Project reader 0x08121a12: every exit frees the document here. Rebuild the
 * template from the freshly loaded tables, then read <scenes> (values missing
 * from the file keep the project's own values). */
void sc_read(void *doc) {
    struct sc_bank *b=sc_bank();
    if(b){
        b->recall=0;b->cursor=0;b->used=0;b->current=0;
        xf_reset(b);
        b->xf_cc=0;b->xf_cc_in=0;b->xf_learn=0;b->pg_clip=0;
        sc_template(b);
        /* Normal values: the loaded sound, then <home> where it differs. */
        for(unsigned j=0;j<b->n;j++)b->base[j]=sc_get(b->item[j].cell,b->item[j].id);
        void *e=X_FIRST(doc,"document");
        if(e)e=X_FIRST(e,"session");
        ml_clear(b);
        void *pm=e ? X_FIRST(e,"padmidi") : 0;
        if(pm)for(unsigned i=0;i<32u;i++){
            char t[6];int k=0;
            if(x_getint(pm,ml_name(t,i),&k) && k>=0 && k<=0x1f7f && !(k&0x80) && (i<16u || !(k&0x1000)))b->ml_key[i]=0x10000u|(unsigned)k;
        }
        void *scenes=e ? X_FIRST(e,"scenes") : 0;
        void *home=scenes ? X_FIRST(scenes,"home") : 0;
        if(home)sc_read_cells(b,home,SC_SCENES);
        for(void *scene=scenes ? X_FIRST(scenes,"scene") : 0;scene;scene=X_NEXT(scene,"scene")){
            int n=0;
            if(!x_getint(scene,"n",&n) || n<1 || n>(int)SC_SCENES)continue;
            unsigned k=(unsigned)n-1u;
            sc_read_cells(b,scene,k);
            b->used|=1u<<k;
        }
        int cur=0;
        if(scenes && x_getint(scenes,"current",&cur) && cur>=1 && cur<=(int)SC_SCENES && (b->used>>(cur-1)&1u))
            b->current=(unsigned)cur;
        int v=0;
        if(scenes && x_getint(scenes,"a",&v) && v>=1 && v<=(int)SC_SCENES && (b->used>>(v-1)&1u))b->xf_a=(unsigned)v;
        if(scenes && x_getint(scenes,"b",&v) && v>=1 && v<=(int)SC_SCENES && (b->used>>(v-1)&1u))b->xf_b=(unsigned)v;
        if(scenes && x_getint(scenes,"xfader",&v) && v>=0 && v<=(int)XF_MAX)b->xf_pos=(unsigned)v;
        if(scenes && x_getint(scenes,"xfcc",&v) && v>=0 && v<=0xf7f)b->xf_cc=0x10000u|(unsigned)v;
        xf_state(b,b->xf_last); /* the loaded sound is what the loaded state gives */
    }
    X_DOC_FREE(doc);
}

/* m2: USB MIDI feedback (../EXPLORATION.md). After a project load completes,
 * when a controller is plugged in and after a scene recall, every CC item of
 * the project's MIDI map is sent to the USB controller with the current value
 * of its parameter, so the controller shows what the bluebox has.
 * Transport: the stock USB-host MIDI class opens an OUT pipe and its SOF
 * handler (0x08105cf0) sends MidiPort's TX slots (+0x6180), filled from the
 * USB-out ring (+0x5070) by the flush at the end of the TIM4 MIDI pump; stock
 * never writes that ring. Main loop = only producer, TIM4 IRQ = consumer.
 * m9: the m2 Launchpad Pro MK3 profile (DAW Fader layout, values on cable 2)
 * is gone; every device gets the same dump on cable 0.
 * m3: the same dump on the DIN outputs (m8: MIDI page "Map CC Sync"), and the
 * "DIN Out" thru modes (mo_next). */
#define MO_PORT ((uint8_t *)0x30002c58u)
#define MO_RING (MO_PORT+0x5070u) /* 256 MidiMsg {status,d1,d2,cable,length} */
#define MO_RING_R (*(volatile uint32_t *)(MO_PORT+0x5570u))
#define MO_RING_W (*(volatile uint32_t *)(MO_PORT+0x5574u))
#define MO_SLOT_R (*(volatile uint32_t *)(MO_PORT+0x6d88u))
#define MO_SLOT_W (*(volatile uint32_t *)(MO_PORT+0x6d8cu))
/* USBH MIDI class (flash 0x0814d9b0, .data copy at 0x300000a0): pData = the
 * handle 0x3000a8f0 from Init until DeInit. Handle +3 OUT endpoint, +0x18 tx
 * state (0 idle). phost 0x3000a084: device descriptor at +0x326. */
#define MO_CLASS_DATA (*(volatile uint32_t *)0x300000bcu)
#define MO_HANDLE ((volatile uint8_t *)0x3000a8f0u)
/* Project MIDI map (SessionMgr+0x5ef8): {items, count}, 20-byte items. */
struct mo_item {uint16_t chan,msg,ctrl,param,cell,pad;int32_t range,offset;};
struct mo_map {struct mo_item *items;uint32_t count;};
#define MO_MAP ((volatile struct mo_map *)0x3001d690u)
#define MO_DEFS (*(uint8_t *volatile *)0x3001eef8u) /* parameter definitions, 28 bytes per id */
#define MO_LAST_ID 0x292u
#define MO_SETTLE_MS 500u
#define MO_TOAST_MS 3000u
#define MO_STUCK_MS 1000u
#define MO_BATCH 48u /* messages per TX slot (0x300 bytes = 192 packets max) */
#define MO_RAW 0x80u /* MidiMsg byte 3: raw USB packet, CIN 4 + bits 4-5 (unused since m9) */
enum {MO_STUCK=3,MO_DIN_STUCK=5}; /* toast codes (1, 2, 4 retired in m8) */
static int mo_attached(void) {return MO_CLASS_DATA==(uint32_t)MO_HANDLE;}
static unsigned mo_out_ep(void) {return mo_attached() ? MO_HANDLE[3]&0x0fu : 0u;}
/* Stock converter (0x08103c82) builds USB-MIDI packets for Note On/Off and
 * F8/FA/FC only; at its type check (0x08103d26) every channel message now gets
 * CIN = status >> 4, system realtime keeps the stock test, and MO_RAW messages
 * (ours: SysEx) give their own CIN. The cable number is MidiMsg byte 3 bits
 * 0-3 (unused by stock, zero in stock messages), from the message copy at r4. */
__attribute__((naked)) void mo_convert(void) {
    __asm volatile(
    "ldrb r2,[r4,#3]\n"
    "tst r2,#0x80\n"
    "beq 0f\n"
    "ubfx r3,r2,#4,#2\n"
    "adds r3,#4\n"
    "b 3f\n"
    "0: cmp r0,#0x80\n"
    "blo 1f\n"
    "cmp r0,#0xf0\n"
    "bhs 2f\n"
    "lsrs r3,r0,#4\n"
    "b 3f\n"
    "2: adds r0,#8\n"
    "uxtb r0,r0\n"
    "cmp r0,#4\n"
    "bhi 1f\n"
    "movs r3,#0x15\n"
    "lsrs r3,r3,r0\n"
    "tst r3,#1\n"
    "beq 1f\n"
    "movs r3,#15\n"
    "3: ldrb r2,[r4,#3]\n"
    "and r2,r2,#15\n"
    "orr r3,r3,r2,lsl #4\n"
    "b.w 0x08103ca0\n"
    "1: b.w 0x08103cd6\n");
}
/* Nothing is written while a batch is still in the ring, a TX slot or the USB
 * transfer: the SOF handler can replace a slot that is still waiting, so one
 * batch at a time. */
static int mo_idle(void) {
    return MO_RING_R==MO_RING_W && MO_SLOT_R==MO_SLOT_W && MO_HANDLE[0x18]==0u;
}
struct mo_batch {uint8_t m[MO_BATCH][4];unsigned n;};
static void mo_add(struct mo_batch *q,unsigned a,unsigned b,unsigned c,unsigned cable) {
    if(q->n>=MO_BATCH)return;
    uint8_t *m=q->m[q->n++];
    m[0]=(uint8_t)a;m[1]=(uint8_t)b;m[2]=(uint8_t)c;m[3]=(uint8_t)cable;
}
/* One batch with IRQs masked, so the next TIM4 flush puts it in one TX slot. */
static void mo_push(const struct mo_batch *q) {
    uint32_t primask;
    __asm volatile("mrs %0,primask\ncpsid i":"=r"(primask)::"memory");
    uint32_t w=MO_RING_W,room=256u-(w-MO_RING_R);
    unsigned n=q->n<room ? q->n : room;
    for(unsigned i=0;i<n;i++){
        uint8_t *e=MO_RING+((w+i)&0xffu)*5u;
        e[0]=q->m[i][0];e[1]=q->m[i][1];e[2]=q->m[i][2];e[3]=q->m[i][3];e[4]=3;
    }
    __asm volatile("dmb":::"memory");
    MO_RING_W=w+n;
    __asm volatile("msr primask,%0"::"r"(primask):"memory");
}
/* The M7 maps CC -> value as round(min + (max-min)*cc/127) with the
 * parameter's definition range (0x0804f482; enums 0..count-1, 0x08055754);
 * this is the inverse. Toggles (0..1) give 0 / 127. */
static int mo_cc(const struct mo_item *it,unsigned *cc,unsigned *range) { /* range: its values, highest less lowest */
    if(it->msg!=0xb0u || it->chan>15u || it->ctrl>127u || it->param>MO_LAST_ID)return 0;
    uint8_t *t=sc_table(it->cell),*defs=MO_DEFS;
    if(!t || !pc_ram((uint32_t)defs,(MO_LAST_ID+1u)*28u))return 0;
    const uint8_t *d=defs+it->param*28u;
    if(!*(const uint16_t *)d)return 0;
    int lo=*(const int32_t *)(d+0x10),hi=d[2]==5u || d[2]==6u ? *(const int32_t *)(d+0x0c)-1 : *(const int32_t *)(d+0x14);
    if(hi<=lo)return 0;
    int v=fw_get(t,it->param);
    if(v<lo)v=lo;
    if(v>hi)v=hi;
    *cc=(unsigned)((float)(v-lo)*127.0f/(float)(hi-lo)+0.5f);
    *range=(unsigned)hi-(unsigned)lo;
    return 1;
}
static void mo_request(uint32_t now,uint32_t delay,unsigned to) {
    struct sc_bank *b=sc_bank();
    if(b){b->mo_pending|=to;b->mo_at=now+delay;}
}
static void mo_toast(unsigned n) {
    uint32_t *u=sc_field(F_TOAST_UNTIL);
    pc_toast(T_MOUT,n);
    if(u)*u=PC_UI_NOW+MO_TOAST_MS;
}
/* m3: DIN out. MidiPort has two serial outputs (USART6 / USART2, 31250 baud),
 * each a queue of 4 slots x 0x804 bytes (256 MidiMsg + count at +0x500); the
 * writer appends to slot w (+0x2010), the TIM4 flush closes that slot and starts
 * sending slot r (+0x2014). Stock (M7 notes, clock out) sends to both. Neither
 * index has a full check, so we only write while at most 2 slots wait. */
#define MO_SERIAL(i) (MO_PORT+0x630u+(i)*0x2018u)
#define MO_SERIAL_ADD ((void (*)(void *,const void *))0x08104569u)
#define MO_DIN_BATCH 16u /* 48 bytes, about 15 ms on the wire */
static uint32_t mo_q_w(const uint8_t *q) {return *(volatile const uint32_t *)(q+0x2010u);}
static uint32_t mo_q_r(const uint8_t *q) {return *(volatile const uint32_t *)(q+0x2014u);}
static uint32_t mo_q_open(const uint8_t *q) {return *(volatile const uint32_t *)(q+(mo_q_w(q)&3u)*0x804u+0x500u);}
static int mo_q_room(const uint8_t *q,unsigned n) {return mo_q_w(q)-mo_q_r(q)<=2u && mo_q_open(q)+n<=200u;}
static int mo_din_idle(void) {
    for(unsigned i=0;i<2u;i++){const uint8_t *q=MO_SERIAL(i);if(mo_q_w(q)!=mo_q_r(q) || mo_q_open(q))return 0;}
    return 1;
}
static void mo_din_push(const struct mo_batch *d) {
    uint32_t primask;
    __asm volatile("mrs %0,primask\ncpsid i":"=r"(primask)::"memory");
    for(unsigned i=0;i<2u;i++){
        uint8_t *q=MO_SERIAL(i);
        if(!mo_q_room(q,d->n))continue;
        for(unsigned k=0;k<d->n;k++){
            uint8_t m[5]={d->m[k][0],d->m[k][1],d->m[k][2],0,3};
            MO_SERIAL_ADD(q,m);
        }
    }
    __asm volatile("msr primask,%0"::"r"(primask):"memory");
}
/* DIN Out thru. Replaces the stock input merger 0x08103d4a (called by the TIM4
 * MIDI poll at 0x081034a8 / 0x08103522) with the same sources in the same
 * order: serial parsers +0x000 / +0x210 (src 0), parser +0x420 (src 1, not fed
 * by stock), USB host ring +0x4660 and M7 ring +0x4b68 (USB from the computer)
 * (src 1). Each message it returns is also queued on both serial outputs:
 * USB Thru for the two USB rings, All Thru for every source, except clock,
 * start/continue/stop and song position. Runs in the IRQ:
 * the scene pointer is read without touching RCC/PWR (sc_bank does). */
#define MO_PARSE ((int (*)(void *,uint8_t *))0x08103387u)
#define MO_BUMP ((void (*)(volatile uint32_t *))0x08100b19u)
static int mo_take(uint8_t *ring,volatile uint32_t *idx,uint8_t *msg) {
    if(idx[0]==idx[1])return 0;
    const uint8_t *e=ring+(idx[0]&0xffu)*5u;
    for(unsigned i=0;i<5u;i++)msg[i]=e[i];
    MO_BUMP(idx);
    return 1;
}
static int mo_clock(unsigned status) {return status==0xf2u || status==0xf8u || (status>=0xfau && status<=0xfcu);}
/* Fader CC, in the IRQ: the first CC after the bar was touched in learn
 * mode becomes the fader's; afterwards that CC's value is handed to the main
 * loop (xf_cc_main). */
static void xf_cc_irq(struct sc_bank *b,const uint8_t *msg) {
    uint32_t key=0x10000u|(uint32_t)(msg[0]&0x0fu)<<8|(msg[1]&0x7fu);
    if(b->xf_learn==1u){b->xf_cc=key;b->xf_learn=2u;}
    if(key==b->xf_cc)b->xf_cc_in=0x100u|(msg[2]&0x7fu);
}
static struct sc_bank *mo_irq_bank(void) {
    volatile struct sc_ptr *p=SC_PTR;
    struct sc_bank *b=p->magic==SC_MAGIC ? p->bank : 0;
    return b && pc_ram((uint32_t)b,sizeof *b) && b->magic==SC_MAGIC ? b : 0;
}
static void mo_thru(struct sc_bank *b,const uint8_t *msg,int usb) {
    unsigned mode=b->mo_din,len=msg[4];
    if(!(mode==2u || (mode==1u && usb)) || !len || len>3u)return;
    /* m4: clock and transport stay the bluebox's own, never thru'd. */
    if(mo_clock(msg[0]))return;
    for(unsigned i=0;i<2u;i++){uint8_t *q=MO_SERIAL(i);if(mo_q_room(q,1))MO_SERIAL_ADD(q,msg);}
}
/* m5: stock follows clock from every input at once, so two clocked inputs (the
 * OXI on MIDI in and a Launchpad on USB, both at 120) double the tempo. One
 * input owns clock and transport: MIDI in before the computer (USB device)
 * before the USB host port, or with Clock Src USB (m6) the computer, the USB
 * host port, then MIDI in. A higher one takes over at once, a lower one only
 * after the owner has been silent for MO_CLK_MS; the others' clock and
 * transport are dropped. */
#define MO_CLK_MS 300u
static unsigned mo_clk_rank(const struct sc_bank *b,unsigned from) {
    if(b->mo_clk_usb)return from==4u ? 1u : from==3u ? 2u : 3u;
    return from<=2u ? 1u : from==4u ? 2u : 3u;
}
static int mo_clock_ok(struct sc_bank *b,unsigned from) {
    uint32_t now=PC_UI_NOW;
    unsigned rank=mo_clk_rank(b,from);
    if(!b->mo_clk_src || now-b->mo_clk_at>MO_CLK_MS || rank<b->mo_clk_src)b->mo_clk_src=rank;
    if(b->mo_clk_src!=rank)return 0;
    b->mo_clk_at=now;
    return 1;
}
/* ------------------------------------------------ MIDI control of Pads view
 * (2026-12-16; notes as the blackbox, manual 3.0 pp. 96-105.) In the
 * IRQ: a learned source plays its pad (a controller from 64 up is a press) or
 * sets its level; on the Pads Ch channel notes 36-51 play pads 1-16, 100 and
 * 101 select the pad before and after, 102 plays the selected one, and with
 * Pad Record on 68-83 record, 84-99 clear, 103 and 104 the selected pad. A
 * note learned by anything is that control's alone. Learn mode stops them, as
 * it stops stock's mapped controls. The main loop acts on them (ml_main).
 * Queue entry: 0x8000 | press<<8 | what: 0-15 a pad, 68-104 a channel note.
 * A press is remembered with its source (ml_held), and that source's release
 * always ends it, whatever was set or learned since (review 2026-12-16 I1: a
 * Gate pad stayed on). */
static void ml_put(struct sc_bank *b,unsigned what,unsigned press) {
    if(b->ml_w-b->ml_r>=64u)return;
    b->ml_q[b->ml_w&63u]=(uint16_t)(0x8000u|press<<8|what);
    __asm volatile("dmb":::"memory");
    b->ml_w++;
}
static void ml_press_pad(struct sc_bank *b,unsigned slot,uint32_t key) {b->ml_held[slot]=key;ml_put(b,slot<16u ? slot : 102u,1);}
/* Pickup (the MIDI Pickup setting): a controller moves its control only after
 * it has reached or passed the control's value; it lets go when something else
 * moved the control. cur and v are 0-127. The control follows a message a few
 *  ms later, so while messages keep coming (PK_HOLD_MS) it is not compared.
 * tol: how far apart a message and the value it set can be, 1 or, for a
 * control with few values, half a step (review 2026-12-16 M3). */
#define PK_HOLD_MS 600u /* of PC_UI_NOW: about 0.3 s on the unit, whose count runs at twice the rate */
static int ml_pickup(struct sc_bank *b,unsigned slot,uint32_t key,unsigned cur,unsigned v,int tol) {
    struct ml_pk *p=&b->ml_pk[slot];
    uint32_t now=PC_UI_NOW;
    if(p->key!=key){p->key=key;p->seen=0;p->on=0;}
    int d=(int)cur-(int)p->sent;
    if(!(p->on && (now-p->at<PK_HOLD_MS || (d>=-tol && d<=tol)))){
        d=(int)v-(int)cur;
        p->on=(d>=-tol-1 && d<=tol+1) || (p->seen && ((p->last<cur && v>cur) || (p->last>cur && v<cur)));
    }
    p->last=(uint8_t)v;p->seen=1;
    if(p->on){p->sent=(uint8_t)v;p->at=now;}
    return p->on;
}
#define ML_LO (-600) /* a pad's level, tenths of a dB (pads_m4.c LV_MIN, LV_MAX) */
#define ML_HI 60
static unsigned ml_level_cc(unsigned i) {return (unsigned)(((pads_remote(PR_LEVELOF,i,0)-ML_LO)*127+(ML_HI-ML_LO)/2)/(ML_HI-ML_LO));}
static unsigned xf_pos_cc(const struct sc_bank *b) {return (b->xf_pos*127u+XF_MAX/2u)/XF_MAX;}
/* Stock map entry of this source, or -1. */
static int ml_stock(uint32_t key) {
    volatile struct mo_map *map=MO_MAP;
    const struct mo_item *it=map->items;
    unsigned n=map->count,msg=key&0x1000u ? 0x90u : 0xb0u;
    if(n>128u || !pc_ram((uint32_t)it,128u*sizeof *it))return -1;
    for(unsigned i=0;i<n;i++)if(it[i].msg==msg && it[i].chan==((key>>8)&15u) && it[i].ctrl==(key&127u))return (int)i;
    return -1;
}
/* 0: the message must not reach the engine. */
static int ml_irq(struct sc_bank *b,const uint8_t *msg) {
    unsigned st=msg[0]&0xf0u,v=msg[2]&127u,note=st==0x90u || st==0x80u;
    if(!note && st!=0xb0u)return 1;
    uint32_t key=0x10000u|(note ? 0x1000u : 0u)|(uint32_t)(msg[0]&15u)<<8|(msg[1]&127u);
    int press=note ? st==0x90u && v : v>=64u;
    if(!press)for(unsigned i=0;i<17u;i++)if(b->ml_held[i]==key){b->ml_held[i]=0;ml_put(b,i<16u ? i : 102u,0);}
    if(b->ml_arm){                                     /* a pad waits: a note on or a controller; a level: a controller */
        if(!b->ml_got && (st==0xb0u || (st==0x90u && v && b->ml_arm<=16u)))b->ml_got=key;
        return 1;
    }
    if(!note){
        if(b->xf_learn==1u || key==b->xf_cc){
            if(b->xf_learn!=1u && b->ml_pick && !ml_pickup(b,128u,key,xf_pos_cc(b),v,1))return 1;
            if(b->xf_learn==1u){struct ml_pk *p=&b->ml_pk[128];p->key=key;p->last=p->sent=(uint8_t)v;p->seen=1;p->on=1;p->at=PC_UI_NOW;} /* learning it moves the fader: held */
            xf_cc_irq(b,msg);
            return 1;
        }
    }
    if(PC_LEARN_ON)return 1;
    for(unsigned i=0;i<32u;i++){
        if(b->ml_key[i]!=key)continue;
        if(i>=16u){if(!b->ml_pick || ml_pickup(b,113u+i,key,ml_level_cc(i-16u),v,1))b->ml_lev[i-16u]=0x100u|v;}
        else if(press && (note || b->ml_held[i]!=key))ml_press_pad(b,i,key); /* a controller presses once, until it is under 64 */
        return 1;
    }
    if(note){
        unsigned n=msg[1]&127u;
        if((b->ml_ch==0u || b->ml_ch==(key>>8&15u)+2u) && ((n>=36u && n<=51u) || (n>=100u && n<=102u) ||
           (b->ml_rec && n>=68u && n<=104u)) && press && ml_stock(key)<0){
            if(n<=51u)ml_press_pad(b,n-36u,key);
            else if(n==102u)ml_press_pad(b,16u,key);
            else ml_put(b,n,1);
        }
        return 1;
    }
    if(b->ml_pick){
        int k=ml_stock(key);
        unsigned cur,range;
        if(k>=0){
            const struct mo_item *it=&MO_MAP->items[k];
            if(!xf_stepped(it->param) && mo_cc(it,&cur,&range) && !ml_pickup(b,(unsigned)k,key^(uint32_t)it->param<<17^(uint32_t)it->cell<<27,cur,v,1+(int)(64u/range)))return 0;
        }
    }
    return 1;
}
int mo_next(uint8_t *port,uint8_t *msg,uint8_t *src) {
    struct sc_bank *b=mo_irq_bank();
    for(;;){
        unsigned from;
        *src=0;
        if(MO_PARSE(port,msg))from=0;
        else if(MO_PARSE(port+0x210u,msg))from=1;
        else{
            *src=1;
            if(MO_PARSE(port+0x420u,msg))from=2;
            else if(mo_take(port+0x4660u,(volatile uint32_t *)(port+0x4b60u),msg))from=3;
            else if(mo_take(port+0x4b68u,(volatile uint32_t *)(port+0x5068u),msg))from=4;
            else return 0;
        }
        if(!b)return 1;
        if(msg[4]==3u && !ml_irq(b,msg)){mo_thru(b,msg,from>=3u);continue;} /* pickup: not yet at the control's value */
        if(msg[4] && mo_clock(msg[0])){
            if(!mo_clock_ok(b,from))continue;
            if(msg[0]==0xf8u){b->ck_t=PC_CYCLES;b->ck_n++;}
        }
        mo_thru(b,msg,from>=3u);
        return 1;
    }
}
/* BPM on project settings (PROJ > B) while MIDI clock comes in (the owner,
 * 2026-12-19): the clock's tempo with one decimal, in place of stock's number
 * (the setting, whole, which no clock changes). Runs only while that page
 * shows, about twice a second. The ticks' times are 1.2 ms apart at best (the
 * MIDI timer), so the tempo is taken over up to 4 s of them; a change of over
 * 1.5 % starts again from the last half second. Under 0.08 BPM the number
 * stays. No tick for half a second: stock's number is back. The row: its
 * editor at +0x38, the value's text at +0x9c of that [read: UIParamList::
 * FindRow, UIParamRow::Bind, UIParamEditor::FormatValue]. */
#define PC_BPM_ID 0x85u
#define PC_FIND_ROW ((int (*)(void *,unsigned,uint8_t **))0x0813e0e5u)
#define PC_FORMAT_VALUE ((void (*)(void *))0x0813b709u)
static uint32_t pc_tempo(uint32_t ticks,uint32_t cycles) { /* 1/100 BPM: 60 s, 24 ticks a beat */
    return cycles ? (uint32_t)((float)ticks*(250.0f*199680000.0f)/(float)cycles+0.5f) : 0u;
}
static uint32_t pc_apart(uint32_t a,uint32_t b) {return a>b ? a-b : b-a;}
static void pc_bpm(uint32_t now) {
    struct sc_bank *b=sc_bank();
    uint8_t *edit=pc_app_view(0x1e978u,PC_EDIT_VT),*row=0;
    if(!b || !edit)return;
    if(*(uint32_t *)(PC_APP+0x2b4u)!=(uint32_t)edit || *(uint16_t *)(edit+0xa3e0u)!=PC_CELL_PROJSET){b->ck_k=0;b->ck_x=0;return;}
    if(now-b->ck_at<1000u)return; /* of a count of 2,000 a second on the unit */
    b->ck_at=now;
    if(!PC_FIND_ROW(edit+0x9c8u,PC_BPM_ID,&row) || !row)return;
    uint32_t n,t,k=b->ck_k;
    do{n=b->ck_n;t=b->ck_t;}while(n!=b->ck_n);
    if(!n || PC_CYCLES-t>99840000u || (k && n==b->ck_hn[k-1u])){ /* no clock now */
        if(b->ck_x){PC_FORMAT_VALUE(row+0x38u);b->ck_x=0;}
        b->ck_k=0;
        return;
    }
    if(!k){b->ck_hn[0]=n;b->ck_ht[0]=t;b->ck_k=1;return;}
    uint32_t last=pc_tempo(n-b->ck_hn[k-1u],t-b->ck_ht[k-1u]),x=pc_tempo(n-b->ck_hn[0],t-b->ck_ht[0]);
    if(pc_apart(last,x)>x/64u){b->ck_hn[0]=b->ck_hn[k-1u];b->ck_ht[0]=b->ck_ht[k-1u];k=1;x=last;}
    if(k==8u){k=7u;for(unsigned i=0;i<k;i++){b->ck_hn[i]=b->ck_hn[i+1u];b->ck_ht[i]=b->ck_ht[i+1u];}}
    b->ck_hn[k]=n;b->ck_ht[k]=t;b->ck_k=k+1u;
    if(!b->ck_x || pc_apart(x,b->ck_x)>=8u)b->ck_x=x;
    if(b->ck_x<1000u || b->ck_x>99900u)return; /* not a tempo */
    char s[8];
    uint32_t v=(b->ck_x+5u)/10u;
    char *d=pc_num(s,v/10u);
    *d++='.';*d++=(char)('0'+v%10u);*d=0;
    ((int (*)(void *,const char *))0x0814051bu)(row+0x38u+0x9cu,s);
}
/* One source moves one control, as stock: key's other uses go. keep: the
 * target that keeps it (0-31 a pad or level, 32 the fader, 33 a stock one). */
static void ml_claim(struct sc_bank *b,uint32_t key,unsigned keep) {
    for(unsigned i=0;i<32u;i++)if(i!=keep && b->ml_key[i]==key)b->ml_key[i]=0;
    if(keep!=32u && b->xf_cc==key){b->xf_cc=0;b->xf_cc_in=0;pg_dirty();}
    if(keep==33u)return;
    for(unsigned guard=0;guard<128u;guard++){
        int k=ml_stock(key);
        if(k<0)return;
        uint16_t cell=MO_MAP->items[k].cell;
        ((void (*)(void *,uint16_t *,unsigned))0x081243e1u)(PC_SESSION,&cell,MO_MAP->items[k].param); /* Session::MidiUnassign */
    }
}
/* Session::OnMidiLearn (its call 0x0812726a): a source stock learned leaves the pads and the fader. */
void ml_stock_learned(uint8_t *session,void *ev) {
    int armed=*(volatile uint16_t *)(session+0x73bau)!=0u;
    ((void (*)(void *,void *))0x08124489u)(session,ev);
    struct sc_bank *b=sc_bank();
    const uint16_t *e=(const uint16_t *)(session+0x73b4u); /* channel, message, number */
    if(b && armed)ml_claim(b,0x10000u|(e[1]==0xb0u ? 0u : 0x1000u)|(uint32_t)(e[0]&15u)<<8|(e[2]&127u),33u);
}
/* The PLAY key, as the front panel sends it. */
static void ml_play_key(void) {
    uint32_t ev[6] __attribute__((aligned(4)))={0x081400f7u,0x08148d20u,0,8u,0,0};
    pads_node_event(PC_SESSION,(uint16_t *)ev);
    pads_transport_cmd(PC_SESSION,(uint16_t *)ev);
}
static void ml_record(struct sc_bank *b,unsigned i) {
    int was=pads_remote(PR_WAITS,i,0);
    pads_remote(PR_RECORD,i,0);
    if(!was && pads_remote(PR_WAITS,i,0)){b->ml_play=i+1u;b->ml_play_at=PC_UI_NOW;} /* from a stop: PLAY once its file is open */
}
static void ml_main(void) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    b->ml_ch=(uint32_t)fw_get(PC_SETTINGS,PC_PADS_CH);
    b->ml_rec=fw_get(PC_SETTINGS,PC_PAD_REC)==1;
    b->ml_pick=fw_get(PC_SETTINGS,PC_PICKUP)==1;
    int grid=pads_remote(PR_GRID,0,0),busy=pc_loading();
    if(b->ml_arm && b->ml_got){                        /* learned */
        unsigned i=b->ml_arm-1u;
        uint32_t key=b->ml_got;
        if(i<32u){b->ml_key[i]=key;ml_claim(b,key,i);PC_UNSAVED=1;}
        b->ml_got=0;b->ml_arm=0;
    }
    if(b->ml_arm && (!PC_LEARN_ON || !grid)){b->ml_arm=0;b->ml_got=0;} /* left the page or learn mode */
    while(b->ml_r!=b->ml_w){
        unsigned e=b->ml_q[b->ml_r&63u],n=e&0xffu,on=e>>8&1u;
        b->ml_r++;
        if(busy)continue;
        unsigned sel=(unsigned)pads_remote(PR_SEL,0,0);
        sel=sel ? (sel-1u)&15u : 0u;
        if(n<16u)pads_remote(PR_PLAY,n,(int)on);
        else if(n==102u){                              /* its release goes to the pad it pressed */
            if(on)b->ml_sel=sel+1u;
            if(b->ml_sel)pads_remote(PR_PLAY,(b->ml_sel-1u)&15u,(int)on);
        }
        else if(!on)continue;
        else if(n==100u || n==101u)pads_remote(PR_STEP,0,n==100u ? -1 : 1);
        else if(n>=68u && n<=83u)ml_record(b,n-68u);
        else if(n>=84u && n<=99u)pads_remote(PR_CLEAR,n-84u,0);
        else if(n==103u)ml_record(b,sel);
        else if(n==104u)pads_remote(PR_CLEAR,sel,0);
    }
    for(unsigned i=0;i<16u;i++){
        uint32_t v=irq_take(&b->ml_lev[i]);
        if(!(v&0x100u))continue;
        if(!busy)pads_remote(PR_LEVEL,i,ML_LO+((int)(v&127u)*(ML_HI-ML_LO)+63)/127);
    }
    if(b->ml_play){
        int w=pads_remote(PR_WAITS,b->ml_play-1u,0);
        if(w==2){if(!(PV_FLAGS&1u))ml_play_key();b->ml_play=0;}
        else if(!w || PC_UI_NOW-b->ml_play_at>6000u)b->ml_play=0;
    }
    uint32_t sig=PC_LEARN_ON ? 1u : 0u;                /* the outlines: drawn again when they change */
    for(unsigned i=0;i<32u;i++)sig=(sig^b->ml_key[i])*16777619u;
    sig=(sig^b->ml_arm)*16777619u;
    if(sig!=b->ml_sig){b->ml_sig=sig;if(grid)pads_remote(PR_SELECT,(unsigned)(grid-1)&15u,0);}
}
/* Pads view's press, release and draw (its method table, make_release.py). In
 * learn mode the pads and the level bar carry stock's outlines: a tap waits
 * for a note or a controller, held over 0.5 s the source is removed. */
void pads_v_press(uint8_t *view,int32_t *pt,unsigned id);
void pads_v_release(uint8_t *view,int32_t *pt,unsigned id);
void pads_v_draw(uint8_t *view,uint8_t *ctx);
#define PADS_FN(f) ((uint32_t)(f)|1u)
void ml_press(uint8_t *view,int32_t *pt,unsigned id) {
    struct sc_bank *b=sc_bank();
    int grid=b && PC_LEARN_ON ? pads_remote(PR_GRID,0,0) : 0;
    if(grid){
        if(pt[0]>=PG_COL_X){if(grid<256){b->ml_touch=16u+(unsigned)grid;b->ml_touch_at=PC_UI_NOW;return;}} /* the level bar; other panels work */
        else for(unsigned k=0;k<16u;k++){
            int r[4];
            pg_cell(k,r);
            if(pg_hit(pt[0],pt[1],r)){b->ml_touch=k+1u;b->ml_touch_at=PC_UI_NOW;pads_remote(PR_SELECT,k,0);return;}
        }
    }
    ((void (*)(uint8_t *,int32_t *,unsigned))PADS_FN(pads_v_press))(view,pt,id);
}
void ml_release(uint8_t *view,int32_t *pt,unsigned id) {
    struct sc_bank *b=sc_bank();
    ((void (*)(uint8_t *,int32_t *,unsigned))PADS_FN(pads_v_release))(view,pt,id);
    if(!b || !b->ml_touch)return;
    unsigned i=b->ml_touch-1u;
    b->ml_touch=0;
    if(!PC_LEARN_ON || i>=32u)return;
    b->ml_arm=0;b->ml_got=0;
    if(PC_UI_NOW-b->ml_touch_at<=PC_LONG_TOUCH_MS){
        *(volatile uint16_t *)(PC_SESSION+0x73bau)=0;   /* not the last stock target */
        b->ml_arm=i+1u;
    } else if(b->ml_key[i]){b->ml_key[i]=0;PC_UNSAVED=1;}
}
static void ml_outline(struct sc_bank *b,unsigned i,const int *r,int *clip,void *surf) {
    unsigned c=b->ml_arm==i+1u ? PG_C_BLUE : PG_C_TEAL;
    pg_frame(r[0],r[1],r[2],r[3],c,surf);
    pg_frame(r[0]+1,r[1]+1,r[2]-2,r[3]-2,c,surf);
    uint32_t key=b->ml_key[i];
    if(!key)return;
    char l[8];
    pc_num(pc_cat(pc_num(l,((key>>8)&15u)+1u),":"),key&127u);
    int n=0;while(l[n])n++;
    pg_fill(r[0]+2,r[1]+2,n*6+4,11,PG_C_DARK,clip,surf); /* at the bottom: clear of the names */
    pg_text(l,r[0]+4,r[1]+3,r[2]-6,PG_C_WHITE,clip,surf);
}
void ml_draw(uint8_t *view,uint8_t *ctx) {
    int drawn=ctx[0];
    ((void (*)(uint8_t *,uint8_t *))PADS_FN(pads_v_draw))(view,ctx);
    struct sc_bank *b=sc_bank();
    int grid=b && drawn && PC_LEARN_ON ? pads_remote(PR_GRID,0,0) : 0;
    if(!grid)return;
    void *surf=*(void **)(ctx+4);
    int clip[4]={*(int *)(view+4),*(int *)(view+8),*(int *)(view+0xc),*(int *)(view+0x10)},r[4];
    if(clip[2]<=0 || clip[3]<=0)return;
    for(unsigned k=0;k<16u;k++){pg_cell(k,r);ml_outline(b,k,r,clip,surf);}
    if(grid<256){r[0]=PG_COL_X;r[1]=PG_LB_Y;r[2]=PG_COL_W;r[3]=PG_LB_H;ml_outline(b,15u+(unsigned)grid,r,clip,surf);}
}
/* Next batch of the dump: map items from the cursor until a batch is full (USB: MO_BATCH messages,
 * DIN: MO_DIN_BATCH). */
static void mo_step(struct sc_bank *b,uint32_t now) {
    int usb=(b->mo_to&MO_TO_USB)!=0u,din=(b->mo_to&MO_TO_DIN)!=0u;
    int usb_busy=usb && !mo_idle(),din_busy=din && !mo_din_idle();
    if(usb_busy || din_busy){
        if(now-b->mo_busy_since>=MO_STUCK_MS){b->mo_dumping=0;mo_toast(usb_busy ? MO_STUCK : MO_DIN_STUCK);}
        return;
    }
    b->mo_busy_since=now;
    struct mo_batch q,d;q.n=0;d.n=0;
    volatile struct mo_map *map=MO_MAP;
    struct mo_item *items=map->items;
    unsigned count=map->count<=128u && pc_ram((uint32_t)items,128u*sizeof *items) ? map->count : 0u;
    /* after the map: the fader's CC, then the learned pad levels (2026-12-16) */
    while(b->mo_cursor<count+17u && q.n<MO_BATCH && (!din || d.n<MO_DIN_BATCH)){
        unsigned cc;
        unsigned k=b->mo_cursor++,chan,ctrl,range;
        if(k<count){
            const struct mo_item *it=&items[k];
            if(!mo_cc(it,&cc,&range))continue;
            chan=it->chan;ctrl=it->ctrl;
        } else {
            uint32_t key=k==count ? b->xf_cc : b->ml_key[15u+k-count];
            if(!key)continue;
            chan=key>>8&15u;ctrl=key&127u;
            cc=k==count ? xf_pos_cc(b) : ml_level_cc(k-count-1u);
        }
        if(usb)mo_add(&q,0xb0u|chan,ctrl,cc,0);
        if(din)mo_add(&d,0xb0u|chan,ctrl,cc,0);
    }
    if(q.n)mo_push(&q);
    if(d.n)mo_din_push(&d);
    if(b->mo_cursor>=count+17u)b->mo_dumping=0; /* m8: no band when it completes */
}
static void mo_main(uint32_t now) {
    struct sc_bank *b=sc_bank();
    if(!b)return;
    b->mo_din=(uint32_t)fw_get(PC_SETTINGS,PC_DIN_OUT); /* read by mo_thru in the IRQ */
    b->mo_clk_usb=fw_get(PC_SETTINGS,PC_CLK_SRC)==1; /* read by mo_clock_ok in the IRQ */
    /* m7: a change of Clock Src shows the input order on the band. */
    if(b->mo_clk_seen && b->mo_clk_seen!=b->mo_clk_usb+1u){
        uint32_t *u=sc_field(F_TOAST_UNTIL);
        pc_toast(T_CLOCK,b->mo_clk_usb);
        if(u)*u=PC_UI_NOW+MO_TOAST_MS;
    }
    b->mo_clk_seen=b->mo_clk_usb+1u;
    uint32_t att=(uint32_t)mo_attached(),ld=(uint32_t)pc_loading();
    if(att && !b->mo_attached)mo_request(now,MO_SETTLE_MS,MO_TO_USB);
    if(!att)b->mo_to&=~MO_TO_USB;
    if(b->mo_loading && !ld)mo_request(now,MO_SETTLE_MS,MO_TO_USB|MO_TO_DIN);
    b->mo_attached=att;b->mo_loading=ld;
    if(b->mo_pending && !ld && (int32_t)(now-b->mo_at)>=0){
        unsigned want=b->mo_pending,to=0;
        b->mo_pending=0;
        /* USB only while a device with an OUT endpoint is attached: the TX slot
         * ring has no full check and is drained only by the attached class. */
        unsigned sync=(unsigned)fw_get(PC_SETTINGS,PC_CC_SYNC);
        if((want&MO_TO_USB) && att && (sync==1u || sync==2u) && mo_out_ep())to|=MO_TO_USB;
        if((want&MO_TO_DIN) && (sync==2u || sync==3u))to|=MO_TO_DIN;
        if(to){b->mo_to=to;b->mo_dumping=1;b->mo_cursor=0;b->mo_busy_since=now;}
    }
    if(!b->mo_to)b->mo_dumping=0;
    if(b->mo_dumping && !ld)mo_step(b,now);
}
/* m8: the band only reports a dump that could not be sent. */
static char *mo_message(char *d,unsigned n) {
    return pc_cat(d,n==MO_STUCK ? "MAP CC SYNC: USB OUT STUCK" : "MAP CC SYNC: MIDI OUT STUCK");
}
