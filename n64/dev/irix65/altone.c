/* Native SDK example. Play a one-second, low-amplitude sine on the
 * default output without changing the system clock. */
#include <dmedia/audio.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <unistd.h>

int
main(void)
{
    ALpv rate;
    ALconfig config;
    ALport port;
    short samples[512], wave[1024];
    unsigned phase = 0, step;
    int hz, pos, i, n, filled;

    rate.param = AL_RATE;
    if (alGetParams(AL_DEFAULT_OUTPUT, &rate, 1) != 1) return 1;
    hz = alFixedToInt(rate.value.ll);
    if (hz <= 0) return 1;
    step = (unsigned)(440.0 * 4294967296.0 / hz + 0.5);
    for (i = 0; i < 1024; ++i)
        wave[i] = (short)(4096 * sin(6.283185307179586 * i / 1024));
    config = alNewConfig();
    if (!config || alSetChannels(config, AL_MONO) < 0 ||
        alSetQueueSize(config, 4096) < 0) return 1;
    port = alOpenPort("altone", "w", config);
    alFreeConfig(config);
    if (!port) {
        fprintf(stderr, "altone: %s\n", alGetErrorString(oserror()));
        return 1;
    }
    for (pos = 0; pos < hz; pos += n) {
        n = hz - pos;
        if (n > 512) n = 512;
        for (i = 0; i < n; ++i, phase += step)
            samples[i] = wave[phase >> 22];
        if (alWriteFrames(port, samples, n) < 0) return 1;
    }
    while ((filled = alGetFilled(port)) > 0) sginap(1);
    if (alClosePort(port) < 0 || filled < 0) return 1;
    printf("altone played %d frames\n", hz);
    return 0;
}
