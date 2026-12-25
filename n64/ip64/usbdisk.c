/* IRIX block and raw front ends for the ReBSD umass disk backend.
 * Only the USB service thread touches transport state. The strategy
 * routine queues mapped IRIX buffers, including requests from physio. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/conf.h>
#include <sys/buf.h>
#include <sys/errno.h>
#include <sys/hwgraph.h>
#include <sys/kmem.h>
#include <sys/sema.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <disk/disk.h>
#include <disk/disk.c> /* ReBSD partition discovery on the USB service thread */
#include "cart.h"

extern void flush_cache(void);
int ipumdevflag = D_MP;

/* ReBSD umass currently exposes one device and LUN 0. Use fresh vertices
 * on reattach so old file descriptors cannot address a replacement. */
static struct disk_attach_args media;
struct slice {
    dev_t block, raw;
    unsigned start, count;
    char name[12];
};
static struct slice slices[1 + DISK_PARTITIONS];
static vertex_hdl_t diskdir, rawdir;
static lock_t qlock;
static sv_t work;
static buf_t *head, *tail;

void
ipum_queue_init(void)
{
    spinlock_init(&qlock, "umass");
    sv_init(&work, SV_DEFAULT, "umass");
}

static void
remove_node(vertex_hdl_t dir, vertex_hdl_t node, char *name)
{
    hwgraph_edge_remove(dir, name, 0);
    hwgraph_vertex_destroy(node);
}

static int
add_slice(unsigned i, unsigned start, unsigned count)
{
    vertex_hdl_t b, r;
    struct slice *p = &slices[i];
    if (i) sprintf(p->name, "usb0p%u", i);
    else sprintf(p->name, "usb0");
    if (hwgraph_block_device_add(diskdir, p->name, "ipum", &b) != GRAPH_SUCCESS)
        return ENXIO;
    hwgraph_chmod(b, 0600);
    if (hwgraph_char_device_add(rawdir, p->name, "ipum", &r) != GRAPH_SUCCESS) {
        remove_node(diskdir, b, p->name);
        return ENXIO;
    }
    hwgraph_chmod(r, 0600);
    p->block = vhdl_to_dev(b);
    p->raw = vhdl_to_dev(r);
    p->start = start;
    p->count = count;
    return 0;
}

int
disk_attach(const struct disk_attach_args *args, unsigned *handle)
{
    struct disk_softc *sc;
    disk_sector_t start, count;
    unsigned i;
    int s;
    if (media.da_arg || !args->da_sector_count || args->da_sector_size != BBSIZE ||
        args->da_sector_count > 0xffffffffu)
        return ENXIO;
    if (!diskdir && hwgraph_path_add(hwgraph_root, "disk", &diskdir) != GRAPH_SUCCESS)
        return ENXIO;
    if (!rawdir && hwgraph_path_add(hwgraph_root, "rdisk", &rawdir) != GRAPH_SUCCESS)
        return ENXIO;
    /* Run discovery directly on the backend. Waiting on the IRIX strategy
     * queue here would wait for the very thread executing this callback. */
    sc = kmem_zalloc(sizeof(*sc), KM_SLEEP);
    sc->ds_ops = args->da_ops;
    sc->ds_arg = args->da_arg;
    sc->ds_sector_count = args->da_sector_count;
    if (disk_revalidate(sc) || add_slice(0, 0, (unsigned)sc->ds_sector_count)) {
        kmem_free(sc, sizeof(*sc));
        return EIO;
    }
    for (i = 1; i <= DISK_PARTITIONS; i++) {
        if (disk_table_region(&sc->ds_table, sc->ds_sector_count, i,
                              &start, &count) || !start) continue;
        if (add_slice(i, (unsigned)start, (unsigned)count)) {
            printf("umass: cannot register partition %u\n", i);
            continue;
        }
        printf("umass: %s %s start=%u sectors=%u\n", slices[i].name,
            sc->ds_table.dt_from_backup ? "GPT-backup" :
            sc->ds_table.dt_scheme == DISK_SCHEME_GPT ? "GPT" : "MBR",
            (unsigned)start, (unsigned)count);
    }
    kmem_free(sc, sizeof(*sc));
    s = mutex_spinlock(&qlock);
    media = *args;
    *handle = slices[0].block;
    mutex_spinunlock(&qlock, s);
    printf("umass: /hw/disk/usb0 /hw/rdisk/usb0 sectors=%u bytes=%u\n",
           (unsigned)args->da_sector_count, args->da_sector_size);
    return 0;
}

static void
complete(buf_t *bp, int error)
{
    bp->b_resid = error ? bp->b_bcount : 0;
    if (error) bioerror(bp, error);
    iodone(bp);
}

