/* Pads view payload, M7 (our own code): zero-filled flash gap (ledger.tsv). */
MEMORY { CAVE (rx) : ORIGIN = 0x08090000, LENGTH = 0x4000 CAVE2 (rx) : ORIGIN = 0x080a5080, LENGTH = 0x5b0 }
SECTIONS {
  .cave2 : { *(.cave2) } > CAVE2
  .cave : { *(.text .text.* .rodata .rodata.*) } > CAVE
  /DISCARD/ : { *(.data .data.* .bss .bss.* COMMON .ARM.exidx* .comment) }
}
