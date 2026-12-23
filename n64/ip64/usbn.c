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

#define MAXFRAME 1514
#define HDR 14
static struct etherif net;
static struct etheraddr mac;
static unsigned char tx[MAXFRAME];
static volatile int busy, running;
int n64_usb_active;
static unsigned char rx[MAXFRAME];
static volatile unsigned pending;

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
    if (n64_usb_active)
        ether_attach(&net, "usbn", unit, (caddr_t)&net, &ops, &mac, 0, 0);
}

void usbn_link_reset(int unit) { busy = 0; }
void usbn_tx_done(int unit, int error)
{
    if (error) eiftoifp(&net)->if_oerrors++;
    busy = 0;
}
void usbn_input_error(int unit) { eiftoifp(&net)->if_ierrors++; }

/* Deliver after the USB IRQ has released PI and the stack can take a lock. */
static void
usb_receive(void *arg)
{
    struct ifnet *ifp = eiftoifp(&net);
    unsigned len = sizeof(struct etherbufhead) + pending - HDR;
    struct mbuf *m = m_vget(M_DONTWAIT, len, MT_DATA);
    struct etherbufhead *h;
    IFNET_LOCK(ifp);
    if (m && running) {
        h = mtod(m, struct etherbufhead *);
        bzero(h, sizeof(*h));
        IF_INITHEADER(h, ifp, sizeof(*h));
        bcopy(rx, &h->ebh_ether, pending);
        m->m_len = len;
        ifp->if_ipackets++;
        ether_input(&net, 0, m);
    } else {
        if (m) m_freem(m);
        ifp->if_ierrors++;
    }
    pending = 0;
    IFNET_UNLOCK(ifp);
}

void
usbn_input(int unit, const unsigned char *frame, unsigned len)
{
    if (!running) return;
    if (pending || len < HDR || len > MAXFRAME) {
        usbn_input_error(unit);
        return;
    }
    bcopy(frame, rx, len);
    pending = len;
    timeout(usb_receive, 0, 1);
}
