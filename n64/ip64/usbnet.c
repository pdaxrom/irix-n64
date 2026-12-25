/* One host NIC on usbn0. ReBSD owns enumeration, pipes and disconnect.
 * Only the USB service thread touches the adapter or its transfer state. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/invent.h>
#include <sys/kmem.h>
#include <usb/usbvar.h>
#include "cart.h"
#include "ip64invent.h"

#define RTL_IDR 0x120
#define RTL_CR  0x12e
#define RTL_TCR 0x12f
#define RTL_RCR 0x130
#define RTL_REG 5
#define RTL_RESET 0x10
#define CDC_COMM 2
#define CDC_ECM 6
#define CDC_DATA 10
#define CDC_UNION 6
#define CDC_ETHERNET 15
#define CDC_SET_FILTER 0x43
#define CDC_FILTER 0x0e /* all multicast, directed, broadcast */

struct usb_pipe *ipnet_rx_pipe, *ipnet_tx_pipe;
static struct usb_interface *control_if;
static int rtl;
static unsigned recoveries, retry_at;
static uByte rtl_mac[6];
#define RX_BYTES 1536
static uByte *rxbuf;
static int discard_rx;

/* The core publishes alternate zero. Keep the selected CDC data pipes
 * private to this driver, without modifying the core's endpoint pool. */
static struct usb_interface data_if;
static struct usb_endpoint ends[2];

static usb_error_t
request(unsigned type, unsigned op, unsigned value, unsigned index,
        uByte *data, unsigned count)
{
    usb_device_request_t req;
    size_t actual;
    usb_error_t err;
    req.bmRequestType = type;
    req.bRequest = op;
    USETW(req.wValue, value);
    USETW(req.wIndex, index);
    USETW(req.wLength, count);
    err = usb_control_request(control_if->ui_device, &req, data, count, 250, &actual);
    if (!err && actual != count) return USB_STATUS_SHORT_XFER;
    return err;
}

static usb_error_t
rtl_write(unsigned reg, uByte value)
{
    return request(UT_VENDOR, RTL_REG, reg, 0, &value, 1);
}

static usb_error_t
rtl_init(uByte *mac)
{
    unsigned i;
    uByte cr;
    usb_error_t err;
    err = rtl_write(RTL_CR, RTL_RESET);
    for (i = 0; !err && i < 20; ++i) {
        err = request(UT_READ | UT_VENDOR, RTL_REG, RTL_CR, 0, &cr, 1);
        if (!err && !(cr & RTL_RESET)) break;
        delay(1);
    }
    if (err) return err;
    if (i == 20) return USB_STATUS_TIMEOUT;
    err = request(UT_READ | UT_VENDOR, RTL_REG, RTL_IDR, 0, mac, 6);
    /* Append the four-byte RX status instead of the hardware CRC. */
    if (!err) err = rtl_write(RTL_RCR, 0x9e);
    if (!err) err = rtl_write(RTL_TCR, 0xd8);
    if (!err) err = rtl_write(RTL_CR, 0x0c);
    return err;
}

static usb_error_t
ecm_address(unsigned string, uByte *mac)
{
    uByte desc[26];
    unsigned i, c, lang;
    usb_error_t err;
    err = request(UT_READ_DEVICE, UR_GET_DESCRIPTOR, UDESC_STRING << 8,
                  0, desc, 4);
    if (err) return err;
    if (desc[0] < 4 || desc[1] != UDESC_STRING) return USB_STATUS_INVALID_DESCRIPTOR;
    lang = UGETW(desc + 2);
    err = request(UT_READ_DEVICE, UR_GET_DESCRIPTOR, (UDESC_STRING << 8) | string,
                  lang, desc, sizeof(desc));
    if (err) return err;
    if (desc[0] != sizeof(desc) || desc[1] != UDESC_STRING)
        return USB_STATUS_INVALID_DESCRIPTOR;
    for (i = 0; i < 12; ++i) {
        c = UGETW(desc + 2 + i*2);
        if (c >= '0' && c <= '9') c -= '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') c = (c | 32) - 'a' + 10;
        else return USB_STATUS_INVALID_DESCRIPTOR;
        if (i & 1) mac[i/2] |= c;
        else mac[i/2] = c << 4;
    }
    return USB_STATUS_NORMAL_COMPLETION;
}

/* ReBSD has validated lengths and endpoint counts for all alternates.
 * Follow the Union descriptor even on composite devices with unrelated
 * data interfaces. The active setting is often alt 1. */
