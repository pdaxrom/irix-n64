/* IRIX IP63. Run from /var/tmp with the private rxload.py peer. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <sys/hx.h>
#include <sys/socket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/time.h>
#include <sys/sysmp.h>
#include <sys/tcpipstats.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#define T(x) do {if (!(x)) {printf("FAIL %d errno %d\n",__LINE__,errno);exit(1);}} while(0)
static int ctl;
/* As in hxcheck's rate test, snapshot kernel UDP drops independently of MAC. */
static unsigned fullsock(void)
{
    static struct kna kna;
    T(sysmp(MP_SAGET,MPSA_TCPIPSTATS,&kna,sizeof(kna))>=0);
    return (unsigned)kna.udpstat.udps_fullsock;
}
static void snap(struct hx_net_ring *r,struct hx_net_diag *d)
{
    T(ioctl(ctl,HX_NET_RING,r)==0 && r->active);
    T(ioctl(ctl,HX_NET_DIAG,d)==0);
}
int main(int argc,char **argv)
{
    struct sockaddr_in a;
    struct pollfd p;
    struct hx_net_ring r,b;
    struct hx_net_diag d,e;
    unsigned char tx[5]={'H','X','R','1',0},rx[1500],data[1472];
    unsigned before;
    int i,j,s,g,k,n,size,expect,count,last,stale,err,silent=0;
    int buf=131072,len=sizeof(buf);
    setbuf(stdout,0);
    T(argc==3 && (g=atoi(argv[2]))>0 && g<=80);
    ctl=open("/dev/hxctl",O_RDONLY);
    T(ctl>=0);
    s=socket(AF_INET,SOCK_DGRAM,0);
    T(s>=0);
    if(setsockopt(s,SOL_SOCKET,SO_RCVBUF,&buf,sizeof(buf))<0) {
        buf=61440;
        T(setsockopt(s,SOL_SOCKET,SO_RCVBUF,&buf,sizeof(buf))==0);
    }
    T(getsockopt(s,SOL_SOCKET,SO_RCVBUF,&buf,&len)==0);
    printf("RXBEGIN groups=%d rcvbuf=%d\n",g,buf);
    memset(&a,0,sizeof(a));
    a.sin_family=AF_INET;
    a.sin_port=htons(47064);
    a.sin_addr.s_addr=inet_addr(argv[1]);
    T(connect(s,(struct sockaddr *)&a,sizeof(a))==0);
    p.fd=s;
    p.events=POLLIN;
    for(j=0;j<g;j++){
        for(i=3;i<1472;i++)data[i]=i*17+3+j;
        last=-1;
        expect=count=size=stale=0;
        snap(&b,&e);
        before=fullsock();
        tx[4]=j;
        T(send(s,tx,sizeof(tx),0)==sizeof(tx));
        for(k=0;k<256;k++){
            err=poll(&p,1,count?300:1600);
            T(err>=0);
            if(!err)break;
            n=recv(s,rx,sizeof(rx),0);
            T(n>=4 && n<=1472);
            if(rx[0]!=j){stale++;continue;}
            if(!count){size=n;expect=rx[2];}
            T(n==size && expect==rx[2] && rx[1]<expect && rx[1]>last);
            T(!memcmp(rx+3,data+3,n-3));
            last=rx[1];
            if(++count==expect)break;
        }
        sginap(3);
        snap(&r,&d);
        printf("R %d n=%d got=%d/%d stale=%d ok=%u miss=%u desc=%u bad=%u filt=%u hw=%u q=%u qfull=%u mem=%u pool=%u pend=%u fullsock=%u\n",
            j,size,count,expect,stale,r.accepted-b.accepted,r.missed-b.missed,
            r.no_desc-b.no_desc,r.bad-b.bad,r.filtered-b.filtered,r.peak,
            d.highwater,d.queue_full-e.queue_full,d.no_mbuf-e.no_mbuf,
            r.pool_empty-b.pool_empty,r.ready,fullsock()-before);
        silent=count?0:silent+1;
        T(silent<2);
    }
    close(s);
    close(ctl);
    puts("RXEND");
    return 0;
}
