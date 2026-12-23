/* VR4300, big-endian o32. IPL3 has already loaded the kernel into RDRAM. */
#include "ml/ml.h"
        .text
        .set noreorder
        .set noat
        .globl n64_start
        .ent n64_start
n64_start:
        lui     $8,0x0040      /* BEV until all low vectors are coherent */
        mtc0    $8,$12
        nop
        nop
        nop
        la      $8,n64_cache_reset
        lui     $9,0x2000
        or      $8,$8,$9       /* execute through uncached KSEG1 */
        jr      $8
        nop

n64_cache_reset:
        /* No stack or dirty kernel lines yet. Invalidate all direct-mapped tags. */
        mtc0    $0,$28
        mtc0    $0,$29
        lui     $8,0x8000
        addiu   $9,$8,8192
        addiu   $10,$8,16384
n64_d_tags:
        cache   9,0($8)
        addiu   $8,$8,16
        bne     $8,$9,n64_d_tags
        nop
        lui     $8,0x8000
n64_i_tags:
        cache   8,0($8)
        addiu   $8,$8,32
        bne     $8,$10,n64_i_tags
        nop
        sync
        mfc0    $8,$16
        nop
        ori     $8,$8,7
        xori    $8,$8,4        /* Config.K0 = 3, cacheable noncoherent */
        mtc0    $8,$16
        nop
        nop
        nop
        la      $8,n64_cached
        jr      $8
        nop
n64_cached:
        /* No RCP device is active yet. MI_MASK uses clear/set pairs. */
        lui     $8,0xa430
        li      $9,0x0555
        sw      $9,12($8)
        sync
        mtc0    $0,$13
        la      $28,_gp
        lw      $29,eintstack
        nop
        addiu   $29,$29,-96
        move    $4,$0
        move    $5,$0
        move    $6,$0
        jal     mlsetup
        nop
        beqz    $2,n64_stop
        nop
        move    $29,$2
        li      $2,PDA_CURKERSTK
        sb      $2,VPDA_KSTACK($0)
        jal     main
        nop
        .globl n64_stop
n64_stop:
        b       n64_stop
        nop
        .end n64_start

        .globl n64_uart_write
        .ent n64_uart_write
n64_uart_write:
        lui     $8,0xbfd0
        sw      $4,0x1004($8)
        lw      $8,0x1000($8)  /* drain the PI write */
        jr      $31
        nop
        .end n64_uart_write

        .globl n64_uart_control
        .ent n64_uart_control
n64_uart_control:
        lui     $8,0xbfd0
        sw      $4,0x1000($8)
        lw      $8,0x1000($8)
        jr      $31
        nop
        .end n64_uart_control

        .globl n64_vectors_ready
        .ent n64_vectors_ready
n64_vectors_ready:
        sync
        lui     $8,0x8000
        cache   16,0($8)
        cache   16,128($8)
        cache   16,256($8)
        cache   16,384($8)
        cache   16,512($8)
        sync
        mtc0    $0,$12         /* clear BEV, keep interrupts off */
        nop
        nop
        nop
        jr      $31
        nop
        .end n64_vectors_ready

        /* No user mappings yet. Use distinct unmapped VPN2s like ReBSD. */
        .globl n64_tlb_init
        .ent n64_tlb_init
n64_tlb_init:
        mtc0    $0,$6
        mtc0    $0,$5
        mtc0    $0,$2
        mtc0    $0,$3
        move    $8,$0
        lui     $9,0x8000
        li      $10,NTLBENTRIES
1:
        mtc0    $8,$0
        mtc0    $9,$10
        nop
        nop
        nop
        tlbwi
        nop
        nop
        nop
        addiu   $8,$8,1
        bne     $8,$10,1b
        addiu   $9,$9,8192

        /* Read every slot back before allowing the first refill. */
        move    $8,$0
        lui     $9,0x8000
        move    $2,$0
2:
        mtc0    $8,$0
        nop
        nop
        nop
        tlbr
        nop
        nop
        nop
        mfc0    $11,$10
        mfc0    $12,$2
        mfc0    $13,$3
        mfc0    $14,$5
        bne     $11,$9,3f
        or      $12,$12,$13
        or      $12,$12,$14
        bnez    $12,3f
        nop
        addiu   $8,$8,1
        bne     $8,$10,2b
        addiu   $9,$9,8192
        li      $2,1
3:
        mtc0    $0,$10
        nop
        nop
        nop
        jr      $31
        nop
        .end n64_tlb_init

        .globl n64_break_test
        .ent n64_break_test
n64_break_test:
        break   7
        jr      $31
        nop
        .end n64_break_test

        /* First read of IRIX PDAPAGE must trigger a real refill. */
        .globl n64_pda_load
        .ent n64_pda_load