static usb_error_t
ecm_init(uByte *mac)
{
    struct usb_device *dev = control_if->ui_device;
    unsigned master = control_if->ui_desc.bInterfaceNumber;
    unsigned data = 256, addr = 0, active = 0, n = 0, alt;
    uByte *p, *end = dev->ud_config_data + dev->ud_config_length;
    usb_error_t err;

    for (p = dev->ud_config_data; p < end; p += p[0]) {
        if (p[1] == UDESC_INTERFACE)
            active = p[2] == master && !p[3];
        if (!active || p[1] != UDESC_CS_INTERFACE || p[0] < 3) continue;
        if (p[2] == CDC_UNION && p[0] == 5 && p[3] == master)
            data = p[4];
        if (p[2] == CDC_ETHERNET && p[0] >= 13 && UGETW(p + 8) >= 1514)
            addr = p[3];
    }
    if (!addr || data >= 256 || data == master) return USB_STATUS_UNSUPPORTED;
    active = 0;
    for (p = dev->ud_config_data; p < end; p += p[0]) {
        if (p[1] == UDESC_INTERFACE) {
            active = p[2] == data && p[4] == 2 && p[5] == CDC_DATA && !p[7];
            if (active) {
                bcopy(p, &data_if.ui_desc, sizeof(data_if.ui_desc));
                n = 0;
            }
        } else if (active && p[1] == UDESC_ENDPOINT &&
                   UE_GET_XFERTYPE(p[3]) == UE_BULK) {
            ends[n].ue_used = 1;
            ends[n].ue_interface = &data_if;
            bcopy(p, &ends[n].ue_desc, sizeof(ends[n].ue_desc));
            data_if.ui_endpoints[n] = &ends[n];
            if (++n == 2) break;
        }
    }
    if (n != 2) return USB_STATUS_UNSUPPORTED;
    data_if.ui_used = 1;
    data_if.ui_device = dev;
    data_if.ui_endpoint_count = 2;
    err = ecm_address(addr, mac);
    alt = data_if.ui_desc.bAlternateSetting;
    if (!err && alt)
        err = request(UT_WRITE_INTERFACE, UR_SET_INTERFACE, alt, data, 0, 0);
    if (!err)
        err = request(UT_WRITE_CLASS_INTERFACE, CDC_SET_FILTER, CDC_FILTER,
                      master, 0, 0);
    return err;
}

static int
is_rtl(struct usb_device *d)
{
    return UGETW(d->ud_desc.idVendor) == 0x0bda &&
           UGETW(d->ud_desc.idProduct) == 0x8150;
}

static int
match(struct usb_interface *iface)
{
    usb_interface_descriptor_t *id = &iface->ui_desc;
    if (control_if || iface->ui_device->ud_speed != USB_SPEED_FULL) return 0;
    if (is_rtl(iface->ui_device)) return id->bInterfaceNumber == 0;
    return id->bInterfaceClass == CDC_COMM && id->bInterfaceSubClass == CDC_ECM &&
           !id->bInterfaceProtocol;
}

/* IRIX keeps the interface registered across unplug/replug. Update the
 * state field in its existing inventory record, as for IP22 devices. */
static void
inventory_state(int state)
{
    inventory_t *item = find_inventory(0, INV_NETWORK, INV_NET_ETHER,
                                       INV_ETHER_USBN, 0, -1);
    if (item) item->inv_state = state;
}

static void
release_pipes(void)
{
    usb_close_pipe(ipnet_rx_pipe);
    usb_close_pipe(ipnet_tx_pipe);
    ipnet_rx_pipe = ipnet_tx_pipe = 0;
    if (rxbuf) kmem_free(rxbuf, RX_BYTES);
    rxbuf = 0;
    discard_rx = 0;
    control_if = 0;
}

static usb_error_t
attach(struct usb_interface *iface)
{
    struct usb_interface *bulk;
    unsigned i, in = 0, out = 0, a;
    uByte mac[6];
    usb_error_t err;
    control_if = iface;
    rtl = is_rtl(iface->ui_device);
    err = rtl ? rtl_init(mac) : ecm_init(mac);
    bulk = rtl ? iface : &data_if;
    for (i = 0; !err && i < bulk->ui_endpoint_count; ++i) {
        usb_endpoint_descriptor_t *ep = &bulk->ui_endpoints[i]->ue_desc;
        if (UE_GET_XFERTYPE(ep->bmAttributes) != UE_BULK) continue;
        a = ep->bEndpointAddress;
        if (UE_GET_DIR(a)) in = a;
        else out = a;
    }
    if (!err && (!in || !out || (mac[0] & 1) ||
        !(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5])))
        err = USB_STATUS_INVALID_DESCRIPTOR;
    if (!err) err = usb_open_pipe(bulk, in, &ipnet_rx_pipe);
    if (!err) err = usb_open_pipe(bulk, out, &ipnet_tx_pipe);
    if (!err && !(rxbuf = kmem_alloc(RX_BYTES, KM_NOSLEEP)))
        err = USB_STATUS_NO_MEMORY;
    if (err) {
        /* A failed class probe must not disconnect a composite device. */
        release_pipes();
        printf("usb0: Ethernet attach failed: %s\n", usb_status_string(err));
    } else {
        static const char hex[] = "0123456789abcdef";
        char text[18];
        if (rtl) bcopy(mac, rtl_mac, sizeof(rtl_mac));
        recoveries = retry_at = 0;
        for (i = 0; i < 6; ++i) {
            text[i*3] = hex[mac[i] >> 4];
            text[i*3+1] = hex[mac[i] & 15];
            text[i*3+2] = i == 5 ? 0 : ':';
        }
        printf("usbn0: %s addr=%d MAC=%s\n",
               rtl ? "RTL8150" : "CDC ECM", iface->ui_device->ud_address, text);
        usbn_host_attach(mac);
        inventory_state(rtl ? IP64_NET_RTL8150 : IP64_NET_ECM);
    }
    return USB_STATUS_NORMAL_COMPLETION;
}

