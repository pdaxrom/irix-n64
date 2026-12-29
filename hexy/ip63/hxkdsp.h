/* KDSP owns at most two 1024-frame slots. Use the played frame counter,
 * not DMA fetch completion, to retire each one. Both counters wrap at 16
 * bits, but the DMA producer counts halfwords, two per stereo frame. */
#define MIX_FRAMES 1024
static unsigned mix[MIX_FRAMES], ends[2], queued, submitted;
static unsigned mix_clock(void) { return 96000000; }
static unsigned *mix_buffer(void) { return mix; }

static int mix_start(unsigned rate)
{
    if (hx_busy[PCM]) return EBUSY;
    if (broken || stop()) return EIO;
    hx_busy[PCM] = 1;
    wide = 1;
    queued = submitted = starved = 0;
    A[2] = (mix_clock() + rate / 2) / rate - 1;
    return 0;
}

static unsigned mix_queued(void)
{
    unsigned now = A[7];
    if (starved) return queued = 0;
    while (queued && ((now - ends[0]) & 65535) < 32768) {
        ends[0] = ends[1];
        --queued;
    }
    return queued;
}

static void mix_submit(unsigned frames)
{
    unsigned i, padded = (frames + 15) & ~15u;
    unsigned *dst = (unsigned *)ring;
    if (starved) return;
    /* AL supplies L:R in a BE word. DMA consumes two LE samples. */
    for (i = 0; i < padded; ++i) {
        unsigned v = i < frames ? mix[i] : 0;
        dst[(submitted + i) & 8191] = ((v & 0xff00ff) << 8) | ((v >> 8) & 0xff00ff);
    }
    __synchronize();
    submitted = (submitted + padded) & 65535;
    ends[queued++] = submitted;
    A[3] = prod = (submitted * 2) & 65535;
    A[6] = 4;
    A[1] = 7; /* S16, drain on empty, resume when the next packet arrives. */
    started = 1;
}

static void mix_stop(void)
{
    unsigned i;
    for (i = 0; mix_queued() && i < HZ / 2; ++i) delay(1);
    stop();
    starved = 0;
    hx_busy[PCM] = 0;
}

static const unsigned mix_rates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000, 0};
static const struct kdsp_output hx_output = {
    "HXPCM", "HexyCore PCM", "Line Out", 2, mix_rates, 48000, MIX_FRAMES,
    mix_clock, mix_start, mix_queued, mix_buffer, mix_submit, mix_stop
};
