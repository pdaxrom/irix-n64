// Tap the AI DAC before host resampling. The NTSC fixture uses the
// integral sample frequencies computed by ares from the programmed DAC.
static struct AudioTest {
  const char* path = std::getenv("IP64_AUDIO");
  static constexpr unsigned toneHz = 48681818 / 1104, stereoHz = 48681818 / 1014;
  static constexpr unsigned mixHz = 48681818 / 1521;
  unsigned mixed = 0, ramps = 0;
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
    } else if (hz == stereoHz && !mixed) {
      if (!stereo) idle = 0; // Intentional silence between two programs.
      if (l != int(stereo) - 4096 || r != 8192 - int(stereo)) ++errors;
      ++stereo;
    } else if (hz == mixHz && stereo == 8192) {
      // Only explicit drains between tests may introduce silence.
      if (!mixed || mixed == 1536 || mixed == 2048 || mixed == 2304 ||
          mixed == 2816 || mixed == 11008) idle = 0;
      int left, right;
      if (mixed < 512)       { left = 27024; right = -24976; } // four writers
      else if (mixed < 1024) { left = 32767; right = -32768; } // saturation
      else if (mixed < 1536) { left = 24000; right = -24000; }
      else if (mixed < 2048) { left = 8019; right = -4020; } // -6 and -12 dB
      else if (mixed < 2304) { left = right = 0; }
      else if (mixed < 2816) { left = 0; right = -16000; }
      else if (mixed < 11008) { left = 9000; right = -9000; } // close and reopen
      else { left = 300; right = 600; } // parent and child
      if (left != l || right != r) {
        if (!errors)
          std::fprintf(stderr, "Mix frame %u expected %d,%d got %d,%d\n", mixed, left, right, l, r);
        ++errors;
      }
      ++mixed;
    } else if (hz == stereoHz && mixed == 11264) {
      if (!ramps) idle = 0;
      // -3 dB master and -6 dB per port. Scale each voice at 24-bit
      // precision before summing, then convert to signed 16-bit PCM.
      int left = 0, right = 0, phase = ramps % 256;
      for (int i = 1; i <= 4; ++i) {
        left += ((i * 1024 + phase) * 23253) >> 8;
        right += ((-i * 2048 - phase) * 23253) >> 8;
      }
      if ((left >> 8) != l || (right >> 8) != r) {
        if (!errors)
          std::fprintf(stderr, "Ramp frame %u expected %d,%d got %d,%d\n", ramps, left >> 8, right >> 8, l, r);
        ++errors;
      }
      ++ramps;
    } else fail("Unexpected AI DAC rate or playback order");
    if (idle && !gaps)
      std::fprintf(stderr, "First AI gap of %u samples before tone=%u stereo=%u mixed=%u\n", idle, tone, stereo, mixed);
    gaps += idle;
    idle = 0;
  }

  void verify(bool interlaced) {
    std::fprintf(stderr, "AI concert_a=%u at %u Hz peak=%d cycles=%d stereo=%u at %u Hz gaps=%u errors=%u VI changes=%u\n",
                 tone, toneHz, peak, cycles, stereo, stereoHz, gaps, errors, fieldChanges);
    if (!n::vi.active() || n::vi.io.serrate != interlaced ||
        (interlaced ? fieldChanges < 290 : fieldChanges != 0))
      fail("Unexpected VI field switching during AI playback");
    std::fprintf(stderr, "AI mixer=%u at %u Hz ramps=%u at %u Hz\n", mixed, mixHz, ramps, stereoHz);
    if (tone != 220500 || peak != 32767 || cycles != 2205 || stereo != 8192 ||
        mixed != 11264 || ramps != 16384 || gaps || errors)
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
