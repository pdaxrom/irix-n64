/* Dock RMII, legacy slots, HXR1 descriptor FIFO and optional DDR receive DMA. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sema.h>
#include <sys/hashing.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/mbuf.h>
#include <sys/socket.h>
#include <ksys/xthread.h>
#include <net/if.h>
#include <net/soioctl.h>
#include <netinet/in.h>
#include "bsd/misc/ether.h"
#include <sys/invent.h>
#include "hx.h"
extern unsigned ip63_irq_mask;
extern int netthread_pri;
extern struct hx_stats hx_stats;
#define MAC ((volatile unsigned *)0xb0070000)
#define TICKS (*(volatile unsigned *)0xb000000c)
#define MAC_RUN 1u
#define IRQ_ENABLE 2u
#define SPEED_10 4u
#define PHY_RUN 8u
#define FOUR_SLOTS 16u
#define RX_READY (0xc3u | RING_READY)
#define TX_DONE 4u
#define RX_FULL 8u
#define TX_BUSY 16u
#define BAD_FRAME 32u
#define RX_EVENTS (RX_READY | RX_FULL | BAD_FRAME)
#define RESTART_AN 0x1200
static struct etherif net;
static struct hx_net_diag diag;
static struct etheraddr station = {{HX_MAC}};
static thd_int_t rx_thread;
static struct ifqueue rxq;
static unsigned phy, up, restart;
static unsigned slots, next_rx, phy_control;
static void drain_rx(unsigned status, struct ifnet *ifp);
static void collect(struct ifnet *ifp, unsigned status);
static void te_intrd(void *, void *);
#define HXR1 0x48585231u
#define HXD1 0x48584431u
#define DMA_BYTES 131072u
#define DMA_BLOCKED (1u<<23)
#define DMA_ACTIVE (1u<<22)
#define DMA_FAULT (1u<<21)
#define DMA_BUSY (15u<<16)
#define DMA_RETURN 1u
#define DMA_MASK 2u
#define DMA_UNMASK 4u
#define DMA_CLEAR 8u
#ifndef HX_RX_BUDGET
#define HX_RX_BUDGET 8
#endif
#if HX_RX_BUDGET < 1 || HX_RX_BUDGET > 64
#error Invalid RX DMA batch size
#endif
extern void *hx_dma(unsigned, unsigned);
extern void flush_cache(void), __synchronize(void);
static volatile unsigned *dma_area;
static struct hx_net_dma dma_diag;
static unsigned dma_depth(unsigned status)
{
    return (status - (status >> 8)) & 127;
}
static void dma_start(void)
{
#ifndef HX_FORCE_PIO
    volatile unsigned *area;
    unsigned pa;
    /* This read is only legal after positive HXR1 detection. */
    if (MAC[3] != HXD1)
        return;
    /* Reserved for the lifetime of te0, including down/up and bridge faults. */
#ifdef HX_NO_DMA_MEMORY
    area = 0; /* Private test kernel, simulate failure of contiguous allocation. */
#else
    area = hx_dma(DMA_BYTES, DMA_BYTES);
#endif
    if (!area)
        return;
    pa = (unsigned)area & 0x1fffffff;
    flush_cache();
    MAC[22] = pa;
    if (MAC[22] != pa)
        return;
    __synchronize();
    MAC[23] = 1;
    if ((MAC[23] & DMA_ACTIVE) != 0) {
        dma_area = area;
        dma_diag.active = 1;
        dma_diag.budget = HX_RX_BUDGET;
        printf("te0: RX DMA 64 x 2048\n");
    }
#endif
}
int hx_net_dma_snapshot(struct hx_net_dma *out)
{
    struct ifnet *ifp = eiftoifp(&net);
    if (!(ip63_irq_mask & 0x4000))
        return ENXIO;
    IFNET_LOCK(ifp);
    *out = dma_diag;
    if (dma_area) {
        out->status = MAC[23];
        out->published = out->returned + dma_depth(out->status);
    }
    IFNET_UNLOCK(ifp);
    return 0;
}
#define RING_ENABLE 32u
#define RING_READY 256u
#define POOL_SIZE 16
#define TX_SIZE 8
static struct hx_net_ring ring_info;
static unsigned ring, laf[2], filter_flags;
static struct mbuf *reserve[POOL_SIZE];
static volatile unsigned stocked;
static struct {
    unsigned len;
    unsigned char bytes[1516];
} txq[TX_SIZE];
static unsigned tx_head;
static volatile unsigned tx_count;

