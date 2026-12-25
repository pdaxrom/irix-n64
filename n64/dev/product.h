/* Shared parser for one SGI v8 distribution or installation record.
 * All references are slices of the caller's buffer. The host marks one
 * installed subsystem, while showprods reads the same fields on IRIX. */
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
    fprintf(stderr, "Invalid or unsupported IRIX v8 product record\n");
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

static void reserved(Cursor *c)
{
    if (read16(c) || read16(c) || read16(c)) bad_product();
}

static void parse_product(unsigned char *buf, size_t size,
                          void (*visit)(const Product *))
{
    static const char format[] = "pd001V620P02";
    Cursor c;
    Product p;
    unsigned i, j, n;
    c.p = buf;
    c.left = size;
    if (memcmp(take(&c, sizeof format), format, sizeof format) ||
        read16(&c) != 0x7c4 || read16(&c) != 1 ||
        read16(&c) != 0x7c3 || read16(&c) != 8) bad_product();
    part(&c, &p.product);
    p.product.flags = take(&c, 2) + 1;
    take(&c, 4); /* creation time */
    reserved(&c);
    for (i = read16(&c); i; i--) {
        p.image.flags = take(&c, 2) + 1;
        part(&c, &p.image);
        take(&c, 4); /* format and order */
        p.version = value32(take(&c, 4));
        reserved(&c);
        for (j = read16(&c); j; j--) {
            p.subsystem.flags = take(&c, 2) + 1;
            part(&c, &p.subsystem);
            field(&c, NULL, 0); /* expression */
            p.date = take(&c, 4);
            dependencies(&c);
            for (n = read16(&c); n; n--) dependencies(&c);
            reserved(&c);
            for (n = read16(&c); n; n--) field(&c, NULL, 0);
            visit(&p);
        }
    }
    if (c.left) bad_product();
}
#endif
