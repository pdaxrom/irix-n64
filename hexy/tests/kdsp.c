/* Exercise the actual IP63 KDSP output hooks with software PCM registers.
 * Keep device timing and IRQ checks separate, in RTL and on the board. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "../../n64/ip64/kdsp.h"

static unsigned A[13], wide, queued_delays, started, starved, broken, prod;
static unsigned memory[8192];
static unsigned char *ring = (unsigned char *)memory;
enum { PCM, HZ = 100 };
static unsigned char hx_busy[1];
static int stop(void) { A[1] = A[3] = A[7] = prod = started = 0; return 0; }
static void delay(int n) { queued_delays += n; A[7] = (A[7] + 16) & 65535; }
#define __synchronize() ((void)0)
#include "../ip63/hxkdsp.h"

int main(void)
{
    const struct kdsp_output *o = &hx_output;
    unsigned i, offset = 0, end = 0;
    assert(o->channels == 2 && o->block_frames == 1024);
    hx_busy[PCM] = 1;
    assert(o->start(48000) == EBUSY);
    hx_busy[PCM] = 0;
    assert(o->start(48000) == 0 && A[2] == 1999 && hx_busy[PCM] && wide);
    assert(o->start(8000) == EBUSY);
    for (i = 0; i < 128; ++i) {
        unsigned *p = o->buffer();
        unsigned j, n = i * 7 + 1;
        for (j = 0; j < n; ++j) p[j] = 0x81233abcu;
        o->submit(n);
        assert(o->queued() == 1 && A[1] == 7);
        for (j = 0; j < ((n+15)&~15u); ++j)
            assert(memory[(offset+j)&8191] == (j<n ? 0x2381bc3au : 0));
        offset = (offset + n + 15) & ~15u;
        p[0] = 0x7fff8000;
        o->submit(1);
        assert(memory[offset & 8191] == 0xff7f0080);
        assert(o->queued() == 2);
        A[7] = (offset - 1) & 65535;
        assert(o->queued() == 2);
        A[7] = offset & 65535;
        assert(o->queued() == 1);
        offset += 16;
        end = offset & 65535;
        assert(A[3] == ((offset * 2) & 65535));
        A[7] = end;
        assert(o->queued() == 0);
    }
    assert(offset > 32768);
    o->submit(1);
    o->stop();
    assert(!hx_busy[PCM] && !started && queued_delays == 1);
    assert(o->start(8000) == 0 && A[2] == 11999);
    for (i = 0; i < 70; ++i) {
        o->submit(1024);
        assert(o->queued() == 1);
        A[7] = (A[7] + 1024) & 65535;
        assert(o->queued() == 0);
    }
    o->stop();
    broken = 1;
    assert(o->start(8000) == EIO && !hx_busy[PCM]);
    puts("IP63 KDSP PASS (stereo, byte order, padding, ownership, both counter wraps)");
    return 0;
}
