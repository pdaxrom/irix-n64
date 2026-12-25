// Sample the running uniprocessor kernel without faulting in pages or
// evicting dirty lines. Resolve the layout from the matching kernel ELF.
struct BuildMemory {
  unsigned node = 0, offset = 0, pages = 0, zram = 0;
  unsigned leastFree = 2049, mostVar = 0;

  BuildMemory() {
    if (auto symbols = std::getenv("IP64_BUILD_MEMORY")) {
      if (std::sscanf(symbols, "%x %u %x %x", &node, &offset, &pages, &zram) < 3)
        fail("Invalid kernel memory symbols");
    }
  }

  static unsigned read(unsigned va) {
    if (va < 0x80000000 || va >= 0x80800000 || (va & 3)) fail("Bad kernel address");
    unsigned pa = va & 0x1fffffff;
    auto& line = n::cpu.dcache.line(va);
    return line.hit(pa) ? line.words[pa >> 2 & 3] : readPixel(pa, 4);
  }

  void sample() {
    unsigned free = read(read(node) + offset), var = read(pages);
    if (free > 2048 || var > 512) fail("Invalid IP64 page counts");
    if (free < leastFree) leastFree = free;
    if (var > mostVar) mostVar = var;
  }

  void report() {
    if (!node) return;
    if (leastFree > 2048 || !mostVar) fail("Missing IP64 memory samples");
    std::fprintf(stderr, "Sampled minimum free %u KiB, maximum /var backing %u KiB\n",
                 4*leastFree, 4*mostVar);
    if (zram) {
      unsigned s[10];
      for (unsigned i=0; i<10; ++i) s[i] = read(zram + i*4);
      std::fprintf(stderr, "ZRAM backing=%u KiB peak=%u KiB slots=%u peak_slots=%u "
                   "writes=%u reads=%u frees=%u failures=%u full=%u deferred=%u\n",
                   4*s[0], 4*s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9]);
    }
  }
};

// The SDK test only exchanges bytes with the guest through the UART.
// The header and payload are sent with OPOST off, including the final LF.
struct SdkTransfer {
  const char* dir = nullptr;
  std::FILE* file = nullptr;
  bool failed = false;
  unsigned left = 0;
  std::string path;

  bool payload(char c) {
    if (!left) return false;
    if (std::fputc((unsigned char)c, file) == EOF) fail("SDK ROM write failed");
    if (!--left) {
      if (std::fclose(file) || std::rename((path + ".tmp").c_str(), path.c_str()))
        fail("Cannot publish SDK ROM");
      file = nullptr;
    }
    return true;
  }

  void header(const std::string& line) {
    char name[16], extra;
    if (line == "SDK-FAILED" || line == "# SDK-FAILED") {
      failed = true;
      return;
    }
    if (!line.starts_with("SDK-ROM ")) return;
    if (std::sscanf(line.c_str(), "SDK-ROM %15s %u%c", name, &left, &extra) != 2 ||
        left < 4096 || left > 2*1024*1024 ||
        (std::strcmp(name, "bars") && std::strcmp(name, "tiles") && std::strcmp(name, "onetri")))
      fail("Bad SDK ROM header");
    path = std::string(dir) + "/" + name + ".z64";
    file = std::fopen((path + ".tmp").c_str(), "wb");
    if (!file) fail("Cannot create SDK ROM");
  }
};

// Power on the guest-built image as a regular cartridge, starting at the PIF.
static int testDemo(const char* name, const char* png) {
  bool bars = !std::strcmp(name, "bars");
  bool onetri = !std::strcmp(name, "onetri");
  if (!onetri && (!png || (!bars && std::strcmp(name, "tiles")))) fail("Expected bars or tiles and a PNG path, or onetri");
  unsigned frames = 0;
  auto& vi = n::vi.io;
  for (unsigned i = 0; i < 50000000; ++i) {
    if (n::cpu.instruction()) n::cpu.synchronize();
    if ((i & 1023) || !n::vi.active() || vi.colorDepth != 2 || vi.width != 320) continue;
    if (onetri) {
      // Without Vulkan the RDP processes commands and interrupts but does
      // not rasterize triangles. The SDK swaps only after the DP completion.
      if (vi.dramAddress == 0x100000 + 640 + (frames % 2)*320*240*2 &&
          !n::rdp.command.crashed && n::rdp.command.end && ++frames == 4) {
        std::puts("PASS onetri boot, RSP/RDP and four alternating VI buffers");
        return 0;
      }
      continue;
    }
    if (vi.dramAddress != 0x100000 + 640) continue;
    std::vector<u32> pixels(320 * 240);
    auto channel = [](u32 c) { return (c & 31) * 255 / 31; };
    const u32 colors[] = {0x0001, 0x003f, 0x07c1, 0x07ff, 0xf801, 0xf83f, 0xffc1, 0xffff};
    for (unsigned y = 0; y < 240; ++y) {
      for (unsigned x = 0; x < 320; ++x) {
        u32 p = readPixel(0x100000 + (320*y+x)*2, 2);
        u32 expected = bars ? colors[x/40] : ((x/32 + y/32) % 2 ? 0x2eff : 0x212d);
        if (p != expected) fail("Bad SDK demo pixel");
        pixels[320*y+x] = channel(p >> 11) << 16 | channel(p >> 6) << 8 | channel(p >> 1);
      }
    }
    if (!nall::Encode::PNG::RGB8(png, pixels.data(), 320*4, 320, 240)) fail("Cannot save demo PNG");
    std::printf("PASS %s boot, VI and 76800 pixels\n", name);
    return 0;
  }
  std::fprintf(stderr, "Demo timeout pc=%08x vi=%08x width=%u\n",
               u32(n::cpu.ipu.pc), unsigned(vi.dramAddress), unsigned(vi.width));
  return 1;
}
