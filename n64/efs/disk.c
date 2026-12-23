/* All metadata in the image has the IRIX big-endian disk representation.
 * Use the staged EFS definitions for field widths and offsets. Never copy
 * the host's pointer-sized in-core superblock tail into the image. */
#include "efs.h"

void disk_super(struct efs *s)
{
    s->fs_size = htonl(s->fs_size);
    s->fs_firstcg = htonl(s->fs_firstcg);
    s->fs_cgfsize = htonl(s->fs_cgfsize);
    s->fs_cgisize = htons(s->fs_cgisize);
    s->fs_sectors = htons(s->fs_sectors);
    s->fs_heads = htons(s->fs_heads);
    s->fs_ncg = htons(s->fs_ncg);
    s->fs_dirty = htons(s->fs_dirty);
    s->fs_time = htonl(s->fs_time);
    s->fs_magic = htonl(s->fs_magic);
    s->fs_bmsize = htonl(s->fs_bmsize);
    s->fs_tfree = htonl(s->fs_tfree);
    s->fs_tinode = htonl(s->fs_tinode);
    s->fs_bmblock = htonl(s->fs_bmblock);
    s->fs_replsb = htonl(s->fs_replsb);
    s->fs_lastialloc = htonl(s->fs_lastialloc);
    s->fs_checksum = htonl(s->fs_checksum);
}

/* The compiler's native bitfield order is independent of byte order. */
void disk_extent(extent *ex, int encode)
{
    uint32_t words[2];
    if (encode) {
        words[0] = htonl(((uint32_t)ex->ex_magic << 24) | ex->ex_bn);
        words[1] = htonl(((uint32_t)ex->ex_length << 24) | ex->ex_offset);
        memcpy(ex, words, sizeof words);
    } else {
        memcpy(words, ex, sizeof words);
        ex->ex_magic = ntohl(words[0]) >> 24;
        ex->ex_bn = ntohl(words[0]) & 0xffffff;
        ex->ex_length = ntohl(words[1]) >> 24;
        ex->ex_offset = ntohl(words[1]) & 0xffffff;
    }
}

void disk_inode(struct efs_dinode *di, int encode)
{
    unsigned mode = (encode ? di->di_mode : ntohs(di->di_mode)) & IFMT;
    di->di_mode = htons(di->di_mode);
    di->di_nlink = htons(di->di_nlink);
    di->di_uid = htons(di->di_uid);
    di->di_gid = htons(di->di_gid);
    di->di_size = htonl(di->di_size);
    di->di_atime = htonl(di->di_atime);
    di->di_mtime = htonl(di->di_mtime);
    di->di_ctime = htonl(di->di_ctime);
    di->di_gen = htonl(di->di_gen);
    di->di_numextents = htons(di->di_numextents);
    if (mode == IFCHR || mode == IFBLK) {
        di->di_u.di_dev.odev = htons(di->di_u.di_dev.odev);
        di->di_u.di_dev.ndev = htonl(di->di_u.di_dev.ndev);
    } else {
        for (int i = 0; i < EFS_DIRECTEXTENTS; ++i)
            disk_extent(&di->di_u.di_extents[i], encode);
    }
}
