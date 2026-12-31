// Headless ares frontend. The guest sees a PI device, never host file calls.
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>
#include <n64/n64.hpp>
#include <nall/encode/png.hpp>
#include "../ip64/cart.h"

namespace n = ares::Nintendo64;
static_assert(n::Accuracy::CPU::Interpreter && n::Accuracy::RSP::Interpreter);

static void fail(const char* message) {
  std::fprintf(stderr, "%s\n", message);
  std::exit(2);
}

#include "audio.hpp"

static u32 readPixel(unsigned addr, unsigned bytes) {
  if (bytes == 2) return n::rdram.ram.read<n::Half>(addr, n::RBusDevice::ARES_DEBUGGER);
  return n::rdram.ram.read<n::Word>(addr, n::RBusDevice::ARES_DEBUGGER);
}

// Read exactly what the VI is scanning from RDRAM. Debugger reads leave
// both guest caches alone. This also checks that the VM kept the border.
static void capture(const char* path, bool hires, unsigned bytes, bool legacy) {
  auto& vi = n::vi.io;
  unsigned width = hires ? 640 : 320, height = hires ? 480 : 240;
  unsigned pitch = legacy ? 320 : (hires ? 680 : 340);
  unsigned base = (0x800000 - pitch * height * bytes) & ~4095u;
  if (!n::vi.active() || vi.colorDepth != (bytes == 2 ? 2 : 3) || vi.serrate != hires ||
      (vi.dramAddress != base && !(hires && vi.dramAddress == base + pitch * bytes)) ||
      vi.width != pitch || vi.xscale != pitch * 1024 / 640 || vi.yscale != (hires ? 2048 : 1024) ||
      vi.quarterLineDuration != 0xc15 || vi.halfLinesPerField != (hires ? 524 : 525) ||
      vi.hend - vi.hstart != 640 || vi.vend - vi.vstart != 480 ||
      !(u32(n::ri.io.refresh) & (1 << 17))) fail("Missing VI timing or RDRAM refresh");
  std::vector<u32> rgb(width * height);
  unsigned lit = 0;
  auto channel = [](u32 c) { return (c & 31) * 255 / 31; };
  unsigned border = legacy ? 16 : (pitch - width)/2;
  for (unsigned y = 0; y < height; ++y) {
    for (unsigned x = 0; x < pitch; ++x) {
      u32 p = readPixel(base + (y*pitch + x)*bytes, bytes);
      if ((y < 16 || y >= height - 16 || x < border || x >= pitch - border) &&
          p != (bytes == 2 ? 0x0847u : 0x080818ffu)) fail("Framebuffer border overwritten");
      if (p == (bytes == 2 ? 0xffffu : 0xffffffffu)) ++lit;
      if (x < (pitch-width)/2 || x >= (pitch+width)/2) continue;
      rgb[y*width + x - (pitch-width)/2] = bytes == 4 ? p >> 8 :
          channel(p >> 11) << 16 | channel(p >> 6) << 8 | channel(p >> 1);
    }
  }
  if (lit < 1024 || !nall::Encode::PNG::RGB8(path, rgb.data(), width * 4, width, height))
    fail("Missing framebuffer text or PNG output");
  std::fprintf(stderr, "VI %ux%u RGBA%u foreground=%u\n", width, height, bytes * 8, lit);
}

struct Host : ares::Platform {
  ares::VFS::Pak files = std::make_shared<vfs::directory>();
  auto pak(ares::Node::Object) -> ares::VFS::Pak override { return files; }

  void add(const char* name, const char* path) {
    if (!files->append(name, vfs::disk::open(path, vfs::read))) fail(path);
  }
};

#include "usb.hpp"
#include "stick.hpp"
#include "multi.hpp"
#include "commands.hpp"
#include "ftp.hpp"
#include "sdk.hpp"
#ifdef IP64_RSS_LAYOUT
#include "rss.hpp"
#endif

// N64cart fw/n64_pi.c transfers 32-bit registers as high then low halves.
// Writes are confined to the private in-memory copy of the test cartridge.
struct Cart : n::PIDevice {
  std::vector<u8> flash;
  std::string rx, input, line;
  std::deque<char> tx;
  // 115200 8N1, measured against emulated CPU time. The firmware reserves
  // one slot in the TX ring and feeds a 32-byte PL011 FIFO.
  static constexpr u64 charCycles = (93750000ull * 10 + 57600) / 115200;
  static constexpr unsigned capacity = 4095 + 32;
  u64 nextRx = 0, nextTx = 0;
  unsigned peak = 0, irqs = 0;
  unsigned reg = 0, word = 0, half = 0, control = 0, sys = 17;
  unsigned pos = 0, cmd = 0, addr = 0, reply = 0, bytes = 0, transfers = 0;
  const char *romfsTest = nullptr;
  enum class Power { None, Reboot, Shutdown, Reset } power = Power::None;
  unsigned boots = 0, resets = 0, usbStops = 0, warmIPL = 0, shells = 0;
  u64 resetAt = 0;
  unsigned resetSector = 0, resetPages = 0;
  bool halted = false, waiting = false, powerRW = false, persisted = false;
  bool wel = false;
  unsigned busy = 0, erases = 0, programs = 0;
  u8 page[256];
  bool ready = false, pending = false, panic = false, done = false;
  unsigned prompts = 0;
  SdkTransfer sdk;
  char mode = 'P';
  bool legacy = false;
  EchoPeer::TimeMode timeMode = EchoPeer::TimeMode::None;
  bool network = false, routed = false, dhcp = false, sharedIRQ = false, rebind = false;
  u64 txOverlap = 0;
  bool txRearmed = false;
  bool intsInjected = false, intsRearmed = false;
  bool checkLease = false;
  bool watchPage = false, faultArmed = false, stall = false, overlap = false;
  static constexpr auto uartProbe = "UART-0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ-abcdefghijklmnopqrstuvwxyz-9876543210";
  bool typedAhead = false, probeReturned = false;
  unsigned spiRx = 0;
  const char *readers = std::getenv("IP64_UART_READERS");
  unsigned lines = 0, startBytes = 0;
  u64 sentAt = 0, drainedAt = 0, wroteAt = 0, maxDrain = 0, maxReply = 0, firstReply = 0;
  std::string expected;
  unsigned stallLimit = 0, stalls = 0, stallAddress = 0;
  bool ssiPair = false;
  unsigned pairBase = 0, pairCommands = 0, pairComplete = 0;
  unsigned ctrlLimit = 0, ctrlFaults = 0;
  bool replay = false;
  unsigned replayed = 0, replaySector = 0;
  CartUSB usb;
  USBStick stick;
  const char *dmaFault = std::getenv("IP64_USB_DMA_FAULT");
  bool dmaFailed = false;
  bool badSpeed = false, badConnect = false;
  unsigned dmaIn = 0, dmaOut = 0;
  std::string usbMode;
  Consoles consoles;
  CommandTest commands;
  FtpTest ftp;
  bool multi = false, telnetRoot = false, pingStarted = false;
  unsigned usbWrites = 0;

  void load(const char* path) {
    auto file = vfs::disk::open(path, vfs::read);
    if (!file || file->size() != 128 << 20) fail("Expected the 128 MiB ROMFS fixture");
    flash.assign(file->data(), file->data() + file->size());
    if (auto p = std::getenv("IP64_POWER")) {
      if (!std::strcmp(p,"reboot")) power = Power::Reboot;
      else if (!std::strcmp(p,"shutdown")) power = Power::Shutdown;
      else if (!std::strcmp(p,"reset")) power = Power::Reset;
      else fail("Unknown power test");
    }
    romfsTest = std::getenv("IP64_ROMFS");
    if (romfsTest && std::strcmp(romfsTest,"write") && std::strcmp(romfsTest,"verify") &&
        std::strcmp(romfsTest,"rw") && std::strcmp(romfsTest,"ro")) fail("Unknown ROMFS test");
    if (auto role = std::getenv("IP64_USBMODE")) {
      usbMode = role;
      if (usbMode == "host") stick.init();
    }
    auto rootPath = std::getenv("IP64_ROOT");
    if (rootPath || !usbMode.empty()) {
      auto p = consoles.sram;
      std::memcpy(p,IP64_ENV_MAGIC,8);
      auto value = rootPath ? std::string("root=") + rootPath : std::string();
      if (!usbMode.empty()) {
        if (!value.empty()) value += '\0';
        value += "usbmode=" + usbMode;
      }
      powerRW = power == Power::Reboot || power == Power::Reset;
      if (powerRW || (romfsTest && !std::strcmp(romfsTest,"rw"))) {
        value += '\0';
        value += "rootrw=1";
        if (std::getenv("IP64_ROOTATIME")) {
          value += '\0';
          value += "rootatime=1";
        }
      }
      unsigned n = value.size()+2;
      if (n > IP64_ENV_CAPACITY) fail("Test root path too long");
      std::memcpy(p+16,value.c_str(),n-1);
      unsigned crc = ip64_env_crc32(p+16,n);
      for (int j=0; j<4; j++) {
        p[8+j] = n >> (24-8*j);
        p[12+j] = crc >> (24-8*j);
      }
    }
  }

