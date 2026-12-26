/* Read one file or literal link from a plain, unpartitioned IP64 EFS.
 * Paths are supplied by the caller. Image data never names a host file. */
#include "efs.h"

static int fd;
static struct efs super;
struct efs *fs = &super; /* Shared with the IRIX checksum routine. */

static void read_at(void *data, size_t bytes, off_t at)
{
    if (pread(fd, data, bytes, at) != (ssize_t)bytes)
        errx(1, "short read at %lld", (long long)at);
}

static off_t open_image(const char *path)
{
    struct stat st;
    fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0 || fstat(fd, &st)) err(1, "%s", path);
    if (!S_ISREG(st.st_mode)) errx(1, "expected a regular EFS image");
    read_at(fs, sizeof *fs, EFS_SUPERBOFF);
    if (ntohl(fs->fs_checksum) != disk_checksum(fs)) errx(1, "bad EFS checksum");
    disk_super(fs);
    if (fs->fs_magic != EFS_MAGIC || fs->fs_dirty || fs->fs_firstcg < 3 ||
        fs->fs_ncg < 1 || fs->fs_cgisize < 1 || fs->fs_cgisize > INT16_MAX / EFS_INOPBB ||
        fs->fs_cgfsize <= fs->fs_cgisize || fs->fs_size > 0xffffff ||
        fs->fs_size != fs->fs_firstcg + (int64_t)fs->fs_ncg * fs->fs_cgfsize ||
        BBTOB(fs->fs_size) > st.st_size)
        errx(1, "unsupported EFS superblock");
    EFS_SETUP_SUPERB(fs);
    return st.st_size;
}

static struct efs_dinode inode(efs_ino_t number)
{
    struct efs_dinode di;
    if (number < EFS_ROOTINO || number >= fs->fs_ipcg * fs->fs_ncg)
        errx(1, "invalid inode %u", number);
    read_at(&di, sizeof di, BBTOB(EFS_ITOBB(fs, number)) + EFS_ITOO(fs, number) * sizeof di);
    disk_inode(&di, 0);
    if (di.di_numextents < 0 || di.di_size < 0 || di.di_size > BBTOB(fs->fs_size))
        errx(1, "invalid inode size");
    return di;
}

static void check_extent(const extent *ex)
{
    unsigned bn = ex->ex_bn;
    if (ex->ex_magic || !ex->ex_length || ex->ex_length > EFS_MAXEXTENTLEN ||
        bn < (unsigned)fs->fs_firstcg || bn + ex->ex_length > (unsigned)fs->fs_size)
        errx(1, "invalid EFS extent");
    unsigned offset = (bn - fs->fs_firstcg) % fs->fs_cgfsize;
    if (offset < (unsigned)fs->fs_cgisize || offset + ex->ex_length > (unsigned)fs->fs_cgfsize)
        errx(1, "extent crosses inode area");
}

static extent *extents(struct efs_dinode *di)
{
    extent *direct = di->di_u.di_extents;
    unsigned count = di->di_numextents;
    extent *list = calloc(count + 1, sizeof *list);
    if (!list) err(1, "allocating extents");
    if (count <= EFS_DIRECTEXTENTS) {
        memcpy(list, direct, count * sizeof *list);
    } else {
        unsigned nr = direct[0].ex_offset, done = 0;
        if (!nr || nr > EFS_DIRECTEXTENTS) errx(1, "bad indirect extent count");
        for (unsigned i = 0; i < nr; i++) {
            check_extent(&direct[i]);
            unsigned n = direct[i].ex_length * BBSIZE / sizeof *list;
            if (n > count - done) n = count - done;
            read_at(list + done, n * sizeof *list, BBTOB(direct[i].ex_bn));
            done += n;
        }
        if (done != count) errx(1, "incomplete extent table");
        for (unsigned i = 0; i < count; i++) disk_extent(&list[i], 0);
    }
    unsigned end = 0;
    for (unsigned i = 0; i < count; i++) {
        check_extent(&list[i]);
        if (list[i].ex_offset != end) errx(1, "non-contiguous file offsets");
        end += list[i].ex_length;
    }
    if (end != BTOBB(di->di_size)) errx(1, "extent count disagrees with file size");
    return list;
}

