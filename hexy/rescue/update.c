/* One-shot LAN pull for the IP63 rescue console. The console chooses the
 * partition, geometry and operation. The host sends blocks in fixed order. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "io.h"

#define GROUP 32u
#define PORT 6363
#define MAX_BLOCKS 131072u
static unsigned char present[MAX_BLOCKS], data[GROUP*RES_BYTES];

static void stop(const char *s)
{
    fprintf(stderr,"\nhxupdate: %s\n",s);
    exit(1);
}

static void transfer(int sock, void *buf, unsigned n, int send_data)
{
    unsigned char *p=buf;
    while (n) {
        int got=send_data ? write(sock,p,n) : read(sock,p,n>8192 ? 8192 : n);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) stop("short TCP stream");
        p+=got;
        n-=got;
    }
}

static unsigned usec(void)
{
    struct timeval tv;
    if (gettimeofday(&tv,0)) stop("gettimeofday");
    return (unsigned)tv.tv_sec*1000000u+tv.tv_usec;
}

static unsigned rate(unsigned blocks, unsigned us)
{
    return us ? blocks*(RES_BYTES/1024)*1000000u/us : 0;
}

static void bar(const char *name, unsigned done, unsigned total)
{
    unsigned i, pct=total ? done*1000/total : 1000;
    printf("%s [",name);
    for (i=0;i<12;i++) putchar(i<12*pct/1000 ? '#' : '-');
    printf("] %3u.%u%%",pct/10,pct%10);
}

static int source(const char *address, char *token, unsigned blocks)
{
    struct sockaddr_in peer;
    unsigned hello[2];
    int sock=socket(AF_INET,SOCK_STREAM,0);
    if (sock<0) stop("socket");
    memset(&peer,0,sizeof(peer));
    peer.sin_family=AF_INET;
    peer.sin_addr.s_addr=inet_addr(address);
    peer.sin_port=htons(PORT);
    if (peer.sin_addr.s_addr==INADDR_NONE || strlen(token)!=32) stop("address or session token");
    if (connect(sock,(struct sockaddr *)&peer,sizeof(peer))) stop("connect");
    transfer(sock,token,32,1);
    transfer(sock,hello,sizeof(hello),0);
    if (ntohl(hello[0])!=0x45465332 || ntohl(hello[1])!=blocks)
        stop("wrong protocol or image size");
    transfer(sock,present,blocks,0);
    return sock;
}

static unsigned number(const char *s)
{
    unsigned part=0;
    if (strncmp(s,"sd0p",4)) stop("expected sd0pN");
    for (s+=4; *s; s++) {
        if (*s<'0' || *s>'9' || part>3) stop("partition number");
        part=part*10+*s-'0';
    }
    if (part<5 || part>=32) stop("expected a logical EFS partition");
    return part;
}

int main(int argc, char **argv)
{
    struct rescue_range r;
    unsigned count,i,j,n,off,changed=0,net=0,received=0;
    unsigned t,payload,at,rd,wr,verify,report[7],before;
    int fd,sock,apply;
    if (!((argc==3 && !strcmp(argv[1],"probe")) ||
          (argc==5 && (!strcmp(argv[1],"check") || !strcmp(argv[1],"apply")))))
        stop("usage: hxupdate probe sd0pN | hxupdate check|apply sd0pN SERVER_IP TOKEN");
    apply=!strcmp(argv[1],"apply");
    memset(&r,0,sizeof(r));
    r.part=number(argv[2]);
    fd=open("/dev/hxctl",apply ? O_RDWR : O_RDONLY);
    if (fd<0 || ioctl(fd,RES_PROBE,&r)) stop("no supported EFS partition or not a rescue kernel");
    printf("sd0p%u start=%u sectors=%u\n",r.part,r.start,r.sectors);
    if (argc==3) return 0;
    count=r.sectors/RES_SECTORS;
    if (!count || count>MAX_BLOCKS || count*RES_SECTORS!=r.sectors)
        stop("unsupported partition size");
    sock=source(argv[3],argv[4],count);
    for (i=0;i<count;i++) {
        if (present[i]>1) stop("invalid block map");
        net+=present[i];
    }
    if (!present[0]) stop("missing EFS superblock");
    printf("%s: %u KiB over TCP, %u KiB on SD\n",
           apply ? "Update with readback" : "Compare only",net*16,count*16);
    fflush(stdout);
    /* Blocks 1..N-1 first. Publish the superblock in block 0 last.
     * Fully receive a batch before starting SD work, to time each path. */
    for (i=0;i<count;i+=n) {
        n=count-i<GROUP ? count-i : GROUP;
        payload=0;
        for (j=0;j<n;j++) payload+=present[(i+j+1)%count];
        t=usec();
        if (payload) transfer(sock,data,payload*RES_BYTES,0);
        report[3]=htonl(rate(payload,usec()-t));
        at=rd=wr=verify=0;
        before=changed;
        for (j=0;j<n;j++) {
            off=(i+j+1)%count;
            r.offset=off*RES_SECTORS;
            r.payload=present[off] ? data+(at++)*RES_BYTES : NULL;
            if (ioctl(fd,apply ? RES_APPLY : RES_CHECK,&r)) {
                fprintf(stderr,"\nsd0p%u sector %u errno %d\n",r.part,r.offset,errno);
                stop("SD transfer or readback failed");
            }
            changed+=r.changed;
            rd+=r.read_us;
            wr+=r.write_us;
            verify+=r.verify_us;
        }
        received+=payload;
        report[0]=htonl(i+n);
        report[1]=htonl(received);
        report[2]=htonl(changed);
        report[4]=htonl(rate(n,rd));
        report[5]=htonl(rate(changed-before,wr));
        report[6]=htonl(rate(changed-before,verify));
        transfer(sock,report,sizeof(report),1);
        putchar('\r');
        bar("NET",received,net);
        bar(" SD",i+n,count);
        printf(" %s %7u KiB",apply ? "wrote" : "diff",changed*16);
        fflush(stdout);
    }
    putchar('\n');
    close(sock);
    close(fd);
    if (!apply && changed) { puts("DIFFERENT (no writes)"); return 2; }
    puts(apply ? "PASS verified update" : "PASS identical (no writes)");
    return 0;
}
