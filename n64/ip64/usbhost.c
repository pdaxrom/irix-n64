/*
 * IP64 host controller for the ReBSD USB core and hub driver. A single
 * IRIX service thread owns all pipes and handles exploration, HID,
 * disk and network I/O. Release PI between packets and status polls.
 */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/immu.h>
#include <sys/kmem.h>
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include <ksys/sthread.h>
#include <usb/uhub.h>
#include <usb/umass.h>
#include "cart.h"
#include "ip64invent.h"

/* PI carries numeric 32-bit words with USBCFG.BSWAP32 clear. Within a
 * DPRAM word the first USB byte is the least significant byte. */
#define USBCFG          0x1fd01020u
#define DPRAM           0x1fe00000u
#define REGS            0x1fe10000u
#define ADDR_ENDP       (REGS + 0x00)
#define MAIN_CTRL       (REGS + 0x40)
#define SIE_CTRL        (REGS + 0x4c)
#define SIE_STATUS      (REGS + 0x50)
#define BUFF_STATUS     (REGS + 0x58)
#define BUFF_SELECT     (REGS + 0x5c)
#define NAK_POLL        (REGS + 0x6c)
#define NAK_DELAY_FS    (0x3ffu << 16)
#define NAK_FS_FRAME    (1000u << 16) /* microseconds */
#define USB_MUXING      (REGS + 0x74)
#define USB_PWR         (REGS + 0x78)
#define USB_INTR        (REGS + 0x8c)
#define EPX_BUFFER      (DPRAM + 0x80)
#define EPX_CTRL        (DPRAM + 0x100)
#define EPX_DATA        0x180u
#define EPX_BYTES       64u
#define EPX_TYPE(t)     (0xa0000000u | ((t) << 26) | EPX_DATA)

#define PI_REGS         ((volatile unsigned *)0xa4600000u)
#define PI_DRAM_ADDR    PI_REGS[0]
#define PI_CART_ADDR    PI_REGS[1]
#define PI_RD_LEN       PI_REGS[2]  /* RDRAM to cartridge */
#define PI_WR_LEN       PI_REGS[3]  /* cartridge to RDRAM */
#define PI_STATUS       PI_REGS[4]
#define PI_BUSY         3u          /* DMA or programmed I/O */
#define PI_ERROR        4u
#define PI_RESET        1u
#define PI_ACK          2u

#define SIE_BASE        0x20008000u /* EP0_INT_1BUF and pull-downs */
#define KEEP_ALIVE      0x0400u
#define SOF_EN          0x0200u
#define SIE_DETECT      (SIE_BASE | SOF_EN | KEEP_ALIVE)
#define RESET_BUS       0x2000u
#define STOP_TRANS      0x0010u
#define START_TRANS     1u
#define SEND_SETUP      2u
#define SEND_DATA       4u
#define RECEIVE_DATA    8u
#define SPEED_BITS      0x300u
#define TRANS_COMPLETE  0x40000u
#define DATA_SEQ_ERROR  0x80000000u
#define TRANS_ERRORS    0xaf000000u /* sequence, stall, timeout, overflow, stuff, CRC */
#define TRANS_CLEAR     (0xff000000u | TRANS_COMPLETE)
#define BUF_AVAIL       0x0400u
#define BUF_DATA1       0x2000u
#define BUF_LAST        0x4000u
#define BUF_FULL        0x8000u
#define RD(a)           n64usb_read_phys(a)
#define WR(a,v)         n64usb_write_phys(a,v)
#define TICKS(ms)       (((ms) * HZ + 999) / 1000)

#define INT_EP_CTRL     (REGS + 0x54)
#define IEP_ADDR(i)     (ADDR_ENDP + 4 * (i))
#define IEP_CTRL(i)     (DPRAM + 8 * (i))
#define IEP_BUF(i)      (EPX_BUFFER + 8 * (i))
#define IEP_DATA(i)     (EPX_DATA + 64 * ((i) + 1))
#define IEP_DONE(i)     (1u << (2 * (i)))
#define PREAMBLE        0x40u
#define STALL_REC       0x20000000u
#define NAK_REC         0x10000000u
#define RX_TIMEOUT      0x08000000u
#define ACK_REC         0x40000000u

extern usb_error_t ipnet_register(struct usb_core *);
extern usb_error_t iphid_register(struct usb_core *);
extern int iphid_inventory(inventory_t *);
extern int iphid_ticks(int);
extern int ipnet_service(void);
extern struct usb_pipe *ipnet_rx_pipe, *ipnet_tx_pipe;

/* Hubs and HID interfaces share the controller's periodic IN slots. */
#define PERIODIC_SLOTS 15
#if USB_MAX_HUBS > PERIODIC_SLOTS
#error RP2040 supports fifteen periodic endpoints
#endif

struct periodic {
    struct usb_pipe *pipe;
    struct usb_xfer *xfer;
    unsigned pid;
};

static char owner;
static struct {
    struct usb_hcd hcd;
    struct usb_bus bus;
    struct usb_root_hub root;
    unsigned speed, change, notify, sie;
    volatile unsigned *dma;
    unsigned dma_timeout;
    struct periodic intr[PERIODIC_SLOTS + 1]; /* hardware slots start at 1 */
    unsigned bulk_pid[USB_MAX_PIPES];
} host;

