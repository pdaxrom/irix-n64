/* AL 1 counts interleaved samples. Convert only at the API boundary. */
#include "internal.h"

ALconfig ALnewconfig(void) { return alNewConfig(); }
int ALfreeconfig(ALconfig c) { return alFreeConfig(c); }
ALconfig ALgetconfig(ALport p) { return alGetConfig(p); }
int ALsetconfig(ALport p, ALconfig c) { return alSetConfig(p, c); }
long ALgetwidth(ALconfig c) { return alGetWidth(c); }
int ALsetwidth(ALconfig c, long w) { return alSetWidth(c, w); }
long ALgetchannels(ALconfig c) { return alGetChannels(c); }
int ALsetchannels(ALconfig c, long n) { return alSetChannels(c, n); }
long ALgetsampfmt(ALconfig c) { return alGetSampFmt(c); }
int ALsetsampfmt(ALconfig c, long f) { return alSetSampFmt(c, f); }
double ALgetfloatmax(ALconfig c) { return alGetFloatMax(c); }
int ALsetfloatmax(ALconfig c, double v) { return alSetFloatMax(c, v); }
ALerrfunc ALseterrorhandler(ALerrfunc f) { return alSetErrorHandler(f); }
ALport ALopenport(const char *name, const char *dir, ALconfig c)
{
    return alOpenPort(name, dir, c);
}
int ALcloseport(ALport p) { return alClosePort(p); }
int ALgetfd(ALport p) { return alGetFD(p); }

long
ALgetqueuesize(ALconfig c)
{
    return c ? c->frames * c->channels : al_failure(AL_BAD_CONFIG);
}

int
ALsetqueuesize(ALconfig c, long samples)
{
    if (!c) return al_failure(AL_BAD_CONFIG);
    if (samples % c->channels) return al_failure(AL_BAD_QSIZE);
    return alSetQueueSize(c, samples / c->channels);
}

long ALgetfilled(ALport p)
{
    return p ? alGetFilled(p) * p->config.channels : al_failure(AL_BAD_PORT);
}

long ALgetfillable(ALport p)
{
    return p ? alGetFillable(p) * p->config.channels : al_failure(AL_BAD_PORT);
}

long ALgetfillpoint(ALport p)
{
    return p ? alGetFillPoint(p) * p->config.channels : al_failure(AL_BAD_PORT);
}

int
ALsetfillpoint(ALport p, long n)
{
    if (!p) return al_failure(AL_BAD_PORT);
    if (n % p->config.channels) return al_failure(AL_BAD_FILLPOINT);
    return alSetFillPoint(p, n / p->config.channels);
}

int
ALwritesamps(ALport p, void *samples, long n)
{
    if (!p) return al_failure(AL_BAD_PORT);
    if (n < 0) return al_failure(AL_BAD_COUNT_NEG);
    if (n % p->config.channels) return al_failure(AL_BAD_TRANSFER_SIZE);
    return alWriteFrames(p, samples, n / p->config.channels);
}

/* Map all 255 nonzero positions to the finite range reported by KDSP.
 * The old speaker controls also lift the global mute when adjusted. */
static int
speaker(int channel, long *value, int set)
{
    ALpv pv[2];
    ALfixed gain[2];
    ALparamInfo info;
    int rc;
    if (alGetParamInfo(AL_DEFAULT_OUTPUT, AL_GAIN, &info) < 0) return -1;
    pv[0].param = AL_GAIN;
    pv[0].sizeIn = 2;
    pv[0].value.ptr = gain;
    if (set) {
        if (*value < 0 || *value > 255) return al_failure(AL_BAD_PARAM);
        gain[1-channel] = AL_NO_CHANGE;
        gain[channel] = *value ? info.min.ll + (*value - 1) * info.minDelta.ll :
                                AL_NEG_INFINITY;
        pv[1].param = AL_MUTE;
        pv[1].value.i = 0;
        rc = alSetParams(AL_DEFAULT_OUTPUT, pv, 2);
        if (rc == 2) return 0;
    } else {
        rc = alGetParams(AL_DEFAULT_OUTPUT, pv, 1);
        if (rc == 1 && pv[0].sizeOut == 2 && info.minDelta.ll > 0) {
            *value = gain[channel] == AL_NEG_INFINITY ? 0 :
                     1 + (gain[channel] - info.min.ll) / info.minDelta.ll;
            return 0;
        }
    }
    return rc < 0 ? -1 : al_failure(AL_BAD_PARAM);
}

static int
legacy_params(long device, long *values, long n, int set)
{
    ALpv pv;
    int rc;
    if (device != AL_DEFAULT_DEVICE) return al_failure(AL_BAD_DEVICE);
    if (n < 0) return al_failure(AL_BAD_BUFFERLENGTH_NEG);
    if (n & 1) return al_failure(AL_BAD_BUFFERLENGTH_ODD);
    if (n && !values) return al_failure(AL_BAD_PVBUFFER);
    for (; n; n -= 2, values += 2) {
        switch (values[0]) {
        case AL_LEFT_SPEAKER_GAIN:
        case AL_RIGHT_SPEAKER_GAIN:
            if (speaker(values[0] == AL_RIGHT_SPEAKER_GAIN, values+1, set) < 0)
                return -1;
            continue;
        case AL_SPEAKER_MUTE_CTL: pv.param = AL_MUTE; break;
        case AL_OUTPUT_RATE: pv.param = AL_RATE; break;
        case AL_OUTPUT_COUNT: pv.param = AL_PORT_COUNT; break;
        case AL_UNUSED_COUNT: pv.param = AL_UNUSED_PORTS; break;
        default: return al_failure(AL_BAD_PARAM);
        }
        if (set) {
            if (pv.param == AL_RATE) pv.value.ll = alIntToFixed(values[1]);
            else if (pv.param == AL_MUTE) pv.value.i = values[1];
            else return al_failure(AL_BAD_PARAM);
            rc = alSetParams(AL_DEFAULT_OUTPUT, &pv, 1);
            if (!rc) return al_failure(AL_BAD_RATE);
        } else {
            rc = alGetParams(AL_DEFAULT_OUTPUT, &pv, 1);
            if (!rc) return al_failure(AL_BAD_PARAM);
            if (rc > 0) values[1] = pv.param == AL_RATE ?
                alFixedToInt(pv.value.ll) : pv.value.i;
        }
        if (rc < 0) return -1;
    }
    return 0;
}

int ALgetparams(long d, long *v, long n) { return legacy_params(d, v, n, 0); }
int ALsetparams(long d, long *v, long n) { return legacy_params(d, v, n, 1); }
