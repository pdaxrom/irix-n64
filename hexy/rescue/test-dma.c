/* Exercise the real partition checks and transfer loop with an in-memory card. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
static volatile unsigned spi[12], uart[4];
#define SPI spi
#define UART uart
#define HEXY_SD_INSTALL
#define IP63_SD_DMA
#include "card.c"

static unsigned char media[RES_BYTES];
static unsigned reads, writes, pending, fail_write, corrupt;

int sd_receive_sector(uint8_t p[512]) { (void)p; assert(0); return -1; }
int sd_send_sector(const uint8_t p[512]) { (void)p; assert(0); return -1; }

int ip63_sd_dma(unsigned lba, const void *buf, unsigned n, int write)
{
    assert(!pending && !((unsigned long)buf & 511));
    assert(lba == start + RES_SECTORS && n == RES_SECTORS);
    if (write) {
        assert(buf == rescue_data);
        ++writes;
        if (fail_write) {
            memcpy(media, buf, 512);
            return -1;
        }
        memcpy(media, buf, RES_BYTES);
        if (corrupt) media[RES_BYTES-1] ^= 1;
    } else {
        assert(buf == current);
        ++reads;
        pending = 1;
    }
    return (int)n;
}

void flush_cache(void)
{
    /* A cached read can only see the new sector data after invalidation. */
    assert(pending);
    memcpy(current, media, RES_BYTES);
    pending = 0;
}

int main(void)
{
    struct rescue_range r = { .part=20, .start=4196352, .sectors=128, .offset=RES_SECTORS };
    selected = r.part;
    start = r.start;
    blocks = r.sectors;
    writable = card.block_addressed = 1;
    SPI[6] = 0x53524231;
    assert(!dma_run(0, current, 32, 0));
    SPI[4] = 0x30;
    assert(!dma_run(0, current, 1, 0) && !dma_run(0, current+1, 2, 1));
    memset(rescue_data, 0xa5, RES_BYTES);
    assert(!rescue_transfer(&r, 0) && r.changed && reads == 1 && !writes);
    assert(!rescue_transfer(&r, 1) && r.changed && reads == 3 && writes == 1);
    assert(!rescue_transfer(&r, 1) && !r.changed && reads == 4 && writes == 1);
    rescue_data[0]++;
    rescue_data[512]++;
    fail_write = 1;
    assert(rescue_transfer(&r, 1) && reads == 5 && writes == 2);
    assert(media[0] == rescue_data[0] && media[512] != rescue_data[512]);
    fail_write = 0;
    corrupt = 1;
    assert(rescue_transfer(&r, 1) && reads == 7 && writes == 3);
    r.offset = r.sectors;
    assert(rescue_transfer(&r, 1));
    r.offset = 0;
    assert(rescue_transfer(&r, 1)); /* invalid superblock */
    assert(ip63_disk_write(blocks-1, rescue_data, RES_BYTES) == SD_RANGE);
    writable = 0;
    assert(ip63_disk_write(0, rescue_data, RES_BYTES) == SD_PROTECTED);
    assert(!pending && reads == 7 && writes == 3);
    puts("PASS rescue DMA check, apply, verify, protection and partial write failure");
    return 0;
}
