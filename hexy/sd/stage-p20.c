/* Offline only. Place the selected release files in unused space in a
 * private copy of the current root. Keep the original data intact on the SD.
 * Use the same trusted reader and extent checks as the N64 tools. */
#define main efscat_main
#include "efscat.c"
#undef main

#define NB (1u << 21)
#if defined(P20_INETD)
#define STAGE 652288u
#elif defined(P20_POWER)
#define STAGE 648192u
#elif defined(P20_HXD1)
#define STAGE 644096u
#else
#define STAGE 640000u
#endif
static unsigned char map[NB/8], released[NB/8];
static unsigned next = STAGE;
static int output;

static void store(const void *p, size_t n, off_t off)
{
    if (off < 0 || off + n > BBTOB(NB) || pwrite(output,p,n,off) != (ssize_t)n)
        errx(1,"write to local EFS copy failed");
}

static unsigned number(const char *path)
{
    unsigned ino = EFS_ROOTINO;
    char tmp[128];
    if (strlcpy(tmp,path,sizeof tmp) >= sizeof tmp) errx(1,"path");
    for (char *s = strtok(tmp,"/"); s; s = strtok(NULL,"/")) {
        struct efs_dinode di = inode(ino);
        ino = lookup(&di,s);
    }
    return ino;
}

static void release(extent ex)
{
    check_extent(&ex);
    for (unsigned b=ex.ex_bn; b<ex.ex_bn+ex.ex_length; ++b) {
        if (btst(map,b) || btst(released,b)) errx(1,"unexpected old allocation");
        bset(released,b);
    }
}

/* Build an independent free-space map, accounting for indirect extent
 * tables as well as file data. The source images are clean mkfs images. */
static void account(unsigned char *available,extent ex)
{
    check_extent(&ex);
    for (unsigned b=ex.ex_bn; b<ex.ex_bn+ex.ex_length; ++b) {
        if (!btst(available,b)) errx(1,"duplicated or reserved EFS block %u",b);
        bclr(available,b);
    }
}

static void audit(void)
{
    unsigned char available[NB/8]={0};
    if ((unsigned)fs->fs_size>NB || fs->fs_bmblock || fs->fs_firstcg!=514)
        errx(1,"unexpected bitmap geometry");
    for (int cg=0;cg<fs->fs_ncg;++cg) {
        int start=EFS_CGIMIN(fs,cg);
        for (int i=fs->fs_cgisize;i<fs->fs_cgfsize;++i)
            bset(available,start+i);
    }
    for (efs_ino_t i=EFS_ROOTINO;i<fs->fs_ipcg*fs->fs_ncg;++i) {
        struct efs_dinode di=inode(i);
        if (!di.di_mode || !di.di_numextents) continue;
        extent *list=extents(&di);
        for (int j=0;j<di.di_numextents;++j) account(available,list[j]);
        free(list);
        if (di.di_numextents>EFS_DIRECTEXTENTS) {
            extent *p=di.di_u.di_extents;
            for (unsigned j=0;j<p[0].ex_offset;++j) account(available,p[j]);
        }
    }
    read_at(map,sizeof map,BBTOB(EFS_BITMAPBB));
    if (memcmp(map,available,sizeof map)) errx(1,"bitmap differs from allocated extents");
    puts("PASS bitmap, file extents and indirect tables");
}

static unsigned reserve(unsigned count)
{
    unsigned start = next;
    if (!count || count>STAGE+4096-next) errx(1,"staging area too small");
    for (; next<start+count; ++next) {
        if (!btst(map,next) || btst(released,next)) errx(1,"staging area occupied");
        bclr(map,next);
    }
    return start;
}

