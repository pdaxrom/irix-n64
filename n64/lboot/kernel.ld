/* ld -r cannot merge IDO's per-object GP statistics. Only lboot reads
   this relocatable kernel.o, the final link uses the original objects. */
SECTIONS { /DISCARD/ : { *(.gptab.* .mdebug*) } }
