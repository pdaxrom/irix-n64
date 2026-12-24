/* IRIX Ethernet upper half. The ReBSD ECM controller retains the TX frame
 * until completion and delivers RX packets while it owns the PI bus. */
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

#define MAXFRAME 1514
#define HDR 14
static struct etherif net;
static struct etheraddr mac;
static unsigned char tx[MAXFRAME];
static volatile int busy, running;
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
    if (!n64_usb_active) return ENODEV;
    running = 1;
    return 0;
}

static void usb_reset(struct etherif *e) { running = 0; }
static void usb_watchdog(struct ifnet *ifp) { usbn_hw_poll(); }

static int
usb_output(struct etherif *e, struct etheraddr *dst,
    struct etheraddr *src, u_short type, struct mbuf *m)
{
    int error = EBUSY;
    unsigned len = HDR;
    struct mbuf *p;

    if (!busy && running) {
        bcopy(dst->ea_vec, tx, 6);
        bcopy(src->ea_vec, tx + 6, 6);
        bcopy(&type, tx + 12, 2);
        for (p = m; p; p = p->m_next) {
            if ((unsigned)p->m_len > sizeof(tx) - len) {
                m_freem(m);
                return EMSGSIZE;
            }
            bcopy(mtod(p, caddr_t), tx + len, p->m_len);
            len += p->m_len;
        }
        while (len < 60) tx[len++] = 0;
        busy = 1;
        error = usbn_hw_send(0, tx, len);
        if (error) busy = 0;
    }
    m_freem(m);
    return error;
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
    if (n64_usb_active) {
        IFQ_INITLOCK(&rxq);
        rxq.ifq_maxlen = 8;
        ether_attach(&net, "usbn", unit, (caddr_t)&net, &ops, &mac, 0, 0);
        add_to_inventory(INV_NETWORK, INV_NET_ETHER, INV_ETHER_USBN, unit, 0);
    }
}

void usbn_link_reset(int unit) { busy = 0; }
void usbn_tx_done(int unit, int error)
{
    if (error) eiftoifp(&net)->if_oerrors++;
    busy = 0;
}
void usbn_input_error(int unit) { eiftoifp(&net)->if_ierrors++; }

/* Detach one bounded batch. New arrivals schedule the next callout.
 * The USB interrupt must release PI before we take the interface mutex. */
static void
usb_receive(void *arg)
{
    struct ifnet *ifp = eiftoifp(&net);
    struct mbuf *m, *next;
    int s;

    IFQ_LOCK(&rxq, s);
    m = rxq.ifq_head;
    rxq.ifq_head = rxq.ifq_tail = 0;
    rxq.ifq_len = 0;
    IFQ_UNLOCK(&rxq, s);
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
