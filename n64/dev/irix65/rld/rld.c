/*
 * IP64 runtime linker for the big-endian IRIX o32 image.
 *
 * exec maps the executable and libc. libc's rld_bridge enters us with
 * the original stack intact. All DSOs in this image have disjoint SGI
 * preferred addresses. Reject displaced mappings instead of executing
 * code with stale absolute pointers. No heap, loader environment or
 * writable search paths are needed.
 */
#include <sys/types.h>
#include <elf.h>
#include <sys/elf.h>
#include <sys/auxv.h>
#include <msym.h>
#include <rld_interface.h>

typedef Elf32_Word Word;
typedef Elf32_Sym Sym;
typedef Elf32_Dyn Dyn;
typedef Elf32_Phdr Phdr;
typedef Elf32_Ehdr Ehdr;

extern Word __elfmap(char *, int, int);
extern void rld_call(Word);
extern void rld_write(int, const char *, Word);
extern void rld_exit(int);

#define MAX_OBJECTS 16
#define NAME_SIZE 64
typedef struct {
    const char *name;
    const Dyn *dyn;
    const char *strings;
    const Sym *symbols;
    const Elf32_Msym *msym;
    const Word *hash;
    const Elf32_Rel *rel;
    Word *got;
    Word nlocal, first, count, nrel, strsize, flags;
    Word data, limit, init, fini;
} Object;

static Object objects[MAX_OBJECTS];
static Word used, libc_base;
static const char *dl_error;

static void
message(const char *s)
{
    Word n = 0;
    while (s[n]) n++;
    rld_write(2, s, n);
}

static void
fail(const char *reason, const char *name)
{
    message("IP64 rld: ");
    message(reason);
    message(": ");
    message(name);
    message("\n");
    rld_exit(127);
}

static int
same(const char *a, const char *b)
{
    while (*a == *b) {
        if (!*a) return 1;
        a++;
        b++;
    }
    return 0;
}

static Word
elf_hash(const char *name)
{
    Word h = 0, hi;
    while (*name) {
        h = (h << 4) + (unsigned char)*name++;
        hi = h & 0xf0000000;
        h ^= hi >> 24;
        h &= ~hi;
    }
    return h;
}

static const char *
string_at(const Object *o, Word off)
{
    if (off >= o->strsize) fail("bad string offset", o->name);
    return o->strings + off;
}

static const Sym *
lookup(const Object *o, const char *name, Word h)
{
    const Word *bucket = o->hash + 2, *chain = bucket + o->hash[0];
    Word i, left = o->count;
    for (i = bucket[h % o->hash[0]]; i; i = chain[i]) {
        const Sym *s;
        if (i >= o->count || !left--) fail("bad hash chain", o->name);
        s = o->symbols + i;
        if (o->msym && o->msym[i].ms_hash_value && o->msym[i].ms_hash_value != h)
            continue;
        if (s->st_shndx != SHN_UNDEF && s->st_shndx != SHN_COMMON &&
            ELF32_ST_BIND(s->st_info) != STB_LOCAL &&
            (s->st_other & 3) != STO_HIDDEN && (s->st_other & 3) != STO_INTERNAL &&
            same(string_at(o, s->st_name), name)) return s;
    }
    return 0;
}

/* No runtime loading in this profile. Report failed libdl requests to
 * callers that probe for optional modules. libc also calls us at fork
 * and exit. Single-threaded processes need no loader lock. */
static Word
interface(Word op, Word arg)
{
    Word i;
    if (op == _SHUT_DOWN) {
        for (i = 0; i < used; i++) {
            Word f = objects[i].fini;
            objects[i].fini = 0;
            if (f) rld_call(f);
        }
    } else if (op == _RLD_LIBDL_INTERFACE) {
        if (arg == _LIBDL_RLD_DLERROR) {
            const char *s = dl_error;
            dl_error = 0;
            return (Word)s;
        }
        dl_error = "IP64 rld: runtime loading unavailable";
        if (arg == _LIBDL_RLD_DLCLOSE) return (Word)-1;
    }
    return 0;
}

static void
unbound(void)
{
    fail("unresolved optional function", objects[0].name);
}

