/* Minimal freestanding console, before cn and STREAMS. */
#include "board-names.h"
static void
uart_puts(const char *s)
{
    unsigned len = 0;
    while (s[len]) ++len;
    IP_BOOT(write)(s, len);
}

static void
uart_hex(unsigned v)
{
    char buf[9];
    int i;
    buf[8] = 0;
    for (i = 7; i >= 0; --i) {
        buf[i] = "0123456789abcdef"[v & 15];
        v >>= 4;
    }
    uart_puts(buf);
}
