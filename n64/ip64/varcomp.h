/* ReBSD's block codec with sparse, page-backed storage for the IP64 /var.
 * The first two pages belong to the EFS formatter and remain uncompressed.
 * Called at splhi on a uniprocessor. No sleeping allocations or stack buffers. */
#define RAMCOMP_CODEC_ONLY
#include <disk/ramcomp.c>

#define VC_START (2 * NBPC)
#define VC_BLOCKS ((VAR_BYTES - VC_START) / RAMCOMP_BLOCK_BYTES)
#define VC_UNITS (RAMCOMP_BLOCK_BYTES / RAMCOMP_UNIT_BYTES)
#define VC_PER_PAGE (NBPC / RAMCOMP_UNIT_BYTES)
#if VC_BLOCKS * VC_UNITS > 65535 || NBPC % RAMCOMP_UNIT_BYTES
#error Unsupported /var compression geometry
#endif

static struct ramcomp codec;
static unsigned short length[VC_BLOCKS];
static unsigned char checksum[VC_BLOCKS];
/* Logical units can be scattered. Physical units always form a dense prefix.
 * On shrink, move the last unit into the hole and update its owner's slot. */
static unsigned short slot[VC_BLOCKS * VC_UNITS], owner[VC_BLOCKS * VC_UNITS];
static unsigned used_units;

static unsigned
vc_units(unsigned n)
{
    return (n + RAMCOMP_UNIT_BYTES - 1) / RAMCOMP_UNIT_BYTES;
}

static char *
vc_address(unsigned unit)
{
    return pages[2 + unit / VC_PER_PAGE] + (unit % VC_PER_PAGE) * RAMCOMP_UNIT_BYTES;
}

static void
vc_release(void)
{
    unsigned keep = 2 + (used_units + VC_PER_PAGE - 1) / VC_PER_PAGE;
    while (ip64_var_pages > keep) {
        unsigned page = --ip64_var_pages;
        kmem_free(pages[page], NBPC);
        pages[page] = 0;
    }
}

/* Reserve space for an incompressible write before replacing any block. */
static int
vc_reserve(unsigned offset, unsigned count)
{
    unsigned first = offset / RAMCOMP_BLOCK_BYTES;
    unsigned last = (offset + count - 1) / RAMCOMP_BLOCK_BYTES;
    unsigned i, need = used_units;
    for (i = first; i <= last; ++i)
        need += VC_UNITS - vc_units(length[i]);
    while ((ip64_var_pages - 2) * VC_PER_PAGE < need) {
        char *p = kmem_alloc(NBPC, KM_NOSLEEP);
        if (!p) return ENOMEM;
        pages[ip64_var_pages++] = p;
    }
    return 0;
}

static int
vc_read(unsigned block)
{
    unsigned n = length[block], i;
    u_char *dst = n == RAMCOMP_BLOCK_BYTES ? codec.rc_block : codec.rc_comp;
    if (!n) {
        bzero(codec.rc_block, RAMCOMP_BLOCK_BYTES);
        return 0;
    }
    if (n > RAMCOMP_BLOCK_BYTES) return EIO;
    for (i = 0; i < vc_units(n); ++i) {
        unsigned unit = slot[block * VC_UNITS + i];
        if (unit >= used_units) return EIO;
        bcopy(vc_address(unit), dst + i * RAMCOMP_UNIT_BYTES, RAMCOMP_UNIT_BYTES);
    }
    if (dst == codec.rc_comp && ramcomp_decompress(dst, n, codec.rc_block))
        return EIO;
    return ramcomp_checksum(codec.rc_block) == checksum[block] ? 0 : EIO;
}

static void
vc_write(unsigned block, const u_char *src)
{
    unsigned n = 0, old = vc_units(length[block]), base = block * VC_UNITS;
    unsigned i, units;
    if (!ramcomp_is_zero(src)) {
        checksum[block] = ramcomp_checksum(src);
        n = ramcomp_compress(&codec, src, codec.rc_comp);
        if (n && vc_units(n) < VC_UNITS) src = codec.rc_comp;
        else n = RAMCOMP_BLOCK_BYTES;
    }
    units = vc_units(n);
    while (old > units) {
        unsigned hole = slot[base + --old];
        if (hole != --used_units) {
            bcopy(vc_address(used_units), vc_address(hole), RAMCOMP_UNIT_BYTES);
            owner[hole] = owner[used_units];
            slot[owner[hole]] = hole;
        }
    }
    for (i = 0; i < units; ++i) {
        if (i >= old) {
            slot[base + i] = used_units;
            owner[used_units++] = base + i;
        }
        bcopy(src + i * RAMCOMP_UNIT_BYTES, vc_address(slot[base + i]), RAMCOMP_UNIT_BYTES);
    }
    length[block] = n;
}

static int
vc_io(unsigned offset, char *data, unsigned count, int read)
{
    int error = 0;
    if (!read) error = vc_reserve(offset, count);
    while (!error && count) {
        unsigned block = offset / RAMCOMP_BLOCK_BYTES;
        unsigned at = offset % RAMCOMP_BLOCK_BYTES;
        unsigned n = MIN(count, RAMCOMP_BLOCK_BYTES - at);
        if (read || n < RAMCOMP_BLOCK_BYTES) {
            error = vc_read(block);
            if (error) break;
            if (read) bcopy(codec.rc_block + at, data, n);
            else {
                bcopy(data, codec.rc_block + at, n);
                vc_write(block, codec.rc_block);
            }
        } else vc_write(block, (const u_char *)data);
        data += n;
        offset += n;
        count -= n;
    }
    if (!read) vc_release();
    return error;
}
