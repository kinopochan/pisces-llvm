/* pisces.ld -- 番地 0 から平らに置く。先頭は例外の表 */
OUTPUT_FORMAT("elf64-pisces")
ENTRY(_start)
SECTIONS
{
  . = 0;
  .start : { KEEP(*(.text.start)) *(.text.irq .text.irq.*) }              /* 割り込みの係は、例外の表の j が必ず届く所に */
  .low : ALIGN(16) { *(.low .low.*) }                                   /* 番地が 16 ビットで済む所。何度も引く表を置く */
  .text : ALIGN(16) { *(.text .text.*) }
  .rodata : ALIGN(16) { *(.rodata .rodata.*) }
  .init_array : ALIGN(8) { __init_array_start = .; KEEP(*(SORT(.init_array.*) .init_array)) __init_array_end = .; }
  .data : ALIGN(16) { *(.data .data.*) }
  .bss : ALIGN(16) { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(16); __bss_end = .; }
  __heap_start = .;
  /DISCARD/ : { *(.eh_frame .comment .note.GNU-stack .llvm_addrsig) }
}
