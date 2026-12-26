/* IP64 KDSP. IRIX 6.5 Audio Library (o32), mixed stereo PCM output.
 * The driver and libaudio share the o32 layout regardless of build host.
 */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/file.h>
#include <sys/hwgraph.h>
#include <sys/systm.h>
#include <sys/immu.h>
#include <sys/sysmacros.h>
#include <sys/poll.h>
#include <ksys/ddmap.h>
#include "kdsp.h"

#include "include/sys/hdsp.h"

enum { OUTPUT = 256, LINE_OUT, MASTER, PLAYBACK };

int kdspdevflag;
static const struct kdsp_output *output;
/* The mixer runs in the timer callback on the single IP64 CPU. One
 * ring per writer, with separate ownership of the two posted DMA slots. */
struct volume {
    ALfixed db[2];
    unsigned scale[2];
    int mute;
};

struct playback {
    dev_t dev;
    int opened, resource;
    char name[HRB_STRLEN];
    struct volume volume;
    struct pollhead waiters;
    volatile rbheader_t *ring;
    __psunsigned_t mapping;
    unsigned slots, head, posted, lengths[2];
};

static struct playback ports[IP64_AUDIO_PORTS];
static struct volume master_volume;
static unsigned rate, pending, priming;
static int active, stopping, next_id = PLAYBACK;
static toid_t timer;

#define UNITY 65536
#define DB_STEP (1LL << 30)   /* 0.25 dB in 32.32 format */
#define DB_MIN (-254 * DB_STEP)

static void
reset_volume(struct volume *v)
{
    v->db[0] = v->db[1] = 0;
    v->scale[0] = v->scale[1] = UNITY;
    v->mute = 0;
}

/* Q30 factors for 10^(-2^i / 80), one per bit of the attenuation in
 * quarter dB. Only the control path computes a new Q16 multiplier. */
static unsigned
amplitude(ALfixed db)
{
    static const unsigned factors[] = {
        1043277569, 1013677647, 956973408, 852903448,
        677485290, 427464319, 170176611, 26971175
    };
    unsigned n, i, scale = 1u << 30;
    if (db == AL_NEG_INFINITY) return 0;
    n = (unsigned)(-db >> 30);
    for (i = 0; n; n >>= 1, ++i)
        if (n & 1)
            scale = ((unsigned long long)scale * factors[i] + (1u << 29)) >> 30;
    return (scale + 8192) >> 14;
}

static struct playback *
by_dev(dev_t dev)
{
    int i;
    for (i = 0; i < IP64_AUDIO_PORTS; ++i)
        if (ports[i].dev == dev) return &ports[i];
    return 0;
}

static struct playback *
by_id(int id)
{
    int i;
    if (id >= PLAYBACK)
        for (i = 0; i < IP64_AUDIO_PORTS; ++i)
            if (ports[i].resource == id) return &ports[i];
    return 0;
}

static int
available(struct playback *p)
{
    return !p->opened && !p->ring;
}

void
kdsp_register(const struct kdsp_output *device)
{
    vertex_hdl_t parent, master, port;
    int i;
    char name[24];
    if (hwgraph_path_add(hwgraph_root, "hdsp", &parent) != GRAPH_SUCCESS ||
        hwgraph_char_device_add(parent, "hdsp0master", "kdsp", &master) != GRAPH_SUCCESS)
        panic("IP64 cannot register audio");
    hwgraph_chmod(master, 0666);
    for (i = 0; i < IP64_AUDIO_PORTS; ++i) {
        sprintf(name, "hdsp0r%d", i + 1);
        if (hwgraph_char_device_add(parent, name, "kdsp", &port) != GRAPH_SUCCESS)
            panic("IP64 cannot register audio port");
        hwgraph_chmod(port, 0666);
        ports[i].dev = vhdl_to_dev(port);
        initpollhead(&ports[i].waiters);
    }
    hwgraph_vertex_unref(parent);
    output = device;
    rate = device->default_rate;
    reset_volume(&master_volume);
}

