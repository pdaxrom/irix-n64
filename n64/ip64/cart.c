/* N64cart IRQ is shared by PL011 RX and the USB controller. */
#include "cart.h"
#include "video.h"
#ifndef CART_TEST
#define REG(off) (*(volatile unsigned *)(0xbfd01000u + (off)))
#define READ(off) REG(off)
extern void n64_uart_write(unsigned byte);
#endif
unsigned n64_caps, n64_irq_mask;
/* Never resume mirroring between getty sessions. */
int ip64_video_private;
/* Leave code and data addresses fixed when isolating the two CART sources. */
#if IP64_CART_POLL
unsigned n64_cart_mask = ~(CAP_IRQ | CAP_USB);
#elif defined(IP64_CART_USB) && !IP64_CART_USB
unsigned n64_cart_mask = ~CAP_USB;
#else
unsigned n64_cart_mask = ~0u;
#endif
static unsigned ctl;
static unsigned char rx[256];
static volatile unsigned head, tail;
volatile unsigned n64_rx_drops;

void
n64_cart_init(void)
{
    unsigned caps = READ(CART_SIGNATURE) == CART_ID ? READ(CART_CAPS) : 0;
    if (caps && caps != ~0u)
        n64_caps = caps & n64_cart_mask;
    if ((n64_caps & (CAP_UART | CAP_IRQ)) == (CAP_UART | CAP_IRQ)) {
        ctl = (caps & CAP_QUIET) ? READ(UART_CTRL) & QUIET : 0;
        n64_uart_control(ctl);
    }
}

/* TX_FREE covers both the firmware ring (CAP_TXBUF) and legacy TX FIFO. */
unsigned
n64_write(const char *s, unsigned len)
{
    unsigned i;
    if (!ip64_video_private) ip64_video_write((const unsigned char *)s, len);
    if (n64_caps && !(n64_caps & CAP_UART))
        return 0;
    for (i = 0; i < len; ++i) {
        unsigned tries = 1000000;
        while (!(READ(UART_CTRL) & TX_FREE))
            if (!--tries)
                return i;
        n64_uart_write((unsigned char)s[i]);
    }
    return i;
}

void
n64_cart_arm(void)
{
    if ((n64_caps & (CAP_UART | CAP_IRQ)) == (CAP_UART | CAP_IRQ)) {
        ctl |= RX_IRQ;
        n64_uart_control(ctl);
        n64_irq_mask |= 0x0801; /* IP3 + IE, applied by spl0 */
    }
}

/* Called with CART interrupts masked, including from the flash driver.
 * Only the IRQ handler may acknowledge the latch and wake STREAMS. */
void
n64_uart_drain(void)
{
    unsigned budget = 64;
    if (!(n64_caps & CAP_UART)) return;
    while (budget-- && (READ(UART_CTRL) & RX_AVAIL)) {
        unsigned next = (head + 1) & 255;
        unsigned byte = READ(UART_RXTX);
        if (next == tail)
            ++n64_rx_drops;
        else {
            rx[head] = byte;
            head = next;
        }
    }
}

int
n64_cart_irq(void)
{
    int serviced = 0;
    if ((ctl & RX_IRQ) && (READ(UART_CTRL) & RX_PENDING)) {
        n64_uart_drain();
        if (head != tail) ipcu_rx_ready();
        /* Firmware checks RXFE again when rearming. */
        n64_uart_control(ctl);
        serviced = 1;
    }
    if (n64_usb_active && (READ(USB_CTRL) & USB_ACTIVE) == USB_ACTIVE) {
        usbn_poll();
        serviced = 1;
    }
    return serviced;
}

int
n64_getc(void)
{
    unsigned byte;
    if (tail != head) {
        byte = rx[tail];
        tail = (tail + 1) & 255;
        return byte;
    }
    if (!(ctl & RX_IRQ) && (n64_caps & CAP_UART) && (READ(UART_CTRL) & RX_AVAIL))
        return READ(UART_RXTX) & 255;
    return -1;
}

static char *owner;
static unsigned saved_sr;

int
n64pi_bus_enter(char *id)
{
    unsigned sr = n64_pi_lock();
    if (owner) {
        n64_pi_unlock(sr);
        return -1;
    }
    owner = id;
    saved_sr = sr;
    return 0;
}

void
n64pi_bus_leave(char *id)
{
    if (owner == id) {
        owner = 0;
        n64_pi_unlock(saved_sr);
    }
}

int
n64_readable(void)
{
    return tail != head ||
        (!(ctl & RX_IRQ) && (n64_caps & CAP_UART) && (READ(UART_CTRL) & RX_AVAIL));
}

/* The STREAMS writer retries the unsent suffix on a later tick. */
unsigned
n64_try_write(const unsigned char *data, unsigned len)
{
    unsigned n = 0;
    if (!(n64_caps & CAP_UART)) return 0;
    while (n < len && (READ(UART_CTRL) & TX_FREE))
        n64_uart_write(data[n++]);
    if (!ip64_video_private) ip64_video_write(data, n);
    return n;
}
