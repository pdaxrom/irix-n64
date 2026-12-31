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
#include <sys/invent.h>
#include "hx.h"
extern unsigned ip63_capacity(void);
extern unsigned ip63_sd_retries(void);
extern unsigned ip63_sd_late(void);
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/immu.h>
extern dev_t rootdev;
extern dev_t ip63_vardev;
extern int ip63_var_blocks;
extern int ip63_var_io(buf_t *);
extern void flush_cache(void);
int iprddevflag = D_MP;
extern char *ip63_argv[], arg_root[];
extern int ip63_disk(unsigned), ip63_disk_read(unsigned, unsigned char *, unsigned);
static int blocks;
static mutex_t bus;
static int writable, writer, checking, remount;
#ifndef IP63_RESCUE
#define IP63_SD_WRITE
extern int ip63_disk_writable(void);
extern int ip63_disk_write(unsigned, const unsigned char *, unsigned);
#endif
#define REGISTER_RAW_ROOT ip63_register_raw_root
#define ROOT_STRATEGY iprdstrategy
#include "../../n64/common/raw-root.h"
static unsigned root_blocks(void) { return blocks; }

#define SD_PORT ((volatile unsigned *)0xb0018000u)
#include "sd-dma.h"

#ifdef IP63_SD_WRITE
extern int ip63_disk_dma_base(unsigned *);
static void sd_invalidate_data(void)
{
    *(volatile unsigned *)0xb0030024u = 2;
    __synchronize();
}
#include "sd-queue.h"
#endif

static void init_dma(void)
{
    spinlock_init(&dma_lock, "sddma");
    sv_init(&dma_wait, SV_DEFAULT, "sddma");
}

