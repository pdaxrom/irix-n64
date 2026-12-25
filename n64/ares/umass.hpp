// In-memory SCSI target for the PI-level USB fixture. No host disks.
// A detach drops the write-back cache. Only SYNCHRONIZE CACHE commits it.
#include "volumes.h"
struct USBMedium {
  static constexpr unsigned block = 512;
  unsigned sectors = 8192, probes = 0;
  unsigned dirtyBegin = 0, dirtyEnd = 0;
  unsigned volumeWrites[4]{}, volumeReads[4]{};
  const char *directory = nullptr;
  static constexpr unsigned first = 273, blocks = 3;
  static constexpr unsigned page = 1024, pageBlocks = 8;
  std::vector<u8> saved, cache, data;
  enum Phase { CBW, DataIn, DataOut, CSW } phase = CBW;
  unsigned inPID = 0, outPID = 0, pos = 0, tag = 0, lba = 0, op = 0;
  unsigned luns = 0, inquiries = 0, capacities = 0, modes = 0;
  unsigned reads = 0, writes = 0, flushes = 0, rereads = 0, failures = 0;
  unsigned tailReads = 0;
  bool dirty = false, reject = false, changed = false;
  u8 lun = 0, status = 0;

  static u8 initial(unsigned i) { return u8(i * 37 + (i >> 8) + 13); }

  void partitions() {
    auto path = std::getenv("IP64_VOLUME_IMAGE");
    directory = std::getenv("IP64_VOLUME_OUTPUT");
    if (!path || !directory) fail("Missing partition fixture");
    auto file = std::fopen(path, "rb");
    sectors = TEST_USB_SECTORS;
    saved.resize(sectors * block);
    if (!file || std::fread(saved.data(), 1, saved.size(), file) != saved.size() ||
        std::fgetc(file) != EOF || std::fclose(file)) fail("Bad partition fixture");
  }

  void checkVolumes() const {
    if (!changed || !flushes) fail("Missing replug or SCSI sync");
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

  void attach() {
    if (saved.empty()) {
      saved.resize(sectors * block);
      for (unsigned i = 0; i < saved.size(); ++i) saved[i] = initial(i);
    }
    cache = saved;
    dirty = false;
    phase = CBW;
    tag = inPID = outPID = 0;
  }

  void command(const u8 *p) {
    auto le = [](const u8 *a) {
      return unsigned(a[0]) | (unsigned(a[1]) << 8) | (unsigned(a[2]) << 16) | (unsigned(a[3]) << 24);
    };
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
      if (directory) {
        unsigned i = 0;
        for (auto& v : test_volumes) {
          if (lba >= v.start && lba + count <= v.start + v.count) break;
          ++i;
        }
        if (op == 0x2a) {
          if (changed || i == 4) {
            std::fprintf(stderr, "Unexpected write LBA %u blocks %u\n", lba, count);
            fail("Write outside partition or after read-only remount");
          }
          ++volumeWrites[i];
        } else if (i < 4 && (changed || i == 2)) ++volumeReads[i];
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
      std::memcpy(saved.data() + dirtyBegin, cache.data() + dirtyBegin, dirtyEnd - dirtyBegin);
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
        probes != total || phase != CBW || dirty) fail("Incomplete SCSI probe or pending transfer");
    if (directory) return checkVolumes();
    if (!rw) {
      if (reads != probes || writes || flushes) fail("Unexpected disk I/O during enumeration");
      return;
    }
    std::fprintf(stderr, "umass reads=%u writes=%u flushes=%u rereads=%u failed=%u\n",
                 reads, writes, flushes, rereads, failures);
    if (!changed || !rereads || tailReads != 2 || writes != 2 || flushes != 2 ||
        failures != unsigned(reject))
      fail("Missing SCSI write, flush or post-reattach read");
    for (unsigned i = 0; i < saved.size(); ++i) {
      u8 expected = initial(i);
      if (i >= first*block && i < (first+blocks)*block) expected ^= 0xa5;
      if (i >= page*block && i < (page+pageBlocks)*block) expected ^= 0x5a;
      if (saved[i] != expected) fail("Unexpected byte in USB flash image");
    }
  }
};
