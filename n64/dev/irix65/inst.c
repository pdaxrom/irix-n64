/* Small, noninteractive SGI dist installer for IP64 and host staging.
 * Install explicit selections only. No package scripts or device nodes.
 * Read the IDB in image order so even large distributions fit in 8 MiB. */
#include "../product.h"
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

#define CATALOG "usr/lib/inst/"
#define PATHLEN 1024
static char *dist, *selection, *root = "/";
static char product[128], image[256], catalog[PATHLEN], tmp[PATHLEN];
static unsigned char record[MAX_DESCRIPTOR], previous[MAX_DESCRIPTOR];
static size_t oldsize;
static int dry, matched, listing, verbose, actions;
static unsigned long stamp, files, bytes;

static void cleanup(void)
{
    if (*tmp) unlink(tmp);
}

static void fail(const char *name, const char *why)
{
    fprintf(stderr, "inst: %s: %s\n", name, why ? why : strerror(errno));
    exit(1);
}

static void pathcat(char *dst, const char *dir, const char *name)
{
    if (strlen(dir) + strlen(name) + 2 > PATHLEN)
        fail(name, "path too long");
    sprintf(dst, "%s%s%s", dir, *dir && dir[strlen(dir)-1] == '/' ? "" : "/", name);
}

static int exists(const char *name, struct stat *st)
{
    if (!lstat(name, st)) return 1;
    if (errno != ENOENT) fail(name, NULL);
    return 0;
}

/* Never follow symlinks in a package destination. The install root and
 * distribution are trusted directories, private to the administrator. */
static void target(char *path, const char *name, int directory, int create)
{
    char *q;
    struct stat st;
    if (!*name || *name == '/' || strstr(name, "//") ||
        !strncmp(name, CATALOG, sizeof CATALOG - 1))
        fail(name, "invalid target");
    pathcat(path, root, name);
    for (q = path + strlen(path) - strlen(name); q;) {
        char *end = strchr(q, '/');
        if (end) *end = 0;
        if (!*q || !strcmp(q, "..") || !strcmp(q, "."))
            fail(name, "invalid component");
        if (end || directory) {
            if (exists(path, &st)) {
                if (!S_ISDIR(st.st_mode)) fail(path, "expected directory");
            } else if (create && mkdir(path, 0755)) fail(path, NULL);
        }
        if (!end) break;
        *end = '/';
        q = end + 1;
    }
}

static FILE *temporary(const char *path)
{
    FILE *fp;
    int fd;
    char name[PATHLEN];
    size_t len = strrchr(path, '/') - path + 1;
    if (len + sizeof ".instXXXXXX" > sizeof name) fail(path, "path too long");
    memcpy(name, path, len);
    strcpy(name + len, ".instXXXXXX");
    fd = mkstemp(name);
    if (fd < 0) fail(path, NULL);
    strcpy(tmp, name);
    fp = fdopen(fd, "w+");
    if (!fp) fail(path, NULL);
    return fp;
}

static void publish(FILE *fp, const char *path, int mode)
{
    if (fflush(fp) || fchmod(fileno(fp), mode) || fclose(fp) || rename(tmp, path))
        fail(path, NULL);
    *tmp = 0;
}

static long number(const char *attrs, const char *key)
{
    const char *s = strstr(attrs, key);
    char *end;
    long n;
    if (!s) fail(key, "missing IDB attribute");
    s += strlen(key);
    errno = 0;
    n = strtol(s, &end, 10);
    if (errno || end == s || *end != ')' || n < 0)
        fail(key, "invalid IDB number");
    return n;
}

/* Decompress exactly one member using the system gzip. Only the final
 * file needs space on disk, in the destination directory rather than /var. */
