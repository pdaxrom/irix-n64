OUTPUT_ARCH(mips)
ENTRY(ip63_start)
PHDRS { kernel PT_LOAD FLAGS(7); }
SECTIONS {
    . = 0x80020000;
    _fdata = .;
    .text : ALIGN(128) { _ftext = .; *(.text .text.*) } :kernel
    _etext = .;
    etext = .;
    .rodata : ALIGN(16) { *(.rodata .rodata.* .rdata) }
    .data : ALIGN(16) { *(.data .data.*) }
    . = ALIGN(16);
    _gp = . + 0x7ff0;
    .sdata : { *(.sdata .sdata.* .lit4 .lit8) }
    . = ALIGN(16);
    _edata = .;
    edata = .;
    _fbss = .;
    .sbss (NOLOAD) : { *(.sbss .sbss.* .scommon) } :kernel
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } :kernel
    . = ALIGN(16);
    _end = .;
    end = .;
    /DISCARD/ : { *(.MIPS.* .reginfo .options .pdr .gptab.* .mdebug* .comment) }
}
ASSERT(_end <= 0x82f00000, "IP63 kernel exceeds BIOS load window")