static void probe_disk_dma(void);

static void
lock_pi(void)
{
    while (n64pi_bus_enter(&owner)) delay(1);
}

static void
sleep_ms(void *arg, unsigned ms)
{
    /* Allow for starting just before a tick. */
    delay(TICKS(ms) + 1);
}

static usb_error_t
controller_start(struct usb_hcd *hc)
{
    lock_pi();
    WR(USBCFG, 1);                  /* reset USBCTRL, IRQ disabled */
    WR(USBCFG, 0);
    WR(USB_MUXING, 9);              /* SOFTCON | TO_PHY */
    WR(USB_PWR, 12);                /* externally supplied VBUS */
    WR(EPX_CTRL, EPX_TYPE(UE_CONTROL));
    WR(EPX_BUFFER, 0);
    WR(MAIN_CTRL, 3);               /* HOST_NDEVICE | CONTROLLER_EN */
    WR(INT_EP_CTRL, 0);
    probe_disk_dma();
    /* Start framing before polling SPEED. With pull-downs alone the
     * RP2040 on N64cart reported no device even with a drive attached. */
    host.sie = SIE_DETECT;
    WR(SIE_CTRL, host.sie);
    n64pi_bus_leave(&owner);
    printf("usb0: disk transfers using %s\n", host.dma ? "PI DMA" : "PIO");
    return USB_STATUS_NORMAL_COMPLETION;
}

static void
controller_stop(struct usb_hcd *hc)
{
    n64cart_usb_shutdown();
}

static unsigned
port_count(struct usb_hcd *hc)
{
    return 1;
}

static usb_error_t
port_power(struct usb_hcd *hc, unsigned port, int on)
{
    /* VBUS is supplied externally. */
    return USB_STATUS_NORMAL_COMPLETION;
}

static unsigned
sample_port(void)
{
    unsigned status = RD(SIE_STATUS);
    unsigned speed = (status & SPEED_BITS) >> 8;
    if (speed == host.speed && !(RD(USB_INTR) & 1)) return status;

    /* A single bad PI sample must not detach the root. HOST_CONN_DIS
     * stays latched until we acknowledge SPEED, so even a fast replug
     * at the original speed survives this confirmation. */
    status = RD(SIE_STATUS);
    speed = (status & SPEED_BITS) >> 8;
    if (speed != USB_SPEED_LOW && speed != USB_SPEED_FULL) speed = 0;
    if (speed != host.speed || (RD(USB_INTR) & 1)) {
        WR(SIE_STATUS, SPEED_BITS);
        host.speed = speed;
        host.change |= UPS_C_CONNECT_STATUS;
    }
    return status;
}

static usb_error_t
port_status(struct usb_hcd *hc, unsigned port, usb_port_status_t *ps)
{
    unsigned flags = UPS_PORT_POWER;
    lock_pi();
    sample_port();
    /* The next device may use a different speed. Re-arm both modes
     * here, outside any control or bulk transfer that saw a detach. */
    if (!host.speed && host.sie != SIE_DETECT) {
        host.sie = SIE_DETECT;
        WR(SIE_CTRL, host.sie);
    }
    n64pi_bus_leave(&owner);
    if (host.speed) flags |= UPS_CURRENT_CONNECT_STATUS | UPS_PORT_ENABLED;
    if (host.speed == USB_SPEED_LOW) flags |= UPS_LOW_SPEED;
    USETW(ps->wPortStatus, flags);
    USETW(ps->wPortChange, host.change);
    return USB_STATUS_NORMAL_COMPLETION;
}

static usb_error_t
port_reset(struct usb_hcd *hc, unsigned port)
{
    unsigned ctrl;
    host.sie = SIE_BASE | (host.speed == USB_SPEED_FULL ? SOF_EN : KEEP_ALIVE);
    lock_pi();
    WR(SIE_CTRL, host.sie | RESET_BUS);
    n64pi_bus_leave(&owner);
    sleep_ms(0, USB_PORT_RESET_RECOVERY);
    lock_pi();
    ctrl = RD(SIE_CTRL);
    n64pi_bus_leave(&owner);
    return ctrl & RESET_BUS ? USB_STATUS_TIMEOUT : USB_STATUS_NORMAL_COMPLETION;
}

static usb_error_t
port_clear(struct usb_hcd *hc, unsigned port, unsigned change)
{
    host.change &= ~change;
    return USB_STATUS_NORMAL_COMPLETION;
}

static void
port_notify(struct usb_hcd *hc, int enable)
{
    host.notify = enable;
}

static void
read_packet(unsigned offset, uByte *dst, unsigned len)
{
    unsigned i, word = 0;
    for (i = 0; i < len; ++i) {
        if (!(i & 3)) word = RD(DPRAM + offset + i);
        dst[i] = (uByte)word;
        word >>= 8;
    }
}

/* STOP self-clears. Give it its own deadline even if the original
 * transaction has already timed out. Do not reuse EPX while stopping. */