static void unpack(FILE *in, FILE *out, long count, int compressed)
{
    unsigned char buf[8192];
    FILE *dest = out;
    int fds[2], status;
    pid_t pid = 0;
    if (compressed) {
        if (pipe(fds) || (pid = fork()) < 0) fail("gzip", NULL);
        if (!pid) {
            if (dup2(fds[0], 0) < 0 || dup2(fileno(out), 1) < 0) _exit(126);
            close(fds[0]);
            close(fds[1]);
#ifdef IP64_STAGE
            execl("/usr/bin/gzip", "gzip", "-dc", (char *)0);
#else
            execl("/sbin/gzip", "gzip", "-dc", (char *)0);
#endif
            _exit(127);
        }
        close(fds[0]);
        dest = fdopen(fds[1], "w");
        if (!dest) fail("pipe", NULL);
    }
    while (count) {
        size_t n = count < (long)sizeof buf ? (size_t)count : sizeof buf;
        if (fread(buf, 1, n, in) != n || fwrite(buf, 1, n, dest) != n)
            fail(tmp, "short member or write error");
        count -= n;
    }
    if (compressed) {
        int err = fclose(dest);
        if (waitpid(pid, &status, 0) != pid || err || !WIFEXITED(status) ||
            WEXITSTATUS(status)) fail(tmp, "decompression failed");
    }
}

static void regular(FILE *in, const char *path, int mode, long packed,
                    long size, unsigned long expected)
{
    struct stat st;
    unsigned char buf[8192], other[8192];
    FILE *out, *old = NULL;
    size_t i, n;
    unsigned sum = 0;
    if (exists(path, &st)) {
        if (!S_ISREG(st.st_mode) || st.st_size != size)
            fail(path, "refusing to replace existing file");
        old = fopen(path, "rb");
        if (!old) fail(path, NULL);
    }
    if (dry) {
        if (old) fclose(old);
        return;
    }
    out = temporary(path);
    unpack(in, out, packed ? packed : size, packed != 0);
    if (fflush(out) || fseek(out, 0, SEEK_SET)) fail(tmp, NULL);
    while ((n = fread(buf, 1, sizeof buf, out)) != 0) {
        if (old && (fread(other, 1, n, old) != n || memcmp(other, buf, n)))
            fail(path, "different file already installed");
        for (i = 0; i < n; i++)
            sum = (((sum >> 1) | (sum << 15)) + buf[i]) & 65535;
        size -= n;
    }
    if (ferror(out) || size || sum != expected)
        fail(path, "size or BSD sum mismatch");
    if (old) {
        fclose(old);
        if (fclose(out) || unlink(tmp)) fail(tmp, NULL);
        *tmp = 0;
    } else publish(out, path, mode & 0111 ? 0755 : 0644);
}

static void symbolic(const char *path, const char *name, char *attrs)
{
    char link[PATHLEN], *val = strstr(attrs, " symval("), *end = NULL;
    const char *p;
    int depth = 0;
    struct stat st;
    if (!val || !(end = strchr(val += 8, ')'))) fail(name, "missing symval");
    *end = 0;
    if (!*val || *val == '/' || strlen(val) >= sizeof link)
        fail(name, "expected relative link");
    for (p = name; *p; p++) if (*p == '/') depth++;
    for (p = val; p; p = end ? end + 1 : NULL) {
        size_t n;
        end = strchr(p, '/');
        n = end ? (size_t)(end - p) : strlen(p);
        if (n == 2 && !strncmp(p, "..", n)) depth--;
        else if (n && !(n == 1 && *p == '.')) depth++;
        if (depth < 0) fail(name, "link outside install root");
    }
    if (exists(path, &st)) {
        if (!S_ISLNK(st.st_mode) ||
            readlink(path, link, sizeof link) != (int)strlen(val) ||
            memcmp(link, val, strlen(val))) fail(path, "link conflict");
    } else if (!dry && symlink(val, path)) fail(path, NULL);
}

/* A record can belong to several subsystems. Match whole IDB words. */
static int member(const char *attrs, const char *prefix, int subtree)
{
    size_t n = strlen(prefix);
    while ((attrs = strchr(attrs, ' ')) != NULL) {
        attrs++;
        if (!strncmp(attrs, prefix, n) &&
            (attrs[n] == ' ' || attrs[n] == '\n' || !attrs[n] ||
             (subtree && attrs[n] == '.'))) return 1;
    }
    return 0;
}

