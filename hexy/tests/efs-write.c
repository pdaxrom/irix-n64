/* Exercise the IP63 EFS policy without mounting an EFS image. */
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
    unsigned i_sd_first, i_sd_end;
    int i_sd_error;
};
typedef struct buf {
    unsigned b_flags, b_bcount;
    int b_error;
    void *b_fsprivate3;
    void (*b_relse)(struct buf *);
    void (*b_iodone)(struct buf *);
} buf_t;
static int depth, calls, done, fail;
static off_t first, last;
static int spl7(void) { return 7; }
static void splx(int s) { assert(s == 7); }
int ip63_efs_depth(dev_t dev) { return dev == 20 ? depth : -1; }
void decluster(buf_t *bp) { (void)bp; }
static void iodone(buf_t *bp)
{
    assert(!bp->b_iodone && !bp->b_fsprivate3);
    done++;
}
static int chunkpush(struct inode *ip, off_t lo, off_t hi, unsigned flags)
{
    assert(ip->i_dev == 20 && flags == (B_ASYNC | B_BDFLUSH));
    first = lo;
    last = hi;
    calls++;
    return fail;
}
#include "../ip63/efs-write.h"

int main(void)
{
    struct inode ip = { .i_dev = 20 }, ram = { 0 };
    struct hx_efs_write stats;
    buf_t bp = { .b_flags = B_ASYNC | B_PAGEIO, .b_bcount = 32768,
                 .b_relse = decluster };
    unsigned n;
    for (n = 1024; n <= 32768; n += 1024)
        ip63_writebehind(&ip, n, 1024, (n - 1024) % 16384, 16384);
    assert(calls == 1 && first == 0 && last == 32767);
    ip63_writebehind(&ip, 49152, 16384, 0, 16384);
    ip63_writebehind(&ip, 81920, 16384, 0, 16384); /* seek */
    ip63_writebehind(&ip, 82944, 1024, 0, 16384);
    assert(calls == 1);
    ip63_writebehind(&ip, 98304, 15360, 1024, 16384);
    assert(calls == 2 && first == 65536 && last == 98303);
    ip63_writebehind(&ip, 1024, 512, 512, 16384);
    assert(!ip.i_sd_end);
    depth = IP63_WRITE_HIGHWATER;
    ip63_writebehind(&ip, 32768, 32768, 0, 32768);
    depth = 0;
    ip63_writebehind(&ram, 32768, 32768, 0, 32768);
    assert(calls == 2);
    fail = ENOSPC;
    ip63_writebehind(&ip, 65536, 32768, 0, 32768);
    assert(first == 32768 && last == 65535);
    assert(ip63_sync_error(&ip, 0, 0) == ENOSPC);
    assert(ip63_sync_error(&ip, 0, 1) == ENOSPC);
    assert(!ip63_sync_error(&ip, 0, 1));
    ip63_track_write(&ram, &bp);
    assert(!bp.b_iodone);
    bp.b_flags |= B_READ;
    ip63_track_write(&ip, &bp);
    assert(!bp.b_iodone);
    bp.b_flags &= ~B_READ;
    bp.b_flags &= ~B_ASYNC;
    ip63_track_write(&ip, &bp);
    assert(!bp.b_iodone);
    bp.b_flags |= B_ASYNC;
    bp.b_fsprivate3 = &ram;
    ip63_track_write(&ip, &bp);
    assert(!bp.b_iodone && bp.b_fsprivate3 == &ram);
    bp.b_fsprivate3 = 0;
    bp.b_iodone = iodone;
    ip63_track_write(&ip, &bp);
    assert(bp.b_iodone == iodone && !bp.b_fsprivate3);
    bp.b_iodone = 0;
    ip63_track_write(&ip, &bp);
    assert(bp.b_iodone == ip63_write_done);
    bp.b_iodone(&bp);
    assert(done == 1 && !ip63_sync_error(&ip, 0, 1));
    bp.b_relse = 0;
    ip63_track_write(&ip, &bp);
    bp.b_flags |= B_ERROR;
    bp.b_iodone(&bp);
    assert(done == 2 && ip63_sync_error(&ip, 0, 0) == EIO);
    bp.b_error = ENOSPC;
    ip63_track_write(&ip, &bp);
    bp.b_iodone(&bp);
    assert(done == 3 && ip63_sync_error(&ip, 0, 1) == EIO);
    assert(!ip63_sync_error(&ip, 0, 1));
    assert(ip63_sync_error(&ip, EIO, 1) == EIO);
    ip63_efs_snapshot(&stats);
    assert(stats.pushes == 3 && stats.deferred == 1 && stats.errors == 2);
    assert(stats.clusters == 1 && stats.sectors == 64);
    puts("PASS IP63 EFS ranges, short writes, pressure, RAM and fsync errors");
    return 0;
}
