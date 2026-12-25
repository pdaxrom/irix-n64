/* libc's __exec_rld passes argv[0], envp and auxv in a0..a2.
 * Preserve the kernel's initial stack for crt1. */
#include <sys/regdef.h>
#include <sys.s>
        .text
        .set    noreorder
        .globl  rld_start
        .ent    rld_start
rld_start:
        move    s0,sp
        addiu   sp,sp,-16
        jal     rld_main
         move   a3,s0
        move    sp,s0
        move    t9,v0
        jr      t9
         move   ra,zero
        .end    rld_start

/* A PIC callee computes gp from its own address in t9. */
        .globl  rld_call
        .ent    rld_call
rld_call:
        move    t9,a0
        jr      t9
         nop
        .end    rld_call

/* The SGI elfmap.c bootstrap needs only -1 on syscall errors. */
#define TRAP(name,number) \
        .globl name; .ent name; name:; \
        li v0,number; syscall; beqz a3,1f; nop; li v0,-1; \
        1:; jr ra; nop; .end name

TRAP(_open,SYS_open)
TRAP(_close,SYS_close)
TRAP(_read,SYS_read)
TRAP(_syssgi,SYS_syssgi)
TRAP(rld_write,SYS_write)
TRAP(rld_exit,SYS_exit)
