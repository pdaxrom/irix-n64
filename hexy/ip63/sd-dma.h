/* Shared by both IP63 kernels and the host-side completion test. */
#define DMA_CTL SD_PORT[8]
#define DMA_BUSY 1u
#define DMA_DONE 2u
#define DMA_IRQ 8u
#define DMA_ERROR 0xf00u
#define DMA_LEFT 0xff0000u
extern volatile unsigned ip63_init_pid;
extern unsigned sd_ticks(void);
extern void __synchronize(void);
static lock_t dma_lock;
static sv_t dma_wait;
static volatile int waiting;
static volatile unsigned result;

/* IP2 is shared with the console. Do not probe the extended window on
 * older bitstreams. Serialize acknowledgement with the timeout path. */
int ip63_sd_irq(void)
{
    int s;
    unsigned status;
    if (!waiting) return 0;
    s = mutex_spinlock(&dma_lock);
    status = DMA_CTL;
    if (waiting && (status & DMA_IRQ)) {
        result = status;
        DMA_CTL = 0;
        waiting = 0;
        sv_signal(&dma_wait);
    }
    mutex_spinunlock(&dma_lock, s);
    return (status & DMA_IRQ) != 0;
}

/* The caller owns the SD bus throughout DMA. Split at physical page gaps.
 * Zero means no DMA was issued. A negative result is
 * final even if the card accepted only part of a CMD25. */
int ip63_sd_dma(unsigned lba, const void *buffer, unsigned count, int write)
{
    unsigned char *p = (unsigned char *)buffer;
    paddr_t pa;
    unsigned bytes = NBPP - ((unsigned long)p & (NBPP - 1));
    unsigned status, start, ctl, elapsed;
    int s, sleepable;
    timespec_t ts;
    if (!count || count > 32 || ((unsigned long)p & 511)) return 0;
    pa = kvtophys(p);
    while (bytes < count * 512 && kvtophys(p + bytes) == pa + bytes)
        bytes += NBPP;
    if (bytes / 512 < count) count = bytes / 512;
    if (count < 2 || pa < 0x20000 || pa > IP63_RAM_BYTES - count * 512 ||
        (pa & 511)) return 0;
    sleepable = ip63_init_pid && isspl0(getsr());
    ctl = 1 | (write ? 2 : 0) | (sleepable ? 4 : 0);
    if (DMA_CTL & DMA_BUSY) return -1;
    __synchronize();
    SD_PORT[9] = (unsigned)pa;
    SD_PORT[10] = lba;
    SD_PORT[11] = count;
    start = sd_ticks();
    s = 0;
    if (sleepable) {
        s = mutex_spinlock(&dma_lock);
        waiting = 1;
    }
    DMA_CTL = ctl;
    /* Early boot polls with device interrupts disabled. In thread context
     * keep the IRQ armed across spurious wakeups and cancellation until
     * the hardware has released the pinned buffer. */
    for (;;) {
        if (sleepable && !waiting) {
            status = result;
            break;
        }
        status = DMA_CTL;
        if (!(status & DMA_BUSY)) {
            DMA_CTL = 0;
            waiting = 0;
            break;
        }
        elapsed = sd_ticks() - start;
        if (elapsed >= 8u * 96000000u)
            panic("IP63 SD DMA did not quiesce");
        if (elapsed >= 3u * 96000000u) DMA_CTL = 8;
        if (sleepable) {
            ts.tv_sec = elapsed < 3u * 96000000u ? 3 : 1;
            ts.tv_nsec = 0;
            sv_timedwait(&dma_wait, PZERO, &dma_lock, s, 0, &ts, 0);
            s = mutex_spinlock(&dma_lock);
        }
    }
    if (sleepable) mutex_spinunlock(&dma_lock, s);
    __synchronize();
    if ((status & (DMA_DONE | DMA_ERROR | DMA_LEFT)) != DMA_DONE) {
        printf("IP63 SD DMA lba=%u count=%u status=%x\n", lba, count, status);
        return -1;
    }
    return count;
}
