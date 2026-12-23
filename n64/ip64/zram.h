/* IP64 swap slots are owned by IRIX from sm_alloc to sm_free.
 * The block device supplies a size and a vnode. Only sm_swap can access
 * the payload. Never copy a page into the filesystem buffer cache. */
#if IP64_ZRAM_KB < 4 || IP64_ZRAM_KB > 8192 || IP64_ZRAM_KB % 4
#error ZRAM_KB must be a multiple of 4 from 4 through 8192
#endif
#if IP64_ZRAM_LIMIT_KB < 4 || IP64_ZRAM_LIMIT_KB > IP64_ZRAM_KB || IP64_ZRAM_LIMIT_KB % 4
#error ZRAM_LIMIT_KB must be a multiple of 4 between 4 and ZRAM_KB
#endif
#define Z_BYTES (IP64_ZRAM_KB * 1024)
#define Z_SLOTS (Z_BYTES / NBPC)
#define Z_LIMIT (IP64_ZRAM_LIMIT_KB * 1024 / NBPC)

/* Keep these counters together for the ares memory probe. */
struct ip64_zstats {
    unsigned pages, peak_pages, slots, peak_slots;
    unsigned writes, reads, frees, failures, full, deferred;
} ip64_zstats;

static char *zpages[Z_LIMIT];
enum { Z_EMPTY, Z_PENDING, Z_STORED };
static unsigned char zstate[Z_SLOTS];
VC_STORE(zstore, Z_BYTES, Z_LIMIT, zpages, &ip64_zstats.pages);

/* Called after swapfind and before IRIX commits the bitmap bit. When the
 * allocator is empty, let sm_alloc try another device or reclaim pages.
 * Count pending handles separately so an intervening discard cannot
 * release a page promised to a writer. Never wait for vhand itself. */
int
ip64_zreserve(unsigned index)
{
    int error;
    if (index >= Z_SLOTS || zstate[index] != Z_EMPTY) return 0;
    error = vc_grow(&zstore, zstore.used_units + VC_PER_PAGE);
    if (error) {
        if (error == ENOSPC) ++ip64_zstats.full;
        else ++ip64_zstats.deferred;
        return 0;
    }
    ++zstore.pending;
    zstate[index] = Z_PENDING;
    if (ip64_zstats.pages > ip64_zstats.peak_pages)
        ip64_zstats.peak_pages = ip64_zstats.pages;
    return 1;
}

/* A successful swap-in does not relinquish the backing copy. IRIX can
 * keep it across fork and clean eviction. Only discard released handles. */
void
ip64_zdiscard(unsigned first, unsigned count)
{
    int s = splhi();
    while (count-- && first < Z_SLOTS) {
        if (zstate[first] == Z_PENDING) --zstore.pending;
        else if (zstate[first] == Z_STORED) {
            unsigned block = first * (NBPC / RAMCOMP_BLOCK_BYTES);
            unsigned end = block + NBPC / RAMCOMP_BLOCK_BYTES;
            for (; block < end; ++block) {
                vc_trim(&zstore, block, 0);
                zstore.length[block] = 0;
            }
            --ip64_zstats.slots;
            ++ip64_zstats.frees;
        }
        zstate[first] = Z_EMPTY;
        ++first;
    }
    vc_release(&zstore);
    splx(s);
}

int
ip64_zio(unsigned index, char *page, int reading)
{
    int error, s;
    if (index >= Z_SLOTS) return EIO;
    s = splhi();
    if (zstate[index] != (reading ? Z_STORED : Z_PENDING)) {
        splx(s);
        return EIO;
    }
    /* vhand passes a K0 alias of a potentially differently colored page. */
    flush_cache();
    if (!reading) --zstore.pending;
    error = vc_io(&zstore, index * NBPC, page, NBPC, reading);
    flush_cache();
    if (error) {
        if (!reading) zstate[index] = Z_EMPTY;
        ++ip64_zstats.failures;
    }
    else if (reading) ++ip64_zstats.reads;
    else {
        ++ip64_zstats.writes;
        ++ip64_zstats.slots;
        zstate[index] = Z_STORED;
        if (ip64_zstats.slots > ip64_zstats.peak_slots)
            ip64_zstats.peak_slots = ip64_zstats.slots;
    }
    splx(s);
    return error;
}
