#include "ecm.hpp"

// N64cart USB register window and scripted CDC ECM host.
struct CartUSB {
  static constexpr unsigned ramBase = 0x1fe00000, regBase = 0x1fe10000;
  static constexpr unsigned addr = 0, main = 0x40, sie = 0x4c, status = 0x50,
                            buffers = 0x58, inte = 0x90, ints = 0x98;
  static constexpr unsigned busReset = 0x80000, setup = 0x20000;
  static constexpr unsigned irqEnable = 0x10, swap = 0x80, latch = 0x8000;
  unsigned regs[0x100 / 4]{}, ram[4096 / 4]{};
  unsigned ctl = 0, stage = 0, serviced = 0, deferred = 0;
  static constexpr unsigned configured = 20, enumeration = 24;
  EchoPeer peer;
  unsigned replyOffset = 0, inZlp = 0, outZlp = 0, outRetries = 0;
  u64 next = ~u64(0);

  bool window(unsigned pa) const {
    return (pa >= ramBase && pa < ramBase + sizeof ram) ||
           (pa >= regBase && pa < regBase + 0x4000 && (pa & 0xfff) < sizeof regs);
  }

  unsigned causes() const {
    unsigned s = regs[status / 4];
    return regs[inte / 4] & ((s & busReset ? 0x1000 : 0) |
           (s & setup ? 0x10000 : 0) | (regs[buffers / 4] ? 0x10 : 0));
  }

  bool pending() const { return (ctl & USB_ACTIVE) == USB_ACTIVE; }
  unsigned convert(unsigned v) const { return ctl & swap ? __builtin_bswap32(v) : v; }

  bool outReady() const { return ram[0x8c / 4] & 0x400; }

  void schedule() {
    if (serviced == stage && (stage < enumeration || !peer.reply.empty() || (ram[0x90 / 4] & 0x400))) {
      bool burst = peer.sent && peer.received < EchoPeer::burst && !peer.reply.empty();
      next = n::cpu.profile.cpuCycles + (burst ? 9375 : 93750);
    }
  }

  unsigned read(unsigned pa) {
    if (pa == USB_CTRL) {
      // The firmware returns the latched state, then rearms the USB IRQ.
      unsigned result = ctl;
      ctl &= ~latch;
      if (causes()) {
        if (ctl & irqEnable) ctl |= latch;
      } else if (stage > serviced) {
        serviced = stage;
        schedule();
      }
      return result;
    }
    if (pa < regBase) return convert(ram[(pa - ramBase) / 4]);
    unsigned off = pa & 0xfff;
    return convert(off == ints ? causes() : regs[off / 4]);
  }

  void write(unsigned pa, unsigned data) {
    if (pa == USB_CTRL) {
      if (data & 1) *this = CartUSB{};
      bool rearm = !(ctl & irqEnable) && (data & irqEnable);
      ctl = data;
      // The cartridge gates the RP2040 interrupt, not the USB controller.
      // An outstanding level is signalled again on NVIC re-enable.
      if (rearm && causes()) ctl |= latch;
      if ((ctl & irqEnable) && !stage && next == ~u64(0) &&
          (regs[sie / 4] & 0x10000) && (regs[main / 4] & 1))
        next = n::cpu.profile.cpuCycles + 937500;
      return;
    }
    data = convert(data);
    if (pa < regBase) {
      ram[(pa - ramBase) / 4] = data;
      if (pa == ramBase + 0x90 && stage >= enumeration) schedule();
      return;
    }
    auto& value = regs[(pa & 0xfff) / 4];
    switch (pa & 0x3000) {
    case 0: value = data; break;
    case 0x1000: value ^= data; break;
    case 0x2000: value |= data; break;
    case 0x3000: value &= ~data; break;
    }
  }

