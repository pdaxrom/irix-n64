/* IP64 mount -t and umount. The kernel has already mounted the boot
 * volumes when init mounts procfs. Record later mounts individually. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/capability.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <errno.h>
#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../ip64/fatmount.h"

static int
fat_options(char *s, struct ipfat_args *a)
{
    unsigned *field, base, limit, bit, seen = 0;
    unsigned long v;
    char *end;
    for (;;) {
        base = 10;
        limit = MAXUID;
        if (!strncmp(s, "uid=", 4)) {
            s += 4;
            field = &a->uid;
            bit = 1;
        } else if (!strncmp(s, "gid=", 4)) {
            s += 4;
            field = &a->gid;
            bit = 2;
        } else if (!strncmp(s, "umask=", 6)) {
            s += 6;
            field = &a->mask;
            base = 8;
            limit = 0777;
            bit = 4;
        } else return -1;
        if ((seen & bit) || *s < '0' || *s > '9') return -1;
        seen |= bit;
        errno = 0;
        v = strtoul(s, &end, base);
        if (errno || v > limit || end == s) return -1;
        *field = v;
        if (!*end) return 0;
        if (*end != ',') return -1;
        s = end+1;
    }
}

/* The root may be read-only. /etc/mtab points to a file in /var, so
 * record the current mounts at each boot. df queries live block counts. */
static int
record_mounts(void)
{
    static struct mntent volumes[] = {
        { "/hw/disk/root", "/", MNTTYPE_EFS },
        { "/hw/disk/var", "/var", MNTTYPE_EFS },
        { "romfs", "/romfs", "romfs" },
        { "/hw", "/hw", MNTTYPE_HWGFS },
        { "/proc", "/proc", MNTTYPE_PROC }
    };
    struct statvfs st;
    FILE *fp;
    unsigned i;
    int error = 0;

    fp = setmntent(MOUNTED, "w");
    if (!fp) return -1;
    for (i = 0; i < sizeof volumes / sizeof volumes[0]; i++) {
        struct mntent *m = &volumes[i];
        if (statvfs(m->mnt_dir, &st) < 0) {
            if (!strcmp(m->mnt_dir, "/romfs") && errno == ENOENT) continue;
            error = errno;
            break;
        }
        if (strcmp(st.f_basetype, m->mnt_type)) {
            /* The kernel permits boot without a ROMFS mount. */
            if (!strcmp(m->mnt_dir, "/romfs")) continue;
            error = ENODEV;
            break;
        }
        m->mnt_opts = st.f_flag & ST_RDONLY ? MNTOPT_RO : MNTOPT_RW;
        if (st.f_flag & ST_NOSUID)
            m->mnt_opts = st.f_flag & ST_RDONLY ? "ro,nosuid" : "rw,nosuid";
        if (addmntent(fp, m)) {
            error = errno ? errno : EIO;
            break;
        }
    }
    if (fflush(fp) && !error) error = errno;
    endmntent(fp);
    if (error) {
        errno = error;
        return -1;
    }
    return 0;
}

int
main(int argc, char **argv)
{
    cap_value_t cap = CAP_MOUNT_MGT;
    cap_t saved;
    struct mntent entry;
    struct ipfat_args args = {0};
    char *type = NULL, *opts = NULL, option_text[64];
    FILE *fp;
    char *cmd = strrchr(argv[0], '/');
    int result, error, c, flags = MS_DATA;

    memset(&entry, 0, sizeof entry);
    if (!strcmp(cmd ? cmd+1 : argv[0], "umount")) {
        if (argc != 2) {
            fprintf(stderr, "usage: umount directory\n");
            return 2;
        }
        saved = cap_acquire(1, &cap);
        result = umount(argv[1]);
        error = errno;
        cap_surrender(saved);
        if (result < 0) { errno = error; perror(argv[1]); return 1; }
        entry.mnt_dir = argv[1];
        if (delmntent(MOUNTED, &entry) < 0) { perror(MOUNTED); return 1; }
        return 0;
    }
    while ((c = getopt(argc, argv, "rt:o:")) != -1) {
        switch (c) {
        case 'r': flags |= MS_RDONLY; break;
        case 't': type = optarg; break;
        case 'o': opts = optarg; break;
        default: return 2;
        }
    }
    if (argc - optind != 2 || !type ||
        (opts && (strcmp(type, "fat") || fat_options(opts, &args)))) {
        fprintf(stderr, "usage: mount [-r] -t type [-o uid=N,gid=N,umask=NNN] special directory\n");
        return 2;
    }
    entry.mnt_type = type;
    entry.mnt_fsname = argv[optind];
    entry.mnt_dir = argv[optind+1];
    saved = cap_acquire(1, &cap);
    result = mount(entry.mnt_fsname, entry.mnt_dir, flags, type,
                   opts ? (void *)&args : NULL, opts ? sizeof args : 0);
    error = errno;
    cap_surrender(saved);
    if (result < 0) {
        errno = error;
        perror(entry.mnt_dir);
        return 1;
    }
    if (!strcmp(type, MNTTYPE_PROC) && !strcmp(entry.mnt_dir, "/proc")) {
        if (record_mounts() < 0) { perror(MOUNTED); return 1; }
    } else {
        entry.mnt_opts = flags & MS_RDONLY ? MNTOPT_RO : MNTOPT_RW;
        if (opts) {
            sprintf(option_text, "%s,uid=%u,gid=%u,umask=%03o",
                    entry.mnt_opts, args.uid, args.gid, args.mask);
            entry.mnt_opts = option_text;
        }
        fp = setmntent(MOUNTED, "a");
        if (!fp || addmntent(fp, &entry) || fflush(fp)) {
            perror("mounted, cannot update " MOUNTED);
            return 1;
        }
        endmntent(fp);
    }
    return 0;
}
