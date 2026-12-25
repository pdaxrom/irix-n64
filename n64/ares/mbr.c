/* Emit a regular fixture image to stdout. No disk device access. */
#include <stdio.h>
#include <string.h>
#include "fdisk.h"
#include "volumes.h"

int main(int argc, char **argv)
{
    struct fdisk_mbr mbr;
    unsigned char sector[512];
    unsigned i, j, pos = 1;
    FILE *src;
    if (argc != 4) return 1;
    memset(&mbr, 0, sizeof mbr);
    fdisk_mbr_initialize(&mbr);
    for (i = 0; i < 4; ++i) {
        const struct test_slice *v = test_volumes + i;
        fdisk_partition_set(&mbr.fm_partitions[i], 0, v->type, v->start, v->count);
    }
    if (fwrite(&mbr, 1, 512, stdout) != 512) return 1;
    for (i = 0; i < 4; ++i) {
        const struct test_slice *v = test_volumes + i;
        memset(sector, 0, sizeof sector);
        for (; pos < v->start; ++pos)
            if (fwrite(sector, 1, 512, stdout) != 512) return 1;
        src = NULL;
        if (i != 2 && !(src = fopen(argv[i == 3 ? 3 : i+1], "rb"))) return 1;
        for (j = 0; j < v->count; ++j, ++pos) {
            if (src && fread(sector, 1, 512, src) != 512) return 1;
            if (fwrite(sector, 1, 512, stdout) != 512) return 1;
        }
        if (src && (getc(src) != EOF || fclose(src))) return 1;
    }
    memset(sector, 0, sizeof sector);
    for (; pos < TEST_USB_SECTORS; ++pos)
        if (fwrite(sector, 1, 512, stdout) != 512) return 1;
    return fflush(stdout) != 0;
}
