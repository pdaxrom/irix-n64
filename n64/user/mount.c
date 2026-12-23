/* The mount -t form used by IRIX /etc/mntproc, for file systems
 * without type-specific mount data. No disk probing or mtab on EFS. */
#include <sys/types.h>
#include <sys/capability.h>
#include <sys/mount.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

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
    return 0;
}
