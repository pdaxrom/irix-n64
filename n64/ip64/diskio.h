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
/* A separate endpoint for fsck. It is never a disk or a partition
 * accepted by fdisk, mkfs or efscopy. */
#define IP64_ROOT_SIZE   _IOR('U', 42, unsigned)
#define IP64_ROOT_CHECK  _IO('U', 43)
#endif
