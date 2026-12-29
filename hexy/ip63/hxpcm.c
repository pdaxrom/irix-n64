/* Producer/fetched count 16-bit words, with 32-word packet boundaries. */
#include "hxkern.h"
#include "../../n64/ip64/kdsp.h"
static const struct kdsp_output hx_output;
#define A HX_REG(0x10060000)
static unsigned char *ring, partial[64];
static unsigned used, prod, wide = 1, started, played, locked, broken;
static volatile unsigned starved;
static unsigned space(void) { return 16384 - ((prod - A[4]) & 65535); }
static int stop(void)
{
    unsigned t = HX_CLK;
    played = A[7];
    A[1] = 0;
    while (A[5] & 17)
        if (HX_CLK - t > 9600000) {
            broken = 1;
            return EIO;
        }
    A[6] = 7;
    used = prod = started = 0;
    return 0;
}
void hx_pcm_halt(void)
{
    if (ring)
        (void)stop();
}
void hx_pcm_irq(void)
{
    unsigned s = A[5];
    if (s & 4) {
        /* An empty, primed engine raises IP3 once per sample, faster
         * than IRIX can return from intr() at 48 kHz. Quiesce before ACK.
         * The writer owns the software producer until HX_STOP. */
        unsigned errors;
        A[1] = 0;
        errors = A[8];
        hx_stats.audio_under += errors ? errors : 1;
        starved = 1;
    }
    A[6] = (s & 4) ? 3 : 1;
}
void hx_audio(void)
{
    if (A[0] != 0x4d504301 || !(A[5] & 32) || A[10] != 32768 || stop())
        return;
    ring = hx_dma(32768, 32768);
    if (!ring)
        return;
    A[9] = HX_PA(ring);
    A[2] = 1999;
    if (A[9] != HX_PA(ring))
        return;
    if (hx_node(PCM, "audio", INV_AUDIO, HX_PCM, A[12])) {
        ip63_irq_mask |= 0x800;
        kdsp_register(&hx_output);
    }
}
static void run(void)
{
    if (!started && prod && !starved) {
        started = 1;
        A[1] = 1 | (wide << 1);
    }
}
static void publish(void)
{
    unsigned i;
    int s;
    unsigned char *dst = ring + ((prod * 2) & 32767);
    for (i = 0; i < 64; i++)
        dst[i] = partial[i ^ wide];
    __synchronize();
    s = spl7();
    used = 0;
    if (!starved) {
        prod = (prod + 32) & 65535;
        A[3] = prod;
    }
    splx(s);
}
static int room(int flags)
{
    unsigned t = HX_CLK;
    if (starved)
        return EIO;
    while (space() < 32) {
        if (starved)
            return EIO;
        run();
        if (flags & (FNONBLOCK | FNDELAY))
            return EAGAIN;
        if (HX_CLK - t > 96000000)
            return EIO;
        delay(1);
    }
    return 0;
}
int hx_audio_io(uio_t *u)
{
    int rc = 0, start = u->uio_resid;
    if (broken)
        return EIO;
    if (locked)
        return EBUSY;
    locked = 1;
    while (u->uio_resid) {
        unsigned size = MIN(64 - used, u->uio_resid);
        if ((rc = room(u->uio_fmode)))
            break;
        if ((rc = uiomove(partial + used, size, UIO_WRITE, u)))
            break;
        used += size;
        if (used == 64)
            publish();
    }
    run();
    locked = 0;
    return rc == EAGAIN && start != u->uio_resid ? 0 : rc;
}
static int drain(void)
{
    unsigned t;
    int rc;
    if (used) {
        if ((rc = room(0)))
            return rc;
        while (used < 64)
            partial[used++] = wide ? 0 : 128;
        publish();
    }
    if (starved)
        return EIO;
    if (!prod && !started)
        return 0;
    A[1] = 5 | (wide << 1);
    t = HX_CLK;
    while (!(A[5] & 8)) {
        if (starved)
            return EIO;
        if (HX_CLK - t > 288000000u) {
            stop();
            return ETIMEDOUT;
        }
        delay(1);
    }
    return stop();
}
int hx_audio_ctl(int cmd, void *a)
{
    struct hx_rate rate;
    struct hx_info info;
    unsigned div;
    int rc;
    if (locked)
        return EBUSY;
    if (broken)
        return EIO;
    switch (cmd) {
    case HX_RATE:
        if (started || used)
            return EBUSY;
        if (copyin(a, &rate, sizeof(rate)))
            return EFAULT;
        if ((rate.bits != 8 && rate.bits != 16) || rate.hz < 8000 || rate.hz > 48000)
            return EINVAL;
        div = (96000000 + rate.hz / 2) / rate.hz;
        wide = rate.bits == 16;
        A[2] = div - 1;
        rate.hz = 96000000 / div;
        return copyout(&rate, a, sizeof(rate)) ? EFAULT : 0;
    case HX_INFO:
        info.bits = wide ? 16 : 8;
        info.rate = 96000000 / (A[2] + 1);
        info.played = started ? A[7] : played;
        info.errors = hx_stats.audio_under;
        info.irq = hx_stats.irq[3];
        info.free = starved ? 0 : space() * 2 - used;
        return copyout(&info, a, sizeof(info)) ? EFAULT : 0;
    case HX_STOP:
        rc = stop();
        starved = 0;
        return rc;
    case HX_DRAIN:
        locked = 1;
        rc = drain();
        locked = 0;
        return rc;
    }
    return ENOTTY;
}

#include "hxkdsp.h"
