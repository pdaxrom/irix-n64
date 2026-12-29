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