static int
is_output(int resource)
{
    return resource == OUTPUT || resource == AL_DEFAULT_OUTPUT;
}

static int
member(int resource, int param)
{
    if (resource == AL_SYSTEM && param == AL_DEVICES) return OUTPUT;
    if (is_output(resource) && param == AL_INTERFACE) return LINE_OUT;
    if (is_output(resource) && param == AL_MASTER_CLOCK) return MASTER;
    return 0;
}

static int
volume_param(struct playback *port, int resource, ALpv *p, int set)
{
    struct volume *v = port ? &port->volume : &master_volume;
    ALfixed values[2];
    int i, n;

    if (p->param == AL_MUTE) {
        if (set) v->mute = !!p->value.i;
        else p->value.i = v->mute;
        p->sizeOut = 1;
        return 0;
    }
    n = p->sizeIn;
    p->sizeOut = AL_INVALID_VALUE;
    if (n < 0 || (set && (!n || n > 2))) return 0;
    if (!set) {
        n = MIN(n, 2);
        if (n && copyout(v->db, p->value.ptr, n * sizeof(ALfixed))) return EFAULT;
        p->sizeOut = 2;
        return 0;
    }
    if (copyin(p->value.ptr, values, n * sizeof(ALfixed))) return EFAULT;
    /* copyin may have slept while another process closed the port. */
    if (port && port->resource != resource) return EINVAL;
    for (i = 0; i < n; ++i)
        if (values[i] != AL_NEG_INFINITY &&
            (values[i] < DB_MIN || values[i] > 0)) return 0;
    for (i = 0; i < n; ++i) {
        if (values[i] == AL_NO_CHANGE) continue;
        v->db[i] = values[i] & ~(DB_STEP - 1);
        v->scale[i] = amplitude(v->db[i]);
    }
    p->sizeOut = n;
    return 0;
}

