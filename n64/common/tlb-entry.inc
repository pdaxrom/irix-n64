/* Early TLB, wired PDA and exception handoff, before the IRIX vectors. */
#include "board-names.h"
        .globl IP_BOOT(tlb_init)
        .ent IP_BOOT(tlb_init)
IP_BOOT(tlb_init):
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
        .end IP_BOOT(tlb_init)

        .globl IP_BOOT(break_test)
        .ent IP_BOOT(break_test)
IP_BOOT(break_test):
        break   7
        jr      $31
        nop
        .end IP_BOOT(break_test)

        /* First read of IRIX PDAPAGE must trigger a real refill. */
        .globl IP_BOOT(pda_load)
        .ent IP_BOOT(pda_load)
IP_BOOT(pda_load):
        lw      $2,0($4)
        nop
        jr      $31
        nop
        .end IP_BOOT(pda_load)

        /* Verify the wired pair and its page mask without changing its ASID. */
        .globl IP_BOOT(pda_check)
        .ent IP_BOOT(pda_check)
IP_BOOT(pda_check):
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
#ifdef IP63
        li      $9,-((-KPTEBASE)<<(KPTE_TLBPRESHIFT+PGSHFTFCTR))
#else
        dli     $9,-((-KPTEBASE)<<(KPTE_TLBPRESHIFT+PGSHFTFCTR))
#endif
        mtc0    $9,$4
        nop
        nop
        nop
        jr      $31
        nop
        .end IP_BOOT(pda_check)

        /* The low vectors set k1 to the vector offset. Preserve all other
         * registers until we decide that a fault cannot be resumed.
         * KSEG1+0x400 is reserved for the exception record and probe state.
         */
        .globl IP_BOOT(exception)
        .ent IP_BOOT(exception)
IP_BOOT(exception):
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
        beqz    $27,IP_BOOT(fault)
        lw      $27,0x404($26)
        nop
        bltz    $27,IP_BOOT(fault)  /* never skip a delay-slot fault */
        andi    $27,$27,124
        xori    $27,$27,36     /* ExcCode 9, breakpoint */
        bnez    $27,IP_BOOT(refill)
        nop
        lw      $27,0x408($26)
        la      $26,IP_BOOT(break_test)
        bne     $26,$27,IP_BOOT(fault)
        nop
        addiu   $27,$27,4
        mtc0    $27,$14
        lui     $26,0xa000
        li      $27,1
        sw      $27,0x414($26)
        b       IP_BOOT(resume)
        nop
IP_BOOT(refill):
        lw      $27,0x404($26)
        nop
        andi    $27,$27,124
        xori    $27,$27,8      /* ExcCode must be TLBL (2) */
        bnez    $27,IP_BOOT(fault)
        nop
        lw      $27,0x408($26)
        la      $26,IP_BOOT(pda_load)
        bne     $26,$27,IP_BOOT(fault)
        nop
        lui     $26,0xa000
        lw      $27,0x40c($26)
        li      $26,-24576     /* 0xffffa000, IRIX o32 PDAPAGE */
        bne     $26,$27,IP_BOOT(fault)
        nop
        lui     $26,0xa000
        lw      $27,0x418($26) /* one-shot EntryLo0, prepared by C */
        nop
        beqz    $27,IP_BOOT(fault)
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
IP_BOOT(resume):
        sync
#ifdef IP63
        .word 0x42000018       /* eret under -mips2 */
#else
        eret
#endif
        nop
IP_BOOT(fault):
        lui     $29,0x8000
        addiu   $29,$29,0x3fe0 /* emergency stack below kernel */
        la      $28,_gp
        jal     IP_BOOT(report_fault)
        nop
        .globl IP_BOOT(fatal_stop)
IP_BOOT(fatal_stop):
        b       IP_BOOT(fatal_stop)
        nop
        .end IP_BOOT(exception)
