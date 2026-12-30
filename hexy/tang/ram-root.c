/* Link only into the HG test ELF. All SD reads still use the released
 * IP63 SPI path. This kernel has no block write or remount capability. */
struct run { unsigned start, source, count; };
extern const struct { unsigned count; struct run runs[]; } ram_root;
extern int __real_ip63_disk_read(unsigned, unsigned char *, unsigned);
#define RAM 0x80000000u
#define SECTORS (1u << 21)
int ip63_disk_writable(void) { return 0; }
int ip63_disk_write(unsigned block, const unsigned char *src, unsigned bytes) { return -1; }

int __wrap_ip63_disk_read(unsigned block, unsigned char *dst, unsigned bytes)
{
    unsigned lo = 0, hi = ram_root.count;
    const unsigned char *data = (const unsigned char *)(ram_root.runs + hi);
    if (!hi || bytes % 512 || block >= SECTORS || bytes / 512 > SECTORS - block)
        return -1;
    while (lo + 1 < hi) {
        unsigned mid = (lo + hi) / 2;
        if (ram_root.runs[mid].start <= block) lo = mid;
        else hi = mid;
    }
    while (bytes) {
        if (lo >= ram_root.count) return -1;
        const struct run *r = &ram_root.runs[lo++];
        unsigned offset = block - r->start;
        if (offset >= r->count) return -1;
        unsigned size = (r->count - offset) * 512, src = r->source + offset;
        if (size > bytes) size = bytes;
        if (src & RAM) {
            const unsigned char *p = data + (src & ~RAM) * 512;
            for (unsigned i = 0; i < size; ++i) dst[i] = p[i];
        } else {
            int status = __real_ip63_disk_read(src, dst, size);
            if (status) return status;
        }
        block += size / 512;
        bytes -= size;
        dst += size;
    }
    return 0;
}