static int
stop_transaction(unsigned sie)
{
    unsigned start = get_r4k_counter(), frame = findcpufreq_raw() / 1000;
    WR(SIE_CTRL, sie | STOP_TRANS);
    while (RD(SIE_CTRL) & STOP_TRANS)
        if (get_r4k_counter() - start >= frame) return 0;
    return 1;
}

/* Only call with EPX BUFF_STATUS set. RP2040-E4 applies to EPX even in
 * single-buffer mode, including a completion racing STOP_TRANS. */
static unsigned
completed_buffer(void)
{
    unsigned buf = RD(EPX_BUFFER);
    return (RD(BUFF_SELECT) & 1) ? (buf >> 16) : (buf & 0xffff);
}

static usb_error_t
packet_result(unsigned cmd, unsigned buf, unsigned *result)
{
    if ((buf & BUF_AVAIL) || !!(buf & BUF_FULL) != (cmd == RECEIVE_DATA))
        return USB_STATUS_IO_ERROR;
    *result = buf & 0x3ff;
    return USB_STATUS_NORMAL_COMPLETION;
}

enum packet_mode { NORMAL_PACKET, DISK_DATA, NIC_POLL_IN, NIC_DATA };

/* One packet per SIE transaction. Called with PI locked, returns locked.
 * A short pause between disk packets can span several full-speed frames.
 * Poll for four frames during sector I/O before paying a full IRIX tick
 * (10 ms) for a persistent NAK. Release PI between samples. */
static usb_error_t
transaction(unsigned sie, unsigned cmd, unsigned buf, unsigned deadline,
            unsigned *result, enum packet_mode mode)
{
    unsigned status, start, frame = findcpufreq_raw() / 1000;
    unsigned poll = mode == DISK_DATA ? 4 * frame : frame;
    int nic = mode == NIC_POLL_IN || mode == NIC_DATA;
    int backoff;
    WR(SIE_STATUS, TRANS_CLEAR);
    WR(BUFF_STATUS, 1);
    if (cmd != SEND_SETUP) {
        WR(EPX_BUFFER, buf | BUF_LAST);
        WR(EPX_BUFFER, buf | BUF_LAST | BUF_AVAIL);
    }
    WR(SIE_CTRL, sie | cmd);
    WR(SIE_CTRL, sie | cmd | START_TRANS);
    start = get_r4k_counter();
    for (;;) {
        status = sample_port();
        if (host.change || !host.speed) return USB_STATUS_DISCONNECTED;
        if (status & STALL_REC) return USB_STATUS_STALLED;
        if (status & RX_TIMEOUT) return USB_STATUS_TIMEOUT;
        if (status & TRANS_ERRORS) return USB_STATUS_IO_ERROR;
        if (status & TRANS_COMPLETE) {
            if (cmd == SEND_SETUP) return USB_STATUS_NORMAL_COMPLETION;
            if (RD(BUFF_STATUS) & 1) break;
        } else if (mode == NIC_POLL_IN && (status & NAK_REC)) {
            /* A bulk NIC can NAK forever. Return EPX to the hub and
             * disk after an empty poll. Honour a packet that won the
             * race with STOP so the pipe toggle stays in sync. */
            if (!stop_transaction(sie)) return USB_STATUS_TIMEOUT;
            /* An IN retry can be in flight when STOP self-clears.
             * If the controller has taken the buffer, let it finish. */
            if (!(RD(EPX_BUFFER) & BUF_AVAIL)) {
                unsigned stop = get_r4k_counter();
                while (!(RD(BUFF_STATUS) & 1))
                    if (get_r4k_counter() - stop >= frame)
                        return USB_STATUS_TIMEOUT;
                break;
            }
            if (RD(BUFF_STATUS) & 1) break;
            return USB_STATUS_CANCELLED;
        }
        /* On both NIC pipes EPX can retain an untouched buffer across
         * SOF. Allow two full-speed frames for a response. A NAK is
         * flow control and must not trigger the silent packet retry. */
        if (nic && !(status & TRANS_CLEAR) &&
            get_r4k_counter() - start >= 2 * frame &&
            (RD(EPX_BUFFER) & BUF_AVAIL) && !(RD(BUFF_STATUS) & 1))
            return USB_STATUS_TIMEOUT;
        if ((int)((unsigned)lbolt - deadline) >= 0) return USB_STATUS_TIMEOUT;
        /* Unlocking PI can run pending interrupts. Decide from the age
         * of this sample so a preemption alone cannot trigger a sleep. */
        backoff = (!nic || (status & TRANS_CLEAR)) &&
            get_r4k_counter() - start >= poll;
        n64pi_bus_leave(&owner);
        if (backoff) delay(1);
        lock_pi();
    }
    return packet_result(cmd, completed_buffer(), result);
}

static void write_packet(const uByte *, unsigned);

