/* IRIX character devices for the ReBSD Joybus state and ioctl ABI. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/file.h>
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <machine/joybus.h>
#include "ip64invent.h"
#include "hidinput.h"
#include "cart.h"
#include "video.h"

#define PORTS N64_JOYBUS_PORT_COUNT
enum { PAD, MOUSE, KBD, TYPES };
static dev_t devices[TYPES * PORTS];
static const char *names[TYPES] = { "joypad", "mouse", "kbd" };
int ipjbdevflag = 0;

void
ipjb_register(void)
{
    int i;
    char name[16];
    vertex_hdl_t v;
    for (i = 0; i < TYPES * PORTS; ++i) {
        sprintf(name, "%s%d", names[i / PORTS], i % PORTS);
        if (hwgraph_char_device_add(hwgraph_root, name, "ipjb", &v) != GRAPH_SUCCESS)
            panic("IP64 cannot register %s", name);
        /* A raw keyboard sample can include a login password. */
        hwgraph_chmod(v, i / PORTS == KBD ? 0600 : 0444);
        devices[i] = vhdl_to_dev(v);
    }
    if (ip64_usb_host) iphid_nodes();
    if (!ip64_fb_width) return;
    if (hwgraph_path_add(hwgraph_root, "joybus", &v) != GRAPH_SUCCESS)
        panic("IP64 cannot register Joybus");
    device_inventory_add(vhdl_to_dev(v), INV_BUS, INV_IP64_SI, 0, 0, PORTS);
    for (i = 0; i < PORTS; ++i)
        device_inventory_add(vhdl_to_dev(v), INV_MISC, INV_IP64_JOYBUS, 0, i + 1, 0);
    hwgraph_vertex_unref(v);
}

/* SGI_INV_READ runs in process context. Keep one stable inventory slot per
 * physical port since other graph iterators can hold inv_next across a
 * copyout. IDENTIFY neither consumes keys nor resets controller state. */
int
ipjb_inventory(inventory_t *item)
{
    struct n64joybus_port info;
    int error;

    if (item->inv_type != INV_IP64_JOYBUS) return 1;
    error = n64joybus_identify_port(item->inv_unit - 1, &info);
    /* Never advertise the previous device after a failed probe. */
    item->inv_state = !error && info.present ? info.identifier : 0;
    return item->inv_state != 0;
}

static int
index_of(dev_t dev)
{
    int i;
    for (i = 0; i < TYPES * PORTS; ++i)
        if (dev == devices[i]) return i;
    return -1;
}

int
ipjbopen(dev_t *dev, int flags, int otype, cred_t *cr)
{
    if (index_of(*dev) >= 0) return 0;
    if (iphid_index(*dev) < 0) return ENXIO;
    return flags & FWRITE ? EACCES : 0;
}

int ipjbclose(dev_t dev, int flags, int otype, cred_t *cr) { return 0; }

union sample {
    struct n64joybus_port info;
    struct n64joypad_state pad;
    struct n64mouse_state mouse;
    struct n64keyboard_state kbd;
};

static int
sample(int i, int cmd, union sample *data, unsigned *size, size_t capacity)
{
    unsigned port = i % PORTS;
    if (cmd == N64JOYBUSIOC_IDENTIFY) {
        *size = sizeof(data->info);
        if (capacity < *size) return EINVAL;
        return n64joybus_identify_port(port, &data->info);
    }
    switch (i / PORTS) {
    case PAD:
        if (cmd != N64JOYPADIOC_GETSTATE) break;
        *size = sizeof(data->pad);
        if (capacity < *size) return EINVAL;
        return n64joypad_get_state(port, &data->pad);
    case MOUSE:
        if (cmd != N64MOUSEIOC_GETSTATE) break;
        *size = sizeof(data->mouse);
        if (capacity < *size) return EINVAL;
        return n64mouse_get_state(port, &data->mouse);
    case KBD:
        if (cmd != N64KBDIOC_GETSTATE) break;
        *size = sizeof(data->kbd);
        if (capacity < *size) return EINVAL;
        return n64keyboard_snapshot(port, &data->kbd);
    }
    return ENOTTY;
}

int
ipjbread(dev_t dev, uio_t *uio, cred_t *cr)
{
    static const int commands[] = {
        N64JOYPADIOC_GETSTATE, N64MOUSEIOC_GETSTATE, N64KBDIOC_GETSTATE
    };
    union sample data;
    unsigned size;
    int error, i = index_of(dev);
    if (i < 0) return iphid_read(iphid_index(dev), uio);
    if (!uio->uio_resid) return 0;
    error = sample(i, commands[i / PORTS], &data, &size, uio->uio_resid);
    if (error) return error;
    return uiomove(&data, size, UIO_READ, uio);
}

int
ipjbioctl(dev_t dev, int cmd, void *arg, int flags, cred_t *cr, int *rval)
{
    union sample data;
    unsigned size, led;
    int error, i = index_of(dev);
    if (i < 0) return iphid_index(dev) >= 0 ? ENOTTY : ENXIO;
    if (cmd == N64KBDIOC_SETLED && i / PORTS == KBD) {
        if (!(flags & FWRITE)) return EBADF;
        if (copyin(arg, &led, sizeof(led))) return EFAULT;
        n64keyboard_set_led(i % PORTS, led);
        return n64keyboard_snapshot(i % PORTS, &data.kbd);
    }
    error = sample(i, cmd, &data, &size, sizeof(data));
    if (error) return error;
    return copyout(&data, arg, size) ? EFAULT : 0;
}