static Word
resolve(const Object *o, const Sym *s)
{
    const char *name;
    Word h, i;
    /* For SHN_COMMON st_value is alignment. The definition is in a DSO
     * (e.g. errno in cfe and the stdio buffers in uld). */
    int defined = s->st_shndx != SHN_UNDEF && s->st_shndx != SHN_COMMON;
    if (defined && (o == objects || (s->st_other & 3) ||
                    ELF32_ST_TYPE(s->st_info) == STT_SECTION))
        return s->st_value;
    name = string_at(o, s->st_name);
    /* SGI o32 files cache the ELF hash in .msym. GNU ld omits it. */
    h = o->msym ? o->msym[s - o->symbols].ms_hash_value : 0;
    if (!h) h = elf_hash(name);
    for (i = 0; i < used; i++) {
        const Sym *def;
        if (o == objects + i) {
            if (defined) return s->st_value;
            continue;
        }
        def = lookup(objects + i, name, h);
        if (def) return def->st_value;
    }
    if (same(name, "_rld_new_interface")) return (Word)interface;
    if (ELF32_ST_BIND(s->st_info) == STB_WEAK) return 0;
    /* SGI libraries can contain lazy references to optional backends
     * (e.g. libdisk SCSI commands). Do not leave stale quickstart PCs. */
    if (ELF32_ST_TYPE(s->st_info) == STT_FUNC && same(o->name, "libdisk.so"))
        return (Word)unbound;
    fail("undefined symbol", name);
    return 0;
}

static void
relocate(const Object *o)
{
    Word i;
    /* Quickstart REL32 addends already include the recorded binding.
     * Apply the difference before replacing the global GOT slots.
     * Local addresses need no adjustment at the preferred base. */
    for (i = 0; i < o->nrel; i++) {
        const Elf32_Rel *r = o->rel + i;
        Word index = ELF32_R_SYM(r->r_info);
        Word type = ELF32_R_TYPE(r->r_info);
        Word *where = (Word *)r->r_offset;
        Word old, value;
        if (type == R_MIPS_NONE) continue;
        if (type != R_MIPS_REL32 || index >= o->count ||
            r->r_offset < o->data || r->r_offset > o->limit - 4 ||
            (r->r_offset & 3)) fail("unsupported relocation", o->name);
        if (index < o->first) continue;
        value = resolve(o, o->symbols + index);
        old = (o->flags & RHF_QUICKSTART) ? o->got[o->nlocal + index - o->first] : 0;
        /* Even without QUICKSTART, uld binds the executable's own
         * SGI text/data definitions at link time. In particular the
         * C++ constructor list already contains absolute addresses. */
        if (o == objects && (o->flags & RHF_SGI_ONLY) &&
            (o->symbols[index].st_shndx == SHN_MIPS_TEXT ||
             o->symbols[index].st_shndx == SHN_MIPS_DATA))
            old = o->symbols[index].st_value;
        if (value != old) *where += value - old;
    }
    for (i = o->first; i < o->count; i++) {
        Word *slot = o->got + o->nlocal + i - o->first;
        Word value = resolve(o, o->symbols + i);
        if (*slot != value) *slot = value;
    }
}