static usb_error_t
control(struct usb_xfer *x)
{
    struct usb_device *dev = x->ux_device;
    uByte *setup = (uByte *)&x->ux_request;
    unsigned max = UGETW(dev->ud_default_endpoint.ue_desc.wMaxPacketSize);
    unsigned sie = host.sie, have = 0, pid = BUF_DATA1, n, want;
    unsigned deadline = (unsigned)lbolt +
        TICKS(x->ux_timeout_ms ? x->ux_timeout_ms : USB_DEFAULT_TIMEOUT_MS);
    int in = setup[0] & UT_READ;
    usb_error_t error;

    if (dev->ud_speed == USB_SPEED_LOW && dev->ud_parent_hub) sie |= PREAMBLE;
    lock_pi();
    WR(ADDR_ENDP, dev->ud_address);
    WR(DPRAM, UGETDW(setup));
    WR(DPRAM + 4, UGETDW(setup + 4));
    error = transaction(sie, SEND_SETUP, 0, deadline, &n, 0);
    while (!error && have < x->ux_length) {
        n64pi_bus_leave(&owner);
        want = x->ux_length - have;
        if (want > max) want = max;
        lock_pi();
        if (!in) write_packet((uByte *)x->ux_buffer + have, want);
        error = transaction(sie, in ? RECEIVE_DATA : SEND_DATA,
            want | pid | (in ? 0 : BUF_FULL), deadline, &n, 0);
        if (error) break;
        if (n > want || (!in && n != want)) {
            error = USB_STATUS_IO_ERROR;
            break;
        }
        if (in) read_packet(EPX_DATA, (uByte *)x->ux_buffer + have, n);
        have += n;
        pid ^= BUF_DATA1;
        if (n < max) break;
    }
    if (!error) {
        error = in ?
            transaction(sie, SEND_DATA, BUF_DATA1 | BUF_FULL, deadline, &n, 0) :
            transaction(sie, RECEIVE_DATA, BUF_DATA1, deadline, &n, 0);
        if (!error && n) error = USB_STATUS_IO_ERROR;
    }
    if (error) WR(SIE_CTRL, host.sie | STOP_TRANS);
    WR(BUFF_STATUS, 1);
    WR(SIE_STATUS, TRANS_CLEAR);
    n64pi_bus_leave(&owner);
    usb_xfer_complete(x, error, have);
    return error;
}

/* The first byte on the bus is the low byte of each DPRAM word.
 * CBWs and the final packet can end inside a word. Never fetch padding
 * from the caller's buffer. */
static void
write_packet(const uByte *src, unsigned len)
{
    unsigned i, j, word;
    for (i = 0; i < len; i += 4) {
        word = 0;
        for (j = 0; j < 4 && i + j < len; ++j)
            word |= (unsigned)src[i + j] << (j * 8);
        WR(DPRAM + EPX_DATA + i, word);
    }
}

static unsigned
swap_word(unsigned v)
{
    v = (v << 16) | (v >> 16);
    return ((v & 0xff00ff00u) >> 8) | ((v & 0x00ff00ffu) << 8);
}

/* PI locked, EPX owned by the CPU. Use a private uncached buffer so
 * neither the physical layout nor the cache state of the caller's
 * buffer matters. Keep USBCFG.BSWAP32 clear for register accesses. */
static int
disk_dma(int in, unsigned *data)
{
    volatile unsigned *buf = host.dma;
    unsigned i, start, status;

    if (!in)
        for (i = 0; i < EPX_BYTES / 4; ++i) buf[i] = swap_word(data[i]);
    n64_pi_sync();
    start = get_r4k_counter();
    while ((status = PI_STATUS) & PI_BUSY)
        if (get_r4k_counter() - start >= host.dma_timeout) goto fail;
    /* Programmed I/O can leave a sticky error even before the first
     * DMA. Clear it only on an idle bus, before starting this packet. */
    if (status & PI_ERROR) {
        PI_STATUS = PI_RESET | PI_ACK;
        n64_pi_sync();
    }
    PI_DRAM_ADDR = KDM_TO_PHYS(buf);
    PI_CART_ADDR = DPRAM + EPX_DATA;
    n64_pi_sync();
    if (PI_STATUS & (PI_BUSY | PI_ERROR)) goto fail;
    if (in) PI_WR_LEN = EPX_BYTES - 1;
    else PI_RD_LEN = EPX_BYTES - 1;
    n64_pi_sync();
    while ((status = PI_STATUS) & PI_BUSY)
        if (get_r4k_counter() - start >= host.dma_timeout) goto fail;
    if (status & PI_ERROR) goto fail;
    PI_STATUS = PI_ACK;
    n64_pi_sync();
    if (in)
        for (i = 0; i < EPX_BYTES / 4; ++i) data[i] = swap_word(buf[i]);
    return 1;
fail:
    PI_STATUS = PI_RESET | PI_ACK;
    n64_pi_sync();
    host.dma = 0;
    return 0;
}

/* Before enumeration, check each direction against independent PIO
 * accesses. Different patterns catch a missing write or a stuck address. */
static void
probe_disk_dma(void)
{
    /* Startup flushes BSS. Keep complete 16-byte D-cache lines private
     * and use only their KSEG1 alias afterwards, as for Joybus DMA. */
    static uByte storage[EPX_BYTES + 15];
    unsigned a[EPX_BYTES / 4], b[EPX_BYTES / 4], i;
    host.dma = (volatile unsigned *)((K0_TO_K1(storage) + 15) & ~15u);
    host.dma_timeout = findcpufreq_raw() / 1000;  /* 1 ms per PI burst */
    for (i = 0; i < EPX_BYTES / 4; ++i) a[i] = 0x01234567u + i * 0x04040404u;
    write_packet((uByte *)a, EPX_BYTES);
    if (!disk_dma(1, b) || bcmp(a, b, EPX_BYTES)) {
        host.dma = 0;
        return;
    }
    for (i = 0; i < EPX_BYTES / 4; ++i) a[i] = ~a[i];
    if (!disk_dma(0, a)) return;
    read_packet(EPX_DATA, (uByte *)b, EPX_BYTES);
    if (bcmp(a, b, EPX_BYTES)) host.dma = 0;
}

