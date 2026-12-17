/* Pads view payload, M4 (our own code): zero-filled flash gap (ledger.tsv). */
MEMORY { CAVE (rx) : ORIGIN = 0x08094000, LENGTH = 0xc000 CAVE2 (rx) : ORIGIN = 0x080a4000, LENGTH = 0x1080
 CAVE3 (rx) : ORIGIN = 0x080cf000, LENGTH = 0x1000 } /* CAVE3: MIDI control, the top 4 KB of the PC map and scenes claim (pcm4.ld) */
SECTIONS {
  .cave2 : { *(.cave2) } > CAVE2
  .cave3 : { *(.cave3) } > CAVE3
  .cave : { *(.text .text.* .rodata .rodata.*) } > CAVE
  /DISCARD/ : { *(.data .data.* .bss .bss.* COMMON .ARM.exidx* .comment) }
}
