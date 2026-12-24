// A read-only observer for one native o32 cc invocation. No guest polling
// process, kernel hooks or changes to the ROM are needed.
#include <bitset>
#include IP64_RSS_LAYOUT

struct CompilerMemory : BuildMemory {
  using Frames = std::bitset<2048>; // 8 MiB of RDRAM
  struct Stage {
    const char* name;
    bool child = true;
    unsigned rss = 0, together = 0, samples = 0;
  } stages[7] = {{"driverwrap", false}, {"driver", false}, {"cfe"}, {"uopt"}, {"ugen"}, {"as1"}, {"uld"}};
  unsigned driver = 0, driverPid = 0, kptbl = 0;
  bool kernel = true;

  CompilerMemory() {
    auto symbol = std::getenv("IP64_KPTBL");
    if (!symbol || std::sscanf(symbol, "%x", &kptbl) != 1) fail("Missing kptbl symbol");
  }

  unsigned read(unsigned va) const {
    if (va < 0xc0000000) return BuildMemory::read(va);
    unsigned pte = BuildMemory::read(BuildMemory::read(kptbl) + 4 * ((va - 0xc0000000) >> 12));
    unsigned pa = (((pte & RSS_ADDR) >> RSS_SHIFT) << 12) | (va & 4095);
    if (!(pte & RSS_VALID) || pa >= (8 << 20) || (pa & 3)) fail("Invalid K2 page table mapping");
    auto& line = n::cpu.dcache.line(va);
    return line.hit(pa) ? line.words[pa >> 2 & 3] : readPixel(pa, 4);
  }

  // Match vrecalcrss() in os/getpages.c. Also walk the o32 segment
  // tables so two mappings of a shared page count only once in the union.
  unsigned regions(unsigned pr, Frames& frames) const {
    unsigned pages = 0, count = 0;
    for (; pr; pr = read(pr + RSS_NEXT)) {
      if (++count > 2048) fail("Invalid compiler region list");
      unsigned flags = read(read(pr + RSS_REG) + RSS_FLAGS) >> 16;
      if (flags & RSS_PHYS) continue;
      unsigned valid = read(pr + RSS_NVALID);
      if (!valid) continue;
      unsigned segments = read(read(pr + RSS_PMAP) + RSS_SEGMENTS);
      unsigned first = read(pr + RSS_START) >> 12, end = first + read(pr + RSS_LENGTH);
      unsigned mapped = 0;
      for (unsigned page = first; page < end;) {
        unsigned table = read(segments + 4 * (page >> 10));
        unsigned limit = std::min(end, (page | 1023) + 1);
        if (!table) { page = limit; continue; }
        for (; page < limit; ++page) {
          unsigned pte = read(table + 4 * (page & 1023));
          if (!(pte & RSS_VALID)) continue;
          unsigned frame = (pte & RSS_ADDR) >> RSS_SHIFT;
          if (frame >= frames.size()) fail("Compiler page outside RDRAM");
          frames.set(frame);
          ++mapped;
        }
      }
      if (mapped != valid) fail("Page tables disagree with IRIX resident count");
      pages += valid;
    }
    return pages;
  }

  unsigned resident(unsigned ut, Frames& frames) const {
    unsigned pas = read(read(read(ut + RSS_VAS) + RSS_BHV) + RSS_PAS);
    unsigned shared = regions(read(pas + RSS_SHARED), frames);
    return shared + regions(read(read(ut + RSS_PPAS) + RSS_PRIVATE), frames);
  }

  void step(unsigned pc) {
    // The lists are stable at the first user instruction after each
    // page fault, syscall, interrupt or context switch.
    if (pc & 0x80000000) { kernel = true; return; }
    if (!kernel) return;
    kernel = false;
    unsigned pda = n::cpu.tlb.entry[0].physicalAddress[0];
    unsigned ut = read(0x80000000 + pda + RSS_CURRENT);
    unsigned proc = read(ut + RSS_PROC), pid = read(proc + RSS_PID);
    char name[16] = {};
    for (unsigned i = 0; i < sizeof(name) - 1; ++i) {
      name[i] = read(proc + RSS_COMM + (i & ~3u)) >> (24 - 8 * (i & 3));
      if (!name[i]) break;
    }
    if (!driver && !std::strcmp(name, "driverwrap")) {
      driver = ut;
      driverPid = pid;
    }
    if (!driver) return;
    for (auto& stage : stages) {
      if (std::strcmp(name, stage.name)) continue;
      // A forked child still looks like "driver" until exec completes.
      if (stage.child ? read(proc + RSS_PPID) != driverPid : pid != driverPid) return;
      Frames frames;
      unsigned rss = resident(ut, frames);
      if (stage.child) resident(driver, frames);
      stage.rss = std::max(stage.rss, rss);
      stage.together = std::max(stage.together, unsigned(frames.count()));
      ++stage.samples;
      return;
    }
  }

  void report() {
    BuildMemory::report();
    for (const auto& stage : stages) {
      if (!stage.rss) fail("Missing compiler stage");
      std::fprintf(stderr, "CC %-10s RSS=%u KiB with_driver=%u KiB samples=%u\n",
                   stage.name, stage.rss * 4, stage.together * 4, stage.samples);
    }
  }
};
