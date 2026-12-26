/* IP64 o32 NIFF tools. Layouts follow Kit 5.2 niffapi/nis{,2}.h,
 * the nifftools manual and nvfview/src/viewerinfo.{c,h}. Work in
 * bounded space even when the model is larger than available RAM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>

typedef unsigned int Word;
static const char *tool;
static char *temporary;
static unsigned line;

static void die(const char *why)
{
    if (line) fprintf(stderr, "%s: line %u: %s\n", tool, line, why);
    else fprintf(stderr, "%s: %s\n", tool, why);
    exit(1);
}

static void cleanup(void)
{
    if (temporary) unlink(temporary);
}

static const char *leaf(const char *path)
{
    const char *p = strrchr(path, '/');
    return p ? p + 1 : path;
}

static FILE *input(const char *name)
{
    FILE *fp = fopen(name, "rb");
    if (!fp) { perror(name); exit(1); }
    return fp;
}

static Word length(FILE *fp)
{
    long size = 0;
    if (fseek(fp, 0, SEEK_END) || (size = ftell(fp)) < 0 || size > INT_MAX ||
        fseek(fp, 0, SEEK_SET)) die("invalid file size");
    return (Word)size;
}

static Word readword(FILE *fp)
{
    unsigned char b[4];
    if (fread(b, 1, 4, fp) != 4) die("truncated input");
    return ((Word)b[0] << 24) | ((Word)b[1] << 16) | (b[2] << 8) | b[3];
}

static void putword(FILE *fp, Word n)
{
    putc(n >> 24, fp);
    putc(n >> 16, fp);
    putc(n >> 8, fp);
    putc(n, fp);
}

/* Size slots in the header do not follow the order on disk, in
 * particular for TriList and the optional NIFF 2.0 ClusterList. */
static const struct { unsigned char tag, slot; } lists[] = {
    {1,4}, {16,5}, {14,6}, {15,7}, {2,8}, {3,9}, {4,10}, {8,14},
    {5,11}, {6,12}, {7,13}, {9,15}, {10,16}, {11,17}, {18,18},
    {12,19}, {13,20}, {19,21}, {17,22}, {32,25}, {33,26}, {34,27},
    {40,28}, {35,29}, {36,30}, {37,31}, {38,32}, {39,33}
};

static void entries(FILE *fp, Word base, Word tag, Word header, Word size)
{
    Word count, n, first, kind, pos, bytes, item, i;
    int dual = tag == 5 || tag == 6;
    if (tag == 1) return; /* Scene describes links, not an array of objects. */
    first = count = readword(fp);
    if (count > header / 4) die("invalid list count");
    if (dual) {
        n = readword(fp);
        if (n > header / 4) die("invalid vector count");
        count += n;
    }
    pos = dual ? 28 : 24;
    if (header < pos || count > (header - pos) / 4) die("short list header");
    item = header;
    for (i = 0; i < count; i++, pos += 4) {
        if (fseek(fp, base + pos, SEEK_SET)) die("missing size table");
        bytes = readword(fp);
        if (bytes < 12 || bytes > size - item || (bytes & 3))
            die("invalid record length");
        if (fseek(fp, base + item, SEEK_SET)) die("missing record");
        kind = tag == 13 ? 0x1000 : i < first ? 0x100 : 0x200;
        if (readword(fp) != ((tag << 16) | kind)) die("wrong record tag");
        readword(fp); /* index */
        n = readword(fp);
        if (n < 12 || n > bytes) die("invalid record header");
        item += bytes;
    }
    if (item != size) die("record sizes disagree with list size");
}

static void check(FILE *fp)
{
    Word h[34], total = length(fp), off, i, tag, size, header;
    for (i = 0; i < 4; i++) h[i] = readword(fp);
    off = h[3];
    if (h[1] != total || h[2] || off > total ||
        !(((h[0] & 65535) == 0x100 && off == 100) ||
          ((h[0] & 65535) == 0x200 && off == 136)))
        die("invalid NIFF 1.x/2.x file header");
    for (; i < off / 4; i++) h[i] = readword(fp);
    if (100 + h[23] != off || h[24]) die("unsupported header extension");
    for (i = 0; i < sizeof lists / sizeof lists[0]; i++) {
        if (lists[i].slot >= h[3] / 4) continue;
        tag = lists[i].tag;
        size = h[lists[i].slot];
        if (!size) continue;
        if (size < 12 || size > total - off || (size & 3) ||
            fseek(fp, off, SEEK_SET)) die("invalid list size");
        if (readword(fp) != tag << 16) die("wrong list tag");
        header = readword(fp);
        if (readword(fp) != size || header < 12 || header > size || (header & 3))
            die("inconsistent list header");
        entries(fp, off, tag, header, size);
        off += size;
    }
    if (off != total) die("unexpected trailing data");
}

/* nb2nt prints labels, comments and whitespace-separated numbers.
 * Name strings and image bytes use a different encoding from words. */
