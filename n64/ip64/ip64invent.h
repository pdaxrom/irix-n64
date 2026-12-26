#ifndef IP64_INVENT_H
#define IP64_INVENT_H
/* Private subtypes in the stock IRIX inventory classes. Keep the o32
 * inventory_t layout and the standard class, controller and unit filters. */
#define INV_IP64_RCP       0x6400  /* INV_IOBD, MI_VERSION */
#define INV_IP64_CART      0x6401  /* INV_IOBD, firmware bytes */
#define INV_IP64_PI        0x6402  /* INV_BUS */
#define INV_IP64_SI        0x6403  /* INV_BUS, number of Joybus ports */
#define INV_IP64_VI        0x6404  /* INV_VIDEO, TV standard */
#define INV_IP64_FB        0x6405  /* INV_GRAPHICS, width:height:depth */
#define INV_IP64_AI        0x6406  /* INV_AUDIO */
#define INV_IP64_UART      0x6407  /* INV_SERIAL, enabled cart capabilities */
#define INV_IP64_FLASH     0x6408  /* INV_DISK, bytes */
#define INV_IP64_JOYBUS    0x6409  /* INV_MISC, physical port 1..4, device ID */
#define INV_IP64_VAR       0x640a  /* INV_DISK, logical KiB */
#define INV_IP64_ZRAM      0x640b  /* INV_DISK, logical KiB */
#define INV_IP64_CART_IO   0x640c  /* INV_MISC, cartridge feature bits */
#define INV_IP64_USB       0x640d  /* INV_MISC, USB address, VID:PID */
#define INV_IP64_HID       0x640e  /* INV_MISC, kind, unit, USB address:interface */

/* USB units are device addresses. The controller word describes the
 * route from the root port, including speed and descriptor class. */
#define IP64_USB_ROUTE(bus,hub,port,speed,cls) \
    (((unsigned)(bus) << 28) | ((speed) << 24) | ((hub) << 16) | ((port) << 8) | (cls))
#define IP64_USB_BUS(r)    ((unsigned)(r) >> 28)
#define IP64_USB_SPEED(r)  (((r) >> 24) & 15)
#define IP64_USB_HUB(r)    (((r) >> 16) & 255)
#define IP64_USB_PORT(r)   (((r) >> 8) & 255)
#define IP64_USB_CLASS(r)  ((r) & 255)
#define IP64_USB_VENDOR(v) ((unsigned)(v) >> 16)
#define IP64_USB_PRODUCT(v) ((unsigned)(v) & 65535)

/* Ethernet uses the controller field to distinguish drivers. */
#define INV_ETHER_USBN     0x64
#define IP64_NET_DEVICE    0
#define IP64_NET_RTL8150   1
#define IP64_NET_ECM       2
#define IP64_NET_UNPLUGGED 3

#define IP64_FB_MODE(w,h,d) (((w) << 18) | ((h) << 8) | (d))
#define IP64_FB_WIDTH(m)   ((unsigned)(m) >> 18)
#define IP64_FB_HEIGHT(m)  (((m) >> 8) & 0x3ff)
#define IP64_FB_DEPTH(m)   ((m) & 0xff)
#endif
