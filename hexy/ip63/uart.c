/* HexyCore back end for the same two STREAMS terminals as IP64. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/invent.h>
#include "hx.h"

#define UART ((volatile unsigned *)0xb0000000u)
extern unsigned ip63_write(const char *, unsigned);
extern void hx_console(const char *, unsigned), hx_console_clear(void);
extern char arg_initstate[];
void ipcu_rx_ready(void);
int ip63_video_private;
static int keyboard_open;
static struct rx_ring {
    unsigned char data[512];
    volatile unsigned head, tail;
} rx[2];

static void receive(int local, unsigned ch)
{
    struct rx_ring *r = &rx[local];
    unsigned next = (r->head + 1) & 511;
    if (next != r->tail) {
        r->data[r->head] = ch;
        r->head = next;
    }
}

void hx_key(unsigned ch)
{
    /* Only an explicit single-user boot shares the console. Never send
     * keystrokes to a serial login, even between tport sessions. */
    if (keyboard_open) receive(1, ch);
    else if (!ip63_video_private && (arg_initstate[0] == 's' || arg_initstate[0] == 'S')) {
        receive(0, ch);
        ipcu_rx_ready();
    }
}

void ip63_uart_irq(void)
{
    while (UART[0] & 2) receive(0, UART[1]);
    if (UART[0] & 12) UART[2] = 0x101;
    ipcu_rx_ready();
}

static int ipcu_ready(int local) { return rx[local].head != rx[local].tail; }
static int ipcu_getc(int local)
{
    struct rx_ring *r = &rx[local];
    int ch;
    if (!ipcu_ready(local)) return -1;
    ch = r->data[r->tail];
    r->tail = (r->tail + 1) & 511;
    return ch;
}

static void ipcu_inventory(dev_t serial, dev_t display)
{
    /* hx_video already registers the framebuffer on /hw/fb0. */
    device_inventory_add(serial, INV_SERIAL, HX_UART, 0, 1, 115200);
}
#define ipcu_has_uart() 1
#define ipcu_tx(p,n) ip63_write((const char *)(p), n)
#define ipcu_video_write(p,n) hx_console((const char *)(p), n)
#define ipcu_video_rows() 30
#define ipcu_video_cols() 80
#define ipcu_video_tick() ((void)0) /* PS/2 uses interrupts and hardware repeat. */
static void ipcu_video_open(void)
{
    ip63_video_private = 1;
    hx_console_clear();
    rx[1].tail = rx[1].head;
    keyboard_open = 1;
}
static void ipcu_video_close(void) { keyboard_open = 0; }

#include "../../n64/common/ipcu.h"

void ip63_input_register(void)
{
    ipcu_register();
    UART[2] = 0x101;
}
