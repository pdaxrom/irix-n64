/* Exercise the actual client with a socket pair and an in-memory partition. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static int control(int, int, void *);
static int attach(void) { return atoi(getenv("RESCUE_FD")); }
static int writable;
#define open(path,mode) (writable = ((mode)==O_RDWR), 999)
#define ioctl(fd,cmd,data) control(fd,cmd,data)
#define socket(domain,type,protocol) attach()
#define connect(fd,addr,len) ((void)(addr),0)
#include "update.c"
#undef ioctl

static int control(int fd, int cmd, void *arg)
{
    static unsigned last;
    struct rescue_range *r=arg;
    unsigned i, block;
    assert(fd==999 && r->part==20);
    if (cmd==RES_PROBE) {
        r->sectors=36*RES_SECTORS;
        r->start=4196352;
        return 0;
    }
    assert(cmd==(writable ? RES_APPLY : RES_CHECK));
    assert(r->start==4196352 && r->offset+RES_SECTORS<=r->sectors);
    assert(r->offset%RES_SECTORS==0);
    block=r->offset/RES_SECTORS;
    assert(block==++last%36);
    if (block==1) assert(!r->payload);
    else for (i=0;i<RES_BYTES;i++) assert(r->payload[i]==block+1);
    r->changed=block==2 && getenv("DIFFERENT")!=NULL;
    r->read_us=1000;
    r->write_us=r->verify_us=(cmd==RES_APPLY && r->changed) ? 1200 : 0;
    if (writable) puts("mock write request");
    return 0;
}
