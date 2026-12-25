/* IRIX Ethernet upper half. Device-mode ECM runs in the CART interrupt.
 * A host-mode adapter uses the same queues from the USB worker. */
#ifndef USBN_TEST
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sema.h>
#include <sys/hashing.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/mbuf.h>
#include <sys/socket.h>
#include <net/if.h>
#include <net/soioctl.h>
#include <netinet/in.h>
#include "bsd/misc/ether.h"
#include "cart.h"
#include <sys/invent.h>
#include "ip64invent.h"
#endif

#define MAXFRAME 1514
#define HDR 14
#define TXQLEN 16
static struct etherif net;
static struct etheraddr mac;
static unsigned char tx[MAXFRAME];
static volatile int busy, running, host_online;
static volatile unsigned host_len;
int n64_usb_active;
static struct ifqueue rxq;

void
n64_usb_start(void)
{
    n64_usb_active = usbn_hw_init(0, mac.ea_vec);
}

static int
usb_init(struct etherif *e, int flags)
{
    if (!n64_usb_active && !host_online) return ENODEV;
    running = 1;
    return 0;
}

static void
usb_flush(struct ifnet *ifp)
{
    int dropped = if_dropall(&ifp->if_snd);
    ifp->if_odrops += dropped;
    ifp->if_oerrors += dropped;
    ifp->if_timer = 0;
}

static void
usb_reset(struct etherif *e)
{
    running = 0;
    usb_flush(eiftoifp(e));
    /* Only the transport can release a frame already in flight. */
}

/* The queue spinlock masks CART/IP3 on IP64. Keep the head until the
 * controller accepts it. Only one flat TX buffer is needed, as in ReBSD. */
static void
usb_start(struct ifnet *ifp)
{
    struct ifqueue *q = &ifp->if_snd;
    struct mbuf *m, *p;
    unsigned len = 0;
    int s;

    IFQ_LOCK(q, s);
    if (!running || busy || !q->ifq_head) {
        IFQ_UNLOCK(q, s);
        return;
    }
    for (p = q->ifq_head; p; p = p->m_next) {
        bcopy(mtod(p, caddr_t), tx + len, p->m_len);
        len += p->m_len;
    }
    while (len < 60) tx[len++] = 0;
    if (!ifp->if_timer) ifp->if_timer = 2;
    if (host_online)
        host_len = len;
    else if (usbn_hw_send(0, tx, len)) {
        IFQ_UNLOCK(q, s);
        return;
    }
    busy = 1;
    IF_DEQUEUE_NOLOCK(q, m);
    IFQ_UNLOCK(q, s);
    m_freem(m);
    if (host_online) ipum_wake();
}

/* usbn_tx_done runs inside n64usb_poll_controller with PI held. The
 * IP64 PI lock is non-recursive. Restart as soon as the poll releases it. */
void
usbn_poll(void)
{
    if (n64_usb_active) usbn_hw_poll();
    if (running && !busy) usb_start(eiftoifp(&net));
}

static void
usb_watchdog(struct ifnet *ifp)
{
    usbn_poll();
    if (busy)
        ifp->if_timer = 2;
    else if (ifp->if_snd.ifq_len)
        usb_flush(ifp);    /* Still unconfigured after the retry. */
}

static int
usb_output(struct etherif *e, struct etheraddr *dst,
    struct etheraddr *src, u_short type, struct mbuf *m)
{
    struct ifnet *ifp = eiftoifp(e);
    struct ifqueue *q = &ifp->if_snd;
    struct mbuf *h;
    unsigned char *frame;
    int s;

    if (!running || (unsigned)m_length(m) > MAXFRAME - HDR) {
        m_freem(m);
        return running ? EMSGSIZE : ENETDOWN;
    }
    /* ether_output's addresses are only valid for this call. */
    if (m_hasroom(m, HDR)) {
        m->m_off -= HDR;
        m->m_len += HDR;
    } else {
        h = m_get(M_DONTWAIT, MT_HEADER);
        if (!h) {
            m_freem(m);
            return ENOBUFS;
        }
        h->m_len = HDR;
        h->m_next = m;
        m = h;
    }
    frame = mtod(m, unsigned char *);
    bcopy(dst->ea_vec, frame, 6);
    bcopy(src->ea_vec, frame + 6, 6);
    bcopy(&type, frame + 12, 2);
    IFQ_LOCK(q, s);
    if (IF_QFULL(q)) {
        IF_DROP(q);
        IFQ_UNLOCK(q, s);
        m_freem(m);
        return ENOBUFS;
    }
    IF_ENQUEUE_NOLOCK(q, m);
    IFQ_UNLOCK(q, s);
    if (!busy) usb_start(ifp);
    return 0;
}

static int
usb_ioctl(struct etherif *e, int cmd, void *arg)
{
    if (cmd == SIOCADDMULTI || cmd == SIOCDELMULTI) {
        ((struct mfreq *)arg)->mfr_value = 0;
        return 0;
    }
    return EINVAL;
}

static struct etherifops ops = {
    usb_init, usb_reset, usb_watchdog, usb_output, usb_ioctl
};

