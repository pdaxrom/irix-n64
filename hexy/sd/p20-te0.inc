/* Pinned release transitions. All addresses are relative to p20.
 * The data and indirect table precede the inode switches.
 * No on-card copies, no writes to existing file contents. */
#if defined(P20_INETD)
#define VERSION "12292043 inetd"
#define CHANGED 5u
#elif defined(P20_POWER)
#define VERSION "12292043"
#define CHANGED 3521u
#elif defined(P20_HXD1)
#define VERSION "12291505"
#define CHANGED 3577u
#else
#define VERSION "12290018"
#define CHANGED 3566u
#endif
static const struct { unsigned at,n; } changes[] = {
#if defined(P20_INETD)
    /* Reserve new blocks before publishing the inode, then free old blocks. */
    {652288,2}, {161,1}, {525,1}, {3,1}
#elif defined(P20_POWER)
    {648192,3547}, {515,1}, {159,3}, {1,1}
#elif defined(P20_HXD1)
    {644096,3601}, {339784,1}, {678937,1}, {515,1}, {158,3}, {1,1}
#else
    {640000,3589}, {339784,1}, {678937,1}, {515,1},
    {2,2}, {27,1}, {148,1}, {158,2}, {1,1}
#endif
};

static void verify(unsigned at,unsigned n,const unsigned char *expected)
{
    if (at>=BLOCKS || n>BLOCKS-at) fail("verify bounds");
    while (n) {
        unsigned count=n>HG_SD_MAX_CLEAR?HG_SD_MAX_CLEAR:n;
        unsigned char arg[4];
        put32(arg,count);
        if (command(HG_SD_HASH,ROOT_START+at,arg,sizeof arg,15)!=crc32(expected+at*512,count*512))
            fail("unexpected card contents");
        n-=count;
        at+=count;
    }
}

static unsigned update_te0(unsigned char *old,const unsigned char *target,int apply)
{
    unsigned total=0;
    for (unsigned i=0;i<sizeof changes/sizeof *changes;++i) {
        unsigned at=changes[i].at,end=at+changes[i].n;
        if (!at || at>=BLOCKS || changes[i].n>BLOCKS-at) fail("update bounds");
        while (at<end) {
            unsigned n=0;
            while (n<GROUP && at+n<end &&
                   memcmp(old+(at+n)*512,target+(at+n)*512,512)) ++n;
            if (!n) {++at;continue;}
            if (apply && command(HG_SD_INSTALL,ROOT_START+at,target+at*512,n*512,30)!=n)
                fail("firmware sector readback");
            memcpy(old+at*512,target+at*512,n*512);
            total+=n;
            at+=n;
        }
        if (apply) verify(changes[i].at,changes[i].n,target);
        printf("%s p20 offset %u count %u cumulative changes %u\n",
               apply?"VERIFIED":"PLAN",changes[i].at,changes[i].n,total);
        fflush(stdout);
    }
    if (total!=CHANGED || memcmp(old,target,BYTES)) fail("full local replay");
    return total;
}

int main(int argc,char **argv)
{
    if (argc!=2 || (strcmp(argv[1],"--plan") && strcmp(argv[1],"--apply-p20")))
        fail("expected --plan or --apply-p20");
    if (BLOCKS*512!=BYTES || ROOT_START!=4196352 || ROOT_END!=6293504 ||
        GROUP!=8 || HG_SD_MAX_CLEAR!=128) fail("card geometry");
#if defined(P20_INETD)
    const char *path="out/ip63/tang11/power-sd/root.efs";
    const char *digest="58f8808cc767da828c520be1411b16c4c342bf547e6770307a7bb7070e68d467";
    const unsigned char *target=image("out/ip63/tang11/inetd-sd/root.efs",
        "9b8d22d287fd7a3705069480f6432b1353e71d70ed3c695ea9feec9f825ef3e0");
#elif defined(P20_POWER)
    const char *path="out/ip63/tang11/dma-sd/root.efs";
    const char *digest="711b3dfb096b16d72e2da493653ef02743dd5ce738ab94a87003afb3a01f9cdb";
    const unsigned char *target=image("out/ip63/tang11/power-sd/root.efs",
        "58f8808cc767da828c520be1411b16c4c342bf547e6770307a7bb7070e68d467");
#elif defined(P20_HXD1)
    const char *path="out/ip63/tang11/te0-sd/root.efs";
    const char *digest="8f648ac7ddcce41a8da02d22c3b01e837d375f6960d803a089ffec1518fc9b15";
    const unsigned char *target=image("out/ip63/tang11/dma-sd/root.efs",
        "711b3dfb096b16d72e2da493653ef02743dd5ce738ab94a87003afb3a01f9cdb");
#else
    const char *path="out/ip63/tang11/multi-sd/root.efs";
    const char *digest="9cd8c23012e7aa0149016f3cb41a083861de518631b08e8cf906c6c410335c6b";
    const unsigned char *target=image("out/ip63/tang11/te0-sd/root.efs",
        "8f648ac7ddcce41a8da02d22c3b01e837d375f6960d803a089ffec1518fc9b15");
#endif
    unsigned char *old=image(path,digest);
    update_te0(old,target,0);
    puts("PASS full local replay 2097152 sectors");
    if (!strcmp(argv[1],"--plan")) return 0;
    if (munmap(old,BYTES)) fail("unmap private replay");
    old=image(path,digest);
    fast=1;
    char port[]="dock:FactoryAIOT Pro";
    int tcp=open_transport(port,3000000);
    if (command(HG_INFO,0,NULL,0,5)!=HG_SD_INSTALL_ID) fail("installer identity");
    verify(0,4169,old);
#if defined(P20_INETD)
    verify(4209,2,old);  /* Original /etc/init.d/network. */
    verify(648192,3547,old);
#elif defined(P20_POWER)
    verify(644096,3601,old);
#elif defined(P20_HXD1)
    verify(640000,3589,old);
#endif
    verify(BLOCKS-128,128,old);
    for (unsigned i=0;i<sizeof changes/sizeof *changes;++i)
        verify(changes[i].at,changes[i].n,old);
    puts("PASS original superblock, bitmap, /unix, target ranges and tail");
    fflush(stdout);
    unsigned n=update_te0(old,target,1);
    verify(0,637,target);
    close_transport(tcp);
    printf("PASS " VERSION " p20 %u sectors written, read back and verified\n",n);
    return 0;
}