/* The totals in HXR1 wrap modulo 2^32. Sample even on a quiet link:
 * hardware-filtered frames need no interrupt. Count a miss once even
 * when several losses occurred while the sticky flag was already set. */
static void account(struct ifnet *ifp)
{
    unsigned n, diff;
    n = MAC[16];
    diff = n - ring_info.missed;
    ring_info.missed = n;
    hx_stats.rx_full += diff;
    hx_stats.drops += diff;
    ifp->if_iqdrops += diff;
    n = MAC[18];
    diff = n - ring_info.bad;
    ring_info.bad = n;
    hx_stats.bad_fcs += diff;
    hx_stats.drops += diff;
    ifp->if_ierrors += diff;
    n = MAC[19];
    diff = n - ring_info.filtered;
    ring_info.filtered = n;
    hx_stats.filtered += diff;
    hx_stats.drops += diff;
}
void hx_net_account(void)
{
    if (ring && (ip63_irq_mask & 0x4000)) {
        int s = spl7();
        account(eiftoifp(&net));
        splx(s);
    }
}
int hx_net_ring_snapshot(struct hx_net_ring *out)
{
    struct ifnet *ifp = eiftoifp(&net);
    int s;
    if (!(ip63_irq_mask & 0x4000))
        return ENXIO;
    IFNET_LOCK(ifp);
    s = spl7();
    if (ring) {
        account(ifp);
        ring_info.accepted = MAC[15];
        ring_info.no_desc = MAC[17];
        ring_info.peak = MAC[20];
        ring_info.max_age256 = MAC[21];
        ring_info.ready = MAC[9] >> 24;
    }
    ring_info.active = ring;
    ring_info.pool = stocked;
    ring_info.tx_depth = tx_count;
    *out = ring_info;
    splx(s);
    IFNET_UNLOCK(ifp);
    return 0;
}

/* As in ef_fill, prepare receive headers outside the interrupt handler.
 * IFNET_LOCK serializes producers, only IP6 can take a buffer meanwhile. */
static struct mbuf *new_rx(unsigned payload)
{
    struct etherbufhead *h;
    struct mbuf *m = m_vget(M_DONTWAIT, sizeof(*h) + payload, MT_DATA);
    if (m) {
        h = mtod(m, struct etherbufhead *);
        bzero(h, sizeof(*h));
        IF_INITHEADER(h, eiftoifp(&net), sizeof(*h));
    }
    return m;
}
static void refill(void)
{
    while (stocked < POOL_SIZE) {
        int s;
        struct mbuf *m = new_rx(1500);
        if (!m)
            break;
        s = spl7();
        reserve[stocked++] = m;
        splx(s);
    }
}
static unsigned pack(const unsigned char *a)
{
    return a[0] | (a[1]<<8) | (a[2]<<16) | ((unsigned)a[3]<<24);
}
/* Same mapping as IRIX if_ef.c ef_lafhash. mfhasvalue keeps colliding
 * entries live until the last membership has gone away. */
