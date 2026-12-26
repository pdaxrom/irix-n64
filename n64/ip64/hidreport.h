/* Descriptor parsing and input report decoding shared with host tests. */
#ifndef IP64_HID_REPORT_H
#define IP64_HID_REPORT_H
#include "include/sys/ip64hid.h"

#define HID_MAX_PACKET 64
#define HID_MAX_REPORTS 24
#define HID_MAX_FIELDS 80
#define HID_MAX_FUNCTIONS 8

struct hid_field {
    unsigned short bit, count;
    unsigned char id, function, size, flags, page, usage;
    int min, max;
};
struct hid_map {
    struct hid_field fields[HID_MAX_FIELDS];
    struct { unsigned id, bits; } report[HID_MAX_REPORTS];
    unsigned functions, reports, fields_used, numbered;
    unsigned char kind[HID_MAX_FUNCTIONS];
};
struct hid_sample {
    struct ip64_hid_state state;
    int x, y;
    unsigned absolute, contact;
};

int hid_parse(struct hid_map *, const unsigned char *, unsigned);
void hid_boot(struct hid_map *, unsigned);
int hid_decode(const struct hid_map *, unsigned, const unsigned char *,
               unsigned, struct hid_sample *);
void hid_merge_motion(struct ip64_hid_state *, const struct ip64_hid_state *);
#endif