static Word integer(const char *s)
{
    char *end;
    unsigned long v;
    int neg = *s == '-';
    if (neg) s++;
    errno = 0;
    v = strtoul(s, &end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10);
    if (errno || s == end || *end || v > 0xffffffffUL) die("bad integer");
    return neg ? 0u - (Word)v : (Word)v;
}

static void name_record(FILE *out, char *s, long base, Word tag)
{
    char *p = strchr(s, ')');
    Word len, index, size;
    long pos = ftell(out);
    if (!p) die("bad name index");
    *p++ = 0;
    index = integer(s + 5);
    p += strspn(p, " \t");
    len = strlen(p);
    /* Different exporters include or omit a trailing NUL for names
     * whose length is already divisible by four. Follow the size table. */
    if (base < 0 || pos - base < 28 || index >= (Word)(pos - base - 24) / 4 ||
        fseek(out, base + 24 + index * 4, SEEK_SET)) die("bad name offset");
    size = readword(out);
    if (size < 16 + len || size > 20 + len || (size & 3) ||
        fseek(out, pos, SEEK_SET)) die("bad name size");
    putword(out, tag);
    putword(out, index);
    putword(out, 16);
    putword(out, size);
    fwrite(p, 1, len, out);
    while (len++ < size - 16) putc(0, out);
}

static void convert(FILE *in, FILE *out)
{
    char buf[4096], section[80] = "", *s, *p, *end;
    int bytes = 0;
    long base = 0;
    while (fgets(buf, sizeof buf, in)) {
        line++;
        if (!strchr(buf, '\n') && !feof(in)) die("line too long");
        buf[strcspn(buf, ";\r\n")] = 0;
        s = buf + strspn(buf, " \t");
        if (*s == '<') {
            p = strchr(s, '>');
            if (!p) die("invalid section");
            *p = 0;
            if (s[1] == '/') {
                if (strcmp(section, s + 2)) die("unmatched section");
                *section = 0;
            } else {
                if (*section || strlen(s + 1) >= sizeof section) die("invalid section");
                strcpy(section, s + 1);
                base = ftell(out);
            }
            bytes = 0;
            continue;
        }
        if (!*section || !*s) continue;
        if (!strcmp(section, "NameList") && !strncmp(s, "Name(", 5)) {
            name_record(out, s, base, 0x110100);
            continue;
        }
        if (!strcmp(section, "ExternalNameList") && !strncmp(s, "ExternalName(", 13)) {
            name_record(out, s + 8, base, 0x270100);
            continue;
        }
        for (p = strtok(s, " \t"); p; p = strtok(NULL, " \t")) {
            if (*p != '-' && (*p < '0' || *p > '9')) {
                bytes = !strcmp(p, "TexImgData") || !strcmp(p, "CiImgData") ||
                        !strcmp(p, "ColorPaletteData");
            } else if (bytes) {
                Word v = integer(p);
                if (v > 255) die("bad image byte");
                putc(v, out);
            } else if (strchr(p, '.')) {
                float f = (float)strtod(p, &end);
                Word v;
                if (*end) die("bad float");
                memcpy(&v, &f, sizeof v);
                putword(out, v);
            } else putword(out, integer(p));
        }
        if (ferror(out)) die("write error");
    }
    if (ferror(in) || *section) die("incomplete text input");
    line = 0;
    check(out);
}

typedef struct { float start, end; } Range;

static float frame(FILE *fp)
{
    Word v = readword(fp);
    float f;
    if ((v & 0x7f800000) == 0x7f800000) die("non-finite animation time");
    memcpy(&f, &v, 4);
    return f;
}

static void putframe(FILE *out, float f)
{
    Word v;
    memcpy(&v, &f, 4);
    putword(out, v);
}

/* Functions need not precede the ANMF nodes that refer to them.
 * Collect their time bounds, then merge by animation selector across
 * all tracks. The viewer wraps at the exclusive end of each interval. */
