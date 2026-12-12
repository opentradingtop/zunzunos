SECTIONS { . = SIZEOF_HEADERS; .hash : { *(.hash) } :t .dynsym : { *(.dynsym) } :t .dynstr : { *(.dynstr) } :t .dynamic : { *(.dynamic) } :t :d .text : { *(.text*) } :t .rodata : { *(.rodata*) } :t /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu*) } }
PHDRS { t PT_LOAD FLAGS(5) FILEHDR PHDRS; d PT_DYNAMIC FLAGS(4); }
