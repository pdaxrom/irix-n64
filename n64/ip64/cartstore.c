/* Adapter for the same N64cart library used by the manager. Compile this
 * translation unit as big-endian C99 o32. Only expose scalar IDs to IDO.
 * Only writers and catalog operations use the global open-file list. */
#include "cart.h"
#include "cartstore.h"
#include <string.h>
#ifdef __mips__
/* The IRIX kernel exports bcopy and bcmp instead of the libc memory API. */
extern void bcopy(const void *, void *, unsigned);
extern int bcmp(const void *, const void *, unsigned);
void *memcpy(void *d, const void *s, size_t n) { bcopy(s,d,n); return d; }
void *memmove(void *d, const void *s, size_t n) { bcopy(s,d,n); return d; }
void *memset(void *d, int ch, size_t n) {
    unsigned char *p = d;
    while (n--) *p++ = ch;
    return d;
}
void *memchr(const void *s, int ch, size_t n) {
    const unsigned char *p = s;
    for (; n; --n, ++p) if (*p == (unsigned char)ch) return (void *)p;
    return NULL;
}
#define memcmp(a,b,n) bcmp(a,b,n)
#endif
#include <romfs.c>

static romfs_file pinned;
static unsigned char *scratch, *protected_sectors;
static unsigned char pinned_entry[sizeof(romfs_entry)];
static bool mounted, failed;

static int result(unsigned err) {
    switch (err) {
    case ROMFS_NOERR: return CF_OK;
    case ROMFS_ERR_NO_ENTRY: return CF_MISSING;
    case ROMFS_ERR_NO_FREE_ENTRIES:
    case ROMFS_ERR_NO_SPACE:
    case ROMFS_ERR_DIR_LIMIT: return CF_NOSPACE;
    case ROMFS_ERR_FILE_EXISTS: return CF_EXISTS;
    case ROMFS_ERR_FILE_DATA_TOO_BIG: return CF_LONG;
    case ROMFS_ERR_DIR_INVALID: return CF_BADDIR;
    case ROMFS_ERR_DIR_NOT_EMPTY: return CF_NOTEMPTY;
    case ROMFS_ERR_BUSY: return CF_BUSY;
    case ROMFS_ERR_OPERATION: return CF_INVALID;
    default: return CF_IO;
    }
}

unsigned cf_bytes(void) {
    uint32_t map, list;
    romfs_get_buffers_sizes(ip64_rom_size, &map, &list);
    return map + list + CF_SECTOR + ip64_rom_size / CF_SECTOR / 8;
}

unsigned cf_count(void) { return flash_list_size / sizeof(romfs_entry); }
unsigned cf_free(void) { return romfs_free(); }

static romfs_entry slot(unsigned id) {
    romfs_entry e = ((romfs_entry *)flash_list_int)[id];
    e.attr.raw = from_lsb16(e.attr.raw);
    e.size = from_lsb32(e.size);
    e.start = from_lsb32(e.start);
    e.name[CF_NAMES-1] = 0;
    return e;
}

static bool marked(unsigned s) {
    return protected_sectors[s >> 3] & (1u << (s & 7));
}

static bool claim(romfs_entry *e) {
    if (!romfs_validate_chain(e, 0, NULL)) return false;
    unsigned s = e->start;
    for (unsigned n = romfs_sector_count(e->size); n; --n) {
        if (marked(s)) return false;
        protected_sectors[s >> 3] |= 1u << (s & 7);
        s = from_lsb16(flash_map_int[s]);
    }
    return true;
}

static romfs_dir directory(unsigned id) {
    romfs_dir dir;
    romfs_dir_root(&dir);
    if (id) {
        dir.id = slot(id).attr.names.current;
        dir.entry_index = id;
        dir.generation = romfs_dir_generation[dir.id];
    }
    return dir;
}

