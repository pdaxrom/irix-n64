/* Compile the board's SPI driver separately, with CMD25 enabled. Keep all
 * writes relative to a checked logical EFS partition on this SDHC card. */
#include "io.h"
#include "../ip63/spi.c"

static unsigned selected;
/* Pinned in the kernel's direct map. The ioctl passes only rescue_range. */
unsigned char rescue_data[RES_BYTES] __attribute__((aligned(512)));
static unsigned char current[RES_BYTES] __attribute__((aligned(512)));
extern void flush_cache(void);

static int read_current(unsigned off)
{
    int status = ip63_disk_read(off, current, RES_BYTES);
    flush_cache();
    return status;
}

static int efs(const unsigned char *sector)
{
    return !sector[28] && sector[29] == 7 && sector[30] == 0x29 &&
        (sector[31] == 0x59 || sector[31] == 0x5a);
}

int rescue_probe(struct rescue_range *r)
{
    selected = 0;
    if (r->part < 5 || r->part >= MYSD_MAXPART || ip63_disk(r->part) <= 0)
        return -1;
    if (partitions.part[r->part].type != 0x83 || !card.block_addressed ||
        start < 2048 || blocks < 128 || blocks % 128 || blocks > ~0u - start ||
        ip63_disk_read(1, current, 512) || !efs(current)) return -1;
    selected = r->part;
    r->start = start;
    r->sectors = blocks;
    r->changed = 0;
    return 0;
}

static int equal(const unsigned char *a, const unsigned char *b)
{
    typedef unsigned word __attribute__((may_alias));
    for (unsigned i = 0; i < RES_BYTES/4; i++)
        if (((const word *)a)[i] != ((const word *)b)[i]) return 0;
    return 1;
}

int rescue_transfer(struct rescue_range *r, int apply)
{
    unsigned off = r->offset;
    if (!selected || r->part != selected || r->start != start || r->sectors != blocks ||
        off % RES_SECTORS || off > blocks - RES_SECTORS ||
        (!off && !efs(rescue_data + 512))) return -1;
    unsigned t = sd_ticks();
    if (read_current(off)) return -1;
    r->read_us = (sd_ticks() - t) / 96;
    r->write_us = r->verify_us = 0;
    r->changed = !equal(rescue_data, current);
    if (!apply || !r->changed) return 0;
    t = sd_ticks();
    if (ip63_disk_write(off, rescue_data, RES_BYTES)) return -1;
    r->write_us = (sd_ticks() - t) / 96;
    t = sd_ticks();
    if (read_current(off) || !equal(rescue_data, current)) return -1;
    r->verify_us = (sd_ticks() - t) / 96;
    return 0;
}
