/* Included by the IP63 copy of efs_vnodeops.c. The inode lock protects
 * the sequential range. Only byte offsets survive bdwrite, never a buf. */
#include "hx.h"

#define IP63_WRITE_CLUSTER (32u * 1024)
#define IP63_WRITE_HIGHWATER 8
extern int ip63_efs_depth(dev_t);
extern void decluster(buf_t *);
static struct hx_efs_write ip63_wstat;

void ip63_efs_snapshot(struct hx_efs_write *out)
{
    int s = spl7();
    *out = ip63_wstat;
    splx(s);
}

static void ip63_writebehind(struct inode *ip, unsigned end, unsigned bytes,
                             unsigned offset, unsigned size)
{
    unsigned first;
    int depth, error;

    /* A seek breaks the run. A partial first block stays on the normal
     * delayed-write list. Small sequential writes can fill a block together. */
    if (!ip->i_sd_end || end - bytes != ip->i_sd_end) {
        ip->i_sd_end = 0;
        if (offset) return;
        ip->i_sd_first = end - bytes;
    }
    ip->i_sd_end = end;
    first = ip->i_sd_first;
    if (offset + bytes != size || end - first < IP63_WRITE_CLUSTER) return;
    ip->i_sd_end = 0;
    depth = ip63_efs_depth(ip->i_dev);
    if (depth < 0) return;
    if (depth >= IP63_WRITE_HIGHWATER) {
        ip63_wstat.deferred++;
        return;
    }

    /* Same range convention as the EFS sync daemon. clusterwrite checks
     * physical adjacency and splits at extent gaps and t_dwcluster. */
    ip63_wstat.pushes++;
    error = chunkpush(itov(ip), (off_t)first, (off_t)end - 1,
                      B_ASYNC | B_BDFLUSH);
    if (error && !ip->i_sd_error) ip->i_sd_error = error;
}

/* A failed asynchronous buffer may disappear from the vnode tree before
 * fsync visits it. Record the error before decluster releases its buffers. */
static void ip63_write_done(buf_t *bp)
{
    struct inode *ip = bp->b_fsprivate3;
    bp->b_fsprivate3 = 0;
    bp->b_iodone = 0;
    if (bp->b_flags & B_ERROR) {
        ip63_wstat.errors++;
        if (!ip->i_sd_error)
            ip->i_sd_error = bp->b_error ? bp->b_error : EIO;
    }
    iodone(bp);
}

static void ip63_track_write(struct inode *ip, buf_t *bp)
{
    if ((bp->b_flags & (B_READ | B_ASYNC | B_PAGEIO)) != (B_ASYNC | B_PAGEIO) ||
        bp->b_iodone || bp->b_fsprivate3 || ip63_efs_depth(ip->i_dev) < 0)
        return;
    if (bp->b_relse == decluster) {
        ip63_wstat.clusters++;
        ip63_wstat.sectors += bp->b_bcount / 512;
    }
    bp->b_fsprivate3 = ip;
    bp->b_iodone = ip63_write_done;
}

static int ip63_sync_error(struct inode *ip, int error, int wait)
{
    int s;
    if (ip63_efs_depth(ip->i_dev) < 0) return 0;
    s = spl7();
    if (!error) error = ip->i_sd_error;
    if (wait) ip->i_sd_error = 0;
    splx(s);
    return error;
}