static int
parameter(int resource, ALpv *p, int set)
{
    const char *text = 0;
    struct playback *port = by_id(resource);
    int i, len, dev = is_output(resource);
    p->sizeOut = AL_INVALID_PARAM;
    p->size2Out = 0;
    if ((p->param == AL_GAIN || p->param == AL_MUTE) &&
        (port || dev || resource == LINE_OUT))
        return volume_param(port, resource, p, set);
    if (port) {
        if (set) return 0;
        switch (p->param) {
        case AL_TYPE: p->value.i = AL_OUTPUT_PORT_TYPE; break;
        case AL_CHANNELS: p->value.i = output->channels; break;
        case AL_RESOURCE: p->value.i = resource; break;
        case AL_NAME:
        case AL_LABEL: text = port->name; break;
        default: return 0;
        }
        goto result;
    }
    if (!dev && resource != AL_SYSTEM && resource != MASTER &&
        resource != LINE_OUT) return 0;
    if (set) {
        const unsigned *r;
        unsigned hz = (unsigned)(p->value.ll >> 32);
        if (dev && p->param == AL_MASTER_CLOCK &&
            (p->value.i == AL_CRYSTAL_MCLK_TYPE || p->value.i == MASTER)) {
            p->sizeOut = 1;
            return 0;
        }
        if (!dev || p->param != AL_RATE) return 0;
        for (r = output->rates; *r && *r != hz; ++r) {}
        if ((unsigned)p->value.ll || !*r) {
            p->sizeOut = AL_INVALID_VALUE;
            return 0;
        }
        if (active && hz != rate) return EBUSY;
        rate = hz;
        p->sizeOut = 1;
        return 0;
    }
    switch (p->param) {
    case AL_RESOURCE: p->value.i = dev ? OUTPUT : resource; break;
    case AL_INTERFACE: p->value.i = LINE_OUT; break;
    case AL_CHANNELS: p->value.i = output->channels; break;
    case AL_PORT_COUNT: p->value.i = active; break;
    case AL_MAX_PORTS:
    case AL_MAX_SETSIZE: p->value.i = IP64_AUDIO_PORTS; break;
    case AL_UNUSED_PORTS:
        p->value.i = 0;
        for (i = 0; i < IP64_AUDIO_PORTS; ++i)
            p->value.i += available(&ports[i]);
        break;
    case AL_GAIN_REF: p->value.i = AL_REF_NONE; break;
    case AL_WORDSIZE: p->value.i = 16; break;
    case AL_DEFAULT_OUTPUT: p->value.i = OUTPUT; break;
    case AL_RATE:
        /* IRIX AL ports run on their device's clock (alResources(3dm)). */
        if (!dev && resource != MASTER) return 0;
        p->value.ll = (long long)(resource == MASTER ? output->clock() : rate) << 32;
        break;
    case AL_RATE_FRACTION_N: p->value.i = 1; break;
    case AL_RATE_FRACTION_D: p->value.i = (output->clock() + rate / 2) / rate; break;
    case AL_MASTER_CLOCK: p->value.i = MASTER; break;
    case AL_TYPE:
        p->value.i = dev ? AL_OUTPUT_DEVICE_TYPE : resource == LINE_OUT ? AL_LINE_IF_TYPE :
                   resource == MASTER ? AL_CRYSTAL_MCLK_TYPE : AL_SYSTEM_TYPE;
        break;
    case AL_NAME:
        text = dev ? output->name : resource == LINE_OUT ? "LineOut" :
               resource == MASTER ? "MCLK" : "System";
        break;
    case AL_LABEL:
        text = dev ? output->label : resource == LINE_OUT ? output->connector :
               resource == MASTER ? "Master Clock" : "System";
        break;
    default: return 0;
    }
result:
    if (text) {
        len = strlen(text) + 1;
        /* sizeOut always reports the space needed, including the NUL. */
        if (p->sizeIn > 0 &&
            copyout((void *)text, p->value.ptr, MIN(len, p->sizeIn))) return EFAULT;
        p->sizeOut = len;
    } else p->sizeOut = 1;
    return 0;
}

static int
params(ALpv *list, int set, int *rval)
{
    int i, n, resource, error;
    ALpv p;
    if (copyin(list, &p, sizeof(p))) return EFAULT;
    n = p.param;
    if (n < 2 || n > AL_MAX_PBUFSIZE + 2) return EINVAL;
    if (copyin(list+1, &p, sizeof(p))) return EFAULT;
    if (p.param != AL_RESOURCE) return EINVAL;
    resource = p.value.i;
    *rval = 0;
    for (i = 2; i < n; ++i) {
        if (copyin(list+i, &p, sizeof(p))) return EFAULT;
        error = parameter(resource, &p, set);
        if (error) return error;
        if (p.sizeOut > 0) ++*rval;
        if (copyout(&p, list+i, sizeof(p))) return EFAULT;
    }
    return 0;
}

/* Use the same rate list for discovery and validation. No rate table
 * or device identifiers are embedded in the Audio Library. */
