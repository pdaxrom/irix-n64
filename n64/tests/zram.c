/* Compile inside the guest. Multiple passes through the same working set
 * exercise swap-in, modification and reuse of compressed slots. */
#include <stdio.h>
#include <stdlib.h>

#define PAGES 1152
#define WORDS (4096 / sizeof(unsigned))

static unsigned
pattern(unsigned p, unsigned w, unsigned pass)
{
    if ((p + pass) % 13 == 0) return 0;
    return (0xa7260001U * (p + 1)) ^ (pass * 0x631ba311U) ^
           ((w & 15) * 0x75391ab3U);
}

int
main(void)
{
    volatile unsigned *mem = malloc(PAGES * 4096);
    unsigned p, w, pass;
    if (!mem) { perror("malloc"); return 1; }
    for (pass = 0; pass < 3; ++pass) {
        for (p = 0; p < PAGES; ++p) {
            volatile unsigned *page = mem + p * WORDS;
            for (w = 0; w < WORDS; ++w) {
                if (pass && page[w] != pattern(p, w, pass - 1)) {
                    printf("zram mismatch pass %u page %u word %u\n", pass, p, w);
                    return 1;
                }
                if (pass < 2) page[w] = pattern(p, w, pass);
            }
        }
        printf("zram pass %u OK (%u pages)\n", pass, PAGES);
        fflush(stdout);
    }
    free((void *)mem);
    return 0;
}
