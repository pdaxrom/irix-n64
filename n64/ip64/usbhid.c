/* ReBSD interface driver for IP64. Only the USB worker owns the pipe,
 * descriptor map and report buffer. TTY and raw readers see snapshots. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include <sys/uio.h>
#include <usb/usbvar.h>
#include <usb/usbhid.h>
#include <usb/usb_task.h>
#include <input/kbd.h>
#include "hidreport.h"
#include "hidinput.h"
#include "keyrepeat.h"
#include "../common/tty-key.h"
#include "ip64invent.h"

#define REPORT_DESCRIPTOR 0x22
#define OUTPUT_REPORT 2
#define KEY_SCROLL_LOCK 0x47
#define KEY_NUM_LOCK 0x53
#define DESCRIPTOR_LIMIT 2048
#define NUNITS (IP64_HID_TYPES * IP64_HID_UNITS)

struct hid_softc {
    struct hid_map map;
    struct usb_pipe *pipe;
    struct usb_xfer *xfer;
    struct usb_task led_task;
    unsigned char leds[HID_MAX_FUNCTIONS];
    unsigned pending, warned;
    uByte report[HID_MAX_PACKET];
    int rearming;
};

static struct hid_unit {
    dev_t dev;
    struct hid_softc *owner;
    unsigned function;
    struct hid_sample sample;
    struct kbd_mapper mapper;
} units[NUNITS];
static const char *names[] = IP64_HID_NAMES;
static unsigned attached;
static int registered;
static struct {
    unsigned char data[128];
    unsigned head, tail;
    struct hid_unit *source;
    struct ip64_repeat repeat;
    int open;
} tty;

void
iphid_nodes(void)
{
    unsigned i, type;
    vertex_hdl_t v;
    char name[24];
    for (i = 0; i < NUNITS; ++i) {
        type = i / IP64_HID_UNITS;
        sprintf(name, "%s%d", names[type], i % IP64_HID_UNITS);
        if (hwgraph_char_device_add(hwgraph_root, name, "ipjb", &v) != GRAPH_SUCCESS)
            panic("IP64 cannot register %s", name);
        hwgraph_chmod(v, type + 1 == IP64_HID_KEYBOARD ? 0600 : 0444);
        units[i].dev = vhdl_to_dev(v);
        device_inventory_add(units[i].dev, INV_MISC, INV_IP64_HID, 0, i, 0);
    }
    registered = 1;
}

int
iphid_inventory(inventory_t *inv)
{
    unsigned i = inv->inv_unit;
    struct ip64_hid_state *st;
    int s;
    if (i >= NUNITS) return 0;
    s = splhi();
    if (!units[i].owner) {
        splx(s);
        return 0;
    }
    st = &units[i].sample.state;
    inv->inv_controller = st->kind;
    inv->inv_unit = i % IP64_HID_UNITS;
    inv->inv_state = (st->address << 8) | st->interface_number;
    splx(s);
    return 1;
}

int
iphid_index(dev_t dev)
{
    int i;
    if (registered)
        for (i = 0; i < NUNITS; ++i)
            if (units[i].dev == dev) return i;
    return -1;
}

int
iphid_read(int index, struct uio *uio)
{
    struct ip64_hid_state state, *st;
    int s;
    if (index < 0 || index >= NUNITS) return ENXIO;
    if (!uio->uio_resid) return 0;
    if (uio->uio_resid < sizeof(state)) return EINVAL;
    s = splhi();
    if (!units[index].owner) {
        splx(s);
        return ENODEV;
    }
    st = &units[index].sample.state;
    state = *st;
    st->dx = st->dy = st->wheel = 0;
    splx(s);
    return uiomove(&state, sizeof(state), UIO_READ, uio);
}

/* Separate from the SI queue. Drop input outside a TV session and
 * discard typeahead at last close. No STREAMS calls in USB callbacks. */
void
iphid_console(int open)
{
    int s = splhi();
    tty.open = open;
    tty.head = tty.tail = 0;
    tty.source = 0;
    splx(s);
}

int iphid_ready(void) { return tty.head != tty.tail; }

int
iphid_getc(void)
{
    int ch = -1, s = splhi();
    if (iphid_ready()) {
        ch = tty.data[tty.tail];
        tty.tail = (tty.tail + 1) % sizeof(tty.data);
    }
    splx(s);
    return ch;
}