static int
describe(ALparamInfo *info)
{
    const unsigned *r;
    unsigned diff, low, high;
    int dev = is_output(info->resource);
    info->valueType = AL_SCALAR_VAL;
    info->maxElems = 1;
    info->operations = AL_GET_OP;
    if (member(info->resource, info->param)) {
        info->elementType = AL_RESOURCE_ELEM;
        info->operations |= AL_QUERY_OP;
        if (info->param == AL_DEVICES) {
            info->operations = AL_QUERY_OP;
            info->valueType = AL_SET_VAL;
            strcpy(info->name, "devices");
        } else if (info->param == AL_INTERFACE) {
            info->initial.i = LINE_OUT;
            strcpy(info->name, "interface");
        } else {
            info->initial.i = MASTER;
            info->operations |= AL_SET_OP;
            strcpy(info->name, "master clock");
        }
        return 0;
    }
    if (info->param == AL_PORTS && (dev || info->resource == AL_SYSTEM)) {
        strcpy(info->name, "ports");
        info->elementType = AL_RESOURCE_ELEM;
        info->valueType = AL_SET_VAL;
        info->maxElems = IP64_AUDIO_PORTS;
        info->operations = AL_QUERY_OP;
        return 0;
    }
    if (!dev && !by_id(info->resource) && info->resource != LINE_OUT) return EINVAL;
    if (info->param == AL_GAIN) {
        strcpy(info->name, "gain");
        info->elementType = AL_FIXED_ELEM;
        info->valueType = AL_VECTOR_VAL;
        info->maxElems = 2;
        info->operations |= AL_SET_OP;
        info->min.ll = DB_MIN;
        info->minDelta.ll = info->maxDelta.ll = DB_STEP;
        info->specialVals = AL_NO_CHANGE_BIT | AL_NEG_INFINITY_BIT;
        return 0;
    }
    if (info->param == AL_MUTE) {
        strcpy(info->name, "mute");
        info->elementType = AL_INT32_ELEM;
        info->operations |= AL_SET_OP;
        info->max.i = info->minDelta.i = info->maxDelta.i = 1;
        return 0;
    }
    if (info->param == AL_CHANNELS) {
        strcpy(info->name, "channels");
        info->elementType = AL_INT32_ELEM;
        info->min.i = info->max.i = info->initial.i = output->channels;
        return 0;
    }
    if (!dev || info->param != AL_RATE) return EINVAL;
    strcpy(info->name, "rate");
    info->elementType = AL_FIXED_ELEM;
    info->operations |= AL_SET_OP;
    info->initial.ll = (long long)output->default_rate << 32;
    r = output->rates;
    info->min.ll = (long long)*r << 32;
    low = high = 0;
    for (; r[1]; ++r) {
        diff = r[1] - r[0];
        if (!low || diff < low) low = diff;
        if (diff > high) high = diff;
    }
    info->max.ll = (long long)*r << 32;
    info->minDelta.ll = (long long)low << 32;
    info->maxDelta.ll = (long long)high << 32;
    return 0;
}

static int
resources(int cmd, void *arg, int *rval)
{
    hdsp_getresource_t lookup;
    ALparamInfo info;
    hdsp_queryset_t query;
    ALvalue result[IP64_AUDIO_PORTS];
    int i, count;
    switch (cmd) {
    case HDSP_GET_RES_BY_NAME:
        if (copyin(arg, &lookup, sizeof(lookup))) return EFAULT;
        lookup.name[sizeof(lookup.name)-1] = 0;
        lookup.nres = 0;
        if (!strcmp(lookup.name, output->name) ||
            !strcmp(lookup.name, output->label))
            lookup.resources[lookup.nres++] = OUTPUT;
        else if (!strcmp(lookup.name, "LineOut") ||
                 !strcmp(lookup.name, output->connector))
            lookup.resources[lookup.nres++] = LINE_OUT;
        else if (!strcmp(lookup.name, "MCLK"))
            lookup.resources[lookup.nres++] = MASTER;
        for (i = 0; i < IP64_AUDIO_PORTS; ++i)
            if (ports[i].resource && !strcmp(lookup.name, ports[i].name))
                lookup.resources[lookup.nres++] = ports[i].resource;
        return copyout(&lookup, arg, sizeof(lookup)) ? EFAULT : 0;
    case HDSP_GET_PARAM_INFO:
        bzero(&info, sizeof(info));
        if (copyin(arg, &info, 2*sizeof(int))) return EFAULT;
        if (describe(&info)) return EINVAL;
        return copyout(&info, arg, sizeof(info)) ? EFAULT : 0;
    case HDSP_QUERY_VALUES:
        if (copyin(arg, &query, sizeof(query))) return EFAULT;
        if (query.setsize < 0) return EINVAL;
        bzero(result, sizeof(result));
        if (query.param == AL_PORTS && (query.res == AL_SYSTEM || is_output(query.res))) {
            count = 0;
            for (i = 0; i < IP64_AUDIO_PORTS; ++i)
                if (ports[i].resource) result[count++].i = ports[i].resource;
        } else {
            result[0].i = member(query.res, query.param);
            if (!result[0].i) return EINVAL;
            count = 1;
        }
        i = MIN(count, query.setsize);
        if (i && copyout(result, query.set.ptr, i * sizeof(ALvalue))) return EFAULT;
        *rval = count;
        return 0;
    }
    return ENOTTY;
}