  void irq() {
    n::cpu.setInterruptPending(n::CPU::Interrupt::Cartridge, usb.pending() || (pending && (control & RX_IRQ)));
  }

  void receive(const char* s) {
    if (input.empty()) nextRx = n::cpu.profile.cpuCycles + charCycles;
    input += s;
  }

  void tick(u64 now) {
    // Delay only the terminal input until the renewal ACK has reached
    // the guest. Let Proclaim run and publish both files before reading.
    if (checkLease && usb.peer.dhcp == 3 && usb.peer.reply.empty() &&
        usb.stage == usb.serviced) {
      checkLease = false;
      receive("ls -1 /var /var/adm; cat /etc/resolv.conf /var/adm/proclaim.lease_info_ascii.usbn0\r");
      nextRx += 93750000 / 2;
    }
    if (multi && prompts && usb.peer.telnet.phase == TelnetClient::Idle &&
        usb.stage == usb.serviced && usb.next == ~u64(0) && usb.peer.reply.empty()) {
      usb.peer.telnet.root = telnetRoot;
      usb.peer.telnet.password = telnetRoot ? consoles.root : consoles.user;
      usb.peer.telnet.phase = TelnetClient::Connecting;
      usb.peer.sendTCP(2);
      usb.next = now;
    }
    // Keep the UART killall test from terminating the Telnet ping.
    if (multi && prompts == 7 && !pingStarted && usb.peer.telnet.phase == TelnetClient::Done) {
      pingStarted = true;
      receive("/usr/etc/ping -n -c 20 192.0.2.1 >/dev/null 2>&1 & p=$!\r");
    }
    // Exercise the shared IP3 line on the first input byte. At sysinit
    // the USB host must already be available for DHCP, so pair that byte
    // with an ARP broadcast instead of delaying enumeration.
    bool rxDue = !input.empty() && now >= nextRx;
    if (dhcp && rxDue && !sharedIRQ && usb.stage >= CartUSB::enumeration &&
        usb.stage == usb.serviced && usb.next == ~u64(0) && usb.peer.reply.empty()) {
      usb.peer.probe();
      usb.next = now;
    }
    if (now >= usb.next && (!network || dhcp || usb.stage != CartUSB::configured || rxDue)) {
      usb.peer.dropRenewal = rebind;
      usb.peer.timeMode = timeMode;
      usb.event();
      if (network) usb.peer.echoBurst();
      irq();
    }
    if (txOverlap && !txRearmed) {
      // Require service within one 100 Hz tick, before another PI user
      // or the interface watchdog happens to re-enable the interrupt.
      if (now - txOverlap > 93750000 / 100) fail("Lost USB OUT interrupt during TX");
      if (usb.serviced == usb.stage) {
        txRearmed = true;
        std::fprintf(stderr, "ECM OUT during TX serviced in %u cycles\n", unsigned(now - txOverlap));
      }
    }
    if (!tx.empty() && now >= nextTx) {
      output(tx.front());
      tx.pop_front();
      nextTx += charCycles;
    }
    if (rxDue) {
      if (rx.size() == 32) fail("UART RX FIFO overrun");
      rx += input.front();
      input.erase(0, 1);
      nextRx += charCycles;
      if (!pending && (control & RX_IRQ)) {
        pending = true;
        if (usb.pending()) sharedIRQ = true;
        ++irqs;
        irq();
      }
    }
  }

  void preNMI() {
    resetAt = n::cpu.profile.cpuCycles;
    n::cpu.setInterruptPending(n::CPU::Interrupt::Reset, true);
  }

