/* Exercise the IP64 transmit path with a non-recursive PI bus and an
 * asynchronous controller. The ares tests use the real IRIX mbufs. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include "cart.h"

struct mbuf {
    struct mbuf *m_next, *m_act;
    int m_off, m_len;
    unsigned char bytes[1536];
};
struct ifqueue {
    struct mbuf *ifq_head, *ifq_tail;
    int ifq_maxlen, ifq_len, ifq_drops, locked;
};
struct ifnet {
    struct ifqueue if_snd;
    unsigned if_sendspace, if_recvspace;
    int if_timer, if_oerrors, if_odrops, if_ipackets, if_ierrors, if_flags;
};
struct etheraddr { unsigned char ea_vec[6]; };
struct etherif {
    struct ifnet interface;
    struct etheraddr eif_addr;
    struct { unsigned char ac_enaddr[6]; } eif_arpcom;
};
#define eiftoifp(e) (&(e)->interface)
#define mtod(m,t) ((t)((m)->bytes + (m)->m_off))
#define m_hasroom(m,n) ((m)->m_off >= (n))
#define IFQ_LOCK(q,s) do { assert(!(q)->locked); (s) = (q)->locked = 1; } while (0)
#define IFQ_UNLOCK(q,s) do { assert((s) && (q)->locked); (q)->locked = 0; } while (0)
#define IF_QFULL(q) ((q)->ifq_len >= (q)->ifq_maxlen)
#define IF_DROP(q) (++(q)->ifq_drops)
#define IF_ENQUEUE_NOLOCK(q,m) enqueue(q,m)
#define IF_DEQUEUE_NOLOCK(q,m) ((m) = dequeue(q))

static int allocated, no_header;
static struct mbuf *packet(int room, int len, int byte)
{
    struct mbuf *m = calloc(1, sizeof(*m));
    assert(m && room + len <= (int)sizeof(m->bytes));
    ++allocated;
    m->m_off = room;
    m->m_len = len;
    memset(mtod(m, void *), byte, len);
    return m;
}
#define m_get(wait,type) (no_header ? NULL : packet(0,0,0))
static int m_length(struct mbuf *m)
{
    int len = 0;
    for (; m; m = m->m_next) len += m->m_len;
    return len;
}
static void m_freem(struct mbuf *m)
{
    while (m) {
        struct mbuf *next = m->m_next;
        assert(!m->m_act && allocated > 0);
        --allocated;
        free(m);
        m = next;
    }
}
static void enqueue(struct ifqueue *q, struct mbuf *m)
{
    assert(q->locked && !IF_QFULL(q));
    if (q->ifq_tail) q->ifq_tail->m_act = m;
    else q->ifq_head = m;
    q->ifq_tail = m;
    ++q->ifq_len;
}
static struct mbuf *dequeue(struct ifqueue *q)
{
    struct mbuf *m = q->ifq_head;
    assert(q->locked && m);
    if (!(q->ifq_head = m->m_act)) q->ifq_tail = NULL;
    m->m_act = NULL;
    --q->ifq_len;
    return m;
}
static int if_dropall(struct ifqueue *q)
{
    int s, count = q->ifq_len;
    IFQ_LOCK(q,s);
    while (q->ifq_head) {
        m_freem(dequeue(q));
        IF_DROP(q);
    }
    IFQ_UNLOCK(q,s);
    return count;
}

/* Emulate the single outstanding IRIX receive callout. */
static void (*pending)(void *);
static int received, locked, resumed;
static void deliver(struct mbuf *m)
{
    assert(locked && !m->m_act && m->m_len == 60);
    assert(*mtod(m, unsigned char *) == ++received);
    m_freem(m);
}
struct etherbufhead { unsigned char ebh_ether[14]; };
struct mfreq { int mfr_value; };
struct etherifops {
    int (*init)(struct etherif *, int);
    void (*reset)(struct etherif *);
    void (*watchdog)(struct ifnet *);
    int (*output)(struct etherif *, struct etheraddr *, struct etheraddr *, u_short, struct mbuf *);
    int (*ioctl)(struct etherif *, int, void *);
};
#define SIOCADDMULTI 1
#define SIOCDELMULTI 2
#define IFQ_INITLOCK(q) ((void)0)
#define IFNET_LOCK(q) do { assert((q) && !locked); locked = 1; } while (0)
#define IFNET_UNLOCK(q) do { assert(locked); locked = 0; } while (0)
#define IF_INITHEADER(h,i,s) ((void)0)
#define ether_attach(e,name,u,p,op,a,c,s) assert((op)->output == usb_output)
#define ether_stop(e,f) usb_reset(e)
#define add_to_inventory(a,b,c,d,e) ((void)0)
#define m_vget(w,s,t) packet(0,s,0)
#define ether_input(e,f,m) deliver(m)
#define timeout(fn,arg,t) do { assert(!pending && (t) == 1); pending = fn; } while (0)
#define USBN_TEST
#include "../ip64/usbn.c"