int cf_start(void *mem) {
    uint32_t map, list;
    mounted = failed = false;
    ip64_rom_map = NULL;
    romfs_get_buffers_sizes(ip64_rom_size, &map, &list);
    if (!mem || !map || !list || list > CF_MAX * sizeof(romfs_entry) ||
        !romfs_start(ip64_fw_size, ip64_rom_size, mem, (unsigned char *)mem + map))
        return CF_IO;
    scratch = flash_list_int + list;
    protected_sectors = scratch + CF_SECTOR;
    if (ip64_root_bytes && (ip64_root_slot < 3 || ip64_root_slot >= cf_count())) return CF_IO;
    /* Check every allocated chain, including tombstones the library may
     * reclaim. Two individually valid chains can still share a sector. */
    memset(protected_sectors, 0, flash_sector_limit / 8);
    for (unsigned i = 0; i < cf_count(); ++i) {
        romfs_entry e = slot(i);
        if (i < 3) {
            if (e.attr.names.type != i || !romfs_validate_chain(&e, 0, NULL)) return CF_IO;
            continue;
        }
        if (e.name[0] == ROMFS_EMPTY_ENTRY) continue;
        if (romfs_type_is_service(e.attr.names.type)) return CF_IO;
        if (e.attr.names.type != ROMFS_TYPE_DIR && !claim(&e)) return CF_IO;
        if (e.name[0] == ROMFS_DELETED_ENTRY) continue;
        if (!memchr(flash_list_int+i*sizeof(e),0,CF_NAMES) ||
            !romfs_valid_entry_name(e.name,strlen(e.name))) return CF_IO;
        unsigned parent = e.attr.names.parent;
        romfs_file match;
        if (romfs_find_file_internal(&match,e.name,parent,true) || match.nentry != i)
            return CF_IO;
        if (e.attr.names.type == ROMFS_TYPE_DIR &&
            (!e.attr.names.current || romfs_dir_entry_index[e.attr.names.current] != i))
            return CF_IO;
        for (unsigned depth = 0; parent; depth++) {
            if (depth >= ROMFS_MAX_DIRS || !romfs_dir_id_valid(parent)) return CF_IO;
            parent = romfs_dir_parent_id(parent);
        }
    }
    memset(protected_sectors, 0, flash_sector_limit / 8);
    if (ip64_root_bytes) {
        romfs_entry e = slot(ip64_root_slot);
        if (e.attr.names.type != ROMFS_TYPE_MISC || e.start != ip64_root_first ||
            e.size != ip64_root_bytes) return CF_IO;
        romfs_dir dir = directory(e.attr.names.parent ? romfs_dir_entry_index[e.attr.names.parent] : 0);
        if (romfs_open_file_in_dir(&dir, e.name, &pinned, NULL) || pinned.nentry != ip64_root_slot)
            return CF_IO;
        memcpy(pinned_entry, flash_list_int + ip64_root_slot * sizeof(e), sizeof(e));
        if (!claim(&e)) return CF_IO;
    }
    ip64_rom_map = mem;
    mounted = true;
    return CF_OK;
}

bool romfs_flash_sector_read(uint32_t a, uint8_t *p, uint32_t size) {
    return ip64_flash_read(a, p, size);
}

/* The core always pairs erase with a whole-sector write. Defer erase so
 * the driver can compare the old data and skip redundant erase cycles. */
bool romfs_flash_sector_erase(uint32_t a) {
    return mounted && !failed && ip64_flash_writable() &&
           romfs_flash_sector_in_range(a,flash_start,ip64_rom_size) && !marked(a/CF_SECTOR);
}

