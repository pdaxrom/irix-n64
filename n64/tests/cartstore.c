/* Read the small fragmented test-root fixture. All writes stay in RAM. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cart.h"
#include "cartstore.h"
#include "romfs_flash.h"

#define FW 0x12345
#define S CF_SECTOR
static unsigned char flash[8 << 20], buf[2*S], tmp[S], expected[2*S];
static unsigned writes, fault, catalog_writes, map_writes;

unsigned ip64_flash_info(unsigned *fw) { *fw = FW; return sizeof(flash); }
int ip64_flash_writable(void) { return 1; }
int ip64_flash_read(unsigned a, unsigned char *p, unsigned n)
{
    assert(a <= sizeof(flash) && n <= sizeof(flash)-a);
    memcpy(p,flash+a,n);
    return 1;
}
int ip64_flash_replace(unsigned a, const unsigned char *p)
{
    assert(romfs_flash_sector_in_range(a,romfs_align_flash_start(FW),sizeof(flash)));
    ++writes;
    if (a == romfs_align_flash_start(FW)) ++catalog_writes;
    if (a == romfs_align_flash_start(FW) + S) ++map_writes;
    if (fault) return 0;
    memcpy(flash+a,p,S);
    return 1;
}

int main(void)
{
    unsigned root, gap, dir, nested, file, n;
    unsigned base = romfs_align_flash_start(FW);
    unsigned map = base + S;
    struct cf_entry e;
    assert(fread(flash,1,sizeof(flash),stdin) == sizeof(flash));
    assert(!ip64_root_probe_path("romfs://dev//sdk.efs"));
    assert(!ip64_root_probe_path("romfs://dev/../irix.efs"));
    assert(!ip64_root_probe_path("romfs://missing.efs"));
    assert(!ip64_root_probe_path("romfs://dev"));
    assert(!ip64_root_probe_path("romfs://irix.efs/"));
    assert(ip64_root_probe());
    void *mem = malloc(cf_bytes());
    assert(mem && !cf_start(mem));
    assert(!cf_find(0,"irix.efs",&root) && root == ip64_root_slot);
    assert(!cf_find(0,"gap",&gap) && !cf_find(0,"dev",&dir));
    assert(!cf_find(dir,"sdk.efs",&nested));
    assert(!cf_stat(root,&e) && e.locked && !e.dir);
    assert(cf_delete(root) == CF_BUSY && cf_truncate(root,0) == CF_BUSY);
    assert(cf_rename(root,0,"other") == CF_BUSY);
    assert(cf_rename(gap,0,"irix.efs") == CF_BUSY);
    n = S;
    assert(cf_transfer(root,0,buf,&n,1) == CF_BUSY && !n);
    assert(!romfs_flash_sector_erase(0));
    assert(!romfs_flash_sector_write(ip64_root_first*S,buf));
    memcpy(buf,flash+base,S);
    buf[root*64] ^= 1;
    assert(!romfs_flash_sector_write(base,buf));
    memcpy(buf,flash+map,S);
    buf[2*ip64_root_first] ^= 1;
    assert(!romfs_flash_sector_write(map,buf));
    assert(!writes);

    /* Stream a 496-sector ROM in 64 KiB writes, then reopen the
     * cartridge and check every sector and the pinned root. */
    assert(!cf_create(0,"kernel.tmp",0,&file));
    catalog_writes = map_writes = 0;
    for (unsigned pos = 0; pos < 496; pos += 16) {
        cf_begin_write();
        for (unsigned i = pos; i < pos + 16; ++i) {
            memset(tmp,i,S);
            n = S;
            assert(!cf_transfer(file,i*S,tmp,&n,1) && n == S);
        }
        assert(catalog_writes == pos/16 && map_writes == pos/16);
        assert(!cf_end_write());
    }
    assert(catalog_writes == 31 && map_writes == 31);
    assert(!cf_start(mem) && cf_delete(root) == CF_BUSY);
    assert(!cf_stat(file,&e) && e.size == 496*S);
    for (unsigned i = 0; i < 496; ++i) {
        n = S;
        memset(tmp,i,S);
        assert(!cf_transfer(file,i*S,buf,&n,0) && n == S && !memcmp(buf,tmp,S));
    }
    assert(!cf_delete(file));
    puts("PASS 496 ROM sectors, 31 catalog and map updates, full readback after remount");

    /* An ordinary ROMFS update must not affect the fragmented boot image.
     * A block write across its first gap must preserve both partial sectors. */
    assert(ip64_root_read(0,expected,sizeof(expected)));
    n = S+17;
    assert(!cf_transfer(root,S-17,buf,&n,0) && n == S+17);
    assert(!memcmp(buf,expected+S-17,n));
    n = S;
    assert(!cf_transfer(root,ip64_root_bytes-3,buf,&n,0) && n == 3);
    n = S;
    assert(!cf_transfer(root,ip64_root_bytes,buf,&n,0) && !n);
    n = S;
    assert(cf_transfer(dir,0,buf,&n,0) == CF_ISDIR && !n);
    assert(!cf_create(0,"test",0,&file));
    n = sizeof(buf);
    assert(!cf_transfer(file,0,buf,&n,1) && n == sizeof(buf));
    assert(!cf_truncate(file,S+1) && !cf_rename(file,dir,"moved"));
    n = sizeof(buf);
    assert(!cf_transfer(file,0,buf,&n,0) && n == S+1);
    assert(!cf_delete(file) && cf_find(dir,"moved",&file) == CF_MISSING);
    assert(!cf_sync());
    assert(ip64_root_read(0,buf,sizeof(buf)) && !memcmp(buf,expected,sizeof(buf)));
    assert(!cf_root_write(ip64_root_bytes-1,buf,2,tmp));
    memset(expected+S-512,0xab,1024);
    assert(cf_root_write(S-512,expected+S-512,1024,tmp));
    assert(ip64_root_read(0,buf,sizeof(buf)) && !memcmp(buf,expected,sizeof(buf)));
    n = S;
    assert(!cf_transfer(gap,0,buf,&n,0) && n == S && buf[S-1] != 0xab);

    assert(ip64_root_probe_path("romfs://dev/sdk.efs") && !cf_start(mem));
    assert(nested == ip64_root_slot && cf_delete(nested) == CF_BUSY);
    assert(cf_rename(dir,0,"gone") == CF_BUSY);
    assert(cf_rename(gap,dir,"sdk.efs") == CF_BUSY);
    assert(!cf_stat(root,&e) && !e.locked);
    /* Two valid chains that share data must disable the writable mount. */
    unsigned char *alias = flash+base+gap*64+56;
    memcpy(tmp,alias,8);
    memcpy(alias,flash+base+nested*64+56,8);
    assert(cf_start(mem) == CF_IO && !cf_root_writable());
    memcpy(alias,tmp,8);
    flash[base+nested*64+54] |= ROMFS_MODE_READONLY;
    assert(!cf_start(mem) && !cf_root_writable());
    assert(!cf_root_write(0,buf,1,tmp));
    /* A failed metadata commit cannot turn into a successful write. */
    assert(!cf_create(0,"commit.tmp",0,&file));
    cf_begin_write();
    n = S;
    assert(!cf_transfer(file,0,buf,&n,1) && n == S);
    fault = 1;
    assert(cf_end_write() == CF_IO && cf_sync() == CF_IO);
    assert(!cf_start(mem));
    assert(!cf_stat(file,&e) && !e.size);
    assert(cf_create(0,"failure",0,&file) == CF_IO);
    assert(cf_sync() == CF_IO && cf_delete(root) == CF_RO);
    /* USB root has no pinned ROMFS file. Catalog writes must still work. */
    fault = 0;
    ip64_root_bytes = ip64_root_slot = ip64_root_first = 0;
    assert(!cf_start(mem) && !cf_root_writable());
    assert(!cf_stat(root,&e) && !e.locked);
    assert(!cf_create(0,"usb-root.tmp",0,&file) && !cf_delete(file));
    free(mem);
    puts("PASS ROMFS root selection, pinning, shared sectors, fragmented EFS writes and failure handling");
    return 0;
}
