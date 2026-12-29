/* Reuse PMAX's PMX2 transport and CRC. No storage write requests here. */
#define main upstream_main
#include "uart-boot.c"
#undef main
#include "limits.h"
int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "blank") && strcmp(argv[1], "rom")))
        fail("usage: scan blank|rom");
    fast = 1;
    char port[] = "dock:FactoryAIOT Pro";
    int tcp = open_transport(port, 3000000);
    if (!strcmp(argv[1],"rom")) {
        if (command(0x44,0,NULL,0,5) != HG_BIOS_ROM_TAG)
            fail("HG return failed");
        close_transport(tcp);
        return 0;
    }
    if (command(HG_INFO,0,NULL,0,5) != HG_SD_INSTALL_ID)
        fail("installer identity");
    double start = now();
    for (uint32_t lba = FIRST_EBR; lba < LAST_END;) {
        unsigned char size[4];
        uint32_t n = LAST_END - lba;
        if (n > 4096) n = 4096;
        put32(size,n);
        uint32_t nonzero = command(0x43,lba,size,4,45);
        if (nonzero) {
            fprintf(stderr,"nonzero LBA %u\n", nonzero);
            fail("occupied sector");
        }
        lba += n;
        if (lba == LAST_END || !((lba-FIRST_EBR)%32768)) {
            printf("Blank through LBA %u, %.1f KiB/s\n", lba-1, (lba-FIRST_EBR)/2.0/(now()-start));
            fflush(stdout);
        }
    }
    close_transport(tcp);
    puts("PASS blank EBR, root, swap and alignment gaps");
    return 0;
}
