/* genassym.c emits o32 triples containing relocated pointers to strings. */
SECTIONS {
    .table 0 : { *(.data) *(.rodata*) *(.sdata*) }
    /DISCARD/ : { *(*) }
}
ASSERT(addrs == 0, "unexpected genassym table offset")
