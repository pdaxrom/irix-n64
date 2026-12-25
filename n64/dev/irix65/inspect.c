/* Build and run on IP64 with cc -32 -mips2 inspect.c -lcurses. */
#define _KMEMUSER
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sysmp.h>
#include <sys/procfs.h>
#include <sys/sema.h>
#include <sys/hashing.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <sys/tcpipstats.h>
#include <sys/sysget.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <stdio.h>
#include <regex.h>
#include <curses.h>

static struct kna counters;
static prpsinfo_t info;

int main(void)
{
    struct termios tty;
    struct statvfs fs;
    struct utsname u;
    regex_t re;
    int fd;

    if (uname(&u) < 0 || statvfs("/var", &fs) < 0 || tcgetattr(0, &tty) < 0) {
        perror("console");
        return 1;
    }
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }
    close(fd);
    if (regcomp(&re, "^IRIX", REG_EXTENDED) || regexec(&re, u.sysname, 0, 0, 0))
        return 1;
    regfree(&re);

    fd = open("/proc/pinfo/00001", O_RDONLY);
    if (fd < 0 || ioctl(fd, PIOCPSINFO, &info) < 0 || info.pr_pid != 1) {
        perror("procfs");
        return 1;
    }
    close(fd);
    if (sysmp(MP_SAGET, MPSA_TCPIPSTATS, &counters, sizeof counters) < 0) {
        perror("sysmp");
        return 1;
    }
    printf("IP64 inspect %s %s pid=%ld name=%s proc=%d ifnet=%d kna=%d\n",
           u.sysname, u.machine, (long)info.pr_pid, info.pr_fname,
           (int)sizeof info, (int)sizeof(struct ifnet), (int)sizeof counters);
    return 0;
}
