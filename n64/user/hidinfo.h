/* Use one inventory format for hinv and n64input. */
#ifndef IP64_HIDINFO_H
#define IP64_HIDINFO_H
#include "ip64invent.h"
#include "include/sys/ip64hid.h"

static const char *hid_nodes[] = IP64_HID_NAMES;

static void
show_hid(inventory_t *p)
{
    static const char *labels[] = {"keyboard", "mouse", "gamepad"};
    unsigned k = p->inv_controller;
    if (k < 1 || k > IP64_HID_TYPES) return;
    printf("USB HID %s: device %u interface %u (/hw/%s%u)\n",
           labels[k-1], (unsigned)p->inv_state >> 8,
           (unsigned)p->inv_state & 255, hid_nodes[k-1], (unsigned)p->inv_unit);
}
#endif
