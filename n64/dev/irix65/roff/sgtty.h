/* IRIX terminal mode adapter for the BSD roff filters. The ASCII
 * terminal tables may contain old printer flags. Only echo changes
 * apply to the IP64 console. Leave output processing to the tty. */
#ifndef IP64_ROFF_SGTTY_H
#define IP64_ROFF_SGTTY_H
#include <termios.h>
struct sgttyb { int sg_flags; };
static int gtty(int fd, struct sgttyb *sg)
{
    struct termios mode;
    if (tcgetattr(fd, &mode)) return -1;
    sg->sg_flags = mode.c_lflag & ECHO;
    return 0;
}
static int stty(int fd, struct sgttyb *sg)
{
    struct termios mode;
    if (tcgetattr(fd, &mode)) return -1;
    mode.c_lflag = (mode.c_lflag & ~ECHO) | (sg->sg_flags & ECHO);
    return tcsetattr(fd, TCSANOW, &mode);
}
#endif
