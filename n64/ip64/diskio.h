/* Raw USB disk ioctls. The READ CAPACITY(10) backend uses 512-byte LBAs. */
#ifndef IP64_DISKIO_H
#define IP64_DISKIO_H
#include <sys/ioccom.h>

struct ip64_diskinfo {
    unsigned start;
    unsigned count;
};

#define IP64_DISK_INFO   _IOR('U', 40, struct ip64_diskinfo)
#define IP64_DISK_RESCAN _IO('U', 41)
#endif
