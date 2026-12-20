// App image header (spec 1.1) and start-up code.
// The runtime copies the image to address 0, sets sp to mem_size and jumps to
// the entry point. main returns its value to exit (call 0).

    .section .header, "a"
    .global _header
_header:
    .word 0x314E5344    // "DSN1"
    .word __mem_size    // total memory block the app asks for
    .word _start        // entry point
    .word 1             // api_version, no compressed instructions

    .section .text.start, "ax"
    .global _start
    .align 2
_start:
    call main
    li a7, 0            // exit
    ecall
1:
    j 1b
