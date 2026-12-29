/* Use the PMAX BIOS handshake on the live PS/2 wire. A controller TX
 * completion is not a keyboard response. Wait for the ACK of ENABLE. */
#include <ps2_keyboard.h>
static unsigned kbd_last, kbd_ack;

static int kbd_read(void)
{
    volatile unsigned *p = PORT(0);
    unsigned byte;
    if (!(p[1] & 31)) return -1;
    byte = p[2];
    if (byte & 0x300) return -2;
    if (byte == 0xfa) kbd_ack = kbd_last;
    return byte;
}

static int kbd_write(unsigned byte)
{
    volatile unsigned *p = PORT(0);
    if (!(p[1] & 256)) return -1;
    kbd_last = byte;
    p[3] = byte;
    return 0;
}

static int keyboard_init(void)
{
    static struct bios_ps2_keyboard kbd = {kbd_read, kbd_write, {0}};
    volatile unsigned *p = PORT(0);
    int attempt;
    for (attempt = 1; attempt <= 3; ++attempt) {
        kbd_last = kbd_ack = 0;
        p[5] = 3;
        bios_ps2_init(&kbd);
        if (kbd_ack == 0xf4) {
            p[5] = 3;
            printf("IP63 PS/2 keyboard ready, attempt %d\n", attempt);
            return 1;
        }
        printf("IP63 PS/2 keyboard attempt %d cmd=%x ack=%x status=%x\n",
               attempt, kbd_last, kbd_ack, p[1]);
    }
    return 0;
}
