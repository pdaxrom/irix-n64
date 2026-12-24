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

/* Ethernet uses the controller field to distinguish drivers. */
#define INV_ETHER_USBN     0x64

#define IP64_FB_MODE(w,h,d) (((w) << 18) | ((h) << 8) | (d))
#define IP64_FB_WIDTH(m)   ((unsigned)(m) >> 18)
#define IP64_FB_HEIGHT(m)  (((m) >> 8) & 0x3ff)
#define IP64_FB_DEPTH(m)   ((m) & 0xff)
#endif
