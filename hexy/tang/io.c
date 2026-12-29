/* Build under IRIX with cc -32 -mips2 -O0 -old_ld. Use only RAM for files. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <sys/hx.h>
#include <sys/syssgi.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <invent.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#define T(e) do { if(!(e)){printf("FAIL %d errno %d\n",__LINE__,errno);exit(1);} } while(0)
#define C(fd,r,x) T(ioctl(fd,r,x)==0)
static int dev(char *s,int flags)
{
    int fd=open(s,flags);
    T(fd>=0);
    return fd;
}
static void inventory(void)
{
    inventory_t *p, entries[32];
    int n=0, size;
    T(syssgi(SGI_INVENT,SGI_INV_SIZEOF)==sizeof(*p));
    size=syssgi(SGI_INVENT,SGI_INV_READ,entries,sizeof entries);
    T(size>0 && size<sizeof entries);
    T(setinvent()==0);
    while((p=getinvent())!=0){
        T((n+1)*sizeof(*p)<=size);
        T(p->inv_class==entries[n].inv_class && p->inv_type==entries[n].inv_type);
        T(p->inv_controller==entries[n].inv_controller);
        T(p->inv_unit==entries[n].inv_unit && p->inv_state==entries[n].inv_state);
        printf("INV %d %d %d %d %x\n",p->inv_class,p->inv_type,
               p->inv_controller,p->inv_unit,p->inv_state);
        ++n;
    }
    endinvent();
    printf("INVENT %d\n",n);
    T(n==16 && n*sizeof(*p)==size);
}
static unsigned char samples[16384];
static void tone(int wide)
{
    struct hx_rate r;
    struct hx_info a;
    int i,v,f=dev("/dev/audio",O_WRONLY);
    r.hz=8000;
    r.bits=wide?16:8;
    C(f,HX_RATE,&r);
    for(i=0;i<sizeof(samples);i+=wide?4:2){
        if(wide){
            v=(i/20)&1?1400:-1400;
            samples[i]=samples[i+2]=v>>8;
            samples[i+1]=samples[i+3]=v;
        }else{
            samples[i]=samples[i+1]=(i/20)&1?133:123;
        }
    }
    T(write(f,samples,sizeof(samples))==sizeof(samples));
    C(f,HX_DRAIN,0);
    C(f,HX_INFO,&a);
    printf("PCM bits=%u Hz=%u frames=%u irq=%u under=%u\n",
           a.bits,a.rate,a.played,a.irq,a.errors);
    T(a.played==(wide?4096:8192) && a.irq>0 && !a.errors);
    close(f);
}
static void paint(int f,int b)
{
    struct hx_mode mode;
    struct hx_color pal;
    struct hx_rect r;
    int i;
    unsigned short colors[4]={0xf800,0x07e0,0x001f,0xffff};
    unsigned int palette[4]={63<<12,63<<6,63,0x3ffff};
    unsigned char px[2];
    mode.bits=b;
    mode.page=(b==16);
    C(f,HX_MODE,&mode);
    memset(&r,0,sizeof r);
    r.w=160;
    r.h=480;
    for(i=0;i<4;i++){
        pal.index=16+i;
        pal.value=palette[i];
        if(b==8) C(f,HX_PALETTE,&pal);
        r.x=i*160;
        r.pixel=b==8?16+i:colors[i];
        C(f,HX_RECT,&r);
        T(lseek(f,(640*240+r.x+16)*(b/8),0)>=0);
        T(read(f,px,b/8)==b/8);
        T(px[0]==(r.pixel&255) && (b==8 || px[1]==(r.pixel>>8)));
    }
    r.copy=1;
    r.sx=0;
    r.sy=0;
    r.x=240;
    r.y=192;
    r.h=96;
    C(f,HX_RECT,&r);
    T(lseek(f,(640*240+320)*(b/8),0)>=0);
    T(read(f,px,b/8)==b/8);
    T(b==8?px[0]==16:(px[0]==0 && px[1]==0xf8));
    C(f,HX_SHOW,0);
    printf("BLIT %d PASS\n",b);
}
static void screen(void)
{
    struct hx_cursor c;
    struct hx_event e;
    struct pollfd p[2];
    int i,j,x,y,k=0,m=0,up=0,down=0;
    time_t t;
    int f=dev("/dev/fb0",O_RDWR);
    p[0].fd=dev("/dev/kbd0",O_RDONLY|O_NONBLOCK);
    p[1].fd=dev("/dev/mouse0",O_RDONLY|O_NONBLOCK);
    p[0].events=p[1].events=POLLIN;
    paint(f,8);
    tone(0);
    paint(f,16);
    tone(1);
    memset(&c,0,sizeof c);
    c.x=320;
    c.y=240;
    c.show=c.replace=1;
    c.fg=0xffffff;
    for(i=0;i<32;i++){
        c.bits[2*i]=c.bits[2*i+1]=i>=14 && i<=17?0xaaaaaaaa:0;
        c.bits[2*i]|=0xa0000000;
        c.bits[2*i+1]|=0xa;
    }
    C(f,HX_CURSOR,&c);
    c.replace=0;
    puts("INPUT READY");
    t=time(0);
    while(time(0)-t<90){
        T(poll(p,2,250)>=0);
        for(i=0;i<2;i++){
            if(!(p[i].revents&POLLIN))continue;
            for(j=0;j<16;j++){
                if(read(p[i].fd,&e,sizeof e)!=sizeof e)break;
                if(i==0){
                    ++k;
                    if(e.code==0x1c){
                        if(e.flags)++down;else ++up;
                    }
                }else{
                    if(e.x || e.y) ++m;
                    x=c.x+e.x;
                    y=c.y+e.y;
                    c.x=x<0?0:x>608?608:x;
                    c.y=y<0?0:y>448?448:y;
                    C(f,HX_CURSOR,&c);
                }
            }
        }
        if(up && down && m && time(0)-t>=4)break;
    }
    close(p[0].fd);
    close(p[1].fd);
    close(f);
    printf("PS2 key events %d A down/up %d/%d mouse moves %d cursor %d,%d\n",k,down,up,m,c.x,c.y);
    T(down && up && m);
}
static void netstats(void)
{
    struct hx_stats h;
    int f=dev("/dev/hxctl",O_RDONLY);
    C(f,HX_STATS,&h);
    close(f);
    printf("ETH speed=%u rx=%u tx=%u drops=%u bad_fcs=%u full=%u filtered=%u wraps=%u\n",
           h.speed,h.rx,h.tx,h.drops,h.bad_fcs,h.rx_full,h.filtered,h.rx_wrap);
    T(h.speed==100);
}
static void net(char *ip,int burst)
{
    struct sockaddr_in a;
    struct pollfd p;
    unsigned char tx[1472],rx[1472];
    int i,n,j,f=socket(AF_INET,SOCK_DGRAM,0);
    T(f>=0);
    netstats();
    memset(&a,0,sizeof a);
    a.sin_family=AF_INET;
    a.sin_port=htons(47063);
    a.sin_addr.s_addr=inet_addr(ip);
    T(connect(f,(struct sockaddr *)&a,sizeof a)==0);
    p.fd=f;
    p.events=POLLIN;
    for(j=0;j<12;j++){
        n=j%2?1472:37;
        for(i=0;i<n;i++)tx[i]=i*17+3+j;
        T(send(f,tx,n,0)==n);
        T(poll(&p,1,3000)==1);
        T(recv(f,rx,sizeof rx,0)==n && !memcmp(tx,rx,n));
    }
    puts("UDP echo 12/12 PASS 37 1472");
    if(burst){
        /* Same ordered 43-byte replies as the Verilator fixture.
         * Sleep through the burst so the kernel must queue the packets. */
        T(send(f,"RX16",4,0)==4);
        sginap(5);
        for(i=0;i<43;i++)tx[i]=i*17+3;
        for(j=0;j<16;j++){
            tx[0]=j;
            T(poll(&p,1,3000)==1);
            T(recv(f,rx,sizeof rx,0)==43 && !memcmp(tx,rx,43));
        }
        puts("UDP RX 16/16 PASS 43");
    }
    close(f);
    netstats();
}
int main(int argc,char **argv)
{
    setbuf(stdout,0);
    if(argc==2 && !strcmp(argv[1],"inventory"))inventory();
    else if(argc==2)net(argv[1],0);
    else if(argc==3 && !strcmp(argv[2],"burst"))net(argv[1],1);
    else{
        inventory();
        screen();
    }
    puts("TANG PASS");
    return 0;
}