/* On failure redo the local copy only. OUT has not yet been submitted
 * to the SIE and IN is already acknowledged, with its bytes still in EPX. */
static void
bulk_copy(enum packet_mode mode, int in, uByte *p, unsigned len)
{
    if (mode == DISK_DATA && host.dma && len == EPX_BYTES &&
        !((unsigned)p & 3) && disk_dma(in, (unsigned *)p)) return;
    if (in) read_packet(EPX_DATA, p, len);
    else write_packet(p, len);
}

/* EPX is shared with control transfers. Keep DATA0/1 on the pipe across
 * CBW, data and CSW phases, including transfers to the opposite endpoint. */
static usb_error_t
bulk(struct usb_xfer *x)
{
    usb_endpoint_descriptor_t *ep = &x->ux_pipe->up_endpoint->ue_desc;
    unsigned *pid = &host.bulk_pid[x->ux_pipe - host.bus.ub_core->uc_pipes];
    unsigned addr = ep->bEndpointAddress, in = UE_GET_DIR(addr);
    unsigned packet = UGETW(ep->wMaxPacketSize), n, want, have = 0;
    int nic = x->ux_pipe == ipnet_tx_pipe || x->ux_pipe == ipnet_rx_pipe;
    int had_dma = host.dma != 0;
    unsigned cmd = in ? RECEIVE_DATA : SEND_DATA;
    enum packet_mode mode = nic ? NIC_DATA : NORMAL_PACKET;
    unsigned tries, status = 0, buffer = 0, pos = 0, faults = 0, ctrl = 0;
    static unsigned reports[2][2][2], slow;
    unsigned started = (unsigned)lbolt, elapsed = 0;
    unsigned timeout = TICKS(x->ux_timeout_ms ? x->ux_timeout_ms : USB_DEFAULT_TIMEOUT_MS);
    unsigned deadline = started + timeout, packet_start, age = 0;
    unsigned saved_poll = 0;
    uByte *p = x->ux_buffer;
    usb_error_t error;

    if (!nic && x->ux_length >= UMASS_SECTOR_SIZE &&
        x->ux_pipe->up_interface->ui_desc.bInterfaceClass == UICLASS_MASS)
        mode = DISK_DATA;
    lock_pi();
    WR(ADDR_ENDP, (UE_GET_ADDR(addr) << 16) | x->ux_device->ud_address);
    WR(EPX_CTRL, EPX_TYPE(UE_BULK));
    if (nic && in) {
        /* An empty first IN yields EPX to other pipes. Allow one frame
         * for STOP_TRANS to reach the controller over PI before it can
         * start another IN. Keep the low-speed interval intact. */
        saved_poll = RD(NAK_POLL);
        WR(NAK_POLL, (saved_poll & ~NAK_DELAY_FS) | NAK_FS_FRAME);
    }
    do {
        want = x->ux_length - have;
        if (want > packet) want = packet;
        packet_start = (unsigned)lbolt;
        /* Once a NIC frame has begun, time out lack of progress.
         * Never charge a new IN token for time spent waiting for PI
         * between packets. Retries share the same packet deadline. */
        if (nic && in && have) deadline = packet_start + timeout;
        for (tries = 1; ; ++tries) {
            int duplicate = 0;
            if (!in && want) bulk_copy(mode, 0, p + have, want);
            error = transaction(host.sie, cmd,
                *pid | want | (in ? 0 : BUF_FULL), deadline, &n,
                nic && in && !have ? NIC_POLL_IN : mode);
            if (!error || error == USB_STATUS_CANCELLED) break;
            status = RD(SIE_STATUS);
            buffer = RD(EPX_BUFFER);
            ctrl = RD(SIE_CTRL);
            elapsed = (unsigned)lbolt - started;
            age = (unsigned)lbolt - packet_start;
            pos = have;
            ++faults;
            if (!nic && error != USB_STATUS_TIMEOUT && error != USB_STATUS_IO_ERROR)
                break;
            if (!stop_transaction(host.sie)) break;
            /* DATA_SEQ_ERROR is sticky. A subsequent IN can already
             * have filled EPX before STOP takes effect. Accept only
             * our completed PID, never an old copy or a CRC error. */
            if (in && (RD(BUFF_STATUS) & 1)) {
                unsigned final = status | RD(SIE_STATUS);
                unsigned errors = final & TRANS_ERRORS;
                if ((!errors && error == USB_STATUS_TIMEOUT) ||
                    (errors == DATA_SEQ_ERROR && (final & TRANS_COMPLETE))) {
                    unsigned done = completed_buffer();
                    error = packet_result(cmd, done, &n);
                    if (error || (done & BUF_DATA1) == *pid) break;
                    duplicate = 1;
                    error = USB_STATUS_IO_ERROR;
                }
                status = final;
            }
            /* Retry only the unacknowledged packet with its original
             * PID. Do not restart the disk command or renew its deadline. */
            if (tries >= 3 ||
                (error != USB_STATUS_TIMEOUT && error != USB_STATUS_IO_ERROR) ||
                (status & ACK_REC) ||
                ((status & TRANS_COMPLETE) && !duplicate) ||
                (!(status & TRANS_ERRORS) &&
                 ((status & NAK_REC) || !(buffer & BUF_AVAIL))) ||
                (int)((unsigned)lbolt - deadline) >= 0) break;
        }
        /* Restore the controller policy even on cancel or disconnect.
         * Further packets of this frame use normal hardware retries. */
        if (nic && in && !have) WR(NAK_POLL, saved_poll);
        if (error) break;
        if (n > want || (!in && n != want)) {
            status = RD(SIE_STATUS);
            buffer = RD(EPX_BUFFER);
            ctrl = RD(SIE_CTRL);
            pos = have;
            ++faults;
            error = USB_STATUS_IO_ERROR;
            break;
        }
        *pid ^= BUF_DATA1;
        if (in) bulk_copy(mode, 1, p + have, n);
        have += n;
        if (n < packet || have == x->ux_length) break;
        n64pi_bus_leave(&owner);
        lock_pi();
    } while (have < x->ux_length);
    if (!nic && error) WR(SIE_CTRL, host.sie | STOP_TRANS);
    WR(BUFF_STATUS, 1);
    WR(SIE_STATUS, TRANS_CLEAR);
    WR(EPX_CTRL, EPX_TYPE(UE_CONTROL));
    n64pi_bus_leave(&owner);
    if (had_dma && !host.dma)
        printf("usb0: disk PI DMA failed, using PIO\n");
    if (faults && error != USB_STATUS_CANCELLED) {
        unsigned count = ++reports[nic][in != 0][error != 0];
        if (count <= 4 || !(count & (count - 1)))
            printf("%s: bulk %s #%u at %u/%u sie=%x buf=%x ctrl=%x ticks=%u packet=%u %s\n",
                   nic ? "usbn0" : "umass0", in ? "IN" : "OUT", count, pos, (unsigned)x->ux_length,
                   status, buffer, ctrl, elapsed, age,
                   error ? usb_status_string(error) : "recovered");
    }
    if (nic && in && !error && (unsigned)lbolt - started >= timeout) {
        ++slow;
        if (slow <= 4 || !(slow & (slow - 1)))
            printf("usbn0: slow IN #%u bytes=%u ticks=%u\n",
                   slow, have, (unsigned)lbolt - started);
    }
    usb_xfer_complete(x, error, have);
    return error;
}