static void
record(const char *name, const Phdr *ph, Word n, Word mapped)
{
    Object *o;
    const Dyn *d;
    Word i, base = 0, preferred = 0, size = 0;
    if (used == MAX_OBJECTS || n > 16) fail("too many objects or segments", name);
    o = objects + used++;
    o->name = name;
    for (i = 0; i < n; i++, ph++) {
        if (ph->p_type == PT_DYNAMIC) {
            o->dyn = (const Dyn *)ph->p_vaddr;
            size = ph->p_filesz / sizeof(Dyn);
        }
        if (ph->p_type != PT_LOAD) continue;
        if (!ph->p_offset) base = ph->p_vaddr;
        if (ph->p_flags & PF_W) {
            o->data = ph->p_vaddr;
            o->limit = o->data + ph->p_memsz;
        }
    }
    if (mapped && mapped != base) fail("displaced mapping", name);
    if (!base || !o->dyn || !size || o->limit <= o->data)
        fail("bad load segments", name);
    for (i = 0, d = o->dyn; i < size && d->d_tag; i++, d++) {
        Word v = d->d_un.d_val;
        switch (d->d_tag) {
        case DT_STRTAB: o->strings = (const char *)v; break;
        case DT_STRSZ: o->strsize = v; break;
        case DT_SYMTAB: o->symbols = (const Sym *)v; break;
        case DT_HASH: o->hash = (const Word *)v; break;
        case DT_PLTGOT: o->got = (Word *)v; break;
        case DT_REL: o->rel = (const Elf32_Rel *)v; break;
        case DT_RELSZ: o->nrel = v / sizeof(Elf32_Rel); break;
        case DT_INIT: o->init = v; break;
        case DT_FINI: o->fini = v; break;
        case DT_MIPS_BASE_ADDRESS: preferred = v; break;
        case DT_MIPS_MSYM: o->msym = (const Elf32_Msym *)v; break;
        case DT_MIPS_LOCAL_GOTNO: o->nlocal = v; break;
        case DT_MIPS_GOTSYM: o->first = v; break;
        case DT_MIPS_SYMTABNO: o->count = v; break;
        case DT_MIPS_FLAGS: o->flags = v; break;
        }
    }
    if (i == size || preferred != base || !o->strings || !o->symbols ||
        !o->hash || !o->hash[0] || o->first > o->count ||
        (o->nrel && !o->rel) || (Word)o->got < o->data ||
        (Word)o->got > o->limit || o->nlocal > (o->limit - (Word)o->got)/4 ||
        o->count - o->first > (o->limit - (Word)o->got)/4 - o->nlocal)
        fail("bad dynamic table", name);
}

/* All dependencies are sonames in the system library directories.
 * Never use environment-controlled paths, even for unprivileged exec. */
static void
need(const char *name)
{
    char path[NAME_SIZE] = "/usr/lib/";
    Word i, addr;
    Ehdr *e;
    for (i = 1; i < used; i++)
        if (same(objects[i].name, name)) return;
    for (i = 0; name[i]; i++) {
        if (name[i] == '/' || i >= sizeof path - 10) fail("bad soname", name);
        path[9+i] = name[i];
    }
    path[9+i] = 0;
    if (same(name, "libc.so.1")) addr = libc_base;
    else {
        addr = __elfmap(path + 4, 0, 0);
        if (addr == (Word)-1) addr = __elfmap(path, 0, 0);
    }
    if (!addr || addr == (Word)-1) fail("cannot map", name);
    e = (Ehdr *)addr;
    if (e->e_type != ET_DYN || (e->e_flags & EF_MIPS_ABI2) ||
        e->e_phentsize != sizeof(Phdr) || e->e_phoff > 512)
        fail("expected fixed o32 DSO", name);
    record(name, (const Phdr *)(addr + e->e_phoff), e->e_phnum, addr);
}

static void
set_word(const Object *o, const char *name, Word value)
{
    const Sym *s = lookup(o, name, elf_hash(name));
    if (s && s->st_value >= o->data && s->st_value <= o->limit - 4)
        *(Word *)s->st_value = value;
}

Word
rld_main(const char *program, char **envp, const auxv_t *aux, Word *stack)
{
    Word i, n = 0, entry = 0;
    const Phdr *ph = 0;
    for (; aux->a_type; aux++) {
        Word v = aux->a_un.a_val;
        switch (aux->a_type) {
        case AT_PHDR: ph = (const Phdr *)v; break;
        case AT_PHNUM: n = v; break;
        case AT_ENTRY: entry = v; break;
        case AT_BASE: libc_base = v; break;
        }
    }
    if (!ph || !entry || !libc_base) fail("missing auxv", program);
    record(program, ph, n, 0);
    for (i = 0; i < used; i++) {
        const Dyn *d;
        for (d = objects[i].dyn; d->d_tag; d++)
            if (d->d_tag == DT_NEEDED)
                need(string_at(objects + i, d->d_un.d_val));
    }
    for (i = 0; i < used; i++) {
        relocate(objects + i);
        if (same(objects[i].name, "libc.so.1"))
            set_word(objects + i, "_environ", (Word)envp);
    }
    set_word(objects, "__Argc", stack[0]);
    set_word(objects, "__Argv", (Word)(stack + 1));
    /* SGI C++ executables also have a DT_INIT constructor runner,
     * separate from the __istart called by crt1. */
    for (i = used; i > 0; i--)
        if (objects[i-1].init) rld_call(objects[i-1].init);
    return entry;
}
