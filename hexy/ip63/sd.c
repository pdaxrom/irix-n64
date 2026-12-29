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
#define REGISTER_RAW_ROOT ip63_register_raw_root
#define ROOT_STRATEGY iprdstrategy
#include "../../n64/common/raw-root.h"
static unsigned root_blocks(void) { return blocks; }

void ip63_sd_init(void)
{
    int part = 0;
    char *p = arg_root[0] ? arg_root : ip63_argv[0];
    if (strncmp(p, "sd0p", 4)) panic("IP63 invalid disk %s", p);
    p += 4;
    while (*p >= '0' && *p <= '9' && part < 32) part = part*10 + *p++ - '0';
    if (!part || part >= 32 || (*p && (*p != ':' || arg_root[0])))
        panic("IP63 invalid root partition");
    blocks = ip63_disk(part);
    if (blocks <= 0) panic("IP63 sd0p%d probe error %d",part,blocks);
    mutex_init(&bus,MUTEX_DEFAULT,"sdspi");
    ip63_register_raw_root();
    add_to_inventory(INV_BUS,HX_SPI,0,0,0);
    device_inventory_add(rootdev,INV_DISK,HX_SD,part,0,ip63_capacity());
    printf("IP63 sd0p%d %d sectors read-only\n",part,blocks);
}
int ip63_efs_atime(dev_t dev) { return dev != rootdev; }
int ip63_begin_remount(void) { return EROFS; }
void ip63_end_remount(int error) {}
int iprdopen(dev_t *dev, int flags, int otyp, cred_t *cred)
{
    if (*dev == ip63_vardev && *dev != NODEV) return 0;
    if ((*dev != rootdev && *dev != raw_root) || *dev == NODEV || blocks <= 0) return ENXIO;
    return (flags & FWRITE) ? EROFS : 0;
}
int iprdclose(dev_t dev, int flags, int otyp, cred_t *cred) { return 0; }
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
    else if (!(bp->b_flags & B_READ)) error = EROFS;
    else if (bp->b_edev != rootdev || bp->b_blkno < 0 || bp->b_blkno >= blocks)
        error = ENXIO;
    else {
        int mapped = BP_ISMAPPED(bp);
        unsigned char *p = (unsigned char *)bp_mapin(bp);
        if (!p) error = EIO;
        else {
            int status;
            unsigned before, late;
            mutex_lock(&bus, PZERO);
            before = ip63_sd_retries();
            late = ip63_sd_late();
            status = ip63_disk_read(bp->b_blkno, p, bp->b_bcount);
            if (ip63_sd_late() != late && late < 8)
                printf("IP63 SD late RX %u block %d status %d\n",
                       ip63_sd_late(), (int)bp->b_blkno, status);
            if (ip63_sd_retries() != before && ip63_sd_retries() <= 8)
                printf("IP63 SD retry %u block %d status %d\n",
                       ip63_sd_retries(), (int)bp->b_blkno, status);
            mutex_unlock(&bus);
            if (status) {
                printf("IP63 SD read failed at %d bytes=%d status=%d\n",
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
