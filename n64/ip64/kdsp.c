/* IP64 KDSP. IRIX 6.5 Audio Library (o32), one interleaved PCM output.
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
static dev_t portdev;
static struct pollhead waiters;
static unsigned rate;
static int opened, active, priming;
static volatile rbheader_t *ring;
static __psunsigned_t mapping;
static unsigned slots, head, posted, pending, lengths[2];
static toid_t timer;

void
kdsp_register(const struct kdsp_output *device)
{
    vertex_hdl_t parent, master, port;
    if (hwgraph_path_add(hwgraph_root, "hdsp", &parent) != GRAPH_SUCCESS ||
        hwgraph_char_device_add(parent, "hdsp0master", "kdsp", &master) != GRAPH_SUCCESS ||
        hwgraph_char_device_add(parent, "hdsp0r1", "kdsp", &port) != GRAPH_SUCCESS)
        panic("IP64 cannot register audio");
    hwgraph_chmod(master, 0666);
    hwgraph_chmod(port, 0666);
    hwgraph_vertex_unref(parent);
    portdev = vhdl_to_dev(port);
    output = device;
    rate = device->default_rate;
    initpollhead(&waiters);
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
parameter(int resource, ALpv *p, int set)
{
    const char *text = 0;
    int len, dev = is_output(resource);
    p->sizeOut = AL_INVALID_PARAM;
    p->size2Out = 0;
    if (active && resource == PLAYBACK) {
        if (set) return 0;
        switch (p->param) {
        case AL_TYPE: p->value.i = AL_OUTPUT_PORT_TYPE; break;
        case AL_CHANNELS: p->value.i = output->channels; break;
        case AL_RESOURCE: p->value.i = PLAYBACK; break;
        case AL_RATE: p->value.ll = (long long)rate << 32; break;
        default: return 0;
        }
        p->sizeOut = 1;
        return 0;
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
    case AL_MAX_PORTS: p->value.i = 1; break;
    case AL_UNUSED_PORTS: p->value.i = !opened; break;
    case AL_RATE:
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
    if (!dev && !(active && info->resource == PLAYBACK)) return EINVAL;
    if (info->param == AL_CHANNELS) {
        strcpy(info->name, "channels");
        info->elementType = AL_INT32_ELEM;
        info->min.i = info->max.i = info->initial.i = output->channels;
        return 0;
    }
    if (info->param != AL_RATE) return EINVAL;
    strcpy(info->name, "rate");
    info->elementType = AL_FIXED_ELEM;
    if (dev) info->operations |= AL_SET_OP;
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
    ALvalue result;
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
        return copyout(&lookup, arg, sizeof(lookup)) ? EFAULT : 0;
    case HDSP_GET_PARAM_INFO:
        bzero(&info, sizeof(info));
        if (copyin(arg, &info, 2*sizeof(int))) return EFAULT;
        if (describe(&info)) return EINVAL;
        return copyout(&info, arg, sizeof(info)) ? EFAULT : 0;
    case HDSP_QUERY_VALUES:
        if (copyin(arg, &query, sizeof(query))) return EFAULT;
        result.ll = 0;
        result.i = member(query.res, query.param);
        if (!result.i || query.setsize < 0) return EINVAL;
        if (query.setsize && copyout(&result, query.set.ptr, sizeof(result)))
            return EFAULT;
        *rval = 1;
        return 0;
    }
    return ENOTTY;
}

/* Userspace owns tail. Never trust the mapped head or use a user index
 * as an address. Account in sample slots, submit in complete frames. */
static unsigned
filled(void)
{
    unsigned tail = ring->tail;
    if (tail >= slots || tail % output->channels) return 0;
    return tail >= head ? tail - head : tail + slots - head;
}

/* The producer advances tail without a syscall. Poll it even when idle.
 * An AI interrupt signals FIFO space, not necessarily a completed DMA. */
static void
service(void *unused)
{
    unsigned busy, count, pos, n;
    int wake = 0, idle = !pending;
    if (!active) return;
    busy = output->queued();
    while (pending > busy) {
        head += lengths[0];
        if (head >= slots) head -= slots;
        posted -= lengths[0];
        lengths[0] = lengths[1];
        --pending;
        ring->head = head;
        wake = 1;
    }
    count = filled();
    /* An initial partial FIFO can run dry during a page fault.
     * Prime both slots, bounded by the playback time of one DMA block.
     * Full queues, short clips past that deadline and tails never wait. */
    if (idle && count && priming * rate < output->block_frames * HZ &&
        count / output->channels < 2 * output->block_frames &&
        count + output->channels < slots) {
        ++priming;
        timer = timeout(service, 0, 1);
        return;
    }
    priming = 0;
    while (pending < 2 && count > posted) {
        pos = head + posted;
        if (pos >= slots) pos -= slots;
        n = output->submit((volatile int *)(ring + 1), slots, pos,
                           (count - posted) / output->channels);
        if (!n) break;
        lengths[pending++] = n * output->channels;
        posted += n * output->channels;
    }
    timer = timeout(service, 0, 1);
    if (wake) pollwakeup(&waiters, POLLOUT);
}

