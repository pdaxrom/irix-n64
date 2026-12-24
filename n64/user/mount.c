/* The mount -t form used by IRIX /etc/mntproc. The kernel has already
 * mounted the IP64 volumes when init mounts procfs. */
#include <sys/types.h>
#include <sys/capability.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <errno.h>
#include <mntent.h>
#include <stdio.h>
#include <string.h>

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
    int result, error;

    if (argc != 5 || strcmp(argv[1], "-t")) {
        fprintf(stderr, "usage: mount -t type special directory\n");
        return 2;
    }
    saved = cap_acquire(1, &cap);
    result = mount(argv[3], argv[4], MS_DATA, argv[2], (void *)0, 0);
    error = errno;
    cap_surrender(saved);
    if (result < 0) {
        errno = error;
        perror(argv[4]);
        return 1;
    }
    if (!strcmp(argv[2], MNTTYPE_PROC) && !strcmp(argv[4], "/proc") &&
        record_mounts() < 0) {
        perror(MOUNTED);
        return 1;
    }
    return 0;
}
