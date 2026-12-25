/* o32 AL resource operations. The driver owns the resource identifiers. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "internal.h"

static ALerrfunc handler;

ALerrfunc
alSetErrorHandler(ALerrfunc func)
{
    ALerrfunc old = handler;
    handler = func;
    return old;
}

char *
alGetErrorString(int code)
{
    static char *messages[] = {
        "Not implemented", "Invalid port", "Invalid configuration",
        "Invalid audio resource", "Cannot access audio device",
        "Invalid direction", "Out of memory", "No audio ports available",
        "Invalid sample width", "Invalid port state", "Invalid queue size",
        "Invalid fill point", "Null buffer", "Negative sample count",
        "Invalid parameter list", "Negative buffer length", "Odd buffer length",
        "Invalid channel count", "Invalid parameter", "Invalid sample format",
        "Invalid rate", "Invalid transfer size", "Invalid floating point scale",
        "Invalid port style", "Invalid buffer length", "Resource not found",
        "Permission denied"
    };
    return (unsigned)code <= AL_MAX_ERROR ? messages[code] : "Unknown audio error";
}

int
al_failure(int code)
{
    if (handler == AL_PRINT_ERRORS)
        fprintf(stderr, "libaudio: %s\n", alGetErrorString(code));
    else if (handler)
        handler(code, "%s", alGetErrorString(code));
    setoserror(code);
    return -1;
}

ALfixed
alDoubleToFixed(double value)
{
    double scaled = value * 4294967296.0;
    if (scaled != scaled) return 0;
    if (scaled >= 9223372036854775808.0) return 0x7fffffffffffffffLL;
    if (scaled <= -9223372036854775808.0) return -0x7fffffffffffffffLL - 1;
    if (scaled > -4503599627370496.0 && scaled < 4503599627370496.0)
        scaled += scaled < 0 ? -0.5 : 0.5;
    return (ALfixed)scaled;
}

double
alFixedToDouble(ALfixed value)
{
    return (double)value / 4294967296.0;
}

int
al_control(int cmd, void *arg)
{
    int fd, rc, error;
    fd = open("/dev/hdsp/hdsp0master", O_RDWR);
    if (fd < 0) return al_failure(AL_BAD_DEVICE_ACCESS);
    rc = ioctl(fd, cmd, arg);
    error = errno;
    close(fd);
    if (rc >= 0) return rc;
    if (error == EBUSY)
        return al_failure(cmd == HDSP_FIND_MINOR ? AL_BAD_NO_PORTS : AL_BAD_ILLEGAL_STATE);
    return al_failure(error == EINVAL ? AL_BAD_PARAM : AL_BAD_DEVICE_ACCESS);
}

static int
parameters(int cmd, int resource, ALpv *list, int count)
{
    ALpv packet[AL_MAX_PBUFSIZE + 2];
    int rc;
    if (count < 0 || count > AL_MAX_PBUFSIZE || (!list && count))
        return al_failure(AL_BAD_PVBUFFER);
    if (!count) return 0;
    memset(packet, 0, 2 * sizeof(ALpv));
    packet[0].param = count + 2;
    packet[1].param = AL_RESOURCE;
    packet[1].value.i = resource;
    memcpy(packet + 2, list, count * sizeof(ALpv));
    rc = al_control(cmd, packet);
    if (rc >= 0) memcpy(list, packet + 2, count * sizeof(ALpv));
    return rc;
}

int alGetParams(int r, ALpv *p, int n) { return parameters(HDSP_GET_PARAMS, r, p, n); }
int alSetParams(int r, ALpv *p, int n) { return parameters(HDSP_SET_PARAMS, r, p, n); }

int
alGetParamInfo(int resource, int param, ALparamInfo *info)
{
    if (!info) return al_failure(AL_BAD_BUFFER_NULL);
    info->resource = resource;
    info->param = param;
    return al_control(HDSP_GET_PARAM_INFO, info);
}

int
alIsSubtype(int type, int child)
{
    ALpv pv;
    if (!(child & AL_TYPE_BIT)) {
        pv.param = AL_TYPE;
        if (alGetParams(child, &pv, 1) != 1) return 0;
        child = pv.value.i;
    }
    while (type != child) {
        switch (child) {
        case AL_OUTPUT_DEVICE_TYPE:
        case AL_INPUT_DEVICE_TYPE: child = AL_DEVICE_TYPE; break;
        case AL_OUTPUT_PORT_TYPE:
        case AL_INPUT_PORT_TYPE: child = AL_PORT_TYPE; break;
        case AL_LINE_IF_TYPE: child = AL_ANALOG_IF_TYPE; break;
        case AL_ANALOG_IF_TYPE: child = AL_INTERFACE_TYPE; break;
        case AL_CRYSTAL_MCLK_TYPE: child = AL_FIXED_MCLK_TYPE; break;
        case AL_FIXED_MCLK_TYPE: child = AL_MCLK_TYPE; break;
        case AL_MCLK_TYPE:
        case AL_INTERFACE_TYPE:
        case AL_DEVICE_TYPE:
        case AL_SYSTEM_TYPE:
        case AL_PORT_TYPE: child = AL_RESOURCE_TYPE; break;
        default: return 0;
        }
    }
    return 1;
}

int
alGetResourceByName(int start, char *name, int type)
{
    hdsp_getresource_t lookup;
    int i;
    if (!name || strlen(name) >= sizeof(lookup.name)) {
        al_failure(AL_BAD_PARAM);
        return 0;
    }
    memset(&lookup, 0, sizeof(lookup));
    strcpy(lookup.name, name);
    lookup.resources[0] = start;
    lookup.nres = 1;
    if (al_control(HDSP_GET_RES_BY_NAME, &lookup) < 0) return 0;
    for (i = 0; i < lookup.nres; ++i)
        if (!type || alIsSubtype(type, lookup.resources[i]))
            return lookup.resources[i];
    al_failure(AL_BAD_NOT_FOUND);
    return 0;
}

int
alQueryValues(int resource, int param, ALvalue *list, int capacity,
              ALpv *filter, int count)
{
    hdsp_queryset_t q;
    ALvalue items[IP64_AUDIO_PORTS];
    int i, rc, matches = 0;
    if (capacity < 0) return al_failure(AL_BAD_BUFFERLENGTH_NEG);
    if (count < 0 || count > 1 || (count && (!filter || filter->param != AL_TYPE)))
        return al_failure(AL_BAD_PVBUFFER);
    memset(&q, 0, sizeof(q));
    q.set.ptr = count ? items : list;
    q.setsize = count ? IP64_AUDIO_PORTS : (list ? capacity : 0);
    q.res = resource;
    q.param = param;
    rc = al_control(HDSP_QUERY_VALUES, &q);
    if (!count || rc <= 0) return rc;
    if (rc > IP64_AUDIO_PORTS) return al_failure(AL_BAD_BUFFERLENGTH);
    for (i = 0; i < rc; ++i) {
        if (!alIsSubtype(filter->value.i, items[i].i)) continue;
        if (list && matches < capacity) list[matches] = items[i];
        ++matches;
    }
    return matches;
}
