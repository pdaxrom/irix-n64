/* The o32 C front end emits a call for the MIPSpro __synchronize intrinsic. */
        .text
        .set noreorder
        .globl __synchronize
        .ent __synchronize
__synchronize:
        .frame $sp,0,$31
        sync
        jr $31
        nop
        .end __synchronize
        .set reorder