static void
emit(void *arg, int ch)
{
    unsigned next = (tty.head + 1) % sizeof(tty.data);
    if (!tty.open || next == tty.tail) return;
    tty.data[tty.head] = ipcu_keyboard_char(ch);
    tty.head = next;
}

/* Called by the existing tport STREAMS timer, even when SET_IDLE has
 * suppressed unchanged reports. Never synthesize raw HID input. */
void
iphid_repeat(void)
{
    struct hid_unit *u;
    int s;
    if (!tty.source) return;
    s = splhi();
    u = tty.source;
    if (u && !iphid_ready() && ip64_repeat_due(&tty.repeat, lbolt))
        kbd_mapper_key_down(&u->mapper, u->sample.state.keys[28],
                            tty.repeat.key, emit, 0);
    splx(s);
}

static void
queue_leds(struct hid_softc *sc, unsigned fn, unsigned changed)
{
    unsigned i;
    for (i = 0; i < sc->map.outputs; ++i) {
        const struct hid_output *r = &sc->map.output[i];
        if (r->function == fn && (r->mask & changed)) sc->pending |= 1u << i;
    }
    if (sc->pending) usb_task_schedule(&sc->led_task);
}

static void
keyboard(struct hid_unit *u, const struct ip64_hid_state *st)
{
    struct hid_softc *sc = u->owner;
    unsigned old = sc->leds[u->function], leds = old;
    unsigned j, k, pressed, head;
    if (tty.source == u && !IP64_KEY_DOWN(st, tty.repeat.key)) tty.source = 0;
    for (j = 0; j < 28; ++j) {
        pressed = st->keys[j] & ~u->sample.state.keys[j];
        for (k = 8*j; pressed; ++k, pressed >>= 1) {
            if (!(pressed & 1)) continue;
            if (k == KEY_NUM_LOCK) leds ^= HID_LED_NUM;
            if (k == KEY_SCROLL_LOCK) leds ^= HID_LED_SCROLL;
            head = tty.head;
            kbd_mapper_key_down(&u->mapper, st->keys[28], k, emit, 0);
            /* Lock keys and unmapped usages emit no console bytes. */
            if (head != tty.head) {
                tty.source = u;
                ip64_repeat_start(&tty.repeat, k, lbolt);
            }
        }
    }
    /* ReBSD's mapper owns Caps Lock, including on keyboards without LEDs. */
    if (u->mapper.km_caps_lock) leds |= HID_LED_CAPS;
    else leds &= ~HID_LED_CAPS;
    if (leds != old) {
        sc->leds[u->function] = leds;
        queue_leds(sc, u->function, old ^ leds);
    }
}

static void
deliver(struct hid_softc *sc, unsigned length)
{
    struct hid_unit *u;
    struct hid_sample next;
    unsigned i;
    int s;
    for (i = 0; i < NUNITS; ++i) {
        u = &units[i];
        if (u->owner != sc) continue;
        /* Only this worker changes keys and absolute position. A reader
         * may consume motion during decode, so merge it at publication. */
        next = u->sample;
        next.state.dx = next.state.dy = next.state.wheel = 0;
        if (!hid_decode(&sc->map, u->function, sc->report, length, &next)) continue;
        s = splhi();
        if (next.state.kind == IP64_HID_MOUSE)
            hid_merge_motion(&next.state, &u->sample.state);
        if (next.state.kind == IP64_HID_KEYBOARD) keyboard(u, &next.state);
        u->sample = next;
        splx(s);
    }
}

static void
hid_intr(struct usb_xfer *xfer, void *arg, usb_error_t status)
{
    struct hid_softc *sc = arg;
    if (sc->rearming || status == USB_STATUS_CANCELLED ||
        status == USB_STATUS_DISCONNECTED) return;
    if (!status) deliver(sc, xfer->ux_actlen);
    /* A failed submission can complete synchronously. */
    sc->rearming = 1;
    status = usb_submit_xfer(xfer);
    sc->rearming = 0;
    if (status && status != USB_STATUS_IN_PROGRESS)
        printf("usb0: HID rearm failed: %s\n", usb_status_string(status));
}

