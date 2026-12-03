/* kernel de 32 bits: enlazado en 0x80200000, cargado por boot/bios.S en la fisica 0x200000 */
ENTRY(_start)
SECTIONS {
    . = 0x80200000;
    __kstart = .;
    .head : { KEEP(*(.head)) }
    .text : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    . = ALIGN(16);
    __bss_start = .;
    .bss (NOLOAD) : { *(.bss .bss.* COMMON) }
    . = ALIGN(4096);
    __kend = .;
    __ksize = __kend - __kstart;
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