static void relocate(const char *path, int old, int source)
{
    fd = old;
    unsigned ino = number(path);
    struct efs_dinode prev = inode(ino);
    extent *list = extents(&prev);
    if ((prev.di_mode & IFMT)!=IFREG) errx(1,"regular files only");
    for (int i=0;i<prev.di_numextents;++i) release(list[i]);
    free(list);
    if (prev.di_numextents>EFS_DIRECTEXTENTS) {
        extent *p = prev.di_u.di_extents;
        for (unsigned i=0;i<p[0].ex_offset;++i) release(p[i]);
    }
    fd = source;
    if (number(path)!=ino) errx(1,"inode number changed");
    struct efs_dinode di = inode(ino);
    if (di.di_mode!=prev.di_mode || di.di_nlink!=1) errx(1,"mode/link change");
    list = extents(&di);
    unsigned start = next;
    for (int i=0;i<di.di_numextents;++i) {
        unsigned char buf[BBSIZE*EFS_MAXEXTENTLEN];
        unsigned bytes = list[i].ex_length*BBSIZE;
        read_at(buf,bytes,BBTOB(list[i].ex_bn));
        list[i].ex_bn = reserve(list[i].ex_length);
        check_extent(&list[i]);
        store(buf,bytes,BBTOB(list[i].ex_bn));
    }
    extent *p = di.di_u.di_extents;
    memset(&di.di_u,0,sizeof di.di_u);
    if (di.di_numextents>EFS_DIRECTEXTENTS) {
        extent table[BBSIZE/sizeof(extent)] = {0};
        if ((unsigned)di.di_numextents>sizeof table/sizeof *table) errx(1,"indirect table");
        for (int i=0;i<di.di_numextents;++i) {
            table[i]=list[i];
            disk_extent(&table[i],1);
        }
        p->ex_offset = 1;
        p->ex_length = 1;
        p->ex_bn = reserve(1);
        check_extent(p);
        store(table,sizeof table,BBTOB(p->ex_bn));
    } else memcpy(p,list,di.di_numextents*sizeof *list);
    free(list);
    unsigned ib = EFS_ITOBB(fs,ino);
    printf("%s inode %u sector %u data %u blocks %llu end %u\n",
           path,ino,ib,start,(unsigned long long)BTOBB(di.di_size),next);
    disk_inode(&di,1);
    store(&di,sizeof di,BBTOB(ib)+EFS_ITOO(fs,ino)*sizeof di);
}

int main(int argc, char **argv)
{
    if (argc!=4) errx(1,"usage: stage-p20 old.efs release.efs new-copy.efs");
    if (open_image(argv[1])!=BBTOB(NB)) errx(1,"old size");
    int old=fd;
    struct efs orig = *fs;
    audit();
    if (open_image(argv[2])!=BBTOB(NB)) errx(1,"new size");
    int source=fd;
    orig.fs_tfree=fs->fs_tfree;
    orig.fs_checksum=fs->fs_checksum;
    if (memcmp(&orig,fs,offsetof(struct efs,fs_checksum)) || fs->fs_replsb ||
        fs->fs_bmblock || BTOBB(fs->fs_bmsize)*BBSIZE!=sizeof map)
        errx(1,"unexpected geometry");
    output=open(argv[3],O_RDWR|O_CREAT|O_EXCL,0600);
    if (output<0) err(1,"new private image");
    fd=old;
    static unsigned char buf[1<<20];
    for (off_t off=0;off<BBTOB(NB);off+=sizeof buf) {
        read_at(buf,sizeof buf,off);
        store(buf,sizeof buf,off);
    }
#ifdef P20_INETD
    relocate("/etc/init.d/network",old,source);
#else
    relocate("/unix",old,source);
#ifndef P20_POWER
    relocate("/sbin/hxcheck",old,source);
    relocate("/usr/include/sys/hx.h",old,source);
#endif
#endif
    unsigned free_blocks=0;
    for (size_t i=0;i<sizeof map;++i) {
        map[i]|=released[i];
        free_blocks+=__builtin_popcount(map[i]);
    }
    if (free_blocks!=(unsigned)fs->fs_tfree) errx(1,"free block count");
    store(map,sizeof map,BBTOB(EFS_BITMAPBB));
    fd=source;
    read_at(buf,BBSIZE,EFS_SUPERBOFF);
    store(buf,BBSIZE,EFS_SUPERBOFF);
    if (fsync(output) || close(output)) err(1,"save");
    close(old);
    close(source);
    open_image(argv[3]);
    audit();
    close(fd);
    compare_copy(argv[2],argv[3]);
    return 0;
}