static efs_ino_t lookup(struct efs_dinode *dir, const char *name)
{
    if ((dir->di_mode & IFMT) != IFDIR || dir->di_size % BBSIZE)
        errx(1, "not a directory while looking up %s", name);
    extent *list = extents(dir);
    for (int i = 0; i < dir->di_numextents; i++) {
        for (unsigned j = 0; j < list[i].ex_length; j++) {
            struct efs_dirblk db;
            read_at(&db, sizeof db, BBTOB(list[i].ex_bn + j));
            if (ntohs(db.magic) != EFS_DIRBLK_MAGIC) errx(1, "bad directory magic");
            for (unsigned k = 0; k < db.slots; k++) {
                unsigned off = EFS_SLOTAT(&db, k);
                if (!off) continue;
                if (off < EFS_DIRBLK_HEADERSIZE + db.slots || off + 5 > sizeof db)
                    errx(1, "invalid directory slot");
                const unsigned char *p = (const unsigned char *)&db + off;
                if (off + 5 + p[4] > sizeof db) errx(1, "invalid directory name");
                if (p[4] == strlen(name) && !memcmp(p + 5, name, p[4])) {
                    uint32_t ino;
                    memcpy(&ino, p, sizeof ino);
                    free(list);
                    return ntohl(ino);
                }
            }
        }
    }
    errx(1, "missing EFS entry %s", name);
}

/* SGI o32 files commonly leave the ABI field unset. n32 uses ELFCLASS32
 * too, but sets EF_MIPS_ABI2 in e_flags. */
static unsigned check_elf(const unsigned char *h, efs_ino_t ino, unsigned offset)
{
    if (memcmp(h, "\177ELF", 4)) return 0;
    uint32_t flags;
    memcpy(&flags, h + 36, sizeof flags);
    flags = ntohl(flags);
    unsigned abi = flags & 0xf000;
    if (h[4] != 1 || h[5] != 2 || h[18] != 0 || h[19] != 8 ||
        (flags & 0x20) || (abi && abi != 0x1000))
        errx(1, "expected MIPS o32 ELF at inode %u offset %u (flags %#x)", ino, offset, flags);
    return 1;
}

/* The Kit includes static libraries. Inspect the embedded objects as
 * well as standalone files, without assuming a contiguous allocation. */
static unsigned check_archive(const extent *list, unsigned size, efs_ino_t ino)
{
    unsigned char *data = malloc(size);
    if (!data) err(1, "allocating archive");
    for (unsigned pos = 0; pos < size; list++) {
        unsigned n = BBTOB(list->ex_length);
        if (n > size - pos) n = size - pos;
        read_at(data + pos, n, BBTOB(list->ex_bn));
        pos += n;
    }
    unsigned objects = 0;
    for (unsigned pos = 8; pos < size;) {
        if (size - pos < 60 || memcmp(data + pos + 58, "`\n", 2))
            errx(1, "bad archive header at inode %u", ino);
        char length[11], *end;
        memcpy(length, data + pos + 48, 10);
        length[10] = 0;
        unsigned long n = strtoul(length, &end, 10);
        if (end == length || end[strspn(end, " ")] || n > size - pos - 60)
            errx(1, "bad archive size at inode %u", ino);
        unsigned skip = 0;
        if (!memcmp(data + pos, "#1/", 3)) {
            char name[14];
            memcpy(name, data + pos + 3, 13);
            name[13] = 0;
            unsigned long len = strtoul(name, &end, 10);
            if (end == name || len > n) errx(1, "bad archive name at inode %u", ino);
            skip = len;
        }
        pos += 60;
        if (n - skip >= 52) objects += check_elf(data + pos + skip, ino, pos + skip);
        pos += n + (n & 1);
    }
    free(data);
    return objects;
}

static void check_o32(const char *expected)
{
    unsigned count = 0, objects = 0;
    for (efs_ino_t ino = EFS_ROOTINO; ino < fs->fs_ipcg * fs->fs_ncg; ++ino) {
        struct efs_dinode di = inode(ino);
        unsigned char h[52];
        if ((di.di_mode & IFMT) != IFREG || di.di_size < (int)sizeof h) continue;
        extent *list = extents(&di);
        read_at(h, sizeof h, BBTOB(list[0].ex_bn));
        if (!memcmp(h, "!<arch>\n", 8))
            objects += check_archive(list, di.di_size, ino);
        free(list);
        count += check_elf(h, ino, 0);
    }
    if (!count) errx(1, "no ELF files in image");
    if (expected) {
        char *end;
        unsigned long wanted = strtoul(expected, &end, 10);
        if (!*expected || *end || count != wanted)
            errx(1, "expected %s ELF files, found %u", expected, count);
    }
    printf("Verified %u MIPS o32 ELF files\n", count);
    if (objects) printf("Verified %u archived MIPS o32 objects\n", objects);
}

/* Compare an efscopy result by inode number. Only physical placement
 * and the number of extents may change. This also compares directory
 * blocks, hard link relationships, and devices with no data extents. */
