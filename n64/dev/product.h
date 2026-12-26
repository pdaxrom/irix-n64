/* SGI distribution and installation records. Flags and dates point into
 * the input buffer so inst can publish a descriptor without rewriting it. */
#ifndef IP64_PRODUCT_H
#define IP64_PRODUCT_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { INSTALLED = 0x80, MAX_DESCRIPTOR = 65536 };
typedef struct {
    unsigned char *flags;
    char name[128], description[512];
} Part;
typedef struct {
    Part product, image, subsystem;
    unsigned long version;
    unsigned char *date;
} Product;

typedef struct {
    unsigned char *p;
    size_t left;
} Cursor;

static void bad_product(void)
{
    fprintf(stderr, "Invalid or unsupported IRIX product record\n");
    exit(1);
}

static unsigned char *take(Cursor *c, size_t n)
{
    unsigned char *p = c->p;
    if (n > c->left) bad_product();
    c->left -= n;
    c->p += n;
    return p;
}

static unsigned read16(Cursor *c)
{
    const unsigned char *p = take(c, 2);
    return p[0] * 256 + p[1];
}

static unsigned long value32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           (p[2] << 8) | p[3];
}

static void field(Cursor *c, char *out, size_t cap)
{
    unsigned len = read16(c);
    unsigned char *p = take(c, len);
    if (out) {
        if (len >= cap || memchr(p, 0, len)) bad_product();
        memcpy(out, p, len);
        out[len] = 0;
    }
}

static void part(Cursor *c, Part *p)
{
    field(c, p->name, sizeof p->name);
    field(c, p->description, sizeof p->description);
}

static void dependencies(Cursor *c)
{
    unsigned n;
    for (n = read16(c); n; n--) {
        field(c, NULL, 0); /* product */
        field(c, NULL, 0); /* image */
        field(c, NULL, 0); /* subsystem */
        take(c, 8); /* low and high version */
    }
}

static void attributes(Cursor *c)
{
    unsigned i, n;
    for (i = 0; i < 3; i++)
        for (n = read16(c); n; n--) field(c, NULL, 0);
}

static void parse_product(unsigned char *buf, size_t size,
                          void (*visit)(const Product *))
{
    const unsigned char *format;
    Cursor c;
    Product p;
    unsigned i, j, n, version;
    c.p = buf;
    c.left = size;
    format = take(&c, 13);
    if (memcmp(format, "pd001V", 6) || format[12] ||
        read16(&c) != 0x7c4 || read16(&c) != 1 ||
        read16(&c) != 0x7c3) bad_product();
    version = read16(&c);
    if (version != 5 && version != 8 && version != 9) bad_product();
    part(&c, &p.product);
    p.product.flags = take(&c, 2) + 1;
    take(&c, 4); /* creation time */
    if (version == 5) {
        if (read16(&c)) bad_product();
    } else attributes(&c);
    for (i = read16(&c); i; i--) {
        p.image.flags = take(&c, 2) + 1;
        part(&c, &p.image);
        take(&c, 4); /* format and order */
        p.version = value32(take(&c, 4));
        if (version == 5 && (read16(&c) || read16(&c))) bad_product();
        attributes(&c);
        for (j = read16(&c); j; j--) {
            p.subsystem.flags = take(&c, 2) + 1;
            part(&c, &p.subsystem);
            field(&c, NULL, 0); /* expression */
            p.date = take(&c, 4);
            dependencies(&c);
            for (n = read16(&c); n; n--) dependencies(&c);
            if (version != 5) {
                dependencies(&c);
                dependencies(&c);
                dependencies(&c);
            }
            for (n = read16(&c); n; n--) field(&c, NULL, 0);
            if (version == 9) dependencies(&c);
            visit(&p);
        }
    }
    if (c.left) bad_product();
}
#endif
