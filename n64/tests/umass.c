/* Only installed in the ares USB test image. Refuse to write anything
 * unless the entire test range matches the synthetic flash pattern. */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

#define RAW "/hw/rdisk/usb0"
#define BLOCK "/hw/disk/usb0"
#define START (273 * 512)
#define PAGE_START (1024 * 512)
#define CAPACITY (8192 * 512)
static unsigned char expected[3 * 512], actual[sizeof expected];
static unsigned char page[4096];
/* Cross the ReBSD transfer limit and end on the very last sector. */
static unsigned char tail[129 * 1024];

static unsigned char
pattern(unsigned p)
{
    return p * 37 + (p >> 8) + 13;
}

static int
verify_page(int fd, unsigned mask)
{
    int i;
    if (lseek(fd, PAGE_START, SEEK_SET) != PAGE_START ||
        read(fd, page, sizeof page) != sizeof page)
        return -1;
    for (i = 0; i < sizeof page; ++i)
        if (page[i] != (pattern(PAGE_START + i) ^ mask)) {
            errno = EIO;
            return -1;
        }
    return 0;
}

static int
verify(int fd)
{
    if (lseek(fd, START, SEEK_SET) != START ||
        read(fd, actual, sizeof actual) != sizeof actual)
        return -1;
    if (memcmp(actual, expected, sizeof actual)) {
        errno = EIO;
        return -1;
    }
    return 0;
}

#define CHECK(test) do { if (!(test)) { perror(#test); return 1; } } while (0)

int
main(int argc, char **argv)
{
    struct stat old, current;
    int fd, next, i, block;
    for (i = 0; i < sizeof expected; ++i) expected[i] = pattern(START + i);
    fd = open(RAW, O_RDWR);
    CHECK(fd >= 0 && !fstat(fd, &old) && S_ISCHR(old.st_mode));
    CHECK(!verify(fd));
    CHECK(read(fd, actual, 1) == -1 && errno == EINVAL);
    CHECK(lseek(fd, START + 1, SEEK_SET) == START + 1);
    CHECK(read(fd, actual, 512) == -1 && errno == EINVAL);
    CHECK(lseek(fd, CAPACITY, SEEK_SET) == CAPACITY);
    CHECK(!read(fd, actual, 512));
    CHECK(write(fd, actual, 512) == -1 && errno == ENOSPC);
    if (argc == 2 && !strcmp(argv[1], "fail")) {
        memset(actual, 0, sizeof actual);
        CHECK(lseek(fd, START, SEEK_SET) == START);
        CHECK(write(fd, actual, sizeof actual) == -1 && errno == EIO);
        CHECK(!verify(fd));
        puts("UMASS-EIO");
    }
    for (i = 0; i < sizeof expected; ++i) expected[i] ^= 0xa5;
    CHECK(lseek(fd, START, SEEK_SET) == START);
    CHECK(write(fd, expected, sizeof expected) == sizeof expected);
    CHECK(!verify(fd));

    /* A raw writer excludes the overlapping block cache. Keep a raw
     * reader open across disconnect to exercise stale descriptors. */
    CHECK(open(BLOCK, O_RDWR | O_SYNC) == -1 && errno == EBUSY);
    CHECK(!close(fd));
    block = open(BLOCK, O_RDWR | O_SYNC);
    CHECK(block >= 0 && !fstat(block, &current) && S_ISBLK(current.st_mode));
    CHECK(open(RAW, O_RDWR) == -1 && errno == EBUSY);
    CHECK(!verify_page(block, 0));
    for (i = 0; i < sizeof page; ++i) page[i] ^= 0x5a;
    CHECK(lseek(block, PAGE_START, SEEK_SET) == PAGE_START);
    CHECK(write(block, page, sizeof page) == sizeof page);
    CHECK(!close(block));

    fd = open(RAW, O_RDONLY);
    CHECK(fd >= 0 && !fstat(fd, &current) && old.st_rdev == current.st_rdev);
    puts("UMASS-REPLUG");
    fflush(stdout);
    for (i = 0; i < 5; ++i) {
        sleep(1);
        next = open(RAW, O_RDONLY);
        if (next < 0) continue;
        CHECK(!fstat(next, &current));
        if (old.st_rdev != current.st_rdev) break;
        close(next);
    }
    CHECK(i < 5);
    CHECK(lseek(fd, START, SEEK_SET) == START);
    CHECK(read(fd, actual, sizeof actual) == -1 && errno == ENXIO);
    close(fd);
    CHECK(!verify(next));
    CHECK(!verify_page(next, 0x5a));
    CHECK(lseek(next, CAPACITY - sizeof tail, SEEK_SET) == CAPACITY - sizeof tail);
    CHECK(read(next, tail, sizeof tail) == sizeof tail);
    for (i = 0; i < sizeof tail; ++i)
        CHECK(tail[i] == pattern(CAPACITY - sizeof tail + i));
    CHECK(!read(next, tail, 512));
    close(next);
    fd = open(BLOCK, O_RDONLY);
    CHECK(fd >= 0 && !fstat(fd, &current) && S_ISBLK(current.st_mode));
    CHECK(!verify(fd));
    close(fd);
    puts("UMASS-PASS raw and block I/O, replug, stale fd, split read to EOF");
    return 0;
}