bool romfs_flash_sector_write(uint32_t a, uint8_t *p) {
    if (!romfs_flash_sector_erase(a) || !p) return false;
    unsigned pos = flash_start + ip64_root_slot * sizeof(romfs_entry);
    if (ip64_root_bytes && pos >= a && pos - a < CF_SECTOR &&
        memcmp(p + (pos-a),pinned_entry,sizeof(pinned_entry))) return false;
    /* A ROMFS allocation can rewrite a map sector shared with the root.
     * Compare only the pinned links against their original flash values. */
    unsigned base = flash_start + flash_list_size;
    if (a >= base && a - base < flash_map_size) {
        unsigned char old[128];
        for (unsigned i = 0; i < CF_SECTOR; i += sizeof(old)) {
            unsigned s = (a - base + i) / 2;
            bool read = false;
            for (unsigned j = 0; j < sizeof(old); j += 2, ++s) {
                if (s >= flash_sector_limit || !marked(s)) continue;
                if (!read && !ip64_flash_read(a+i,old,sizeof(old))) return false;
                read = true;
                if (p[i+j] != old[j] || p[i+j+1] != old[j+1]) return false;
            }
        }
    }
    if (!ip64_flash_replace(a,p)) {
        failed = true;
        return false;
    }
    return true;
}

int cf_stat(unsigned id, struct cf_entry *info) {
    if (!id) {
        memset(info,0,sizeof(*info));
        info->dir = 1;
        return CF_OK;
    }
    if (id < 3 || id >= cf_count()) return CF_MISSING;
    romfs_entry e = slot(id);
    if (e.name[0] == ROMFS_EMPTY_ENTRY || e.name[0] == ROMFS_DELETED_ENTRY) return CF_MISSING;
    info->parent = e.attr.names.parent ? romfs_dir_entry_index[e.attr.names.parent] : 0;
    info->dir = e.attr.names.type == ROMFS_TYPE_DIR;
    info->size = info->dir ? 0 : e.size;
    info->locked = id == ip64_root_slot || e.attr.names.mode || !ip64_flash_writable() || failed;
    memcpy(info->name, e.name, sizeof(info->name));
    return CF_OK;
}

int cf_find(unsigned parent, const char *name, unsigned *id) {
    romfs_file f;
    romfs_dir dir = directory(parent);
    if (romfs_find_file_internal(&f,name,dir.id,true)) return result(f.err);
    if (f.nentry < 3) return CF_MISSING;
    *id = f.nentry;
    return CF_OK;
}

static int writable(unsigned id, struct cf_entry *e) {
    if (!id || id == ip64_root_slot) return CF_BUSY;
    int err = cf_stat(id,e);
    if (err) return err;
    return e->locked ? CF_RO : CF_OK;
}

int cf_create(unsigned parent, const char *name, int isdir, unsigned *id) {
    romfs_dir dir = directory(parent), child;
    if (failed || !ip64_flash_writable()) return CF_RO;
    if (isdir) {
        unsigned err = romfs_dir_create(&dir,name,&child);
        if (err) return result(err);
        *id = child.entry_index;
        return CF_OK;
    }
    romfs_file f;
    unsigned err = romfs_create_file_in_dir(&dir,name,&f,0,ROMFS_TYPE_MISC,scratch);
    if (err) return result(err);
    *id = f.nentry;
    return result(romfs_close_file(&f));
}

int cf_delete(unsigned id) {
    struct cf_entry e;
    int err = writable(id,&e);
    if (err) return err;
    romfs_dir dir = directory(e.parent);
    return result(romfs_delete_in_dir(&dir,e.name));
}

int cf_rename(unsigned id, unsigned parent, const char *name) {
    struct cf_entry e;
    int err = writable(id,&e);
    if (err) return err;
    unsigned other;
    if (!cf_find(parent,name,&other) && other == ip64_root_slot) return CF_BUSY;
    romfs_dir from = directory(e.parent), to = directory(parent);
    return result(romfs_rename_in_dir(&from,e.name,&to,name));
}

/* Read a stable chain without linking a temporary descriptor into the
 * manager's global open-file list. The VFS holds the shared map lock. */
