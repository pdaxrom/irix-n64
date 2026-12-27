/* SGI imgsize, subimg and toppm operations used by mksprite and gs2dex. */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "image.h"

static int
coordinate(const char *s, int limit)
{
    char *end;
    long n = strtol(s, &end, 10);
    return *s && !*end && n >= 0 && n < limit ? n : -1;
}

static int
crop(IMAGE *im, FILE *fp, unsigned short *row, int *r)
{
    unsigned short hdr[256];
    int x, y, z;
    memset(hdr, 0, sizeof hdr);
    hdr[0] = IMAGIC;
    hdr[1] = 1;
    hdr[2] = im->dim;
    hdr[3] = r[1] - r[0] + 1;
    hdr[4] = r[3] - r[2] + 1;
    hdr[5] = im->zsize;
    hdr[9] = 255;
    if (fwrite(hdr, sizeof hdr, 1, fp) != 1) return -1;
    for (z = 0; z < im->zsize; z++)
        for (y = r[2]; y <= r[3]; y++) {
            if (getrow(im, row, y, z) < 0) return -1;
            for (x = r[0]; x <= r[1]; x++)
                if (putc(row[x], fp) == EOF) return -1;
        }
    return 0;
}

static int
ppm(IMAGE *im, FILE *fp, unsigned short *row)
{
    int x, y, z, n = im->xsize;
    int channels = im->zsize < 3 ? 1 : 3;
    fprintf(fp, "P6\n%d %d\n255\n", n, im->ysize);
    for (y = im->ysize-1; y >= 0; y--) {
        for (z = 0; z < channels; z++)
            if (getrow(im, row + n*z, y, z) < 0) return -1;
        for (x = 0; x < n; x++)
            for (z = 0; z < 3; z++)
                if (putc(row[x + n*(z % channels)], fp) == EOF) return -1;
    }
    return 0;
}

int
main(int argc, char **argv)
{
    const char *name = strrchr(argv[0], '/');
    IMAGE *im;
    int r[4], i, rc;
    unsigned short *row;
    FILE *fp;
    struct stat a, b;
    name = name ? name+1 : argv[0];
    if ((!strcmp(name, "imgsize") && argc != 2) ||
        (!strcmp(name, "subimg") && argc != 7) ||
        (!strcmp(name, "toppm") && argc != 3) ||
        (argc != 2 && argc != 3 && argc != 7)) {
        fprintf(stderr, "usage: imgsize input | toppm input output | subimg input output x1 x2 y1 y2\n");
        return 2;
    }
    im = iopen(argv[1], "r");
    if (!im) {
        fprintf(stderr, "%s: cannot read SGI image %s\n", name, argv[1]);
        return 1;
    }
    if (argc == 2) {
        printf("%u %u %u\n", im->xsize, im->ysize, im->zsize);
        return iclose(im) != 0;
    }
    if (argc == 7) {
        for (i = 0; i < 4; i++)
            r[i] = coordinate(argv[3+i], i < 2 ? im->xsize : im->ysize);
        if (r[0] < 0 || r[2] < 0 || r[0] > r[1] || r[2] > r[3]) {
            fprintf(stderr, "%s: invalid crop rectangle\n", name);
            return 1;
        }
    }
    if (fstat(fileno(im->stream), &a) ||
        (!stat(argv[2], &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino)) {
        fprintf(stderr, "%s: invalid output file\n", name);
        return 1;
    }
    row = malloc(3 * im->xsize * sizeof *row);
    if (!row || !(fp = fopen(argv[2], "wb"))) {
        perror(name);
        return 1;
    }
    rc = argc == 7 ? crop(im, fp, row, r) : ppm(im, fp, row);
    free(row);
    iclose(im);
    if (fclose(fp) || rc) {
        fprintf(stderr, "%s: conversion failed\n", name);
        return 1;
    }
    return 0;
}