#ifdef IP63_RESCUE
/* The updater must boot even without a working SD controller or partition. */
extern unsigned char rescue_efs[], rescue_end[];
static int ram_read(unsigned block, unsigned char *dst, unsigned bytes)
{
    if (block >= blocks || bytes > (blocks - block) * 512) return -1;
    bcopy(rescue_efs + block * 512, dst, bytes);
    return 0;
}
#define ip63_disk_read ram_read
void ip63_sd_init(void)
{
    blocks = (rescue_end - rescue_efs) / 512;
    mutex_init(&bus, MUTEX_DEFAULT, "ramroot");
    init_dma();
    ip63_register_raw_root();
    printf("IP63 rescue RAM root %d sectors read-only\n", blocks);
}
#else
void ip63_sd_init(void)
{
    extern char arg_rootrw[];
    int part = 0;
    char *p = arg_root[0] ? arg_root : ip63_argv[0];
    if (strncmp(p, "sd0p", 4)) panic("IP63 invalid disk %s", p);
    p += 4;
    while (*p >= '0' && *p <= '9' && part < 32) part = part*10 + *p++ - '0';
    if (!part || part >= 32 || (*p && (*p != ':' || arg_root[0])))
        panic("IP63 invalid root partition");
    blocks = ip63_disk(part);
    if (blocks <= 0) panic("IP63 sd0p%d probe error %d",part,blocks);
    if (!strcmp(arg_rootrw, "1")) {
        writable = ip63_disk_writable();
        if (!writable) printf("IP63 sd0p%d write unavailable\n", part);
    }
    mutex_init(&bus,MUTEX_DEFAULT,"sdspi");
    init_dma();
    sd_stats.enabled = ip63_disk_dma_base(&sd_base);
    if (sd_stats.enabled) printf("IP63 SD DMA queue enabled\n");
    ip63_register_raw_root();
    add_to_inventory(INV_BUS,HX_SPI,0,0,0);
    device_inventory_add(rootdev,INV_DISK,HX_SD,part,0,ip63_capacity());
    printf("IP63 sd0p%d %d sectors %s\n",part,blocks,
           writable ? "read-only until root check" : "read-only");
}
#endif
/* Negative for RAM filesystems, early boot and controllers without DMA. */
int ip63_efs_depth(dev_t dev)
{
#ifdef IP63_SD_WRITE
    if (dev == rootdev && remount && sd_stats.enabled) {
        int s = spl7();
        int depth = sd_stats.depth;
        splx(s);
        return depth;
    }
#endif
    return -1;
}
int ip63_efs_atime(dev_t dev)
{
    extern char arg_rootatime[];
    return dev != rootdev || arg_rootatime[0] == '1';
}
int ip63_begin_remount(void)
{
    if (!writable) return EROFS;
    if (writer || remount) return EBUSY;
    remount = 1;
    return 0;
}
void ip63_end_remount(int error)
{
    if (error) remount = 0;
    else printf("EFS root mounted read-write after check\n");
}
int iprdopen(dev_t *dev, int flags, int otyp, cred_t *cred)
{
    if (*dev == ip63_vardev && *dev != NODEV) return 0;
    if ((*dev != rootdev && *dev != raw_root) || *dev == NODEV || blocks <= 0) return ENXIO;
    if (!(flags & FWRITE)) return 0;
    if (!writable) return EROFS;
    if (*dev == raw_root) {
        if ((flags & FREAD) || cred->cr_uid) return EPERM;
        if (writer || remount) return EBUSY;
        writer = 1;
        return 0;
    }
    return remount ? 0 : EROFS;
}
int iprdclose(dev_t dev, int flags, int otyp, cred_t *cred)
{
    if (dev == raw_root) writer = checking = 0;
    return 0;
}
int iprdsize(dev_t dev)
{
    if (dev == ip63_vardev && dev != NODEV) return ip63_var_blocks;
    return dev == rootdev ? blocks : -1;
}
int iprdstrategy(buf_t *bp)
{
    int error = 0;
    if (bp->b_edev == ip63_vardev && ip63_vardev != NODEV)
        error = ip63_var_io(bp);
    else if (!(bp->b_flags & B_READ) && (!writable || (!checking && !remount))) error = EROFS;
    else if (bp->b_edev != rootdev || bp->b_blkno < 0 || bp->b_blkno >= blocks ||
             bp->b_bcount % 512 || bp->b_bcount / 512 > blocks - bp->b_blkno)
        error = ENXIO;
    else {
        int mapped = BP_ISMAPPED(bp);
        unsigned char *p = (unsigned char *)bp_mapin(bp);
        if (!p) error = EIO;
        else {
            int status;
            unsigned before, late;
            mutex_lock(&bus, PZERO);
#ifdef IP63_SD_WRITE
            if (sd_can_queue(p, bp->b_bcount)) {
                sd_enqueue(bp, mapped);
                mutex_unlock(&bus);
                return 0;
            }
            sd_drain();
#endif
            before = ip63_sd_retries();
            late = ip63_sd_late();
#ifdef IP63_SD_WRITE
            if (!(bp->b_flags & B_READ)) {
                flush_cache();
                status = ip63_disk_write(bp->b_blkno, p, bp->b_bcount);
            } else
#endif
                status = ip63_disk_read(bp->b_blkno, p, bp->b_bcount);
            if (ip63_sd_late() != late && late < 8)
                printf("IP63 SD late RX %u block %d status %d\n",
                       ip63_sd_late(), (int)bp->b_blkno, status);
            if (ip63_sd_retries() != before && ip63_sd_retries() <= 8)
                printf("IP63 SD retry %u block %d status %d\n",
                       ip63_sd_retries(), (int)bp->b_blkno, status);
            mutex_unlock(&bus);
            if (status) {
                printf("IP63 SD %s failed at %d bytes=%d status=%d\n",
                       (bp->b_flags & B_READ) ? "read" : "write",
                       (int)bp->b_blkno, bp->b_bcount, status);
                error = EIO;
            }
            flush_cache();
            if (!mapped) bp_mapout(bp);
        }
    }
    bp->b_resid = error ? bp->b_bcount : 0;
    if (error) {
        printf("IP63 strategy block=%d flags=%x error=%d\n",
               (int)bp->b_blkno,(int)bp->b_flags,error);
        bioerror(bp, error);
    }
    iodone(bp);
    return 0;
}
