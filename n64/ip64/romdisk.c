/* IRIX block strategy for the immutable EFS image on N64cart. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/buf.h>
#include <sys/errno.h>
#include <sys/conf.h>
#include <sys/file.h>
extern dev_t rootdev;
extern dev_t ip64_vardev;
extern int ip64_var_blocks;
extern int ip64_var_io(buf_t *);
extern void flush_cache(void);
#include "cart.h"

int iprddevflag = D_MP;

int
iprdopen(dev_t *dev, int flag, int otype, cred_t *cred)
{
    if (*dev == ip64_vardev && *dev != NODEV) return 0;
    if ((*dev != rootdev) || !ip64_root_bytes) return ENXIO;
    return flag & FWRITE ? EROFS : 0;
}

int iprdclose(dev_t dev, int flag, int otype, cred_t *cred) { return 0; }
int iprdsize(dev_t dev)
{
    if (dev == ip64_vardev && dev != NODEV) return ip64_var_blocks;
    return (dev != rootdev) ? -1 : ip64_root_bytes / 512;
}

int
iprdstrategy(buf_t *bp)
{
    int error = 0;
    unsigned char *dst = 0;
    if (bp->b_edev == ip64_vardev && ip64_vardev != NODEV)
        error = ip64_var_io(bp);
    else if (!(bp->b_flags & B_READ)) error = EROFS;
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
            flush_cache();
            if (!ip64_root_read((unsigned)bp->b_blkno * 512, dst,
                                bp->b_bcount)) error = EIO;
            flush_cache();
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