static void compare_copy(const char *src, const char *dst)
{
    struct efs volumes[2];
    int files[2];
    unsigned limits[2], count = 0;
    for (int i = 0; i < 2; i++) {
        fs = &volumes[i];
        open_image(i ? dst : src);
        files[i] = fd;
        limits[i] = fs->fs_ipcg * fs->fs_ncg;
    }
    for (unsigned ino = EFS_ROOTINO; ino < limits[0] || ino < limits[1]; ino++) {
        struct efs_dinode di[2] = {0};
        extent *list[2] = {0};
        unsigned ix[2] = {0};
        for (int i = 0; i < 2; i++) {
            if (ino >= limits[i]) continue;
            fd = files[i];
            fs = &volumes[i];
            di[i] = inode(ino);
            if (!di[i].di_mode || !di[i].di_numextents) continue;
            list[i] = extents(&di[i]);
            di[i].di_numextents = 0;
            memset(&di[i].di_u, 0, sizeof di[i].di_u);
        }
        if (!di[0].di_mode && !di[1].di_mode) continue;
        if (memcmp(&di[0], &di[1], sizeof di[0]) || !!list[0] != !!list[1])
            errx(1, "metadata differs at inode %u", ino);
        for (unsigned b = 0; list[0] && b < BTOBB(di[0].di_size); ++b) {
            char data[2][BBSIZE];
            for (int i = 0; i < 2; i++) {
                extent *ex = &list[i][ix[i]];
                if (b == ex->ex_offset + ex->ex_length) ex = &list[i][++ix[i]];
                fd = files[i];
                read_at(data[i], BBSIZE, BBTOB(ex->ex_bn + b - ex->ex_offset));
            }
            if (memcmp(data[0], data[1], BBSIZE)) errx(1, "data differs at inode %u block %u", ino, b);
        }
        free(list[0]);
        free(list[1]);
        ++count;
    }
    printf("Verified metadata and contents of %u EFS inodes\n", count);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--dirty-super")) {
        /* Emit just a test sector. A stale free count distinguishes a
         * complete fsck from simply clearing the dirty flag. */
        union { struct efs sb; char bytes[BBSIZE]; } sector;
        open_image(argv[2]);
        if (fs->fs_tfree < 1) errx(1, "no free space in fixture");
        read_at(&sector, BBSIZE, EFS_SUPERBOFF);
        sector.sb.fs_dirty = htons(EFS_DIRTY);
        sector.sb.fs_tfree = htonl(fs->fs_tfree - 1);
        sector.sb.fs_checksum = htonl(disk_checksum(&sector));
        return fwrite(&sector, BBSIZE, 1, stdout) != 1 || fflush(stdout) != 0;
    }
    if (argc == 4 && !strcmp(argv[1], "--compare")) {
        compare_copy(argv[2], argv[3]);
        return 0;
    }
    if ((argc == 3 || argc == 4) && !strcmp(argv[1], "--check-o32")) {
        open_image(argv[2]);
        check_o32(argv[3]);
        return 0;
    }
    int atime = argc == 4 && !strcmp(argv[1], "--atime");
    if (atime) { --argc; ++argv; }
    if (argc != 3) errx(1, "usage: efscat [--atime] image.efs /path/to/file | efscat --space image.efs | efscat --check-o32 image.efs [count] | efscat --compare from.efs to.efs | efscat --dirty-super image.efs");
    if (!strcmp(argv[1], "--space")) {
        off_t bytes = open_image(argv[2]);
        printf("%s: %g KiB, %g KiB free, %d free inodes\n",
               argv[2], bytes / 1024.0, fs->fs_tfree * (BBSIZE / 1024.0), fs->fs_tinode);
        return 0;
    }
    open_image(argv[1]);
    struct efs_dinode di = inode(EFS_ROOTINO);
    for (char *s = strtok(argv[2], "/"); s; s = strtok(NULL, "/"))
        di = inode(lookup(&di, s));
    if (atime) {
        printf("%u\n", (unsigned)di.di_atime);
        return 0;
    }
    if ((di.di_mode & IFMT) != IFREG && (di.di_mode & IFMT) != IFLNK)
        errx(1, "expected regular file or symlink");
    extent *list = extents(&di);
    unsigned char buf[BBSIZE];
    size_t left = di.di_size;
    for (int i = 0; i < di.di_numextents; i++) {
        for (unsigned j = 0; j < list[i].ex_length; j++) {
            size_t bytes = left < sizeof buf ? left : sizeof buf;
            read_at(buf, bytes, BBTOB(list[i].ex_bn + j));
            if (fwrite(buf, 1, bytes, stdout) != bytes) err(1, "stdout");
            left -= bytes;
        }
    }
    free(list);
    if (fflush(stdout) || close(fd)) err(1, "finishing extraction");
    return 0;
}
