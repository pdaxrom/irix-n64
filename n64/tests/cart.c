/* Host simulation of the N64cart register interface. */
#include <assert.h>
#include <stdio.h>
#include "cart.h"

static unsigned caps, status, pending_rx, usb, sent, polled, ctrl_writes;
static unsigned wakeups, busy_after;
static unsigned mirrored;
void ip64_video_write(const unsigned char *s, unsigned n)
{
    while (n--) { assert(*s++ == 'X'); ++mirrored; }
}
void ipcu_rx_ready(void) { ++wakeups; }
static unsigned read_reg(unsigned r)
{
    switch (r) {
    case CART_SIGNATURE: return caps ? CART_ID : 0;
    case CART_CAPS: return caps;
    case UART_CTRL: return status | (pending_rx ? RX_AVAIL : 0);
    case UART_RXTX: assert(pending_rx); return --pending_rx;
    case USB_CTRL: return usb;
    default: assert(0); return 0;
    }
}
static void write_reg(unsigned r, unsigned val)
{
    assert(r == UART_CTRL && !(val & ~(QUIET | RX_IRQ)));
    ++ctrl_writes;
    status = val | TX_FREE;
    if (pending_rx && (val & RX_IRQ)) status |= RX_PENDING;
}
static void n64_uart_write(unsigned byte)
{
    assert(byte == 'X');
    if (++sent == busy_after) status &= ~TX_FREE;
}
#define CART_TEST
#define READ read_reg
#define n64_uart_control(v) write_reg(UART_CTRL, v)
#include "../ip64/cart.c"
int n64_usb_active;
void usbn_poll(void) { ++polled; usb = 0; }
unsigned n64_pi_lock(void) { return 42; }
void n64_pi_unlock(unsigned sr) { assert(sr == 42); }

int main(void)
{
    char a, b;
    status = TX_FREE;
    n64_cart_init();
    n64_cart_arm();
    assert(n64_write("X", 1) == 1 && !n64_irq_mask && !ctrl_writes);
    status = 0;
    assert(n64_write("X", 1) == 0 && sent == 1);
    caps = CAP_USB;
    n64_cart_init();
    assert(!n64_write("X", 1));
    pending_rx = 1;
    n64_uart_drain();
    assert(pending_rx == 1 && !n64_readable());
    pending_rx = 0;
    caps = CAP_UART | CAP_TXBUF | CAP_IRQ | CAP_QUIET | CAP_USB;
    n64_cart_mask = ~(CAP_IRQ | CAP_USB);
    n64_cart_init();
    n64_cart_arm();
    assert(n64_caps == (CAP_UART | CAP_TXBUF | CAP_QUIET));
    assert(!n64_irq_mask && !ctrl_writes);
    n64_cart_mask = ~0u;
    status = QUIET;
    n64_cart_init();
    assert(n64_write("XX", 2) == 2 && sent == 3);
    busy_after = sent + 1;
    mirrored = 0;
    assert(n64_try_write((const unsigned char *)"XX", 2) == 1);
    assert(mirrored == 1);
    assert(!n64_try_write((const unsigned char *)"X", 1));
    status |= TX_FREE;
    assert(n64_try_write((const unsigned char *)"X", 1) == 1);
    assert(mirrored == 2);
    ip64_video_private = 1;
    assert(n64_write("X", 1) == 1);
    assert(n64_try_write((const unsigned char *)"X", 1) == 1);
    assert(mirrored == 2);
    pending_rx = 66;
    n64_cart_arm();
    assert(n64_irq_mask == 0x801 && ctrl_writes == 2);
    usb = USB_ACTIVE;
    n64_usb_active = 1;
    assert(n64_cart_irq() && pending_rx == 2 && polled == 1);
    assert(n64_cart_irq() && !pending_rx && polled == 1);
    assert(!n64_cart_irq() && status == (QUIET | RX_IRQ | TX_FREE));
    assert(wakeups == 2 && n64_readable());
    for (int i = 65; i >= 0; i--) assert(n64_getc() == i);
    assert(!n64_readable() && n64_getc() == -1);
    /* PI is held by SPI. Preserve the CART latch and leave both
     * STREAMS wakeup and USB handling to the normal interrupt. */
    unsigned saved = ctrl_writes;
    usb = USB_ACTIVE;
    status |= RX_PENDING;
    pending_rx = 32;
    n64_uart_drain();
    assert(!pending_rx && ctrl_writes == saved && wakeups == 2 && polled == 1);
    assert(n64_cart_irq() && wakeups == 3 && polled == 2);
    assert(ctrl_writes == saved + 1 && !n64_cart_irq());
    for (int i = 31; i >= 0; i--) assert(n64_getc() == i);
    assert(n64_getc() == -1);
    pending_rx = 270;
    status |= RX_PENDING;
    while (pending_rx) assert(n64_cart_irq());
    assert(n64_rx_drops == 15);
    assert(n64pi_bus_enter(&a) == 0 && n64pi_bus_enter(&b) != 0);
    n64pi_bus_leave(&a);
    assert(!n64pi_bus_enter(&b));
    n64pi_bus_leave(&b);
    puts("PASS UART, shared CART IRQ and PI ownership");
}