static usb_error_t
request(struct usb_interface *iface, unsigned type, unsigned code, unsigned value,
        uByte *data, unsigned length)
{
    usb_device_request_t req;
    size_t actual;
    usb_error_t e;
    req.bmRequestType = type;
    req.bRequest = code;
    USETW(req.wValue, value);
    USETW(req.wIndex, iface->ui_desc.bInterfaceNumber);
    USETW(req.wLength, length);
    e = usb_control_request(iface->ui_device, &req, data, length, USB_ENUM_TIMEOUT_MS, &actual);
    return !e && actual != length ? USB_STATUS_SHORT_XFER : e;
}

/* The host worker runs this after rearming interrupt IN, outside splhi.
 * A receiver may reject LED writes. Keep input working and never spin
 * on a failed output request. */
static void
send_leds(void *arg)
{
    struct usb_interface *iface = arg;
    struct hid_softc *sc = iface->ui_private;
    uByte data[HID_MAX_PACKET];
    unsigned i, len;
    usb_error_t err;
    for (i = 0; i < sc->map.outputs; ++i) {
        const struct hid_output *r = &sc->map.output[i];
        if (!(sc->pending & (1u << i))) continue;
        sc->pending &= ~(1u << i);
        len = hid_encode_leds(r, sc->leds[r->function], data);
        err = request(iface, UT_WRITE_CLASS_INTERFACE, UR_SET_REPORT,
                      (OUTPUT_REPORT << 8) | r->id, data, len);
        if (err && !sc->warned) {
            printf("usb0: HID addr=%d interface=%d LEDs: %s\n",
                   iface->ui_device->ud_address, iface->ui_desc.bInterfaceNumber,
                   usb_status_string(err));
            sc->warned = 1;
        }
    }
}

/* The HID descriptor belongs to this interface and alternate setting.
 * Other interfaces may have unrelated reports or be vendor-specific. */
static unsigned
report_length(struct usb_interface *iface)
{
    struct usb_device *dev = iface->ui_device;
    const uByte *p = dev->ud_config_data;
    unsigned left = dev->ud_config_length, len, i;
    int match = 0;
    while (left >= 2) {
        len = p[0];
        if (len < 2 || len > left) return 0;
        if (p[1] == UDESC_INTERFACE)
            match = len >= 9 && p[2] == iface->ui_desc.bInterfaceNumber &&
                p[3] == iface->ui_desc.bAlternateSetting;
        if (match && p[1] == UDESC_HID && len >= 9) {
            for (i = 0; i < p[5] && 9 + i*3 <= len; ++i)
                if (p[6+i*3] == REPORT_DESCRIPTOR) return UGETW(p + 7 + i*3);
        }
        p += len;
        left -= len;
    }
    return 0;
}

static int
configure(struct usb_interface *iface, struct hid_map *m)
{
    unsigned n = report_length(iface), kind = 0;
    uByte *d;
    int ok = 0;
    if (iface->ui_desc.bInterfaceSubClass == UISUBCLASS_BOOT) {
        if (iface->ui_desc.bInterfaceProtocol == UIPROTO_BOOT_KEYBOARD)
            kind = IP64_HID_KEYBOARD;
        if (iface->ui_desc.bInterfaceProtocol == UIPROTO_BOOT_MOUSE)
            kind = IP64_HID_MOUSE;
    }
    if (n && n <= DESCRIPTOR_LIMIT && (d = kmem_alloc(n, KM_NOSLEEP)) != 0) {
        if (!request(iface, UT_READ_INTERFACE, UR_GET_DESCRIPTOR,
                     REPORT_DESCRIPTOR << 8, d, n))
            ok = hid_parse(m, d, n);
        kmem_free(d, n);
    }
    if (!ok) {
        if (!kind || request(iface, UT_WRITE_CLASS_INTERFACE, UR_SET_PROTOCOL,
                             USB_HID_PROTOCOL_BOOT, 0, 0)) return 0;
        hid_boot(m, kind);
    } else if (kind) {
        /* Report protocol is also the power-on default. */
        (void)request(iface, UT_WRITE_CLASS_INTERFACE, UR_SET_PROTOCOL,
                      USB_HID_PROTOCOL_REPORT, 0, 0);
    }
    (void)request(iface, UT_WRITE_CLASS_INTERFACE, UR_SET_IDLE, 0, 0, 0);
    return 1;
}

