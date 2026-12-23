/* Host definitions for the user-space IRIX EFS headers. */
#ifndef IP64_IMAGE_H
#define IP64_IMAGE_H
#include <arpa/inet.h>
#include <err.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

typedef unsigned char unchar;
typedef unsigned short ushort;
typedef short o_dev_t;
typedef unsigned int major_t, minor_t;
typedef void mutex_t;

#define BBSHIFT 9
#define BBSIZE (1 << BBSHIFT)
#define BBMASK (BBSIZE - 1)
#define BBTOB(n) ((off_t)(n) << BBSHIFT)
#define BTOBB(n) (((uint64_t)(n) + BBMASK) >> BBSHIFT)
#define BTOBBT(n) ((n) >> BBSHIFT)
#define BITSPERBYTE CHAR_BIT

/* IRIX SVR3 and SVR4 device numbers have different minor widths. */
#define O_MAXMAJ 0x7f
#define O_MAXMIN 0xff
#define O_BITSMINOR 8
#define L_MAXMAJ 0x1ff
#define L_MAXMIN 0x3ffff
#define L_BITSMINOR 18
#undef makedev
#define makedev(maj,min) (((maj) << L_BITSMINOR) | (min))

#define EFS 1
#define EFS_IMAGE 1
#include "sys/fs/efs.h"
_Static_assert(sizeof(extent) == 8, "EFS extent size");
_Static_assert(sizeof(struct efs_dinode) == 128, "EFS disk inode size");
_Static_assert(offsetof(struct efs_dinode, di_u) == 32, "EFS data offset");
_Static_assert(sizeof(struct efs_dirblk) == BBSIZE, "EFS directory block");
_Static_assert(offsetof(struct efs, fs_checksum) == 88, "EFS checksum offset");

/* Directory entries are only two-byte aligned. */
static inline void put_inum(void *entry, uint32_t number)
{
    number = htonl(number);
    memcpy(entry, &number, sizeof number);
}
#define EFS_SET_INUM(entry,ino) put_inum((entry),(ino))

void disk_super(struct efs *);
void disk_inode(struct efs_dinode *, int encode);
void disk_extent(extent *, int encode);
uint32_t disk_checksum(const void *);

void image_args(int, char **);
void image_create(void);
void image_finish(void);
int image_input(const char *);
int32_t image_time(time_t);
#endif