static unsigned
pipe_slot(struct usb_pipe *pipe)
{
    unsigned i;
    for (i = 1; i <= PERIODIC_SLOTS; ++i)
        if (host.intr[i].pipe == pipe) return i;
    return 0;
}

static usb_error_t
open_pipe(struct usb_pipe *pipe)
{
    usb_endpoint_descriptor_t *ep = &pipe->up_endpoint->ue_desc;
    unsigned i;
    if (!pipe->up_interface) return USB_STATUS_NORMAL_COMPLETION;
    if (UE_GET_XFERTYPE(ep->bmAttributes) == UE_BULK) {
        unsigned size = UGETW(ep->wMaxPacketSize);
        if (pipe->up_device->ud_speed != USB_SPEED_FULL ||
            (ep->bEndpointAddress & 0x70) || !UE_GET_ADDR(ep->bEndpointAddress) ||
            (size != 8 && size != 16 && size != 32 && size != 64))
            return USB_STATUS_UNSUPPORTED;
        host.bulk_pid[pipe - host.bus.ub_core->uc_pipes] = 0;
        return USB_STATUS_NORMAL_COMPLETION;
    }
    if (UE_GET_XFERTYPE(ep->bmAttributes) != UE_INTERRUPT ||
        !UE_GET_DIR(ep->bEndpointAddress) || !ep->bInterval ||
        UGETW(ep->wMaxPacketSize) > 64)
        return USB_STATUS_UNSUPPORTED;
    i = pipe_slot(0);
    if (!i) return USB_STATUS_NO_MEMORY;
    host.intr[i].pipe = pipe;
    host.intr[i].pid = 0;
    return USB_STATUS_NORMAL_COMPLETION;
}

static void
close_pipe(struct usb_pipe *pipe)
{
    unsigned i = pipe_slot(pipe);
    if (i) host.intr[i].pipe = 0; /* core already aborted active transfers */
}

static void
clear_toggle(struct usb_pipe *pipe)
{
    unsigned i = pipe_slot(pipe);
    if (i) host.intr[i].pid = 0;
    else host.bulk_pid[pipe - host.bus.ub_core->uc_pipes] = 0;
}

