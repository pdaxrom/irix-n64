/* Two independent TTYs under the IRIX STREAMS monitor. cn uses ttyd1.
 * Each stream pushes its own stty_ld for editing, echo and signals. */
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
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include "ip64invent.h"
#include "hidinput.h"
#include "cart.h"
#include <machine/joybus.h>
#include "video.h"

extern struct stty_ld def_stty_ld;

struct ipcu_line {
    dev_t dev;
    queue_t *port;
    struct termio modes;
    struct winsize window;
    int stopped, blocked, delay_ticks, literal, xoff_sent;
    toid_t timer;
    unsigned generation;
};
static struct ipcu_line lines[2];
static struct ipcu_line *const uart = &lines[0], *const video = &lines[1];

void
ip64_input_register(void)
{
    extern void ipjb_register(void);
    vertex_hdl_t v;
    int i;
    for (i = 0; i < 2; ++i) {
        if (hwgraph_char_device_add(hwgraph_root,
            i ? "tport" : "ttyd1", "ipcu", &v) != GRAPH_SUCCESS)
            panic("IP64 cannot register tty");
        hwgraph_chmod(v, 0600);
        lines[i].dev = vhdl_to_dev(v);
        if (!i && (n64_caps & CAP_UART))
            device_inventory_add(lines[i].dev, INV_SERIAL, INV_IP64_UART,
                                 0, 1, n64_caps);
        if (i && ip64_fb_width)
            device_inventory_add(lines[i].dev, INV_GRAPHICS, INV_IP64_FB, 0, 0,
                IP64_FB_MODE(ip64_fb_width, ip64_fb_height, ip64_fb_depth));
        lines[i].generation = i;
    }
    ipjb_register();
}

dev_t get_cons_dev(int unit) { return unit == 1 ? uart->dev : NODEV; }

static int
ipcu_ready(struct ipcu_line *line)
{
    return line == video ? n64keyboard_console_poll() || iphid_ready() : n64_readable();
}

static int
ipcu_getc(struct ipcu_line *line)
{
    if (line != video) return n64_getc();
    return n64keyboard_console_poll() ? n64keyboard_console_getc() : iphid_getc();
}

/* Bit zero selects the line. Increment by two on open to reject stale
 * callbacks after close, without holding a reference to a freed queue. */
static void
ipcu_wake(void *arg, void *b, void *c)
{
    if (uart->port && !uart->blocked && (unsigned)arg == uart->generation)
        qenable(uart->port);
}

void
ipcu_rx_ready(void)
{
    /* spinunlock_qmonitor dereferences curthreadp even on the global
     * monitor. An IP3 interrupt can arrive on the idle stack. Leave
     * those bytes in the RX ring for the next STREAMS timer tick. */
    if (uart->port && private.p_curkthread)
        STREAMS_INTERRUPT(ipcu_wake, uart->generation, 0, 0);
}

static void
ipcu_flow(struct ipcu_line *line, int full)
{
    int stop = full && (line->modes.c_iflag & IXOFF);
    unsigned char ch;
    if (line != uart || stop == line->xoff_sent) return;
    ch = line->modes.c_cc[stop ? VSTOP : VSTART];
    if (ch && n64_try_write(&ch, 1)) line->xoff_sent = stop;
}

static void
ipcu_tick(void *arg, void *b, void *c)
{
    struct ipcu_line *line = &lines[(unsigned)arg & 1];
    queue_t *port = line->port;
    if (!port || (unsigned)arg != line->generation) return;
    line->timer = STREAMS_TIMEOUT(ipcu_tick, arg, 1);
    if (line == video) {
        if (!line->blocked && canput(port->q_next)) {
            n64keyboard_console_intr();
            iphid_repeat();
        }
    } else if (line->xoff_sent || (line->modes.c_iflag & IXOFF))
        ipcu_flow(line, line->blocked || !canput(port->q_next));
    if (!line->blocked && ipcu_ready(line)) qenable(port);
    if (line->delay_ticks) --line->delay_ticks;
    if (!line->delay_ticks && !line->stopped && WR(port)->q_first) qenable(WR(port));
}

