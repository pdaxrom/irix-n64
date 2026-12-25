/* IRIX o32 Audio Library output ports. All public sizes are in frames.
 * The HDSP ring contains pairs of signed 24-bit samples in 32-bit words. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

#define MAX_FRAMES ((IP64_RB_BYTES / 4 - RBHEADER_SIZE) / 2 - 1)
static const struct _ALconfig defaults = {
    50000, AL_STEREO, AL_SAMPLE_16, AL_SAMPFMT_TWOSCOMP, AL_DEFAULT_OUTPUT, 1, 1.0
};

ALconfig
alNewConfig(void)
{
    ALconfig c = malloc(sizeof(*c));
    if (c) *c = defaults;
    else al_failure(AL_BAD_OUT_OF_MEM);
    return c;
}

int
alFreeConfig(ALconfig c)
{
    if (!c) return al_failure(AL_BAD_CONFIG);
    free(c);
    return 0;
}

ALconfig
alGetConfig(ALport p)
{
    ALconfig c;
    if (!p) {
        al_failure(AL_BAD_PORT);
        return 0;
    }
    c = alNewConfig();
    if (c) *c = p->config;
    return c;
}

int
alSetConfig(ALport p, ALconfig c)
{
    if (!p) return al_failure(AL_BAD_PORT);
    if (!c) return al_failure(AL_BAD_CONFIG);
    if (p->config.device != c->device) return al_failure(AL_BAD_DEVICE);
    if (p->config.frames != c->frames) return al_failure(AL_BAD_QSIZE);
    if (p->config.channels != c->channels) return al_failure(AL_BAD_CHANNELS);
    p->config = *c;
    return 0;
}

#define CONFIG_INT(Name, field, valid, error) \
int alGet##Name(ALconfig c) { \
    return c ? c->field : al_failure(AL_BAD_CONFIG); \
} \
int alSet##Name(ALconfig c, int v) { \
    if (!c) return al_failure(AL_BAD_CONFIG); \
    if (!(valid)) return al_failure(error); \
    c->field = v; \
    return 0; \
}

CONFIG_INT(Channels, channels, v == AL_MONO || v == AL_STEREO, AL_BAD_CHANNELS)
CONFIG_INT(QueueSize, frames, v > 0 && v <= MAX_FRAMES, AL_BAD_QSIZE)
CONFIG_INT(Width, width, v == AL_SAMPLE_8 || v == AL_SAMPLE_16 || v == AL_SAMPLE_24, AL_BAD_WIDTH)
CONFIG_INT(SampFmt, format, v == AL_SAMPFMT_TWOSCOMP ||
           v == AL_SAMPFMT_FLOAT || v == AL_SAMPFMT_DOUBLE, AL_BAD_SAMPFMT)
CONFIG_INT(Limiting, limit, v == 0 || v == 1, AL_BAD_PARAM)
CONFIG_INT(Device, device, v > 0, AL_BAD_DEVICE)

double
alGetFloatMax(ALconfig c)
{
    if (c) return c->maximum;
    al_failure(AL_BAD_CONFIG);
    return 0;
}

int
alSetFloatMax(ALconfig c, double value)
{
    if (!c) return al_failure(AL_BAD_CONFIG);
    if (!(value > 0)) return al_failure(AL_BAD_FLOATMAX);
    c->maximum = value;
    return 0;
}

static void
release(ALport p)
{
    if (p->ring != MAP_FAILED) munmap((void *)p->ring, p->bytes);
    if (p->fd >= 0) close(p->fd);
    free(p);
}

ALport
alOpenPort(const char *name, const char *direction, ALconfig config)
{
    hdsp_acquireaudiorb_t ac;
    hdsp_setrbinfo_t info;
    char path[48];
    int i, minor_id, error = AL_BAD_DEVICE_ACCESS;
    ALport p;

    if (!direction || strcmp(direction, "w")) {
        al_failure(AL_BAD_DIRECTION);
        return 0;
    }
    p = malloc(sizeof(*p));
    if (!p) {
        al_failure(AL_BAD_OUT_OF_MEM);
        return 0;
    }
    if (config) p->config = *config;
    else p->config = defaults;
    /* Leave one frame unoccupied so head == tail always means empty. */
    p->slots = 2 * (p->config.frames + 1);
    p->bytes = (RBHEADER_SIZE + p->slots) * sizeof(int);
    p->ring = MAP_FAILED;
    /* Another process may claim this minor between discovery and open. */
    for (i = 0; i < IP64_AUDIO_PORTS; ++i) {
        if (al_control(HDSP_FIND_MINOR, &minor_id) < 0) {
            free(p);
            return 0;
        }
        sprintf(path, "/dev/hdsp/hdsp0r%d", minor_id);
        p->fd = open(path, O_RDWR);
        if (p->fd >= 0 || errno != EBUSY) break;
    }
    if (p->fd < 0) {
        if (errno == EBUSY) error = AL_BAD_NO_PORTS;
        goto fail;
    }
    fcntl(p->fd, F_SETFD, FD_CLOEXEC);
    if (ioctl(p->fd, HDSP_SET_DEVICE, p->config.device) < 0) {
        error = AL_BAD_DEVICE;
        goto fail;
    }
    memset(&info, 0, sizeof(info));
    if (name) strncpy(info.name, name, sizeof(info.name) - 1);
    if (ioctl(p->fd, HDSP_SET_RB_INFO, &info) < 0 ||
        ioctl(p->fd, HDSP_SET_RB_FORMAT, 0) < 0 ||
        ioctl(p->fd, HDSP_SET_RB_TYPE, AL_STEREO) < 0) goto fail;
    p->ring = mmap(0, p->bytes, PROT_READ | PROT_WRITE, MAP_SHARED, p->fd, 0);
    if (p->ring == MAP_FAILED) {
        if (errno == ENOMEM) error = AL_BAD_OUT_OF_MEM;
        goto fail;
    }
    ac.nlocs = RBHEADER_SIZE + p->slots;
    ac.direction = HRB_FROMMIPS;
    if (ioctl(p->fd, HDSP_ACQUIRE_AUDIO_RB, &ac) < 0) goto fail;
    alSetFillPoint(p, 0);
    return p;
