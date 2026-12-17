/* USB controller port retry limiter (ours), M4: in the zero-filled flash gap after the cue icon code. */
MEMORY { CAVE (rx) : ORIGIN = 0x080DA000, LENGTH = 0x1000 }
SECTIONS {
  .cave : { *(.text .text.*) *(.rodata .rodata.*) } > CAVE
  /DISCARD/ : { *(.data .data.* .bss .bss.* COMMON .ARM.exidx* .comment) }
}
