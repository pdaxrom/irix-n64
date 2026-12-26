/* Single-target IP64 front end for SGI efscopy. The workstation program
 * caches both inode tables, all directories and two large AIO buffers.
 * Keep SGI's extent remapping and stream in inode number order instead. */
#include "copyio.h"
#include "media.h"
#include <sys/statvfs.h>
#include <string.h>

#define CHUNK 64
static char data[CHUNK * BBSIZE];
static int writing, verbose;
static unsigned released;
static struct efs_dinode inodes[CHUNK * EFS_INOPBB];

void
copy_error(const char *msg)
{
    fprintf(stderr, "efscopy: %s\n", msg);
    exit(1);
}

/* nlib calls this interface for indirect extents. A failed seek or
 * short transfer must stop the copy before publishing a clean root. */
int
efs_rdwrb(int op, int fd, char *buf, efs_daddr_t block, int n)
{
    off64_t pos = (off64_t)block * BBSIZE;
    int done = 0;
    if (lseek64(fd, pos, SEEK_SET) != pos) copy_error("seek failed");
    while (done < n) {
        int bytes = MIN(n - done, CHUNK) * BBSIZE;
        if (op == SGI_READB) {
            if (read(fd, buf, bytes) != bytes) copy_error("short read");
        } else if (!writing || write(fd, buf, bytes) != bytes)
            copy_error("write failed, check the target with fsck");
        done += bytes / BBSIZE;
        buf += bytes;
    }
    return done;
}

void
copy(int src, efs_daddr_t from, int dst, efs_daddr_t to, int n)
{
    while (n > 0) {
        int part = MIN(n, CHUNK);
        efs_readb(src, data, from, part);
        efs_writeb(dst, data, to, part);
        from += part;
        to += part;
        n -= part;
    }
}

void
datacopy(int fd, char *buf, efs_daddr_t to, int n)
{
    if (writing) efs_writeb(fd, buf, to, n);
}

static int
mapblocks(struct efs *fs)
{
    return BTOBB(fs->fs_bmsize);
}

/* Accept the standard layout produced by mkfs_efs on IP64. Bound every
 * offset, including the optional replica, by the actual partition. */
static void
load(EFS_MOUNT *mp, unsigned blocks)
{
    struct efs *fs = mp->m_fs = calloc(1, BBSIZE);
    if (!fs) copy_error("no memory for superblock");
    efs_readb(mp->m_fd, (char *)fs, EFS_SUPERBB, 1);
    if (fs->fs_magic != EFS_MAGIC || fs->fs_dirty != EFS_CLEAN ||
        fs->fs_checksum != efs_checksum(fs) || fs->fs_size <= 0 ||
        fs->fs_size > 0xffffff || fs->fs_size > blocks ||
        fs->fs_ncg <= 0 || fs->fs_cgisize <= 0 ||
        fs->fs_cgisize > 32767 / EFS_INOPBB || fs->fs_cgfsize <= fs->fs_cgisize ||
        fs->fs_size != fs->fs_firstcg + (off64_t)fs->fs_ncg * fs->fs_cgfsize ||
        fs->fs_tinode < 0 || fs->fs_tinode > CAPACITYINODES(fs) ||
        fs->fs_tfree < 0 || fs->fs_tfree > CAPACITYBLKS(fs) ||
        fs->fs_bmsize != (fs->fs_size + 7) / 8 || fs->fs_bmblock ||
        fs->fs_firstcg < EFS_BITMAPBB + mapblocks(fs) ||
        (fs->fs_replsb && (fs->fs_replsb < fs->fs_size || fs->fs_replsb >= blocks)))
        copy_error("expected a clean, valid mkfs_efs volume");
    EFS_SETUP_SUPERB(fs);
    mp->m_bitmap = malloc(mapblocks(fs) * BBSIZE);
    if (!mp->m_bitmap) copy_error("no memory for bitmap");
    efs_readb(mp->m_fd, mp->m_bitmap, EFS_BITMAPBB, mapblocks(fs));
}

