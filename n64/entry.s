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
#include "common/tlb-entry.inc"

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
