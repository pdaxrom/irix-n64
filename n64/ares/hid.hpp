// A multi-interface receiver, replaced with a low-speed keyboard/touchpad.
// All traffic goes over the emulated RP2040. UART only drives the test shell.
#include "../tests/hid-fixtures.h"
struct USBHID {
  bool enabled = false, direct = false, combined = false, boot = false;
  using Bytes = std::vector<u8>;
  struct Interface {
    Bytes report;
    std::deque<Bytes> queue;
    unsigned sent = 0;
    bool fetched = false;
  };
  Bytes config;
  std::vector<Interface> interfaces;
  u64 heldAt = 0;

  void attach(bool replacement) {
    combined = replacement;
    config = {9,2,0,0,0,1,0,0x80,25};
    interfaces.clear();
    auto add = [&](const auto& report, u8 protocol = 0) {
      u8 i = interfaces.size();
      config.insert(config.end(), {
        9,4,i,0,1,3,u8(protocol != 0),protocol,0,
        9,0x21,0x11,1,0,1,0x22,u8(sizeof report),0,
        7,5,u8(0x81+i),3,8,0,10});
      interfaces.push_back({Bytes(report, report + sizeof report)});
    };
    if (direct) {
      // One unnumbered 8-byte report, no Boot Protocol. The two
      // applications occupy four bytes each on the same endpoint.
      const u8 shared[] = {
        5,1, 9,6, 0xa1,1, 5,7, 0x19,224, 0x29,231, 0x15,0, 0x25,1,
        0x75,1, 0x95,8, 0x81,2, 0x19,0, 0x29,101, 0x25,101,
        0x75,8, 0x95,3, 0x81,0, 0xc0,
        5,1, 9,2, 0xa1,1, 5,9, 0x19,1, 0x29,8, 0x15,0, 0x25,1,
        0x75,1, 0x95,8, 0x81,2, 5,1, 9,48, 9,49, 9,56, 0x15,129, 0x25,127,
        0x75,8, 0x95,3, 0x81,6, 0xc0
      };
      add(shared);
    } else if (combined) add(hid_combo);
    else {
      const u8 vendor[] = {6,0,255,9,1,0xa1,1,0x75,8,0x95,8,0x81,2,0xc0};
      const u8 broken[] = {5,1,9};  // Only this interface advertises Boot.
      add(hid_keyboard);
      add(hid_mouse);
      add(vendor);
      add(hid_pad);
      add(broken, 2);
    }
    config[2] = config.size();
    config[4] = interfaces.size();
  }

  const u8* setup(unsigned request, unsigned index, unsigned length) {
    if (index >= interfaces.size()) fail("HID request to wrong interface");
    auto& iface = interfaces[index];
    if (request == 0x22000681 && length == iface.report.size()) {
      iface.fetched = true;
      return iface.report.data();
    }
    if (!length && request == 0x0a21) return nullptr;
    if (!length && request == 0x0b21 && index == 4) {
      boot = true;
      return nullptr;
    }
    fail("Unexpected HID control request");
    return nullptr;
  }

  void type() {
    auto& q = interfaces[0].queue;
    if (direct) {
      q = {{2,11,0,0,0,5,0,1}, {0,0,0,0,0,0,255,0},
           {0,12,0,0,0,0,0,0}, {0,0,0,0,1,2,0,0},
           {2,4,0,0,1,0,0,0}, {0,4,0,0,1,0,0,0}, {0,0,0,0,1,0,0,0}};
    } else if (combined) {
      q = {{1,0,8,0,0,0,0,0}, {2,1,250,0,50,0}, {1,0,0,0,0,0,0,0},
           {1,0,16,0,0,0,0,0}, {2,3,4,1,47,0}, {1,0,0,0,0,0,0,0},
           {1,128,0,0,0,0,0,0}, {1,0,0,0,0,0,0,0}};
    } else {
      // Hold U for a second report. The console must see exactly one 'u'.
      for (u8 key : {24,24,0,22,0,5,0}) q.push_back({0,0,key,0,0,0,0,0});
      interfaces[1].queue = {{5,251,7,255}};
      interfaces[3].queue = {{5,1,0x38,236,100}};
      interfaces[4].queue = {{2,1,255}};
    }
  }