void
disk_detach(unsigned handle, void *arg)
{
    buf_t *bp, *next;
    struct slice *p;
    int s;
    if (arg != media.da_arg || handle != slices[0].block) return;
    s = mutex_spinlock(&qlock);
    media.da_arg = 0;
    bp = head;
    head = tail = 0;
    mutex_spinunlock(&qlock, s);

    /* Reject new strategies before binval can submit any delayed writes. */
    for (; bp; bp = next) {
        next = bp->av_forw;
        bp->av_forw = 0;
        complete(bp, ENXIO);
    }
    for (p = slices; p <= slices + DISK_PARTITIONS; ++p) {
        if (!p->count) continue;
        binval(p->block);
        remove_node(diskdir, dev_to_vhdl(p->block), p->name);
        remove_node(rawdir, dev_to_vhdl(p->raw), p->name);
        p->count = 0;
    }
}

static struct slice *
region(dev_t dev)
{
    struct slice *p;
    if (dev != NODEV && media.da_arg)
        for (p = slices; p <= slices + DISK_PARTITIONS; ++p)
            if (p->count && (dev == p->block || dev == p->raw)) return p;
    return NULL;
}

static unsigned
blocks(dev_t dev)
{
    struct slice *p = region(dev);
    return p ? p->count : 0;
}

int
ipumopen(dev_t *dev, int flags, int otype, cred_t *cred)
{
    return blocks(*dev) ? 0 : ENXIO;
}

int ipumclose(dev_t dev, int flags, int otype, cred_t *cred) { return 0; }

int
ipumsize(dev_t dev)
{
    unsigned n = blocks(dev);
    return n && n <= 0x7fffffff ? (int)n : -1;
}

int
ipumsize64(dev_t dev, daddr_t *size)
{
    *size = blocks(dev);
    return *size ? 0 : ENXIO;
}

int
ipumstrategy(buf_t *bp)
{
    int s = mutex_spinlock(&qlock);
    unsigned n = blocks(bp->b_edev);
    if (!n || bp->b_blkno < 0 || bp->b_blkno >= n ||
        bp->b_bcount % BBSIZE || bp->b_bcount / BBSIZE > n - bp->b_blkno) {
        mutex_spinunlock(&qlock, s);
        complete(bp, n ? EINVAL : ENXIO);
        return 0;
    }
    bp->av_forw = 0;
    if (tail) tail->av_forw = bp;
    else head = bp;
    tail = bp;
    mutex_spinunlock(&qlock, s);
    sv_signal(&work);
    return 0;
}

static int
raw_io(dev_t dev, uio_t *uio, int flags)
{
    unsigned n = blocks(dev);
    off_t lba;
    if (!n) return ENXIO;
    if (uio->uio_offset < 0 || uio->uio_offset % BBSIZE ||
        uio->uio_resid % BBSIZE) return EINVAL;
    lba = uio->uio_offset / BBSIZE;
    if (lba == n && flags == B_READ) return 0;
    if (lba >= n || uio->uio_resid / BBSIZE > n - lba) return ENOSPC;
    if (!uio->uio_resid) return 0;
    return biophysio(ipumstrategy, 0, dev, flags, lba, uio);
}

int ipumread(dev_t dev, uio_t *uio, cred_t *cr) { return raw_io(dev, uio, B_READ); }
int ipumwrite(dev_t dev, uio_t *uio, cred_t *cr) { return raw_io(dev, uio, B_WRITE); }

/* Wait for work or the next hub poll. Service one request per iteration
 * so a stream of disk requests cannot starve disconnect processing. */
void
ipum_service(void)
{
    buf_t *bp;
    timespec_t wait, left;
    unsigned lba, count;
    int s, mapped, error;
    char *data;

    s = mutex_spinlock(&qlock);
    bp = head;
    if (!bp) {
        wait.tv_sec = 0;
        wait.tv_nsec = 50000000;
        sv_timedwait(&work, PZERO, &qlock, s, 0, &wait, &left);
        return;
    }
    head = bp->av_forw;
    if (!head) tail = 0;
    bp->av_forw = 0;
    mutex_spinunlock(&qlock, s);

    /* Only this worker can detach or replace a disk. Keep b_blkno
     * partition-relative for the IRIX buffer cache and iodone. */
    lba = region(bp->b_edev)->start + bp->b_blkno;
    count = bp->b_bcount / BBSIZE;
    if (!count || !media.da_ops->dbo_present(media.da_arg)) {
        complete(bp, count ? ENXIO : 0);
        return;
    }
    mapped = BP_ISMAPPED(bp);
    data = bp_mapin(bp);
    error = EIO;
    if (data) {
        flush_cache();
        if (bp->b_flags & B_READ)
            error = media.da_ops->dbo_read(media.da_arg, lba, count, data);
        else {
            error = media.da_ops->dbo_write(media.da_arg, lba, count, data);
            if (!error) error = media.da_ops->dbo_flush(media.da_arg);
        }
        flush_cache();
        if (!mapped) bp_mapout(bp);
    }
    complete(bp, error);
}
