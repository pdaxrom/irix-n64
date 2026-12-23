/* Regular-file frontend for the long form of mkfs_efs on macOS. */
#include "efs.h"

extern char *special, *proto;
extern long fs_blocks, cg_fsize, cg_align, i_align;
extern efs_ino_t fs_isize;
extern short fs_sectors;
extern int quiet;

static const char *source_root;
static int pending, fixed_time;
static int32_t epoch;

static long number(const char *s, long min, long max)
{
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    if (errno || !*s || *end || n < min || n > max)
        errx(1, "invalid numeric argument '%s' (expected %ld..%ld)", s, min, max);
    return n;
}

void image_args(int argc, char **argv)
{
    int c;
    while ((c = getopt(argc, argv, "qR:")) != -1) {
        switch (c) {
        case 'q': quiet = 1; break;
        case 'R': source_root = optarg; break;
        default: goto usage;
        }
    }
    argc -= optind;
    argv += optind;
    if (argc != 8 && argc != 9) {
usage:
        errx(1, "usage: %s [-q] [-R source-root] image blocks inodes heads "
             "sectors cgfsize cgalign ialign [proto]", progname);
    }
    special = argv[0];
    fs_blocks = number(argv[1], 8, 0xffffff);
    fs_isize = number(argv[2], 3, fs_blocks * EFS_INOPBB);
    /* argv[3] is the unused heads placeholder in the IRIX interface. */
    fs_sectors = number(argv[4], 1, INT16_MAX);
    cg_fsize = number(argv[5], 2, fs_blocks);
    cg_align = number(argv[6], 1, cg_fsize);
    i_align = number(argv[7], 1, cg_fsize);
    proto = argc == 9 ? argv[8] : NULL;
    const char *stamp = getenv("SOURCE_DATE_EPOCH");
    if (stamp) {
        fixed_time = 1;
        epoch = number(stamp, 0, INT32_MAX);
    }
}

int32_t image_time(time_t t)
{
    if (fixed_time) return epoch;
    if (t < INT32_MIN || t > INT32_MAX)
        errx(1, "file timestamp outside IRIX o32 range");
    return (int32_t)t;
}

static void discard(void)
{
    if (pending) unlink(special);
}

void image_create(void)
{
    if (atexit(discard)) errx(1, "cannot register image cleanup");
    fs_fd = open(special, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fs_fd < 0) err(1, "%s", special);
    pending = 1;
    if (ftruncate(fs_fd, BBTOB(fs_blocks))) err(1, "%s", special);
}

void image_finish(void)
{
    struct stat st;
    if (fstat(fs_fd, &st) || fsync(fs_fd) || close(fs_fd)) err(1, "%s", special);
    if (st.st_size != BBTOB(fs_blocks)) errx(1, "unexpected image size");
    pending = 0;
}

/* Rewrite only regular-file sources. Preserve literal IRIX symlink targets. */
int image_input(const char *name)
{
    char path[PATH_MAX];
    if (source_root && name[0] == '/') {
        if (strstr(name, "/../") || snprintf(path, sizeof path, "%s%s", source_root, name) >= PATH_MAX)
            errx(1, "invalid input path '%s'", name);
        name = path;
    }
    int fd = open(name, O_RDONLY | O_NONBLOCK);
    if (fd < 0) err(1, "%s", name);
    return fd;
}