  void request(unsigned first, unsigned second) {
    // Little-endian setup packet in the controller's DPRAM.
    ram[0] = first;
    ram[1] = second;
    regs[status / 4] |= setup;
  }
  unsigned byte(unsigned offset) const {
    return (ram[offset / 4] >> (8 * (offset % 4))) & 255;
  }
  // BUFF_STATUS has two bits per endpoint, IN then OUT. For OUT the
  // controller replaces the posted capacity with the actual byte count.
  void complete(unsigned slot, unsigned len) {
    auto& control = ram[0x80 / 4 + slot];
    bool out = slot & 1;
    unsigned capacity = control & 0x3ff;
    if ((control & 0x8400) != (out ? 0x400 : 0x8400) || len > 64 ||
        (slot == 3 ? capacity != 64 : capacity != len))
      fail("Invalid USB buffer control");
    control = (control & ~0x87ff) | (out ? 0x8000 : 0) | len;
    regs[buffers / 4] |= 1u << slot;
  }
  void bulk() {
    if (!peer.reply.empty()) {
      auto& data = peer.reply;
      unsigned len = std::min<size_t>(64, data.size() - replyOffset);
      for (unsigned i = 0; i < len; ++i) {
        auto& w = ram[(0x180 + i) / 4];
        if (!(i % 4)) w = 0;
        w |= unsigned(data[replyOffset++]) << (8 * (i % 4));
      }
      // An exact multiple of 64 needs a final zero-length packet.
      if (len < 64) {
        if (!len) ++outZlp;
        data.clear();
        replyOffset = 0;
      }
      complete(3, len);
    } else {
      unsigned len = ram[0x90 / 4] & 0x3ff;
      complete(4, len);
      if (peer.packet.size() + len > 1514) fail("ECM frame too long");
      for (unsigned i = 0; i < len; ++i) peer.packet.push_back(byte(0x1c0 + i));
      if (len < 64) {
        if (!len) ++inZlp;
        peer.receive();
        peer.packet.clear();
      }
    }
  }
  void event() {
    // No available EP1 buffer means a USB NAK. Retry the same packet
    // without completing it, advancing the toggle or interrupting IRIX.
    if (stage >= enumeration && !peer.reply.empty() && !outReady()) {
      ++outRetries;
      schedule();
      return;
    }
    next = ~u64(0);
    switch (++stage) {
    case 1: regs[status / 4] |= busReset; break;
    case 2: request(0x01000680, 18 << 16); break; // GET_DESCRIPTOR
    case 3:
      if (ram[0x100 / 4] != 0x02000112 || ram[0x108 / 4] != 0x68001209)
        fail("Invalid N64cart USB device descriptor");
      complete(0, 18);
      break;
    case 4: complete(1, 0); break;
    case 5: request(0x00050500, 0); break; // SET_ADDRESS 5
    case 6:
      if (regs[addr / 4]) fail("USB address changed before status stage");
      complete(0, 0);
      break;
    case 7:
      if (regs[addr / 4] != 5) fail("USB address missing after status stage");
      request(0x02000680, 9 << 16); // Configuration header
      break;
    case 8:
      if (ram[0x100 / 4] != 0x004f0209 || byte(0x104) != 2)
        fail("Invalid USB configuration header");
      complete(0, 9);
      break;
    case 9: complete(1, 0); break;
    case 10: request(0x02000680, 79 << 16); break;
    case 11:
      if (byte(0x100 + 22) != 2 || byte(0x100 + 23) != 6 ||
          byte(0x100 + 38) != 0x0f || byte(0x100 + 39) != 3 ||
          byte(0x100 + 51) != 0x83 || byte(0x100 + 61) != 0x0a)
        fail("Invalid CDC ECM interfaces");
      complete(0, 64);
      break;
    case 12:
      if (ram[0x104 / 4] != 0x00004002 || byte(0x103) != 1 ||
          byte(0x10a) != 0x82 || byte(0x10b) != 2 || byte(0x10c) != 64)
        fail("Invalid ECM bulk endpoints");
      complete(0, 15);
      break;
    case 13: complete(1, 0); break;
    case 14: request(0x03030680, (255 << 16) | 0x0409); break; // MAC string
    case 15:
      if (byte(0x100) != 26 || byte(0x101) != 3) fail("Invalid MAC descriptor");
      for (unsigned i = 0; i < 12; ++i)
        if (byte(0x102 + i * 2) != "026400000001"[i] || byte(0x103 + i * 2))
          fail("Invalid MAC string");
      complete(0, 26);
      break;
    case 16: complete(1, 0); break;
    case 17: request(0x00010900, 0); break; // SET_CONFIGURATION 1
    case 18:
      // Enabled, interrupt per buffer, endpoint type and DPRAM offset.
      if (ram[0x0c / 4] != 0xa8000180 || ram[0x10 / 4] != 0xa80001c0 ||
          ram[0x18 / 4] != 0xac000200 || (ram[0x8c / 4] & 0x87ff) != 0x440)
        fail("Invalid ECM endpoint configuration");
      complete(0, 0);
      break;
    case 19: case 23:
      if (ram[0x200 / 4] != 0x000100a1) fail("Missing ECM link up");
      complete(6, 8);
      break;
    case configured: case enumeration:
      if (ram[0x200 / 4] != 0x00002aa1 || ram[0x208 / 4] != 12000000 ||
          ram[0x20c / 4] != 12000000) fail("Invalid ECM link speed");
      complete(6, 16);
      break;
    case 21: request(0x000c4321, 0); break; // Directed and broadcast frames
    case 22: complete(0, 0); break;
    default: bulk(); break;
    }
    if (!causes()) fail("USB interrupt masked at controller");
    if (ctl & irqEnable) ctl |= latch;
    else ++deferred;
  }
};
