// In-memory SCSI target for the PI-level USB fixture. No host disks.
// A detach drops the write-back cache. Only SYNCHRONIZE CACHE commits it.
#include "volumes.h"
struct USBMedium {
  static constexpr unsigned block = 512;
  unsigned sectors = 8192, probes = 0;
  // Insert a hole just before the backup GPT for the o32 large seek test.
  // The drive still needs only the original 47 MiB of host memory.
  unsigned gap = 0;
  unsigned dirtyBegin = 0, dirtyEnd = 0;
  unsigned volumeWrites[4]{}, volumeReads[4]{};
  unsigned mountSectors = 0, expectedFree = 0, infoLBA = 0, fatLBA = 0;
  bool mounted = false, scan = false, admin = false;
  bool rootDisk = false, readOnly = false, guard = false;
  static constexpr unsigned rootStart = 2048;
  unsigned rootBlocks = 512 * 2048, swapBlocks = 0;
  const char *directory = nullptr;
  static constexpr unsigned first = 273, blocks = 3;
  static constexpr unsigned page = 1024, pageBlocks = 8;
  std::vector<u8> saved, cache, data;
  enum Phase { CBW, DataIn, DataOut, CSW } phase = CBW;
  unsigned inPID = 0, outPID = 0, pos = 0, tag = 0, lba = 0, op = 0;
  unsigned luns = 0, inquiries = 0, capacities = 0, modes = 0;
  unsigned reads = 0, writes = 0, flushes = 0, rereads = 0, failures = 0;
  unsigned tailReads = 0, senses = 0;
  bool dirty = false, reject = false, changed = false;
  u8 lun = 0, status = 0;

  static u8 initial(unsigned i) { return u8(i * 37 + (i >> 8) + 13); }

  // A previously mounted EFS can have inode allocation hints where
  // mkfs left zeroes. Only data blocks participate in the free count.
  void rootInodeHints(bool seed) {
    auto sb = cache.data() + (rootStart + 1) * block;
    auto half = [&](unsigned i) { return unsigned(sb[i]) * 256 + sb[i+1]; };
    auto word = [&](unsigned i) { return (half(i) << 16) | half(i+2); };
    unsigned first = word(4), stride = word(8), inodes = half(12), groups = half(18);
    if (!stride || !inodes || inodes >= stride || !groups || first < 2 ||
        first >= rootBlocks || groups > (rootBlocks - first) / stride ||
        (first + groups * stride + 7) / 8 > (first - 2) * block)
      fail("Invalid EFS geometry for inode hints");
    auto bitmap = sb + block;
    for (unsigned cg = 0; cg < groups; ++cg) {
      unsigned base = first + cg * stride;
      for (unsigned b = base; b < base + inodes; ++b) {
        u8 mask = 1u << (b & 7);
        if (seed) bitmap[b >> 3] |= mask;
        else if (bitmap[b >> 3] & mask) fail("Stale EFS inode hints after efscopy");
      }
    }
  }

  void partitions() {
    auto path = std::getenv("IP64_VOLUME_IMAGE");
    directory = std::getenv("IP64_VOLUME_OUTPUT");
    if (!path || !directory) fail("Missing partition fixture");
    auto file = std::fopen(path, "rb");
    sectors = rootDisk ? rootStart + rootBlocks + swapBlocks + 2048 : TEST_USB_SECTORS;
    auto& image = rootDisk ? cache : saved;
    image.resize(sectors * block);
    if (!file || std::fread(image.data(), 1, image.size(), file) != image.size() ||
        std::fgetc(file) != EOF || std::fclose(file)) fail("Bad partition fixture");
    auto large = std::getenv("IP64_LARGE_GPT");
    if (admin && large && !std::strcmp(large, "1")) {
      gap = 12 * 1024 * 2048;
      sectors += gap;
    }
  }

