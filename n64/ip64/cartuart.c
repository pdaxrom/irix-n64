/* Single N64cart port under the global IRIX STREAMS monitor.
 * cn forwards /hw/console to this stream. stty_ld owns the line discipline.
 */
#include <sys/types.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/param.h>
#include <sys/signal.h>
#include <sys/stream.h>
#include <sys/strids.h>
#include <sys/strmp.h>
#include <sys/stropts.h>
#include <sys/stty_ld.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include "cart.h"

extern struct stty_ld def_stty_ld;
static queue_t *port;
static struct termio modes;
static struct winsize window = {24, 80};
static int stopped, blocked, delay_ticks, literal, xoff_sent;
static toid_t timer;
static unsigned generation;

dev_t get_cons_dev(int unit) { return unit == 1 ? makedev(65, 0) : NODEV; }

/* Never pass a queue pointer to a deferred callback. Close can overtake it. */
static void
ipcu_wake(void *arg, void *b, void *c)
{
    if (port && !blocked && (unsigned)arg == generation) qenable(port);
}

void
ipcu_rx_ready(void)
{
    /* spinunlock_qmonitor dereferences curthreadp even on the global
     * monitor. An IP3 interrupt can arrive on the idle stack. Leave
     * those bytes in the RX ring for the next STREAMS timer tick. */
    if (port && private.p_curkthread)
        STREAMS_INTERRUPT(ipcu_wake, generation, 0, 0);
}

/* Tell a peer using IXOFF when the upstream queue has filled or drained.
 * A busy transmitter leaves the transition pending until the next tick. */
static void
ipcu_flow(int full)
{
    int stop = full && (modes.c_iflag & IXOFF);
    unsigned char ch;
    if (stop == xoff_sent) return;
    ch = modes.c_cc[stop ? VSTOP : VSTART];
    if (ch && n64_try_write(&ch, 1)) xoff_sent = stop;
}

static void
ipcu_tick(void *arg, void *b, void *c)
{
    if (!port || (unsigned)arg != generation) return;
    timer = STREAMS_TIMEOUT(ipcu_tick, arg, 1);
    if (xoff_sent || (modes.c_iflag & IXOFF))
        ipcu_flow(blocked || !canput(port->q_next));
    if (!blocked && n64_readable()) qenable(port);
    if (delay_ticks) --delay_ticks;
    if (!delay_ticks && !stopped && WR(port)->q_first) qenable(WR(port));
}

int
ipcuopen(queue_t *rq, dev_t *dev, int flag, int sflag, cred_t *cred)
{
    int error;
    if (*dev != get_cons_dev(1) || !(n64_caps & CAP_UART)) return ENXIO;
    if (port) return port == rq ? 0 : EBUSY;
    modes = def_stty_ld.st_termio;
    modes.c_cflag |= CREAD | CLOCAL;
    modes.c_ospeed = B115200;
    stopped = blocked = delay_ticks = literal = xoff_sent = 0;
    rq->q_ptr = WR(rq)->q_ptr = (caddr_t)&modes;
    port = rq;
    timer = STREAMS_TIMEOUT(ipcu_tick, (void *)++generation, 1);
    error = timer ? strdrv_push(rq, "stty_ld", dev, cred) : EAGAIN;
    if (error) {
        port = NULL;
        streams_untimeout(timer);
        rq->q_ptr = WR(rq)->q_ptr = NULL;
    }
    return error;
}

int
ipcuclose(queue_t *rq, int flag, cred_t *cred)
{
    ipcu_flow(0);
    port = NULL;
    streams_untimeout(timer);
    rq->q_ptr = WR(rq)->q_ptr = NULL;
    return 0;
}

static void
ipcu_resume(queue_t *wq)
{
    stopped = 0;
    qenable(wq);
}

/* IRQ collects bytes into the cart ring. The timer also handles older
 * firmware with a polled FIFO. Leave unread input alone on backpressure. */
int
ipcu_rsrv(queue_t *rq)
{
    mblk_t *mp;
    int c, n;
    if (blocked || !canput(rq->q_next)) {
        ipcu_flow(1);
        return 0;
    }
    ipcu_flow(0);
    if (!n64_readable()) return 0;
    /* ipcu_tick retries allocation without leaving a bufcall on close. */
    mp = allocb(128, BPRI_MED);
    if (!mp) return 0;
    for (n = 0; n < 128 && (c = n64_getc()) >= 0; ++n) {
        if (modes.c_iflag & ISTRIP) c &= 127;
        if (literal) literal = 0;
        else if (modes.c_iflag & IXON) {
            if (c && c == modes.c_cc[VLNEXT] && modes.c_line != LDISC0)
                literal = 1;
            if (c && c == modes.c_cc[VSTOP]) {
                stopped = 1;
                continue;
            }
            if (c && c == modes.c_cc[VSTART]) {
                ipcu_resume(WR(rq));
                continue;
            }
            if (stopped && (modes.c_iflag & IXANY)) ipcu_resume(WR(rq));
        }
        *mp->b_wptr++ = c;
    }
    if (mp->b_wptr != mp->b_rptr) putnext(rq, mp);
    else freemsg(mp);
    if (n == 128 && n64_readable()) qenable(rq);
    return 0;
}

static void
ipcu_flush_input(void)
{
    int n;
    literal = 0;
    /* Bound work even when the peer is continuously sending. */
    for (n = 0; n < 256 && n64_getc() >= 0; ++n) {}
}

