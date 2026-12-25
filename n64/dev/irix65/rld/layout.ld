/* __get_rld reads e_entry directly from the first SGI_ELFMAP mapping. */
ENTRY(rld_start)
PHDRS {
    text PT_LOAD FILEHDR PHDRS FLAGS(5);
    data PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0x0fb60000 + SIZEOF_HEADERS;
    .text : { *(.text*) *(.rodata* .rdata*) } :text
    . = ALIGN(0x1000);
    .data : { *(.data* .sdata*) } :data
    .bss : { *(.bss* .sbss* COMMON) } :data
    /DISCARD/ : { *(.reginfo .MIPS.* .mdebug* .pdr .comment .gnu.attributes) }
}
