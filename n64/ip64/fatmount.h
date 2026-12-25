/* Fixed-width mount data shared by mount(2) callers and IP64 FAT. */
#ifndef IP64_FATMOUNT_H
#define IP64_FATMOUNT_H
struct ipfat_args {
    unsigned uid;
    unsigned gid;
    unsigned mask;
};
#endif
