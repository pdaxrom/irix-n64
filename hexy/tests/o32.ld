OUTPUT_ARCH(mips)
ENTRY(_start)
PHDRS { text PT_LOAD FILEHDR PHDRS FLAGS(5); }
SECTIONS {
    . = 0x00400000 + SIZEOF_HEADERS;
    .text : { *(.text .text.*) } :text
    .rodata : { *(.rodata .rodata.*) }
    /DISCARD/ : { *(.MIPS.* .reginfo .options .pdr .mdebug* .comment) }
}