static const unsigned char *active;
static int pi, offline, complete, reset;
static unsigned size;
static int wakeups, transmitted, fail_frame;
void ipum_wake(void) { ++wakeups; }
int ipnet_send(unsigned char *data, unsigned len)
{
    assert(!locked && !pi && busy && len == 60 && data[0] == ++transmitted);
    return transmitted == fail_frame;
}
int usbn_hw_rx_resume(void)
{
    assert(!locked && !rxq.locked && !usbn_rx_full());
    if (pi) return EBUSY;
    ++resumed;
    return 0;
}
static void callout(void)
{
    void (*fn)(void *) = pending;
    pending = NULL;
    assert(fn);
    fn(NULL);
}
int usbn_hw_init(int unit, unsigned char *addr) { return 1; }
int usbn_hw_send(int unit, const unsigned char *data, unsigned len)
{
    assert(!pi && !active && !unit);
    if (offline) return EBUSY;
    active = data;
    size = len;
    return 0;
}
void usbn_hw_poll(void)
{
    pi = 1;
    if (reset) {
        reset = 0;
        active = NULL;
        usbn_link_reset(0);
    } else if (complete) {
        assert(active);
        active = NULL;
        usbn_tx_done(0, complete < 0);
        complete = 0;
    }
    pi = 0;
}

