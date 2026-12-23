/* Early boot needs a small reader before VM or the ROMFS VFS is available. */
#include "cart.h"
#include "bootenv.h"
#define SECTOR 4096u
#define ROUND_SECTOR(n) (((n) + 4095u) & ~4095u)
#define MAX_BYTES (128u << 20)
#define INDEX_SIZE 1024u
#define STRIDE (MAX_BYTES / SECTOR / INDEX_SIZE)
unsigned ip64_root_bytes;
unsigned ip64_root_slot, ip64_root_first, ip64_rom_size, ip64_fw_size;
const unsigned char *ip64_rom_map;
static unsigned data_start, limit, map;
static unsigned short sectors[INDEX_SIZE];

struct cursor {
    unsigned base;
    unsigned char links[256];
};

static unsigned
le32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}

static unsigned
be32(const unsigned char *p)
{
    return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static unsigned
next_sector(struct cursor *c, unsigned s)
{
    unsigned addr = map + 2 * s;
    unsigned base = addr & ~255u;
    unsigned char *p = c->links + (addr & 255);
    if (s < data_start || s >= limit) return 0;
    /* The VFS may be rewriting the flash map sector. The root chain
     * stays pinned in its original slots for the life of this boot. */
    if (ip64_rom_map)
        return ip64_rom_map[2*s] | ip64_rom_map[2*s+1] << 8;
    if (base != c->base) {
        if (!ip64_flash_read(base, c->links, sizeof(c->links))) return 0;
        c->base = base;
    }
    return p[0] | p[1] << 8;
}

/* Larger roots need a sparse index. Keep this frame off the common
 * process stack when all sector numbers fit in the boot-time index. */
static int
read_sparse(unsigned offset, unsigned char *dst, unsigned len)
{
    struct cursor c;
    unsigned s, n, i, within;
    c.base = 0;
    i = offset / SECTOR;
    s = sectors[i / STRIDE];
    for (i %= STRIDE; i; --i) s = next_sector(&c, s);
    within = offset % SECTOR;
    while (len) {
        n = SECTOR - within;
        if (n > len) n = len;
        if (s < data_start || s >= limit ||
            !ip64_flash_read(s * SECTOR + within, dst, n)) return 0;
        dst += n;
        len -= n;
        within = 0;
        if (len) s = next_sector(&c, s);
    }
    return 1;
}

int
ip64_root_read(unsigned offset, unsigned char *dst, unsigned len)
{
    if (!ip64_root_bytes || offset > ip64_root_bytes ||
        len > ip64_root_bytes - offset) return 0;
    if (!len) return 1;
    if (ip64_root_bytes > INDEX_SIZE * SECTOR)
        return read_sparse(offset, dst, len);
    while (len) {
        unsigned s = sectors[offset / SECTOR];
        unsigned within = offset % SECTOR;
        unsigned n = SECTOR - within;
        if (n > len) n = len;
        if (s < data_start || s >= limit ||
            !ip64_flash_read(s * SECTOR + within, dst, n)) return 0;
        dst += n;
        offset += n;
        len -= n;
    }
    return 1;
}

int
ip64_root_probe(void)
{
    return ip64_root_probe_path(IP64_DEFAULT_ROOT);
}

int
ip64_root_probe_path(const char *path)
{
    unsigned fw, size, base, list, pos, s, next, bytes, count, i, magic;
    unsigned parent = 0, seen = 1, len;
    unsigned char entry[64];
    struct cursor c;
    ip64_root_bytes = 0;
    ip64_rom_map = 0;
    if (!path) return 0;
    for (i = 0; i < 8; i++)
        if (path[i] != "romfs://"[i]) return 0;
    path += 8;
    size = ip64_flash_info(&fw);
    if (size < (2u << 20) || size > MAX_BYTES || !fw || fw >= size) return 0;
    base = (fw + 32767) & ~32767u;
    limit = size / SECTOR;
    list = ROUND_SECTOR((size >> 20) * 64);
    map = base + list;
    data_start = (map + ROUND_SECTOR(2 * limit)) / SECTOR;
    if (data_start >= limit) return 0;
    for (;;) {
        for (len = 0; path[len] && path[len] != '/'; ++len)
            if (len >= 53) return 0;
        if (!len || (path[0] == '.' && (len == 1 ||
            (len == 2 && path[1] == '.')))) return 0;
        for (pos = base + 3 * 64; pos < map; pos += 64) {
            if (!ip64_flash_read(pos, entry, sizeof(entry))) return 0;
            if (entry[0] >= 0xfe) continue;
            if ((entry[55] & 15) != parent || entry[len]) continue;
            for (i = 0; i < len && entry[i] == path[i]; i++) {}
            if (i == len) break;
        }
        if (pos == map) return 0;
        if (!path[len]) break;
        if ((entry[54] >> 3) != 3) return 0;
        parent = entry[55] >> 4;
        if (seen & (1u << parent)) return 0;
        seen |= 1u << parent;
        path += len + 1;
    }
    if ((entry[54] >> 3) != 31) return 0;
    s = le32(entry + 56);
    bytes = le32(entry + 60);
    if (bytes < 1024 || (bytes & 511) || bytes > size) return 0;
    count = ROUND_SECTOR(bytes) / SECTOR;
    if (count > limit - data_start) return 0;
    c.base = 0;
    for (i = 0; i < count; i++) {
        if (s < data_start || s >= limit) return 0;
        if (count <= INDEX_SIZE) sectors[i] = s;
        else if (!(i % STRIDE)) sectors[i / STRIDE] = s;
        next = next_sector(&c, s);
        if ((next == s) != (i + 1 == count)) return 0;
        s = next;
    }
    if (!ip64_flash_read(sectors[0] * SECTOR + 512, entry, 32)) return 0;
    magic = be32(entry + 28);
    if ((magic != 0x072959 && magic != 0x07295a) ||
        !be32(entry) || be32(entry) > bytes / 512) return 0;
    ip64_root_slot = (pos - base) / 64;
    ip64_root_first = sectors[0];
    ip64_rom_size = size;
    ip64_fw_size = fw;
    ip64_root_bytes = bytes;
    return 1;
}
