/* Console control for the IRIX Audio Library output and its open ports. */
#include <dmedia/audio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
parse_gain(const char *s, ALfixed *gain, const ALparamInfo *range)
{
    char *end;
    double value;
    if (!strcmp(s, "-inf") && (range->specialVals & AL_NEG_INFINITY_BIT)) {
        *gain = AL_NEG_INFINITY;
        return 1;
    }
    value = strtod(s, &end);
    if (end == s || *end || !(value >= alFixedToDouble(range->min.ll) &&
                              value <= alFixedToDouble(range->max.ll))) return 0;
    *gain = alDoubleToFixed(value);
    return 1;
}

static int
show(int id)
{
    ALpv pv[3];
    ALfixed levels[2];
    char name[AL_MAX_STRLEN];
    int i;

    pv[0].param = AL_NAME;
    pv[0].value.ptr = name;
    pv[0].sizeIn = sizeof(name);
    pv[1].param = AL_MUTE;
    pv[2].param = AL_GAIN;
    pv[2].sizeIn = 2;
    pv[2].value.ptr = levels;
    if (alGetParams(id, pv, 3) != 3 || pv[2].sizeOut != 2) return 0;
    name[sizeof(name)-1] = 0;
    for (i = 0; name[i]; ++i)
        if ((unsigned char)name[i] < 32 || (unsigned char)name[i] >= 127) name[i] = '?';
    if (id == AL_DEFAULT_OUTPUT) printf("master");
    else printf("port %d", id);
    printf(" %s %s", name, pv[1].value.i ? "muted" : "on");
    for (i = 0; i < 2; ++i) {
        if (levels[i] == AL_NEG_INFINITY) printf(" -inf");
        else printf(" %.2f", alFixedToDouble(levels[i]));
    }
    puts(" dB");
    return 1;
}

int
main(int argc, char **argv)
{
    ALparamInfo info;
    ALvalue *ports;
    ALpv pv;
    ALfixed levels[2];
    int id = AL_DEFAULT_OUTPUT, i = 1, n;
    char *end;

    if (argc > 1 && !strcmp(argv[1], "-p")) {
        if (argc < 3) goto usage;
        id = strtol(argv[2], &end, 10);
        if (*end || id <= 0) goto usage;
        if (!alIsSubtype(AL_OUTPUT_PORT_TYPE, id)) goto failed;
        i = 3;
    }
    if (i < argc) {
        if (argc-i == 1 && (!strcmp(argv[i], "mute") || !strcmp(argv[i], "unmute"))) {
            pv.param = AL_MUTE;
            pv.value.i = !strcmp(argv[i], "mute");
        } else {
            if (alGetParamInfo(id, AL_GAIN, &info) < 0) goto failed;
            if (argc-i > 2 || !parse_gain(argv[i], levels, &info) ||
                !parse_gain(argv[argc-1], levels+1, &info)) goto usage;
            pv.param = AL_GAIN;
            pv.sizeIn = 2;
            pv.value.ptr = levels;
        }
        if (alSetParams(id, &pv, 1) != 1) goto failed;
    }
    if (!show(id)) goto failed;
    if (argc == 1) {
        if (alGetParamInfo(AL_SYSTEM, AL_PORTS, &info) < 0) goto failed;
        ports = calloc(info.maxElems, sizeof(*ports));
        if (!ports) goto failed;
        n = alQueryValues(AL_SYSTEM, AL_PORTS, ports, info.maxElems, 0, 0);
        /* A port may close while listing. */
        for (i = 0; i < n && i < info.maxElems; ++i) show(ports[i].i);
        free(ports);
        if (n < 0) goto failed;
    }
    return 0;
usage:
    fprintf(stderr, "usage: mixer [-p port-id] [mute | unmute | dB [dB]]\n");
    return 2;
failed:
    fprintf(stderr, "mixer: cannot access output or port\n");
    return 1;
}