static void
stop_port(void)
{
    if (!active) return;
    active = 0;
    untimeout(timer);
    output->stop();
}

int
kdspopen(dev_t *dev, int flags, int otype, cred_t *cr)
{
    if (*dev != portdev) return 0;
    if (!(flags & FWRITE)) return EACCES;
    if (opened || ring) return EBUSY;
    opened = 1;
    return 0;
}

int
kdspclose(dev_t dev, int flags, int otype, cred_t *cr)
{
    if (dev == portdev) {
        stop_port();
        opened = 0;
    }
    return 0;
}

int
kdspmap(dev_t dev, vhandl_t *vt, off_t off, int len, int prot)
{
    int error;
    unsigned pages;
    if (dev != portdev || off || len <= sizeof(rbheader_t) || len > IP64_RB_BYTES || len % 4)
        return EINVAL;
    if (ring) return EBUSY;
    pages = btoc(len);
    /* Match the user mapping's D-cache color, as in IRIX tserialio.
     * User and kernel access the ring through different virtual aliases. */
    ring = kvpalloc(pages, VM_NOSLEEP | VM_VACOLOR, colorof(v_getaddr(vt)));
    if (!ring) return ENOMEM;
    bzero((void *)ring, ctob(pages));
    error = v_mapphys(vt, (void *)ring, len);
    if (error) {
        kvpfree((void *)ring, pages);
        ring = 0;
    } else {
        slots = len / 4 - RBHEADER_SIZE;
        mapping = v_gethandle(vt);
    }
    return error;
}

int
kdspunmap(dev_t dev, vhandl_t *vt)
{
    if (dev != portdev || !ring || mapping != v_gethandle(vt)) return EINVAL;
    stop_port();
    kvpfree((void *)ring, btoc((slots + RBHEADER_SIZE) * 4));
    ring = 0;
    return 0;
}

int
kdspioctl(dev_t dev, int cmd, void *arg, int flags, cred_t *cr, int *rval)
{
    int minor_id = 1, error, resource = PLAYBACK;
    hdsp_acquireaudiorb_t ac;
    switch (cmd) {
    case HDSP_FIND_MINOR:
        if (opened || ring) return EBUSY;
        return copyout(&minor_id, arg, sizeof(minor_id)) ? EFAULT : 0;
    case HDSP_GET_PARAMS:
    case HDSP_SET_PARAMS:
        return params(arg, cmd == HDSP_SET_PARAMS, rval);
    case HDSP_QUERY_VALUES:
    case HDSP_GET_RES_BY_NAME:
    case HDSP_GET_PARAM_INFO:
        return resources(cmd, arg, rval);
    }
    if (dev != portdev) return ENOTTY;
    switch (cmd) {
    case HDSP_GET_RESOURCE:
        if (!active) return EINVAL;
        return copyout(&resource, arg, sizeof(resource)) ? EFAULT : 0;
    case HDSP_SET_RB_FORMAT: return arg ? EINVAL : 0;
    case HDSP_SET_RB_TYPE:
        /* AL retries mono on a stereo ring and converts on the producer
         * side. A one-channel ring selects an invalid converter in AL 2. */
        return !active && (unsigned)arg == output->channels ? 0 : EINVAL;
    case HDSP_SET_RB_INFO: return 0;
    case HDSP_SET_DEVICE: return is_output((int)arg) ? 0 : EINVAL;
    case HDSP_ACQUIRE_AUDIO_RB:
        if (copyin(arg, &ac, sizeof(ac))) return EFAULT;
        if (!ring || active || ac.direction != HRB_FROMMIPS ||
            ac.nlocs != slots + RBHEADER_SIZE || slots % output->channels ||
            slots <= output->channels)
            return EINVAL;
        error = output->start(rate);
        if (error) return error;
        ring->head = head = posted = pending = 0;
        priming = 0;
        active = 1;
        timer = timeout(service, 0, 1);
        return 0;
    default: return ENOTTY;
    }
}

int
kdsppoll(dev_t dev, short events, int anyyet, short *revents,
         struct pollhead **phpp, unsigned int *genp)
{
    unsigned count;
    *revents = 0;
    if (dev != portdev || !active) {
        *revents = POLLERR;
        return 0;
    }
    *genp = POLLGEN(&waiters);
    count = filled();
    if (count + output->channels < slots &&
        (!ring->fillpt || count < (unsigned)ring->fillpt))
        *revents = events & (POLLOUT | POLLWRNORM);
    if (!*revents && !anyyet) *phpp = &waiters;
    return 0;
}
