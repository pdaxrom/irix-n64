/* IRIX block strategy for the fixed-length EFS image on N64cart. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/buf.h>
#include <sys/errno.h>
#include <sys/conf.h>
#include <sys/file.h>
#include <sys/kmem.h>
#include <sys/sema.h>
#include <sys/hwgraph.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include "diskio.h"
#include "cartstore.h"
extern dev_t rootdev;
extern dev_t ip64_vardev;
extern int ip64_var_blocks;
extern int ip64_var_io(buf_t *);
extern dev_t ip64_zdev;
extern int ip64_zblocks;
extern void flush_cache(void);
#include "cart.h"

int iprddevflag = D_MP;
int ip64_root_writable;
static dev_t raw_root = NODEV;
static int writer, checking, remount;
extern int ipumstrategy(buf_t *), ipumsize(dev_t);
int iprdstrategy(buf_t *);
static unsigned char *sector;
static mutex_t root_lock;

/* Demand paging and ordinary reads should not trigger sector erases
 * just to persist access times on cartridge flash. Keep IRIX behaviour
 * on other EFS volumes and for explicit utime(2) requests. */
int ip64_efs_atime(dev_t dev)
{
    extern char arg_rootatime[];
    return dev != rootdev || arg_rootatime[0] == '1';
}

void ip64_enable_rw(void)
{
    mutex_init(&root_lock,MUTEX_DEFAULT,"efsroot");
    sector = kmem_alloc(CF_SECTOR,KM_SLEEP);
    ip64_root_writable = 1;
}

/* Keep the real partition locked by its mounted block vnode. Only the
 * checker's raw endpoint can issue repair writes before A_REMOUNT. */
void
ip64_register_raw_root(void)
{
    vertex_hdl_t raw;
    if (hwgraph_char_device_add(hwgraph_root, "rdisk/root", "iprd", &raw) != GRAPH_SUCCESS)
        panic("IP64 cannot register raw root");
    hwgraph_chmod(raw, 0600);
    raw_root = vhdl_to_dev(raw);
}

int
ip64_begin_remount(void)
{
    if (!ip64_root_writable) return EROFS;
    if (writer || remount) return EBUSY;
    remount = 1;
    return 0;
}

void ip64_end_remount(int error)
{
    if (error) remount = 0;
    else printf("EFS root mounted read-write after check\n");
}

int
iprdopen(dev_t *dev, int flag, int otype, cred_t *cred)
{
    if (*dev == raw_root && raw_root != NODEV) {
        if (!(flag & FWRITE)) return 0;
        if (!ip64_root_writable || (flag & FREAD)) return EROFS;
        if (writer || remount) return EBUSY;
        writer = 1;
        return 0;
    }
    if (*dev == ip64_vardev && *dev != NODEV) return 0;
    if (*dev == ip64_zdev && *dev != NODEV) return 0;
    if ((*dev != rootdev) || !ip64_root_bytes) return ENXIO;
    return (flag & FWRITE) && !remount ? EROFS : 0;
}

int iprdclose(dev_t dev, int flag, int otype, cred_t *cred)
{
    if (dev == raw_root) writer = checking = 0;
    return 0;
}

static unsigned
root_blocks(void)
{
    return ip64_usb_root ? ipumsize(rootdev) : ip64_root_bytes / 512;
}

int
iprdioctl(dev_t dev, int cmd, void *arg, int flags, cred_t *cr, int *rval)
{
    unsigned n;
    if (dev != raw_root) return ENXIO;
    if (cmd == IP64_ROOT_SIZE) {
        n = root_blocks();
        return copyout(&n, arg, sizeof n) ? EFAULT : 0;
    }
    if (cmd != IP64_ROOT_CHECK) return ENOTTY;
    if (!writer || !(flags & FWRITE) || remount || cr->cr_uid) return EPERM;
    checking = 1;
    return 0;
}

static int
root_io(dev_t dev, uio_t *uio, int op)
{
    unsigned blocks = root_blocks();
    off_t start = uio->uio_offset / 512;
    if (dev != raw_root || !blocks || blocks > 0x7fffffff) return ENXIO;
    if (op == B_WRITE && (!checking || remount)) return EROFS;
    if (uio->uio_offset < 0 || uio->uio_offset % 512 || uio->uio_resid % 512)
        return EINVAL;
    if (start == blocks && op == B_READ) return 0;
    if (start >= blocks || uio->uio_resid / 512 > blocks - start) return ENOSPC;
    return biophysio(ip64_usb_root ? ipumstrategy : iprdstrategy,
                     0, rootdev, op, start, uio);
}

int iprdread(dev_t dev, uio_t *uio, cred_t *cr) { return root_io(dev, uio, B_READ); }
int iprdwrite(dev_t dev, uio_t *uio, cred_t *cr) { return root_io(dev, uio, B_WRITE); }
int iprdsize(dev_t dev)
{
    if (dev == ip64_vardev && dev != NODEV) return ip64_var_blocks;
    if (dev == ip64_zdev && dev != NODEV) return ip64_zblocks;
    return (dev != rootdev) ? -1 : ip64_root_bytes / 512;
}

int
iprdstrategy(buf_t *bp)
{
    int error = 0;
    unsigned char *dst = 0;
    if (bp->b_edev == ip64_vardev && ip64_vardev != NODEV)
        error = ip64_var_io(bp);
    else if (!(bp->b_flags & B_READ) && !checking && !remount) error = EROFS;
    else if ((bp->b_edev != rootdev) || bp->b_blkno < 0 ||
        bp->b_blkno >= ip64_root_bytes / 512) error = ENXIO;
    else {
        int mapped = BP_ISMAPPED(bp);
        dst = (unsigned char *)bp_mapin(bp);
        if (!dst) error = EIO;
        else {
            /* The PI reader stores bytes through bp_mapin. A later user
             * mapping of this page can select the other VR4300 D-cache
             * index. Retire old aliases before filling the buffer, then
             * publish even a partial transfer before mapout or iodone.
             * The buffer may also supply executable text. */
            unsigned offset = (unsigned)bp->b_blkno * 512;
            if (sector) mutex_lock(&root_lock,PZERO);
            flush_cache();
            if (bp->b_flags & B_READ) {
                if (!ip64_root_read(offset,dst,bp->b_bcount)) error = EIO;
            } else if (!cf_root_write(offset,dst,bp->b_bcount,sector)) error = EIO;
            flush_cache();
            if (sector) mutex_unlock(&root_lock);
        }
        if (!mapped) bp_mapout(bp);
    }
    bp->b_resid = error ? bp->b_bcount : 0;
    if (error) {
        if (bp->b_edev == rootdev)
            ip64_io_report(error == EIO && !dst ? "map" : "EFS block",
                           (unsigned)bp->b_blkno, bp->b_bcount, error);
        bioerror(bp, error);
    }
    iodone(bp);
    return 0;
}