static usb_error_t
submit(struct usb_xfer *x)
{
    usb_endpoint_descriptor_t *ep = &x->ux_pipe->up_endpoint->ue_desc;
    unsigned i, addr, buf;
    if (x->ux_is_control) return control(x);
    if (UE_GET_XFERTYPE(ep->bmAttributes) == UE_BULK) return bulk(x);
    i = pipe_slot(x->ux_pipe);
    if (!i || host.intr[i].xfer || x->ux_length > UGETW(ep->wMaxPacketSize))
        return USB_STATUS_INVALID;
    host.intr[i].xfer = x;
    addr = (UE_GET_ADDR(ep->bEndpointAddress) << 16) | x->ux_device->ud_address;
    if (x->ux_device->ud_speed == USB_SPEED_LOW && x->ux_device->ud_parent_hub)
        addr |= 1u << 26;
    buf = BUF_LAST | host.intr[i].pid | x->ux_length;
    lock_pi();
    WR(IEP_ADDR(i), addr);
    WR(IEP_CTRL(i), 0xa0000000u | (UE_INTERRUPT << 26) |
        ((ep->bInterval - 1) << 16) | IEP_DATA(i));
    WR(BUFF_STATUS, IEP_DONE(i));
    WR(IEP_BUF(i), buf);
    WR(IEP_BUF(i), buf | BUF_AVAIL);
    WR(INT_EP_CTRL, RD(INT_EP_CTRL) | (1u << i));
    n64pi_bus_leave(&owner);
    return USB_STATUS_IN_PROGRESS;
}

static void
disarm(unsigned i)
{
    WR(INT_EP_CTRL, RD(INT_EP_CTRL) & ~(1u << i));
    WR(IEP_CTRL(i), 0);
    WR(IEP_BUF(i), 0);
    WR(BUFF_STATUS, IEP_DONE(i));
    host.intr[i].xfer = 0;
}

static usb_error_t
abort_transfer(struct usb_xfer *x)
{
    unsigned i = pipe_slot(x->ux_pipe);
    if (i && host.intr[i].xfer == x) {
        lock_pi();
        disarm(i);
        n64pi_bus_leave(&owner);
    }
    return USB_STATUS_NORMAL_COMPLETION;
}

static void
poll_bus(struct usb_hcd *hc)
{
    unsigned i, buf, ready, len;
    struct usb_xfer *x;
    usb_error_t error;
    lock_pi();
    sample_port();
    ready = RD(BUFF_STATUS);
    n64pi_bus_leave(&owner);
    if (host.change) {
        if (host.notify && hc->uh_root_change(hc->uh_root_change_arg) == 0)
            host.notify = 0;
        return;
    }
    for (i = 1; i <= PERIODIC_SLOTS; ++i) {
        x = host.intr[i].xfer;
        if (!x || !(ready & IEP_DONE(i))) continue;
        lock_pi();
        /* RP2040-E3. Periodic endpoints always use the low half. */
        buf = RD(IEP_BUF(i));
        len = buf & 0x3ff;
        if ((buf & BUF_AVAIL) || !(buf & BUF_FULL) || len > x->ux_length) {
            error = USB_STATUS_IO_ERROR;
            len = 0;
        } else {
            read_packet(IEP_DATA(i), x->ux_buffer, len);
            host.intr[i].pid ^= BUF_DATA1;
            error = USB_STATUS_NORMAL_COMPLETION;
        }
        disarm(i);
        n64pi_bus_leave(&owner);
        usb_xfer_complete(x, error, len);
    }
}

static const struct usb_hcd_ops ops = {
    controller_start, controller_stop, open_pipe, close_pipe,
    submit, abort_transfer, 0, poll_bus, port_count, port_status,
    port_power, port_reset, port_clear, port_notify, 0, clear_toggle
};

static void
describe(struct usb_interface *iface)
{
    struct usb_device *dev = iface->ui_device;
    usb_device_descriptor_t *d = &dev->ud_desc;
    usb_interface_descriptor_t *id = &iface->ui_desc;
    unsigned j, in = 0, out = 0;
    if (iface == dev->ud_interfaces[0]) {
        printf("usb0: addr %d vid=%04x pid=%04x USB=%04x EP0=%d configs=%d\n",
            dev->ud_address, UGETW(d->idVendor), UGETW(d->idProduct),
            UGETW(d->bcdUSB), d->bMaxPacketSize, d->bNumConfigurations);
        printf("usb0: config %d bytes=%d interfaces=%d\n",
            dev->ud_config, (int)dev->ud_config_length, dev->ud_interface_count);
    }
    printf("usb0: interface %d class=%02x/%02x/%02x\n",
        id->bInterfaceNumber, id->bInterfaceClass, id->bInterfaceSubClass,
        id->bInterfaceProtocol);
    for (j = 0; j < iface->ui_endpoint_count; ++j) {
        usb_endpoint_descriptor_t *ep = &iface->ui_endpoints[j]->ue_desc;
        unsigned addr = ep->bEndpointAddress, size = UGETW(ep->wMaxPacketSize);
        unsigned type = UE_GET_XFERTYPE(ep->bmAttributes);
        printf("usb0: endpoint %02x type=%d maxpacket=%d\n", addr, type, size);
        if (type == UE_BULK && (size == 8 || size == 16 || size == 32 || size == 64)
            && !(addr & 0x70) && UE_GET_ADDR(addr)) {
            if (UE_GET_DIR(addr)) in = addr;
            else out = addr;
        }
    }
    if (dev->ud_speed == USB_SPEED_FULL && id->bInterfaceClass == UICLASS_MASS &&
        id->bInterfaceSubClass == UISUBCLASS_SCSI &&
        id->bInterfaceProtocol == UIPROTO_MASS_BBB && in && out)
        printf("usb0: mass storage SCSI bulk-only IN=%02x OUT=%02x\n", in, out);
}

