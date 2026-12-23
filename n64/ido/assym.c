/* Decode the linked big-endian addrs[] table without running target code. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

int main(void)
{
    unsigned char data[65536];
    size_t size = fread(data, 1, sizeof data, stdin);
    if (size == sizeof data || ferror(stdin)) return 1;
    for (size_t i = 0; i + 12 <= size; i += 12) {
        uint32_t offset = word(data + i), value = word(data + i + 4);
        uint32_t format = word(data + i + 8);
        if (offset >= size || !memchr(data + offset, 0, size - offset)) break;
        const char *name = (const char *)data + offset;
        if (format == UINT32_MAX)
            return i == 0 || strcmp(name, "DONTCARE") != 0 || fflush(stdout);
        if (format == 16) printf("#define %s 0x%x\n", name, value);
        else if (format == 10) printf("#define %s %d\n", name, (int32_t)value);
        else if (!format) printf("#define %s\n", name);
        else break;
    }
    fputs("Invalid or truncated IP64 genassym data\n", stderr);
    return 1;
}
