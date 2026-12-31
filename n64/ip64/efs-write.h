/* Included by IP64 efs_vnodeops.c. The inode lock protects the byte
 * range. bdwrite() releases the buffer, so never keep a pointer to it. */
#define IP64_EFS_PUSH (64u * 1024)

static void
ip64_writebehind(struct inode *ip, unsigned end, unsigned bytes,
                 unsigned offset, unsigned size)
{
    unsigned first;
    int error;

    if (!ipum_is_block(ip->i_dev)) return;
    if (!ip->i_usb_end || ip->i_usb_end != end - bytes) {
        ip->i_usb_end = 0;
        if (offset) return;
        ip->i_usb_first = end - bytes;
    }
    ip->i_usb_end = end;
    first = ip->i_usb_first;
    if (offset + bytes != size || end - first < IP64_EFS_PUSH) return;
    ip->i_usb_end = 0;

    /* Use the normal EFS writeback path. clusterwrite splits at physical
     * extent gaps and chunkpush takes an inclusive last byte. */
    error = chunkpush(itov(ip), (off_t)first, (off_t)end - 1,
                      B_ASYNC | B_BDFLUSH);
    if (error && !ip->i_usb_error) ip->i_usb_error = error;
}

/* A completed async buffer may be gone by the time fsync walks the
 * vnode. Save the first error before iodone releases the cluster. */
static void
ip64_write_done(buf_t *bp)
{
    struct inode *ip = bp->b_fsprivate3;
    bp->b_fsprivate3 = 0;
    bp->b_iodone = 0;
    if ((bp->b_flags & B_ERROR) && !ip->i_usb_error)
        ip->i_usb_error = bp->b_error ? bp->b_error : EIO;
    iodone(bp);
}

static void
ip64_track_write(struct inode *ip, buf_t *bp)
{
    if ((bp->b_flags & (B_READ | B_ASYNC | B_PAGEIO)) != (B_ASYNC | B_PAGEIO) ||
        bp->b_iodone || bp->b_fsprivate3 || !ipum_is_block(ip->i_dev))
        return;
    bp->b_fsprivate3 = ip;
    bp->b_iodone = ip64_write_done;
}

static int
ip64_sync_error(struct inode *ip, int error, int wait)
{
    int s;
    /* The disk may have detached between submission and fsync. */
    if (!ipum_is_block(ip->i_dev) && !ip->i_usb_error) return 0;
    s = spl7();
    if (!error) error = ip->i_usb_error;
    if (wait) ip->i_usb_error = 0;
    splx(s);
    return error;
}