static int read_file(unsigned id, unsigned off, unsigned char *p, unsigned *n) {
    struct cf_entry e;
    unsigned size = *n;
    uint32_t sector;
    *n = 0;
    int err = cf_stat(id,&e);
    if (err) return err;
    if (e.dir) return CF_ISDIR;
    if (off >= e.size || !size) return CF_OK;
    if (size > e.size - off) size = e.size - off;
    /* cf_start checked and pinned the whole root chain. Use its boot
     * index instead of walking the entire image for each 4 KiB read. */
    if (id == ip64_root_slot && ip64_root_bytes) {
        if (!ip64_root_read(off, p, size)) return CF_IO;
        *n = size;
        return CF_OK;
    }
    romfs_entry entry = slot(id);
    if (!romfs_validate_chain(&entry,off/CF_SECTOR,&sector)) return CF_IO;
    off %= CF_SECTOR;
    while (size) {
        unsigned len = CF_SECTOR - off;
        if (len > size) len = size;
        if (!ip64_flash_read(sector * CF_SECTOR + off,p + *n,len)) return CF_IO;
        *n += len;
        size -= len;
        off = 0;
        sector = from_lsb16(flash_map_int[sector]);
    }
    return CF_OK;
}

/* The vnode writer holds the store lock across a single write(2). Nest
 * the sector operations in one N64cart metadata update. Sector data
 * still goes straight to flash with the existing 4 KiB scratch buffer. */
void cf_begin_write(void) {
    romfs_operation_enter();
}

int cf_end_write(void) {
    /* Publish the accepted prefix even on a short write or copy fault.
     * A physical failure disables writes and must never be retried. */
    return result(romfs_operation_leave(failed ? ROMFS_ERR_IO : ROMFS_NOERR));
}

static int write_file(unsigned id, unsigned off, void *buf, unsigned *n) {
    struct cf_entry e;
    romfs_file f;
    unsigned requested = n ? *n : 0, count = 0;
    int err = writable(id,&e);
    if (n) *n = 0;
    if (err) return err;
    if (e.dir) return CF_ISDIR;
    romfs_dir dir = directory(e.parent);
    unsigned status = romfs_open_write_in_dir(&dir,e.name,&f,scratch,false);
    if (status) return result(status);
    if (f.nentry != id) status = ROMFS_ERR_IO;
    else if (!n) status = romfs_truncate_file(&f,off);
    else if (!(status = romfs_seek_file(&f,off,SEEK_SET))) {
        count = romfs_write_file(buf,requested,&f);
        status = f.err;
    }
    unsigned close = romfs_close_file(&f);
    if (n && !close) *n = count;
    return result(close ? close : status);
}
int cf_transfer(unsigned id, unsigned off, void *buf, unsigned *n, int write) {
    return write ? write_file(id,off,buf,n) : read_file(id,off,buf,n);
}
int cf_truncate(unsigned id, unsigned size) { return write_file(id,size,NULL,NULL); }
int cf_sync(void) { return failed ? CF_IO : result(romfs_sync()); }

int cf_root_writable(void) {
    return mounted && ip64_root_bytes && !failed &&
           !pinned.entry.attr.names.mode && ip64_flash_writable();
}

/* Only the EFS block strategy may update a pinned sector. The catalog,
 * extent chain and image length are immutable, including in rootrw mode. */
int cf_root_write(unsigned offset, const unsigned char *src, unsigned n, unsigned char *buf) {
    if (!cf_root_writable() || offset > ip64_root_bytes || n > ip64_root_bytes-offset)
        return 0;
    unsigned s = ip64_root_first;
    for (unsigned i = offset / CF_SECTOR; i; --i) {
        if (s < flash_data_start || s >= flash_sector_limit || !marked(s)) return 0;
        s = from_lsb16(flash_map_int[s]);
    }
    unsigned within = offset % CF_SECTOR;
    while (n) {
        if (s < flash_data_start || s >= flash_sector_limit || !marked(s)) return 0;
        unsigned a = s * CF_SECTOR;
        unsigned len = CF_SECTOR - within;
        if (len > n) len = n;
        if (len != CF_SECTOR && !ip64_flash_read(a,buf,CF_SECTOR)) return 0;
        memcpy(buf+within,src,len);
        if (!ip64_flash_replace(a,buf)) return 0;
        n -= len;
        src += len;
        within = 0;
        s = from_lsb16(flash_map_int[s]);
    }
    return 1;
}