  void checkVolumes() const {
    if (rootDisk) {
      std::fprintf(stderr, "USB root reads=%u writes=%u flushes=%u\n", reads, writes, flushes);
      if (!volumeReads[1] || (!readOnly && (!writes || !flushes))) fail("Missing USB root I/O");
      if (reject && (!failures || writes)) fail("Missing failed root repair");
      if (readOnly) return;
      // Publish only after the last SYNCHRONIZE CACHE and a clean halt.
      auto path = std::string(directory) + "/root.efs";
      auto file = std::fopen(path.c_str(), "wb");
      if (!file || std::fwrite(cache.data() + block*rootStart, block, rootBlocks, file) != rootBlocks ||
          std::fclose(file)) fail("Cannot save USB root");
      return;
    }
    if (!changed || !flushes) fail("Missing replug or SCSI sync");
    if (admin && !gap) {
      auto path = std::string(directory) + "/disk.img";
      auto file = std::fopen(path.c_str(), "wb");
      if (!file || std::fwrite(saved.data(), block, sectors, file) != sectors ||
          std::fclose(file)) fail("Cannot save guest GPT");
    }
    for (unsigned i = 0; i < 4; ++i) {
      auto& v = test_volumes[i];
      std::fprintf(stderr, "umass %s reads=%u writes=%u\n", v.name, volumeReads[i], volumeWrites[i]);
      if (i == 2) continue;
      if (!volumeWrites[i] || !volumeReads[i]) fail("Missing volume I/O");
      auto path = std::string(directory) + "/" + v.name;
      auto file = std::fopen(path.c_str(), "wb");
      if (!file || std::fwrite(saved.data() + block*v.start, block, v.count, file) != v.count ||
          std::fclose(file)) fail("Cannot save partition for verification");
    }
  }

  static unsigned le(const u8 *a) {
    return unsigned(a[0]) | (unsigned(a[1]) << 8) | (unsigned(a[2]) << 16) | (unsigned(a[3]) << 24);
  }

  // Faults affect only the emulated medium. Save a clean reference count
  // before injection and check the two copies published by the guest.
  void fsinfo(const std::string& scenario) {
    auto first = test_volumes[0].start;
    auto boot = cache.data() + first * block;
    auto word = [](const u8* p) { return p[0] | (unsigned(p[1]) << 8); };
    auto put = [](u8* p, unsigned v) {
      for (unsigned i = 0; i < 4; ++i) p[i] = u8(v >> (8*i));
    };
    fatLBA = first + word(boot + 14);
    infoLBA = first + word(boot + 48);
    unsigned backup = infoLBA + word(boot + 50);
    if (infoLBA <= first || backup <= infoLBA || backup >= fatLBA ||
        fatLBA >= first + test_volumes[0].count) fail("Bad FAT32 test geometry");
    auto a = cache.data() + block * infoLBA;
    auto b = cache.data() + block * backup;
    expectedFree = le(a + 488);
    if (expectedFree == 0xffffffff || std::memcmp(a + 488, b + 488, 8))
      fail("Missing or inconsistent FAT32 FSInfo on disk");
    mountSectors = 0;
    mounted = scan = false;
    if (scenario == "fsinfo-hint") {
      // The root cluster is allocated. A valid hint can still point to it.
      put(a + 492, changed ? 0xffffffff : le(boot + 44));
    } else if (scenario == "fsinfo-count") {
      for (auto p : {a, b}) put(p + 488, changed ? 0xfffffffe : 0xffffffff);
      scan = true;
    } else if (scenario == "fsinfo-backup") {
      put(a + 488, 1);
      if (changed) {
        put(b + 488, 1);
        a[508] ^= 1;  // Invalid signature despite the trailing 55 aa.
      }
      scan = true;
    } else if (scenario == "fsinfo-dirty") {
      if (changed) {
        cache[block * fatLBA + 7] &= ~8u;  // Clear FAT[1] clean shutdown.
        for (auto p : {a, b}) put(p + 488, 1);
      } else put(a + 492, 1);  // Reserved cluster.
      scan = true;
    }
  }

  void mountComplete(const std::string& line) {
    std::fprintf(stderr, "FAT32 mount %s sectors read=%u\n", changed ? "ro" : "rw", mountSectors);
    if (line.find(" free=" + std::to_string(expectedFree) + (scan ? " (scan)" : " (FSInfo)")) ==
        std::string::npos) fail("Wrong FAT32 free count or mount path");
    if (scan ? mountSectors <= 4 : mountSectors != 4) fail("Unexpected FAT32 mount I/O");
    mounted = true;
  }

  void attach(const std::string& scenario) {
    if (rootDisk) return; // One attachment per cold boot.
    if (saved.empty()) {
      saved.resize(sectors * block);
      for (unsigned i = 0; i < saved.size(); ++i) saved[i] = initial(i);
    }
    cache = saved;
    if (directory && !admin) fsinfo(scenario);
    dirty = false;
    phase = CBW;
    tag = inPID = outPID = 0;
  }

