/* ReBSD lsusb output using the native IRIX inventory snapshot. */
#include <stdio.h>
#include <string.h>
#include <invent.h>
#include "usbinfo.h"

/* IP64 has one host bus. USB address zero is reserved for enumeration. */
static inventory_t *devices[128];

static void
tree(unsigned parent, int indent)
{
    unsigned i, r;
    for (i = 1; i < sizeof(devices) / sizeof(devices[0]); ++i) {
        if (!devices[i]) continue;
        r = devices[i]->inv_controller;
        if (IP64_USB_HUB(r) != parent) continue;
        if (!parent) printf("Bus %03u\n", IP64_USB_BUS(r));
        printf("%*sPort %u: Device %03u, %s, %s\n", indent, "",
               IP64_USB_PORT(r), i, usb_class_name(r), usb_speed_name(r));
        tree(i, indent + 2);
    }
}

int
main(int argc, char **argv)
{
    inventory_t *p;
    unsigned r;
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "-t"))) {
        fprintf(stderr, "usage: lsusb [-t]\n");
        return 1;
    }
    if (setinvent() < 0) {
        perror("lsusb: setinvent");
        return 1;
    }
    while ((p = getinvent()) != NULL) {
        if (p->inv_class != INV_MISC || p->inv_type != INV_IP64_USB) continue;
        if (argc == 2) {
            if (p->inv_unit < sizeof(devices) / sizeof(devices[0]))
                devices[p->inv_unit] = p;
            continue;
        }
        r = p->inv_controller;
        printf("Bus %03u Device %03u: ID %04x:%04x %s\n",
               IP64_USB_BUS(r), (unsigned)p->inv_unit,
               IP64_USB_VENDOR(p->inv_state), IP64_USB_PRODUCT(p->inv_state),
               usb_class_name(r));
    }
    if (argc == 2) tree(0, 2);
    endinvent();
    return 0;
}
