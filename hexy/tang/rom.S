/* Return from the ROM recovery loader to the normal SD boot path.
 * monitor_enter puts monitor_start into $ra. No persistent changes. */
.set noreorder
.section .text.start,"ax",@progbits
.globl _start
_start:
    jr $31
    nop
