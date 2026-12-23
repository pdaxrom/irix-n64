/* Host regression test for the kernel's compressed /var backing. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define NBPC 4096
#define VAR_BYTES (512 * 1024)
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define KM_NOSLEEP 1
static char *pages[VAR_BYTES / NBPC];
static unsigned ip64_var_pages = 2, limit = VAR_BYTES / NBPC;

static char *
kmem_alloc(unsigned bytes, int flags)
{
    assert(bytes == NBPC && flags == KM_NOSLEEP);
    return ip64_var_pages < limit ? malloc(bytes) : NULL;
}

static void
kmem_free(char *p, unsigned bytes)
{
    assert(bytes == NBPC && p);
    free(p);
}

#include "varcomp.h"

#define SIZE (VAR_BYTES - VC_START)
static char expected[SIZE], buf[SIZE];
static unsigned seed = 123;
static unsigned
next_value(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

static void
verify(void)
{
    unsigned i;
    assert(ip64_var_pages == 2 + (used_units + VC_PER_PAGE - 1) / VC_PER_PAGE);
    for (i = 0; i < used_units; ++i) assert(slot[owner[i]] == i);
    assert(vc_io(0, buf, SIZE, 1) == 0);
    assert(memcmp(buf, expected, SIZE) == 0);
}

int
main(void)
{
    unsigned i, j;
    verify();
    memset(expected, 'a', SIZE);
    assert(vc_io(0, expected, SIZE, 0) == 0);
    assert(used_units == VC_BLOCKS);
    verify();
    limit = ip64_var_pages + 1;
    memset(buf, 'b', SIZE);
    assert(vc_io(0, buf, SIZE, 0) == ENOMEM);
    verify();
    limit = VAR_BYTES / NBPC;
    for (i = 0; i < SIZE; ++i) expected[i] = next_value();
    assert(vc_io(0, expected, SIZE, 0) == 0);
    assert(ip64_var_pages == limit);
    verify();
    *vc_address(slot[0]) ^= 1;
    assert(vc_io(0, buf, 512, 1) == EIO);
    *vc_address(slot[0]) ^= 1;
    for (i = 0; i < 4000; ++i) {
        unsigned n = (1 + next_value() % 16) * 512;
        unsigned off = (next_value() % ((SIZE - n) / 512 + 1)) * 512;
        unsigned period = next_value() % 1024 + 1;
        for (j = 0; j < n; ++j)
            buf[j] = i % 5 == 0 ? 0 : j < period ? next_value() : buf[j-period];
        assert(vc_io(off, buf, n, 0) == 0);
        memcpy(expected + off, buf, n);
        if (i % 100 == 0) verify();
    }
    verify();
    memset(expected, 0, SIZE);
    assert(vc_io(0, expected, SIZE, 0) == 0);
    assert(ip64_var_pages == 2);
    verify();
    puts("PASS compressed /var, partial writes, compaction, checksum, ENOMEM and zero blocks");
    return 0;
}
