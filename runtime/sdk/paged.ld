/* Paged image (spec 1.6): the data is loaded at guest address 0, the code and
   constants stay in app.bin and are read a page at a time at 0x10000000.
   Compile and assemble with -DDECK_PAGED. */
OUTPUT_ARCH(riscv)
ENTRY(_start)

__mem_size = DEFINED(APP_MEM) ? APP_MEM : 65536;
__cache_size = DEFINED(APP_CACHE) ? APP_CACHE : 32768;

SECTIONS {
  . = 0;
  .header : {
    KEEP(*(.header))
  }
  .data : ALIGN(4) {
    *(.data .data.*)
    *(.sdata .sdata.*)
    . = ALIGN(4);
  }
  __ram_size = .;
  .bss (NOLOAD) : ALIGN(4) {
    *(.bss .bss.*)
    *(.sbss .sbss.*)
    *(COMMON)
  }
  _end = .;
  /* Leave at least 1 KB for the stack. */
  ASSERT(_end + 1024 <= __mem_size, "app does not fit in APP_MEM")

  .text 0x10000000 : AT(ALIGN(__ram_size, 1024)) {
    *(.text.start)
    *(.text .text.*)
    . = ALIGN(4);
    *(.rodata .rodata.*)
    *(.srodata .srodata.*)
    . = ALIGN(4);
  }
  __code_size = SIZEOF(.text);
  /DISCARD/ : {
    *(.comment)
    *(.riscv.attributes)
    *(.eh_frame*)
  }
}