static int send_frame(int i, int len)
{
    struct etheraddr dst = {{i}}, src = {{i+1}};
    struct mbuf *m = packet(i % 2 ? HDR : 0, 1, i);
    m->m_next = packet(0, len-1, i+2);
    return usb_output(&net, &dst, &src, 0x0800, m);
}
static void finish(int i, int len, int result)
{
    u_short type = 0x0800;
    assert(active && busy && size == (unsigned)(len < 46 ? 60 : len + HDR));
    assert(active[0] == i && active[6] == i+1 && !memcmp(active+12, &type, 2));
    assert(active[HDR] == i);
    for (unsigned j = HDR+1; j < size; j++)
        assert(active[j] == (j < (unsigned)len + HDR ? i+2 : 0));
    complete = result;
    usbn_poll();
}
int main(void)
{
    struct ifnet *ifp = eiftoifp(&net);
    struct ifqueue *q = &ifp->if_snd;
    assert(!usbn_rx_full());
    usbn_link_reset(0);
    n64_usb_start();
    usbnattach(0);
    assert(send_frame(1, 40) == ENETDOWN);
    assert(!usb_init(&net, 0));
    assert(send_frame(1, 1501) == EMSGSIZE);
    no_header = 1;
    assert(send_frame(2, 40) == ENOBUFS && !allocated);
    no_header = 0;
    for (int i = 0; i <= TXQLEN; ++i) assert(!send_frame(i, i ? 20 : 1500));
    assert(send_frame(22, 20) == ENOBUFS && q->ifq_drops == 1);
    assert(q->ifq_len == TXQLEN && !ifp->if_oerrors);
    for (int i = 0; i <= TXQLEN; ++i) finish(i, i ? 20 : 1500, i == 2 ? -1 : 1);
    assert(!busy && !allocated && !ifp->if_timer && ifp->if_oerrors == 1);
    offline = 1;
    assert(!send_frame(3, 60) && !active && ifp->if_timer);
    offline = 0;
    usbn_poll();
    assert(!send_frame(4, 300));
    usb_reset(&net);
    assert(!allocated && busy && !q->ifq_len);
    assert(!usb_init(&net, 0) && !send_frame(5, 400));
    finish(3, 60, 1);
    assert(!send_frame(6, 60));
    reset = 1;
    usbn_poll();
    assert(!active && !busy && !allocated && !ifp->if_timer);
    offline = 1;
    assert(!send_frame(7, 90));
    usb_watchdog(ifp);
    assert(!allocated && !q->ifq_len && !ifp->if_timer);
    assert(ifp->if_odrops == 5 && ifp->if_oerrors == 5);
    for (int i = 1; i <= 17; ++i) {
        unsigned char data[60] = {i};
        assert(!usbn_rx_full());
        usbn_input(0, data, sizeof(data));
        if (i % 8 == 0) {
            assert(usbn_rx_full());
            pi = i == 8;
            callout();
            if (pi) {
                assert(!resumed);
                pi = 0;
                callout();
            }
            assert(resumed == i / 8 && !pending && received == i);
        }
    }
    callout();
    assert(!pending && received == 17 && !allocated && resumed == 2);
    assert(ifp->if_ipackets == 17 && !ifp->if_ierrors && !rxq.ifq_drops);
    puts("PASS usbn0 RX batches, full queue, PI retry and ordered delivery");
    puts("PASS usbn0 TX order, padding, backpressure, PI ownership, retry, down and USB reset");
    assert(!ifp->if_sendspace && !ifp->if_recvspace);
    n64_usb_active = 0;
    rxq.ifq_maxlen = 0; /* First host attach, as on a host-mode boot. */
    unsigned char addr[6] = {2,1,2,3,4,5};
    usbn_host_attach(addr);
    assert(ifp->if_sendspace == TXQLEN * 1024 && ifp->if_recvspace == 8192);
    ifp->if_sendspace = 4096;
    assert(!usb_init(&net, 0) && usbn_host_running());
    assert(!send_frame(1, 20) && !send_frame(2, 20) && wakeups == 1);
    assert(usbn_host_pending());
    assert(usbn_host_work() && !usbn_host_work() && transmitted == 2);
    assert(!usbn_host_pending());
    assert(!send_frame(3, 20) && !send_frame(4, 20));
    usbn_host_detach();
    assert(!usbn_host_running() && !busy && !allocated && !usbn_host_work());
    assert(usb_init(&net, 0) == ENODEV);
    addr[5]++;
    usbn_host_attach(addr);
    assert(ifp->if_sendspace == 4096);
    assert(!memcmp(addr, net.eif_arpcom.ac_enaddr, 6) && !usb_init(&net, 0));
    puts("PASS usbn0 host worker, detach during TX and reattach with a new MAC");
    int errors = ifp->if_oerrors, drops = q->ifq_drops;
    transmitted = 0;
    fail_frame = 3;
    for (int i = 1; i <= TXQLEN + 1; ++i) assert(!send_frame(i, 20));
    assert(send_frame(99, 20) == ENOBUFS && q->ifq_drops == drops + 1);
    while (usbn_host_pending()) usbn_host_work();
    assert(transmitted == TXQLEN + 1 && !busy && !allocated && !q->ifq_len);
    assert(ifp->if_oerrors == errors + 1 && q->ifq_drops == drops + 1);
    puts("PASS usbn0 host burst, independent queue drops and transfer errors");
}
