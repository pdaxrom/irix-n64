/* Mark one installed branch in the original SGI distribution descriptor. */
#include "product.h"

static unsigned char data[MAX_DESCRIPTOR];
static char **wanted;
static Product selected;

static void select_part(const Product *p)
{
    if ((*p->product.flags | *p->image.flags | *p->subsystem.flags) & INSTALLED)
        bad_product();
    if (strcmp(p->product.name, wanted[0]) || strcmp(p->image.name, wanted[1]) ||
        strcmp(p->subsystem.name, wanted[2])) return;
    if (selected.date) bad_product();
    selected = *p;
}

int main(int argc, char **argv)
{
    char *end;
    if (argc != 5) {
        fprintf(stderr, "usage: product product image subsystem epoch\n");
        return 1;
    }
    unsigned long epoch = strtoul(argv[4], &end, 10);
    if (end == argv[4] || *end || epoch > 0x7fffffff ||
        strspn(argv[4], "0123456789") != strlen(argv[4])) bad_product();
    size_t size = fread(data, 1, sizeof data, stdin);
    if (ferror(stdin) || !feof(stdin)) bad_product();
    wanted = argv + 1;
    parse_product(data, size, select_part);
    if (!selected.date) bad_product();
    *selected.product.flags |= INSTALLED;
    *selected.image.flags |= INSTALLED;
    *selected.subsystem.flags |= INSTALLED;
    for (int k = 0; k < 4; ++k)
        selected.date[k] = (unsigned char)(epoch >> (24 - 8 * k));
    return fwrite(data, 1, size, stdout) != size || fflush(stdout);
}
