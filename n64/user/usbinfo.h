/* Shared display names for the IP64 USB inventory. */
#ifndef IP64_USBINFO_H
#define IP64_USBINFO_H
#include "ip64invent.h"

static const char *
usb_class_name(unsigned route)
{
    switch (IP64_USB_CLASS(route)) {
    case 0: return "Per interface";
    case 1: return "Audio";
    case 2: return "Communications";
    case 3: return "HID";
    case 6: return "Imaging";
    case 7: return "Printer";
    case 8: return "Mass Storage";
    case 9: return "Hub";
    case 10: return "CDC Data";
    case 14: return "Video";
    case 0xef: return "Miscellaneous";
    case 0xff: return "Vendor Specific";
    default: return "Unknown";
    }
}

static const char *
usb_speed_name(unsigned route)
{
    switch (IP64_USB_SPEED(route)) {
    case 1: return "1.5M";
    case 2: return "12M";
    case 3: return "480M";
    default: return "unknown speed";
    }
}
#endif
