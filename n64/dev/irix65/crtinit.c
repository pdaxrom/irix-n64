/* IDO 7.1 as1 puts __istart in .init in ELF, but labels the same
 * procedure scText in ECOFF. old_ld -r uses the latter to relocate it.
 * Correct the storage class in the single-procedure crt1tinit.o only. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned short half(const unsigned char *p)
{
    return p[0] << 8 | p[1];
}

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)half(p) << 16 | half(p + 2);
}

int main(void)
{
    unsigned char data[65536];
    size_t n = fread(data, 1, sizeof data, stdin);
    if (n < 96 || n == sizeof data || ferror(stdin) ||
        memcmp(data, "\177ELF\1\2", 6) || half(data + 18) != 8 ||
        half(data + 46) != 40) goto bad;

    uint32_t sh = word(data + 32);
    for (unsigned i = 0; i < half(data + 48); i++, sh += 40) {
        if (sh > n - 40) goto bad;
        if (word(data + sh + 4) != 0x70000005) continue; /* SHT_MIPS_DEBUG */
        uint32_t hdr = word(data + sh + 16);
        if (hdr > n - 96 || word(data + hdr + 88) != 1) goto bad;
        uint32_t names = word(data + hdr + 68);
        uint32_t ext = word(data + hdr + 92);
        if (ext > n - 16 || names > n - sizeof "__istart" ||
            word(data + ext + 4) != 0 ||
            memcmp(data + names, "__istart", sizeof "__istart")) goto bad;

        /* EXTR.asym has a six-bit type followed by a five-bit class. */
        unsigned char *sym = data + ext + 12;
        unsigned sc = (half(sym) >> 5) & 31;
        if (sc != 1 && sc != 22) goto bad;
        sym[0] = (sym[0] & 0xfc) | (22 >> 3);
        sym[1] = (sym[1] & 0x1f) | ((22 & 7) << 5);
        return fwrite(data, 1, n, stdout) != n || fflush(stdout);
    }
bad:
    fputs("Unexpected IDO crt1tinit.o symbol table\n", stderr);
    return 1;
}