  void output(char c) {
    if (sdk.dir && sdk.payload(c)) return;
    std::putchar((unsigned char)c);
    if (c == '\r' || c == '\n') {
      if (readers && !line.empty() && (line == "UART-READY" || !expected.empty())) {
        if (!expected.empty()) {
          if (line != expected || !drainedAt || !wroteAt) fail("UART data mismatch");
          maxDrain = std::max(maxDrain, drainedAt - sentAt);
          // The shell emits UART-READY before exec of the foreground cat.
          if (!lines) firstReply = wroteAt - drainedAt;
          else maxReply = std::max(maxReply, wroteAt - drainedAt);
          std::fprintf(stderr, "UART line=%u drain_us=%llu reply_us=%llu SPI=%u\n", lines,
                       (drainedAt-sentAt)*1000/93750, (wroteAt-drainedAt)*1000/93750, bytes-startBytes);
          ++lines;
        }
        if (lines == 128) {
          std::fprintf(stderr, "UART readers=%s lines=%u max_drain_us=%llu first_reply_us=%llu max_warm_us=%llu\n",
                       readers, lines, maxDrain*1000/93750, firstReply*1000/93750, maxReply*1000/93750);
          done = true;
        } else {
          expected = std::to_string(lines);
          static constexpr unsigned sizes[] = {63,95,127,191};
          expected.resize(sizes[lines % 4], 'A' + lines % 26);
          receive((expected + "\r").c_str());
          nextRx += (1 + lines * 7 % 12) * 93750;
          sentAt = nextRx + expected.size() * charCycles;
          startBytes = bytes;
          drainedAt = wroteAt = 0;
        }
      }
      if (line.starts_with("P0 3s:") && mode != 'T') {
        char key[] = {mode, 0};
        receive(key);
      }
      // Drain the two lines of PID 1 registers after the panic banner.
      if ((line.starts_with("PANIC:") && !line.starts_with("PANIC: init died")) ||
          line.starts_with("IP64 PID 1 ra=") || line.starts_with("FAULT ") ||
          line.starts_with("IP64 sample failed")) panic = true;
      if (line.starts_with("IRIX 6.5.7m o32 IP64")) ++boots;
      if (typedAhead && !probeReturned && (line == uartProbe || line == std::string("# ") + uartProbe))
        probeReturned = true;
      if (power == Power::Reset && !powerRW && line == "RESET-READY" && !resetAt) preNMI();
      if (line == "WARM-PERSISTED" && boots == 2) persisted = true;
      if (line == "IP64 RESET pre-NMI") ++resets;
      if (line == "IP64 halted") halted = true;
      if (stick.medium.rootDisk && halted) done = true;
      if (stick.scenario == "root-copy") {
        if (line == "FORMATTED" || line == "COPY-OK") {
          stick.medium.rootInodeHints(line == "FORMATTED");
          stick.medium.guard = true;
        }
        if (line == "DRY-RUN-OK") stick.medium.guard = false;
      }
      if (stick.scenario == "empty" && halted && std::getenv("IP64_ROOT")) done = true;
      if (stick.rw && line == "UMASS-REPLUG") stick.cycle = true;
      if (stick.nic.enabled && line == "NIC-CHANGE") stick.cycle = true;
      if (stick.rw && line == "UMASS-FAILED") fail("Guest USB disk test failed");
      if (stick.medium.directory && !stick.medium.admin && line.starts_with("ipfat: FAT32 "))
        stick.medium.mountComplete(line);
      if (line == "IP64 waiting for RESET") waiting = true;
      if (power != Power::None && (halted || waiting)) done = true;
      if (line == "ARES-DONE" || line == "# ARES-DONE") {
        // Finish the writable SDK run after IRIX has flushed and closed EFS.
        if (sdk.dir && romfsTest && !std::strcmp(romfsTest, "rw")) receive("halt\r");
        else done = true;
      }
      if (consoles.initstate && !*consoles.initstate && !sdk.dir) {
        if (line == "JOYBUS-MOVED") {
          // Swap devices on the PIF side. The guest sees only SI responses.
          n::controllerPort1.device.swap(n::controllerPort2.device);
          n::controllerPort2.device.swap(n::controllerPort3.device);
          n::controllerPort2.device.swap(n::controllerPort4.device);
          receive("hinv -t joybus && hinv -s -t joybus -u 3 && echo JOYBUS-REMOVED\r");
        } else if (line == "JOYBUS-REMOVED") {
          n::controllerPort1.device.reset();
          n::controllerPort2.device.reset();
          n::controllerPort3.device.reset();
          consoles.kbd = nullptr;
          receive("hinv -t joybus; echo JOYBUS-EMPTY-$?; "
                  "hinv -s -t flash && hinv -s -c video && echo ARES-DONE\r");
        }
      }
      if (sdk.dir) {
        sdk.header(line);
        if (sdk.failed) done = true; // Report swap and RAM usage before failing.
      }
      if (romfsTest) {
        if (line == "ROMFS-FAILED" || line == "# ROMFS-FAILED") fail("Guest ROMFS test failed");
        if (!std::strcmp(romfsTest,"rw") && line == "IP64 halted") done = true;
      }
      // One copy from the tty echo, one from the foreground cat.
      if (multi && line == "uartcat" && ++consoles.catLines == 2) receive("\003");
      line.clear();
      std::fflush(stdout);
    } else {
      line += c;
      if (consoles.initstate) {
        if (romfsTest && !sdk.dir) {
          bool rw = !std::strcmp(romfsTest, "rw");
          auto reply = ftp.enabled ? ftp.next(line, consoles, rw) : commands.next(line, consoles, rw);
          if (!reply.empty()) receive(reply.c_str());
          return;
        }
        if (line.find(consoles.root) != std::string::npos) fail("Password echoed on UART");
        if (line == "IRIS console login: ") receive("root\r");
        if (line == "Password:" || line.ends_with("root password for Single User Mode): "))
          receive((consoles.root + "\r").c_str());
        if (stick.hid.enabled && line == "# ") {
          if (!stick.hid.direct && prompts == 4) {
            // About 700 ms at 50 Hz, followed by a release.
            consoles.kbd->keys.assign(35, Randnet::Report{0xd08, 0});
          }
          receive(stick.hid.shell(prompts++, stick.cycle));
          return;
        }
        if (audio.path && line == "# ") {
          switch (prompts++) {
          case 0: receive("hinv -v -c audio; printdevs; getrate N64AI; echo\r"); break;
          case 1: receive("concert_a; echo TONE-$?\r"); break;
          case 2: receive("setrate N64AI 48000; hinv -d n64ai -u 0; alstereo\r"); break;
          case 3: receive("mixer -6 -12; getgain N64AI; mixer 0; almix; echo ARES-DONE\r"); break;
          default: fail("Unexpected audio shell prompt");
          }
          return;
        }
        if (readers && line == "# ") {
          if (prompts++ < unsigned(std::atoi(readers)))
            receive("cat /romfs/irix.efs >/dev/null &\r");
          else receive("stty -echo; echo UART-READY; cat\r");
          return;
        }
        if (stick.nic.enabled && line == "# ") {
          switch (prompts++) {
          case 0:
            receive("hinv -d usbn && ifconfig usbn0 && ping -n -c 1 -s 86 192.0.2.1 && "
                    "ping -n -c 1 -s 1472 192.0.2.1 && echo NIC-CHANGE && sleep 1\r");
            break;
          case 1:
            receive("hinv -d usbn && echo NIC-CHANGE && sleep 2\r");
            break;
          case 2:
            receive("hinv -d usbn && ifconfig usbn0 up && ping -n -c 1 192.0.2.1 && "
                    "netstat -inq && echo ARES-DONE\r");
            break;
          default: fail("USB network command failed");
          }
          return;
        }
        if (line == "# " && (stick.scenario == "shell" || stick.medium.admin || stick.medium.rootDisk)) {
          receive(stick.shell(prompts++).c_str());
          return;
        }
        if (line == "# " && !prompts++) {
          if (sdk.dir) {
            // MIPSpro prints its version and returns nonzero. IDO lacks this option.
            if (std::getenv("IP64_CC_VERSION"))
              receive("/usr/bin/cc -32 -version; echo SYSINFO-`/etc/sysinfo -s`; "
                      "test ! -x /usr/sbin/lmutil || /usr/sbin/lmhostid; ");
            const char* check = std::getenv("IP64_DEV_CHECK");
            if (check && !std::strcmp(check, "libm"))
              receive("/sbin/sh /sdk/checkmath && echo ARES-DONE || echo SDK-FAILED\r");
            else if (check && !std::strcmp(check, "irix"))
              receive("/sbin/sh /sdk/irix && cd /var && echo IRIX BUILD -O3 && "
                      "TMPDIR=/var make -f /sdk/Makefile OPT=-O3 hello && ./hello && "
                      "rm hello && echo ARES-DONE || echo SDK-FAILED\r");
            else receive("/sbin/sh /sdk/build && echo ARES-DONE || echo SDK-FAILED\r");
          } else receive((std::string("/sbin/ps -ef && cat /etc/mtab && df -k && du -sk /sbin && "
                                    "hinv && top -b -I -d 1 12 && echo ") +
                        (*consoles.initstate ? "ARES-DONE\r" : "JOYBUS-MOVED\r")).c_str());
        }
        return;
      }
      if (power != Power::None) {
        if (!consoles.root.empty()) {
          if (line.find(consoles.root) != std::string::npos) fail("Password echoed on UART");
          if (line == "IRIS console login: " && ++consoles.logins == 1) receive("root\r");
          if (line == "Password:") receive((consoles.root + "\r").c_str());
        }
        if (line == "# " && boots > shells) {
          ++shells;
          if (power == Power::Reset)
            receive(powerRW ? "echo RESET-DATA >/proof && sync\r" : "echo RESET-READY\r");
          else if (power == Power::Shutdown) receive("shutdown -y -g0 -i0\r");
          else if (powerRW)
            receive(boots == 1 ? "echo WARM-PERSISTED >/proof && sync && reboot\r" : "cat /proof && halt\r");
          else receive(boots == 1 ? "sync && reboot\r" : "halt\r");
        }
        return;
      }
      if (romfsTest && line == "# " && !prompts) {
        ++prompts;
        receive((std::string("/sbin/sh /sdk/cart-test ") + romfsTest +
            " && echo ARES-DONE || echo ROMFS-FAILED\r").c_str());
        return;
      }
      if (romfsTest) return;
      if (multi) {
        if (line.find(consoles.root) != std::string::npos || line.find(consoles.user) != std::string::npos)
          fail("Password echoed on UART");
        if (line.ends_with(" console login: ")) {
          if (line != "IRIS console login: ") fail("Wrong UART hostname in getty prompt");
          if (++consoles.logins <= 3) receive("root\r");
        }
        if (line == "Password:")
          receive(consoles.logins <= 2 ? (consoles.root + "\r").c_str() : "invalid\r");
        if (consoles.logins == 3 && line == "login: ") consoles.uartDone = true;
        if (line == "# ") {
          switch (++prompts) {
          case 1: receive("echo uartonly > /dev/tty; stty -a < /dev/tty; hostname; hostname -s; date +%Y\r"); break;
          case 2: receive("n64input list; logger -t ip64check local-message\r"); break;
          case 3: receive("n64input joypad 0; n64input mouse 1; lsusb && lsusb -t && echo LSUSB-OK\r"); break;
          case 4: receive("n64input kbd-led 3 5; n64input kbd 3; ls -l /var/adm/conslog /dev/klog\r"); break;
          case 5: receive("cat\ruartcat\r"); break;
          case 6: receive("echo UART-SIGNAL-$?; ls -l /hw/tport /hw/ttyd1; ps -ef; ps; echo SYSLOG-BEGIN; cat /var/adm/SYSLOG; echo SYSLOG-END\r"); break;
          case 7: break; // tick() starts the signal tests after Telnet logout.
          case 8: receive("/sbin/kill -15 $p; echo KILL-$?-$p; wait $p\r"); break;
          case 9: receive("/usr/etc/ping -n -c 20 192.0.2.1 >/dev/null 2>&1 & p=$!\r"); break;
          case 10: receive("killall -15 ping; echo KILLALL-$?-$p; wait $p\r"); break;
          case 11: receive("stty intr '^?'; exit\r"); break;
          case 12: receive("stty -a; exit\r"); break;
          }
        }
        return;
      }
      if (stick.rw && line == "# ") {
        if (!prompts++) receive(stick.scenario == "mbr" ?
            "/sbin/volume-test stress && echo ARES-DONE || echo UMASS-FAILED\r" : stick.medium.directory ?
            "/sbin/volume-test && echo ARES-DONE || echo UMASS-FAILED\r" : stick.medium.reject ?
            "/sbin/umass-test fail && echo ARES-DONE || echo UMASS-FAILED\r" :
            "/sbin/umass-test && echo ARES-DONE || echo UMASS-FAILED\r");
        return;
      }
      if (line == "# ") {
        switch (++prompts) {
        case 1: receive("ls\r"); break;
        case 2: if (!typedAhead) receive("/sbin/ls\r"); break;
        case 3: receive("/sbin/uname -a\r"); break;
        case 4: receive("/sbin/expr 40 + 2\r"); break;
        case 5: receive(legacy ? "echo ARES-DONE\r" : "ls -l /\r"); break;
        case 6: receive("ls -l /dev\r"); break;
        case 7: receive("ls /bin\r"); break;
        case 8: receive("expr 2 / 3\r"); break;
        case 9:
          if (!network) receive("echo ARES-DONE\r");
          else if (dhcp) checkLease = true;
          else receive("/usr/etc/ifconfig usbn0 192.0.2.2 netmask 255.255.255.0 up\r");
          break;
        case 10:
          if (!routed) receive("/usr/etc/ifconfig usbn0\r");
          else {
            if (!dhcp) receive("/usr/etc/route -n add default 192.0.2.1; /usr/etc/ifconfig usbn0; ");
            receive("/usr/etc/route -n get 198.51.100.7\r");
          }
          break;
        case 11: receive("/usr/etc/ping -n -c 1 192.0.2.1\r"); break;
        case 12: receive("/usr/etc/ping -n -c 1 -s 86 192.0.2.1\r"); break;
        case 13: receive("/usr/etc/ping -n -c 1 -s 1472 192.0.2.1\r"); break;
        case 14: receive(routed ? "/usr/etc/ping -n -c 1 ip64.test.\r" : "echo ARES-DONE\r"); break;
        case 15: receive("echo ARES-DONE\r"); break;
        }
      }
    }
  }

