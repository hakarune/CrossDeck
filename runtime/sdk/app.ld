/* Flat memory image loaded at guest address 0 (spec 1). */
OUTPUT_ARCH(riscv)
ENTRY(_start)

__mem_size = DEFINED(APP_MEM) ? APP_MEM : 65536;

SECTIONS {
  . = 0;
  .header : {
    KEEP(*(.header))
  }
  .text : ALIGN(4) {
    *(.text.start)
    *(.text .text.*)
  }
  .rodata : ALIGN(4) {
    *(.rodata .rodata.*)
    *(.srodata .srodata.*)
  }
  .data : ALIGN(4) {
    *(.data .data.*)
    *(.sdata .sdata.*)
  }
  .bss : ALIGN(4) {
    *(.bss .bss.*)
    *(.sbss .sbss.*)
    *(COMMON)
  }
  _end = .;
  /* Leave at least 1 KB for the stack. */
  ASSERT(_end + 1024 <= __mem_size, "app does not fit in APP_MEM")
  /DISCARD/ : {
    *(.comment)
    *(.riscv.attributes)
    *(.eh_frame*)
  }
}