/* Claim each physical extent once during validation. EFS free bits
 * are set, so releasing an already-free block also detects overlaps. */
static void
release_extent(EFS_MOUNT *mp, extent *ex)
{
    struct efs *fs = mp->m_fs;
    int b = ex->ex_bn, n = ex->ex_length, off;
    if (ex->ex_magic || !n || n > EFS_MAXEXTENTLEN ||
        b < fs->fs_firstcg || b + n > fs->fs_size)
        copy_error("invalid extent");
    off = (b - fs->fs_firstcg) % fs->fs_cgfsize;
    if (off < fs->fs_cgisize || off + n > fs->fs_cgfsize)
        copy_error("extent outside cylinder group data");
    if (!writing) {
        released += n;
        for (; n--; b++) {
            if (btst(mp->m_bitmap, b)) copy_error("duplicate or free extent");
            bset(mp->m_bitmap, b);
        }
    }
}

static extent *
extents(EFS_MOUNT *mp, struct efs_dinode *di, efs_ino_t ino)
{
    extent *ex = di->di_u.di_extents;
    int i, count = di->di_numextents, blocks = 0;
    if (di->di_size <= 0 || count <= 0) copy_error("invalid file size or extent count");
    if (count > EFS_DIRECTEXTENTS) {
        int total = ex->ex_offset;
        if (!total || total > EFS_DIRECTEXTENTS) copy_error("bad indirect extent count");
        for (i = 0; i < total; i++) {
            release_extent(mp, ex + i);
            blocks += ex[i].ex_length;
        }
        if (blocks != BTOBB(count * sizeof(extent))) copy_error("invalid indirect extent size");
        ex = efs_getextents(mp, di, ino);
        if (!ex) copy_error("cannot read indirect extents");
    }
    blocks = 0;
    for (i = 0; i < count; i++) {
        release_extent(mp, ex + i);
        if (ex[i].ex_offset != blocks) copy_error("non-contiguous logical offsets");
        blocks += ex[i].ex_length;
    }
    if (blocks != BTOBB(di->di_size)) copy_error("size does not match extents");
    return ex;
}

/* Check the actual entries, including every preallocated lost+found
 * block. A target with just one small file also fits SGI's count test. */
static void
empty_dir(EFS_MOUNT *mp, struct efs_dinode *di, efs_ino_t ino, int lost)
{
    struct efs_dirblk db;
    extent *ex;
    int i, j, k, seen = 0, root = ino == EFS_ROOTINO;
    if ((di->di_mode & IFMT) != IFDIR || di->di_numextents > EFS_DIRECTEXTENTS ||
        di->di_size % BBSIZE) copy_error("destination is not empty");
    ex = extents(mp, di, ino);
    for (i = 0; i < di->di_numextents; i++) {
        for (j = 0; j < ex[i].ex_length; j++) {
            efs_readb(mp->m_fd, (char *)&db, ex[i].ex_bn + j, 1);
            if (db.magic != EFS_DIRBLK_MAGIC || db.slots > EFS_MAXENTS)
                copy_error("bad destination directory");
            for (k = 0; k < db.slots; k++) {
                struct efs_dent *de;
                int off = EFS_SLOTAT(&db, k), bit;
                if (!off) continue;
                if (off < EFS_DIRBLK_HEADERSIZE + db.slots || off + 5 > BBSIZE)
                    copy_error("bad directory slot");
                de = EFS_SLOTOFF_TO_DEP(&db, off);
                if (off + 5 + de->d_namelen > BBSIZE) copy_error("bad directory name");
                if (ISDOT(de->d_name, de->d_namelen) && EFS_GET_INUM(de) == ino) bit = 1;
                else if (de->d_namelen == 2 && !memcmp(de->d_name, "..", 2) &&
                         EFS_GET_INUM(de) == EFS_ROOTINO) bit = 2;
                else if (root && lost && de->d_namelen == 10 &&
                         !memcmp(de->d_name, "lost+found", 10) &&
                         EFS_GET_INUM(de) == EFS_ROOTINO + 1) bit = 4;
                else copy_error("destination is not empty");
                if (seen & bit) copy_error("duplicate directory entry");
                seen |= bit;
            }
        }
    }
    if (seen != (root && lost ? 7 : 3)) copy_error("unexpected directory layout");
}