  void commitSpi() {
    if (!pos) return;
    if (cmd == 6 || cmd == 4) {
      if (busy || pos != 1) fail("Bad WREN/WRDI");
      wel = cmd == 6;
    } else if (cmd == 0x21 || cmd == 0x12) {
      unsigned size = cmd == 0x21 ? 4096 : 256;
      if (!(romfsTest || powerRW) || !wel || busy || addr < 65536 || addr > flash.size()-size ||
          addr % size || pos != (cmd == 0x21 ? 5 : 261)) fail("Unsafe SPI write");
      if (cmd == 0x21) {
        std::memset(flash.data()+addr,255,size);
        erases++;
        // Assert IP4 during an erase, while the guest has PI locked. The
        // first modified sector on the test EFS has 16 nonblank pages.
        if (power == Power::Reset && shells) {
          if (resetAt) fail("New NOR erase after RESET");
          resetSector = addr;
          preNMI();
        }
      } else {
        if (resetAt && powerRW && addr != resetSector + 256 * resetPages++)
          fail("Unexpected page after RESET");
        for (unsigned i=0;i<size;++i) flash[addr+i] &= page[i];
        programs++;
      }
      wel = false;
      busy = 2;
    }
  }

  void spi(unsigned byte) {
    if (sys & 17 || ready) fail("Invalid SSI transaction");
    ready = true;
    reply = 0;
    if (!pos) {
      cmd = byte;
      addr = 0;
      ++transfers;
      if (busy && cmd != 5) fail("Command while NOR busy");
      if (cmd != 0x9f && cmd != 0x0c && cmd != 0x0b &&
          !((romfsTest || powerRW) && (cmd == 6 || cmd == 4 || cmd == 5 || cmd == 0x21 || cmd == 0x12)))
        fail("Unexpected flash opcode");
    } else if (cmd == 5) {
      reply = (wel ? 2 : 0) | (busy ? 1 : 0);
      if (busy) --busy;
    } else if (cmd == 0x21 || cmd == 0x12) {
      if (pos <= 4) addr = (addr << 8) | byte;
      else if (pos < 261) page[pos-5] = byte;
      else fail("Oversized NOR page program");
    } else if (cmd == 0x9f) {
      static constexpr u8 id[] = {0, 0xc2, 0x20, 0x1b};
      if (pos < sizeof(id)) reply = id[pos];
    } else {
      unsigned width = cmd == 0x0c ? 4 : 3;
      if (pos <= width) addr = (addr << 8) | byte;
      else if (pos > width + 1) {
        if (addr >= flash.size()) fail("Flash read out of bounds");
        // Paste the next command while the first ls faults in from EFS.
        // Use the normal UART clock and require the shell to echo the data.
        if (overlap && prompts == 1 && !typedAhead) {
          typedAhead = true;
          receive((std::string("echo ") + uartProbe + "; /sbin/ls\r").c_str());
        }
        // Replay V6's two different faults on successive reads of one
        // chunk. Include the six fast-read header bytes in the indices.
        if (ssiPair && (pairBase || faultArmed)) {
          if (!pairBase) pairBase = addr;
          if (addr == pairBase && pos == 6) ++pairCommands;
          if (addr == pairBase + 243 && pos == 249 && pairCommands == 2)
            stall = true;
          if (addr == pairBase + 255 && pos == 261) ++pairComplete;
        } else if (faultArmed && pos == width + 2 + 73) {
          if (!stallLimit && !ctrlLimit && !overlap) {
            if (usb.serviced != CartUSB::enumeration) fail("USB not configured before init");
            usb.peer.probe();
            usb.event();
            irq();
            overlap = true;
            std::fprintf(stderr, "ECM OUT during SPI address=%08x gated=%d\n",
                         addr, !(usb.ctl & CartUSB::irqEnable));
          } else if (stalls < stallLimit && (!stalls || addr == stallAddress)) {
            stallAddress = addr;
            stall = true;
            std::fprintf(stderr, "SSI stall %u address=%08x\n", ++stalls, addr);
          }
        }
        reply = flash[addr++];
        ++bytes;
      }
    }
    ++pos;
  }

  unsigned read() {
    if (reg == USB_CTRL || reg >= CartUSB::ramBase) {
      // An EPX completion can arrive while the host is waiting solely
      // on BUFF_STATUS after stopping an empty IN poll.
      if (!stick.scenario.empty() && (reg == CartUSB::regBase + CartUSB::status ||
          (stick.bulkAt && reg == CartUSB::regBase + CartUSB::buffers)))
        stick.sample(usb);
      auto result = usb.read(reg);
      // One bad PI sample of each port register during disk I/O. The
      // separate replug scenarios exercise real, latched changes.
      if (stick.scenario == "hubrw" && stick.bulkAt && stick.medium.op == 0x28) {
        if (!badSpeed && reg == CartUSB::regBase + CartUSB::status) {
          badSpeed = true;
          result &= ~0x300u;
        } else if (!badConnect && reg == CartUSB::regBase + 0x8c &&
                   stick.medium.pos >= 192) {
          badConnect = true;
          result |= 1;
        }
      }
      // Replay the first bad USB_INTS sample seen on physical N64cart.
      // Keep the buffer completion pending in the controller.
      bool ints = reg == CartUSB::regBase + CartUSB::ints;
      if (intsInjected && !intsRearmed) {
        if (reg != USB_CTRL || !usb.pending()) fail("Expected USB IRQ rearm after invalid USB_INTS");
        intsRearmed = true;
        std::fprintf(stderr, "ECM USB_INTS 00980000 rejected, IRQ rearmed\n");
      } else if (network && !intsInjected && ints && result == 0x10 && usb.peer.echo == 2) {
        intsInjected = true;
        result = 0x00980000;
      }
      irq();
      return result;
    }
    switch (reg) {
    case CART_SIGNATURE: return CART_ID;
    case CART_CAPS:
      // Archived kernels gate the startup selector on USB capability.
      return 2 | CAP_UART | CAP_TXBUF | CAP_QUIET | CAP_ADDR32 | CAP_SRAM_256K |
             (legacy || mode == 'U' || mode == 'M' ? CAP_USB | CAP_IRQ : mode == 'I' ? CAP_IRQ : 0);
    case UART_CTRL: return 0xf0 | control | (tx.size() < capacity ? TX_FREE : 0) |
                           (rx.empty() ? 0 : RX_AVAIL) | (pending ? RX_PENDING : 0);
    case UART_RXTX: {
      if (rx.empty()) return 0;
      if (typedAhead && !probeReturned && !(sys & 1)) ++spiRx;
      unsigned c = (unsigned char)rx.front();
      if (sentAt && c == '\r') drainedAt = n::cpu.profile.cpuCycles;
      rx.erase(0, 1);
      return c;
    }
    case 0x0c:
      if (replay && replayed < 3 && addr >= 0x24000 && (addr >> 12) != replaySector) {
        // Replay the P18 samples between chunks of three EFS sectors.
        // Keep the offsets within a sector, but follow the actual boot
        // reads: rebuilding the root can move files to different blocks.
        static constexpr unsigned offsets[] = {0x700, 0x500, 0x300};
        if ((addr & 4095) == offsets[replayed]) {
          replaySector = addr >> 12;
          unsigned sample = replayed++ == 1 ? 0x100c0000 : 4;
          std::fprintf(stderr, "P18 addr=%08x SYS_CTRL=%08x actual=%08x\n", addr, sample, sys);
          return sample;
        }
      }
      if (faultArmed && ctrlFaults < ctrlLimit) {
        // The first two samples are from P18 hardware. The third would
        // switch the SRAM bank mask if blindly used in a read-modify-write.
        static constexpr unsigned samples[] = {4, 0x100c0000, 0x411};
        unsigned sample = samples[ctrlFaults++ % 3];
        std::fprintf(stderr, "SYS_CTRL sample=%08x actual=%08x\n", sample, sys);
        return sample;
      }
      return sys;
    case 0x10: return ready && !stall ? 3 : 1;
    case 0x14:
      ready = false;
      if (ssiPair && pairCommands == 1 && pos == 23 && addr == pairBase + 17) {
        std::fprintf(stderr, "SSI invalid sample at %08x expected=%02x\n", addr-1, reply);
        return 0x221;
      }
      return reply;
    case 0x18: return 42444;
    default: fail("Unsupported cart register read"); return 0;
    }
  }

