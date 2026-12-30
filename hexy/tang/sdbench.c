/* SD throughput under IRIX on HexyCore. Each count unit is 32 KiB.
 * Build with IDO 7.1 (-mips2 -o32 -KPIC -O0 -D_BSD_TIME) and run as root.
 * ./sdbench 128           3 x 4 MiB direct EFS I/O with fsync and readback
 * ./sdbench 128 raw       read the first 4 MiB of the root partition
 * ./sdbench 128 raw 256   same LBAs, 256-byte offset forces PIO
 * ./sdbench 8 512         single-sector control, 3 x 256 KiB and readback
 * Mode inferred from driver alignment, size, and voluntary switch counts.
 * Only the file test writes. It unlinks the new file immediately.
 */
#include <fcntl.h>
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/times.h>
#include <string.h>
#include <stdlib.h>
#define N 32768
static char data[2*N+16384+512];
static unsigned ms(void){
 struct timeval t;
 gettimeofday(&t,0);
 return (unsigned)t.tv_sec*1000+t.tv_usec/1000;
}
static void bad(char *s){perror(s);exit(1);}
static struct rusage usage;
static struct tms tick;
static void begin(void){
 if(getrusage(RUSAGE_SELF,&usage))bad("getrusage");
 times(&tick);
}
static void show(void){
 struct rusage u;
 struct tms t;
 times(&t);
 if(getrusage(RUSAGE_SELF,&u))bad("getrusage");
 printf(" context voluntary %ld involuntary %ld CPU ticks %ld+%ld\n",
 (long)(u.ru_nvcsw-usage.ru_nvcsw),(long)(u.ru_nivcsw-usage.ru_nivcsw),
 (long)(t.tms_utime-tick.tms_utime),(long)(t.tms_stime-tick.tms_stime));
}
int main(int ac,char **av){
 unsigned *a=(unsigned *)(((unsigned)data+16383)&~16383);
 unsigned *b=a+N/4;
 unsigned seed=17,t,w,r;
 int f,i,j,k,pass;
 int n=ac>1?atoi(av[1]):128;
 int size=N;
 struct dioattr d;
 char name[64];
 if(n<1||n>512)return 1;
 setbuf(stdout,0);
 printf("clock ticks/s %ld\n",(long)sysconf(_SC_CLK_TCK));
 if(ac>2 && !strcmp(av[2],"raw")){
  int delta=ac>3?atoi(av[3]):0;
  if(delta!=0 && delta!=256)return 2;
  b+=delta/4;
  memset(b,0,N);
  f=open("/hw/rdisk/root",O_RDONLY);
  if(f<0)bad("open read");
  begin();t=ms();
  for(i=0;i<n;i++)if(read(f,b,N)!=N)bad("raw read");
  printf("RAW %d KiB delta %d %u ms",n*32,delta,ms()-t);show();
  return 0;
 }
 sprintf(name,"/root/.sdtest.%d",getpid());
 f=open(name,O_CREAT|O_EXCL|O_DIRECT|O_RDWR,0600);
 if(f<0)bad("create");
 if(unlink(name)<0)bad("unlink");
 if(fcntl(f,F_DIOINFO,&d)<0)bad("direct");
 printf("Direct memory %d min %d max %d\n",d.d_mem,d.d_miniosz,d.d_maxiosz);
 if(ac>2)size=atoi(av[2]);
 if(size!=512 && size!=4096 && size!=16384 && size!=N)return 2;
 while(size>d.d_maxiosz&&size>=1024)size/=2;
 if(size<d.d_miniosz||d.d_mem>16384)return 2;
 if(ac>3){
  if(atoi(av[3])!=256 || d.d_mem>256 || (d.d_mem>0 && 256%d.d_mem))return 2;
  a+=64;b+=64;
 }
 k=n*N/size;
 for(pass=0;pass<3;pass++){
  for(j=0;j<size/4;j++)a[j]=seed=seed*1664525+1013904223;
  if(lseek(f,0,0)!=0)bad("seek");
  printf("pass %d block %d bytes %d\n",pass+1,size,k*size);
  begin();t=ms();
  for(i=0;i<k;i++){
   a[0]=i;
   if(write(f,a,size)!=size)bad("write");
  }
  if(fsync(f)<0)bad("sync");
  w=ms()-t;
  printf("W %u ms",w);show();
  if(lseek(f,0,0)!=0)bad("seek");
  begin();t=ms();
  for(i=0;i<k;i++)if(read(f,b,size)!=size)bad("read");
  r=ms()-t;
  printf("R %u ms",r);show();
  if(lseek(f,0,0)!=0)bad("seek");
  for(i=0;i<k;i++){
   a[0]=i;
   if(read(f,b,size)!=size)bad("verify");
   if(memcmp(a,b,size)){printf("MISMATCH block %d\n",i);return 3;}
  }
  printf("OK %d\n",pass+1);
 }
 if(close(f)<0)bad("close");
 return 0;
}
