/* Supply VI registers and memory to the actual IP64 console renderer. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "IP64.h"
#include "video.h"

static unsigned vi[14], test_tv, lock;
unsigned n64_irq_mask;
static unsigned mask, storage[680*480 + 2];
#define MI_MASK mask
#define VIDEO_TEST
#define VI vi
#define PIXELS (storage + 1)
#define TV_TYPE test_tv
#include "../ip64/video.c"

void n64_pi_sync(void) {}
unsigned n64_pi_lock(void) { assert(!lock); lock = 1; return 7; }
void n64_pi_unlock(unsigned sr) { assert(lock && sr == 7); lock = 0; }

static void output(const char *s)
{
    ip64_video_write((const unsigned char *)s, strlen(s));
    assert(!busy && !lock);
}

static void test_mode(unsigned high, unsigned bits, const char *arg)
{
    unsigned pitch = high ? 680 : 340, width = high ? 640 : 320;
    unsigned i, words = pitch * (high ? 480 : 240) * bits / 32;
    unsigned base = high ? (bits == 32 ? 0x6c1000 : 0x760000)
                         : (bits == 32 ? 0x7b0000 : 0x7d8000);
    storage[0] = storage[words+1] = 0x12345678;
    mask = 0;
    n64_irq_mask = 0x801;
    ip64_video_start();
    ip64_video_init(high ? "640x480" : test_tv == 3 ? "640x480?" : "320x240", arg);
    assert(cols == (high ? 80 : 40) && rows == (high ? 56 : 26));
    assert(ip64_fb_base == base && base + words * 4 <= IP64_RDRAM_BYTES);
    assert(ip64_fb_width == width && ip64_fb_depth == bits);
    assert(vi[0] == (high ? 0x3242u : 0x3202u) + (bits == 32) && vi[1] == base);
    assert(vi[2] == pitch && vi[3] == (high ? 2 : 1023));
    assert(vi[6] == (test_tv ? 525 : 625) - high);
    assert(vi[7] == (test_tv == 0 ? 0x150c69 : test_tv == 2 ? 0x40c11 : 0xc15));
    assert(vi[12] == (544u << high) && vi[13] == (1024u << high));
    assert(n64_irq_mask == (high ? 0xc01 : 0x801));
    assert(mask == (high ? 0x80 : 0));
    if (high) {
        ip64_video_field();
        assert(vi[1] == base + pitch * bits / 8 && vi[4] == 0);
        if (test_tv == 2) assert(vi[11] == 0x000b0202);
        vi[4] = 3;
        ip64_video_field();
        assert(vi[1] == base && vi[4] == 0);
        if (test_tv == 2) assert(vi[11] == 0x000e0204);
    }
    output("AB\bZ\tX\r\n");
    assert(cells[0] == 'A' && cells[1] == 'Z' && cells[8] == 'X');
    for (i = 0; i < 8; ++i) {
        unsigned j;
        for (j = 0; j < 8; ++j) {
            unsigned col = (pitch-width)/2 + j;
            unsigned set = __font_data['A'*8+i] & (128 >> j);
            if (bits == 32) {
                assert(PIXELS[(16+i)*pitch+col] == (set ? 0xffffffffu : 0x080818ffu));
            } else {
                unsigned word = PIXELS[(16+i)*pitch/2 + col/2];
                assert(((word >> (col%2 ? 0 : 16)) & 65535) == (set ? FG : BG));
            }
        }
    }
    for (i = 0; i < cols; ++i) output("X");
    assert(x == cols && y == 1 && cells[2*cols-1] == 'X');
    output("\r\n");
    assert(y == 2 && x == 0);
    for (i = 0; i < rows * 3; ++i) output("line\n");
    output("# ls");
    assert(y == rows-1 && !memcmp(cells + cols*(rows-2), "line", 4));
    assert(!memcmp(cells + cols*(rows-1), "# ls", 4));
    assert(storage[0] == 0x12345678 && storage[words+1] == 0x12345678);
}

int main(void)
{
    for (test_tv = 0; test_tv <= 3; ++test_tv) {
        test_mode(0, 16, "16");
        test_mode(1, 16, "16");
        test_mode(0, 32, "32");
        test_mode(1, 32, "32");
        test_mode(0, 16, "");
        test_mode(1, 16, "8");
        test_mode(1, 16, "24");
        test_mode(1, 16, "32x");
    }
    puts("PASS VI 320x240p and 640x480i, RGBA16/32, 40/80 columns, fields, framebuffer bounds, glyphs, wrap and scroll");
    return 0;
}
