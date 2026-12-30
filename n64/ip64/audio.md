# Audio playback on IP64

The [IRIX 6.5 images](../dev/README.md#irix-65) include `libaudio` and
`mixer`. The [Audio Library](../dev/irix65/libaudio/) sends up to four
playback ports through [KDSP](kdsp.c) to the [N64 Audio Interface](ai.c).
Output is signed 16-bit stereo on the analog AV connector. Recording and
USB audio are unsupported.

## Play a tone

Boot the 6.5 SDK image, log in as root and turn the TV volume down.
The [example](../dev/irix65/altone.c) plays a 440 Hz tone for one second.

```sh
hinv -v -c audio
cd /var
TMPDIR=/var /usr/bin/cc -32 -mips2 -old_ld -O1 -o altone /sdk/altone.c -laudio -lm
./altone
```

## Mixer

Run `mixer` to list active ports and IDs. Replace `259` with a current
ID. Reopening a port assigns a new ID.

```sh
mixer -13
mixer -p 259 -6 -12
mixer -p 259 mute
mixer -p 259 unmute
mixer 0
```

One gain sets both channels in dB. Two gains set left and right separately.
Without `-p` the command changes the master. Start at −13 dB for four
full-scale signals to avoid clipping. Muting preserves gain and drains
the queues normally.

## Application notes

* Include [dmedia/audio.h](include/dmedia/audio.h) and link with `-laudio`.
  All ports share one clock. Query `AL_RATE` on `AL_DEFAULT_OUTPUT` and
  convert samples in the application if needed. Set a different device rate
  before opening the first port.
* Use a small queue such as the example's 4096 frames on an 8 MiB console.
  `alWriteFrames` counts interleaved frames. The older `ALwritesamps` counts
  individual samples. Wait for playback to drain before closing the port.
* On the Mac run `make ares-dev65` to compile and play the example in IRIX.
  `make ares-audio` also tests the mixer and DAC output with SGI examples.
  It needs `dmedia_dev.idb` and `dmedia_dev.src`. Set `DMEDIA_DEV` to their
  common path prefix if outside `$INST_ROOT/IRIX/irix65x/devl/dist/`.