void
usbnattach(int unit)
{
    if (n64_usb_active || host_online) {
        IFQ_INITLOCK(&rxq);
        rxq.ifq_maxlen = 8;
        eiftoifp(&net)->if_snd.ifq_maxlen = TXQLEN;
        ether_attach(&net, "usbn", unit, (caddr_t)&net, &ops, &mac, 0, 0);
        add_to_inventory(INV_NETWORK, INV_NET_ETHER, INV_ETHER_USBN, unit, 0);
    }
}

/* usbmode selects exactly one transport. Keep one ifnet for its lifetime.
 * The host worker never sleeps in a USB operation with IFNET locked. */
void
usbn_host_attach(const unsigned char *addr)
{
    struct ifnet *ifp = eiftoifp(&net);
    bcopy(addr, mac.ea_vec, 6);
    if (!rxq.ifq_maxlen) {
        host_online = 1;
        usbnattach(0);
        /* The generic 60 KiB TCP window can fill the whole queue before
         * the USB thread gets a turn. Budget 1 KiB per slot, leaving
         * room for ACKs and control traffic at Ethernet MSS. Apply once
         * so ifconfig sspace/rspace survives a reconnect. */
        ifp->if_sendspace = ifp->if_snd.ifq_maxlen * 1024;
        ifp->if_recvspace = rxq.ifq_maxlen * 1024;
        return;
    }
    IFNET_LOCK(ifp);
    net.eif_addr = mac;
    bcopy(addr, net.eif_arpcom.ac_enaddr, 6);
    host_online = 1;
    IFNET_UNLOCK(ifp);
}

void
usbn_host_detach(void)
{
    struct ifnet *ifp = eiftoifp(&net);
    IFNET_LOCK(ifp);
    ether_stop(&net, ifp->if_flags);
    host_online = 0;
    host_len = 0;
    usbn_tx_done(0, 1);
    if_dropall(&rxq);
    IFNET_UNLOCK(ifp);
}

int
usbn_host_running(void)
{
    return host_online && running;
}

int
usbn_host_pending(void)
{
    return host_len != 0;
}

int
usbn_host_work(void)
{
    unsigned len = host_len;
    if (!len) return 0;
    host_len = 0;
    usbn_tx_done(0, !running || ipnet_send(tx, len));
    usb_start(eiftoifp(&net));
    return host_len != 0;
}

void
usbn_tx_done(int unit, int error)
{
    struct ifnet *ifp = eiftoifp(&net);
    if (!busy) return;
    if (error) {
        ifp->if_oerrors++;
        ifp->if_odrops++;
    }
    ifp->if_timer = 0;
    busy = 0;
}

void
usbn_link_reset(int unit)
{
    usbn_tx_done(unit, 1);
    if (running) usb_flush(eiftoifp(&net));
}

void usbn_input_error(int unit) { eiftoifp(&net)->if_ierrors++; }

/* The controller calls this with interrupts masked by the PI lock.
 * Enumeration can precede usbnattach, when the limit is still zero. */
int
usbn_rx_full(void)
{
    return rxq.ifq_maxlen && IF_QFULL(&rxq);
}

static void
usb_resume(void *arg)
{
    if (usbn_hw_rx_resume() == EBUSY)
        timeout(usb_resume, 0, 1);
}

/* Detach one bounded batch. New arrivals schedule the next callout.
 * The USB interrupt must release PI before we take the interface mutex. */
static void
usb_receive(void *arg)
{
    struct ifnet *ifp = eiftoifp(&net);
    struct mbuf *m, *next;
    int resume, s;

    IFQ_LOCK(&rxq, s);
    resume = IF_QFULL(&rxq);
    m = rxq.ifq_head;
    rxq.ifq_head = rxq.ifq_tail = 0;
    rxq.ifq_len = 0;
    IFQ_UNLOCK(&rxq, s);
    if (resume && n64_usb_active) usb_resume(0);
    IFNET_LOCK(ifp);
    for (; m; m = next) {
        next = m->m_act;
        m->m_act = 0;
        if (running) {
            ifp->if_ipackets++;
            ether_input(&net, 0, m);
        } else {
            m_freem(m);
            ifp->if_ierrors++;
        }
    }
    IFNET_UNLOCK(ifp);
}

void
usbn_input(int unit, const unsigned char *frame, unsigned len)
{
    struct mbuf *m;
    struct etherbufhead *h;
    int first, s;

    if (!running) return;
    if (len < HDR || len > MAXFRAME) {
        usbn_input_error(unit);
        return;
    }
    m = m_vget(M_DONTWAIT, sizeof(*h) + len - HDR, MT_DATA);
    if (!m) {
        usbn_input_error(unit);
        return;
    }
    h = mtod(m, struct etherbufhead *);
    bzero(h, sizeof(*h));
    IF_INITHEADER(h, eiftoifp(&net), sizeof(*h));
    bcopy(frame, &h->ebh_ether, len);

    IFQ_LOCK(&rxq, s);
    if (IF_QFULL(&rxq)) {
        IF_DROP(&rxq);
        IFQ_UNLOCK(&rxq, s);
        m_freem(m);
        usbn_input_error(unit);
        return;
    }
    first = rxq.ifq_len == 0;
    IF_ENQUEUE_NOLOCK(&rxq, m);
    IFQ_UNLOCK(&rxq, s);
    if (first) timeout(usb_receive, 0, 1);
}