  void write(unsigned data) {
    if (reg == USB_CTRL || reg >= CartUSB::ramBase) {
      // An OUT completion between the two byte-swap writes raises the
      // firmware latch just before the second write overwrites it.
      if (network && !txOverlap && reg == USB_CTRL && (usb.ctl & CartUSB::swap) &&
          data == CartUSB::irqEnable && usb.peer.echo == 1 && usb.peer.reply.empty() && usb.outReady() &&
          usb.serviced == usb.stage && usb.next == ~u64(0)) {
        usb.peer.probe();
        usb.event();
        txOverlap = n::cpu.profile.cpuCycles;
      }
      if (reg == USB_CTRL && (data & 1) && usb.stage) {
        if (usb.ctl || usb.stage != usb.serviced || usb.stage < CartUSB::enumeration)
          fail("USB reset before quiescence");
        ++usbStops;
      }
      ++usbWrites;
      // The physical N64 can reach the probe with PI_ERROR already set.
      if (stick.scenario == "hubrw" && reg == CartUSB::regBase + CartUSB::main && data == 3)
        n::pi.io.error = 1;
      if (!stick.scenario.empty()) stick.write(usb, reg, data);
      else usb.write(reg, data);
      irq();
      return;
    }
    switch (reg) {
    case UART_CTRL:
      control = data & (QUIET | RX_IRQ);
      pending = (control & RX_IRQ) && !rx.empty();
      if (pending) ++irqs;
      irq();
      break;
    case UART_RXTX:
      if (drainedAt && !wroteAt) wroteAt = n::cpu.profile.cpuCycles;
      if (tx.size() == capacity) fail("UART TX overflow");
      if (tx.empty()) nextTx = n::cpu.profile.cpuCycles + charCycles;
      tx.push_back(data & 255);
      peak = std::max(peak, unsigned(tx.size()));
      break;
    case 0x0c:
      if ((data ^ sys) & ~17u) fail("Flash access changed the cartridge save mode");
      if (data & 1) commitSpi();
      sys = data;
      if (sys & 1) pos = 0, ready = stall = false;
      break;
    case 0x14: spi(data & 255); break;
    default: fail("Unsupported cart register write");
    }
  }

  bool piAddress(u32 address, n::PIDeviceTiming) override {
    if (address >= IP64_ENV_PI && address < IP64_ENV_PI + IP64_ENV_BYTES) {
      reg = address;
      half = 0;
      return true;
    }
    if (address >= 0x1fd01000 && address < 0x1fd01038) reg = address & 0x3c;
    else if ((mode == 'U' || mode == 'M') && usb.window(address)) reg = address;
    else return false;
    if (!(sys & 16) && (reg == USB_CTRL || reg >= CartUSB::ramBase))
      fail("USB accessed the cartridge during an SPI transaction");
    half = 0;
    return true;
  }
  // N64cart advances the USB DPRAM address after each pair of PI
  // halfwords. A single PI DMA burst transfers a complete EPX packet.
  void nextWord() {
    if (half != 2) return;
    if (reg < CartUSB::ramBase || reg + 4 >= CartUSB::ramBase + sizeof usb.ram)
      fail("PI burst outside USB DPRAM");
    reg += 4;
    half = 0;
  }

  // Corrupt one halfword as well as faulting PI. The current packet
  // must be recopied by PIO without another USB transaction.
  bool corruptBurst(bool in) {
    if (!n::pi.io.dmaBusy || reg != CartUSB::ramBase + 0x180) return false;
    if (dmaFailed) fail("PI DMA repeated after fallback");
    bool bulk = usb.ram[0x100/4] == 0xa8000180;
    if (bulk) ++(in ? dmaIn : dmaOut);
    if (!dmaFault) return false;
    if (!bulk) {
      // The probe gets a silent data mismatch without a PI error.
      if (!in || std::strcmp(dmaFault, "probe")) return false;
    } else if (in && !std::strcmp(dmaFault, "read")) {
      n::queue.remove(n::Queue::PI_DMA_Write);  // BUSY until PI reset
    } else if (!in && !std::strcmp(dmaFault, "write")) {
      n::pi.io.error = 1;
    } else return false;
    dmaFailed = true;
    return true;
  }

  maybe<u16> piReadHalf(n::PIDeviceTiming) override {
    if (reg >= IP64_ENV_PI && reg < IP64_ENV_PI + IP64_ENV_BYTES) {
      auto offset = reg - IP64_ENV_PI + 2 * half++;
      if (offset + 2 > IP64_ENV_BYTES) fail("SRAM read out of range");
      return u16(consoles.sram[offset] << 8 | consoles.sram[offset+1]);
    }
    nextWord();
    if (!half++) {
      word = read();
      if (corruptBurst(true)) word ^= 0x10000;
      return u16(word >> 16);
    }
    return u16(word);
  }
  void piWriteHalf(u16 data, n::PIDeviceTiming) override {
    nextWord();
    if (!half++) {
      if (corruptBurst(false)) data ^= 1;
      word = unsigned(data) << 16;
    } else write(word | data);
  }
};

// Observe the two MIPSpro frame instructions and the group lookup without
// issuing bus reads, filling cache lines or modifying CP0 and guest time.
struct Trace {
  static constexpr u32 stackTop = 0x7fff8000; // DEFUSRSTACK_32
  // We observe the PC before ares calls CPU::instruction(). A pending
  // interrupt can send it to the handler and back to the same entry PC
  // without executing that instruction. Count only actual entries.
  static bool stalled() {
    const auto& s = n::cpu.scc;
    return s.nmiPending || s.sysadFrozen ||
      ((s.cause.interruptPending & s.status.interruptMask) && s.status.interruptEnable &&
       !s.status.exceptionLevel && !s.status.errorLevel);
  }
  u32 alloc = 0, execReturn = 0, stackPages = 0;
  unsigned execStacks = 0, wrongExecColor = 0;
  void execStack(u32 pc) {
    if (stalled()) return;
    auto& r = n::cpu.ipu.r;
    if (pc == alloc) {
      if (u32(r[31].u64) == execReturn) stackPages = r[4].u64;
      return;
    }
    // pas_addstackexec remaps the top of the K2 window at DEFUSRSTACK_32.
    // The 8 KiB direct-mapped D-cache uses VA bit 12 as part of its index.
    u32 base = r[2].u64;
    if (base && stackPages) {
      ++execStacks;
      u32 top = base + (stackPages << 12);
      if ((top ^ stackTop) & 0x1000) {
        ++wrongExecColor;
        std::fprintf(stderr, "Wrong exec stack color base=%08x pages=%u\n", base, stackPages);
      }
    }
    stackPages = 0;
  }

  u32 locked = 0, copy = 0;
  std::map<u32, u32> pendingCopies;
  unsigned stackCopies = 0, wrongColor = 0;
  void stackCopy(u32 pc) {
    if ((pc != locked && pc != copy) || stalled()) return;
    // A context switch can put another process's page_copy between
    // copy_locked_page and its own page_copy. TLB slot 1 maps the
    // current thread's kernel stack at ffffc000.
    u32 stack = n::cpu.tlb.entry[1].physicalAddress[0];
    auto& r = n::cpu.ipu.r;
    if (pc == locked) {
      u32 va = u32(r[7].u64);
      // The first resident page at fork is 7fff2000 with the small
      // runtime and 7ffee000 with the rebuilt 6.5 shared runtime.
      if (va < stackTop && stackTop - va <= 128 * 1024 &&
          !pendingCopies.emplace(stack, va).second)
        fail("Missing page_copy for previous user stack");
      return;
    }
    auto it = pendingCopies.find(stack);
    if (it == pendingCopies.end()) return;
    u32 va = it->second;
    pendingCopies.erase(it);
    u32 color = va >> 12 & 1;
    u32 src = r[6].u64, dst = r[7].u64;
    ++stackCopies;
    if (src != color || dst != color) ++wrongColor;
    std::fprintf(stderr, "COW va=%08x color=%x src=%x dst=%x stack=%08x ra=%08x\n",
                 va, color, src, dst, stack, u32(r[31].u64));
  }

