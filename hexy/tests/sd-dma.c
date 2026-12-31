/* IP63 page mapping, completion IRQ and timeout handling without a board. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include "../ip63/hx.h"

#define IP63_SD_WRITE
#define IP63_RAM_BYTES 0x08000000
#define NBPP 4096u
typedef unsigned paddr_t;
typedef int lock_t, sv_t;
typedef struct timespec timespec_t;
#define PZERO 0
static unsigned char data[NBPP*5] __attribute__((aligned(NBPP)));
static unsigned pages[5], tick, sleeps, signals, fences;
static volatile unsigned SD_PORT[12];
volatile unsigned ip63_init_pid;
static int masked;
enum scenario { INTERRUPT, LOST, SPURIOUS, CANCEL, ERROR, POLL };
static enum scenario mode;

static unsigned kvtophys(void *p)
{
    unsigned i = (unsigned)((unsigned char *)p - data);
    assert(i < sizeof(data));
    return pages[i/NBPP] + i%NBPP;
}
static int mutex_spinlock(lock_t *lock) { assert(!*lock); return *lock = 1; }
static void mutex_spinunlock(lock_t *lock, int s)
{
    assert(*lock && s == 1);
    *lock = 0;
}
static int getsr(void) { return masked; }
static int isspl0(int sr) { return !sr; }
static void sv_signal(sv_t *sv) { (void)sv; signals++; }
static void panic(const char *msg) { puts(msg); abort(); }
static void sv_timedwait(sv_t *, int, lock_t *, int, int, timespec_t *, void *);
#include "../ip63/sd-dma.h"

#define HZ 100
#define B_READ 1
#define KERNELSTACK 0xffffd000ul
#define KSTACKPAGE (KERNELSTACK - NBPP)
typedef struct buf {
    unsigned b_flags, b_bcount, b_resid, b_blkno;
    unsigned char *b_dmaaddr;
    struct buf *av_forw;
    void *b_private;
    int done, error, unmapped;
} buf_t;
static unsigned invalidated;
static void (*timer)(void *);
static int spl7(void) { int old = masked; masked = 1; return old; }
static void splx(int old) { assert(masked); masked = old; }
static void timeout(void (*fn)(void *), void *arg, int delay)
{
    assert(!timer && !arg && delay == HZ);
    timer = fn;
}
static void expire(void)
{
    void (*fn)(void *) = timer;
    assert(fn);
    timer = NULL;
    fn(0);
}
static void sd_invalidate_data(void) { invalidated++; }
static void bioerror(buf_t *bp, int err) { bp->error = err; }
static void bp_mapout(buf_t *bp) { assert(!bp->unmapped++); }
static void iodone(buf_t *bp)
{
    assert(!bp->av_forw && !bp->b_private && !bp->done);
    bp->done = 1;
}
#include "../ip63/sd-queue.h"

void __synchronize(void) { fences++; }
unsigned sd_ticks(void)
{
    if (mode == POLL && DMA_CTL == 1) DMA_CTL = DMA_DONE;
    return tick;
}
static void sv_timedwait(sv_t *sv, int pri, lock_t *lock, int s, int flags,
                         timespec_t *ts, void *unused)
{
    assert(sv == &dma_wait && !pri && !flags && !unused);
    mutex_spinunlock(lock, s);
    sleeps++;
    if (mode == CANCEL && sleeps == 2) {
        assert(DMA_CTL == 8);
        DMA_CTL = DMA_DONE | DMA_IRQ | (9 << 8);
        assert(ip63_sd_irq());
        return;
    }
    assert(DMA_CTL == 7 && ts->tv_sec == 3);
    if (mode == CANCEL) {
        tick += 3u * 96000000u;
        return;
    }
    if (mode == SPURIOUS && sleeps == 1) {
        assert(!ip63_sd_irq());
        return;
    }
    DMA_CTL = DMA_DONE | DMA_IRQ;
    if (mode == ERROR) DMA_CTL |= (4 << 8) | (1 << 16);
    if (mode != LOST) assert(ip63_sd_irq());
}

static void run(enum scenario test, int expected, unsigned waits, unsigned irqs)
{
    mode = test;
    sleeps = signals = fences = 0;
    tick = 0xf0000000u;
    assert(ip63_sd_dma(72, data+512, 32, test != POLL) == expected);
    assert(SD_PORT[9] == pages[0]+512 && SD_PORT[10] == 72 && SD_PORT[11] == 15);
    assert(!waiting && !dma_lock && !DMA_CTL && !ip63_sd_irq());
    assert(sleeps == waits && signals == irqs && fences == 2);
}

static void test_queue(void)
{
    struct hx_sd_dma sample;
    buf_t r = { .b_flags = B_READ, .b_bcount = 3*NBPP, .b_blkno = 13,
                .b_dmaaddr = data };
    buf_t w = { .b_bcount = 16*512, .b_blkno = 512, .b_dmaaddr = data+2*NBPP };
    buf_t next = { .b_flags = B_READ, .b_bcount = 512,
                   .b_blkno = 72, .b_dmaaddr = data+4*NBPP };
    buf_t cancel = w;
    mode = INTERRUPT;
    sd_base = 4196352;
    assert(!sd_can_queue(data, NBPP));
    sd_stats.enabled = 1;
    masked = 1;
    assert(!sd_can_queue(data, NBPP));
    masked = 0;
    assert(!sd_can_queue(data+1, NBPP) && !sd_can_queue(data, 17));
    assert(!sd_can_queue(data, 4*NBPP)); /* unaddressable last page */
    pages[3] = 0x30000;
    pages[4] = 0x40000;
    assert(sd_can_queue(data, sizeof(data)));
    sd_enqueue(&r, 0);
    sd_enqueue(&w, 1);
    sd_enqueue(&next, 1);
    assert(!r.done && !w.done && !next.done && !ip63_sd_irq());
    assert(DMA_CTL == 5 && SD_PORT[10] == sd_base+13 && SD_PORT[11] == 16);
    DMA_CTL = DMA_DONE | DMA_IRQ;
    assert(ip63_sd_irq() && r.b_resid == NBPP && !r.done && !invalidated);
    assert(SD_PORT[9] == pages[2] && SD_PORT[10] == sd_base+29);
    DMA_CTL = DMA_DONE | DMA_IRQ;
    assert(ip63_sd_irq() && r.done && !r.b_resid && r.unmapped && invalidated == 1);
    assert(DMA_CTL == 7 && SD_PORT[10] == sd_base+512 && SD_PORT[11] == 8);
    DMA_CTL = DMA_DONE | DMA_IRQ;
    assert(ip63_sd_irq() && !w.done && w.b_resid == NBPP);
    DMA_CTL = DMA_DONE | DMA_IRQ | (5 << 8) | (1 << 16);
    assert(ip63_sd_irq() && w.done && w.error == EIO && !w.unmapped);
    assert(w.b_resid == NBPP && SD_PORT[10] == sd_base+72 && SD_PORT[11] == 1);
    DMA_CTL = DMA_DONE;
    expire(); /* lost IRQ */
    assert(next.done && invalidated == 2 && !timer && !sd_head && !sd_tail);
    tick = 0xff000000u;
    sd_enqueue(&cancel, 0);
    tick += 3u * 96000000u;
    expire();
    assert(!cancel.done && !cancel.unmapped && DMA_CTL == 8 && timer);
    DMA_CTL = DMA_BUSY;
    expire();
    assert(!cancel.done && !cancel.unmapped);
    DMA_CTL = DMA_DONE | DMA_IRQ | (9 << 8);
    assert(ip63_sd_irq() && cancel.done && cancel.unmapped && cancel.error == EIO);
    expire();
    ip63_sd_snapshot(&sample);
    assert(!sample.depth && sample.peak == 3 && sample.irqs == 5);
    assert(sample.reads == 3 && sample.sectors_in == 25);
    assert(sample.writes == 1 && sample.sectors_out == 8);
    assert(sample.recovered == 1 && sample.errors == 2 && sample.cancelled == 1);
    r.done = 0;
    sd_enqueue(&r, 1);
    DMA_CTL = DMA_DONE | DMA_LEFT;
    sd_drain();
    assert(!sd_head && r.done && r.error == EIO && r.b_resid == 3*NBPP);
    expire();
    assert(!timer && !masked && !ip63_sd_irq());
    puts("PASS IP63 queue FIFO, mapping, partial error, lost IRQ, cancel and drain");
}

int main(void)
{
    pages[0] = 0x80000; pages[1] = 0x81000; pages[2] = 0x20000;
    run(POLL, 15, 0, 0);
    ip63_init_pid = 1;
    masked = 1;
    run(POLL, 15, 0, 0);
    masked = 0;
    run(INTERRUPT, 15, 1, 1);
    run(SPURIOUS, 15, 2, 1);
    run(LOST, 15, 1, 0);
    run(ERROR, -1, 1, 1);
    run(CANCEL, -1, 2, 1);
    assert(!ip63_sd_dma(0, data+1, 4, 0));
    assert(!ip63_sd_dma(0, data+2*NBPP-512, 4, 0));
    test_queue();
    pages[0] = IP63_RAM_BYTES;
    assert(!ip63_sd_dma(0, data, 4, 1));
    puts("PASS IP63 SD DMA mapping, interrupt, polling, timeout, cancel and errors");
    return 0;
}