/* Never use a user-provided index as an address. Only the kernel
 * advances head, and only once AI has retired the corresponding DMA. */
static unsigned
filled(struct playback *p)
{
    unsigned tail = p->ring->tail;
    if (tail >= p->slots || (tail & 1)) return 0;
    return tail >= p->head ? tail - p->head : tail + p->slots - p->head;
}

struct source {
    const volatile int *data;
    unsigned pos, slots, frames, gain[2];
};

static unsigned
combine(unsigned a, unsigned b)
{
    if (a == UNITY) return b;
    if (b == UNITY) return a;
    return (a * b + 32768) >> 16;
}

static int
scaled(int sample, unsigned gain)
{
    int hi, lo;
    /* Ignore bits above bit 23 even for raw /dev/hdsp mappings. */
    sample = (int)((unsigned)sample << 8) >> 8;
    if (gain == UNITY) return sample;
    if (!gain) return 0;
    /* Split the 24-bit input at the AI sample boundary. Both products
     * and their aligned sum fit in signed 32 bits for gain <= 1. This
     * avoids o32 helper calls for a 64-bit product on every channel. */
    hi = (sample >> 8) * (int)gain;
    lo = (sample & 255) * (int)gain;
    return (hi + (lo >> 8)) >> 8;
}

static unsigned
clip(int sample)
{
    if (sample >= 8388608) return 0x7fff;
    if (sample < -8388608) return 0x8000;
    return ((unsigned)sample >> 8) & 0xffff;
}

/* Accumulate signed 24-bit PCM in 32 bits, then saturate exactly once.
 * An idle or short port contributes silence, with no change to the gain
 * or playback position of any other port. */
static void
mix(struct source *src, int count, unsigned frames)
{
    struct source *s;
    unsigned i, j, *buf = output->buffer();
    int left, right;
    if (count == 1 && src->gain[0] == UNITY && src->gain[1] == UNITY) {
        for (i = 0; i < frames; ++i) {
            unsigned l = (unsigned)src->data[src->pos] >> 8;
            unsigned r = (unsigned)src->data[src->pos+1] >> 8;
            buf[i] = (l << 16) | (r & 0xffff);
            src->pos += 2;
            if (src->pos == src->slots) src->pos = 0;
        }
    } else {
        for (i = 0; i < frames; ++i) {
            left = right = 0;
            for (j = 0; j < count; ++j) {
                s = &src[j];
                if (i >= s->frames) continue;
                left += scaled(s->data[s->pos], s->gain[0]);
                right += scaled(s->data[s->pos+1], s->gain[1]);
                s->pos += 2;
                if (s->pos == s->slots) s->pos = 0;
            }
            buf[i] = (clip(left) << 16) | clip(right);
        }
    }
    output->submit(frames);
}

/* A timer also notices writers after an idle period. AI interrupts
 * signal FIFO space and need not correspond to completed transfers. */
