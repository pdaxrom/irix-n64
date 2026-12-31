/* Share the checked CRC, SDHC protocol and DOS partition scanner with
 * the boot firmware. Use the board's sector engine when available. */
#include "sd.h"
#include "myfpga_partitions.h"
#ifndef SPI
#define UART ((volatile unsigned *)0xb0000000u)
#define SPI ((volatile unsigned *)0xb0018000u)
#endif
#define HEXY_CPU_HZ 96000000u
#include <sd.c>
#include "myfpga_partitions.c"
static struct sd_card card;
unsigned ip63_capacity(void) { return card.sectors; }
static struct mysd_table partitions;
static unsigned start, blocks;
#ifdef HEXY_SD_INSTALL
static int writable;
#endif
uint32_t sd_ticks(void) { return UART[3]; }
void sd_select(int selected) { SPI[0] = selected ? 0 : 1; }
#define SPI_TX(b) (SPI[1] = (b))
#define SPI_RX() SPI[1]
#define SPI_STATUS() SPI[0]
#include "spi-byte.h"
unsigned ip63_sd_late(void) { return late_ready; }
static int read_once(void *arg, unsigned lba, uint8_t *data) {
    struct sd_card *c = arg;
    if (SPI[6] != 0x53524231) return sd_read_sector(c, lba, data);
    if (lba >= c->sectors) return SD_RANGE;
    int error = response(command(17, lba), 0);
    if (error) return release(error);
    unsigned then = sd_ticks();
    for (;;) {
        int token = sd_transfer(255);
        sd_last_token = (unsigned)token;
        if (token == 0xfe) break;
        if (token < 0) return release(SD_TRANSPORT);
        if (token != 255) return release(SD_RESPONSE);
        if (sd_ticks()-then >= HEXY_CPU_HZ) return release(SD_TIMEOUT);
    }
    SPI[4] = 1;
    unsigned n = 0;
    for (;;) {
        unsigned status = SPI[4];
        if (status & 2) {
            if (n == 512) { error = SD_TRANSPORT; break; }
            /* Reading the LE word grants the controller four more bytes. */
            unsigned word = SPI[5];
            data[n++] = word;
            data[n++] = word >> 8;
            data[n++] = word >> 16;
            data[n++] = word >> 24;
        } else if (status & 4) {
            if (status & 8) error = SD_CRC;
            else if (n != 512) error = SD_TRANSPORT;
            break;
        }
        if (sd_ticks()-then >= HEXY_CPU_HZ) { error = SD_TIMEOUT; break; }
    }
    SPI[4] = 0;
    return release(error);
}
/* Some cards resume a partially clocked CMD17 payload when selected
 * again, even across a board reset. CS alone does not discard that data.
 * Finish a full data packet plus its CRC and response latency with MOSI
 * held high. Arbitrary runs of FF in the payload are not an idle test. */
