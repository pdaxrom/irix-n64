/* IP64 framebuffer console. Use the same 240p timings as ReBSD on N64.
 * The VI must produce horizontal syncs even when the UART is idle.
 * RDRAM refresh depends on them. No VI interrupt or RDP is needed. */
#include "IP64.h"
#include "video.h"
#include "cart.h"
#include <font.h>

#ifndef VIDEO_TEST
#define VI ((volatile unsigned *)0xa4400000u)
#define PIXELS ((volatile unsigned *)(0xa0000000u | IP64_FB_BASE))
#define TV_TYPE (*(volatile unsigned char *)0xa4000009u)
#endif

#define COLS 36
#define ROWS 26
#define STRIDE (IP64_FB_WIDTH / 2)
#define BG 0x0847u
#define FG 0xffffu
#define CURSOR 0x47efu
static const unsigned pairs[] = {
    (BG << 16) | BG, (BG << 16) | FG, (FG << 16) | BG, (FG << 16) | FG
};
static const unsigned timings[][7] = {
    /* Burst, V total, H total, leap, H video, V video, V burst. */
    {0x0404233a, 625, 0x150c69, 0x0c6f0c6e, 0x00800300, 0x005d023d, 0x0009026b},
    {0x03e52239, 525, 0x000c15, 0x0c150c15, 0x006c02ec, 0x00230203, 0x000e0204},
    {0x04651e39, 525, 0x040c11, 0x0c190c1a, 0x006c02ec, 0x00230203, 0x000e0204}
};
static unsigned char cells[ROWS * COLS];
static unsigned x, y;
static volatile int active, busy;

void
ip64_video_init(void)
{
    unsigned i, tv = TV_TYPE;
    if (tv > 2) tv = 1;
    VI[0] = 0;
    VI[1] = IP64_FB_BASE;
    VI[2] = IP64_FB_WIDTH;
    VI[3] = 0x3ff;
    VI[4] = 0;
    for (i = 0; i < 7; ++i) VI[5+i] = timings[tv][i];
    VI[12] = 0x200;
    VI[13] = 0x400;
    VI[0] = 0x3202;
    n64_pi_sync();
    for (i = 0; i < IP64_FB_BYTES / 4; ++i) PIXELS[i] = pairs[0];
    for (i = 0; i < sizeof(cells); ++i) cells[i] = ' ';
    x = y = 0;
    active = 1;
}

/* KSEG1 stores avoid cache aliases with scanout. Keep a small character
 * shadow so scrolling never reads pixels back across the RCP bus. */
static void
draw(unsigned pos, int cursor)
{
    unsigned i, b;
    const unsigned char *font = __font_data + cells[pos] * 8;
    volatile unsigned *p = PIXELS + (16 + pos / COLS * 8) * STRIDE +
                           8 + pos % COLS * 4;
    for (i = 0; i < 8; ++i, p += STRIDE) {
        b = font[i];
        if (cursor && i == 7) {
            p[0] = p[1] = p[2] = p[3] = (CURSOR << 16) | CURSOR;
        } else {
            p[0] = pairs[b >> 6];
            p[1] = pairs[(b >> 4) & 3];
            p[2] = pairs[(b >> 2) & 3];
            p[3] = pairs[b & 3];
        }
    }
}

static void
newline(void)
{
    unsigned i, c;
    x = 0;
    if (++y < ROWS) return;
    --y;
    for (i = 0; i < sizeof(cells); ++i) {
        c = i + COLS < sizeof(cells) ? cells[i + COLS] : ' ';
        if (cells[i] != c) {
            cells[i] = c;
            draw(i, 0);
        }
    }
}

void
ip64_video_write(const unsigned char *s, unsigned len)
{
    unsigned sr, c;
    if (!active || !len) return;
    /* A nested kernel message can still use UART. Never wait for a
     * preempted writer or mask the timer for the duration of a scroll. */
    sr = n64_pi_lock();
    if (busy) {
        n64_pi_unlock(sr);
        return;
    }
    busy = 1;
    n64_pi_unlock(sr);
    if (x < COLS) draw(y * COLS + x, 0);
    while (len--) {
        c = *s++;
        if (c == '\r') x = 0;
        else if (c == '\n') newline();
        else if (c == '\b') { if (x) --x; }
        else if (c == '\t') {
            x = (x + 8) & ~7u;
            if (x >= COLS) newline();
        } else if (c >= ' ' && c != 127) {
            if (x == COLS) newline();
            cells[y * COLS + x] = c;
            draw(y * COLS + x++, 0);
        }
    }
    if (x < COLS) draw(y * COLS + x, 1);
    busy = 0;
}