static void
service(void *unused)
{
    struct source src[IP64_AUDIO_PORTS], *s;
    struct playback *p;
    unsigned queued[IP64_AUDIO_PORTS], busy, longest = 0, frames, n;
    int i, count, idle = !pending, full = 0;
    if (!active) return;
    busy = output->queued();
    while (pending > busy) {
        for (i = 0; i < IP64_AUDIO_PORTS; ++i) {
            p = &ports[i];
            if (!p->resource) continue;
            n = p->lengths[0];
            p->lengths[0] = p->lengths[1];
            p->lengths[1] = 0;
            if (!n) continue;
            p->head += n;
            if (p->head >= p->slots) p->head -= p->slots;
            p->posted -= n;
            p->ring->head = p->head;
            pollwakeup(&p->waiters, POLLOUT);
        }
        --pending;
    }
    for (i = 0; i < IP64_AUDIO_PORTS; ++i) {
        p = &ports[i];
        if (!p->resource) continue;
        n = filled(p);
        if (n + 2 == p->slots) full = 1;
        queued[i] = n > p->posted ? (n - p->posted) / 2 : 0;
        if (queued[i] > longest) longest = queued[i];
    }
    if (idle && longest && !full && priming * rate < output->block_frames * HZ &&
        longest < 2 * output->block_frames) {
        ++priming;
        timer = timeout(service, 0, 1);
        return;
    }
    priming = 0;
    while (pending < 2 && longest) {
        frames = MIN(longest, output->block_frames);
        count = 0;
        for (i = 0; i < IP64_AUDIO_PORTS; ++i) {
            p = &ports[i];
            if (!p->resource) continue;
            n = MIN(frames, queued[i]);
            p->lengths[pending] = 2 * n;
            if (!n) continue;
            s = &src[count++];
            s->frames = n;
            s->slots = p->slots;
            s->pos = p->head + p->posted;
            if (s->pos >= s->slots) s->pos -= s->slots;
            s->data = (const volatile int *)(p->ring + 1);
            if (p->volume.mute || master_volume.mute)
                s->gain[0] = s->gain[1] = 0;
            else {
                s->gain[0] = combine(p->volume.scale[0], master_volume.scale[0]);
                s->gain[1] = combine(p->volume.scale[1], master_volume.scale[1]);
            }
            queued[i] -= n;
            p->posted += 2 * n;
        }
        mix(src, count, frames);
        ++pending;
        longest -= frames;
    }
    timer = timeout(service, 0, 1);
}

static void
stop_port(struct playback *p)
{
    if (!p->resource) return;
    p->resource = 0;
    /* The output pages contain copies, never references into this ring.
     * Forget its shares of pending DMAs before the minor can be reused. */
    p->lengths[0] = p->lengths[1] = 0;
    p->posted = 0;
    if (--active) return;
    stopping = 1;
    untimeout(timer);
    output->stop();
    stopping = 0;
}

int
kdspopen(dev_t *dev, int flags, int otype, cred_t *cr)
{
    struct playback *p = by_dev(*dev);
    if (!p) return 0;
    if (!(flags & FWRITE)) return EACCES;
    if (!available(p)) return EBUSY;
    p->opened = 1;
    p->name[0] = 0;
    reset_volume(&p->volume);
    return 0;
}

int
kdspclose(dev_t dev, int flags, int otype, cred_t *cr)
{
    struct playback *p = by_dev(dev);
    if (p) {
        stop_port(p);
        p->opened = 0;
    }
    return 0;
}

int
kdspmap(dev_t dev, vhandl_t *vt, off_t off, int len, int prot)
{
    int error;
    unsigned pages;
    struct playback *p = by_dev(dev);
    if (!p || off || len <= sizeof(rbheader_t) || len > IP64_RB_BYTES || len % 4)
        return EINVAL;
    if (p->ring) return EBUSY;
    /* Match the user mapping's D-cache color, as in IRIX tserialio. */
    pages = btoc(len);
    p->ring = kvpalloc(pages, VM_NOSLEEP | VM_VACOLOR, colorof(v_getaddr(vt)));
    if (!p->ring) return ENOMEM;
    bzero((void *)p->ring, ctob(pages));
    error = v_mapphys(vt, (void *)p->ring, len);
    if (error) {
        kvpfree((void *)p->ring, pages);
        p->ring = 0;
    } else {
        p->slots = len / 4 - RBHEADER_SIZE;
        p->mapping = v_gethandle(vt);
    }
    return error;
}