n64_pda_load:
        lw      $2,0($4)
        nop
        jr      $31
        nop
        .end n64_pda_load

        /* Verify the wired pair and its page mask without changing its ASID. */
        .globl n64_pda_check
        .ent n64_pda_check
n64_pda_check:
        mtc0    $0,$0
        nop
        nop
        nop
        tlbr
        nop
        nop
        nop
        mfc0    $8,$6
        mfc0    $9,$10
        mfc0    $10,$2
        mfc0    $11,$3
        mfc0    $12,$5
        mtc0    $0,$10
        xori    $8,$8,1
        addiu   $9,$9,24576
        xor     $10,$10,$4
        xori    $11,$11,1
        or      $8,$8,$9
        or      $8,$8,$10
        or      $8,$8,$11
        or      $8,$8,$12
        sltiu   $2,$8,1
        /* Switch from the single diagnostic pair to the IRIX o32 layout.
         * Context counts 8-byte PTEs. IRIX uses two 4-byte PTEs per pair. */
        li      $8,NWIREDENTRIES
        mtc0    $8,$6
        dli     $9,-((-KPTEBASE)<<(KPTE_TLBPRESHIFT+PGSHFTFCTR))
        mtc0    $9,$4
        nop
        nop
        nop
        jr      $31
        nop
        .end n64_pda_check

        /* The low vectors set k1 to the vector offset. Preserve all other
         * registers until we decide that a fault cannot be resumed.
         * KSEG1+0x400 is reserved for the exception record and probe state.
         */
        .globl n64_exception
        .ent n64_exception
n64_exception:
        lui     $26,0xa000
        sw      $27,0x400($26)
        mfc0    $27,$13
        nop
        sw      $27,0x404($26)
        mfc0    $27,$14
        nop
        sw      $27,0x408($26)
        mfc0    $27,$8
        nop
        sw      $27,0x40c($26)
        mfc0    $27,$12
        nop
        sw      $27,0x410($26)
        lw      $27,0x404($26)
        nop
        andi    $27,$27,124
        beqz    $27,n64_fault
        lw      $27,0x404($26)
        nop
        bltz    $27,n64_fault  /* never skip a delay-slot fault */
        andi    $27,$27,124
        xori    $27,$27,36     /* ExcCode 9, breakpoint */
        bnez    $27,n64_refill
        nop
        lw      $27,0x408($26)
        la      $26,n64_break_test
        bne     $26,$27,n64_fault
        nop
        addiu   $27,$27,4
        mtc0    $27,$14
        lui     $26,0xa000
        li      $27,1
        sw      $27,0x414($26)
        b       n64_resume
        nop
n64_refill:
        lw      $27,0x404($26)
        nop
        andi    $27,$27,124
        xori    $27,$27,8      /* ExcCode must be TLBL (2) */
        bnez    $27,n64_fault
        nop
        lw      $27,0x408($26)
        la      $26,n64_pda_load
        bne     $26,$27,n64_fault
        nop
        lui     $26,0xa000
        lw      $27,0x40c($26)
        li      $26,-24576     /* 0xffffa000, IRIX o32 PDAPAGE */
        bne     $26,$27,n64_fault
        nop
        lui     $26,0xa000
        lw      $27,0x418($26) /* one-shot EntryLo0, prepared by C */
        nop
        beqz    $27,n64_fault
        nop
        sw      $0,0x418($26)
        mtc0    $27,$2
        li      $27,1
        mtc0    $27,$3         /* odd half global, invalid */
        mtc0    $0,$5
        mtc0    $0,$0
        mtc0    $27,$6         /* wire index zero */
        li      $27,-24576
        mtc0    $27,$10
        nop
        nop
        nop
        tlbwi
        nop
        nop
        nop
        mtc0    $0,$10
        nop
        nop
        nop
n64_resume:
        sync
        eret
        nop
n64_fault:
        lui     $29,0x8000
        addiu   $29,$29,0x3fe0 /* emergency stack below kernel */
        la      $28,_gp
        jal     n64_report_fault
        nop
        .globl n64_fatal_stop
n64_fatal_stop:
        b       n64_fatal_stop
        nop
        .end n64_exception

        /* Cache errors cannot safely use the cached stack or UART strings. */
        .globl n64_cache_error
        .ent n64_cache_error
n64_cache_error:
        lui     $26,0xa000
        sw      $27,0x400($26)
        mfc0    $27,$27
        nop
        sw      $27,0x41c($26)
        mfc0    $27,$30
        nop
        sw      $27,0x420($26)
        sync
        .globl n64_cache_stop
n64_cache_stop:
        b       n64_cache_stop
        nop
        .end n64_cache_error
        .set at
        .set reorder