int
ipcuopen(queue_t *rq, dev_t *dev, int flag, int sflag, cred_t *cred)
{
    struct ipcu_line *line;
    int error;
    if (*dev == uart->dev && (n64_caps & CAP_UART)) line = uart;
    else if (*dev == video->dev) line = video;
    else return ENXIO;
    if (line->port) return line->port == rq ? 0 : EBUSY;
    line->modes = def_stty_ld.st_termio;
    line->modes.c_cflag |= CREAD | CLOCAL;
    line->modes.c_ospeed = B115200;
    line->window.ws_row = line == video ? IP64_VIDEO_ROWS(ip64_fb_height) : 24;
    line->window.ws_col = line == video ? IP64_VIDEO_COLS(ip64_fb_width) : 80;
    line->stopped = line->blocked = line->delay_ticks = 0;
    line->literal = line->xoff_sent = 0;
    rq->q_ptr = WR(rq)->q_ptr = (caddr_t)line;
    line->port = rq;
    line->generation += 2;
    line->timer = STREAMS_TIMEOUT(ipcu_tick, (void *)line->generation, 1);
    error = line->timer ? strdrv_push(rq, "stty_ld", dev, cred) : EAGAIN;
    if (error) {
        line->port = NULL;
        if (line->timer) streams_untimeout(line->timer);
        rq->q_ptr = WR(rq)->q_ptr = NULL;
    } else if (line == video) {
        iphid_console(1);
        ip64_video_private = 1;
        ip64_video_clear();
    }
    return error;
}

int
ipcuclose(queue_t *rq, int flag, cred_t *cred)
{
    struct ipcu_line *line = (struct ipcu_line *)rq->q_ptr;
    ipcu_flow(line, 0);
    line->port = NULL;
    streams_untimeout(line->timer);
    if (line == video) {
        iphid_console(0);
        n64keyboard_console_close();
    }
    rq->q_ptr = WR(rq)->q_ptr = NULL;
    return 0;
}

static void
ipcu_resume(queue_t *wq)
{
    struct ipcu_line *line = (struct ipcu_line *)wq->q_ptr;
    line->stopped = 0;
    qenable(wq);
}

/* Both input queues are nonblocking. Leave unread bytes on backpressure. */
int
ipcu_rsrv(queue_t *rq)
{
    struct ipcu_line *line = (struct ipcu_line *)rq->q_ptr;
    mblk_t *mp;
    int c, n;
    if (line->blocked || !canput(rq->q_next)) {
        ipcu_flow(line, 1);
        return 0;
    }
    ipcu_flow(line, 0);
    if (!ipcu_ready(line)) return 0;
    /* ipcu_tick retries allocation without leaving a bufcall on close. */
    mp = allocb(128, BPRI_MED);
    if (!mp) return 0;
    for (n = 0; n < 128 && (c = ipcu_getc(line)) >= 0; ++n) {
        if (line->modes.c_iflag & ISTRIP) c &= 127;
        if (line->literal) line->literal = 0;
        else if (line->modes.c_iflag & IXON) {
            if (c && c == line->modes.c_cc[VLNEXT] && line->modes.c_line != LDISC0)
                line->literal = 1;
            if (c && c == line->modes.c_cc[VSTOP]) {
                line->stopped = 1;
                continue;
            }
            if (c && c == line->modes.c_cc[VSTART]) {
                ipcu_resume(WR(rq));
                continue;
            }
            if (line->stopped && (line->modes.c_iflag & IXANY)) ipcu_resume(WR(rq));
        }
        *mp->b_wptr++ = c;
    }
    if (mp->b_wptr != mp->b_rptr) putnext(rq, mp);
    else freemsg(mp);
    if (n == 128 && ipcu_ready(line)) qenable(rq);
    return 0;
}

static void
ipcu_flush_input(struct ipcu_line *line)
{
    int n;
    line->literal = 0;
    /* Bound work even when the peer is continuously sending. */
    for (n = 0; n < 256 && ipcu_getc(line) >= 0; ++n) {}
}