int
kdspunmap(dev_t dev, vhandl_t *vt)
{
    struct playback *p = by_dev(dev);
    if (!p || !p->ring || p->mapping != v_gethandle(vt)) return EINVAL;
    stop_port(p);
    kvpfree((void *)p->ring, btoc((p->slots + RBHEADER_SIZE) * 4));
    p->ring = 0;
    return 0;
}

int
kdspioctl(dev_t dev, int cmd, void *arg, int flags, cred_t *cr, int *rval)
{
    int minor_id, error;
    struct playback *p;
    hdsp_setrbinfo_t info;
    hdsp_acquireaudiorb_t ac;

    switch (cmd) {
    case HDSP_FIND_MINOR:
        for (minor_id = 1; minor_id <= IP64_AUDIO_PORTS; ++minor_id)
            if (available(&ports[minor_id-1]))
                return copyout(&minor_id, arg, sizeof(minor_id)) ? EFAULT : 0;
        return EBUSY;
    case HDSP_GET_PARAMS:
    case HDSP_SET_PARAMS:
        return params(arg, cmd == HDSP_SET_PARAMS, rval);
    case HDSP_QUERY_VALUES:
    case HDSP_GET_RES_BY_NAME:
    case HDSP_GET_PARAM_INFO:
        return resources(cmd, arg, rval);
    }
    p = by_dev(dev);
    if (!p) return ENOTTY;
    switch (cmd) {
    case HDSP_GET_RESOURCE:
        if (!p->resource) return EINVAL;
        return copyout(&p->resource, arg, sizeof(int)) ? EFAULT : 0;
    case HDSP_SET_RB_FORMAT: return arg ? EINVAL : 0;
    case HDSP_SET_RB_TYPE:
        return !p->resource && (unsigned)arg == output->channels ? 0 : EINVAL;
    case HDSP_SET_RB_INFO:
        if (copyin(arg, &info, sizeof(info))) return EFAULT;
        bcopy(info.name, p->name, sizeof(p->name));
        p->name[sizeof(p->name)-1] = 0;
        return 0;
    case HDSP_SET_DEVICE: return is_output((int)arg) ? 0 : EINVAL;
    case HDSP_ACQUIRE_AUDIO_RB:
        if (copyin(arg, &ac, sizeof(ac))) return EFAULT;
        if (!p->ring || p->resource || ac.direction != HRB_FROMMIPS ||
            ac.nlocs != p->slots + RBHEADER_SIZE || p->slots % 2 || p->slots <= 2)
            return EINVAL;
        if (stopping) return EBUSY;
        if (!active) {
            error = output->start(rate);
            if (error) return error;
            pending = priming = 0;
        }
        p->ring->head = p->head = p->posted = 0;
        p->lengths[0] = p->lengths[1] = 0;
        p->resource = next_id++;
        if (next_id == AL_PARAM_BIT) next_id = PLAYBACK;
        if (++active == 1) timer = timeout(service, 0, 1);
        return 0;
    default: return ENOTTY;
    }
}

int
kdsppoll(dev_t dev, short events, int anyyet, short *revents,
         struct pollhead **phpp, unsigned int *genp)
{
    struct playback *p = by_dev(dev);
    unsigned count;
    *revents = 0;
    if (!p || !p->resource) {
        *revents = POLLERR;
        return 0;
    }
    *genp = POLLGEN(&p->waiters);
    count = filled(p);
    if (count + 2 < p->slots &&
        (!p->ring->fillpt || count < (unsigned)p->ring->fillpt))
        *revents = events & (POLLOUT | POLLWRNORM);
    if (!*revents && !anyyet) *phpp = &p->waiters;
    return 0;
}
