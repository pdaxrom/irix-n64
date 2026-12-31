// Drive the real SI and PIF paths. Read back text through VI scanout.
#include <fstream>
#include <font.h>
#include "../ip64/bootenv.h"
#include "../ip64/video.h"

struct Randnet : n::Controller {
  struct Report { unsigned first, second, flags = 0; };
  std::deque<Report> keys;
  unsigned scans = 0, leds = 0;

  void type(const std::string& s) {
    static constexpr char chars[] = "abcdefghijklmnopqrstuvwxyz0123456789 -/\r\b";
    static constexpr unsigned codes[] = {
      0xd07,0x708,0x508,0x507,0x601,0x607,0x707,0x807,0x804,0x907,0x903,0x803,0x908,
      0x808,0x704,0x604,0xc01,0x701,0xc07,0x801,0x904,0x608,0x501,0xc08,0x901,0xd08,
      0x606,0xc05,0x505,0x605,0x705,0x805,0x905,0x906,0x806,0x706,0x602,0x1004,0x702,0xd04,0xd06
    };
    for (char c : s) {
      auto key = std::strchr(chars, c);
      if (!key) fail("No Randnet test key");
      keys.push_back({codes[key - chars], 0});
      keys.push_back({});
    }
  }

  void interrupt() {
    keys.push_back({0x1107, 0x0508}); // usb2n64 left Ctrl + C
    keys.push_back({});
  }

  void symbols() {
    for (unsigned code : {0x0703, 0x0503, 0x0d05}) {
      keys.push_back({code, 0});
      keys.push_back({0, 0, 0x10}); // rollover, not a key release
      keys.push_back({code, 0});
      keys.push_back({});
      keys.push_back({code, 0x0e06}); // right Shift in the second slot
      keys.push_back({});
    }
    type("\r");
  }

  auto comm(n8 send, n8 recv, n8 input[], n8 output[]) -> n2 override {
    if (send == 1 && recv == 3 && (input[0] == 0 || input[0] == 0xff)) {
      output[0] = 0; output[1] = 2; output[2] = 0;
      return 1;
    }
    if (send != 2 || recv != 7 || input[0] != 0x13) return 0;
    ++scans;
    leds = input[1];
    Report key = keys.empty() ? Report{} : keys.front();
    if (!keys.empty()) keys.pop_front();
    output[0] = key.first >> 8;
    output[1] = key.first;
    output[2] = key.second >> 8;
    output[3] = key.second;
    output[4] = output[5] = 0;
    output[6] = key.flags;
    return 1;
  }
};

struct Consoles {
  Randnet *kbd = nullptr;
  const char *initstate = nullptr;
  std::string root, user, screen;
  unsigned phase = 0, logins = 0, catLines = 0;
  bool uartDone = false, tvRelogin = false, tvDone = false;
  bool hires = false;
  unsigned width = 320, height = 240, pitch = 340, bytes = 2, base = 0x7d8000, fields = 0;
  u8 sram[IP64_ENV_BYTES]{};

  void environment(bool writable) {
    const char *video = std::getenv("IP64_VIDEO");
    const char *depth = std::getenv("IP64_DEPTH");
    if (!video || !depth) fail("Expected IP64_VIDEO and IP64_DEPTH");
    if (!std::strcmp(depth, "32")) bytes = 4;
    else if (std::strcmp(depth, "16")) fail("Unknown test VI depth");
    if (!std::strcmp(video, "640x480")) {
      hires = true;
      width = 640;
      height = 480;
      pitch = 680;
    } else if (std::strcmp(video, "320x240")) fail("Unknown test VI mode");
    base = (0x800000 - pitch * height * bytes) & ~4095u;
    // Construct the record from the manager side in N64 SRAM byte order.
    std::memcpy(sram, IP64_ENV_MAGIC, 8);
    const char kernel[] = "kernname=/unix";
    std::memcpy(sram + 16, kernel, sizeof(kernel));
    unsigned n = sizeof(kernel) + std::sprintf((char*)sram + 16 + sizeof(kernel),
                                              "videotiming=%s%cvideodepth=%s", video, 0, depth) + 2;
    if (initstate && *initstate) {
      if (std::strcmp(initstate,"s") && std::strcmp(initstate,"2"))
        fail("Expected initstate s or 2");
      n += std::sprintf((char*)sram + 16 + n - 1, "initstate=%s", initstate) + 1;
    }
    if (writable)
      n += std::sprintf((char*)sram + 16 + n - 1, "rootrw=1") + 1;
    if (auto role = std::getenv("IP64_USBMODE")) {
      if (std::strlen(role) > 16) fail("USB mode too long");
      n += std::sprintf((char*)sram + 16 + n - 1, "usbmode=%s", role) + 1;
    }
    auto option = [&](const char *key, const char *value) {
      if (!value) return;
      if (std::strlen(value) + n + std::strlen(key) + 2 > IP64_ENV_CAPACITY) fail("Root option too long");
      n += std::sprintf((char*)sram + 16 + n - 1, "%s=%s", key, value) + 1;
    };
    option("root", std::getenv("IP64_ROOT"));
    if (!writable) option("rootrw", std::getenv("IP64_ROOTRW"));
    option("rootdelay", std::getenv("IP64_ROOTDELAY"));
    option("rootwait", std::getenv("IP64_ROOTWAIT"));
    sram[16+n-1] = 0;
    sram[10] = n >> 8;
    sram[11] = n;
    unsigned crc = ip64_env_crc32(sram + 16, n);
    for (int i = 0; i < 4; ++i) sram[12+i] = crc >> (24 - 8*i);
  }

