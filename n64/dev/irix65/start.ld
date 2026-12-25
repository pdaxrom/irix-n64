/* The SGI o32 startup objects use a non-power-of-two .init alignment.
   Place both halves at the alignment expected by the SGI linker. */
SECTIONS {
    .init ALIGN(16) : SUBALIGN(16) { KEEP (*(.init)) }
} INSERT BEFORE .text;
