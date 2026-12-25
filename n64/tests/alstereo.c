/* Keep the same expected DAC waveform across sample and buffer formats. */
#include <audio.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { \
    printf("AL check failed at line %d (error %d)\n", __LINE__, oserror()); \
    return 1; \
} } while (0)

static int reported;
static void report(long error, const char *fmt, ...) { reported = error; }

int
main(void)
{
    ALconfig config = ALnewconfig(), copy;
    ALport port;
    ALpv pv;
    ALparamInfo info;
    ALvalue value;
    char name[4] = { 0 };
    short samples[512], reversed[256];
    int wide[512], strides[2] = {2, -1};
    float floats[512];
    double doubles[512];
    void *channels[2];
    long query[] = {AL_OUTPUT_RATE, 0, AL_OUTPUT_COUNT, 0};
    int i, j, left;
    int device = alGetResourceByName(AL_SYSTEM, "N64AI", AL_DEVICE_TYPE);

    CHECK(device && config && ALgetqueuesize(config) == 100000);
    CHECK(alFixedToDouble(alDoubleToFixed(-2.25)) == -2.25);
    CHECK(alGetParamInfo(AL_SYSTEM, AL_DEVICES, &info) == 0);
    CHECK(info.valueType == AL_SET_VAL && (info.operations & AL_QUERY_OP));
    CHECK(alGetParamInfo(device, AL_RATE, &info) == 0 && (info.operations & AL_SET_OP));
    CHECK(alFixedToInt(info.min.ll) == 22050 && alFixedToInt(info.max.ll) == 48000);
    pv.param = AL_NAME;
    pv.value.ptr = name;
    pv.sizeIn = 3;
    CHECK(alGetParams(device, &pv, 1) == 1 && pv.sizeOut == 6);
    CHECK(name[0] == 'N' && name[1] == '6' && name[2] == '4' && name[3] == 0);
    CHECK(alQueryValues(AL_SYSTEM, AL_DEVICES, 0, 0, 0, 0) == 1);
    pv.param = AL_TYPE;
    pv.value.i = AL_INPUT_DEVICE_TYPE;
    CHECK(alQueryValues(AL_SYSTEM, AL_DEVICES, &value, 1, &pv, 1) == 0);
    pv.value.i = AL_OUTPUT_DEVICE_TYPE;
    CHECK(alQueryValues(AL_SYSTEM, AL_DEVICES, &value, 1, &pv, 1) == 1);
    CHECK(value.i == device);
    pv.param = AL_RATE;
    pv.value.ll = alIntToFixed(12345);
    CHECK(alSetParams(device, &pv, 1) == 0 && pv.sizeOut == AL_INVALID_VALUE);
    CHECK(alSetErrorHandler(report) == AL_NO_ERRORS);
    CHECK(alSetChannels(config, 3) < 0 && reported == AL_BAD_CHANNELS);
    CHECK(oserror() == AL_BAD_CHANNELS && ALseterrorhandler(AL_NO_ERRORS) == report);
    CHECK(!alOpenPort("input", "r", config) && oserror() == AL_BAD_DIRECTION);

    CHECK(ALsetchannels(config, AL_STEREO) == 0 && ALsetqueuesize(config, 8192) == 0);
    CHECK(alGetQueueSize(config) == 4096 && alSetDevice(config, device) == 0);
    port = ALopenport("IP64 stereo", "w", config);
    CHECK(port && ALgetfd(port) >= 0 && ALgetfillable(port) == 8192);
    CHECK(alQueryValues(AL_SYSTEM, AL_PORTS, &value, 1, 0, 0) == 1);
    CHECK(value.i == alGetResource(port));
    CHECK(alIsSubtype(AL_OUTPUT_PORT_TYPE, alGetResource(port)));
    CHECK(ALgetparams(AL_DEFAULT_DEVICE, query, 4) == 0);
    CHECK(query[1] == 48000 && query[3] == 1);
    CHECK(ALsetfillpoint(port, 128) == 0 && alGetFillPoint(port) == 64);
    copy = ALgetconfig(port);
    CHECK(copy && alGetDevice(copy) == device && alGetQueueSize(copy) == 4096);
    CHECK(ALfreeconfig(copy) == 0);
    CHECK(ALwritesamps(port, samples, 1) < 0 && oserror() == AL_BAD_TRANSFER_SIZE);

    for (i = 0; i < 8192; i += 256) {
        for (j = 0; j < 256; ++j) {
            samples[2*j] = (short)(i + j - 4096);
            samples[2*j+1] = (short)(8192 - i - j);
        }
        switch (i) {
        case 0:
            CHECK(ALwritesamps(port, samples, 512) == 0);
            /* This initial write covers less than one 100 Hz service tick. */
            sginap(1);
            break;
        case 256:
            for (j = 0; j < 512; ++j) wide[j] = samples[j] * 256;
            CHECK(alSetWidth(config, AL_SAMPLE_24) == 0 && alSetConfig(port, config) == 0);
            CHECK(alWriteFrames(port, wide, 256) == 0);
            break;
        case 512:
            /* A non-unit stride on the left and a reverse stride on the right. */
            for (j = 0; j < 256; ++j) reversed[255-j] = samples[2*j+1];
            channels[0] = samples;
            channels[1] = reversed + 255;
            CHECK(alSetWidth(config, AL_SAMPLE_16) == 0 && alSetConfig(port, config) == 0);
            CHECK(alWriteBuffers(port, channels, strides, 256) == 0);
            break;
        case 768:
            for (j = 0; j < 512; ++j) floats[j] = samples[j] / 32768.0;
            CHECK(alSetSampFmt(config, AL_SAMPFMT_FLOAT) == 0 && alSetConfig(port, config) == 0);
            CHECK(alWriteFrames(port, floats, 256) == 0);
            break;
        case 1024:
            for (j = 0; j < 512; ++j) doubles[j] = samples[j] / 16384.0;
            CHECK(alSetSampFmt(config, AL_SAMPFMT_DOUBLE) == 0);
            CHECK(alSetFloatMax(config, 2) == 0 && alSetConfig(port, config) == 0);
            CHECK(alWriteFrames(port, doubles, 256) == 0);
            CHECK(alSetSampFmt(config, AL_SAMPFMT_TWOSCOMP) == 0 && alSetConfig(port, config) == 0);
            break;
        default:
            CHECK(alWriteFrames(port, samples, 256) == 0);
        }
    }
    while ((left = alGetFilled(port)) > 0) sginap(1);
    CHECK(left == 0 && alGetFillable(port) == 4096 && ALgetfillpoint(port) == 128);
    CHECK(ALcloseport(port) == 0 && ALfreeconfig(config) == 0);
    puts("STEREO-OK");
    return 0;
}
