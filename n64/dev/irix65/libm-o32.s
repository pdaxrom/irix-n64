/* o32 entry points absent from Open64's MIPS C sources. */
#include <regdef.h>
#include <sys/asm.h>

/* Swap only the rounding mode or the sticky inexact flag in FCSR. */
.weakext swapRM __swapRM
LEAF(__swapRM)
    .set noreorder
    cfc1    t0,$31
    andi    a0,a0,3
    andi    v0,t0,3
    xor     t0,t0,v0
    or      t0,t0,a0
    ctc1    t0,$31
    jr      ra
    nop
    .set reorder
END(__swapRM)

.weakext swapINX __swapINX
LEAF(__swapINX)
    .set noreorder
    cfc1    t0,$31
    andi    a0,a0,1
    andi    v0,t0,4
    xor     t0,t0,v0
    sll     a0,a0,2
    or      t0,t0,a0
    ctc1    t0,$31
    jr      ra
    srl     v0,v0,2
    .set reorder
END(__swapINX)

/* Fortran passes the angle by reference. Both interfaces return the
 * real and imaginary parts in $f0 and $f2, unlike an o32 C struct. */
.weakext cis_ __cis_
.weakext cis __cis
NESTED(__cis_,48,ra)
    SETUP_GP
    l.d     $f12,0(a0)
    b       1f
    END(__cis_)

NESTED(__cis,48,ra)
    SETUP_GP
1:
    subu    sp,48
    sw      ra,44(sp)
    .cprestore 16
    addu    a2,sp,24
    addu    a3,sp,32
    jal     __sincos
    lw      ra,44(sp)
    l.d     $f0,32(sp)
    l.d     $f2,24(sp)
    addu    sp,48
    jr      ra
END(__cis)
