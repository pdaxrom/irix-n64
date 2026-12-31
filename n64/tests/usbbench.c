/* Sequential I/O on the IP64 USB root. See n64/ip64/usb-storage.md. */
#include <sys/time.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BLOCK 32768
#define ALIGN 16384
#define PREFIX "/hw/disk/usb0p"
static char buf[2 * BLOCK + ALIGN];

static void
fail(const char *op)
{
    perror(op);
    exit(1);
}

static unsigned
usec(void)
{
    struct timeval t;
    if (gettimeofday(&t, 0) < 0) fail("gettimeofday");
    return (unsigned)t.tv_sec * 1000000U + t.tv_usec;
}

static int
number(char *arg, int limit)
{
    char *end;
    long value = strtol(arg, &end, 10);
    return *end || value < 1 || value > limit ? 0 : (int)value;
}

static void
transfer(int fd, void *data, int writing, int pass, int block)
{
    int n = writing ? write(fd, data, BLOCK) : read(fd, data, BLOCK);
    if (n != BLOCK) {
        if (n < 0) perror(writing ? "write" : "read");
        else fprintf(stderr, "Short %s: %d bytes\n", writing ? "write" : "read", n);
        fprintf(stderr, "Pass %d block %d offset %d bytes\n", pass, block, block * BLOCK);
        exit(1);
    }
}

int
main(int argc, char **argv)
{
    unsigned *a = (unsigned *)(((unsigned long)buf + ALIGN - 1) & ~(ALIGN - 1UL));
    unsigned *b = a + BLOCK / sizeof(*a);
    unsigned seed = 17, start, written, elapsed;
    unsigned tick, reading, checking;
    int i, j, pass, fd, mib, passes, direct, raw;
    struct dioattr d;
    char name[64], root[256];

    if (argc != 4 || (strcmp(argv[1], "file") && strcmp(argv[1], "direct") &&
        strcmp(argv[1], "raw")) || !(mib = number(argv[2], 16)) ||
        !(passes = number(argv[3], 5))) {
        fprintf(stderr, "usage: usbbench file|direct|raw MiB(1-16) passes(1-5)\n");
        return 2;
    }
    if (sgikopt("root", root, sizeof(root)) < 0) fail("sgikopt");
    if (strncmp(root, PREFIX, sizeof(PREFIX) - 1) ||
        !number(root + sizeof(PREFIX) - 1, 16)) {
        fprintf(stderr, "Boot from a USB partition first\n");
        return 2;
    }
    raw = !strcmp(argv[1], "raw");
    direct = !strcmp(argv[1], "direct");
    setbuf(stdout, 0);
    memset(b, 0, BLOCK);
    printf("%s %s %d MiB x %d block %d\n", root, argv[1], mib, passes, BLOCK);
    if (raw) {
        sprintf(name, "/hw/rdisk/usb0p%d", atoi(root + sizeof(PREFIX) - 1));
        fd = open(name, O_RDONLY);
        if (fd < 0) fail(name);
    } else {
        sprintf(name, "/root/.usbbench.%d", getpid());
        fd = open(name, O_CREAT | O_EXCL | O_RDWR | (direct ? O_DIRECT : 0), 0600);
        if (fd < 0) fail(name);
        if (unlink(name) < 0) fail("unlink");
        if (direct) {
            if (fcntl(fd, F_DIOINFO, &d) < 0) fail("F_DIOINFO");
            if (d.d_mem > ALIGN || d.d_miniosz > BLOCK || d.d_maxiosz < BLOCK) {
                fprintf(stderr, "Unsupported direct I/O alignment or block size\n");
                return 2;
            }
        }
    }
    for (pass = 1; pass <= passes; pass++) {
        if (!raw) {
            for (j = 0; j < BLOCK / sizeof(*a); j++)
                a[j] = seed = seed * 1664525 + 1013904223;
            if (lseek(fd, 0, SEEK_SET) != 0) fail("seek");
            printf("W%d ", pass);
            start = usec();
            for (i = 0; i < mib * 32; i++) {
                a[0] = i;
                transfer(fd, a, 1, pass, i);
                if ((i & 31) == 31) putchar('.');
            }
            written = (usec() - start) / 1000;
            if (fsync(fd) < 0) fail("fsync");
            elapsed = (usec() - start) / 1000;
            printf(" total %u ms (fsync %u ms)", elapsed, elapsed - written);
            if (elapsed) printf(" %u KiB/s", mib * 1024000U / elapsed);
            putchar('\n');
        }
        if (lseek(fd, 0, SEEK_SET) != 0) fail("seek");
        reading = checking = 0;
        printf("R%d ", pass);
        start = usec();
        for (i = 0; i < mib * 32; i++) {
            tick = usec();
            transfer(fd, b, 0, pass, i);
            reading += usec() - tick;
            if (!raw) {
                tick = usec();
                a[0] = i;
                if (memcmp(a, b, BLOCK)) {
                    fprintf(stderr, "Mismatch at block %d\n", i);
                    return 3;
                }
                checking += usec() - tick;
            }
            if ((i & 31) == 31) putchar('.');
        }
        elapsed = (usec() - start) / 1000;
        printf(" %s %u ms", raw ? "raw" : "verified", elapsed);
        if (elapsed) printf(" %u KiB/s", mib * 1024000U / elapsed);
        /* The raw pass has no memcmp. Keep the verified rate and report
         * time inside read(2) separately for comparisons across modes. */
        reading /= 1000;
        printf(" (read %u ms", reading);
        if (reading) printf(" %u KiB/s", mib * 1024000U / reading);
        if (!raw) printf(", check %u ms", checking / 1000);
        puts(")");
    }
    if (close(fd) < 0) fail("close");
    return 0;
}
