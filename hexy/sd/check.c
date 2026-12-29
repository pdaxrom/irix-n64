/* Exercise the same MBR walker and EFS loader that run in HEXYBE.BIN. */
#include "bios.h"
#include "myfpga_partitions.h"
#include "limits.h"
#include <stdio.h>
#include <string.h>

static int read_sector(void *file, unsigned lba, unsigned char *p)
{
#ifdef IP63_TRACE_LBA
    fprintf(stderr, "LBA %u\n",lba);
#endif
    return fseek(file, 512L*lba, SEEK_SET) || fread(p,1,512,file) != 512;
}

static unsigned char elf[IMAGE_LIMIT];

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    FILE *disk = fopen(argv[1], "rb"), *kernel = fopen(argv[2], "rb");
    unsigned char mbr[512];
    struct mysd_table t;
    if (!disk || !kernel || read_sector(disk,0,mbr) ||
        mysd_scan(&t,SECTORS,mbr,read_sector,disk)) return 3;
    for (unsigned i=1;i<=21;i++) {
        const struct myfpga_sd_partition *p = &t.part[i];
        if (!(p->flags & MYSD_PART_VALID)) return 4;
        printf("p%u %02x %u %u\n",i,p->type,p->start,p->sectors);
    }
    if (t.part[20].start!=ROOT_START || t.part[20].sectors!=2097152 ||
        t.part[20].type!=0x83 || t.part[21].start!=ROOT_END+2048 ||
        t.part[21].sectors!=131072 || t.part[21].type!=0x82 || t.part[22].flags) return 5;
    struct source s;
    struct image im;
    unsigned size;
    enum filesystem type;
    const char *err = source_parse(&s,"sd0p20:/unix");
    if (!err) err = kernel_read(&s,read_sector,disk,SECTORS,elf,sizeof elf,&size,&type);
#ifdef TANG_DUAL_ENDIAN
    if (!err && image_order(elf,size)!=HEXY_BE) return 10;
#endif
    if (!err) err = plan(&im,elf,size,HEXY_BE);
    if (err) {
        fprintf(stderr, "%s\n",err);
        return 6;
    }
    if (type != FS_EFS || im.entry != 0x80020000 || s.part!=20) return 7;
    for (unsigned i=0;i<size;i++)
        if (fgetc(kernel)!=elf[i]) return 8;
    if (fgetc(kernel)!=EOF || ferror(kernel)) return 9;
    printf("PASS BIOS %s EFS %u bytes entry %08x\n",s.path,size,im.entry);
    return 0;
}