static void install_image(void)
{
    static char line[16384];
    char path[PATHLEN], name[PATHLEN], header[PATHLEN], idb[144];
    FILE *db, *in;
    long offset = 13;
    sprintf(idb, "%s.idb", product);
    pathcat(path, dist, idb);
    db = fopen(path, "r");
    if (!db) fail(path, NULL);
    pathcat(path, dist, image);
    in = fopen(path, "rb");
    if (!in) fail(path, NULL);
    if (fread(header, 1, 13, in) != 13 || memcmp(header, "im001V", 6) || header[12])
        fail(path, "invalid image");
    while (fgets(line, sizeof line, db)) {
        int start = 0, selected;
        unsigned mode;
        long size = 0, packed = 0;
        char *attrs, *dot;
        if (!strchr(line, '\n')) fail(idb, "long or truncated line");
        if (!member(line, image, 1)) continue;
        if (sscanf(line + 1, "%o %*s %*s %1023s %*s%n", &mode, name, &start) != 2 ||
            !start) fail(idb, "invalid entry");
        attrs = line + 1 + start;
        selected = member(attrs, selection, !strcmp(selection, image));
        if ((strstr(attrs, "CPUBOARD=") && !strstr(attrs, "CPUBOARD=IP64")) ||
            (strstr(attrs, "CPUARCH=") && !strstr(attrs, "CPUARCH=R4000")))
            selected = 0;
        if (*line == 'f') {
            size_t n = strlen(name);
            long len;
            packed = number(attrs, " cmpsize(");
            size = number(attrs, " size(");
            len = packed ? packed : size;
            if (offset > LONG_MAX - (long)n - 2 - len)
                fail(image, "image too large");
            if (selected && (fseek(in, offset, SEEK_SET) ||
                fread(header, 1, 2, in) != 2 ||
                n != (unsigned char)header[0] * 256u + (unsigned char)header[1] ||
                fread(header, 1, n, in) != n || memcmp(name, header, n)))
                fail(name, "IDB/image mismatch");
            offset += 2 + n + len;
        }
        if (!selected) continue;
        while ((dot = strstr(name, "/./")) != NULL)
            memmove(dot, dot + 2, strlen(dot + 2) + 1);
        if (strstr(attrs, "op(")) actions++;
        target(path, name, *line == 'd', !dry);
        if (dry || verbose) printf("%c %s\n", *line, path);
        switch (*line) {
        case 'f': regular(in, path, mode, packed, size, number(attrs, " sum(")); break;
        case 'l': symbolic(path, name, attrs); break;
        case 'd': break;
        default: fail(path, "unsupported file type");
        }
        files++;
        bytes += size;
    }
    if (ferror(db) || fseek(in, 0, SEEK_END) || ftell(in) != offset)
        fail(image, "incomplete image or IDB");
    fclose(in);
    fclose(db);
    if (!files) fail(selection, "no files for this machine");
}

