/* Conservative whole-cache synchronization for a uniprocessor.
 * No DMA is active. Never discard a dirty line on a partial-page request. */
        .text
        .set noreorder
        .globl flush_cache
        .globl clean_icache
        .globl clean_dcache
        .globl __icache_inval
        .globl dki_dcache_inval
        .globl dki_dcache_wbinval
        .globl dki_dcache_wb
        .ent flush_cache
clean_icache:
clean_dcache:
__icache_inval:
dki_dcache_inval:
dki_dcache_wbinval:
dki_dcache_wb:
flush_cache:
        lui     $8,0x8000
        addiu   $9,$8,8192
1:      cache   1,0($8)
        addiu   $8,$8,16
        bne     $8,$9,1b
        nop
        sync
        lui     $8,0x8000
        addiu   $9,$8,16384
2:      cache   0,0($8)
        addiu   $8,$8,32
        bne     $8,$9,2b
        nop
        sync
        jr      $31
        nop
        .end flush_cache

        .globl n64_pi_sync
        .ent n64_pi_sync
n64_pi_sync:
        sync
        jr      $31
        nop
        .end n64_pi_sync

        .globl n64_pi_lock
        .ent n64_pi_lock
n64_pi_lock:
        mfc0    $2,$12
        /* VEC_tlbmiss can set IE during a PI transfer. Mask IM too. */
        li      $8,0xffff00fe
        and     $8,$8,$2
        mtc0    $8,$12
        nop
        nop
        nop
        jr      $31
        nop
        .end n64_pi_lock

        .globl n64_pi_unlock
        .ent n64_pi_unlock
n64_pi_unlock:
        sync
        mtc0    $4,$12
        nop
        nop
        nop
        jr      $31
        nop
        .end n64_pi_unlock