  void command(const u8 *p) {
    op = p[15];
    unsigned length = le(p + 8);
    if (le(p) != 0x43425355 || le(p+4) == tag || !le(p+4) || p[13] ||
        p[14] != (op < 0x20 ? 6 : 10) || length > 128 * 1024 ||
        p[12] != (length && op != 0x2a ? 0x80 : 0))
      fail("Bad mass storage command wrapper");
    tag = le(p+4);
    const u8 *cdb = p + 15;
    data.assign(length, 0);
    status = 0;
    pos = 0;
    switch (op) {
    case 0x03: // REQUEST SENSE after an injected WRITE(10) failure
      if (senses >= failures || length != 18 || cdb[4] != length)
        fail("Unexpected REQUEST SENSE");
      ++senses;
      data[0] = 0x70;
      data[2] = 3;  // MEDIUM ERROR
      data[7] = 10;
      data[12] = 0x0c;  // WRITE ERROR
      break;
    case 0x12: // INQUIRY
      if (length != 36 || cdb[4] != length) fail("Bad INQUIRY");
      data[1] = 0x80; data[2] = 4; data[3] = 2; data[4] = 31;
      std::memcpy(data.data()+8, "ARES    USB FLASH       1.00", 28);
      ++inquiries;
      break;
    case 0: // TEST UNIT READY
      if (length) fail("Unexpected TEST UNIT READY data");
      break;
    case 0x25: // READ CAPACITY(10)
      if (length != 8) fail("Bad READ CAPACITY");
      for (unsigned i = 0; i < 4; ++i) {
        data[3-i] = (sectors - 1) >> (8*i);
        data[7-i] = block >> (8*i);
      }
      ++capacities;
      break;
    case 0x1a: // MODE SENSE(6), caching page, WCE set
      if (cdb[2] != 8 || cdb[4] != length || length != (modes % 2 ? 24u : 4u))
        fail("Bad caching mode page request");
      data[0] = 23;
      if (length > 4) { data[4] = 8; data[5] = 18; data[6] = 4; }
      ++modes;
      break;
    case 0x28: case 0x2a: {
      lba = (unsigned(cdb[2]) << 24) | (cdb[3] << 16) | (cdb[4] << 8) | cdb[5];
      unsigned count = (cdb[7] << 8) | cdb[8];
      if (!count || lba >= sectors || count > sectors - lba || length != count * block)
        fail("Invalid SCSI sector range");
      if (!directory) std::fprintf(stderr, "umass %s(10) lba=%u blocks=%u tag=%u\n",
                   op == 0x28 ? "READ" : "WRITE", lba, count, tag);
      if (rootDisk) {
        bool partition = lba >= rootStart && lba + count <= rootStart + rootBlocks;
        bool swap = lba >= rootStart + rootBlocks && lba + count <= rootStart + rootBlocks + swapBlocks;
        if (op == 0x2a) {
          if (guard || (!partition && !swap)) fail("Unexpected USB root write");
          if (reject) { status = 1; ++failures; }
          else if (readOnly) fail("Unexpected write on read-only boot");
        }
        if (op == 0x28 && partition) ++volumeReads[1];
      } else if (directory) {
        unsigned i = 0;
        for (auto& v : test_volumes) {
          if (lba >= v.start && lba + count <= v.start + v.count) break;
          ++i;
        }
        if (op == 0x2a) {
          bool table = admin && (lba + count <= 34 || lba >= sectors - 33);
          if (changed || (i == 4 && !table)) {
            std::fprintf(stderr, "Unexpected write LBA %u blocks %u\n", lba, count);
            fail("Write outside partition or after read-only remount");
          }
          if (!admin && lba == fatLBA && le(saved.data() + block * infoLBA + 488) != 0xffffffff)
            fail("FAT update before durable FSInfo invalidation");
          if (i < 4) ++volumeWrites[i];
        } else {
          if (!mounted && i == 0) mountSectors += count;
          if (i < 4 && (changed || i == 2)) ++volumeReads[i];
        }
      }
      if (gap) {
        if (lba >= sectors - 33) lba -= gap;
        else if (lba + count > TEST_USB_SECTORS - 33) fail("Unexpected I/O in sparse GPT gap");
      }
      if (op == 0x28) {
        ++reads;
        if (!lba && count == 1) ++probes;
        if (changed && lba == first && count == blocks) ++rereads;
        if (changed && lba == sectors-258 && count == 256 && !tailReads) ++tailReads;
        if (changed && lba == sectors-2 && count == 2 && tailReads == 1) ++tailReads;
        std::memcpy(data.data(), cache.data() + lba * block, length);
      } else if (!directory) {
        if (dirty || (writes == 0 ? (lba != first || count != blocks) :
                                    (lba != page || count != pageBlocks)))
          fail("Unexpected USB write range");
        if (reject && !failures) { ++failures; status = 1; }
      }
      break;
    }
    case 0x35: // SYNCHRONIZE CACHE(10)
      if (length || !dirty) fail("Unexpected SYNCHRONIZE CACHE");
      if (!rootDisk) std::memcpy(saved.data() + dirtyBegin, cache.data() + dirtyBegin, dirtyEnd - dirtyBegin);
      dirty = false;
      ++flushes;
      if (!directory) std::fprintf(stderr, "umass SYNCHRONIZE CACHE(10) tag=%u\n", tag);
      break;
    default: fail("Unsupported SCSI command");
    }
    phase = !length ? CSW : op == 0x2a ? DataOut : DataIn;
  }