static void
ipcu_ioctl(queue_t *wq, mblk_t *mp)
{
    struct iocblk *ioc = (struct iocblk *)mp->b_rptr;
    mblk_t *data = mp->b_cont;
    int cmd = ioc->ioc_cmd, size, value, error = 0;
    int reply = 0;
    if (cmd == TCGETA || cmd == TCSETA || cmd == TCSETAW || cmd == TCSETAF)
        size = sizeof(modes);
    else if (cmd == TIOCGWINSZ || cmd == TIOCSWINSZ)
        size = sizeof(window);
    else if (cmd == TCXONC || cmd == TCSBRK)
        size = sizeof(int);
    else {
        mp->b_datap->db_type = M_IOCNAK;
        ioc->ioc_error = ENOTTY;
        ioc->ioc_count = 0;
        qreply(wq, mp);
        return;
    }
    if (!data || data->b_wptr - data->b_rptr < size) error = EINVAL;
    else switch (cmd) {
    case TCGETA:
        *STERMIO(mp) = modes;
        reply = sizeof(modes);
        break;
    case TCSETAF:
        ipcu_flush_input();
        putctl1(RD(wq)->q_next, M_FLUSH, FLUSHR);
        /* FALLTHROUGH */
    case TCSETAW:
    case TCSETA:
        literal = 0;
        modes = *STERMIO(mp);
        /* The cartridge sets the physical line speed. */
        modes.c_ospeed = B115200;
        modes.c_ispeed = 0;
        modes.c_cflag &= ~(CSIZE | PARENB | PARODD | CSTOPB | CNEW_RTSCTS);
        modes.c_cflag |= CS8 | CLOCAL | CREAD;
        *STERMIO(mp) = modes;
        if (!(modes.c_iflag & IXON)) ipcu_resume(wq);
        break;
    case TIOCGWINSZ:
        *(struct winsize *)data->b_rptr = window;
        reply = sizeof(window);
        break;
    case TIOCSWINSZ:
        if (bcmp(&window, data->b_rptr, sizeof(window))) {
            window = *(struct winsize *)data->b_rptr;
            putctl1(RD(wq)->q_next, M_PCSIG, SIGWINCH);
        }
        break;
    case TCXONC:
        value = *(int *)data->b_rptr;
        if (value == 0) stopped = 1;
        else if (value == 1) ipcu_resume(wq);
        else if (value == 2 || value == 3) {
            unsigned char ch = modes.c_cc[value == 2 ? VSTOP : VSTART];
            if (!n64_try_write(&ch, 1)) error = EAGAIN;
        } else error = EINVAL;
        break;
    case TCSBRK:
        /* Nonzero requests drain only. Firmware cannot generate BREAK. */
        if (!*(int *)data->b_rptr) error = EINVAL;
        break;
    }
    ioc->ioc_count = reply;
    ioc->ioc_error = error;
    mp->b_datap->db_type = M_IOCACK;
    qreply(wq, mp);
}

int
ipcu_wsrv(queue_t *wq)
{
    mblk_t *mp, *next;
    while (!stopped && !delay_ticks && (mp = getq(wq)) != NULL) {
        if (mp->b_datap->db_type == M_IOCTL) ipcu_ioctl(wq, mp);
        else if (mp->b_datap->db_type == M_DELAY) {
            delay_ticks = *(int *)mp->b_rptr;
            if (delay_ticks < 0) delay_ticks = 0;
            freemsg(mp);
        } else while (mp) {
            mp->b_rptr += n64_try_write(mp->b_rptr, mp->b_wptr - mp->b_rptr);
            if (mp->b_rptr != mp->b_wptr) {
                putbq(wq, mp);
                return 0;
            }
            next = mp->b_cont;
            freeb(mp);
            mp = next;
        }
    }
    return 0;
}

int
ipcu_wput(queue_t *wq, mblk_t *mp)
{
    int cmd;
    switch (mp->b_datap->db_type) {
    case M_FLUSH:
        if (*mp->b_rptr & FLUSHR) ipcu_flush_input();
        if (*mp->b_rptr & FLUSHW) {
            delay_ticks = 0;
            ipcu_resume(wq);
        }
        sdrv_flush(wq, mp);
        return 0;
    case M_STOP: stopped = 1; break;
    case M_START: ipcu_resume(wq); break;
    case M_STOPI: blocked = 1; ipcu_flow(1); break;
    case M_STARTI: blocked = 0; qenable(RD(wq)); break;
    case M_IOCTL:
        cmd = ((struct iocblk *)mp->b_rptr)->ioc_cmd;
        if (cmd != TCSETAW && cmd != TCSETAF && cmd != TCSBRK) {
            ipcu_ioctl(wq, mp);
            return 0;
        }
        /* FALLTHROUGH */
    case M_DELAY:
    case M_DATA:
        putq(wq, mp);
        return 0;
    }
    freemsg(mp);
    return 0;
}

static struct module_info info = { STRID_DUART, "ipcu", 0, INFPSZ, 1024, 128 };
static struct qinit rinit = { NULL, ipcu_rsrv, ipcuopen, ipcuclose, NULL, &info };
static struct qinit winit = { ipcu_wput, ipcu_wsrv, NULL, NULL, NULL, &info };
int ipcudevflag = 0;
struct streamtab ipcuinfo = { &rinit, &winit };
