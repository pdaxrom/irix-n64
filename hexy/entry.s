/* Static O32 image loaded by HexyCore BIOS. Arguments survive until C
 * has made a private copy. No firmware callbacks after this point. */
#include "ml/ml.h"
        .text
        .set noreorder
        .set noat
        .globl ip63_start
        .ent ip63_start
ip63_start:
        la      $28,_gp
        lui     $29,0x8002
        addiu   $29,$29,-2048  /* below bootinfo at 0x8001fc00 */
        jal     ip63_boot
        nop
        beqz    $2,ip63_stop
        nop
#ifndef EARLY_ONLY
        li      $4,1
        la      $5,ip63_argv
        la      $6,ip63_environ
        lw      $29,eintstack
        nop
        addiu   $29,$29,-96
        jal     mlsetup
        nop
        beqz    $2,ip63_stop
        nop
        move    $29,$2
        li      $2,PDA_CURKERSTK
        sb      $2,VPDA_KSTACK($0)
        jal     main
        nop
#endif
        .globl ip63_stop
ip63_stop:
        b       ip63_stop
        nop
        .end ip63_start

        .globl ip63_vectors_ready
        .ent ip63_vectors_ready
ip63_vectors_ready:
        sync
        lui     $8,0xb003
        li      $9,3
        sw      $9,0x24($8)
        mtc0    $0,$12         /* clear BEV, keep interrupts off */
        nop
        nop
        nop
        jr      $31
        nop
        .end ip63_vectors_ready

        /* No user mappings yet. Use distinct unmapped VPN2s like ReBSD. */
#include "../n64/common/tlb-entry.inc"

        .globl ip63_cp0_ok
        .ent ip63_cp0_ok
ip63_cp0_ok:
        .set noreorder
        mfc0    $8,$15
        mfc0    $9,$16
        mfc0    $10,$12
        xori    $8,$8,0x400
        andi    $9,$9,0x8007
        xori    $9,$9,0x8003
        lui     $11,0x0040
        xor     $10,$10,$11
        or      $8,$8,$9
        or      $8,$8,$10
        sltiu   $2,$8,1
        jr      $31
        nop
        .end ip63_cp0_ok