  void got(unsigned prompt) {
    auto& cpu = n::cpu;
    const u32 va = 0x10006720;
    for (auto& e : cpu.tlb.entry) {
      if (!e.globals && e.addressSpaceID != cpu.scc.tlb.addressSpaceID) continue;
      if ((va & e.addressMaskHi) != e.virtualAddress || e.region != 0) continue;
      unsigned lo = (va & e.addressSelect) != 0;
      if (!e.valid[lo]) return;
      u32 pa = u32(e.physicalAddress[lo]) + (va & e.addressMaskLo);
      auto& user = cpu.dcache.line(va);
      auto& other = cpu.dcache.line(va ^ 4096);
      std::fprintf(stderr, "GOT cmd=%u pc=%08x pa=%08x v0=%08x user=%d:%08x:%04x:%08x alias=%d:%08x:%04x:%08x ram=%08x\n",
        prompt, u32(cpu.ipu.pc), pa, u32(cpu.ipu.r[2].u64),
        user.hit(pa), user.words[0], user.dirty, u32(user.dirtyPc),
        other.hit(pa), other.words[0], other.dirty, u32(other.dirtyPc),
        u32(n::rdram.ram.read<n::Word>(pa, n::RBusDevice::ARES_DEBUGGER)));
      return;
    }
  }
  u32 save = 0, restore = 0, lookup = 0;
  bool active = false;
  u32 call = 0, target = 0;
  unsigned calls = 0;
  bool follow = false;
  bool inject = false, injected = false;

  void vnode(u32 pc) {
    auto& cpu = n::cpu;
    auto& r = cpu.ipu.r;
    if (pc == call && u32(r[29].u64) == 0xffffcba0 && u32(r[4].u64) == 0x8020a780) {
      ++calls;
      follow = calls <= 4;
    }
    if (!follow) return;
    if (pc != call && pc != target && pc != call + 8) return;
    auto& line = cpu.icache.line(pc);
    // F is an explicit negative control for the P0-9 hardware trace.
    // Change just the cached JAL on the first matching ls call.
    if (inject && !injected && pc == call) {
      if (!line.hit(pc & 0x1fffffff) || line.read(pc) != (0x0c000000 | ((target >> 2) & 0x03ffffff)))
        fail("Expected cached vn_rele call to splhi");
      line.words[pc >> 2 & 7] ^= 0x00800000;
      injected = true;
      follow = false;
      std::fprintf(stderr, "INJECT pc=%08x I=%08x\n", pc, line.read(pc));
    }
    std::fprintf(stderr, "VN pc=%08x ra=%08x sp=%08x a0=%08x v0=%08x t9=%08x stack=%08x I=%d:%08x ram=%08x\n",
                 pc, u32(r[31].u64), u32(r[29].u64), u32(r[4].u64), u32(r[2].u64), u32(r[25].u64),
                 u32(cpu.tlb.entry[1].physicalAddress[0]), line.hit(pc & 0x1fffffff), line.read(pc),
                 u32(n::rdram.ram.read<n::Word>(pc & 0x1fffffff, n::RBusDevice::ARES_DEBUGGER)));
    if (pc == call + 8) follow = false;
  }

  void step(u32 pc) {
    auto& cpu = n::cpu;
    auto& r = cpu.ipu.r;
    u32 sp = r[29].u64;
    if (pc == save && sp == 0xffffcce0 && r[17].u64 == 2) active = true;
    if (!active || (pc != save && pc != restore && pc != lookup)) return;
    u32 pa = u32(cpu.tlb.entry[1].physicalAddress[0]) | 0xd00;
    auto& va = cpu.dcache.line(0xffffcd00);
    auto& k0 = cpu.dcache.line(pa);
    if (pa >= n::rdram.ram.size) fail("Bad wired stack PFN");
    std::fprintf(stderr, "%s pc=%08x sp=%08x a0=%08x s2=%08x slot=%08x "
                 "wired=%d:%08x dirty=%04x k0=%d:%08x ram=%08x\n",
                 pc == save ? "SAVE" : pc == restore ? "RESTORE" : "LOOKUP",
                 pc, sp, unsigned(r[4].u64), unsigned(r[18].u64), pa,
                 va.hit(pa), va.words[0], va.dirty, k0.hit(pa), k0.words[0],
                 unsigned(n::rdram.ram.read<n::Word>(pa, n::RBusDevice::ARES_DEBUGGER)));
    if (pc == lookup) active = false, save = 0;
  }
};

