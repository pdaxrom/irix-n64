/* A sparse, volatile EFS block device for IP64. The first page contains
 * the superblock, bitmap and root inode. Other blocks are backed on write. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/buf.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include "ip64invent.h"
#include <sys/kmem.h>
#include <sys/mount.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/vfs.h>
#include <sys/vnode.h>

/* At most 4096 basic blocks, so the allocation bitmap fits in one block. */
#if IP64_VAR_KB < 32 || IP64_VAR_KB > 2048 || IP64_VAR_KB % 4
#error IP64_VAR_KB must be a multiple of 4 from 32 through 2048
#endif
#define VAR_BYTES (IP64_VAR_KB * 1024)
static char *pages[VAR_BYTES / NBPC];
dev_t ip64_vardev = NODEV;
int ip64_var_blocks = VAR_BYTES / BBSIZE;
unsigned ip64_var_pages;
struct mounta ip64_var_mount;
extern int efs_fstype;
extern int ip64_efs_mkfs(char *, int, char *);
extern void flush_cache(void);
#if IP64_VAR_COMPRESS || IP64_ZRAM_KB
#include "varcomp.h"
#endif
#if IP64_VAR_COMPRESS
#define VC_START NBPC
static unsigned var_data_pages;
VC_STORE(varstore, VAR_BYTES - VC_START, VAR_BYTES / NBPC - 1,
         pages + 1, &var_data_pages);
#endif

dev_t ip64_zdev = NODEV;
int ip64_zblocks = IP64_ZRAM_KB * 1024 / BBSIZE;
#if IP64_ZRAM_KB
#include "zram.h"

static void
ip64_start_zram(void)
{
    extern int addkswap(char *, off_t, off_t, vnode_t **);
    vertex_hdl_t disk;
    vnode_t *vp;
    int error;
    if (hwgraph_block_device_add(hwgraph_root, "disk/zram", "iprd", &disk)
            != GRAPH_SUCCESS) panic("IP64 cannot register /hw/disk/zram");
    hwgraph_chmod(disk, 0600);
    ip64_zdev = vhdl_to_dev(disk);
    error = addkswap("/hw/disk/zram", 0, ip64_zblocks, &vp);
    if (error) panic("IP64 zram swap error %d", error);
    device_inventory_add(ip64_zdev, INV_DISK, INV_IP64_ZRAM, 0, 0, IP64_ZRAM_KB);
    printf("IP64 zram swap=%d KiB limit=%d KiB allocated=%d pages\n",
           IP64_ZRAM_KB, IP64_ZRAM_LIMIT_KB, ip64_zstats.pages);
}
#endif

static int
ip64_var_transfer(unsigned offset, char *data, unsigned remain, int reading)
{
    int error = 0;
    if (offset >= VAR_BYTES || remain > VAR_BYTES - offset) return ENXIO;

#if !IP64_VAR_COMPRESS
    /* Never sleep for memory on the buffer writeback path. Allocate
     * before copying so an allocation failure cannot split a write.
     * The IP64 kernel is uniprocessor. Pages live until reset. */
    if (!reading && remain) {
        unsigned i;
        for (i = offset / NBPC; i <= (offset + remain - 1) / NBPC; ++i) {
            char *p;
            if (pages[i]) continue;
            p = kmem_zalloc(NBPC, KM_NOSLEEP);
            if (!p) return ENOMEM;
            if (!pages[i]) {
                pages[i] = p;
                ++ip64_var_pages;
            } else kmem_free(p, NBPC);
        }
    }
#else
    if (remain && offset + remain > VC_START) {
        unsigned skip = offset < VC_START ? VC_START - offset : 0;
        int s = splhi();
        error = vc_io(&varstore, offset + skip - VC_START, data + skip, remain - skip,
                      reading);
        ip64_var_pages = 1 + var_data_pages;
        splx(s);
        remain = error ? 0 : skip;
    }
#endif
    while (remain) {
        char *p = pages[offset / NBPC];
        unsigned at = offset % NBPC, n = MIN(remain, NBPC - at);
        if (!p) bzero(data, n);
        else if (reading) bcopy(p + at, data, n);
        else bcopy(data, p + at, n);
        offset += n;
        data += n;
        remain -= n;
    }
    return error;
}

int
ip64_var_io(buf_t *bp)
{
    int error, mapped = BP_ISMAPPED(bp);
    char *data;
    if (bp->b_blkno < 0 || bp->b_blkno >= ip64_var_blocks)
        return ENXIO;
    data = (char *)bp_mapin(bp);
    if (!data) return EIO;
    /* As for the cartridge, bp_mapin can alias the other D-cache index. */
    flush_cache();
    error = ip64_var_transfer((unsigned)bp->b_blkno * BBSIZE, data,
                              bp->b_bcount, bp->b_flags & B_READ);
    flush_cache();
    if (!mapped) bp_mapout(bp);
    return error;
}

void
ip64_mount_var(void)
{
    vertex_hdl_t disk;
    vnode_t *vp;
    struct vattr attr;
    rval_t rv;
    int error, rootbn;
    char *root;

    pages[0] = kmem_zalloc(NBPC, KM_SLEEP);
    ip64_var_pages = 1;
    root = kmem_zalloc(BBSIZE, KM_SLEEP);
    rootbn = ip64_efs_mkfs(pages[0], ip64_var_blocks, root);
    error = ip64_var_transfer(rootbn * BBSIZE, root, BBSIZE, 0);
    kmem_free(root, BBSIZE);
    if (error) panic("IP64 /var root directory error %d", error);
    if (hwgraph_block_device_add(hwgraph_root, "disk/var", "iprd", &disk)
        != GRAPH_SUCCESS) panic("IP64 cannot register /hw/disk/var");
    hwgraph_chmod(disk, 0600);
    ip64_vardev = vhdl_to_dev(disk);
    ip64_var_mount.spec = "/hw/disk/var";
    ip64_var_mount.dir = "/var";
    ip64_var_mount.flags = MS_DATA | MS_NOSUID;
    ip64_var_mount.fstype = (char *)(__psint_t)efs_fstype;
    error = cmount(&ip64_var_mount, &rv, NULL, UIO_SYSSPACE);
    if (error) panic("IP64 /var mount error %d", error);
    device_inventory_add(ip64_vardev, INV_DISK, INV_IP64_VAR, 0, 0, IP64_VAR_KB);

    bzero(&attr, sizeof(attr));
    attr.va_mask = AT_TYPE | AT_MODE;
    attr.va_type = VDIR;
    attr.va_mode = 0755;
    error = vn_create("/var/adm", UIO_SYSSPACE, &attr, VEXCL, 0,
                      &vp, CRMKDIR, NULL);
    if (error) panic("IP64 /var/adm error %d", error);
    VN_RELE(vp);
    printf("IP64 /var EFS limit=%d KiB allocated=%d pages\n",
           IP64_VAR_KB, ip64_var_pages);
#if IP64_ZRAM_KB
    ip64_start_zram();
#endif
}