static unsigned lafhash(const unsigned char *a)
{
    unsigned crc = ~0u, result = 0;
    int i, b;
    for (i = 0; i < 6; ++i) {
        crc ^= a[i];
        for (b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    for (i = 0; i < 6; ++i, crc >>= 1)
        result = (result << 1) | (crc & 1);
    return result;
}
static int filter_idle(void)
{
    unsigned start = TICKS;
    while (MAC[14] & 2)
        if (TICKS - start > 480000)
            return EIO;
    return 0;
}
static int set_filter(unsigned flags)
{
    unsigned char *a = net.eif_arpcom.ac_enaddr;
    if (ring) {
        if (filter_idle())
            return EIO;
        MAC[10] = pack(a);
        MAC[11] = a[4] | (a[5]<<8);
        MAC[12] = (flags & IFF_ALLMULTI) ? ~0u : laf[0];
        MAC[13] = (flags & IFF_ALLMULTI) ? ~0u : laf[1];
        MAC[14] = (flags & IFF_PROMISC) || RAWIF_SNOOPING(&net.eif_rawif) ? 0 : 1;
        if (filter_idle())
            return EIO;
    }
    filter_flags = flags;
    return 0;
}
static void wake_worker(void)
{
    if (valusema(&rx_thread.thd_isync) < 1)
        vsema(&rx_thread.thd_isync);
}
static void cancel_tx(struct ifnet *ifp)
{
    ring_info.tx_cancel += tx_count;
    ifp->if_odrops += tx_count;
    tx_count = 0;
    tx_head = 0;
}

int hx_net_snapshot(struct hx_net_diag *out)
{
    struct ifnet *ifp = eiftoifp(&net);
    int s;
    if (!(ip63_irq_mask & 0x4000))
        return ENXIO;
    IFNET_LOCK(ifp);
    s = spl7();
    *out = diag;
    out->control = MAC[1];
    out->status = MAC[2];
    out->next_rx = next_rx;
    out->queued = rxq.ifq_len;
    splx(s);
    IFNET_UNLOCK(ifp);
    return 0;
}
static int mdio(unsigned reg, int v)
{
    unsigned t = TICKS, r;
    MAC[6] = (phy << 21) | (reg << 16) | (v < 0 ? 0x04000000 : v);
    do {
        r = MAC[7];
        if (!(r >> 31))
            return r & 0x40000000 ? -1 : r & 65535;
    } while (TICKS - t < 96000);
    return -1;
}
/* RTL8201F, page 0 registers 13/14. Only advertise modes supported by
 * this RMII MAC. 100BASE-TX EEE is independent of ANAR (register 4). */
static int eee_advertisement(int value)
{
    if (mdio(13, 7) < 0 || mdio(14, 0x3c) < 0 || mdio(13, 0x4007) < 0)
        return -1;
    return mdio(14, value);
}
static unsigned control(void)
{
    return phy_control | (up && hx_stats.speed ?
        MAC_RUN | IRQ_ENABLE | (hx_stats.speed == 10 ? SPEED_10 : 0) : 0);
}
/* Enter with IFNET_LOCK or during final shutdown at spl7 on this UP
 * machine, after stopping the MAC. The IRQ cannot dequeue
 * slots. Drain committed frames and let pending BL8s finish before UP.
 * A failed fence pins the allocation and prevents reuse across a reset. */
static void dma_stop(struct ifnet *ifp)
{
    unsigned start, info, depth;
    if (!dma_area || dma_diag.faults)
        return;
    MAC[24] = DMA_MASK;
    start = TICKS;
    do {
        info = MAC[23];
        depth = dma_depth(info);
        if ((info & (DMA_ACTIVE | DMA_FAULT)) != DMA_ACTIVE || depth > 64)
            break;
        if (depth) {
            MAC[24] = DMA_RETURN;
            ++dma_diag.returned;
            ++dma_diag.cancelled;
            ++hx_stats.drops;
            ++ifp->if_iqdrops;
        } else if (!(info & DMA_BUSY) && !MAC[9] && TICKS - start >= 192) {
            MAC[24] = DMA_UNMASK;
            return;
        }
    } while (TICKS - start < 960000);
    ++dma_diag.faults;
    printf("te0: cannot drain RX DMA, status %x\n", info);
}
/* Leave the allocation pinned even if the DDR fence times out. */
void hx_net_halt(void)
{
    if (!slots)
        return;
    up = 0;
    MAC[1] = phy_control;
    if (dma_area) {
        dma_stop(eiftoifp(&net));
        MAC[24] = DMA_MASK;
        if (!dma_diag.faults)
            MAC[23] = 0;
    }
}
/* IRIX if_slowtimo and eif_init both enter with IFNET_LOCK held. */
static void link_check(struct ifnet *ifp)
{
    int s, c, level;
    unsigned rate = 0, old = hx_stats.speed, status;
    if (!up)
        return;
    diag.bmsr_first = mdio(1, -1);
    s = mdio(1, -1);
    c = mdio(0, -1);
    diag.bmsr = s;
    diag.bmcr = c;
    if (s >= 0 && c >= 0 && (s & 0x24) == 0x24 && (c & 256))
        rate = c & 8192 ? 100 : 10;
    if (dma_diag.faults)
        rate = 0;
    if (rate && stocked < POOL_SIZE)
        refill();
    level = spl7();
    hx_stats.speed = rate;
    if (rate)
        ifp->if_flags |= IFF_RUNNING;
    else
        ifp->if_flags &= ~IFF_RUNNING;
    ifp->if_baudrate.ifs_value = rate * 1000000;
    ifp->if_timer = 1;
    /* Like Ultrix eth_watch, inspect the MAC even without an IRQ. A
     * pending RX slot cannot be recovered just by rereading BMSR. */
    status = MAC[2];
    if (rate && (status & RX_READY))
        ++diag.watch_rx;
    if (rate != old || MAC[1] != control())
        MAC[1] = control();
    if (!rate && old) {
        cancel_tx(ifp);
        if_dropall(&rxq);
    }
    if (ring)
        account(ifp);
    if (rate && tx_count && !(status & TX_BUSY))
        wake_worker();
    if (status & (RX_EVENTS | TX_DONE))
        collect(ifp, status);
    splx(level);
    if (old && !rate)
        dma_stop(ifp);
}
static int te_init(struct etherif *e, int flags)
{
    if (dma_diag.faults)
        return EIO;
    if (!(rx_thread.thd_flags & THD_REG)) {
        rx_thread.thd_flags = THD_REG;
        xthread_setup("te0", netthread_pri, &rx_thread, te_intrd, 0);
    }
    /* ether_stop clears IFF_UP before SIOCSIFADDR. Only a subsequent
     * explicit UP after DOWN should renegotiate, never a DHCP update. */
    if (restart && (flags & IFF_UP)) {
        if (mdio(0, RESTART_AN) < 0)
            return EIO;
        ++diag.restarts;
    }
    if (set_filter(flags))
        return EIO;
    refill();
    restart = 0;
    up = 1;
    link_check(eiftoifp(e));
    return 0;
}
static void te_reset(struct etherif *e)
{
    int s = spl7();
    if (up)
        restart = 1;
    up = 0;
    MAC[1] = phy_control;
    /* The RMII writer retains its next slot across link and interface down/up. */
    if (!dma_area)
        drain_rx(MAC[2], 0);
    cancel_tx(eiftoifp(e));
    MAC[4] = TX_DONE | RX_FULL | BAD_FRAME;
    hx_stats.speed = 0;
    eiftoifp(e)->if_timer = 0;
    splx(s);
    dma_stop(eiftoifp(e));
    while (stocked)
        m_freem(reserve[--stocked]);
    if_dropall(&rxq);
}
/* IFNET_LOCK serializes output and the worker. IP6 only signals TX_DONE.
 * Never poll for wire completion or write a whole TX frame under spl7. */
static void start_tx(void)
{
    unsigned n, i;
    unsigned char *b;
    if (!tx_count || !up || !hx_stats.speed || (MAC[2] & TX_BUSY))
        return;
    b = txq[tx_head].bytes;
    n = txq[tx_head].len;
    for (i = 0; i < n; i += 4)
        MAC[2048 + i / 4] = pack(b + i);
    MAC[3] = n;
    ++hx_stats.tx;
    tx_head = (tx_head + 1) % TX_SIZE;
    --tx_count;
}
static int te_output(struct etherif *e, struct etheraddr *dst, struct etheraddr *src, u_short type,
                     struct mbuf *m)
{
    unsigned n = 14, i, tail;
    struct mbuf *p;
    unsigned char *b;
    int error = 0;
    if (!up || !hx_stats.speed)
        error = ENETDOWN;
    else if ((unsigned)m_length(m) > 1500)
        error = EMSGSIZE;
    else if (tx_count == TX_SIZE) {
        ++ring_info.tx_full;
        error = ENOBUFS;
    } else {
        tail = (tx_head + tx_count) % TX_SIZE;
        b = txq[tail].bytes;
        bcopy(dst->ea_vec, b, 6);
        bcopy(src->ea_vec, b + 6, 6);
        bcopy(&type, b + 12, 2);
        for (p = m; p; p = p->m_next) {
            bcopy(mtod(p, caddr_t), b + n, p->m_len);
            n += p->m_len;
        }
        for (i = n; i & 3; ++i)
            b[i] = 0;
        /* MAC pads short frames. Publish only after the last store. */
        txq[tail].len = n;
        ++tx_count;
        if (tx_count > ring_info.tx_peak)
            ring_info.tx_peak = tx_count;
        start_tx();
    }
    m_freem(m);
    return error;
}
static int te_ioctl(struct etherif *e, int cmd, void *arg)
{
    struct mfreq *req = arg;
    unsigned hash, mask, old, val;
    int level, error;
    if (cmd != SIOCADDMULTI && cmd != SIOCDELMULTI)
        return EINVAL;
    hash = lafhash(req->mfr_key->mk_dhost);
    mask = 1u << (hash & 31);
    old = laf[hash >> 5];
    if (cmd == SIOCADDMULTI) {
        req->mfr_value = hash;
        val = old | mask;
    } else {
        if (req->mfr_value != hash)
            return EINVAL;
        if (mfhasvalue(&e->eif_mfilter, hash))
            return 0;
        val = old & ~mask;
    }
    level = spl7();
    laf[hash >> 5] = val;
    splx(level);
    error = up ? set_filter(filter_flags) : 0;
    if (error) {
        level = spl7();
        laf[hash >> 5] = old;
        splx(level);
    }
    return error;
}
static struct etherifops ops = {te_init, te_reset, link_check, te_output, te_ioctl};
static int wanted(unsigned first, unsigned second)
{
    unsigned char *addr = net.eif_arpcom.ac_enaddr;
    unsigned char a[6];
    unsigned hash;
    if ((filter_flags & IFF_PROMISC) || RAWIF_SNOOPING(&net.eif_rawif))
        return 1;
    if (!(first & 1))
        return first == pack(addr) && (second & 65535) == (unsigned)(addr[4] | (addr[5] << 8));
    if ((filter_flags & IFF_ALLMULTI) || (first == ~0u && (second & 65535) == 65535))
        return 1;
    a[0] = first;
    a[1] = first >> 8;
    a[2] = first >> 16;
    a[3] = first >> 24;
    a[4] = second;
    a[5] = second >> 8;
    hash = lafhash(a);
    return (laf[hash >> 5] >> (hash & 31)) & 1;
}
static struct mbuf *rx_buffer(unsigned n, struct ifnet *ifp)
{
    struct mbuf *m;
    if (n < 60 || n > 1514) {
        ++diag.bad_length;
        ++hx_stats.drops;
        ++ifp->if_ierrors;
        return 0;
    }
    if (IF_QFULL(&rxq)) {
        IF_DROP(&rxq);
        ++diag.queue_full;
        ++hx_stats.drops;
        ++ifp->if_iqdrops;
        return 0;
    }
#ifdef HX_RX_ALLOC_TEST
    /* The simulator injects a 91-byte frame while te0 is active. */
    if (n == 91) {
        ++diag.no_mbuf;
        ++hx_stats.drops;
        ++ifp->if_iqdrops;
        return 0;
    }
#endif
    if (stocked) {
        m = reserve[--stocked];
        m->m_len = sizeof(struct etherbufhead) + n - 14;
    } else {
        ++ring_info.pool_empty;
        m = new_rx(n - 14);
        if (!m) {
            ++diag.no_mbuf;
            ++hx_stats.drops;
            ++ifp->if_iqdrops;
        }
    }
    return m;
}
/* HXR1 maps 2048 contiguous words in wire order. A zero halfword
 * precedes the Ethernet header, so the payload starts on a word. */
static struct mbuf *copy_ring(unsigned desc, struct ifnet *ifp)
{
    volatile unsigned *src = MAC + 4096;
    unsigned off = (desc >> 11) & 2047, n = desc & 2047;
    struct mbuf *m = rx_buffer(n, ifp);
    unsigned *dst, i, w, k;
    unsigned char *p;
    if (!m)
        return 0;
    p = (unsigned char *)&mtod(m, struct etherbufhead *)->ebh_ether;
    *(unsigned short *)p = src[off];
    dst = (unsigned *)(p + 2);
    n -= 2;
    off = (off + 1) & 2047;
    while (n >= 4) {
        k = n / 4;
        if (k > 2048 - off)
            k = 2048 - off;
        for (i = 0; i < k; ++i)
            *dst++ = src[off + i];
        n -= k * 4;
        off = (off + k) & 2047;
    }
    if (n) {
        w = src[off];
        p = (unsigned char *)dst;
        for (i = 0; i < n; ++i, w <<= 8)
            p[i] = w >> 24;
    }
    return m;
}
static struct mbuf *copy_rx(unsigned slot, struct ifnet *ifp)
{
    unsigned n = (MAC[slot < 2 ? 5 : 8] >> ((slot & 1) * 16)) & 2047;
    volatile unsigned *buf = MAC + (slot < 2 ? 1024 : 3072) + (slot & 1) * 512;
    unsigned i, w, first = buf[0], second = buf[1], prev;
    unsigned char *p;
    struct mbuf *m;
    if (!wanted(first, second)) {
        ++hx_stats.filtered;
        ++hx_stats.drops;
        return 0;
    }
    m = rx_buffer(n, ifp);
    if (!m)
        return 0;
    p = (unsigned char *)&mtod(m, struct etherbufhead *)->ebh_ether;
    /* Corresponding LE Ultrix shift, with byte pairs swapped for O32 BE. */
#define SW16PAIR(x) ((((x) & 0x00ff00ffU) << 8) | (((x) >> 8) & 0x00ff00ffU))
    prev = SW16PAIR(first);
    *(unsigned short *)p = prev;
    w = SW16PAIR(second);
    *(unsigned *)(p + 2) = (prev & 0xffff0000U) | (w & 65535);
    prev = w;
    for (i = 8; i + 4 <= n; i += 4) {
        unsigned raw = buf[i / 4];
        w = SW16PAIR(raw);
        *(unsigned *)(p + i - 2) = (prev & 0xffff0000U) | (w & 65535);
        prev = w;
    }
    *(unsigned short *)(p + i - 2) = prev >> 16;
#undef SW16PAIR
    if (i < n) {
        w = buf[i / 4];
        do {
            p[i++] = w;
            w >>= 8;
        } while (i < n);
    }
    return m;
}
/* Consume one snapshot in producer order. ACK only after copying, but
 * before entering the protocol stack, as in Ultrix hexy_eth_intr. */
static void drain_rx(unsigned status, struct ifnet *ifp)
{
    unsigned n, desc = 0, limit = slots;
    /* A partial ring is one contiguous run. If a MAC reset moved the
     * producer, a missing head with other slots owned would leave the
     * level IRQ asserted forever. Locate the run, never ACK a hole. */
    unsigned ready = ((status & 3) | ((status >> 4) & 12)) & ((1u << slots) - 1);
    if (ring) {
        if (!(status & RING_READY))
            return;
        desc = MAC[9];
        limit = desc >> 24;
        /* Bound time with CPU interrupts masked, even for full MTU frames.
         * The level IRQ stays asserted if there are more descriptors. */
        if (ifp && limit > 4)
            limit = 4;
    } else if (ready && !(ready & (1u << next_rx))) {
        ++diag.resync;
        while (!(ready & (1u << next_rx)))
            next_rx = (next_rx + 1) & (slots - 1);
    }
    for (n = 0; n < limit; n++) {
        struct mbuf *m;
        if (ring) {
            if (n)
                desc = MAC[9];
            if (!(desc >> 24))
                break;
            m = ifp ? copy_ring(desc, ifp) : 0;
            MAC[4] = RING_READY;
            next_rx = (next_rx + 1) & 31;
        } else {
            unsigned bit = 1u << (next_rx < 2 ? next_rx : next_rx + 4);
            if (!(status & bit))
                break;
            m = ifp ? copy_rx(next_rx, ifp) : 0;
            MAC[4] = bit;
            next_rx = (next_rx + 1) & (slots - 1);
        }
        if (!next_rx && ifp)
            ++hx_stats.rx_wrap;
        if (m) {
            ++hx_stats.rx;
            ++ifp->if_ipackets;
            IF_ENQUEUE_NOLOCK(&rxq, m);
            if (rxq.ifq_len > diag.highwater)
                diag.highwater = rxq.ifq_len;
        }
    }
}
/* UP only: the IRQ vector masks all interrupts. The watchdog and reset
 * take spl7. Collect at most one generation of each slot per interrupt;
 * the level IRQ remains enabled for frames arriving during the copy. */
static void collect(struct ifnet *ifp, unsigned s)
{
    int empty = !rxq.ifq_len;
    if (ring && (s & (RX_FULL | BAD_FRAME)))
        account(ifp);
    if (!ring && (s & RX_FULL)) {
        ++hx_stats.rx_full;
        ++hx_stats.drops;
        ++ifp->if_iqdrops;
    }
    if (!ring && (s & BAD_FRAME)) {
        ++hx_stats.bad_fcs;
        ++hx_stats.drops;
        ++ifp->if_ierrors;
    }
    if (s & (TX_DONE | RX_FULL | BAD_FRAME))
        MAC[4] = s & (TX_DONE | RX_FULL | BAD_FRAME);
    if (s & RX_READY) {
        if (dma_area) {
            MAC[24] = DMA_MASK;
            ++dma_diag.wakes;
            wake_worker();
        } else
            drain_rx(s, up && hx_stats.speed ? ifp : 0);
    }
    if ((empty && rxq.ifq_len) || ((s & TX_DONE) && tx_count))
        wake_worker();
}
/* KSEG1 only. The 16-bit length shares the first word with the first
 * two destination bytes. Nothing after the indicated frame reaches IP. */
static struct mbuf *dma_copy(unsigned slot, struct ifnet *ifp)
{
    volatile unsigned *src = dma_area + (slot << 9);
    unsigned first = *src++, len = first >> 16, i, w, *dst;
    struct mbuf *m = rx_buffer(len, ifp);
    unsigned char *p;
    if (!m)
        return 0;
    p = (unsigned char *)&mtod(m, struct etherbufhead *)->ebh_ether;
    *(unsigned short *)p = first;
    dst = (unsigned *)(p + 2);
    len -= 2;
    while (len >= 4) {
        *dst++ = *src++;
        len -= 4;
    }
    if (len) {
        w = *src;
        p = (unsigned char *)dst;
        for (i = 0; i < len; i++, w <<= 8)
            p[i] = w >> 24;
    }
    return m;
}
/* The worker alone owns the DDR consumer. No network lock in IP6.
 * Process a bounded group before returning to TX and releasing IFNET_LOCK. */
static int dma_batch(struct ifnet *ifp)
{
    unsigned info = MAC[23], count = dma_depth(info), i, start, elapsed;
    struct mbuf *m;
    if ((info & (DMA_ACTIVE | DMA_FAULT)) != DMA_ACTIVE || count > 64) {
        MAC[24] = DMA_MASK;
        if (!dma_diag.faults) {
            ++dma_diag.faults;
            printf("te0: DMA stopped, status %x\n", info);
        }
        return 0;
    }
    if (info & DMA_BLOCKED) {
        ++dma_diag.blocked;
        MAC[24] = DMA_CLEAR;
    }
    if (count > dma_diag.peak)
        dma_diag.peak = count;
    if (count > HX_RX_BUDGET)
        count = HX_RX_BUDGET;
    if (count) {
        ++dma_diag.batches;
        __synchronize();
        for (i = 0; i < count; i++) {
            start = TICKS;
            m = up && hx_stats.speed ? dma_copy(((info >> 8) + i) & 63, ifp) : 0;
            __synchronize();
            MAC[24] = DMA_RETURN;
            ++dma_diag.returned;
            elapsed = TICKS - start;
            if (elapsed > dma_diag.max_ticks)
                dma_diag.max_ticks = elapsed;
            next_rx = (next_rx + 1) & 31;
            if (!next_rx)
                ++hx_stats.rx_wrap;
            if (m) {
                ++hx_stats.rx;
                ++ifp->if_ipackets;
                ether_input(&net, 0, m);
            } else
                ++dma_diag.cancelled;
        }
        return 1;
    }
    MAC[24] = DMA_UNMASK;
    /* A concurrent edge either appears in this snapshot or leaves a
     * semaphore token. Level-triggered RX remains independent of TX. */
    if (dma_depth(MAC[23])) {
        MAC[24] = DMA_MASK;
        return 1;
    }
    return 0;
}
/* Like netproc in IRIX netisr.c, sleep on an interrupt semaphore.
 * Only this thread calls the stack. Never acquire IFNET_LOCK in the ISR. */
static void te_intrd(void *arg, void *arg2)
{
    struct ifnet *ifp = eiftoifp(&net);
    struct mbuf *m;
    for (;;) {
        IFNET_LOCK(ifp);
        start_tx();
        if (dma_area) {
            int more = dma_batch(ifp);
            if (up && (!more || stocked < POOL_SIZE / 2))
                refill();
            IFNET_UNLOCK(ifp);
            if (!more)
                ipsema(&rx_thread.thd_isync);
            continue;
        }
        IF_DEQUEUE(&rxq, m);
        if (m)
            ether_input(&net, 0, m);
        if (up && (!m || stocked < POOL_SIZE / 2))
            refill();
        IFNET_UNLOCK(ifp);
        if (!m)
            ipsema(&rx_thread.thd_isync);
    }
}
void hx_net_irq(void)
{
    unsigned start = TICKS, elapsed;
    collect(eiftoifp(&net), MAC[2]);
    elapsed = TICKS - start;
    if (elapsed > dma_diag.max_irq)
        dma_diag.max_irq = elapsed;
}
void hx_net(void)
{
    int id, mode;
    if (MAC[0] != 0x54414e45)
        return;
    slots = (MAC[2] & 0x80000000u) ? 4 : 2;
    ring = MAC[4] == HXR1;
    phy_control = PHY_RUN | (ring ? RING_ENABLE : slots == 4 ? FOUR_SLOTS : 0);
    MAC[1] = 0;
    us_delay(10000);
    MAC[1] = phy_control;
    us_delay(150000);
    for (phy = 0; phy < 32; phy++)
        if (mdio(2, -1) == 0x1c && ((id = mdio(3, -1)) & 0xfff0) == 0xc810)
            break;
    if (phy == 32) {
        printf("te0: no PHY\n");
        return;
    }
    mdio(31, 7);
    mode = mdio(16, -1);
    if (mode >= 0)
        mdio(16, (mode & ~4096) | 12);
    mdio(31, 0);
    if (mode < 0)
        return;
    mode = eee_advertisement(-1);
    if (mode >= 0 && (mode & 2))
        mode = eee_advertisement(mode & ~2) < 0 ? -1 : eee_advertisement(-1);
    diag.eee = mode;
    if (mode < 0 || (mode & 2))
        printf("te0: cannot verify EEE advertisement\n");
    if (mdio(24, 0) < 0 || mdio(4, 0x141) < 0 || mdio(0, RESTART_AN) < 0)
        return;
    if (ring)
        dma_start();
    IFQ_INITLOCK(&rxq);
    rxq.ifq_maxlen = IFQ_MAXLEN;
    ether_attach(&net, "te", 0, (caddr_t)&net, &ops, &station, 0, 0);
    add_to_inventory(INV_NETWORK, INV_NET_ETHER, HX_TE, 0, 0x001c0000 | id);
    ip63_irq_mask |= 0x4000;
}
