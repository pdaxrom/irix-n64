#include "hxkern.h"
#define PORT(n) HX_REG(0x10050000 + 32 * (n))
#include "hxkbd.h"
#include "../../n64/common/tty-key.h"
#define SIZE 64
struct input {
    struct myfpga_input_decoder decoder;
    struct myfpga_input_event queue[SIZE];
    unsigned head, tail, last;
    struct pollhead wait;
};
static struct input in[2];
static int led;
static unsigned led_value, deadline;

static int get(volatile unsigned *p, unsigned limit)
{
    unsigned t = HX_CLK;
    while (!(p[1] & 31))
        if (HX_CLK - t > limit)
            return -1;
    return p[2];
}
static int command(volatile unsigned *p, unsigned val)
{
    int tries = 3;
    while (tries--) {
        unsigned t = HX_CLK, r;
        while (!(p[1] & 256))
            if (HX_CLK - t > 2000000)
                return 0;
        p[5] = 3;
        p[3] = val;
        while (!(p[1] & 512))
            if (HX_CLK - t > 2400000)
                return 0;
        r = p[1];
        p[5] = 3;
        if (r & 1024)
            return 0;
        r = get(p, 24000000);
        if (r != 0xfe)
            return r == 0xfa;
    }
    return 0;
}
void hx_input(void)
{
    int n;
    if (*PORT(0) != 0x4d505301)
        return;
    add_to_inventory(INV_MISC, HX_PS2, 0, 0, 2);
    for (n = 0; n < 2; n++) {
        volatile unsigned *p = PORT(n);
        int i;
        if (p[0] != 0x4d505301)
            continue;
        p[4] = 0;
        for (i = 0; i < 16 && (p[1] & 31); i++)
            (void)p[2];
        if (n) {
            /* BAT after reset can take much longer than the wire ACK. */
            if (!command(p, 0xff) || get(p, 96000000) != 0xaa || get(p, 24000000) != 0 ||
                !command(p, 0xf6) || !command(p, 0xf4))
                continue;
        } else if (!keyboard_init())
            continue;
        initpollhead(&in[n].wait);
        if (!hx_node(KBD + n, n ? "input/mouse" : "input/keyboard", INV_MISC, INV_MISC_PCKM, !n))
            continue;
        ip63_irq_mask |= 0x1000 << n;
        p[4] = 1;
    }
}
static void update_led(void *arg)
{
    volatile unsigned *p = PORT(0);
    if (!led)
        return;
    if (HX_CLK - deadline > 9600000) {
        led = 0;
        return;
    }
    if ((led == 1 || led == 3) && (p[1] & 256)) {
        p[5] = 3;
        p[3] = led == 1 ? 0xed : led_value;
        led++;
    }
    timeout(update_led, 0, 1);
}
void hx_input_irq(int n)
{
    volatile unsigned *p = PORT(n);
    struct input *q = &in[n];
    int budget = 32;
    while (budget-- && (p[1] & 31)) {
        unsigned b = p[2], len = 0, now = HX_CLK, caps = q->decoder.caps;
        struct myfpga_input_event e;
        char s[4];
        int i;
        if (b & 768) {
            hx_stats.bad[n]++;
            bzero(&q->decoder, sizeof(q->decoder));
            if (!n)
                q->decoder.caps = caps;
            continue;
        }
        if (n && now - q->last > 1920000)
            q->decoder.mouse_index = 0;
        q->last = now;
        if (!n && (b == 0xfa || b == 0xfe)) {
            if (led == 2 || led == 4)
                led = b == 0xfe ? led - 1 : (led == 2 ? 3 : 0);
            continue;
        }
        if (n) {
            i = myfpga_decode_mouse(&q->decoder, b, &e);
            if (i < 0)
                hx_stats.bad[n]++;
            if (i <= 0)
                continue;
        } else {
            if (!myfpga_decode_key(&q->decoder, b, &e, s, &len))
                continue;
            if (caps != q->decoder.caps) {
                led_value = q->decoder.caps ? 4 : 0;
                if (!led) {
                    led = 1;
                    deadline = now;
                    timeout(update_led, 0, 1);
                }
            }
            if (!hx_busy[KBD])
                for (i = 0; i < len; i++)
                    hx_key(ipcu_keyboard_char((unsigned char)s[i]));
        }
        if (!hx_busy[KBD + n])
            continue;
        if (q->head - q->tail == SIZE) {
            hx_stats.lost[n]++;
            continue;
        }
        e.ticks = now;
        q->queue[q->head++ % SIZE] = e;
        pollwakeup(&q->wait, POLLIN | POLLRDNORM);
        wakeup(q);
    }
}
void hx_clear(int i) { in[i - KBD].tail = in[i - KBD].head; }
int hx_queued(int i, struct pollhead **h)
{
    struct input *q = &in[i - KBD];
    *h = &q->wait;
    return q->head != q->tail;
}
int hx_events(int i, uio_t *u)
{
    struct input *q = &in[i - KBD];
    int s, rc, done = 0;
    if (u->uio_resid < sizeof(q->queue[0]))
        return EINVAL;
    while (u->uio_resid >= sizeof(q->queue[0])) {
        struct myfpga_input_event e;
        s = spl7();
        if (q->tail == q->head) {
            if (done) {
                splx(s);
                break;
            }
            if (u->uio_fmode & (FNONBLOCK | FNDELAY)) {
                splx(s);
                return EAGAIN;
            }
            rc = sleep(q, PCATCH | PZERO + 1);
            splx(s);
            if (rc)
                return EINTR;
            continue;
        }
        e = q->queue[q->tail++ % SIZE];
        splx(s);
        if ((rc = uiomove(&e, sizeof(e), UIO_READ, u)))
            return rc;
        done++;
    }
    return 0;
}