fail:
    release(p);
    al_failure(error);
    return 0;
}

int
alClosePort(ALport p)
{
    if (!p) return al_failure(AL_BAD_PORT);
    release(p);
    return 0;
}

int
alGetResource(ALport p)
{
    int resource;
    if (p && ioctl(p->fd, HDSP_GET_RESOURCE, &resource) == 0) return resource;
    al_failure(AL_BAD_PORT);
    return 0;
}

int alGetFD(ALport p) { return p ? p->fd : al_failure(AL_BAD_PORT); }

int
alGetFilled(ALport p)
{
    int n;
    if (!p) return al_failure(AL_BAD_PORT);
    n = p->ring->tail - p->ring->head;
    return (n < 0 ? n + p->slots : n) / 2;
}

int
alGetFillable(ALport p)
{
    return p ? p->config.frames - alGetFilled(p) : al_failure(AL_BAD_PORT);
}

int
alGetFillPoint(ALport p)
{
    return p ? p->config.frames - p->ring->fillpt / 2 : al_failure(AL_BAD_PORT);
}

int
alSetFillPoint(ALport p, int n)
{
    if (!p) return al_failure(AL_BAD_PORT);
    if (n < 0 || n >= p->config.frames) return al_failure(AL_BAD_FILLPOINT);
    p->ring->fillpt = 2 * (p->config.frames - n);
    return 0;
}

static int
wait_space(ALport p, int need)
{
    struct pollfd fd;
    int rc, saved = p->ring->fillpt;
    fd.fd = p->fd;
    fd.events = POLLOUT;
    if (need > p->config.frames / 2) need = p->config.frames / 2;
    /* POLLOUT means strictly more than the requested number are free. */
    alSetFillPoint(p, need > 0 ? need - 1 : 0);
    do rc = poll(&fd, 1, -1); while (rc < 0 && errno == EINTR);
    p->ring->fillpt = saved;
    if (rc < 0 || !(fd.revents & POLLOUT)) return al_failure(AL_BAD_DEVICE_ACCESS);
    return 0;
}

static int
sample(ALconfig c, const void *base, int index)
{
    double value;
    if (!base) return 0;
    if (c->format == AL_SAMPFMT_TWOSCOMP) {
        if (c->width == AL_SAMPLE_8) return ((const signed char *)base)[index] * 65536;
        if (c->width == AL_SAMPLE_16) return ((const short *)base)[index] * 256;
        return (int)(((const unsigned *)base)[index] << 8) >> 8;
    }
    value = c->format == AL_SAMPFMT_FLOAT ? ((const float *)base)[index] :
                                           ((const double *)base)[index];
    if (value != value) return 0;
    if (value >= c->maximum) return 8388607;
    if (value <= -c->maximum) return -8388608;
    return (int)(value / c->maximum * 8388608.0);
}

static int
transfer(ALport p, const void *left, const void *right, int ls, int rs, int count)
{
    volatile int *data;
    int pos, n, i, j, done = 0;
    ALconfig c;
    if (!p) return al_failure(AL_BAD_PORT);
    if (count < 0) return al_failure(AL_BAD_COUNT_NEG);
    c = &p->config;
    data = (volatile int *)(p->ring + 1);
    pos = p->ring->tail;
    while (done < count) {
        n = alGetFillable(p);
        if (!n) {
            if (wait_space(p, count - done) < 0) return -1;
            continue;
        }
        if (n > count - done) n = count - done;
        /* Long writes must not start playback on a fraction of a DMA
         * buffer while the rest of the input is still faulting in. */
        if (n > 4096) n = 4096;
        for (i = 0; i < n; ++i) {
            j = i + done;
            if (left && right && c->format == AL_SAMPFMT_TWOSCOMP && c->width == AL_SAMPLE_16) {
                data[pos] = ((const short *)left)[j * ls] * 256;
                data[pos+1] = ((const short *)right)[j * rs] * 256;
            } else {
                data[pos] = sample(c, left, j * ls);
                data[pos+1] = sample(c, right, j * rs);
            }
            pos += 2;
            if (pos == p->slots) pos = 0;
        }
        /* Publish only complete interleaved frames to the KDSP timer. */
        p->ring->tail = pos;
        done += n;
    }
    return 0;
}

int
alWriteFrames(ALport p, void *buf, int count)
{
    int width, channels;
    if (!p) return al_failure(AL_BAD_PORT);
    if (!buf && count) return al_failure(AL_BAD_BUFFER_NULL);
    if (!count) return 0;
    channels = p->config.channels;
    width = p->config.format == AL_SAMPFMT_TWOSCOMP ? p->config.width :
            p->config.format == AL_SAMPFMT_FLOAT ? sizeof(float) : sizeof(double);
    return transfer(p, buf, (char *)buf + (channels-1) * width, channels, channels, count);
}

int
alWriteBuffers(ALport p, void **buf, int *stride, int count)
{
    int right;
    if (!p) return al_failure(AL_BAD_PORT);
    if (!buf) return al_failure(AL_BAD_BUFFER_NULL);
    right = p->config.channels - 1;
    return transfer(p, buf[0], buf[right], stride ? stride[0] : 1,
                    stride ? stride[right] : 1, count);
}

int alZeroFrames(ALport p, int n) { return transfer(p, 0, 0, 0, 0, n); }
