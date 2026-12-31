/* Exercise the IP64 USB EFS policy without an IRIX buffer cache. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <sys/types.h>

#define B_ASYNC 1
#define B_BDFLUSH 2
#define B_PAGEIO 4
#define B_READ 8
#define B_ERROR 16
#define itov(ip) (ip)

struct inode {
    dev_t i_dev;
    unsigned i_usb_first, i_usb_end;
    volatile int i_usb_error;
};
typedef struct buf {
    unsigned b_flags;
    int b_error;
    void *b_fsprivate3;
    void (*b_iodone)(struct buf *);
} buf_t;

static int calls, fail, done;
static off_t first, last;
static int spl7(void) { return 7; }
static void splx(int s) { assert(s == 7); }
static int ipum_is_block(dev_t dev) { return dev == 2; }
static void iodone(buf_t *bp)
{
    assert(!bp->b_iodone && !bp->b_fsprivate3);
    done++;
}
static int chunkpush(struct inode *ip, off_t lo, off_t hi, unsigned flags)
{
    assert(ipum_is_block(ip->i_dev) && flags == (B_ASYNC | B_BDFLUSH));
    first = lo;
    last = hi;
    calls++;
    return fail;
}
#include "efs-write.h"

int main(void)
{
    struct inode ip = { .i_dev = 2 }, other = { 0 };
    buf_t bp = { .b_flags = B_ASYNC | B_PAGEIO };
    unsigned n;
    ip64_writebehind(&other, 65536, 65536, 0, 65536);
    ip64_writebehind(&ip, 32768, 32768, 0, 32768);
    assert(!calls && !other.i_usb_end);
    ip64_writebehind(&ip, 65536, 32768, 0, 32768);
    assert(calls == 1 && first == 0 && last == 65535);
    for (n = 65536; n < 131072; n += 1024)
        ip64_writebehind(&ip, n + 1024, 1024, n % 32768, 32768);
    assert(calls == 2 && first == 65536 && last == 131071);

    /* Skip one block, then start a new run in the middle of a block. */
    ip64_writebehind(&ip, 32768, 32768, 0, 32768);
    ip64_writebehind(&ip, 98304, 32768, 0, 32768);
    ip64_writebehind(&ip, 32768, 16384, 16384, 32768);
    assert(!ip.i_usb_end && calls == 2);
    ip64_writebehind(&ip, 65536, 32768, 0, 32768);
    assert(calls == 2);
    fail = ENOSPC;
    ip64_writebehind(&ip, 98304, 32768, 0, 32768);
    assert(calls == 3 && first == 32768 && last == 98303);
    assert(ip64_sync_error(&ip, 0, 0) == ENOSPC);
    assert(ip64_sync_error(&ip, 0, 1) == ENOSPC);
    assert(!ip64_sync_error(&ip, 0, 1));

    ip64_track_write(&other, &bp);
    assert(!bp.b_iodone);
    bp.b_flags |= B_READ;
    ip64_track_write(&ip, &bp);
    assert(!bp.b_iodone);
    bp.b_flags = B_PAGEIO;
    ip64_track_write(&ip, &bp);
    assert(!bp.b_iodone);
    bp.b_flags |= B_ASYNC;
    bp.b_fsprivate3 = &other;
    ip64_track_write(&ip, &bp);
    assert(!bp.b_iodone && bp.b_fsprivate3 == &other);
    bp.b_fsprivate3 = 0;
    bp.b_iodone = iodone;
    ip64_track_write(&ip, &bp);
    assert(bp.b_iodone == iodone && !bp.b_fsprivate3);
    bp.b_iodone = 0;
    ip64_track_write(&ip, &bp);
    assert(bp.b_iodone == ip64_write_done);
    bp.b_iodone(&bp);
    assert(done == 1 && !ip64_sync_error(&ip, 0, 1));

    /* Preserve the first completion error, even after USB detach. */
    ip64_track_write(&ip, &bp);
    bp.b_flags |= B_ERROR;
    bp.b_iodone(&bp);
    assert(done == 2 && ip64_sync_error(&ip, 0, 0) == EIO);
    bp.b_error = ENOSPC;
    ip64_track_write(&ip, &bp);
    bp.b_iodone(&bp);
    ip.i_dev = 0;
    assert(done == 3 && ip64_sync_error(&ip, 0, 1) == EIO);
    assert(!ip64_sync_error(&ip, 0, 1));
    ip.i_dev = 2;
    assert(ip64_sync_error(&ip, EIO, 1) == EIO);
    puts("PASS IP64 USB EFS writeback ranges, seeks, short writes and fsync errors");
    return 0;
}