static void
detach(struct usb_interface *iface)
{
    if (iface != control_if) return;
    usbn_host_detach();
    inventory_state(IP64_NET_UNPLUGGED);
    release_pipes();
    printf("usbn0: USB adapter disconnected\n");
}

usb_error_t
ipnet_register(struct usb_core *core)
{
    static const struct usb_driver driver = { "usbn", match, attach, detach };
    return usb_driver_register(core, &driver);
}

/* A wedged RTL8150 can keep receiving while refusing every OUT.
 * Discard any partial frame and synchronise both bulk toggles through
 * ReBSD. Never reset the hub or disturb a mounted sibling disk. */
static usb_error_t
rtl_recover(void)
{
    uByte mac[6];
    usb_error_t err;
    if (retry_at && (int)((unsigned)lbolt - retry_at) < 0)
        return USB_STATUS_TIMEOUT;
    err = rtl_init(mac);
    if (!err && bcmp(rtl_mac, mac, sizeof(mac))) err = USB_STATUS_DISCONNECTED;
    if (!err) err = usb_clear_endpoint_halt(ipnet_tx_pipe);
    if (!err) err = usb_clear_endpoint_halt(ipnet_rx_pipe);
    if (!err) discard_rx = 0;
    retry_at = (unsigned)lbolt + HZ;
    ++recoveries;
    if (recoveries <= 4 || !(recoveries & (recoveries - 1)))
        printf("usbn0: RTL8150 reset #%u %s\n", recoveries,
               err ? usb_status_string(err) : "complete");
    return err;
}

int
ipnet_send(unsigned char *buf, unsigned n)
{
    struct usb_pipe *txpipe = ipnet_tx_pipe;
    size_t sent;
    unsigned max = UGETW(txpipe->up_endpoint->ue_desc.wMaxPacketSize);
    usb_error_t err;
    /* Frame boundaries are short packets. RTL8150 needs a pad byte
     * instead of the CDC terminating zero-length packet. */
    if (rtl && !(n % max)) buf[n++] = 0;
    err = usb_bulk_transfer(txpipe, buf, n, 0, 100, &sent);
    if (err == USB_STATUS_STALLED && !sent && !usb_clear_endpoint_halt(txpipe))
        err = usb_bulk_transfer(txpipe, buf, n, 0, 100, &sent);
    if (rtl && (err == USB_STATUS_STALLED || err == USB_STATUS_IO_ERROR ||
                err == USB_STATUS_TIMEOUT)) {
        /* Only replay if the failed packet could not have terminated
         * the frame. Leave uncertain delivery to the network stack. */
        if (!rtl_recover() && n - sent > max)
            err = usb_bulk_transfer(txpipe, buf, n, 0, 100, &sent);
    }
    if (!err && sent != n) err = USB_STATUS_SHORT_XFER;
    if (!err && !rtl && !(n % max))
        err = usb_bulk_transfer(txpipe, buf, 0, 0, 100, &sent);
    if (err == USB_STATUS_STALLED) usb_clear_endpoint_halt(txpipe);
    return err != 0;
}

/* Service at most one TX and one RX per turn. Return ticks until the
 * next poll, zero for immediate work, negative for the normal hub poll. */
int
ipnet_service(void)
{
    size_t n;
    usb_error_t err;
    int more;
    if (!control_if) return -1;
    more = usbn_host_work();
    if (!usbn_host_running()) return -1;
    if (usbn_rx_full()) return more ? 0 : 1;
    err = usb_bulk_transfer(ipnet_rx_pipe, rxbuf, RX_BYTES,
                            USB_XFER_SHORT_OK, 100, &n);
    if (err) {
        if (err == USB_STATUS_STALLED) usb_clear_endpoint_halt(ipnet_rx_pipe);
        if (err != USB_STATUS_CANCELLED && !discard_rx) usbn_input_error(0);
        if (n) discard_rx = 1;
    } else if (discard_rx || n == RX_BYTES) {
        /* A failed transfer can leave the tail of a frame in the NIC.
         * Drop through the next short packet, including a terminating
         * ZLP. Never deliver that tail as a new Ethernet header. */
        if (!discard_rx) usbn_input_error(0);
        discard_rx = n == RX_BYTES;
        more = 1;
    } else if (n) {
        if (rtl && n < 4) usbn_input_error(0);
        else usbn_input(0, rxbuf, rtl ? n - 4 : n);
        more = 1;
    }
    return more ? 0 : 1;
}
