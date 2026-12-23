/* Sparse stores for /var and swap. Serialize access to the shared ReBSD
 * codec at splhi on the uniprocessor. All allocations must be nonblocking. */
#define RAMCOMP_CODEC_ONLY
#include <disk/ramcomp.c>

#define VC_UNITS (RAMCOMP_BLOCK_BYTES / RAMCOMP_UNIT_BYTES)
#define VC_PER_PAGE (NBPC / RAMCOMP_UNIT_BYTES)
#if NBPC % RAMCOMP_BLOCK_BYTES || RAMCOMP_BLOCK_BYTES % RAMCOMP_UNIT_BYTES
#error Unsupported compression geometry
#endif

static struct ramcomp codec;

struct vc_store {
    char **pages;
    unsigned *allocated;
    unsigned bytes, limit, used_units, pending;
    unsigned short *length, *slot, *owner;
    unsigned char *checksum;
};

/* Only the index is fixed. The reverse map scales with the physical limit. */
#define VC_STORE(name, size, count, array, allocated) \
    static unsigned short name##_length[(size) / RAMCOMP_BLOCK_BYTES]; \
    static unsigned short name##_slot[(size) / RAMCOMP_UNIT_BYTES]; \
    static unsigned short name##_owner[(count) * VC_PER_PAGE]; \
    static unsigned char name##_checksum[(size) / RAMCOMP_BLOCK_BYTES]; \
    static struct vc_store name = { array, allocated, size, count, 0, 0, \
        name##_length, name##_slot, name##_owner, name##_checksum }

static unsigned
vc_units(unsigned n)
{
    return (n + RAMCOMP_UNIT_BYTES - 1) / RAMCOMP_UNIT_BYTES;
}

static char *
vc_address(struct vc_store *pool, unsigned unit)
{
    return pool->pages[unit / VC_PER_PAGE] + (unit % VC_PER_PAGE) * RAMCOMP_UNIT_BYTES;
}

static void
vc_release(struct vc_store *pool)
{
    unsigned keep = pool->pending + (pool->used_units + VC_PER_PAGE - 1) / VC_PER_PAGE;
    while (*pool->allocated > keep) {
        unsigned page = --*pool->allocated;
        kmem_free(pool->pages[page], NBPC);
        pool->pages[page] = 0;
    }
}

static int
vc_grow(struct vc_store *pool, unsigned need)
{
    need += pool->pending * VC_PER_PAGE;
    if (need > pool->limit * VC_PER_PAGE) return ENOSPC;
    while (*pool->allocated * VC_PER_PAGE < need) {
        char *p = kmem_alloc(NBPC, KM_NOSLEEP);
        if (!p) return ENOMEM;
        pool->pages[(*pool->allocated)++] = p;
    }
    return 0;
}

/* Reserve space for an incompressible write before replacing any block. */
static int
vc_reserve(struct vc_store *pool, unsigned offset, unsigned count)
{
    unsigned first = offset / RAMCOMP_BLOCK_BYTES;
    unsigned last = (offset + count - 1) / RAMCOMP_BLOCK_BYTES;
    unsigned i, need = pool->used_units;
    for (i = first; i <= last; ++i)
        need += VC_UNITS - vc_units(pool->length[i]);
    return vc_grow(pool, need);
}

static int
vc_read(struct vc_store *pool, unsigned block)
{
    unsigned n = pool->length[block], i;
    u_char *dst = n == RAMCOMP_BLOCK_BYTES ? codec.rc_block : codec.rc_comp;
    if (!n) {
        bzero(codec.rc_block, RAMCOMP_BLOCK_BYTES);
        return 0;
    }
    if (n > RAMCOMP_BLOCK_BYTES) return EIO;
    for (i = 0; i < vc_units(n); ++i) {
        unsigned unit = pool->slot[block * VC_UNITS + i];
        if (unit >= pool->used_units) return EIO;
        bcopy(vc_address(pool, unit), dst + i * RAMCOMP_UNIT_BYTES, RAMCOMP_UNIT_BYTES);
    }
    if (dst == codec.rc_comp && ramcomp_decompress(dst, n, codec.rc_block))
        return EIO;
    return ramcomp_checksum(codec.rc_block) == pool->checksum[block] ? 0 : EIO;
}

/* Fill holes from the tail. The reverse index keeps all remaining pages dense. */
static void
vc_trim(struct vc_store *pool, unsigned block, unsigned units)
{
    unsigned old = vc_units(pool->length[block]), base = block * VC_UNITS;
    while (old > units) {
        unsigned hole = pool->slot[base + --old];
        if (hole != --pool->used_units) {
            bcopy(vc_address(pool, pool->used_units), vc_address(pool, hole), RAMCOMP_UNIT_BYTES);
            pool->owner[hole] = pool->owner[pool->used_units];
            pool->slot[pool->owner[hole]] = hole;
        }
    }
}

static void
vc_write(struct vc_store *pool, unsigned block, const u_char *src)
{
    unsigned n = 0, old = vc_units(pool->length[block]), base = block * VC_UNITS;
    unsigned i, units;
    if (!ramcomp_is_zero(src)) {
        pool->checksum[block] = ramcomp_checksum(src);
        n = ramcomp_compress(&codec, src, codec.rc_comp);
        if (n && vc_units(n) < VC_UNITS) src = codec.rc_comp;
        else n = RAMCOMP_BLOCK_BYTES;
    }
    units = vc_units(n);
    if (old > units) vc_trim(pool, block, units);
    for (i = 0; i < units; ++i) {
        if (i >= old) {
            pool->slot[base + i] = pool->used_units;
            pool->owner[pool->used_units++] = base + i;
        }
        bcopy(src + i * RAMCOMP_UNIT_BYTES, vc_address(pool, pool->slot[base + i]), RAMCOMP_UNIT_BYTES);
    }
    pool->length[block] = n;
}

static int
vc_io(struct vc_store *pool, unsigned offset, char *data, unsigned count, int read)
{
    int error = 0;
    if (!count) return 0;
    if (offset >= pool->bytes || count > pool->bytes - offset) return EIO;
    if (!read) error = vc_reserve(pool, offset, count);
    while (!error && count) {
        unsigned block = offset / RAMCOMP_BLOCK_BYTES;
        unsigned at = offset % RAMCOMP_BLOCK_BYTES;
        unsigned n = MIN(count, RAMCOMP_BLOCK_BYTES - at);
        if (read || n < RAMCOMP_BLOCK_BYTES) {
            error = vc_read(pool, block);
            if (error) break;
            if (read) bcopy(codec.rc_block + at, data, n);
            else {
                bcopy(data, codec.rc_block + at, n);
                vc_write(pool, block, codec.rc_block);
            }
        } else vc_write(pool, block, (const u_char *)data);
        data += n;
        offset += n;
        count -= n;
    }
    if (!read) vc_release(pool);
    return error;
}
