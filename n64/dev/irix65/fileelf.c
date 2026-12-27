/* Read-only big-endian section iterator for the IRIX file command.
 * Keep one section at a time. file needs only headers and section names. */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libelf.h>

struct Elf_Scn {
    union { Elf32_Shdr s32; Elf64_Shdr s64; } h;
    unsigned index;
    int wide;
};

struct Elf {
    union { Elf32_Ehdr e32; Elf64_Ehdr e64; } h;
    int fd;
    unsigned count;
    off64_t base;
    struct Elf_Scn scn;
    char name[128];
};

static int
readat(int fd, void *p, size_t n, Elf64_Xword off)
{
    return off <= 0x7fffffffffffffffULL - n &&
           pread64(fd, p, n, (off64_t)off) == n;
}

unsigned elf_version(unsigned ver)
{
    return ver == EV_CURRENT ? EV_CURRENT : EV_NONE;
}

int elf_end(Elf *e)
{
    free(e);
    return 0;
}

Elf *elf_begin(int fd, Elf_Cmd cmd, Elf *parent)
{
    Elf *e;
    if (cmd != ELF_C_READ || parent) return NULL;
    e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->fd = fd;
    if (!readat(fd, &e->h.e32, sizeof e->h.e32, 0) ||
        !IS_ELF(e->h.e32) || e->h.e32.e_ident[EI_DATA] != ELFDATA2MSB)
        goto fail;
    switch (e->h.e32.e_ident[EI_CLASS]) {
    case ELFCLASS32:
        if (e->h.e32.e_shentsize == sizeof(Elf32_Shdr))
            e->count = e->h.e32.e_shnum;
        e->base = e->h.e32.e_shoff;
        break;
    case ELFCLASS64:
        if (!readat(fd, &e->h.e64, sizeof e->h.e64, 0)) goto fail;
        if (e->h.e64.e_shentsize == sizeof(Elf64_Shdr))
            e->count = e->h.e64.e_shnum;
        e->base = e->h.e64.e_shoff;
        e->scn.wide = 1;
        break;
    default:
        goto fail;
    }
    if (e->base >= 0 && e->base < 0x7fffffff00000000LL) return e;
fail:
    free(e);
    return NULL;
}

Elf32_Ehdr *elf32_getehdr(Elf *e) { return e->scn.wide ? NULL : &e->h.e32; }
Elf64_Ehdr *elf64_getehdr(Elf *e) { return e->scn.wide ? &e->h.e64 : NULL; }
Elf32_Shdr *elf32_getshdr(Elf_Scn *s) { return s->wide ? NULL : &s->h.s32; }
Elf64_Shdr *elf64_getshdr(Elf_Scn *s) { return s->wide ? &s->h.s64 : NULL; }

static int section(Elf *e, unsigned index, Elf_Scn *s)
{
    unsigned n = e->scn.wide ? sizeof s->h.s64 : sizeof s->h.s32;
    if (index >= e->count || !readat(e->fd, &s->h, n, e->base + index*n))
        return 0;
    s->index = index;
    return 1;
}

Elf_Scn *elf_nextscn(Elf *e, Elf_Scn *s)
{
    return section(e, s ? s->index+1 : 1, &e->scn) ? &e->scn : NULL;
}

#ifdef _LIBELF_XTND_EXPANDED_DATA
typedef Elf64_Xword Offset;
#else
typedef size_t Offset;
#endif

char *elf_strptr(Elf *e, Offset index, Offset off)
{
    Elf_Scn s;
    Elf64_Xword pos, len;
    size_t n;
    if (index >= e->count || !section(e, index, &s)) return NULL;
    if (e->scn.wide) {
        pos = s.h.s64.sh_offset;
        len = s.h.s64.sh_size;
    } else {
        pos = s.h.s32.sh_offset;
        len = s.h.s32.sh_size;
    }
    if (off >= len || pos + off < pos) return NULL;
    n = len-off > sizeof e->name ? sizeof e->name : len-off;
    if (!readat(e->fd, e->name, n, pos+off) || !memchr(e->name, 0, n))
        return NULL;
    return e->name;
}
