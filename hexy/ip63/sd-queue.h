/* IP63 is uniprocessor. spl7 serializes the FIFO, completion and watchdog.
 * The bus mutex serializes submissions with synchronous access to SPI.
 * A queued buf stays mapped and owned by the driver until iodone. */
static struct hx_sd_dma sd_stats;
static buf_t *sd_head, *sd_tail;
static unsigned sd_base, sd_count, sd_start;
static int sd_cancel, sd_timer;

void ip63_sd_snapshot(struct hx_sd_dma *out)
{
    int s = spl7();
    *out = sd_stats;
    splx(s);
}

/* Reject the whole request before starting any writes. Kernel stack
 * translations depend on the current thread and cannot be used in IRQs. */
static int sd_can_queue(unsigned char *p, unsigned bytes)
{
    unsigned n;
    paddr_t pa;
    if (!sd_stats.enabled || !ip63_init_pid || !isspl0(getsr()) ||
        !bytes || ((unsigned long)p & 511) || (bytes & 511)) return 0;
    if ((unsigned long)p < KERNELSTACK && (unsigned long)p + bytes > KSTACKPAGE)
        return 0;
    while (bytes) {
        n = dma_span(p, bytes / 512, &pa);
        if (!n) return 0;
        p += n * 512;
        bytes -= n * 512;
    }
    return 1;
}

static void sd_start_head(void)
{
    buf_t *bp = sd_head;
    unsigned done = bp->b_bcount - bp->b_resid;
    paddr_t pa;
    sd_count = dma_span(bp->b_dmaaddr + done, bp->b_resid / 512, &pa);
    if (!sd_count) panic("IP63 SD lost pinned DMA mapping");
    dma_program(pa, sd_base + bp->b_blkno + done / 512, sd_count);
    sd_start = sd_ticks();
    sd_cancel = 0;
    DMA_CTL = (bp->b_flags & B_READ) ? 5 : 7;
}

/* Called only with the controller idle. Never resubmit a failed CMD25. */
static void sd_complete(unsigned status)
{
    buf_t *bp = sd_head;
    int read = (bp->b_flags & B_READ) != 0;
    DMA_CTL = 0;
    __synchronize();
    if ((status & (DMA_DONE | DMA_ERROR | DMA_LEFT)) != DMA_DONE) {
        sd_stats.errors++;
        bioerror(bp, EIO);
        printf("IP63 SD DMA block=%d resid=%u status=%x\n",
               (int)bp->b_blkno, bp->b_resid, status);
    } else {
        if (read) {
            sd_stats.reads++;
            sd_stats.sectors_in += sd_count;
        } else {
            sd_stats.writes++;
            sd_stats.sectors_out += sd_count;
        }
        bp->b_resid -= sd_count * 512;
        if (bp->b_resid) {
            sd_start_head();
            return;
        }
    }

    sd_head = bp->av_forw;
    if (!sd_head) sd_tail = 0;
    sd_stats.depth--;
    bp->av_forw = 0;
    if (sd_head) sd_start_head();
    /* D is write-through. Invalidate once per read, including partial
     * transfers, before publishing the buffer to its owner. */
    if (read) sd_invalidate_data();
    if (bp->b_private) {
        bp->b_private = 0;
        bp_mapout(bp);
    }
    iodone(bp);
}

static int sd_queue_irq(void)
{
    unsigned status;
    int s = spl7();
    status = sd_head ? DMA_CTL : 0;
    if ((status & (DMA_BUSY | DMA_IRQ)) == DMA_IRQ) {
        sd_stats.irqs++;
        sd_complete(status);
    }
    splx(s);
    return (status & DMA_IRQ) != 0;
}

static void sd_poll_head(void)
{
    unsigned elapsed, status = DMA_CTL;
    if (!(status & DMA_BUSY)) {
        sd_stats.recovered++;
        sd_complete(status);
        return;
    }
    elapsed = sd_ticks() - sd_start;
    if (elapsed >= 8u * 96000000u) panic("IP63 SD DMA did not quiesce");
    if (!sd_cancel && elapsed >= 3u * 96000000u) {
        sd_cancel = 1;
        sd_stats.cancelled++;
        DMA_CTL = 8;
    }
}

static void sd_watch(void *arg)
{
    int s = spl7();
    (void)arg;
    if (sd_head) sd_poll_head();
    if (sd_head) timeout(sd_watch, 0, HZ);
    else sd_timer = 0;
    splx(s);
}

static void sd_enqueue(buf_t *bp, int mapped)
{
    int s = spl7();
    bp->av_forw = 0;
    bp->b_private = mapped ? 0 : bp;
    bp->b_resid = bp->b_bcount;
    if (sd_tail) sd_tail->av_forw = bp;
    else sd_head = bp;
    sd_tail = bp;
    if (++sd_stats.depth > sd_stats.peak) sd_stats.peak = sd_stats.depth;
    if (sd_head == bp) sd_start_head();
    if (!sd_timer) {
        sd_timer = 1;
        timeout(sd_watch, 0, HZ);
    }
    splx(s);
}

/* Unaligned I/O and shutdown may arrive with interrupts masked. */
static void sd_drain(void)
{
    int s;
    for (;;) {
        s = spl7();
        if (!sd_head) {
            sd_stats.fallback++;
            splx(s);
            return;
        }
        sd_poll_head();
        splx(s);
    }
}