static void
check_empty(EFS_MOUNT *mp)
{
    struct efs *fs = mp->m_fs;
    int cg, b, i, n, dirs = CAPACITYINODES(fs) - fs->fs_tinode;
    int used = 0, found = 0;
    if (dirs != 1 && dirs != 2) copy_error("destination is not empty");
    for (cg = 0; cg < fs->fs_ncg; cg++) {
        int base = EFS_CGIMIN(fs, cg);
        for (b = 0; b < fs->fs_cgisize; b += n) {
            n = MIN(CHUNK, fs->fs_cgisize - b);
            efs_readb(mp->m_fd, (char *)inodes, base + b, n);
            for (i = 0; i < n * EFS_INOPBB; i++) {
                int ino = cg * fs->fs_ipcg + b * EFS_INOPBB + i;
                if (!inodes[i].di_mode) continue;
                if (ino != EFS_ROOTINO + found || found >= dirs)
                    copy_error("destination is not empty");
                empty_dir(mp, inodes + i, ino, dirs == 2);
                used += inodes[i].di_size / BBSIZE;
                found++;
            }
        }
        /* As in fsck_efs Phase 5, inode allocation hints are not data
         * allocation bits. Drop stale hints before replacing the inodes.
         * Only the in-memory bitmap changes during preflight. */
        for (b = base; b < base + fs->fs_cgisize; b++)
            bclr(mp->m_bitmap, b);
        for (; b < base + fs->fs_cgfsize; b++)
            if (!btst(mp->m_bitmap, b))
                copy_error("destination bitmap is not empty");
    }
    if (found != dirs || fs->fs_tfree != CAPACITYBLKS(fs) - used)
        copy_error("bad destination free counts");
}

/* SGI mkboth allocates data and indirect extents, excopy moves the
 * data across differing extent boundaries. Preserve inline links and
 * device numbers verbatim. Preflight runs the same deterministic allocator
 * and clears the same bitmap bits, without writing anything to the disk. */
static void
transfer(EFS_MOUNT *src, EFS_MOUNT *dst)
{
    struct efs *fs = src->m_fs, *to = dst->m_fs;
    struct efs_dinode out[EFS_INOPBB];
    int cg, b, i, n, last = 0, files = 0, blocks = 0;
    released = 0;
    to->fs_tfree = CAPACITYBLKS(to);
    for (cg = 0; cg < fs->fs_ncg; cg++) {
        for (b = 0; b < fs->fs_cgisize; b += n) {
            n = MIN(CHUNK, fs->fs_cgisize - b);
            efs_readb(src->m_fd, (char *)inodes, EFS_CGIMIN(fs, cg) + b, n);
            for (i = 0; i < n * EFS_INOPBB; i++) {
                int ino = cg * fs->fs_ipcg + b * EFS_INOPBB + i;
                struct efs_dinode *di = inodes + i, *td = out + EFS_ITOO(fs, ino);
                int type = di->di_mode & IFMT;
                if (ino == EFS_ROOTINO && type != IFDIR) copy_error("missing root directory");
                *td = *di;
                if (di->di_mode) {
                    if (ino < EFS_ROOTINO || ino >= CAPACITYINODES(to) + 2 || di->di_nlink <= 0)
                        copy_error("invalid or out-of-range inode");
                    files++;
                    last = ino;
                    if ((type == IFREG && di->di_size) || type == IFDIR ||
                        ((type == IFLNK || type == IFCHRLNK || type == IFBLKLNK) &&
                         di->di_numextents)) {
                        int len = BTOBB(di->di_size);
                        extent *old = extents(src, di, ino), *newex;
                        memset(&td->di_u, 0, sizeof(td->di_u));
                        newex = mkboth(src, di, td, len, ino);
                        if (writing) excopy(src, old, newex, len);
                        if (di->di_numextents > EFS_DIRECTEXTENTS) free(old);
                        if (td->di_numextents > EFS_DIRECTEXTENTS) free(newex);
                        blocks += len;
                    } else if (di->di_numextents ||
                               (type != IFREG && type != IFCHR && type != IFBLK &&
                                type != IFIFO && type != IFSOCK &&
                                !((type == IFLNK || type == IFCHRLNK || type == IFBLKLNK) &&
                                  (unsigned)di->di_size <= EFS_MAX_INLINE)))
                        copy_error("unsupported inode");
                }
                /* Entirely free inode blocks already exist from mkfs. */
                if (writing && EFS_ITOO(fs, ino) == EFS_INOPBB - 1 &&
                    ino / EFS_INOPBB == last / EFS_INOPBB)
                    efs_writeb(dst->m_fd, (char *)out, EFS_ITOBB(to, ino), 1);
            }
        }
        if (writing && verbose && !(cg % 16)) {
            printf("efscopy: %d files, %d KiB\n", files, blocks / 2);
            fflush(stdout);
        }
    }
    if (files != CAPACITYINODES(fs) - fs->fs_tinode ||
        (!writing && released != CAPACITYBLKS(fs) - fs->fs_tfree))
        copy_error("source allocation count mismatch");
    to->fs_tinode = CAPACITYINODES(to) - files;
    to->fs_lastialloc = last;
    if (!writing)
        printf("efscopy: checked %d files, %d KiB available after copy\n",
               files, to->fs_tfree / 2);
}

