#include "board-names.h"
/* A sparse, volatile EFS block device for both boards. The first page contains
 * the superblock, bitmap and root inode. Other blocks are backed on write. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/buf.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/hwgraph.h>
#include <sys/kmem.h>
#include <sys/mount.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/vfs.h>
#include <sys/vnode.h>

/* At most 4096 basic blocks, so the allocation bitmap fits in one block. */
#if VAR_KB < 32 || VAR_KB > 2048 || VAR_KB % 4
#error VAR_KB must be a multiple of 4 from 32 through 2048
#endif
#define VAR_BYTES (VAR_KB * 1024)
static char *pages[VAR_BYTES / NBPC];
dev_t IP_BOARD(vardev) = NODEV;
int IP_BOARD(var_blocks) = VAR_BYTES / BBSIZE;
unsigned IP_BOARD(var_pages);
struct mounta IP_BOARD(var_mount);
extern int efs_fstype;
extern int IP_BOARD(efs_mkfs)(char *, int, char *);
extern void flush_cache(void);
dev_t IP_BOARD(zdev) = NODEV;
#ifdef IP64
#include "../ip64/var-extra.h"
#endif

static int
var_transfer(unsigned offset, char *data, unsigned remain, int reading)
{
    int error = 0;
    if (offset >= VAR_BYTES || remain > VAR_BYTES - offset) return ENXIO;

#if !VAR_COMPRESS
    /* Never sleep for memory on the buffer writeback path. Allocate
     * before copying so an allocation failure cannot split a write.
     * The UP kernel is uniprocessor. Pages live until reset. */
    if (!reading && remain) {
        unsigned i;
        for (i = offset / NBPC; i <= (offset + remain - 1) / NBPC; ++i) {
            char *p;
            if (pages[i]) continue;
            p = kmem_zalloc(NBPC, KM_NOSLEEP);
            if (!p) return ENOMEM;
            if (!pages[i]) {
                pages[i] = p;
                ++IP_BOARD(var_pages);
            } else kmem_free(p, NBPC);
        }
    }
#else
    if (remain && offset + remain > VC_START) {
        unsigned skip = offset < VC_START ? VC_START - offset : 0;
        int s = splhi();
        error = vc_io(&varstore, offset + skip - VC_START, data + skip, remain - skip,
                      reading);
        IP_BOARD(var_pages) = 1 + var_data_pages;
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
IP_BOARD(var_io)(buf_t *bp)
{
    int error, mapped = BP_ISMAPPED(bp);
    char *data;
    if (bp->b_blkno < 0 || bp->b_blkno >= IP_BOARD(var_blocks))
        return ENXIO;
    data = (char *)bp_mapin(bp);
    if (!data) return EIO;
    /* bp_mapin can alias the other D-cache index. */
    flush_cache();
    error = var_transfer((unsigned)bp->b_blkno * BBSIZE, data,
                              bp->b_bcount, bp->b_flags & B_READ);
    flush_cache();
    if (!mapped) bp_mapout(bp);
    return error;
}

void
IP_BOARD(mount_var)(void)
{
    vertex_hdl_t disk;
    vnode_t *vp;
    struct vattr attr;
    rval_t rv;
    int error, rootbn;
    char *root;

    pages[0] = kmem_zalloc(NBPC, KM_SLEEP);
    IP_BOARD(var_pages) = 1;
    root = kmem_zalloc(BBSIZE, KM_SLEEP);
    rootbn = IP_BOARD(efs_mkfs)(pages[0], IP_BOARD(var_blocks), root);
    error = var_transfer(rootbn * BBSIZE, root, BBSIZE, 0);
    kmem_free(root, BBSIZE);
    if (error) panic(VAR_BOARD " /var root directory error %d", error);
    if (hwgraph_block_device_add(hwgraph_root, "disk/var", "iprd", &disk)
        != GRAPH_SUCCESS) panic(VAR_BOARD " cannot register /hw/disk/var");
    hwgraph_chmod(disk, 0600);
    IP_BOARD(vardev) = vhdl_to_dev(disk);
    IP_BOARD(var_mount).spec = "/hw/disk/var";
    IP_BOARD(var_mount).dir = "/var";
    IP_BOARD(var_mount).flags = MS_DATA | MS_NOSUID;
    IP_BOARD(var_mount).fstype = (char *)(__psint_t)efs_fstype;
    error = cmount(&IP_BOARD(var_mount), &rv, NULL, UIO_SYSSPACE);
    if (error) panic(VAR_BOARD " /var mount error %d", error);
    VAR_INVENTORY();

    bzero(&attr, sizeof(attr));
    attr.va_mask = AT_TYPE | AT_MODE;
    attr.va_type = VDIR;
    attr.va_mode = 0755;
    error = vn_create("/var/adm", UIO_SYSSPACE, &attr, VEXCL, 0,
                      &vp, CRMKDIR, NULL);
    if (error) panic(VAR_BOARD " /var/adm error %d", error);
    VN_RELE(vp);
#ifdef VAR_CREATE_TMP
    attr.va_mode = 01777;
    error = vn_create("/var/tmp", UIO_SYSSPACE, &attr, VEXCL, 0,
                      &vp, CRMKDIR, NULL);
    if (error) panic("IP63 /var/tmp error %d", error);
    VN_RELE(vp);
#endif
    printf(VAR_BOARD " /var EFS limit=%d KiB allocated=%d pages\n",
           VAR_KB, IP_BOARD(var_pages));
#if VAR_SWAP_KB
    ip64_start_zram();
#endif
}