static int valid(const char *s)
{
    return *s && !s[strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-")];
}

static void visit(const Product *p)
{
    char name[384];
    int i;
    if (!valid(p->product.name) || !valid(p->image.name) ||
        !valid(p->subsystem.name) || strcmp(p->product.name, product))
        bad_product();
    sprintf(name, "%s.%s.%s", product, p->image.name, p->subsystem.name);
    if (listing) {
        printf("%-32s %10lu  %s\n", name, p->version, p->subsystem.description);
        return;
    }
    if (oldsize) {
        /* Mask only the bits and dates written by this installer. */
        unsigned char *f = previous + (p->subsystem.flags - record);
        unsigned char *date = previous + (p->date - record);
        if (*f & INSTALLED) {
            *p->product.flags |= INSTALLED;
            *p->image.flags |= INSTALLED;
            *p->subsystem.flags |= INSTALLED;
            memcpy(p->date, date, 4);
        }
        return;
    }
    if (strcmp(name, selection) && strcmp(selection, image)) return;
    if (strncmp(name, image, strlen(image)) || name[strlen(image)] != '.') return;
    matched++;
    *p->product.flags |= INSTALLED;
    *p->image.flags |= INSTALLED;
    *p->subsystem.flags |= INSTALLED;
    for (i = 0; i < 4; i++)
        p->date[i] = (unsigned char)(stamp >> (24 - 8 * i));
}

static size_t load(const char *path, unsigned char *data)
{
    FILE *fp = fopen(path, "rb");
    size_t n;
    if (!fp) fail(path, NULL);
    n = fread(data, 1, MAX_DESCRIPTOR, fp);
    if (!n || !feof(fp) || ferror(fp)) bad_product();
    fclose(fp);
    return n;
}

static void process(void)
{
    char path[PATHLEN], dir[PATHLEN];
    struct stat st;
    size_t size;
    FILE *out;
    pathcat(path, dist, product);
    size = load(path, record);
    if (!listing) {
        target(dir, "usr/lib/inst", 1, 0);
        pathcat(catalog, dir, product);
        if (exists(catalog, &st)) {
            if (!S_ISREG(st.st_mode) || st.st_size != (off_t)size)
                fail(catalog, "different installation record");
            oldsize = load(catalog, previous);
            if (size != oldsize) bad_product();
            parse_product(record, size, visit);
            if (memcmp(record, previous, size))
                fail(catalog, "another product version is installed");
            oldsize = 0;
        }
    }
    parse_product(record, size, visit);
    if (listing) return;
    if (!matched) fail(selection, "unknown subsystem");
    install_image();
    if (actions) fprintf(stderr, "inst: skipped hooks on %d entries\n", actions);
    if (!dry) {
        target(dir, "usr/lib/inst", 1, 1);
        out = temporary(catalog);
        if (fwrite(record, 1, size, out) != size) fail(catalog, NULL);
        publish(out, catalog, 0644);
    }
    printf("%s %s (%lu entries, %lu bytes)\n",
           dry ? "Would install" : "Installed", selection, files, bytes);
}

static void usage(void)
{
    fprintf(stderr, "usage: inst -f dist [-r root] [-n] [-v] [product.image[.subsystem]]\n");
    exit(1);
}

int main(int argc, char **argv)
{
    int opt;
    char *dot, *sub;
    struct stat st;
    stamp = time(NULL);
#ifdef IP64_STAGE
    if (getenv("SOURCE_DATE_EPOCH"))
        stamp = strtoul(getenv("SOURCE_DATE_EPOCH"), NULL, 10);
#endif
    while ((opt = getopt(argc, argv, "f:r:nv")) != -1) {
        switch (opt) {
        case 'f': dist = optarg; break;
        case 'r': root = optarg; break;
        case 'n': dry = 1; break;
        case 'v': verbose = 1; break;
        default: usage();
        }
    }
    if (!dist || optind + 1 < argc) usage();
    if (optind == argc) {
        DIR *dir = opendir(dist);
        struct dirent *de;
        if (!dir) fail(dist, NULL);
        listing = 1;
        while ((de = readdir(dir)) != NULL) {
            dot = strrchr(de->d_name, '.');
            if (!dot || strcmp(dot, ".idb") || (size_t)(dot - de->d_name) >= sizeof product)
                continue;
            memcpy(product, de->d_name, dot - de->d_name);
            product[dot - de->d_name] = 0;
            if (valid(product)) process();
        }
        closedir(dir);
        return fflush(stdout) != 0;
    }
    selection = argv[optind];
    dot = strchr(selection, '.');
    if (!dot || (size_t)(dot - selection) >= sizeof product) usage();
    memcpy(product, selection, dot - selection);
    product[dot - selection] = 0;
    sub = strchr(dot + 1, '.');
    if (!sub) sub = selection + strlen(selection);
    if ((size_t)(sub - selection) >= sizeof image) usage();
    memcpy(image, selection, sub - selection);
    if (!valid(product) || !valid(image + strlen(product) + 1) ||
        (*sub && !valid(sub + 1))) usage();
    if (lstat(root, &st) || !S_ISDIR(st.st_mode)) fail(root, "expected install directory");
    atexit(cleanup);
    signal(SIGPIPE, SIG_IGN);
    umask(022);
    process();
    return 0;
}