static void
superblock(EFS_MOUNT *dst, int dirty)
{
    struct efs *fs = dst->m_fs;
    fs->fs_dirty = dirty;
    fs->fs_checksum = efs_checksum(fs);
    if (fs->fs_replsb) efs_writeb(dst->m_fd, (char *)fs, fs->fs_replsb, 1);
    efs_writeb(dst->m_fd, (char *)fs, EFS_SUPERBB, 1);
}

int
main(int argc, char **argv)
{
    EFS_MOUNT src, dst;
    struct stat st;
    struct statvfs vfs;
    struct ip64_diskinfo info;
    int c, dry = 0;
    while ((c = getopt(argc, argv, "nv")) != -1) {
        if (c == 'n') dry = 1;
        else if (c == 'v') verbose = 1;
        else return 2;
    }
    if (argc - optind != 2) {
        fprintf(stderr, "usage: efscopy [-nv] image raw-partition\n");
        return 2;
    }
    if (statvfs("/", &vfs) || !(vfs.f_flag & ST_RDONLY))
        copy_error("boot with rootrw=0 before copying the root");
    src.m_fd = open(argv[optind], O_RDONLY);
    if (src.m_fd < 0 || fstat(src.m_fd, &st) || !S_ISREG(st.st_mode) ||
        st.st_size < 2 * BBSIZE || st.st_size % BBSIZE || (st.st_mode & 0222))
        copy_error("expected a read-only EFS image");
    load(&src, st.st_size / BBSIZE);
    /* Reserve the same exclusive raw writer for both passes, including
     * -n, so a mounted or swap-backed partition fails preflight too. */
    dst.m_fd = disk_open(argv[optind+1], O_RDWR, PARTITION);
    if (dst.m_fd < 0 || ioctl(dst.m_fd, IP64_DISK_INFO, &info)) {
        perror(argv[optind+1]);
        return 1;
    }
    load(&dst, info.count);
    check_empty(&dst);
    tomp[0] = &dst;
    transfer(&src, &dst);
    if (!dry) {
        writing = 1;
        superblock(&dst, EFS_DIRTY);
        transfer(&src, &dst);
        efs_writeb(dst.m_fd, dst.m_bitmap, EFS_BITMAPBB, mapblocks(dst.m_fs));
        superblock(&dst, EFS_CLEAN);
    }
    if (close(dst.m_fd)) copy_error("close failed");
    if (!dry) puts("efscopy: copy complete");
    return 0;
}