  void attach(const char *path, bool writable) {
    environment(writable);
    std::ifstream file(path);
    std::string name;
    if (!(file >> name >> root) || name != "root" || !(file >> name >> user) ||
        name != "user" || root.size() != 8 || user.size() != 8) fail("Missing test logins");
    n::controllerPort1.allocate("Gamepad");
    auto pad = static_cast<n::Gamepad*>(n::controllerPort1.device.get());
    pad->a->setValue(1);
    n::controllerPort2.allocate("Mouse");
    auto mouse = static_cast<n::Mouse*>(n::controllerPort2.device.get());
    mouse->x->setValue(-7);
    mouse->y->setValue(-9);
    mouse->right->setValue(1);
    n::controllerPort4.device = std::make_unique<Randnet>();
    kbd = static_cast<Randnet*>(n::controllerPort4.device.get());
  }

  // Decode glyphs without reading kernel symbols or touching either cache.
  std::string text() {
    std::string result;
    for (int row = 0; row < IP64_VIDEO_ROWS(height); ++row) {
      std::string line;
      for (int col = 0; col < IP64_VIDEO_COLS(width); ++col) {
        u8 glyph[8]{};
        for (int y = 0; y < 8; ++y) {
          unsigned pixelIndex = (16 + row * 8 + y) * pitch + (pitch - width)/2 + col * 8;
          for (int x = 0; x < 8; ++x) {
            auto addr = base + (pixelIndex + x) * bytes;
            if (readPixel(addr, bytes) == (bytes == 2 ? 0xffffu : 0xffffffffu)) glyph[y] |= 128 >> x;
          }
        }
        int c = 32;
        while (c < 127 && std::memcmp(__font_data + c * 8, glyph, 8)) ++c;
        line += c == 127 ? '?' : c;
      }
      while (line.ends_with(' ')) line.pop_back();
      if (!line.empty()) result += line + "\n";
    }
    return result;
  }

  void scan() {
    if (!kbd->scans) return;
    if (n::vi.io.dramAddress == base) fields |= 1;
    if (n::vi.io.dramAddress == base + pitch * bytes) fields |= 2;
    screen = text();
    if (screen.find(user) != std::string::npos || screen.find(root) != std::string::npos)
      fail("Password echoed on TV");
    if (screen.find("uartonly") != std::string::npos) fail("UART output leaked to TV");
    if (tvDone || !kbd->keys.empty()) return;
    switch (phase) {
    case 0:
      if (!screen.ends_with(" login:\n")) return;
      if (screen != "IRIS login:\n" && !screen.ends_with("\nIRIS login:\n"))
        fail("Wrong TV hostname in getty prompt");
      kbd->type("user\r");
      break;
    case 1:
      if (!screen.ends_with("Password:\n")) return;
      kbd->type(user + "\r");
      break;
    case 2:
      if (!screen.ends_with("$\n")) return;
      kbd->type("stty -a\r");
      break;
    case 3:
      if (!screen.ends_with("$\n") || screen.find(hires ? "56 rows; 80 columns" : "26 rows; 40 columns") == std::string::npos) return;
      if (screen.find("intr = ^C;") == std::string::npos) fail("Wrong TV VINTR at login");
      kbd->type("echo tvonlx\by\r");
      break;
    case 4:
      if (!screen.ends_with("\ntvonly\n$\n")) return;
      kbd->type("n64input kbd 3\r");
      break;
    case 5:
      if (screen.find("Permission denied") == std::string::npos || !screen.ends_with("$\n")) return;
      kbd->type("ps\r");
      break;
    case 6:
      if (!screen.ends_with("$\n")) return;
      if (screen.find("tport") == std::string::npos || screen.find(" ps\n") == std::string::npos)
        fail("Unprivileged ps did not see its TV terminal");
      kbd->type("uname -a\r");
      break;
    case 7:
      if (screen.find("IRIX IRIS 6.5-IP64_O32") == std::string::npos || !screen.ends_with("$\n")) return;
      if (tvRelogin) {
        tvDone = true;
        return;
      }
      kbd->type("cat\r");
      kbd->symbols();
      break;
    case 8:
      // Wait for both the tty echo and cat's output before interrupting.
      if (!screen.ends_with("\n=+\\|\x60~\n=+\\|\x60~\n")) return;
      kbd->interrupt();
      break;
    case 9:
      // Keep both sessions open until the UART owner check has finished.
      if (!screen.ends_with("$\n") || logins < 2) return;
      kbd->type("exit\r");
      tvRelogin = true;
      phase = 0;
      return;
    default: return;
    }
    std::fprintf(stderr, "TV step %u SI scans %u\n", ++phase, kbd->scans);
  }
};