static void finish_read(unsigned divisor)
{
    if (SPI[6] == 0x53524231) SPI[4] = 0;
    SPI[0] = 0x101;
    SPI[2] = divisor;
    sd_transfer(255);
    sd_select(1);
    for (unsigned i=0; i<544; ++i)
        if (sd_transfer(255) < 0) break;
    release(0);
}
static unsigned divisor;
static unsigned retries;
unsigned ip63_sd_retries(void) { return retries; }
static int read_block(void *arg, unsigned lba, uint8_t *data)
{
    int e;
    for (unsigned n=0; n<4; ++n) {
        e = read_once(arg,lba,data);
        if (!e || e == SD_RANGE) break;
        ++retries;
        if (divisor < 15) divisor = 2*divisor+1;
        finish_read(divisor);
    }
    return e;
}
int ip63_disk(unsigned part)
{
    unsigned char sector[512];
    struct myfpga_sd_partition *p;
#ifdef HEXY_SD_INSTALL
    writable = 0;
#endif
    if (!part || part >= MYSD_MAXPART || SPI[3] != 0x53504931u) return -1;
    SPI[0] = 0x101;
    SPI[2] = MYFPGA_SD_INIT_DIV(HEXY_CPU_HZ);
    if (sd_initialize(&card)) {
        finish_read(MYFPGA_SD_INIT_DIV(HEXY_CPU_HZ));
        if (sd_initialize(&card)) return -2;
    }
    divisor = MYFPGA_SD_FAST_DIV(HEXY_CPU_HZ, SPI[7]);
    SPI[2] = divisor;
    if (read_block(&card, 0, sector)) return -3;
    if (mysd_scan(&partitions, card.sectors, sector, read_block, &card) && part >= 5)
        return -4;
    p = &partitions.part[part];
    if (!(p->flags & MYSD_PART_VALID) ||
        (p->flags & (MYSD_PART_CONTAINER | MYSD_PART_GPT)) ||
        p->sectors > 0x7fffffff) return -5;
    start = p->start;
    blocks = p->sectors;
#ifdef HEXY_SD_INSTALL
    writable = card.block_addressed && !(card.csd[14] & 0x30) &&
               blocks <= ~0u - start;
#endif
    return blocks;
}
#ifdef IP63_SD_DMA
int ip63_disk_dma_base(unsigned *base)
{
    if (!blocks || !card.block_addressed || blocks - 1 > ~0u - start ||
        SPI[6] != 0x53524231u || !(SPI[4] & 32)) return 0;
    *base = start;
    return 1;
}
#endif

/* Only kernels with pinned buffers and a completion handler opt in. */
static int dma_run(unsigned sector, const void *p, unsigned count, int write)
{
#ifdef IP63_SD_DMA
    extern int ip63_sd_dma(unsigned, const void *, unsigned, int);
    unsigned base;
    if (count > 1 && !((unsigned long)p & 511) && ip63_disk_dma_base(&base))
        return ip63_sd_dma(base + sector, p, count > 32 ? 32 : count, write);
#endif
    return 0;
}

int ip63_disk_read(unsigned sector, unsigned char *dst, unsigned len)
{
    if (len % 512 || sector >= blocks || len/512 > blocks-sector) return -1;
    while (len) {
        int n = dma_run(sector, dst, len / 512, 0);
        if (n < 0) return SD_TRANSPORT;
        if (!n) {
            int e = read_block(&card, start+sector, dst);
            if (e) return e;
            n = 1;
        }
        sector += n;
        dst += n * 512;
        len -= n * 512;
    }
    return 0;
}

#ifdef HEXY_SD_INSTALL
int ip63_disk_writable(void) { return writable; }

/* All callers pass partition-relative sectors. Never retry a partially
 * completed CMD25 as a fresh write or extend it across the next EBR. */
int ip63_disk_write(unsigned sector, const unsigned char *src, unsigned len)
{
    unsigned count = len / 512;
    if (!writable) return SD_PROTECTED;
    if (!count || len % 512 || sector >= blocks || count > blocks - sector)
        return SD_RANGE;
    while (count) {
        unsigned n = count > 32 ? 32 : count, written = 0;
        int transferred = dma_run(sector, src, n, 1);
        if (transferred < 0) return SD_WRITE_ERROR;
        if (transferred) {
            sector += transferred;
            src += transferred * 512;
            count -= transferred;
            continue;
        }
        int e = n > 1 ? sd_write_sectors(&card, start + sector, src, n, &written)
                      : SD_UNSUPPORTED;
        if (e == SD_UNSUPPORTED && !written) {
            for (unsigned i = 0; i < n; ++i) {
                e = sd_write_sector(&card, start + sector + i, src + i*512);
                if (e) break;
            }
        } else if (!e && written != n) return SD_WRITE_ERROR;
        if (e) return e;
        sector += n;
        src += n * 512;
        count -= n;
    }
    return SD_OK;
}
#endif
