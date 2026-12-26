/* Exercise the mixer through the public o32 ABI. The independent ares
 * observer checks the actual sample values and the lengths at the DAC. */
#include <audio.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { \
    printf("MIX failed at %d (error %d)\n", __LINE__, oserror()); \
    return 1; \
} } while (0)
#define OUT AL_DEFAULT_OUTPUT

static int
gain(int id, ALfixed left, ALfixed right)
{
    ALpv pv;
    ALfixed db[2];
    db[0] = left;
    db[1] = right;
    pv.param = AL_GAIN;
    pv.value.ptr = db;
    pv.sizeIn = 2;
    return alSetParams(id, &pv, 1) == 1 && pv.sizeOut == 2;
}

static int
mute(int id, int on)
{
    ALpv pv;
    pv.param = AL_MUTE;
    pv.value.i = on;
    return alSetParams(id, &pv, 1) == 1;
}

static int
drain(ALport p)
{
    int limit = 300;
    while (alGetFilled(p) > 0 && limit-- > 0) sginap(1);
    return alGetFilled(p) == 0;
}

static void
fill(short *s, int n, int l, int r)
{
    while (n--) {
        *s++ = l;
        *s++ = r;
    }
}

static short a[2*1536], b[2*1024], c[2*512], d[512];

/* Keep four scaled stereo streams busy at the maximum AI rate. Write
 * small batches in turn so none can get a whole DMA block ahead. */
static int
sustained(ALconfig cfg)
{
    ALport ports[4];
    ALpv pv;
    int i, j;
    pv.param = AL_RATE;
    pv.value.ll = alIntToFixed(48000);
    CHECK(alSetParams(OUT, &pv, 1) == 1);
    CHECK(gain(OUT, alIntToFixed(-3), alIntToFixed(-3)));
    for (i = 0; i < 4; ++i) {
        ports[i] = alOpenPort("ramp", "w", cfg);
        CHECK(ports[i] && gain(alGetResource(ports[i]),
                               alIntToFixed(-6), alIntToFixed(-6)));
        for (j = 0; j < 256; ++j) {
            a[512*i + 2*j] = (i+1)*1024 + j;
            a[512*i + 2*j + 1] = -(i+1)*2048 - j;
        }
    }
    for (j = 0; j < 64; ++j)
        for (i = 0; i < 4; ++i)
            CHECK(!alWriteFrames(ports[i], a + i*512, 256));
    for (i = 0; i < 4; ++i) CHECK(drain(ports[i]) && !alClosePort(ports[i]));
    CHECK(gain(OUT, 0, 0));
    return 0;
}

static int
independent(ALconfig cfg)
{
    int ready[2], start[2], status, child, control, id;
    ALpv state[2];
    ALport p;
    char ch, number[16];
    CHECK(pipe(ready) == 0 && pipe(start) == 0);
    child = fork();
    CHECK(child >= 0);
    if (!child) {
        close(ready[0]);
        close(start[1]);
        p = alOpenPort("child", "w", cfg);
        if (!p) _exit(1);
        fill(a, 256, 100, 200);
        if (write(ready[1], "R", 1) != 1 || read(start[0], &ch, 1) != 1 ||
            alWriteFrames(p, a, 256) || !drain(p) || alClosePort(p)) _exit(2);
        _exit(0);
    }
    close(ready[1]);
    close(start[0]);
    CHECK(read(ready[0], &ch, 1) == 1);
    id = alGetResourceByName(AL_SYSTEM, "child", AL_OUTPUT_PORT_TYPE);
    CHECK(id && mute(id, 1));
    sprintf(number, "%d", id);
    control = fork();
    CHECK(control >= 0);
    if (!control) {
        execl("/sbin/mixer", "mixer", "-p", number, "-inf", "0", (char *)0);
        _exit(3);
    }
    CHECK(waitpid(control, &status, 0) == control && status == 0);
    /* The inventory query must not take a playback slot or change mute. */
    CHECK(mute(OUT, 1));
    control = fork();
    CHECK(control >= 0);
    if (!control) {
        execl("/sbin/hinv", "hinv", "-v", "-t", "ai", (char *)0);
        _exit(4);
    }
    CHECK(waitpid(control, &status, 0) == control && status == 0);
    state[0].param = AL_PORT_COUNT;
    state[1].param = AL_MUTE;
    CHECK(alGetParams(OUT, state, 2) == 2 && state[0].value.i == 1 && state[1].value.i);
    CHECK(mute(OUT, 0));
    CHECK(mute(id, 0));
    p = alOpenPort("parent", "w", cfg);
    CHECK(p && id != alGetResource(p));
    fill(a, 256, 300, 400);
    CHECK(!alWriteFrames(p, a, 256) && write(start[1], "S", 1) == 1);
    CHECK(drain(p) && !alClosePort(p));
    CHECK(wait(&status) == child && status == 0);
    close(ready[0]);
    close(start[1]);
    return 0;
}

