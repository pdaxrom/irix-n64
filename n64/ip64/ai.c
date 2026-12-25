/* IP64 RCP Audio Interface. Two DMA slots, stereo signed 16-bit PCM. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/immu.h>
#include "cart.h"
#include "video.h"
#include "kdsp.h"

#define AI ((volatile unsigned *)0xa4500000u)
#define MI_MASK (*(volatile unsigned *)0xa430000cu)
#define AI_FULL 0x80000000u
#define AI_BUSY 0x40000000u

/* Leave a gap before the end of each page. An AI transfer ending on
 * an 8 KiB boundary can carry into the following transfer's address. */
#define BLOCK_FRAMES ((NBPP - 8) / 4)
static unsigned *page[2], next;

static const unsigned ai_rates[] = { 22050, 32000, 44100, 48000, 0 };

static unsigned
ai_clock(void)
{
    switch (ip64_tv_type()) {
    case 0: return 49656530; /* PAL */
    case 2: return 48628322; /* MPAL */
    default: return 48681818;
    }
}

void
ip64_ai_intr(void)
{
    AI[3] = 0;
    n64_pi_sync();
}

void
ip64_ai_shutdown(void)
{
    MI_MASK = 0x10;
    AI[2] = 0;
    ip64_ai_intr();
}

static unsigned
ai_queued(void)
{
    unsigned state = AI[3];
    return state & AI_FULL ? 2 : (state & AI_BUSY ? 1 : 0);
}

static void
ai_stop(void)
{
    int i;
    /* Closing a port may discard queued samples. Disabling AI_CONTROL
     * doesn't empty its FIFO. Keep the pages owned by AI until it drains,
     * including on a timeout. The longest two blocks take under 100 ms. */
    for (i = 0; ai_queued() && i < HZ / 5; ++i) delay(1);
    if (ai_queued()) return;
    ip64_ai_shutdown();
    for (i = 0; i < 2; ++i) {
        if (page[i]) kvpfree(page[i], 1);
        page[i] = 0;
    }
}

static int
ai_start(unsigned rate)
{
    unsigned i, divisor = (ai_clock() + rate / 2) / rate;
    if (ai_queued()) return EBUSY;
    for (i = 0; i < 2; ++i) {
        if (!page[i])
            page[i] = kvpalloc(1, VM_DIRECT | VM_UNCACHED | VM_NOSLEEP, 0);
        if (!page[i]) {
            ai_stop();
            return ENOMEM;
        }
    }
    next = 0;
    AI[4] = divisor - 1;
    AI[5] = divisor / 66 > 16 ? 15 : divisor / 66 - 1;
    ip64_ai_intr();
    MI_MASK = 0x20;
    AI[2] = 1;
    n64_pi_sync();
    return 0;
}

static unsigned
ai_submit(const volatile int *data, unsigned size, unsigned pos, unsigned frames)
{
    unsigned i, *buf = page[next];
    if (frames > BLOCK_FRAMES) frames = BLOCK_FRAMES;
    for (i = 0; i < frames; ++i) {
        /* SGI AL stores signed, right-justified 24-bit samples. */
        unsigned left = (unsigned)data[pos] >> 8;
        unsigned right = ((unsigned)data[pos+1] >> 8) & 0xffff;
        buf[i] = (left << 16) | right;
        pos += 2;
        if (pos == size) pos = 0;
    }
    if (frames & 1) buf[frames] = 0;
    n64_pi_sync();
    AI[0] = (unsigned)buf & 0x1fffffff;
    n64_pi_sync();
    AI[1] = ((frames + 1) & ~1u) * 4;
    n64_pi_sync();
    next ^= 1;
    return frames;
}

const struct kdsp_output ip64_ai = {
    "N64AI", "Nintendo 64 Audio", "AV Out", 2,
    ai_rates, 44100, BLOCK_FRAMES, ai_clock, ai_start, ai_queued, ai_submit, ai_stop
};
