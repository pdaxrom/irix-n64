#include "../../n64/common/cache-aliases.inc"
        sync
        lui     $8,0xb003
        li      $9,3
        sw      $9,0x24($8)
        sync
        jr      $31
        nop
        .end flush_cache
