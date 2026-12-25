/* Probe only the formats supported on an IP64 USB partition. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/fs/efs.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <fs/fat/fat.h>
#include "media.h"

int
main(int argc, char **argv)
{
    struct ip64_diskinfo info;
    struct fat_volume volume;
    union { struct efs sb; unsigned char sector[BBSIZE]; } buf;
    int fd;
    if (argc != 2) {
        fprintf(stderr, "usage: fstyp raw-partition\n");
        return 2;
    }
    fd = disk_open(argv[1], O_RDONLY, PARTITION);
    if (fd < 0 || ioctl(fd, IP64_DISK_INFO, &info) ||
        read(fd, buf.sector, BBSIZE) != BBSIZE) {
        perror(argv[1]);
        return 1;
    }
    if (!fat_volume_parse(&volume, buf.sector, info.count)) {
        printf("fat%u\n", volume.fv_type);
        return 0;
    }
    if (read(fd, buf.sector, BBSIZE) == BBSIZE &&
        IS_EFS_MAGIC(buf.sb.fs_magic) && buf.sb.fs_size > 0 &&
        buf.sb.fs_size <= info.count) {
        puts("efs");
        return 0;
    }
    fprintf(stderr, "%s: unrecognized filesystem\n", argv[1]);
    return 1;
}
