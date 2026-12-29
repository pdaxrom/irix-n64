/* Standalone IRIX O32 regression. No libc, crt or runtime linker.
 * Run as /etc/init on the diagnostic EFS, or from an interactive shell. */
#include <sys.s>
        .set noreorder
        .text
        .globl _start
        .ent _start
_start:
        addiu   $sp,$sp,-256
        sw      $zero,16($sp)   /* fifth waitsys argument, rusage */
        la      $4,console
        li      $5,1
        move    $6,$zero
        li      $2,SYS_open
        syscall
        bnez    $7,bad
        move    $16,$2
        la      $5,banner
        li      $6,banner_end-banner
        jal     print
        nop
        /* Exercise permission and write paths through the IRIX VFS. */
        la      $4,rootfile
        li      $5,0600
        li      $2,SYS_creat
        syscall
        beqz    $7,bad
        li      $8,30           /* EROFS */
        bne     $2,$8,bad
        nop
        la      $4,tmpfile
        li      $5,0600
        li      $2,SYS_creat
        syscall
        bnez    $7,bad
        move    $17,$2
        move    $4,$17
        la      $5,probe
        li      $6,4
        li      $2,SYS_write
        syscall
        bnez    $7,bad
        li      $8,4
        bne     $2,$8,bad
        move    $4,$17
        li      $2,SYS_close
        syscall
        bnez    $7,bad
        nop
        la      $4,varfile
        move    $5,$zero
        move    $6,$zero
        li      $2,SYS_open
        syscall
        bnez    $7,bad
        move    $17,$2
        move    $4,$17
        addiu   $5,$sp,40
        li      $6,4
        li      $2,SYS_read
        syscall
        bnez    $7,bad
        li      $8,4
        bne     $2,$8,bad
        nop
        lw      $8,40($sp)
        li      $9,0x49503633
        bne     $8,$9,bad
        move    $4,$17
        li      $2,SYS_close
        syscall
        bnez    $7,bad
        nop
        la      $5,volumes
        li      $6,volumes_end-volumes
        jal     print
        nop
        li      $2,SYS_fork
        syscall
        bnez    $7,bad
        move    $17,$2
        move    $18,$3          /* child iff v1 != 0 */
        li      $19,0x3ff00000
        addu    $19,$19,$18
        addiu   $20,$18,1       /* distinct FCSR rounding modes */
        mtc1    $zero,$f0
        mtc1    $19,$f1
        ctc1    $20,$31
        li      $21,8
1:
        li      $4,1
        li      $2,SYS_sginap
        syscall
        bnez    $7,bad
        nop
        cfc1    $8,$31
        nop
        andi    $8,$8,3
        bne     $8,$20,bad
        nop
        add.d   $f2,$f0,$f0
        sdc1    $f2,32($sp)
        lw      $8,32($sp)
        lw      $9,36($sp)
        li      $10,0x00100000
        addu    $10,$10,$19
        bne     $8,$10,bad
        nop
        bnez    $9,bad
        addiu   $21,$21,-1
        bnez    $21,1b
        nop
        beqz    $18,parent
        li      $4,37
        b       done
        nop
parent:
        move    $4,$zero        /* P_PID */
        move    $5,$17
        addiu   $6,$sp,64
        li      $7,1            /* WEXITED */
        li      $2,SYS_waitsys
        syscall
        bnez    $7,bad
        nop
        lw      $8,68($sp)      /* si_code */
        lw      $9,76($sp)      /* si_pid */
        lw      $10,84($sp)     /* si_status */
        li      $11,1
        bne     $8,$11,bad
        li      $11,37
        bne     $9,$17,bad
        nop
        bne     $10,$11,bad
        nop
        la      $5,pass
        li      $6,pass_end-pass
        jal     print
        nop
        /* In a second child enable divide-by-zero and check that IRIX
         * reports SIGFPE to its parent. The root EFS stays read-only. */
        li      $2,SYS_fork
        syscall
        bnez    $7,bad
        move    $17,$2
        beqz    $3,wait_fpe
        nop
        li      $8,0x3f800000
        mtc1    $8,$f0
        mtc1    $zero,$f2
        li      $8,0x400
        ctc1    $8,$31
        nop
        nop
        div.s   $f4,$f0,$f2
        nop
        b       bad
        nop
wait_fpe:
        move    $4,$zero
        move    $5,$17
        addiu   $6,$sp,64
        li      $7,1
        li      $2,SYS_waitsys
        syscall
        bnez    $7,bad
        nop
        lw      $8,68($sp)
        lw      $9,76($sp)
        lw      $10,84($sp)
        addiu   $8,$8,-2
        sltiu   $8,$8,2         /* CLD_KILLED or CLD_DUMPED */
        beqz    $8,bad
        li      $11,8           /* SIGFPE */
        bne     $9,$17,bad
        nop
        bne     $10,$11,bad
        nop
        la      $5,fpe
        li      $6,fpe_end-fpe
        jal     print
        nop
        li      $4,0
done:
        li      $2,SYS_exit
        syscall
        break
bad:
        la      $5,fail
        li      $6,fail_end-fail
        jal     print
        nop
        b       done
        li      $4,1
print:
        move    $4,$16
        li      $2,SYS_write
        syscall
        jr      $31
        nop
        .end _start
        .section .rodata
console:.asciz "/dev/console"
rootfile: .asciz "/roprobe"
tmpfile:  .asciz "/tmp/probe"
varfile:  .asciz "/var/tmp/probe"
probe: .ascii "IP63"
volumes: .ascii "IP63 EROFS and RAM EFS PASS\n"
volumes_end:
banner: .ascii "IP63 O32 write OK\n"
banner_end:
pass:   .ascii "IP63 O32 fork wait COP1 PASS\n"
pass_end:
fpe:    .ascii "IP63 SIGFPE PASS\n"
fpe_end:
fail:   .ascii "IP63 O32 FAIL\n"
fail_end:
