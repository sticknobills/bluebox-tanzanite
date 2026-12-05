/* Pads view payload, M4 (our own code): zero-filled flash gap (ledger.tsv). */
MEMORY { CAVE (rx) : ORIGIN = 0x08094000, LENGTH = 0xc000 CAVE2 (rx) : ORIGIN = 0x080a4000, LENGTH = 0x1080 }
SECTIONS {
  .cave2 : { *(.cave2) } > CAVE2
  .cave : { *(.text .text.* .rodata .rodata.*) } > CAVE
  /DISCARD/ : { *(.data .data.* .bss .bss.* COMMON .ARM.exidx* .comment) }
}
