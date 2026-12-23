/* Supply VI registers and memory to the actual IP64 console renderer. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "IP64.h"
#include "video.h"

static unsigned vi[14], test_tv, lock;
static unsigned storage[IP64_FB_BYTES / 4 + 2];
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

int main(void)
{
    unsigned i;
    assert(IP64_FB_BASE == 0x7da000 && IP64_FB_BASE + IP64_FB_BYTES <= IP64_RDRAM_BYTES);
    storage[0] = storage[IP64_FB_BYTES / 4 + 1] = 0x12345678;
    for (test_tv = 0; test_tv <= 3; ++test_tv) {
        ip64_video_init();
        assert(vi[0] == 0x3202 && vi[1] == IP64_FB_BASE && vi[2] == 320 && vi[3] == 1023);
        assert(vi[6] == (test_tv ? 525 : 625));
        assert(vi[7] == (test_tv == 0 ? 0x150c69 : test_tv == 2 ? 0x40c11 : 0xc15));
        assert(vi[12] == 512 && vi[13] == 1024);
    }
    output("AB\bZ\tX\r\n");
    assert(cells[0] == 'A' && cells[1] == 'Z' && cells[8] == 'X');
    for (i = 0; i < 8; ++i) {
        unsigned j;
        for (j = 0; j < 8; ++j) {
            unsigned word = PIXELS[(16+i)*STRIDE + 8 + j/2];
            unsigned pixel = (word >> (j%2 ? 0 : 16)) & 65535;
            assert(pixel == ((__font_data['A'*8+i] & (128 >> j)) ? FG : BG));
        }
    }
    for (i = 0; i < COLS; ++i) output("X");
    output("\r\n");
    assert(y == 2 && x == 0);
    for (i = 0; i < ROWS * 3; ++i) output("line\n");
    output("# ls");
    assert(y == ROWS-1 && !memcmp(cells + COLS*(ROWS-2), "line", 4));
    assert(!memcmp(cells + COLS*(ROWS-1), "# ls", 4));
    assert(storage[0] == 0x12345678 && storage[IP64_FB_BYTES / 4 + 1] == 0x12345678);
    puts("PASS VI modes, framebuffer bounds, glyphs, wrap and scroll");
    return 0;
}
