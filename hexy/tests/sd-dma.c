/* IP63 page mapping, completion IRQ and timeout handling without a board. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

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
    pages[0] = IP63_RAM_BYTES;
    assert(!ip63_sd_dma(0, data, 4, 1));
    puts("PASS IP63 SD DMA mapping, interrupt, polling, timeout, cancel and errors");
    return 0;
}
