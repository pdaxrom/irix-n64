/* Device discovery for the SGI EFS and ReBSD disk utilities. IP64 has
 * partition-relative raw nodes instead of an SGI volume header. */
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <diskinfo.h>
#include "media.h"

int
disk_open(const char *path, int flags, enum media_kind kind)
{
    struct ip64_diskinfo info;
    int fd = open(path, flags);
    if (fd < 0) return -1;
    if (ioctl(fd, IP64_DISK_INFO, &info) == 0 && info.count &&
        (info.start != 0) == (kind == PARTITION)) return fd;
    close(fd);
    errno = ENODEV;
    return -1;
}

__int64_t
findsize(char *path)
{
    struct ip64_diskinfo info;
    int fd = disk_open(path, O_RDONLY, PARTITION);
    int error;
    if (fd < 0) return -1;
    error = ioctl(fd, IP64_DISK_INFO, &info);
    close(fd);
    return error ? -1 : (__int64_t)info.count;
}

/* Both SGI programs use libdisk bigio on large partitions. */
char *
findrawpath(char *path)
{
    return findsize(path) > 0 ? path : NULL;
}