static Word animations(FILE *in, Word size, Range **clips)
{
    Word pass, off, tag, len, nodes, i, count = 0;
    Range *keys;
    if (readword(in) != 0x4e484452) die("missing NHDR");
    len = readword(in);
    if (len < 4 || len > size - 20) die("invalid NHDR");
    nodes = readword(in);
    if (!nodes || nodes > (size - 20 - len) / 8) die("invalid NVF node count");
    keys = calloc(nodes, sizeof *keys);
    if (!keys) die("out of memory");
    for (pass = 0; pass < 2; pass++) {
        off = 20 + len;
        for (i = 0; off < size; i++) {
            Word chunk, n, j;
            if (size - off < 8 || fseek(in, off, SEEK_SET)) die("truncated NVF");
            tag = readword(in);
            chunk = readword(in);
            if (chunk > size - off - 8) die("invalid NVF chunk");
            off += 8 + chunk;
            if (i >= nodes) continue;
            if (!pass && (tag == 0x464e4343 || tag == 0x464e434c || tag == 0x464e4348)) {
                /* FNCC, FNCL and FNCH have a 14-byte prefix. */
                Word width, stride;
                if (chunk < 14) die("short function node");
                readword(in);
                width = getc(in);
                getc(in);
                readword(in);
                n = readword(in);
                stride = 4 + width * (tag == 0x464e4348 ? 8 : 4);
                if (!n || n > (chunk - 14) / stride) die("invalid key count");
                keys[i].start = frame(in);
                if (fseek(in, off - chunk + 14 + (n-1) * stride, SEEK_SET))
                    die("invalid key position");
                keys[i].end = frame(in) + 1.0f;
                if (keys[i].end <= keys[i].start) die("invalid key range");
            }
            if (pass && tag == 0x414e4d46) { /* ANMF */
                if (chunk < 20 || fseek(in, 12, SEEK_CUR)) die("short animation node");
                n = readword(in);
                if (n > (chunk - 20) / 8 || fseek(in, n * 8, SEEK_CUR))
                    die("invalid animation element count");
                n = readword(in);
                if (n > (Word)(off - ftell(in)) / 4) die("invalid function array");
                if (n > count) {
                    Range *r = realloc(*clips, n * sizeof *r);
                    if (!r) die("out of memory");
                    memset(r + count, 0, (n - count) * sizeof *r);
                    *clips = r;
                    count = n;
                }
                for (j = 0; j < n; j++) {
                    Word id = readword(in);
                    Range *r = *clips + j;
                    if (id == 0xffffffff) continue;
                    if (id >= nodes) die("invalid function reference");
                    if (keys[id].end <= keys[id].start) continue;
                    if (r->end <= r->start) *r = keys[id];
                    if (keys[id].start < r->start) r->start = keys[id].start;
                    if (keys[id].end > r->end) r->end = keys[id].end;
                }
            }
        }
        if (i < nodes) die("missing NVF nodes");
    }
    free(keys);
    return count;
}

/* nvfview reads an eight-byte viewer header, then one module header
 * and one unpadded FORM per module. Keep both the scene and model intact. */
static void module(FILE *out, const char *name)
{
    FILE *in = input(name);
    char buf[4096], label[24] = {0};
    Word size = length(in), count, i, n;
    Range *clips = NULL;
    if (size < 20 || size > 0x1000000 || readword(in) != 0x464f524d ||
        readword(in) != size - 8 || readword(in) != 0x4e564642)
        die("expected a FORM/NVFB module");
    count = animations(in, size, &clips);
    if (ftell(out) + 32L * (count + 1) + size > 0x1000000L)
        die("viewer data exceeds 16 MiB");
    putword(out, count);
    putword(out, size);
    strncpy(label, leaf(name), sizeof label - 1);
    fwrite(label, 1, sizeof label, out);
    for (i = 0; i < count; i++) {
        putframe(out, clips[i].start);
        putframe(out, clips[i].end > clips[i].start ? clips[i].end : 1.0f);
        memset(label, 0, sizeof label);
        sprintf(label, "Animation %u", i);
        fwrite(label, 1, sizeof label, out);
    }
    free(clips);
    rewind(in);
    while (size) {
        n = size > sizeof buf ? sizeof buf : size;
        if (fread(buf, 1, n, in) != n || fwrite(buf, 1, n, out) != n)
            die("cannot copy module");
        size -= n;
    }
    fclose(in);
}

int main(int argc, char **argv)
{
    int fd, nvf;
    FILE *fp;
    char *name, *path;
    tool = leaf(argv[0]);
    if (!strcmp(tool, "checknb2")) {
        if (argc != 2) die("usage: checknb2 input.niff");
        fp = input(argv[1]);
        check(fp);
        fclose(fp);
        /* The Kit already has the matching o32 listing command. */
        path = strdup(argv[0]);
        if (!path) die("out of memory");
        strcpy(path + (tool - argv[0]), "nb2nt");
        execlp(path, "nb2nt", argv[1], (char *)0);
        die("cannot run nb2nt");
    }
    nvf = !strcmp(tool, "nvf2bin");
    if (nvf && argc != 4) die("usage: nvf2bin scene.nvf model.nvf nvfview.bin");
    if (!nvf && argc != 3) die("usage: nt2nb input.txt output.niff");
    name = argv[argc-1];
    path = malloc(strlen(name) + sizeof ".XXXXXX");
    if (!path) die("out of memory");
    sprintf(path, "%s.XXXXXX", name);
    fd = mkstemp(path);
    if (fd < 0) { perror(name); return 1; }
    temporary = path;
    atexit(cleanup);
    fp = fdopen(fd, "w+");
    if (!fp) die("cannot open output");
    if (nvf) {
        putword(fp, 0x4e564656); /* NVFV */
        putword(fp, 2);
        module(fp, argv[1]);
        module(fp, argv[2]);
    } else {
        FILE *in = input(argv[1]);
        convert(in, fp);
        fclose(in);
    }
    if (ferror(fp) || fclose(fp) || rename(path, name)) die("cannot save output");
    temporary = NULL;
    free(path);
    return 0;
}
