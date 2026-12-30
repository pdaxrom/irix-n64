/* Host regression test for the kernel's compressed /var and swap stores. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define NBPC 4096
#define VAR_BYTES (IP64_VAR_KB * 1024)
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define KM_NOSLEEP 1
static char *pages[VAR_BYTES / NBPC];
static unsigned allocated, limit = VAR_BYTES / NBPC, live;

static char *
kmem_alloc(unsigned bytes, int flags)
{
    assert(bytes == NBPC && flags == KM_NOSLEEP);
    if (live == limit) return NULL;
    ++live;
    return malloc(bytes);
}

static void
kmem_free(char *p, unsigned bytes)
{
    assert(bytes == NBPC && p);
    assert(live);
    --live;
    free(p);
}

#include "varcomp.h"

#define SIZE (VAR_BYTES - NBPC)
VC_STORE(varstore, SIZE, SIZE / NBPC, pages, &allocated);

#define IP64_ZRAM_KB 64
#define IP64_ZRAM_LIMIT_KB 16
static int splhi(void) { return 0; }
static void splx(int s) { assert(s == 0); }
static void flush_cache(void) {}
#include "zram.h"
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
    assert(allocated == (varstore.used_units + VC_PER_PAGE - 1) / VC_PER_PAGE);
    for (i = 0; i < varstore.used_units; ++i) assert(varstore.slot[varstore.owner[i]] == i);
    assert(vc_io(&varstore, 0, buf, SIZE, 1) == 0);
    assert(memcmp(buf, expected, SIZE) == 0);
}

static void
test_swap(void)
{
    static char original[Z_SLOTS][NBPC], page[NBPC];
    unsigned i, j, baseline = live;
    /* A zero page occupies a handle but needs no payload. */
    assert(ip64_zio(0, page, 1) == EIO);
    assert(ip64_zio(Z_SLOTS, page, 0) == EIO);
    assert(!ip64_zreserve(Z_SLOTS));
    assert(ip64_zreserve(0) && !ip64_zreserve(0));
    assert(ip64_zreserve(1) && zstore.pending == 2);
    ip64_zdiscard(1, 1);
    assert(zstore.pending == 1 && live == baseline + 1);
    limit = live;
    assert(ip64_zio(0, page, 0) == 0);
    limit = VAR_BYTES / NBPC;
    assert(ip64_zstats.slots == 1 && !ip64_zstats.pages);
    memset(page, 'x', NBPC);
    assert(ip64_zio(0, page, 1) == 0 && !memcmp(page, original[0], NBPC));
    ip64_zdiscard(0, 1);
    for (i = 0; i <= Z_LIMIT; ++i)
        for (j = 0; j < NBPC; ++j) original[i][j] = next_value();
    for (i = 0; i < Z_LIMIT; ++i) {
        assert(ip64_zreserve(i));
        assert(ip64_zio(i, original[i], 0) == 0);
    }
    assert(!ip64_zreserve(Z_LIMIT) && ip64_zstats.full == 1);
    assert(ip64_zio(Z_LIMIT, original[Z_LIMIT], 0) == EIO);
    assert(ip64_zstats.pages == Z_LIMIT);
    ip64_zdiscard(1, 1);
    assert(ip64_zio(1, page, 1) == EIO);
    limit = live;
    assert(!ip64_zreserve(1) && ip64_zstats.deferred == 1);
    assert(!zstore.pending && zstate[1] == Z_EMPTY);
    limit = VAR_BYTES / NBPC;
    assert(ip64_zreserve(1));
    limit = live;
    assert(ip64_zio(1, original[1], 0) == 0);
    limit = VAR_BYTES / NBPC;
    for (i = 0; i < Z_LIMIT; ++i) {
        assert(ip64_zio(i, page, 1) == 0);
        assert(!memcmp(page, original[i], NBPC));
    }
    *vc_address(&zstore, zstore.slot[0]) ^= 1;
    assert(ip64_zio(0, page, 1) == EIO);
    ip64_zdiscard(0, Z_SLOTS);
    for (i = 0; i < 12; ++i) {
        memset(original[i], i + 1, NBPC);
        assert(ip64_zreserve(i));
        assert(ip64_zio(i, original[i], 0) == 0);
    }
    assert(ip64_zstats.pages == 3);
    for (i = 0; i < 12; i += 2) ip64_zdiscard(i, 1);
    assert(ip64_zstats.pages == 2);
    for (i = 1; i < 12; i += 2) {
        assert(ip64_zio(i, page, 1) == 0);
        assert(!memcmp(page, original[i], NBPC));
    }
    ip64_zdiscard(0, Z_SLOTS);
    assert(ip64_zstats.slots == 0 && live == baseline);
    assert(ip64_zstats.frees == ip64_zstats.writes);
    puts("PASS compressed swap zero pages, slot reuse, capacity, ENOMEM, checksum and discard");
}

int
main(void)
{
    unsigned i, j;
    verify();
    memset(expected, 'a', SIZE);
    assert(vc_io(&varstore, 0, expected, SIZE, 0) == 0);
    assert(varstore.used_units == SIZE / RAMCOMP_BLOCK_BYTES);
    verify();
    test_swap();
    verify();
    limit = allocated + 1;
    memset(buf, 'b', SIZE);
    assert(vc_io(&varstore, 0, buf, SIZE, 0) == ENOMEM);
    verify();
    limit = SIZE / NBPC;
    for (i = 0; i < SIZE; ++i) expected[i] = next_value();
    assert(vc_io(&varstore, 0, expected, SIZE, 0) == 0);
    assert(allocated == limit);
    verify();
    *vc_address(&varstore, varstore.slot[0]) ^= 1;
    assert(vc_io(&varstore, 0, buf, 512, 1) == EIO);
    *vc_address(&varstore, varstore.slot[0]) ^= 1;
    for (i = 0; i < 4000; ++i) {
        unsigned n = (1 + next_value() % 16) * 512;
        unsigned off = (next_value() % ((SIZE - n) / 512 + 1)) * 512;
        unsigned period = next_value() % 1024 + 1;
        for (j = 0; j < n; ++j)
            buf[j] = i % 5 == 0 ? 0 : j < period ? (char)next_value() : buf[j-period];
        assert(vc_io(&varstore, off, buf, n, 0) == 0);
        memcpy(expected + off, buf, n);
        if (i % 100 == 0) verify();
    }
    verify();
    memset(expected, 0, SIZE);
    assert(vc_io(&varstore, 0, expected, SIZE, 0) == 0);
    assert(allocated == 0 && !live);
    verify();
    puts("PASS compressed /var, partial writes, compaction, checksum, ENOMEM and zero blocks");
    return 0;
}
