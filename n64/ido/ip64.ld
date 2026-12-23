/* Single contiguous libdragon load segment. Keep the o32 small-data
   sections together so every gp-relative reference stays in range. */
OUTPUT_ARCH(mips)
ENTRY(n64_start)
PHDRS { kernel PT_LOAD FLAGS(7); }
SECTIONS {
    . = DEFINED(ip20_base) ? ip20_base : 0x80004000;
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
ASSERT(DEFINED(ip20_base) || _end < 0x807d8000, "IP64 kernel exceeds RDRAM below the framebuffer")
