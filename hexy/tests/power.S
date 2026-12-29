/* Verilator only. Enter the production mdboot() with a zeroed UP PDA.
 * The dual-order ROM starts LE, switches to BE for IRIX and only sees
 * the LE path a second time after a board reset. */
        .set noreorder
        .text
        .globl _start
_start:
        lui     $8,0xb000
        lw      $9,8($8)
        lui     $10,0xa001
        srl     $9,$9,20
        andi    $9,$9,3
        bnez    $9,irix
        nop
        lw      $9,0($10)
        nop
        bnez    $9,again
        nop
        li      $9,0x48584533
        sw      $9,28($8)
wait:
        b       wait
        nop
again:
        /* Only the test DDR model retains this marker across reset. */
        .irp    byte,76,69,45,82,79,77
1:      lw      $9,0($8)
        nop
        andi    $9,$9,1
        beqz    $9,1b
        li      $9,\byte
        sw      $9,4($8)
        .endr
        b       wait
        nop
irix:
        li      $9,-1
        sw      $9,0($10)
        li      $28,KERNEL_GP
        li      $29,0x82ffffe0
        la      $25,ip63_tlb_init
        jalr    $25
        nop
        /* Wire VPDA (0xffffa000) to a page above the kernel. */
        li      $8,0xffffa000
        li      $9,0x000bc01f       /* PA 0x02f00000 */
        li      $10,1
        mtc0    $0,$0
        mtc0    $8,$10
        mtc0    $9,$2
        mtc0    $10,$3
        nop
        nop
        tlbwi
        nop
        nop
        sw      $8,masterpda
        sw      $10,ip63_video_private
        lw      $8,io_halt
        la      $9,hxhalt
        bne     $8,$9,wait
        nop
        li      $4,BOOT_FUNC
        move    $5,$0
        la      $25,mdboot
        jr      $25
        nop
