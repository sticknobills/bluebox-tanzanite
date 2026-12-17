/* USB controller port: limit retries to one per millisecond (2026-12-15).
 * Stock (ST HAL) retries a failed bulk transfer, or a bulk send the controller refuses (NAK), at once, from the
 * interrupt and, above the screen task, from USBH_Thread. A controller that stops answering while still attached
 * makes that a loop without a pause on the interface processor. Stock already limits refused receives to one halt
 * per start of frame, so those are left alone.
 * Here: when such a channel halts, its halt interrupt is masked until the next start of frame (1 ms); the stock
 * handler then does its normal retry. State is in the channel registers only. Control transfers are not touched.
 * Called from OTG_FS_IRQHandler in place of HAL_HCD_IRQHandler (1.5.5: 0x081112b0). */
#include "shared.h"
#ifndef TANZ_CPULOG
#define TANZ_CPULOG 0
#endif
#define STOCK_HCD_IRQ ((void (*)(uint8_t *))0x081112b1u)
#define R(a) (*(volatile uint32_t *)(a))
#define GINTSTS 0x14u
#define GINTMSK 0x18u
#define SOF 8u
#define HAINT 0x414u
#define HCINT(n) (0x508u + 0x20u * (n))
#define HCINTMSK(n) (0x50cu + 0x20u * (n))
#define CHH 2u
#define CHANNELS 16u
#if TANZ_CPULOG
#include "usbh_log.h"
static volatile struct usbh_log *log_get(void) {
    if (!(R(0x580244e0u) & (1u << 28))) backup_enable();      /* written only when off: both processors use these
                                                                 registers (review 2026-12-16 M5) */
    if (!(PWR_CR1 & (1u << 8))) PWR_CR1 |= 1u << 8;
    volatile struct usbh_log *l = USBH_LOG;
    if (l->magic != USBH_LOG_MAGIC) { l->irqs = l->naks = l->errs = l->drops = 0; l->magic = USBH_LOG_MAGIC; }
    return l;
}
#endif
/* 1: refused send, 2: failed transfer, 0: anything else. HAL channel record: 0x28 bytes each from handle + 0x38;
 * direction +0x3b (1 = in), endpoint type +0x3f (2 = bulk), state +0x5d (3 NAK, 6 transfer error, 8 toggle error). */
static unsigned retry_kind(const uint8_t *h, unsigned n) {
    const volatile uint8_t *c = h + 0x28u * n;
    if (c[0x3f] != 2u) return 0;
    unsigned s = c[0x5d];
    if (s == 6u || s == 8u) return 2;
    return s == 3u && !c[0x3b] ? 1 : 0;
}
void usbh_irq(uint8_t *h) {
    uint32_t b = *(uint32_t *)h, sts = R(b + GINTSTS) & R(b + GINTMSK);
#if TANZ_CPULOG
    volatile struct usbh_log *l = log_get();
    l->irqs++;
    if (sts & (1u << 29)) l->drops++;
#endif
    if (sts & SOF) {
        for (unsigned n = 0; n < CHANNELS; n++)
            if ((R(b + HCINT(n)) & CHH) && !(R(b + HCINTMSK(n)) & CHH) && retry_kind(h, n)) R(b + HCINTMSK(n)) |= CHH;
    } else {
        uint32_t ha = R(b + HAINT) & 0xffffu;
        for (unsigned n = 0; n < CHANNELS; n++) {
            unsigned k;
            if (!(ha >> n & 1u) || !(R(b + HCINT(n)) & R(b + HCINTMSK(n)) & CHH) || !(k = retry_kind(h, n))) continue;
            R(b + HCINTMSK(n)) &= ~CHH;
#if TANZ_CPULOG
            if (k == 1u) l->naks++; else l->errs++;
#endif
        }
    }
    STOCK_HCD_IRQ(h);
}