int
main(void)
{
    ALconfig cfg = alNewConfig();
    ALport x, y, z, w;
    ALpv pv, filter;
    ALparamInfo info;
    ALvalue ids[4];
    ALfixed db[2];
    int i, r, s, line;
    long legacy[] = {AL_LEFT_SPEAKER_GAIN, 0, AL_RIGHT_SPEAKER_GAIN, 255};
    long check[] = {AL_LEFT_SPEAKER_GAIN, -1, AL_RIGHT_SPEAKER_GAIN, -1,
                    AL_SPEAKER_MUTE_CTL, -1, AL_OUTPUT_COUNT, -1, AL_UNUSED_COUNT, -1};

    CHECK(cfg && !alSetQueueSize(cfg, 4096));
    pv.param = AL_RATE;
    pv.value.ll = alIntToFixed(32000);
    CHECK(alSetParams(OUT, &pv, 1) == 1);
    pv.param = AL_INTERFACE;
    CHECK(alGetParams(OUT, &pv, 1) == 1);
    line = pv.value.i;
    x = alOpenPort("first", "w", cfg);
    y = alOpenPort("second", "w", cfg);
    z = alOpenPort("third", "w", cfg);
    CHECK(x && y && z && !alSetChannels(cfg, AL_MONO));
    w = alOpenPort("mono", "w", cfg);
    CHECK(w && !alOpenPort("busy", "w", cfg) && oserror() == AL_BAD_NO_PORTS);
    CHECK(!alSetChannels(cfg, AL_STEREO));
    r = alGetResource(x);
    s = alGetResource(y);
    CHECK(r && s && r != s);
    CHECK(alGetResourceByName(AL_SYSTEM, "second", AL_PORT_TYPE) == s);
    CHECK(alQueryValues(AL_SYSTEM, AL_PORTS, 0, 0, 0, 0) == 4);
    filter.param = AL_TYPE;
    filter.value.i = AL_OUTPUT_PORT_TYPE;
    ids[1].i = -1;
    CHECK(alQueryValues(OUT, AL_PORTS, ids, 1, &filter, 1) == 4);
    CHECK(ids[0].i == r && ids[1].i == -1);
    CHECK(!ALgetparams(AL_DEFAULT_DEVICE, check, 10) && check[7] == 4 && check[9] == 0);
    /* The sample clock belongs to the output device, shared by all four ports. */
    pv.param = AL_RATE;
    CHECK(alGetParamInfo(r, AL_RATE, &info) < 0);
    CHECK(alGetParams(r, &pv, 1) == 0 && pv.sizeOut == AL_INVALID_PARAM);
    pv.value.ll = alIntToFixed(44100);
    CHECK(alSetParams(r, &pv, 1) == 0 && pv.sizeOut == AL_INVALID_PARAM);
    CHECK(alSetParams(OUT, &pv, 1) < 0);
    CHECK(alGetParams(OUT, &pv, 1) == 1 && pv.value.ll == alIntToFixed(32000));

    /* Four, two and one live source in the same pair of DMA buffers.
     * Clipping after each add would break the cancellation in block one. */
    fill(a, 1536, 24000, -24000);
    fill(b, 1024, 18000, -18000);
    fill(c, 512, -16000, 16000);
    for (i = 0; i < 512; ++i) d[i] = 1024;
    CHECK(!alWriteFrames(x, a, 1536) && !alWriteFrames(y, b, 1024));
    CHECK(!alWriteFrames(z, c, 512) && !alWriteFrames(w, d, 512));
    CHECK(drain(x) && drain(y) && drain(z) && drain(w));
    CHECK(!alClosePort(z) && !alClosePort(w));

    CHECK(gain(line, alDoubleToFixed(-5.90), 0));
    CHECK(!gain(OUT, 0, alIntToFixed(1)));
    pv.param = AL_GAIN;
    pv.value.ptr = db;
    pv.sizeIn = 2;
    CHECK(alGetParams(OUT, &pv, 1) == 1 && db[0] == alIntToFixed(-6) && !db[1]);
    CHECK(!ALgetparams(AL_DEFAULT_DEVICE, check, 4) && check[1] == 231 && check[3] == 255);
    CHECK(gain(r, 0, alIntToFixed(-12)) && mute(s, 1));
    fill(a, 512, 16000, -16000);
    CHECK(!alWriteFrames(x, a, 512) && !alWriteFrames(y, b, 512));
    CHECK(drain(x) && drain(y));
    CHECK(mute(OUT, 1) && !alWriteFrames(x, a, 256) && drain(x));
    CHECK(!ALsetparams(AL_DEFAULT_DEVICE, legacy, 4));
    CHECK(!ALgetparams(AL_DEFAULT_DEVICE, check, 10));
    CHECK(check[1] == 0 && check[3] == 255 && !check[5] && check[7] == 2 && check[9] == 2);
    CHECK(gain(r, AL_NO_CHANGE, 0));
    CHECK(!alWriteFrames(x, a, 512) && drain(x));
    CHECK(gain(OUT, 0, AL_NO_CHANGE));

    /* Reuse a minor while its previous DMA is still being consumed.
     * The surviving writer continues through two complete queue wraps. */
    fill(a, 1536, 9000, -9000);
    CHECK(!alWriteFrames(x, a, 1024) && !alWriteFrames(y, b, 1024));
    CHECK(!alWriteFrames(x, a, 1536) && !alWriteFrames(x, a, 1536));
    for (i = 0; i < 300 && alGetFilled(x) == 4096; ++i) sginap(1);
    CHECK(i < 300 && alGetFilled(x) > 0 && !alClosePort(y));
    y = alOpenPort("replacement", "w", cfg);
    CHECK(y && alGetResource(y) != s && !mute(s, 1));
    for (i = 0; i < 4; ++i) CHECK(!alWriteFrames(x, a, 1024));
    CHECK(drain(x) && alGetFilled(y) == 0);
    CHECK(!alClosePort(x) && !alClosePort(y));
    CHECK(!independent(cfg) && !sustained(cfg) && !alFreeConfig(cfg));
    CHECK(alQueryValues(AL_SYSTEM, AL_PORTS, ids, 4, 0, 0) == 0);
    puts("MIX-OK");
    return 0;
}