static void
detach(struct usb_interface *iface)
{
    struct hid_softc *sc = iface->ui_private;
    unsigned i;
    int s;
    if (!sc) return;
    usb_task_cancel(&sc->led_task);
    iface->ui_private = 0;
    s = splhi();
    for (i = 0; i < NUNITS; ++i) {
        if (units[i].owner != sc) continue;
        if (tty.source == &units[i]) tty.source = 0;
        units[i].owner = 0;
        bzero(&units[i].sample, sizeof(units[i].sample));
        --attached;
    }
    splx(s);
    if (sc->xfer) usb_free_xfer(sc->xfer);
    if (sc->pipe) usb_close_pipe(sc->pipe);
    kmem_free(sc, sizeof(*sc));
}

static int
match(struct usb_interface *iface)
{
    return iface->ui_desc.bInterfaceClass == UICLASS_HID ? 100 : 0;
}

static usb_error_t
attach(struct usb_interface *iface)
{
    struct hid_softc *sc;
    struct hid_unit *u;
    usb_endpoint_descriptor_t *ep;
    usb_error_t err;
    unsigned i, j, addr, packet = 0, fn, kind, unit, count = 0;
    for (i = 0; i < iface->ui_endpoint_count; ++i) {
        ep = &iface->ui_endpoints[i]->ue_desc;
        addr = ep->bEndpointAddress;
        if (UE_GET_XFERTYPE(ep->bmAttributes) != UE_INTERRUPT ||
            !UE_GET_DIR(addr) || (addr & 0x70) || !UE_GET_ADDR(addr) || !ep->bInterval)
            continue;
        packet = UGETW(ep->wMaxPacketSize);
        if (packet && packet <= HID_MAX_PACKET) break;
    }
    if (i == iface->ui_endpoint_count || !registered) return 0;
    sc = kmem_zalloc(sizeof(*sc), KM_NOSLEEP);
    if (!sc) return 0;
    iface->ui_private = sc;
    usb_task_init(&sc->led_task, send_leds, iface);
    if (!configure(iface, &sc->map)) goto skip;
    err = usb_open_pipe(iface, addr, &sc->pipe);
    if (err) goto fail;
    sc->xfer = usb_alloc_xfer(iface->ui_device);
    if (!sc->xfer) { err = USB_STATUS_NO_MEMORY; goto fail; }
    for (fn = 0; fn < sc->map.functions; ++fn) {
        for (j = 0; j < sc->map.fields_used; ++j)
            if (sc->map.fields[j].function == fn) break;
        if (j == sc->map.fields_used) continue;
        kind = sc->map.kind[fn];
        for (unit = 0; unit < IP64_HID_UNITS; ++unit) {
            u = &units[(kind-1)*IP64_HID_UNITS + unit];
            if (!u->owner) break;
        }
        if (unit == IP64_HID_UNITS) continue;
        u->function = fn;
        u->sample.state.kind = kind;
        u->sample.state.address = iface->ui_device->ud_address;
        u->sample.state.interface_number = iface->ui_desc.bInterfaceNumber;
        u->sample.state.hat = -1;
        u->sample.contact = 1;
        kbd_mapper_init(&u->mapper);
        u->owner = sc;
        if (kind == IP64_HID_KEYBOARD)
            queue_leds(sc, fn, HID_LED_CAPS | HID_LED_NUM | HID_LED_SCROLL);
        ++count;
        ++attached;
    }
    if (!count) goto skip;
    usb_setup_xfer(sc->xfer, sc->pipe, sc, sc->report, packet,
                   USB_XFER_SHORT_OK, 0, hid_intr);
    err = usb_submit_xfer(sc->xfer);
    if (err && err != USB_STATUS_IN_PROGRESS) goto fail;
    for (i = 0; i < NUNITS; ++i)
        if (units[i].owner == sc)
            printf("%s%d: USB addr=%d interface=%d interrupt IN %x\n",
                   names[i/IP64_HID_UNITS], i%IP64_HID_UNITS,
                   iface->ui_device->ud_address, iface->ui_desc.bInterfaceNumber, addr);
    return 0;
fail:
    printf("usb0: HID interface %d: %s\n", iface->ui_desc.bInterfaceNumber,
           usb_status_string(err));
skip:
    /* A vendor-only or unsupported collection must never detach siblings. */
    detach(iface);
    return USB_STATUS_NORMAL_COMPLETION;
}

int iphid_ticks(int ticks) { return attached && (ticks < 0 || ticks > 1) ? 1 : ticks; }

usb_error_t
iphid_register(struct usb_core *core)
{
    static const struct usb_driver driver = { "hid", match, attach, detach };
    return usb_driver_register(core, &driver);
}
