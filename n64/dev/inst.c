/* Read selected regular files from an SGI inst image in IDB order.
 * Only manifest paths become host files. Never execute package actions. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void fail(const char *path, const char *why)
{
    fprintf(stderr, "inst: %s: %s\n", path, why);
    exit(1);
}

static long field(const char *line, const char *key)
{
    const char *p = strstr(line, key);
    char *end;
    long n;
    if (!p) fail(key, "missing IDB field");
    p += strlen(key);
    n = strtol(p, &end, 10);
    if (p == end || *end != ')' || n < 0) fail(key, "bad IDB field");
    return n;
}

static void extract(FILE *in, const char *line, const char *path, long packed)
{
    char name[1024], file[1028];
    unsigned char buf[16384];
    long size = field(line, " size(");
    size_t len = strlen(path);
    if (fread(buf, 1, 2, in) != 2 || len != (size_t)(buf[0] * 256 + buf[1]) ||
        len >= sizeof(name) || fread(name, 1, len, in) != len || memcmp(name, path, len))
        fail(path, "image and IDB disagree");
    snprintf(file, sizeof(file), "%s%s", path, packed ? ".Z" : "");
    FILE *out = fopen(file, "wbx");
    if (!out) fail(file, "cannot create staging file");
    for (long left = packed ? packed : size; left;) {
        size_t n = left < (long)sizeof(buf) ? (size_t)left : sizeof(buf);
        if (fread(buf, 1, n, in) != n || fwrite(buf, 1, n, out) != n)
            fail(path, "short read or write");
        left -= n;
    }
    if (fclose(out)) fail(path, "write error");
    if (packed) {
        int status;
        pid_t pid = fork();
        if (!pid) {
            execlp("gzip", "gzip", "-d", file, (char *)0);
            _exit(127);
        }
        if (pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status))
            fail(file, "cannot decompress member");
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) fail(path, "cannot read member");
    unsigned sum = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp))) {
        for (size_t i = 0; i < n; ++i)
            sum = (((sum >> 1) | (sum << 15)) + buf[i]) & 65535;
        size -= n;
    }
    if (ferror(fp) || size || sum != field(line, " sum("))
        fail(path, "size or BSD sum mismatch");
    fclose(fp);
    if (chmod(path, strtol(line + 2, NULL, 8) & 0111 ? 0755 : 0644))
        fail(path, "cannot set mode");
}

int main(int argc, char **argv)
{
    char line[16384], path[1024], magic[13], pattern[128];
    if (argc < 4) fail("usage", "inst product.idb product.image path ...");
    FILE *idb = fopen(argv[1], "r"), *in = fopen(argv[2], "rb");
    if (!idb || !in || fread(magic, 1, sizeof(magic), in) != sizeof(magic) ||
        memcmp(magic, "im001V", 6) || magic[12]) fail(argv[2], "invalid inst image or missing IDB");
    const char *base = strrchr(argv[2], '/');
    snprintf(pattern, sizeof(pattern), " %s.", base ? base+1 : argv[2]);
    long offset = sizeof(magic);
    while (fgets(line, sizeof(line), idb)) {
        if (strncmp(line, "f ", 2) || !strstr(line, pattern)) continue;
        if (sscanf(line, "f %*s %*s %*s %1023s", path) != 1)
            fail(argv[1], "invalid IDB entry");
        long packed = field(line, " cmpsize(");
        int r4000 = !strstr(line, "CPUARCH=") || strstr(line, "CPUARCH=R4000");
        for (int i = 3; r4000 && i < argc; ++i) {
            if (!argv[i] || strcmp(argv[i], path)) continue;
            if (*path == '/' || strstr(path, "..") || fseek(in, offset, SEEK_SET))
                fail(path, "bad member");
            extract(in, line, path, packed);
            argv[i] = NULL;
            break;
        }
        offset += 2 + strlen(path) + (packed ? packed : field(line, " size("));
    }
    if (ferror(idb) || fseek(in, 0, SEEK_END) || ftell(in) != offset)
        fail(argv[2], "unexpected image length");
    for (int i = 3; i < argc; ++i)
        if (argv[i]) fail(argv[i], "missing from selected image");
    return 0;
}
