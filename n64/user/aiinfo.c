/* Supplement the IRIX audio inventory with one read-only KDSP query.
 * The small static images also run hinv without the AL runtime. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/hdsp.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

void
show_kdsp(int unit, int verbose, const char *label)
{
    enum { COUNT, RESOURCE, NAME, CHANNELS, BITS, RATE, PORTS, USED, MUTE, END };
    ALpv p[END] = {0};
    char path[48], name[AL_MAX_STRLEN];
    int fd, result;

    printf("%s", label);
    sprintf(path, "/dev/hdsp/hdsp%dmaster", unit);
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        putchar('\n');
        return;
    }
    p[COUNT].param = END;
    p[RESOURCE].param = AL_RESOURCE;
    p[RESOURCE].value.i = AL_DEFAULT_OUTPUT;
    p[NAME].param = AL_NAME;
    p[NAME].value.ptr = name;
    p[NAME].sizeIn = sizeof(name);
    p[CHANNELS].param = AL_CHANNELS;
    p[BITS].param = AL_WORDSIZE;
    p[RATE].param = AL_RATE;
    p[PORTS].param = AL_MAX_PORTS;
    p[USED].param = AL_PORT_COUNT;
    p[MUTE].param = AL_MUTE;
    result = ioctl(fd, HDSP_GET_PARAMS, p);
    close(fd);
    if (result != END - NAME) {
        putchar('\n');
        return;
    }
    name[sizeof(name) - 1] = 0;
    printf(": %s, ", name);
    if (p[CHANNELS].value.i == AL_STEREO) printf("stereo");
    else printf("%d-channel", p[CHANNELS].value.i);
    printf(" %d-bit PCM, %d Hz, %d KDSP ports\n", p[BITS].value.i,
           alFixedToInt(p[RATE].value.ll), p[PORTS].value.i);
    if (verbose)
        printf("    KDSP mixer: %d/%d playback ports in use, master %s\n",
               p[USED].value.i, p[PORTS].value.i, p[MUTE].value.i ? "muted" : "on");
}

void
ip64_show_ai(int unit, int verbose)
{
    show_kdsp(unit, verbose, "N64 Audio Interface (AI)");
}
