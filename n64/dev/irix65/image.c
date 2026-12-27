/* SGI image reader for the big-endian o32 target. Keep the row table
 * and one scanline in memory, even for a full-screen RGBA image. */
#include <stdlib.h>
#include <limits.h>
#include <stddef.h>
#include "image.h"

int
iclose(IMAGE *im)
{
    int rc = im->stream ? fclose(im->stream) : 0;
    free(im->offsets);
    free(im->row);
    free(im);
    return rc;
}

IMAGE *
iopen(const char *path, const char *mode)
{
    IMAGE *im;
    unsigned rows;

    if (!mode || *mode != 'r') return NULL;
    im = calloc(1, sizeof *im);
    if (!im) return NULL;
    im->stream = fopen(path, "rb");
    if (!im->stream || fread(im, offsetof(IMAGE, stream), 1, im->stream) != 1 ||
        im->imagic != IMAGIC || (im->type != 1 && im->type != 0x101) ||
        !im->xsize || !im->ysize || !im->zsize || im->zsize > 4 ||
        im->dim < 1 || im->dim > 3 || im->colormap != 0)
        goto bad;
    im->name[79] = 0;
    rows = im->ysize * im->zsize;
    im->row = malloc(2 * im->xsize + 2);
    if (!im->row) goto bad;
    if (ISRLE(im->type)) {
        im->offsets = malloc(8 * rows);
        if (!im->offsets || fseek(im->stream, 512, SEEK_SET) ||
            fread(im->offsets, 8, rows, im->stream) != rows)
            goto bad;
        im->sizes = im->offsets + rows;
    } else if (rows > (INT_MAX-512) / im->xsize) goto bad;
    return im;
bad:
    iclose(im);
    return NULL;
}

int
getrow(IMAGE *im, void *buffer, unsigned y, unsigned z)
{
    unsigned short *row = buffer;
    unsigned i, pos, size, num, x = 0;
    unsigned char *p, *end;
    if (y >= im->ysize || z >= im->zsize) return -1;
    i = z * im->ysize + y;
    if (im->offsets) {
        pos = im->offsets[i];
        size = im->sizes[i];
        if (pos < 512 + 8 * im->ysize * im->zsize ||
            size > 2 * im->xsize + 2 || pos > INT_MAX - size) return -1;
    } else {
        size = im->xsize;
        pos = 512 + size * i;
    }
    p = im->row;
    if (fseek(im->stream, pos, SEEK_SET) || fread(p, 1, size, im->stream) != size)
        return -1;
    if (!im->offsets) {
        for (; x < size; x++) row[x] = p[x];
        return x;
    }
    end = p + size;
    while (p < end) {
        unsigned code = *p++;
        num = code & 127;
        if (!num) return x == im->xsize ? (int)x : -1;
        if (num > im->xsize - x || p == end) return -1;
        if (code & 128) {
            if (num > end - p) return -1;
            while (num--) row[x++] = *p++;
        } else {
            while (num--) row[x++] = *p;
            p++;
        }
    }
    return -1;
}
