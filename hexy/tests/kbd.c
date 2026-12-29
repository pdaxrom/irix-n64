/* Script the MMIO replies to the PMAX keyboard setup used in hxinput. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum failure { NONE, BUSY, RESEND, LATE, SILENT };
static enum failure mode;
static unsigned regs[6], sent[32], count, delayed, ticks;
uint32_t sd_ticks(void) { return ticks += 1000000; }

static volatile unsigned *port(void)
{
    unsigned tx = regs[3];
    regs[3] = 0;
    regs[1] = mode == BUSY ? 0 : 256;
    if (tx) {
        assert(count < sizeof(sent) / sizeof(*sent));
        sent[count++] = tx;
        if (mode == SILENT || (mode == LATE && count == 1)) return regs;
        regs[1] |= 1;
        regs[2] = 0xfa;
        if (mode == RESEND && count == 1) regs[2] = 0xfe;
        if (mode == LATE && count == 2) {
            regs[2] = 0x300;
            delayed = 1;
        }
    } else if (delayed) {
        --delayed;
        regs[1] |= 1;
        regs[2] = 0xfa;
    }
    return regs;
}
#define PORT(n) port()
#include "../ip63/hxkbd.h"
#include "../../n64/common/tty-key.h"

/* Not used by the setup routine. The kernel links only bios_ps2_init. */
int bios_arrow(unsigned unused) { (void)unused; assert(0); return 0; }

static void check(enum failure which, int ok, unsigned commands)
{
    static const unsigned setup[] = {0xf5, 0xf0, 2, 0xf4};
    count = 0;
    mode = which;
    ticks = UINT32_MAX - 4000000u;
    assert(keyboard_init() == ok);
    assert(count == commands && !delayed);
    if (ok) assert(!memcmp(sent + count - 4, setup, sizeof(setup)));
}
static void check_edit(void)
{
    struct myfpga_input_decoder decoder = {0};
    struct myfpga_input_event event;
    const unsigned scans[] = {0x1c, 0xf0, 0x1c, 0x32, 0xf0, 0x32, 0x66, 0xf0, 0x66};
    char text[4], result[3];
    unsigned i, length, chars = 0;
    for (i = 0; i < sizeof(scans)/sizeof(*scans); ++i) {
        if (!myfpga_decode_key(&decoder, scans[i], &event, text, &length)) continue;
        assert(event.code == scans[i]);
        if (event.flags & MVI_DOWN) {
            assert(length == 1 && chars < sizeof(result));
            result[chars++] = ipcu_keyboard_char((unsigned char)text[0]);
        } else assert(!length);
    }
    assert(chars == 3 && !memcmp(result, "ab\b", 3));
    for (i = 0; i < 256; ++i)
        if (i != 127) assert(ipcu_keyboard_char(i) == (int)i);
    puts("IP63 keyboard text PASS (a, b, Backspace as Ctrl-H, raw Set 2 unchanged)");
}

int main(void)
{
    check_edit();
    check(NONE, 1, 4);
    check(RESEND, 1, 5);
    check(LATE, 1, 5);
    check(BUSY, 0, 0);
    check(SILENT, 0, 3);
    puts("IP63 PS/2 PASS (ACK, RESEND, retry, noise, busy, missing device, wrap)");
    return 0;
}
