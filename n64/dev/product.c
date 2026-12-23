/* Build an installed product record for the IRIX 6.2 SDK image.
 * Read the v8 distribution descriptor on stdin. Preserve the original
 * version, descriptions and dependencies. Only the selected subsystem
 * and its parents are installed. This profile has one small product. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char data[65536];
static size_t pos, size;

static void fail(const char *why)
{
    fprintf(stderr, "product: %s at byte %zu\n", why, pos);
    exit(1);
}

static unsigned char *take(size_t len)
{
    if (len > size - pos) fail("truncated descriptor");
    unsigned char *p = data + pos;
    pos += len;
    return p;
}

static unsigned read16(void)
{
    const unsigned char *p = take(2);
    return p[0] * 256 + p[1];
}

/* SGI strings have a big-endian byte count and no terminator. */
static int read_string(const char *match)
{
    unsigned len = read16();
    const unsigned char *p = take(len);
    return match && strlen(match) == len && !memcmp(p, match, len);
}

enum { INSTALLED = 0x80 };

/* The install bit is in the low byte of each big-endian flags field. */
static unsigned char *status_byte(void)
{
    unsigned char *flags = take(2);
    if (flags[1] & INSTALLED) fail("expected distribution media");
    return flags + 1;
}

static void dependencies(void)
{
    for (unsigned n = read16(); n; --n) {
        read_string(NULL); /* product */
        read_string(NULL); /* image */
        read_string(NULL); /* subsystem */
        take(8); /* low and high version */
    }
}

static void reserved(void)
{
    if (read16() || read16() || read16()) fail("unsupported product fields");
}

int main(int argc, char **argv)
{
    static const char format[] = "pd001V620P02";
    int found = 0;
    char *end;
    if (argc != 5) fail("expected product image subsystem epoch");
    unsigned long epoch = strtoul(argv[4], &end, 10);
    if (end == argv[4] || *end || epoch > 0x7fffffff ||
        strspn(argv[4], "0123456789") != strlen(argv[4])) fail("invalid IRIX time");
    size = fread(data, 1, sizeof(data), stdin);
    if (ferror(stdin) || !feof(stdin)) fail("unreadable or oversized descriptor");
    if (memcmp(take(sizeof(format)), format, sizeof(format)) ||
        read16() != 0x7c4 || read16() != 1 || read16() != 0x7c3 || read16() != 8)
        fail("expected a single v8 product");
    if (!read_string(argv[1])) fail("wrong product");
    read_string(NULL); /* description */
    unsigned char *product = status_byte();
    take(4); /* creation time */
    reserved();
    for (unsigned i = read16(); i; --i) {
        unsigned char *image = status_byte();
        int image_match = read_string(argv[2]);
        read_string(NULL);
        take(8); /* format, order and version */
        reserved();
        for (unsigned j = read16(); j; --j) {
            unsigned char *subsystem = status_byte();
            int match = read_string(argv[3]);
            read_string(NULL); /* description */
            read_string(NULL); /* expression */
            unsigned char *date = take(4);
            if (image_match && match) {
                if (found) fail("duplicate subsystem");
                found = 1;
                *product |= INSTALLED;
                *image |= INSTALLED;
                *subsystem |= INSTALLED;
                for (int k = 0; k < 4; ++k)
                    date[k] = (unsigned char)(epoch >> (24 - 8 * k));
            }
            dependencies(); /* replacements */
            for (unsigned n = read16(); n; --n) dependencies();
            reserved();
            for (unsigned n = read16(); n; --n) read_string(NULL); /* attributes */
        }
    }
    if (!found || pos != size) fail("missing subsystem or unexpected trailing data");
    if (fwrite(data, 1, size, stdout) != size || fflush(stdout)) fail("write error");
    return 0;
}