static void
ipcu_ioctl(queue_t *wq, mblk_t *mp)
{
    struct ipcu_line *line = (struct ipcu_line *)wq->q_ptr;
    struct iocblk *ioc = (struct iocblk *)mp->b_rptr;
    mblk_t *data = mp->b_cont;
    int cmd = ioc->ioc_cmd, size, value, error = 0;
    int reply = 0;
    if (cmd == TCGETA || cmd == TCSETA || cmd == TCSETAW || cmd == TCSETAF)
        size = sizeof(line->modes);
    else if (cmd == TIOCGWINSZ || cmd == TIOCSWINSZ)
        size = sizeof(line->window);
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
        *STERMIO(mp) = line->modes;
        reply = sizeof(line->modes);
        break;
    case TCSETAF:
        ipcu_flush_input(line);
        putctl1(RD(wq)->q_next, M_FLUSH, FLUSHR);
        /* FALLTHROUGH */
    case TCSETAW:
    case TCSETA:
        line->literal = 0;
        line->modes = *STERMIO(mp);
        /* The cartridge sets the physical line speed. */
        line->modes.c_ospeed = B115200;
        line->modes.c_ispeed = 0;
        line->modes.c_cflag &= ~(CSIZE | PARENB | PARODD | CSTOPB | CNEW_RTSCTS);
        line->modes.c_cflag |= CS8 | CLOCAL | CREAD;
        *STERMIO(mp) = line->modes;
        if (!(line->modes.c_iflag & IXON)) ipcu_resume(wq);
        break;
    case TIOCGWINSZ:
        *(struct winsize *)data->b_rptr = line->window;
        reply = sizeof(line->window);
        break;
    case TIOCSWINSZ:
        if (bcmp(&line->window, data->b_rptr, sizeof(line->window))) {
            line->window = *(struct winsize *)data->b_rptr;
            putctl1(RD(wq)->q_next, M_PCSIG, SIGWINCH);
        }
        break;
    case TCXONC:
        value = *(int *)data->b_rptr;
        if (value == 0) line->stopped = 1;
        else if (value == 1) ipcu_resume(wq);
        else if (value == 2 || value == 3) {
            unsigned char ch = line->modes.c_cc[value == 2 ? VSTOP : VSTART];
            if (line == uart && !n64_try_write(&ch, 1)) error = EAGAIN;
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
    struct ipcu_line *line = (struct ipcu_line *)wq->q_ptr;
    mblk_t *mp, *next;
    while (!line->stopped && !line->delay_ticks && (mp = getq(wq)) != NULL) {
        if (mp->b_datap->db_type == M_IOCTL) ipcu_ioctl(wq, mp);
        else if (mp->b_datap->db_type == M_DELAY) {
            line->delay_ticks = *(int *)mp->b_rptr;
            if (line->delay_ticks < 0) line->delay_ticks = 0;
            freemsg(mp);
        } else while (mp) {
            if (line == video) {
                ip64_video_write(mp->b_rptr, mp->b_wptr - mp->b_rptr);
                mp->b_rptr = mp->b_wptr;
            } else {
                mp->b_rptr += n64_try_write(mp->b_rptr, mp->b_wptr - mp->b_rptr);
            }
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
    struct ipcu_line *line = (struct ipcu_line *)wq->q_ptr;
    int cmd;
    switch (mp->b_datap->db_type) {
    case M_FLUSH:
        if (*mp->b_rptr & FLUSHR) ipcu_flush_input(line);
        if (*mp->b_rptr & FLUSHW) {
            line->delay_ticks = 0;
            ipcu_resume(wq);
        }
        sdrv_flush(wq, mp);
        return 0;
    case M_STOP: line->stopped = 1; break;
    case M_START: ipcu_resume(wq); break;
    case M_STOPI: line->blocked = 1; ipcu_flow(line, 1); break;
    case M_STARTI: line->blocked = 0; qenable(RD(wq)); break;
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
