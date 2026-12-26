#ifndef IP64_HID_INPUT_H
#define IP64_HID_INPUT_H
#include "include/sys/ip64hid.h"
struct uio;
extern void iphid_nodes(void);
extern int iphid_index(dev_t);
extern int iphid_read(int, struct uio *);
extern void iphid_console(int);
extern void iphid_repeat(void);
extern int iphid_ready(void);
extern int iphid_getc(void);
#endif
