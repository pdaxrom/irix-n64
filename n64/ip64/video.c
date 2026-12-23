/* ReBSD VI timings. Keep horizontal sync active even before reading
 * SRAM as the console's RDRAM refresh depends on it. */
#include "IP64.h"
#include "video.h"
#include "cart.h"
#include "bootenv.h"
#include <font.h>

#ifndef VIDEO_TEST
#define VI ((volatile unsigned *)0xa4400000u)
#define PIXELS ((volatile unsigned *)(0xa0000000u | ip64_fb_base))
#define MI_MASK (*(volatile unsigned *)0xa430000cu)
#define TV_TYPE (*(volatile unsigned char *)0xa4000009u)
#endif

unsigned ip64_fb_base, ip64_fb_width, ip64_fb_height, ip64_fb_depth;
static unsigned tv, cols, rows, stride, margin;
#define BG 0x0847u
#define FG 0xffffu
#define CURSOR 0x47efu
static const unsigned rgba[] = {0x080818ffu, 0xffffffffu, 0x42ffbdffu};
static const unsigned pairs[] = {
    (BG << 16) | BG, (BG << 16) | FG, (FG << 16) | BG, (FG << 16) | FG
};
static const unsigned timings[][7] = {
    /* Burst, V total, H total, leap, H video, V video, V burst. */
    {0x0404233a, 625, 0x150c69, 0x0c6f0c6e, 0x00800300, 0x005d023d, 0x0009026b},
    {0x03e52239, 525, 0x000c15, 0x0c150c15, 0x006c02ec, 0x00230203, 0x000e0204},
    {0x04651e39, 525, 0x040c11, 0x0c190c1a, 0x006c02ec, 0x00230203, 0x000e0204}
};
static unsigned char cells[IP64_VIDEO_ROWS(480) * IP64_VIDEO_COLS(640)];
static unsigned x, y;
static volatile int active, busy;

static void
program(unsigned hires, unsigned depth)
{
    unsigned i, pitch;
    ip64_fb_width = hires ? 640 : 320;
    ip64_fb_height = hires ? 480 : 240;
    ip64_fb_depth = depth;
    pitch = IP64_VIDEO_PITCH(ip64_fb_width);
    /* Address in 32-bit words for both formats. */
    stride = pitch * depth / 32;
    margin = IP64_VIDEO_MARGIN(ip64_fb_width) * depth / 32;
    ip64_fb_base = (IP64_RDRAM_BYTES - stride * 4 * ip64_fb_height) & ~4095u;
    cols = IP64_VIDEO_COLS(ip64_fb_width);
    rows = IP64_VIDEO_ROWS(ip64_fb_height);
    VI[0] = 0;
    VI[1] = ip64_fb_base;
    VI[2] = pitch;
    VI[3] = hires ? 2 : 0x3ff;
    VI[4] = 0;
    for (i = 0; i < 7; ++i) VI[5+i] = timings[tv][i];
    if (hires) VI[6] = timings[tv][1] & ~1u;
    /* Resample the padded line into the standard 640 VI clocks. */
    VI[12] = pitch * 1024 / 640;
    VI[13] = hires ? 0x800 : 0x400;
    VI[0] = (hires ? 0x3240 : 0x3200) | (depth == 32 ? 3 : 2);
    n64_pi_sync();
}

void
ip64_video_start(void)
{
    tv = TV_TYPE;
    if (tv > 2) tv = 1;
    program(0, 16);
}

unsigned ip64_tv_type(void) { return tv; }

static int
matches(const char *arg, const char *value)
{
    while (*value)
        if (*arg++ != *value++) return 0;
    return !*arg;
}

void
ip64_video_init(const char *timing, const char *depth)
{
    unsigned hires = matches(timing, IP64_VIDEO_HIGH);
    unsigned bits = matches(depth, "32") ? 32 : 16;
    if (hires || bits != 16) program(hires, bits);
    if (hires) {
        n64_irq_mask |= 0x0401; /* RCP line, enabled at spl0 */
        MI_MASK = 0x80;        /* enable only VI, leave SI polled */
    }
    ip64_video_clear();
    active = 1;
}

/* The two fields start a scanline apart. VI_CURRENT also acknowledges
 * the MI source. Do not touch any PI registers on this path. */
void
ip64_video_field(void)
{
    unsigned field = VI[4] & 1;
    VI[1] = ip64_fb_base + (field ? 0 : stride * 4);
    if (tv == 2) VI[11] = field ? 0x000e0204 : 0x000b0202;
    VI[4] = 0;
    n64_pi_sync();
}

void
ip64_video_clear(void)
{
    unsigned i, bg = ip64_fb_depth == 32 ? rgba[0] : pairs[0];
    for (i = 0; i < stride * ip64_fb_height; ++i) PIXELS[i] = bg;
    for (i = 0; i < rows * cols; ++i) cells[i] = ' ';
    x = y = 0;
}

/* KSEG1 stores avoid cache aliases with scanout. Keep a small character
 * shadow so scrolling never reads pixels back across the RCP bus. */
static void
draw(unsigned pos, int cursor)
{
    unsigned i, b;
    const unsigned char *font = __font_data + cells[pos] * 8;
    volatile unsigned *p = PIXELS + (16 + pos / cols * 8) * stride + margin +
                           pos % cols * (ip64_fb_depth / 4);
    if (ip64_fb_depth == 32) {
        unsigned j;
        for (i = 0; i < 8; ++i, p += stride) {
            b = font[i];
            for (j = 0; j < 8; ++j)
                p[j] = rgba[cursor && i == 7 ? 2 : (b >> (7-j)) & 1];
        }
        return;
    }
    for (i = 0; i < 8; ++i, p += stride) {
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
    if (++y < rows) return;
    --y;
    for (i = 0; i < rows * cols; ++i) {
        c = i + cols < rows * cols ? cells[i + cols] : ' ';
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
    if (x < cols) draw(y * cols + x, 0);
    while (len--) {
        c = *s++;
        if (c == '\r') x = 0;
        else if (c == '\n') newline();
        else if (c == '\b') { if (x) --x; }
        else if (c == '\t') {
            x = (x + 8) & ~7u;
            if (x >= cols) newline();
        } else if (c >= ' ' && c != 127) {
            if (x == cols) newline();
            cells[y * cols + x] = c;
            draw(y * cols + x++, 0);
        }
    }
    if (x < cols) draw(y * cols + x, 1);
    busy = 0;
}
