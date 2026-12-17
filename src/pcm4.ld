/* PC map M4 payload (Cobalt's PC map, scenes and the crossfader): own cave in
 * the zero flash after the adaptive gate's cave (0x080C0000-0x080C8000), up to
 * the cue code (0x080D0000). Moved from 0x080BC000 (16 KB) for the crossfader
 * scenes, 2026-12-10. Checked < 0x7000 bytes in make_release.py:
 * the top 4 KB hold Pads view's MIDI entry (pads4.ld, CAVE3, 2026-12-16). */
MEMORY {
 PCMAP (rx) : ORIGIN = 0x080C8000, LENGTH = 0x7000
}
SECTIONS {
  .cave : { *(.text .text.* .rodata .rodata.*) } > PCMAP
  /DISCARD/ : { *(.data .data.* .bss .bss.* COMMON .ARM.exidx* .comment) }
}