/* Report each new device without competing with class drivers for it.
 * ReBSD clears ud_hcpriv when it releases a device slot. */
static void
report_devices(struct usb_core *core)
{
    unsigned i, j;
    for (i = 0; i < USB_MAX_DEVICES; ++i) {
        struct usb_device *dev = &core->uc_devices[i];
        if (!dev->ud_connected || dev->ud_hcpriv) continue;
        dev->ud_hcpriv = &host;
        for (j = 0; j < dev->ud_interface_count; ++j)
            describe(dev->ud_interfaces[j]);
    }
}

static void
root_event(void *arg, unsigned port, enum usb_root_hub_event event,
           struct usb_device *dev, usb_error_t status)
{
    if (event == USB_ROOT_HUB_EVENT_ATTACH)
        printf("usb0: %s-speed device connected\n", usb_speed_string(dev->ud_speed));
    else if (event == USB_ROOT_HUB_EVENT_DETACH || status == USB_STATUS_DISCONNECTED)
        printf("usb0: disconnected\n");
    else
        printf("usb0: %s during %s\n", usb_status_string(status),
               usb_root_hub_event_string(event));
}

/* Use stable slots as for Joybus. Never unlink an inventory record
 * while an SGI_INV_READ iterator may be sleeping in copyout. */
static void
register_inventory(void)
{
    vertex_hdl_t v;
    unsigned i;
    if (hwgraph_path_add(hwgraph_root, "usb", &v) != GRAPH_SUCCESS) {
        printf("usb0: cannot register inventory\n");
        return;
    }
    for (i = 0; i < USB_MAX_DEVICES; ++i)
        device_inventory_add(vhdl_to_dev(v), INV_MISC, INV_IP64_USB, 0, i, 0);
    hwgraph_vertex_unref(v);
}

/* SGI_INV_READ supplies a private copy. Only inspect descriptors already
 * published by report_devices(), with the single USB worker excluded. */
int
ip64_usb_inventory(inventory_t *item)
{
    struct usb_device *dev;
    unsigned hub, cls, i;
    int s;
    if (item->inv_type == INV_IP64_HID) return iphid_inventory(item);
    if (item->inv_type != INV_IP64_USB) return 1;
    if (item->inv_unit >= USB_MAX_DEVICES) return 0;
    s = splhi();
    dev = &host.bus.ub_core->uc_devices[item->inv_unit];
    if (!dev->ud_connected || dev->ud_hcpriv != &host) {
        splx(s);
        return 0;
    }
    hub = dev->ud_parent_hub ? dev->ud_parent_hub->ud_address : 0;
    cls = dev->ud_desc.bDeviceClass;
    if (cls == UDCLASS_IN_INTERFACE && dev->ud_interface_count) {
        cls = dev->ud_interfaces[0]->ui_desc.bInterfaceClass;
        for (i = 1; i < dev->ud_interface_count; ++i)
            if (dev->ud_interfaces[i]->ui_desc.bInterfaceClass != cls)
                cls = UDCLASS_IN_INTERFACE;
    }
    item->inv_controller = IP64_USB_ROUTE(1, hub, dev->ud_port, dev->ud_speed, cls);
    item->inv_unit = dev->ud_address;
    item->inv_state = ((unsigned)UGETW(dev->ud_desc.idVendor) << 16) |
                      UGETW(dev->ud_desc.idProduct);
    splx(s);
    return 1;
}

static void
worker(void *arg)
{
    struct usb_core *core = kmem_alloc(sizeof(*core), KM_SLEEP);
    usb_error_t error;

    usb_task_system_init();
    usb_core_init(core);
    host.hcd.uh_ops = &ops;
    error = uhub_register(core);
    if (!error) error = umass_register(core);
    if (!error) error = ipnet_register(core);
    if (!error) error = iphid_register(core);
    if (!error) error = usb_bus_start(core, &host.bus, &host.hcd, sleep_ms, 0);
    if (!error) error = usb_root_hub_start(&host.root, &host.bus, root_event, 0);
    if (error) {
        printf("usb0: attach failed: %s\n", usb_status_string(error));
        if (host.bus.ub_started) usb_bus_stop(&host.bus);
        kmem_free(core, sizeof(*core));
        sthread_exit();
        return;
    }
    register_inventory();
    for (;;) {
        usb_task_run_pending();
        report_devices(core);
        ipum_service(iphid_ticks(ipnet_service()));
        poll_bus(&host.hcd);
    }
}

void
ip64_usbh_attach(void)
{
    extern int cdl_attach_pri;
    ipum_queue_init();
    printf("usb0: N64cart RP2040 host, ReBSD USB stack\n");
    sthread_create("usbhost", 0, 0, 0, cdl_attach_pri, KT_PS, worker, 0, 0, 0, 0);
}
