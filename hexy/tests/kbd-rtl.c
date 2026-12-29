/* Verilator only. Use the same PS/2 negotiation and Set 2 decoder as IP63.
 * Leave CPU interrupts disabled and sample the pending IP4 bit directly. */
#include <stdint.h>
#define UART ((volatile unsigned *)0xb0000000u)
#define PORT(n) ((volatile unsigned *)(MYFPGA_INPUT_REGS + 32 * (n)))
#define printf(...) ((void)0)
#include "../ip63/hxkbd.h"
#include "../../n64/common/tty-key.h"

uint32_t sd_ticks(void) { return UART[3]; }

static void say(const char *s)
{
    while (*s) {
        while (!(UART[0] & 1)) {}
        UART[1] = *s++;
    }
}

static int test(void)
{
    static struct myfpga_input_decoder decoder;
    struct myfpga_input_event event;
    static const unsigned keys[] = {0x1c, 0x175, 0x1c, 0x32, 0x66, 0x66};
    unsigned start, count = 0;
    PORT(0)[4] = 0;
    if (PORT(0)[0] != 0x4d505301 || !keyboard_init()) return 0;
    PORT(0)[4] = 1;
    /* devices.hpp sends A, Pause, Up. Pause must produce no text. */
    say("HX INPUT READY\n");
    start = sd_ticks();
    while (sd_ticks() - start < 4800000u) {
        unsigned cause, length;
        int byte;
        char text[4];
        __asm__ volatile("mfc0 %0,$13\n\tnop" : "=r"(cause));
        if (!(cause & 0x1000)) continue;
        byte = kbd_read();
        if (byte == -2) return 0;
        if (byte < 0 || !myfpga_decode_key(&decoder, byte, &event, text, &length))
            continue;
        if (event.code != keys[count / 2] ||
            event.flags != (count % 2 ? 0 : MVI_DOWN)) return 0;
        if (count == 0 && (length != 1 || text[0] != 'a')) return 0;
        if (count == 2 && (length != 3 || text[0] != 27 ||
                           text[1] != '[' || text[2] != 'A')) return 0;
        if (count >= 4 && !(count % 2) && (length != 1 ||
            ipcu_keyboard_char((unsigned char)text[0]) != "ab\b\b"[count / 2 - 2])) return 0;
        if (count % 2 && length) return 0;
        if (++count == 4) say("HX EDIT READY\n");
        if (count == 2 * sizeof(keys) / sizeof(*keys)) return 1;
    }
    return 0;
}

void sd_install_uart(void)
{
    say(test() ? "IP63 PS2 PASS IP4 A Pause Up a b Ctrl-H Ctrl-H\n" : "IP63 PS2 FAIL\n");
    say("IP63 PS2 END\n");
    for (;;) {}
}