int main(int argc, char** argv) {
  bool demo = (argc == 5 || argc == 6) && !std::strcmp(argv[3], "--demo");
  if (!demo && ((argc != 6 && argc != 13 && argc != 15) || std::strlen(argv[4]) != 1 || !std::strchr("PRICTFUM", *argv[4])))
    fail("usage: ip64 pif.ntsc.rom irix.z64 cart.bin P|R|I|C|T|F|U|M read_cycles [save restore lookup vn_call splhi copy_locked_page page_copy [elf_call kvpalloc]]\n"
         "       ip64 pif.ntsc.rom sample.z64 --demo bars|tiles|onetri [output.png]");
  n::cartReadCycles = demo ? 250 : std::strtoul(argv[5], nullptr, 10);
  if (!n::cartReadCycles || n::cartReadCycles > 1000) fail("Invalid PI read latency");
  Trace trace;
  if (argc >= 13) {
    trace.save = std::strtoul(argv[6], nullptr, 16);
    trace.restore = std::strtoul(argv[7], nullptr, 16);
    trace.lookup = std::strtoul(argv[8], nullptr, 16);
    trace.call = std::strtoul(argv[9], nullptr, 16);
    trace.target = std::strtoul(argv[10], nullptr, 16);
    trace.locked = std::strtoul(argv[11], nullptr, 16);
    trace.copy = std::strtoul(argv[12], nullptr, 16);
  }
  if (argc == 15) {
    trace.execReturn = std::strtoul(argv[13], nullptr, 16) + 8;
    trace.alloc = std::strtoul(argv[14], nullptr, 16);
  }
  Host host;
  ares::platform = &host;
  host.add("pif.ntsc.rom", argv[1]);
  host.add("program.rom", argv[2]);
  host.files->setAttribute("title", "IRIX IP64");
  host.files->setAttribute("region", "NTSC");
  host.files->setAttribute("cic", "CIC-NUS-6102");
  Cart cart;
  cart.sdk.dir = std::getenv("IP64_SDK");
#ifdef IP64_RSS_LAYOUT
  // Match the sequence of random TLB victims on repeated cold boots.
  n::option("Deterministic Entropy", "true");
  CompilerMemory memory;
#else
  BuildMemory memory;
#endif
  trace.inject = *argv[4] == 'F';
  cart.mode = trace.inject ? 'R' : *argv[4];
  auto rom = host.files->read("program.rom");
  if (!rom || rom->size() < 64) fail("Missing ROM header");
  cart.legacy = !std::memcmp(rom->data() + 32, "IRIX IP64 P0-", 13);
  if (auto fault = std::getenv("IP64_BOOT_IO"); fault && *fault) {
    if (cart.mode != 'U' || cart.legacy) fail("Boot I/O test requires mode U");
    if (!std::strcmp(fault, "replay")) cart.replay = true;
    else if (!std::strcmp(fault, "ssi")) {
      cart.ssiPair = true;
      if (auto address = std::getenv("IP64_SSI_ADDRESS"))
        cart.pairBase = std::strtoul(address, nullptr, 0);
    }
    else if (!std::strcmp(fault, "once")) cart.stallLimit = 1;
    else if (!std::strcmp(fault, "persistent")) cart.stallLimit = ~0u;
    else if (!std::strcmp(fault, "ctrl")) cart.ctrlLimit = 3;
    else if (!std::strcmp(fault, "stuck")) cart.ctrlLimit = ~0u;
    else if (std::strcmp(fault, "overlap")) fail("Unknown IP64_BOOT_IO test");
    cart.watchPage = !cart.replay && !cart.pairBase;
  }
  if (auto net = std::getenv("IP64_NET"); net && !std::strcmp(net, "1")) {
    if (cart.mode != 'U' || cart.legacy) fail("Network test requires mode U on the normal kernel");
    cart.network = true;
    if (auto route = std::getenv("IP64_ROUTE")) cart.routed = !std::strcmp(route, "1");
    if (auto dhcp = std::getenv("IP64_DHCP")) cart.dhcp = !std::strcmp(dhcp, "1");
    if (auto rebind = std::getenv("IP64_REBIND")) cart.rebind = !std::strcmp(rebind, "1");
    if (cart.rebind && !cart.dhcp) fail("Rebinding requires DHCP");
    if (cart.dhcp && !cart.routed) fail("DHCP requires the routed network test");
  }
  if (!demo && !cart.legacy && !std::strchr("PIUM", *argv[4])) fail("Select P, I, U or M for the normal kernel");
  if (!demo) cart.load(argv[3]);
  ares::Node::System node;
  if (!n::load(node, "[Nintendo] Nintendo 64 (NTSC)")) fail("Failed to load N64");
  n::system.expansionPak = true;
  n::cartridgeSlot.port->allocate();
  n::cartridgeSlot.port->connect();
  if (!demo) n::pi.attach(cart, 0);
  if (auto path = std::getenv("IP64_MULTI"); path && *path) {
    cart.consoles.initstate = std::getenv("IP64_INITSTATE");
    cart.multi = cart.power == Cart::Power::None && !cart.consoles.initstate;
    if (auto login = std::getenv("IP64_TELNET"); login && *login) {
      if (!std::strcmp(login, "root")) cart.telnetRoot = true;
      else if (std::strcmp(login, "user")) fail("Unknown Telnet test account");
    }
    cart.timeMode = EchoPeer::TimeMode::DNS;
    if (auto mode = std::getenv("IP64_NTP"); mode && *mode) {
      if (!std::strcmp(mode, "dhcp")) cart.timeMode = EchoPeer::TimeMode::DHCP;
      else if (!std::strcmp(mode, "retry")) cart.timeMode = EchoPeer::TimeMode::Retry;
      else if (!std::strcmp(mode, "offline")) cart.timeMode = EchoPeer::TimeMode::Offline;
      else if (std::strcmp(mode, "dns")) fail("Unknown NTP test mode");
    }
    cart.consoles.attach(path, cart.stick.scenario == "root-rw" || cart.stick.scenario == "root-fail" ||
                               cart.stick.scenario == "root-full" ||
                               (cart.romfsTest && !std::strcmp(cart.romfsTest, "rw")));
    if (cart.stick.hid.direct) {
      n::controllerPort4.device.reset();
      cart.consoles.kbd = nullptr;
    }
  }
  node->power();
  // With no Vulkan backend the frontend owns the extra bits of RDRAM.
  std::vector<u8> hidden(n::rdram.ram.size / 2);
  n::rdram.hidden.data = hidden.data();
  if (demo) return testDemo(argv[4], argv[5]);
  // Allow for the init script and interface probe before the first lease.
  // The routed test waits for the real T1/T2 timers before sending input.
  auto budget = cart.consoles.initstate || cart.rebind ? 1500000000ull :
                cart.dhcp ? 1000000000ull : 600000000ull;
  // The 6.5 userland is still typing at the second TV login at 1.5B.
  if (cart.multi) budget = 2000000000ull;
  if (cart.stick.medium.directory) budget = 3000000000ull;
  if (cart.stick.medium.admin) budget = 6000000000ull;
  if (cart.stick.medium.rootDisk) budget = 20000000000ull;
  if (cart.stick.scenario == "root-full") budget = 50000000000ull;
  if (cart.readers) budget = 3000000000ull;
  if (cart.power != Cart::Power::None) budget = 1800000000ull;
  if (cart.romfsTest) budget = 900000000ull;
  if (cart.romfsTest && cart.consoles.initstate) budget = 8000000000ull;
  if (cart.sdk.dir) budget = 15000000000ull;
  if (cart.timeMode == EchoPeer::TimeMode::Offline || cart.timeMode == EchoPeer::TimeMode::Retry)
    budget += 700000000ull;
  for (unsigned long long i = 0; i < budget; ++i) {
    // The Indy's static init calls .init from 0x405628. Exercise the
    // first partial SPI read for the resulting instruction TLB miss.
    if (cart.watchPage && !cart.faultArmed && u32(n::cpu.scc.epc) == 0x43956c &&
        n::cpu.scc.cause.exceptionCode == 2 && u32(n::cpu.scc.badVirtualAddress) == 0x43956c)
      cart.faultArmed = true;
    if (cart.power != Cart::Power::None && u32(n::cpu.ipu.pc) == 0xa4000040 && cart.shells) {
      if (u32(n::cpu.ipu.r[21].u64) != 1 || u32(n::cpu.ipu.r[20].u64) != 1 ||
          cart.sys != 17 || cart.wel || cart.busy || cart.control & RX_IRQ || cart.usb.ctl)
        fail("Invalid warm IPL3 handoff");
      if (++cart.warmIPL > 1) fail("Unexpected extra IPL3 restart");
      std::fprintf(stderr,"Warm IPL3 entry verified\n");
    }
    if (cart.resetAt && n::cpu.profile.cpuCycles - cart.resetAt > 93750000 / 5)
      fail("RESET exceeded the 200 ms pre-NMI budget");
    if (trace.save) trace.step(n::cpu.ipu.pc);
    if (trace.alloc && (u32(n::cpu.ipu.pc) == trace.alloc || u32(n::cpu.ipu.pc) == trace.execReturn))
      trace.execStack(n::cpu.ipu.pc);
    if (memory.node && cart.prompts && !(i & 65535)) memory.sample();
#ifdef IP64_RSS_LAYOUT
    if (cart.prompts) memory.step(n::cpu.ipu.pc);
#endif
    if (trace.call && cart.prompts == 1) trace.vnode(n::cpu.ipu.pc);
    if (cart.prompts && (u32(n::cpu.ipu.pc) == 0xfb63ea8 || u32(n::cpu.ipu.pc) == 0xfb63eb8)
        && u32(n::cpu.ipu.r[3].u64) == 0x10006720) trace.got(cart.prompts);
    if (cart.prompts && (u32(n::cpu.ipu.pc) & ~0x180u) == 0x80000000) {
      auto& s = n::cpu.scc;
      auto& r = n::cpu.ipu.r;
      if (u32(s.epc) < 0x80000000 && s.cause.exceptionCode == 2 && u32(s.badVirtualAddress) < 4096)
        std::fprintf(stderr, "USER %u exc=%u pc=%08x badva=%08x ra=%08x v0=%u a0=%08x sp=%08x\n",
                     cart.prompts, unsigned(s.cause.exceptionCode), u32(s.epc), u32(s.badVirtualAddress),
                     u32(r[31].u64), u32(r[2].u64), u32(r[4].u64), u32(r[29].u64));
    }
    if (trace.copy && cart.prompts) trace.stackCopy(n::cpu.ipu.pc);
    // A TLB miss on a flash read destination can change Status mid-transfer.
    if (!(cart.sys & 16)) {
      auto& status = n::cpu.scc.status;
      if (status.interruptEnable && status.interruptMask && !status.exceptionLevel && !status.errorLevel)
        fail("CPU interrupts unmasked during cartridge SPI transfer");
    }
    if (n::cpu.instruction()) n::cpu.synchronize();
    cart.tick(n::cpu.profile.cpuCycles);
    if (cart.multi && !(i & 0xfffff)) {
      cart.consoles.scan(); // Inspect scanout with no guest hooks.
      if (cart.consoles.tvDone && cart.consoles.uartDone && cart.usb.peer.telnet.phase == TelnetClient::Done &&
          cart.usb.stage == cart.usb.serviced && !cart.usb.pending()) cart.done = true;
    }
    if ((i & 0x1ffffff) == 0 || cart.panic || cart.done) {
      std::fprintf(stderr, "insn=%llu pc=%08x count=%08x spi=%u bytes=%u\n", i,
                   unsigned(n::cpu.ipu.pc), unsigned(n::cpu.scc.count), cart.transfers, cart.bytes);
      if (cart.panic || cart.done) break;
    }
  }
  memory.report();
  if (cart.stick.hid.enabled) cart.stick.hid.checkTV(cart.consoles.text());
  if (audio.path) {
    if (!cart.consoles.text().ends_with("IRIS login:\n")) fail("Missing TV login after playback");
    audio.verify(cart.consoles.hires);
  }
  if (cart.sdk.failed) fail("Guest SDK build failed");
  if (cart.power != Cart::Power::None) {
    bool reboot = cart.power == Cart::Power::Reboot;
    bool reset = cart.power == Cart::Power::Reset;
    std::fprintf(stderr,"Power: boots=%u shells=%u IPL3=%u pre-NMI=%u USB stops=%u reset cycles=%llu\n",
      cart.boots,cart.shells,cart.warmIPL,cart.resets,cart.usbStops,
      (unsigned long long)(cart.resetAt ? n::cpu.profile.cpuCycles-cart.resetAt : 0));
    if (reset && (!cart.resetAt || n::vi.active() || (cart.powerRW && cart.resetPages != 16)))
      fail("Incomplete pre-NMI shutdown");
    if (cart.panic || (reboot && cart.powerRW && !cart.persisted) ||
        cart.boots != 1u + reboot || cart.shells != cart.boots ||
        cart.warmIPL != reboot || cart.resets != reset || cart.waiting != reset ||
        cart.halted == reset || cart.sys != 17 || cart.wel || cart.busy || cart.control & RX_IRQ)
      fail("Incomplete power test");
  }
  if (cart.romfsTest || cart.powerRW) {
    std::fprintf(stderr,"NOR erase=%u program=%u\n",cart.erases,cart.programs);
    if (cart.wel || cart.busy) fail("NOR left busy or write-enabled");
    if (cart.done && !cart.panic && (cart.power == Cart::Power::Reboot ||
        (cart.romfsTest && (!std::strcmp(cart.romfsTest,"write") || !std::strcmp(cart.romfsTest,"rw"))))) {
      if (!cart.programs || !cart.erases) fail("Expected NOR erase and program");
      auto path = std::getenv("IP64_FLASH_OUT");
      auto out = path ? std::fopen(path,"wbx") : nullptr;
      if (!out || std::fwrite(cart.flash.data(),1,cart.flash.size(),out) != cart.flash.size()
          || std::fclose(out)) fail("Cannot save test cartridge");
    }
  }
  if (cart.multi) {
    auto& peer = cart.usb.peer;
    if (peer.telnet.phase != TelnetClient::Done) {
      std::fprintf(stderr, "Telnet phase=%u, received %zu bytes\n", unsigned(peer.telnet.phase), peer.telnet.output.size());
      fail("Incomplete Telnet session");
    }
    bool offline = cart.timeMode == EchoPeer::TimeMode::Offline;
    bool retry = cart.timeMode == EchoPeer::TimeMode::Retry;
    unsigned names = cart.timeMode == EchoPeer::TimeMode::DHCP ? 0 : retry ? 2 : 1;
    if (peer.dhcp != 3 || (offline ? peer.dns < 1 || peer.dns > 2 : peer.dns != names) ||
        !peer.ntp || (!offline && peer.ntp != (retry ? 6 : 3))) fail("Incomplete DHCP or NTP exchange");
    auto& test = cart.consoles;
    std::fprintf(stderr, "TV phase=%u scans=%u, UART prompts=%u\n%s",
                 test.phase, test.kbd->scans, cart.prompts, test.screen.c_str());
    if (test.hires && test.fields != 3) fail("Missing interlaced VI field");
    if (!test.tvDone || !test.uartDone || cart.prompts != 12 || test.kbd->leds != 5 || test.logins != 3)
      fail("Missing console session");
  }
  std::fprintf(stderr, "PI read=%u TX peak=%u IRQ requests=%u\n", n::cartReadCycles, cart.peak, cart.irqs);
  std::fprintf(stderr, "VI active=%u h=%03x v=%03x origin=%08x RI=%08x\n",
               unsigned(n::vi.active()), unsigned(n::vi.io.quarterLineDuration),
               unsigned(n::vi.io.halfLinesPerField), unsigned(n::vi.io.dramAddress),
               unsigned(n::ri.io.refresh));
  if (auto path = std::getenv("IP64_FRAME"); path && (cart.done || cart.multi) && n::vi.active()) capture(path, cart.consoles.hires, cart.consoles.bytes, cart.legacy);
  if (!cart.legacy && n::pi.bsd1.pulseWidth != 0x12) fail("Unexpected DOM1 pulse width");
  if (cart.multi && !trace.pendingCopies.empty()) fail("Incomplete stack copy");
  if (trace.copy && !cart.legacy)
    std::fprintf(stderr, "COW checked=%u wrong=%u\n", trace.stackCopies, trace.wrongColor);
  if (trace.alloc && !cart.legacy)
    std::fprintf(stderr, "EXEC checked=%u wrong=%u\n", trace.execStacks, trace.wrongExecColor);
  // Keep the complete U hardware model active even when the kernel masks USB.
  const char* usb = std::getenv("IP64_CART_USB");
  if (cart.mode == 'M' && (cart.control & RX_IRQ))
    fail("Polling configuration armed RX interrupts");
  if (cart.mode == 'M' || (cart.mode == 'U' && usb && !std::strcmp(usb, "0"))) {
    std::fprintf(stderr, "USB writes=%u events=%u\n", cart.usbWrites, cart.usb.stage);
    if (cart.usbWrites || cart.usb.stage || cart.usb.pending()) fail("Masked USB controller was used");
  } else if (cart.mode == 'U' && !cart.stick.scenario.empty()) {
    if (cart.usb.ctl || cart.usb.stage || cart.usb.pending()) fail("ECM active in host mode");
    if (cart.stick.medium.rootDisk && !cart.stick.medium.readOnly && !cart.halted)
      fail("USB root test did not halt");
    cart.stick.check();
    if (cart.dmaFault && !cart.dmaFailed) fail("Missing PI DMA fault");
    if (cart.stick.scenario == "hubrw" && (!cart.badSpeed || !cart.badConnect))
      fail("Missing USB port register faults");
    if (cart.stick.scenario == "hubrw" && !cart.dmaFault && (!cart.dmaIn || !cart.dmaOut))
      fail("Missing disk DMA read or write");
    if (cart.stick.scenario == "empty" && std::getenv("IP64_ROOT"))
      return cart.halted && !cart.panic && !cart.prompts ? 0 : 1;
    if (cart.stick.nic.enabled) cart.stick.nic.check(cart.usb.peer);
  } else if (cart.mode == 'U' && cart.usbMode == "off") {
    if (cart.usb.ctl || cart.usb.stage || cart.usb.regs[CartUSB::main/4])
      fail("USB active in off mode");
  } else if (cart.mode == 'U' && (cart.halted || cart.waiting)) {
    if (cart.usbStops != cart.boots || cart.usb.ctl || cart.usb.stage || cart.usb.pending())
      fail("USB not shut down");
  } else if (cart.mode == 'U') {
    std::fprintf(stderr, "USB events=%u serviced=%u\n", cart.usb.stage, cart.usb.serviced);
    if (cart.usb.serviced < CartUSB::enumeration || cart.usb.serviced != cart.usb.stage ||
        cart.usb.pending() || cart.usb.causes() || !cart.usb.peer.packet.empty() ||
        !cart.usb.peer.reply.empty()) fail("Incomplete USB transfers");
    if (cart.network) {
      auto& u = cart.usb;
      std::fprintf(stderr, "ECM shared=%d ARP=%u echo=%u ZLP in=%u out=%u\n",
                   cart.sharedIRQ, u.peer.arp, u.peer.echo, u.inZlp, u.outZlp);
      std::fprintf(stderr, "ECM burst replies=%u/%u OUT retries=%u\n", u.peer.received, u.peer.sent, u.outRetries);
      if (u.peer.received != EchoPeer::burst) fail("Missing ECM burst replies");
      if (!u.outRetries) fail("Receive queue pressure was not exercised");
      if (!cart.txRearmed) fail("Missing USB OUT during TX test");
      if (!cart.intsRearmed) fail("Missing USB_INTS fault test");
      if (!cart.sharedIRQ || !u.peer.arp || u.peer.echo != 3 || u.inZlp != 1 || u.outZlp != 1 ||
          u.peer.dns != unsigned(cart.routed) || u.peer.remote != unsigned(cart.routed) ||
          u.peer.dhcp != (cart.dhcp ? 3u : 0u) || u.peer.dropped != cart.rebind)
        fail("Incomplete ECM exchange");
    }
  }
  node->unload();
  if (cart.ssiPair) {
    std::fprintf(stderr, "SSI pair base=%08x commands=%u complete=%u\n",
                 cart.pairBase, cart.pairCommands, cart.pairComplete);
    if (cart.pairCommands < 4 || cart.pairComplete != cart.pairCommands - 2 ||
        cart.ready || cart.stall || cart.sys != 17)
      fail("Missing SSI retry or readback");
  }
  if (cart.replay && cart.replayed != 3) fail("Missed P18 EFS reads");
  if (cart.watchPage) {
    if (!cart.faultArmed || cart.sys != 17 || cart.ready || cart.stall ||
        !(cart.usb.ctl & CartUSB::irqEnable))
      fail("Missed page fault or incomplete SPI cleanup");
    if (cart.overlap) {
      if (!cart.usb.deferred) fail("USB interrupt was not deferred");
      if (!cart.spiRx || !cart.probeReturned) fail("Lost UART input during SPI");
      std::fprintf(stderr, "UART bytes drained during SPI: %u\n", cart.spiRx);
    }
    if (cart.ctrlLimit == ~0u)
      return cart.panic && cart.ctrlFaults == 4 && !cart.done ? 0 : 1;
    if (cart.ctrlFaults != cart.ctrlLimit) fail("Missing SYS_CTRL faults");
    if (cart.stallLimit == ~0u)
      return cart.panic && cart.stalls == 3 && !cart.done ? 0 : 1;
    if (cart.stalls != cart.stallLimit || (!cart.stallLimit && !cart.ctrlLimit && !cart.overlap && !cart.ssiPair))
      fail("Missing SPI fault or concurrent USB transfer");
  }
  if (trace.inject) return trace.injected && cart.panic ? 0 : 1;
  bool expectIrq = cart.mode == 'I' || cart.mode == 'U';
  return cart.done && expectIrq == (cart.irqs != 0) ? 0 : 1;
}
