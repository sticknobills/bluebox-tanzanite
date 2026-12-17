/* Desktop BL 0x08137b66 -> stock flip 0x08101430.
 * Draw two 3x14 bars to the right of the narrowed clock label, before flipping.
 * Stock back-buffer getter 0x0810147e remains in use; neither UI layout nor
 * framebuffer addresses are assumed beyond the checked descriptor format.
 */
#include "shared.h"
#include "has_takes_m4.h"                               /* CPU performance c4, survey S1 */
typedef void (*flip_fn)(void *,int,int,int);
typedef const uint8_t *(*buffer_fn)(void *,int);
#define STOCK_FLIP ((flip_fn)0x08101431u)
#define STOCK_BACKBUFFER ((buffer_fn)0x0810147fu)
static int valid_buffer(uint32_t a, uint32_t size) {
    return (a >= 0xc0000000u && a <= 0xc4000000u-size) ||
           (a >= 0x24000000u && a <= 0x24080000u-size) ||
           (a >= 0x30000000u && a <= 0x30048000u-size);
}
static void pixel(uint8_t *p, unsigned fmt, uint32_t c) {
    unsigned r=(c>>16)&255u, g=(c>>8)&255u, b=c&255u;
    switch(fmt) {
    case 1: *(uint32_t *)p=0xff000000u|c; break;
    case 2: p[0]=(uint8_t)b; p[1]=(uint8_t)g; p[2]=(uint8_t)r; break;
    case 3: *(uint16_t *)p=(uint16_t)(0x8000u|((r>>3)<<10)|((g>>3)<<5)|(b>>3)); break;
    case 4: *(uint16_t *)p=(uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3)); break;
    }
}
#include "gr_m4.h"
void gate_ux_draw(uint8_t *px,unsigned stride,unsigned fmt,unsigned bpp);

/* Header spacing (2026-11-30): the clock label moves 13 px left (x 178 to 165, make_release.py), so its text
 * ends at column 290; the three bars stand at equal 5 px gaps: stream bar 296-298, compressor 304-306, CPU 312-314,
 * then 5 px to the screen edge.
 * Pads view stream bar (2026-11-29, Pads view Design, Stream bar): 12 streams over 14 rows (16 up to 3, the height
 * of the other two bars), 3 px wide, columns 296..298. Blue per card stream committed; all orange at 12; all red after a refused launch or
 * REC. The Pads view interface payload publishes both values in backup SRAM 0xEE0 (struct pv_iface). */
#define PV_IFACE_MAGIC (*(volatile const uint32_t *)0x38800ee0u)
#define PV_BAR_USED (*(volatile const uint32_t *)0x38800eecu)
#define PV_BAR_RED_UNTIL (*(volatile const uint32_t *)0x38800ef0u)
#define PV_GET_TICK() (*(volatile const uint32_t *)0x3001727cu)   /* the FreeRTOS tick, ms, as Pads view writes the
                                                                  bar's time since c4 (pads_shared.h PV_TICK_MS) */
static void streams_draw(uint8_t *px,unsigned w,unsigned fmt,unsigned bpp) {
    if (PV_IFACE_MAGIC!=0x56444150u) return;
    unsigned used=PV_BAR_USED;
    uint32_t until=PV_BAR_RED_UNTIL;   /* 0: not red (review 2026-11-30 I-3: no wrap after 24.9 days) */
    int red=until && (int32_t)(until-PV_GET_TICK())>0;
    unsigned fill=used>=12u ? 14u : (used*14u+6u)/12u;   /* 14 rows, as the compressor and CPU bars (2026-11-30) */
    for(unsigned k=0;k<14u;k++) {
        uint32_t c=red ? 0xff2828u : used>=12u ? 0xffb000u : k<fill ? 0x09d7f5u : 0x303030u;
        uint8_t *p=px+((16u-k)*w+296u)*bpp;
        for(unsigned x=0;x<3u;x++,p+=bpp) pixel(p,fmt,c);
    }
}

static void draw(const uint8_t *d) {
    if (!d) return;
    uint8_t *px=*(uint8_t *const *)d;
    unsigned w=*(const uint16_t *)(d+4), h=*(const uint16_t *)(d+6);
    unsigned fmt=d[8], bpp=*(const uint16_t *)(d+10);
    if (w!=320u || h!=240u) return;
    if (!((fmt==1u && bpp==4u)||(fmt==2u && bpp==3u)||
          ((fmt==3u||fmt==4u) && bpp==2u))) return;
    if (!valid_buffer((uint32_t)px,w*h*bpp)) return;
    backup_enable();
    /* One snapshot per presented frame keeps both GR displays in agreement
     * even if the audio core publishes another report while we draw the row. */
    unsigned gr_valid=GR_REPORT->magic==GR_MAGIC;
    unsigned gr_on=GR_REPORT->on,gr_value=GR_REPORT->gr;
    gr_draw(px,w,fmt,bpp,gr_valid,gr_on,gr_value);
    gr_small_draw(px,w,fmt,bpp,gr_valid,gr_on,gr_value);
    gate_ux_draw(px,w,fmt,bpp);
    streams_draw(px,w,fmt,bpp);
    if (REPORT->magic!=REPORT_MAGIC) return;
    unsigned avg=REPORT->avg, peak=REPORT->peak;
    if (avg>1000u) avg=1000u;
    if (peak>1000u) peak=1000u;
    unsigned fill=(avg*14u+500u)/1000u, prow=(peak*14u+500u)/1000u;
    uint32_t on=avg>900u ? 0xff2828u : avg>700u ? 0xffb000u : 0x00c850u;
    for(unsigned k=0;k<14u;k++) {
        uint32_t c=k<fill ? on : 0x303030u;
        if(prow && k==prow-1u && prow>fill) c=0xffffffu;
        uint8_t *p=px+((16u-k)*w+312u)*bpp;   /* was 314 (header spacing, below) */
        for(unsigned x=0;x<3u;x++,p+=bpp) pixel(p,fmt,c);
    }
}
/* Pads view message box (Codebase, Messages, 2026-11-29): the flip goes through this word, which
 * tools/make_release.py points at pads_flip (it draws the box over everything, then flips). Built alone,
 * it is the stock flip. */
const volatile uint32_t cpu_flip_target = 0x08101431u;
void cpu_present(void *display,int layer,int a2,int a3) {
    draw(STOCK_BACKBUFFER(display,layer));
    ((flip_fn)cpu_flip_target)(display,layer,a2,a3);
}

#include "sat_m4.h"

#include "delay_m4.h"
#include "knob_theme.h"

#include "gate_m4.h"

#include "pcm24_m4.h"
