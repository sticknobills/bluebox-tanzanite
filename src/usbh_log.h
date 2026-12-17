/* Counters of the controller port since power-on (test builds, CPULOG=1): written by usbh_m4.c, printed as four
 * columns of cpulog-<n>.txt by pads_m4.c. Backup SRAM 0x1ec-0x200, in a cache line only the interface
 * processor uses (cue_m4.c VIEW). */
#ifndef USBH_LOG_H
#define USBH_LOG_H
#include <stdint.h>
struct usbh_log { uint32_t magic, irqs, naks, errs, drops; };   /* interrupts, refused sends, failed transfers, unplugs */
#define USBH_LOG ((volatile struct usbh_log *)0x388001ecu)
#define USBH_LOG_MAGIC 0x55534C31u
#endif
