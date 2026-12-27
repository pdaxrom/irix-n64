/* Read interface for SGI planar images, used by the SDK utilities. */
#ifndef IP64_GL_IMAGE_H
#define IP64_GL_IMAGE_H
#include <stdio.h>

#define IMAGIC 0732
#define BPP(t) ((t) & 255)
#define ISRLE(t) (((t) & 0xff00) == 0x100)
typedef struct {
    unsigned short imagic, type, dim, xsize, ysize, zsize;
    unsigned int min, max, wastebytes;
    char name[80];
    unsigned int colormap;
    FILE *stream;
    unsigned char *row;
    unsigned int *offsets, *sizes;
} IMAGE;

#ifdef __cplusplus
extern "C" {
#endif
IMAGE *iopen(const char *, const char *);
int getrow(IMAGE *, void *, unsigned int, unsigned int);
int iclose(IMAGE *);
#ifdef __cplusplus
}
#endif
#endif
