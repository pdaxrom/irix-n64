/* Read-only, before the first SPI transaction and before CART interrupts. */
#include "bootenv.h"

char *ip64_environ[11];
static struct ip64_bootenv record;

static unsigned
be32(const unsigned char *p)
{
    return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static int
prefix(const unsigned char *p, const char *key)
{
    while (*key)
        if (*p++ != *key++) return 0;
    return 1;
}

/* Only pass explicitly supported names to IRIX getargs(). Treat the
 * entire record as invalid on duplicates, truncation or bad framing. */
static char *
decode(struct ip64_bootenv *env)
{
    unsigned char *p = env->payload;
    unsigned i, start, eq, n = be32(env->length_be);
    char *name = 0, *video = 0, *depth = 0, *root = 0;
    char *rw = 0, *state = 0, *usb = 0, *atime = 0;
    char *delay = 0, *wait = 0;
    static char forever[] = IP64_ENV_ROOTWAIT "forever";
    unsigned count = 0, state_seen = 0, usb_seen = 0;
    if (!prefix(env->magic, IP64_ENV_MAGIC) || n < 2 || n > sizeof(env->payload)
        || p[n-1] || p[n-2] || ip64_env_crc32(p, n) != be32(env->crc32_be))
        return 0;
    for (i = 0; i < n - 1; ++i) {
        start = i;
        eq = n;
        while (p[i]) {
            if (p[i] < ' ' || p[i] > '~') return 0;
            if (p[i] == '=' && eq == n) eq = i;
            ++i;
        }
        /* The manager encodes the flag as an empty value. Accept a
         * bare rootwait from other SRAM producers as well. */
        if (eq == n && i - start == 8 && prefix(p + start, "rootwait")) {
            if (wait) return 0;
            wait = forever;
            continue;
        }
        if (eq == n || eq == start) return 0;
        if (prefix(p + start, IP64_ENV_ROOTDELAY) ||
            prefix(p + start, IP64_ENV_ROOTWAIT)) {
            char **option = prefix(p + start, IP64_ENV_ROOTWAIT) ? &wait : &delay;
            unsigned j;
            if (*option) return 0;
            if (option == &wait && (i == eq + 1 ||
                (i == eq + 8 && prefix(p + eq + 1, "forever")))) {
                wait = forever;
                continue;
            }
            /* Up to seven decimal digits fit signed 100 Hz tick counts. */
            if (i == eq + 1 || i > eq + 8) return 0;
            for (j = eq + 1; j < i; j++)
                if (p[j] < '0' || p[j] > '9') return 0;
            *option = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_USBMODE)) {
            const unsigned char *v = p + eq + 1;
            if (usb_seen++) return 0;
            /* Never let getargs trim or truncate a value into host mode. */
            if ((i == eq + 7 && prefix(v, "device")) ||
                (i == eq + 5 && prefix(v, "host")) ||
                (i == eq + 4 && prefix(v, "off")))
                usb = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_INITSTATE)) {
            if (state_seen++) return 0;
            /* Leave the inittab default in effect for other run levels.
             * In particular, never request shutdown or reboot at startup. */
            if (i == eq + 2 && (p[eq+1] == 's' || p[eq+1] == '2'))
                state = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_ROOTRW) ||
            prefix(p + start, IP64_ENV_ROOTATIME)) {
            char **option = prefix(p + start, IP64_ENV_ROOTRW) ? &rw : &atime;
            if (*option || i != eq + 2 || (p[eq+1] != '0' && p[eq+1] != '1')) return 0;
            *option = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_ROOT)) {
            /* IRIX stores root in arg_root[MAXDEVNAME]. Never truncate. */
            const unsigned char *v = p + eq + 1;
            if (root || i - eq <= 9 || i - eq > 256) return 0;
            if (!prefix(v,"romfs://")) {
                if (!prefix(v, "/hw/disk/usb0p")) return 0;
                v += sizeof("/hw/disk/usb0p") - 1;
                if (*v < '1' || *v > '9') return 0;
                while (*v >= '0' && *v <= '9') v++;
                if (*v) return 0;
            }
            root = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_VIDEO)) {
            if (video) return 0;
            video = (char *)p + start;
            continue;
        }
        if (prefix(p + start, IP64_ENV_DEPTH)) {
            if (depth) return 0;
            depth = (char *)p + start;
            continue;
        }
        if (!prefix(p + start, IP64_ENV_KERNNAME) &&
            !prefix(p + start, "Kernname=")) continue;
        if (name || i - eq > 100 || !prefix(p + eq + 1, "/unix")) return 0;
        name = (char *)p + start;
    }
    if (name) {
        name[0] = 'k';
        ip64_environ[count++] = name;
    }
    if (video) ip64_environ[count++] = video;
    if (depth) ip64_environ[count++] = depth;
    if (root) ip64_environ[count++] = root;
    if (rw) ip64_environ[count++] = rw;
    if (state) ip64_environ[count++] = state;
    if (usb) ip64_environ[count++] = usb;
    if (atime) ip64_environ[count++] = atime;
    if (delay) ip64_environ[count++] = delay;
    if (wait) ip64_environ[count++] = wait;
    ip64_environ[count] = 0;
    return ip64_environ[0];
}

#ifndef IP64_ENV_READ
#define IP64_ENV_READ(i) (((volatile unsigned *) (0xa0000000u | IP64_ENV_PI))[i])
#endif

char *
ip64_read_bootenv(void)
{
    unsigned i, word;
    unsigned char *p = (unsigned char *)&record;
    ip64_environ[0] = 0;
    for (i = 0; i < sizeof(record); i += 4) {
        word = IP64_ENV_READ(i / 4);
        p[i] = word >> 24;
        p[i+1] = word >> 16;
        p[i+2] = word >> 8;
        p[i+3] = word;
        if (i == 4 && !prefix(record.magic, IP64_ENV_MAGIC)) return 0;
    }
    return decode(&record);
}