  void poll(CartUSB& usb, unsigned address) {
    auto& r = usb.regs;
    auto& ram = usb.ram;
    for (unsigned slot = direct ? 1 : 2; slot <= 15; ++slot) {
      if (!(r[0x54/4] & (1u << slot))) continue;
      unsigned ep = (r[slot] >> 16) & 15;
      if (!ep || ep > interfaces.size() ||
          r[slot] != (address | ep << 16 | (combined ? 0x04000000 : 0)))
        fail("Bad HID interrupt IN target or low-speed preamble");
      auto& iface = interfaces[ep-1];
      auto& buf = ram[(0x80 + 8*slot)/4];
      if (iface.queue.empty() || !(buf & 0x400)) continue;
      // Hold Shift+A without more packets, then release Shift before A.
      if (direct && iface.sent >= 4) {
        auto now = n::cpu.profile.cpuCycles;
        if (iface.sent == 4) heldAt = now;
        else if (now - heldAt < 93750ull * (iface.sent == 5 ? 640 : 800)) continue;
      }
      unsigned base = ram[slot*2] & 0xffff;
      if (base < 0x1c0 || base + 8 > sizeof usb.ram || (base & 63) ||
          (ram[slot*2] >> 16) != 0xac09 || buf != (0x4408 | ((iface.sent & 1) << 13)))
        fail("Bad HID interrupt buffer, interval or PID");
      const auto& data = iface.queue.front();
      for (unsigned j = 0; j < data.size(); ++j) {
        auto& word = ram[(base+j)/4];
        if (!(j % 4)) word = 0;
        word |= unsigned(data[j]) << (8*(j%4));
      }
      buf = (buf & ~0x7ffu) | 0x8000 | unsigned(data.size());
      r[0x58/4] |= 1u << (2*slot);
      iface.queue.pop_front();
      ++iface.sent;
    }
  }

  void verify() const {
    if (!direct && !boot) fail("Boot fallback not selected");
    for (const auto& iface : interfaces)
      if (!iface.fetched || !iface.queue.empty()) fail("Missing HID descriptor or report");
  }

  void checkTV(const std::string& screen) const {
    const std::string prefix = direct ? "IRIS login: Hi" : "IRIS login: usbx";
    auto pos = screen.rfind(prefix);
    if (pos == std::string::npos) fail("Missing composite USB keyboard input on TV");
    auto text = screen.substr(pos + prefix.size());
    auto n = text.find_first_not_of(direct ? 'A' : 'z');
    if (n < 3 || n > 9) fail("Wrong initial keyboard repeat count");
    text.erase(0, n);
    if (direct) {
      auto lower = text.find_first_not_of('a');
      if (lower < 2 || lower > 7 || text.substr(lower) != "\n")
        fail("USB repeat missed modifier change or key release");
      std::fprintf(stderr, "USB repeat: %zu A, %zu a\n", n, lower);
    } else {
      if (text != "hid\n") fail("Stale repeat after keyboard detach or release");
      std::fprintf(stderr, "Joybus repeat: %zu z\n", n);
    }
  }

  const char* shell(unsigned step, bool& cycle) {
    if (direct) {
      if (!step) return "sleep 1; hinv -t hid\r";
      if (step != 1) fail("Unexpected direct HID prompt");
      type();
      return "sleep 1; n64input ukbd; n64input umouse; echo ARES-DONE\r";
    }
    switch (step) {
    case 0: return "sleep 1; hinv -t hid\r";
    case 1: type(); return "sleep 1; n64input list; n64input ukbd; n64input umouse; n64input umouse; n64input umouse 1; n64input ugamepad\r";
    case 2: return "if su user -c 'n64input ukbd'; then echo HID-FAILED; else echo HID-PRIVATE; fi\r";
    case 3: verify();
            // Disconnect while holding X, independently of the time spent in su.
            interfaces[0].queue.push_back({0,0,27,0,0,0,0,0});
            heldAt = n::cpu.profile.cpuCycles;
            cycle = true;
            return "sleep 1; if hinv -s -t hid || n64input umouse; then echo HID-FAILED; else echo HID-REMOVED; fi\r";
    case 4: cycle = true; return "sleep 2; hinv -t hid\r";
    case 5: if (!combined) fail("Missing keyboard/touchpad");
            type(); return "sleep 1; n64input ukbd; su user -c 'n64input umouse'; echo ARES-DONE\r";
    default: fail("Unexpected HID shell prompt"); return "";
    }
  }
};
