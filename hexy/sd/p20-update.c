/* One-card transition from release2 to 12281624, with P20_TE0 to
 * the staged 12290018 image, with P20_HXD1 from 12290018 to 12291505,
 * with P20_POWER for the /unix-only update to 12292043, or with
 * P20_INETD for the stock network script on that same kernel.
 * Read-only dry run unless --apply-p20 was explicitly selected. */
#define main upstream_main
#include "uart-boot.c"
#undef main
#include "limits.h"
#include <CommonCrypto/CommonDigest.h>
#include <sys/mman.h>

#define BYTES (1u << 30)
#define GROUP (HG_BOOT_BLOCK / 512u)
#define BLOCKS (ROOT_END - ROOT_START)
#define LITERAL UINT32_MAX

static unsigned char *image(const char *path, const char *sha)
{
    int fd=open(path,O_RDONLY);
    if(fd<0 || lseek(fd,0,SEEK_END)!=BYTES)fail("unexpected EFS length");
    unsigned char *p=mmap(NULL,BYTES,PROT_READ|PROT_WRITE,MAP_PRIVATE,fd,0);
    close(fd);
    if(p==MAP_FAILED)fail("map EFS");
    unsigned char sum[32];
    char hex[65];
    CC_SHA256(p,BYTES,sum);
    for(unsigned i=0;i<32;i++)sprintf(hex+2*i,"%02x",sum[i]);
    if(strcmp(hex,sha))fail("unexpected EFS digest");
    return p;
}

#if defined(P20_TE0) + defined(P20_HXD1) + defined(P20_POWER) + defined(P20_INETD) > 1
#error Choose only one p20 transition
#elif defined(P20_TE0) || defined(P20_HXD1) || defined(P20_POWER) || defined(P20_INETD)
#include "p20-te0.inc"
#else
static const uint32_t offsets[] = {COPY_OFFSETS};

/* Always move forwards through the destination. A copy only reads from
 * a higher group which has not been modified yet. Group zero goes last. */
static unsigned source(const unsigned char *old,const unsigned char *target,unsigned d)
{
    const unsigned char *want=target+512*d;
    if(!memcmp(old+512*d,want,HG_BOOT_BLOCK))return 0;
    for(unsigned i=0;d && i<sizeof offsets/sizeof *offsets;i++){
        unsigned delta=offsets[i];
        if(delta>=HG_SD_MAX_CLEAR && delta<=BLOCKS-d-GROUP &&
           !memcmp(old+512*(d+delta),want,HG_BOOT_BLOCK))return delta;
    }
    return LITERAL;
}

static void check_group(unsigned d,const unsigned char *efs)
{
    unsigned char arg[4];
    put32(arg,HG_SD_MAX_CLEAR);
    if(command(HG_SD_HASH,ROOT_START+d,arg,4,15)!=crc32(efs+512*d,HG_SD_MAX_CLEAR*512))
        fail("card sample mismatch");
}

int main(int argc,char **argv)
{
    if(argc!=2 || (strcmp(argv[1],"--plan") && strcmp(argv[1],"--apply-p20")))
        fail("use --plan or --apply-p20 from the project root");
    const int apply=!strcmp(argv[1],"--apply-p20");
    unsigned char *old=image("out/ip63/tang11/release2/root.efs",
        "8a8348c8d221d365bc229d9fd7d81a83507f3ed1b7856d4edadcc8858d5e6ffd");
    const unsigned char *target=image("out/ip63/tang11/multi-sd/root.efs",
        "9cd8c23012e7aa0149016f3cb41a083861de518631b08e8cf906c6c410335c6b");
    if(BLOCKS*512!=BYTES || ROOT_START!=4196352 || ROOT_END!=6293504 ||
       GROUP!=8 || HG_SD_MAX_CLEAR!=128)fail("geometry");
    int tcp=-1;
    if(apply){
        char port[]="dock:FactoryAIOT Pro";
        fast=1;
        tcp=open_transport(port,3000000);
        if(command(HG_INFO,0,NULL,0,5)!=HG_SD_INSTALL_ID)fail("RAM installer identity");
        for(unsigned d=0;d<4096;d+=HG_SD_MAX_CLEAR)check_group(d,old);
        check_group(BLOCKS-HG_SD_MAX_CLEAR,old);
        puts("PASS original first 2 MiB and final 64 KiB");
    }
    double start=now();
    unsigned copied=0,sent=0,kept=0,report=8192;
    for(unsigned pos=GROUP;pos<=BLOCKS;){
        unsigned d=pos==BLOCKS ? 0 : pos;
        unsigned delta=source(old,target,d),n=GROUP;
        if(!delta){kept+=n;pos+=n;continue;}
        if(delta!=LITERAL){
            while(n<HG_SD_MAX_CLEAR && d+n+delta+GROUP<=BLOCKS &&
                  !memcmp(old+512*(d+n+delta),target+512*(d+n),HG_BOOT_BLOCK))n+=GROUP;
        }
        if(d>=BLOCKS || n>BLOCKS-d)fail("destination outside p20");
        const unsigned char *data=target+512*d;
        if(delta==LITERAL){
            if(apply && command(HG_SD_INSTALL,ROOT_START+d,data,n*512,30)!=n)
                fail("literal readback");
            memcpy(old+512*d,data,n*512);
            sent+=n;
        }else{
            if(delta<n || delta>BLOCKS-d-n)fail("unsafe relocation");
            unsigned char arg[12];
            put32(arg,ROOT_START+d+delta);
            put32(arg+4,n);
            put32(arg+8,crc32(data,n*512));
            if(apply && command(P20_COPY,ROOT_START+d,arg,12,30)!=n)
                fail("relocation readback");
            memcpy(old+512*d,old+512*(d+delta),n*512);
            copied+=n;
        }
        if(memcmp(old+512*d,data,n*512))fail("in-place replay");
        if(copied+sent>=report || !d){
            printf("%s d=%u n=%u, moved=%u UART=%u, %.1f KiB/s\n",
                apply?"VERIFIED":"PLAN",d,n,copied,sent,(copied+sent)*0.5/(now()-start));
            fflush(stdout);
            report+=8192;
        }
        pos+=n;
    }
    if(kept+sent+copied!=BLOCKS || memcmp(old,target,BYTES))fail("full replay");
    if(apply){
        for(unsigned d=0;d<4096;d+=HG_SD_MAX_CLEAR)check_group(d,target);
        check_group(BLOCKS-HG_SD_MAX_CLEAR,target);
        close_transport(tcp);
    }
    printf("PASS %s, kept %u, moved %u, UART %u, replayed %u sectors\n",
           apply?"p20 update with readback":"dry run",kept,copied,sent,BLOCKS);
    return 0;
}
#endif
