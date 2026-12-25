// Tap the AI DAC before host resampling. The NTSC fixture uses the
// integral sample frequencies computed by ares from the programmed DAC.
static struct AudioTest {
  const char* path = std::getenv("IP64_AUDIO");
  static constexpr unsigned toneHz = 48681818 / 1104, stereoHz = 48681818 / 1014;
  unsigned tone = 0, stereo = 0, idle = 0, gaps = 0, errors = 0;
  unsigned origin = 0, fieldChanges = 0;
  int peak = 0, last = 0, cycles = 0;
  std::vector<unsigned char> pcm;

  void sample(bool active, int l, int r, unsigned hz) {
    if (!active) {
      if (tone) ++idle;
      return;
    }
    if (hz == toneHz && !stereo) {
      if (tone && origin != n::vi.io.dramAddress) ++fieldChanges;
      origin = n::vi.io.dramAddress;
      // SGI concert_a repeats one second of 441 Hz five times.
      double phase = 2.0 * 3.141592653589793 * (tone % 100) / 100;
      if (l != r || std::abs(l + 32767 * std::sin(phase)) > 1.01) ++errors;
      if (std::abs(l) > peak) peak = std::abs(l);
      if (l > 0 && last < 0) ++cycles;
      if (l) last = l;
      if (tone >= 220500) fail("Extra AI frames");
      for (int x : {l, r}) {
        pcm.push_back(x & 255);
        pcm.push_back((x >> 8) & 255);
      }
      ++tone;
    } else if (hz == stereoHz) {
      if (!stereo) idle = 0; // Intentional silence between two programs.
      if (l != int(stereo) - 4096 || r != 8192 - int(stereo)) ++errors;
      ++stereo;
    } else fail("Unexpected AI DAC rate or playback order");
    if (idle && !gaps)
      std::fprintf(stderr, "First AI gap of %u samples before tone=%u stereo=%u\n", idle, tone, stereo);
    gaps += idle;
    idle = 0;
  }

  void verify(bool interlaced) {
    std::fprintf(stderr, "AI concert_a=%u at %u Hz peak=%d cycles=%d stereo=%u at %u Hz gaps=%u errors=%u VI changes=%u\n",
                 tone, toneHz, peak, cycles, stereo, stereoHz, gaps, errors, fieldChanges);
    if (!n::vi.active() || n::vi.io.serrate != interlaced ||
        (interlaced ? fieldChanges < 290 : fieldChanges != 0))
      fail("Unexpected VI field switching during AI playback");
    if (tone != 220500 || peak != 32767 || cycles != 2205 || stereo != 8192 || gaps || errors)
      fail("Unexpected AI playback");
    auto f = std::fopen(path, "wb");
    if (!f) fail("Cannot create AI recording");
    auto le32 = [f](unsigned v) {
      for (int i = 0; i < 4; ++i) std::fputc((v >> (8*i)) & 255, f);
    };
    std::fputs("RIFF", f); le32(36 + pcm.size());
    std::fputs("WAVEfmt ", f); le32(16); le32(1 | (2 << 16));
    le32(toneHz); le32(4 * toneHz); le32(4 | (16 << 16));
    std::fputs("data", f); le32(pcm.size());
    if (std::fwrite(pcm.data(), 1, pcm.size(), f) != pcm.size() || std::fclose(f))
      fail("Cannot save AI recording");
  }
} audio;

extern "C" void ip64AudioSample(bool active, double l, double r, unsigned hz) {
  if (audio.path) audio.sample(active, int(l * 32768), int(r * 32768), hz);
}