  void packet(CartUSB& usb, unsigned cmd, unsigned addr, unsigned buf) {
    bool in = phase == CSW || phase == DataIn;
    unsigned& pid = in ? inPID : outPID;
    unsigned n = phase == CBW ? 31 : phase == CSW ? 13 :
                 std::min(64u, unsigned(data.size()) - pos);
    if (addr != (in ? 3u : 2u) || cmd != (in ? 8u : 4u) ||
        buf != (0x4400 | (pid << 13) | (in ? 0 : 0x8000) | n))
      fail("Wrong bulk endpoint, packet length, direction or DATA toggle");
    pid ^= 1;
    u8 bytes[64]{};
    if (!in) for (unsigned i = 0; i < n; ++i) bytes[i] = usb.byte(0x180 + i);
    if (phase == CBW) {
      command(bytes);
    } else if (phase == CSW) {
      std::memcpy(bytes, "USBS", 4);
      for (unsigned i = 0; i < 4; ++i) bytes[4+i] = tag >> (8*i);
      bytes[12] = status;
      phase = CBW;
    } else {
      if (in) std::memcpy(bytes, data.data() + pos, n);
      else std::memcpy(data.data() + pos, bytes, n);
      pos += n;
      if (pos == data.size()) {
        if (!in && !status) {
          std::memcpy(cache.data() + lba * block, data.data(), pos);
          // One strategy write may need several WRITE(10) commands.
          dirtyBegin = dirty ? std::min(dirtyBegin, lba*block) : lba*block;
          dirtyEnd = dirty ? std::max(dirtyEnd, lba*block + pos) : lba*block + pos;
          dirty = true;
          ++writes;
        }
        phase = CSW;
      }
    }
    if (in) for (unsigned i = 0; i < n; ++i) {
      auto& w = usb.ram[(0x180+i)/4];
      if (!(i & 3)) w = 0;
      w |= unsigned(bytes[i]) << (8*(i&3));
    }
  }

  void check(unsigned total, bool rw) const {
    if (luns != total || inquiries != total || capacities != total || modes != 2*total ||
        (admin ? probes <= total : probes != total) || phase != CBW || dirty)
      fail("Incomplete SCSI probe or pending transfer");
    if (directory) return checkVolumes();
    if (!rw) {
      if (reads != probes || writes || flushes) fail("Unexpected disk I/O during enumeration");
      return;
    }
    std::fprintf(stderr, "umass reads=%u writes=%u flushes=%u rereads=%u failed=%u\n",
                 reads, writes, flushes, rereads, failures);
    if (!changed || !rereads || tailReads != 2 || writes != 2 || flushes != 2 ||
        failures != unsigned(reject) || failures != senses)
      fail("Missing SCSI write, flush or post-reattach read");
    for (unsigned i = 0; i < saved.size(); ++i) {
      u8 expected = initial(i);
      if (i >= first*block && i < (first+blocks)*block) expected ^= 0xa5;
      if (i >= page*block && i < (page+pageBlocks)*block) expected ^= 0x5a;
      if (saved[i] != expected) fail("Unexpected byte in USB flash image");
    }
  }
};
