// Synthetic peripherals on the root port or a downstream hub port.
// Only the guest chooses bus addresses and initiates transactions.
#include "umass.hpp"
#include "usbnet.hpp"
#include "hid.hpp"
struct USBStick {
  USBNet nic;
  USBHID hid;
  USBMedium medium;
  bool rw = false, cycle = false;
  bool polledRead = false, polledWrite = false;
  bool diskOutTimeout = false, diskInSeq = false;
  std::string scenario;
  unsigned transactions = 0, resets = 0, complete = 0, polls = 0, aborts = 0;
  unsigned packet = 8, pid = 1, offset = 0, length = 0;
  bool present = false, unplugged = false, hub = false;
  enum { Setup, Data, Status } phase = Setup;
  u64 connectedAt = 0, resetAt = 0, bulkAt = 0;
  u64 retryAt = 0;
  static constexpr unsigned nakReset = 0x00100010;
  unsigned lateBuffer = 0;
  static constexpr u64 ms = 93750;
  struct Peripheral {
    unsigned address = 0, step = 0;
    u64 addressAt = 0;
  } root, child;
  Peripheral *target = nullptr;
  const u8 *payload = nullptr;
  u8 device[18] = {18,1,0x00,0x02,0,0,0,8,0x34,0x12,0xcd,0xab,0,1,0,0,0,1};
  u8 config[32] = {
    9,2,32,0,1,1,0,0x80,50,
    9,4,0,0,2,8,6,0x50,0,
    7,5,0x83,2,64,0,0,
    7,5,0x02,2,64,0,0
  };

  const u8 hubDevice[18] = {18,1,0x10,1,9,0,0,64,0x11,0x11,0x22,0x22,0,1,0,0,0,1};
  const u8 hubConfig[25] = {
    9,2,25,0,1,1,0,0xc0,0,
    9,4,0,0,1,9,0,0,0,
    7,5,0x81,3,1,0,12
  };
  const u8 hubDesc[9] = {9,0x29,4,1,0,1,0,0,0xff};
  u8 portStatus[4]{};
  unsigned power = 0, change = 0, scans = 0, notifications = 0, portResets = 0;
  bool described = false, inserted = false, enabled = false, armed = false;
  static constexpr unsigned port = 3;
  u64 childResetAt = 0, scanAt = 0;

  void init() {
    scenario = std::getenv("IP64_STICK") ? std::getenv("IP64_STICK") : "flash";
    medium.reject = scenario == "hubfail" || scenario == "root-fail";
    medium.admin = scenario == "admin";
    medium.rootDisk = scenario.starts_with("root-");
    if (scenario == "root-full") {
      medium.rootBlocks = 1024 * 2048;
      medium.swapBlocks = 64 * 2048;
    }
    medium.readOnly = scenario == "root-ro" || scenario == "root-verify" || scenario == "root-fail";
    if (scenario == "mbr" || scenario == "gpt" || scenario == "gptbackup" ||
        scenario == "shell" || medium.admin || medium.rootDisk || scenario.starts_with("fsinfo-"))
      medium.partitions();
    rw = scenario == "hubrw" || medium.reject || medium.directory;
    nic.inject = scenario == "rtlfault";
    nic.rxTest = scenario == "rtlrx";
    nic.sequence = scenario == "rtlseq";
    nic.pace = scenario == "rtlpace";
    nic.drop = scenario == "rtldrop";
    if (scenario == "rtl8150" || nic.inject || nic.rxTest || nic.sequence ||
        nic.pace || nic.drop || scenario == "ecm") {
      nic.enabled = true;
      nic.rtl = scenario != "ecm";
      if (nic.rtl) {
        device[8] = 0xda; device[9] = 0x0b; device[10] = 0x50; device[11] = 0x81;
      }
    }
    hid.direct = scenario == "hid-direct";
    hid.enabled = hid.direct || scenario == "hid";
    if (hid.enabled) hid.attach(false);
    if (hid.direct || scenario == "root-ro") return;
    if (rw || nic.enabled || hid.enabled || scenario == "hub" || scenario == "hubplug" || scenario == "hubcycle") {
      hub = true;
      inserted = scenario != "hubplug";
      change = inserted ? 1 : 0;
    } else if (scenario == "invalid") config[2] = 0xff, config[3] = 0xff;
    else if (scenario == "other") config[14] = 0xff;
    else if (scenario != "flash" && scenario != "replug" && scenario != "empty" &&
             scenario != "timeout" && scenario != "stall") fail("Unknown USB peripheral");
  }

  // Run the installed administration tools from the SDK root. Each
  // command finishes before the next line is entered on the guest UART.
  std::string shell(unsigned step) {
    if (medium.rootDisk) {
      static const char* install[] = {
        "D=/hw/rdisk/usb0p2 && S=/romfs/irix.efs && mkfs -t efs -n 32768 $D && echo FORMATTED",
        "efscopy -n $S $D && echo DRY-RUN-OK",
        "efscopy -v $S $D && echo COPY-OK",
        "if efscopy $S $D; then false; else echo NONEMPTY-REJECTED; fi",
        "fsck -n $D && echo FSCK-OK",
        "sync && halt"
      };
      static const char* boot[] = {
        "df -k / && ls -l /hw/disk/root && ls /romfs && test ! -f /romfs/irix.efs && uname -a",
        "cd /var && TMPDIR=/var make -f /sdk/Makefile OPT=-O2 hello && ./hello && echo CC-OK",
        "echo USB-PERSISTED >/usb-proof && sync && halt"
      };
      static const char* full[] = {
        "df -k / && showprods -n ultra && test -f /usr/local/n64kit/nusys/sample/nu0/Makefile && echo KIT-OK",
        "su user -c 'cd /usr/people/user && cp -r /usr/src/PR/demos/autofill . && cd autofill && make -n default' && echo SMAKE-OK",
        "su user -c 'cd /usr/people/user/autofill && smake -J 1 FINAL=1 NOMAKEMASK=1 default && test -s rom' && echo AUTOFILL-OK",
        "cd /usr/local/n64kit/niff && nifftools/checknb2 niffapi/yellow-cube.niff >/tmp/cube.nt && echo CHECK-OK",
        "nifftools/nt2nb /tmp/cube.nt /tmp/cube.niff && cmp /tmp/cube.niff niffapi/yellow-cube.niff && echo NIFF-OK",
        "head -5 /tmp/cube.nt >/tmp/bad.nt; if nifftools/nt2nb /tmp/bad.nt /tmp/cube.niff; then echo UMASS-FAILED; else cmp /tmp/cube.niff niffapi/yellow-cube.niff && echo BAD-OK; fi",
        "cd nvfview && ./nvf2bin scene.nvf libexample/msn/load/cube.nvf /viewer.bin && test -s /viewer.bin && echo NVF-OK",
        "./nvf2bin scene.nvf libexample/mgk/chars/animal.nvf /animal.bin && echo ANIM-OK",
        "cd /tmp; man -c 1 ls > page && grep 'list contents of directory' page && echo MAN-OK",
        "man -c 1 cc > compiler && grep 'MIPSpro C compiler' compiler && echo IDO-MAN-OK",
        "man -c 1m inst > install && grep 'distribution image' install && echo INST-MAN-OK",
        "whatis ls && troff -a -man /usr/share/man/man1/ls.1 > typeset && test -s typeset && echo TROFF-OK",
        "inst -f /sdk/dist && inst -n -f /sdk/dist c_dev.man.relnotes && test ! -f /usr/relnotes/c_dev/TC && echo PREVIEW-OK",
        "inst -f /sdk/dist c_dev.man.relnotes && showprods -n c_dev && test -s /usr/relnotes/c_dev/TC && echo INST-OK",
        "inst -f /sdk/dist c_dev.man.relnotes && echo REINSTALL-OK",
        "cd /var && TMPDIR=/var make -f /sdk/Makefile OPT=-O2 hello && ./hello && echo CC-OK",
        "TMPDIR=/var make -f /sdk/N64.mk bars.z64 && test -s bars.z64 && echo ROM-OK",
        "swap -a -p 1 /hw/disk/usb0p3 && swap -l && echo SWAP-OK",
        "cd /usr/people/user && mkdir scratch && TMPDIR=/usr/people/user/scratch && export TMPDIR",
        "echo '#include <iostream.h>' > test.c++; echo 'int main(){ cout << \"CXX-OK\" << endl; return 0; }' >> test.c++; CC test.c++ -o testcpp && ./testcpp",
        "cp -r /usr/src/PR/demos_old/cptest . && (cd cptest && make default && test -s rom && makemask rom) && echo CPTEST-OK",
        "cp -r /usr/src/PR/demos/topgun . && (cd topgun && make av8b.c && grep gsSPEndDisplayList av8b.c >/dev/null) && echo FLT-OK",
        "D=/usr/src/PR/demos/gs2dex; subimg $D/L2_TV.rgb cut.rgb 4 19 8 15 && imgsize cut.rgb && file cut.rgb && toppm cut.rgb cut.ppm && perl $D/ppm8to5.perl <cut.ppm >tiny.ppm && test -s tiny.ppm && echo IMAGE-OK",
        "swap -d /hw/disk/usb0p3 && echo UNSWAP-OK",
        "sync && halt"
      };
      std::string command;
      if (scenario == "root-copy" && step < sizeof install / sizeof *install) command = install[step];
      else if (scenario == "root-rw" && step < sizeof boot / sizeof *boot) command = boot[step];
      else if (scenario == "root-full" && step < sizeof full / sizeof *full) command = full[step];
      else if (!step && scenario == "root-ro") command = "df -k / && test -x /usr/bin/cc && echo ARES-DONE";
      // The IRIX shell aborts the current command list on a redirection error.
      else if (!step && scenario == "root-fail") command = "if (echo test >/usb-proof); then echo UMASS-FAILED; else df -k / && echo ARES-DONE; fi";
      else if (!step && scenario == "root-verify") command = "cat /usb-proof && df -k / && fsck -t efs -n /hw/rdisk/root && echo ARES-DONE";
      else fail("Unexpected USB root prompt");
      return command + " || echo UMASS-FAILED\r";
    }
    if (medium.admin) {
      auto add = [](unsigned index, const char* label, const char* type = "") {
        const auto& part = test_volumes[index - 1];
        return "fdisk -g -a -b " + std::to_string(part.start) + " -s " +
          std::to_string(part.count) + " -l " + label + type + " $D " + std::to_string(index);
      };
      static const std::string setup[] = {
        "D=/hw/rdisk/usb0 && fdisk -l $D",
        "fdisk -T -t 0x0b $D 1 && fdisk -p $D",
        "fdisk -g -m -n $D && fdisk -g -m $D && fdisk -l $D",
        "if fdisk -d $D 1; then false; else echo PROTECTIVE-MBR; fi",
        "fdisk -g -c $D && test ! -c ${D}p1",
        add(1, "FAT32"), add(2, "EFS"),
        add(3, "SWAP", " -t 0657fd6d-a4ab-43c4-84e5-0933c84b4f4f"), add(4, "OLD"),
        "fdisk -g -d $D 4 && test ! -c ${D}p4",
        add(4, "DATA") + " && gpt -p $D",
        "mkfs -t fat16 -n IRIX16 ${D}p4 && fstyp ${D}p4",
        "mkfs -t efs ${D}p2 && fstyp ${D}p2",
        "mkfs -t fat32 -n IRIX32 ${D}p1 && fstyp ${D}p1",
        "mkdir /var/a && mount -t fat /hw/disk/usb0p1 /var/a",
        "if mkfs -t fat32 ${D}p1 || gpt -d $D 4; then false; else echo MOUNT-BUSY; fi",
        "echo IP64 > /var/a/fsi && umount /var/a",
        "mount -t efs /hw/disk/usb0p2 /var/a && echo IP64 >/var/a/test && umount /var/a",
        "mount -t fat /hw/disk/usb0p4 /var/a && echo IP64 >/var/a/test && umount /var/a",
        // Corrupt only the primary FSInfo of the freshly formatted test volume.
        "dd if=/dev/zero of=${D}p1 bs=512 seek=1 count=1",
        "fsck -n ${D}p1; test $? = 4",
        "fsck -y ${D}p1; test $? = 1 && echo FSINFO-REPAIRED",
        "swap -a -p 1 /hw/disk/usb0p3 && swap -l",
        "if fdisk -g -d $D 3; then false; else echo SWAP-BUSY; fi",
        "swap -d /hw/disk/usb0p3 && echo UMASS-REPLUG && sleep 2",
        "fdisk -p $D && fsck -n ${D}p2 && echo EFS-CHECKED",
        "fsck -n ${D}p4 && fsck -n ${D}p1 && echo FAT-CHECKED",
        "echo ARES-DONE"
      };
      if (step >= sizeof setup / sizeof *setup) fail("USB admin test overrun");
      return setup[step] + " || echo UMASS-FAILED\r";
    }
    static const bool legacy = std::getenv("IP64_LEGACY_TOOLS") != nullptr;
    static const char* commands[] = {
      "su user -c 'lsusb && lsusb -t && hinv -t usb'",
      "mkdir /var/a /var/b /var/c",
      "mount -t fat /hw/disk/usb0p1 /var/a && mount -t fat -o uid=100,gid=100,umask=077 /hw/disk/usb0p4 /var/b",
      "mount -t efs /hw/disk/usb0p2 /var/c && df -k",
      "su user -c 'whoami && mkdir /var/a/upload /var/b/upload && echo IRIX32 >/var/a/tmp && echo IRIX16 >/var/b/tmp'",
      "su user -c 'mv /var/a/tmp \"/var/a/upload/Long file name.txt\" && mv /var/b/tmp \"/var/b/upload/Long file name.txt\"'",
      "ls -ld /var/a/upload /var/b/upload",
      "su user -c 'cp /etc/sys_id \"/var/a/upload/IRIX data.bin\"'",
      // The prebuilt 6.2 cp requires chmod on newly copied directories.
      legacy ? "su user -c 'mkdir /var/b/tree && cp \"/var/a/upload/IRIX data.bin\" /var/b/tree'" :
               "su user -c 'cp -r /var/a/upload /var/b/tree'",
      "echo mode >/var/src && chmod 751 /var/src && (umask 027 && cp /var/src /var/new) && ls -l /var/new",
      "echo old >/var/existing && chmod 600 /var/existing && cp /var/src /var/existing && ls -l /var/existing",
      "(umask 077 && cp -p /var/src /var/copy) && ls -l /var/copy && cmp /var/src /var/existing",
      "mkdir /var/d && chmod 555 /var/d && cp -r /var/d /var/dircopy && ls -ld /var/dircopy",
      "umount /var/b && mount -t fat -o umask=022 /hw/disk/usb0p4 /var/b",
      "su user -c 'test -r /var/b/upload && test ! -w /var/b/upload && echo FAT-MASK-OK'",
      "echo IP64-USB >/var/c/irix.txt && sync",
      "umount /var/a && umount /var/b && umount /var/c",
      // Only the disposable test disk has a known, disjoint swap partition.
      // The 6.2 binary expects SGI /dev/rdsk for its overlap check.
      legacy ? "swap -a -i -p 1 /hw/disk/usb0p3" : "swap -a -p 1 /hw/disk/usb0p3",
      "swap -l && swap -d /hw/disk/usb0p3",
      "echo UMASS-REPLUG && sleep 1",
      "lsusb && hinv -t usb && if hinv -s -t usb -u 2; then false; else test $? = 1; fi",
      "echo UMASS-REPLUG && sleep 2",
      "lsusb && hinv -t usb -u 2",
      "mount -r -t fat /hw/disk/usb0p1 /var/a && mount -r -t fat /hw/disk/usb0p4 /var/b",
      "mount -r -t efs /hw/disk/usb0p2 /var/c",
      "cmp /etc/sys_id '/var/a/upload/IRIX data.bin' && cmp /etc/sys_id '/var/b/tree/IRIX data.bin' && echo FAT-CP-OK",
      "cat '/var/a/upload/Long file name.txt' '/var/b/upload/Long file name.txt' /var/c/irix.txt",
      "umount /var/a && umount /var/b && umount /var/c && cat /etc/mtab && echo ARES-DONE"
    };
    if (step >= sizeof commands / sizeof *commands) fail("USB shell test overrun");
    return std::string(commands[step]) + " || echo UMASS-FAILED\r";
  }

  // One report per completed port scan. Alternate insert, remove, insert.
  // A driver which only scans at power-up cannot pass this test.
  void interrupt(CartUSB& usb) {
    auto& r = usb.regs;
    auto& ram = usb.ram;
    if (!(r[0x54/4] & 2)) return;
    auto& buf = ram[0x88/4];
    if (!(buf & 0x400)) return;
    const auto ctrl = ram[8/4], addr = ctrl & 0xffff;
    if (power != 0x1e || r[1] != (0x10000 | root.address) ||
        (ctrl & 0xffff0000) != 0xac0b0000 || addr < 0x1c0 || addr >= sizeof usb.ram ||
        (addr & 63) || buf != (0x4401 | ((notifications & 1) << 13)))
      fail("Bad periodic hub endpoint, interval, buffer or toggle");
    armed = true;
    if (phase != Setup || scans <= notifications) return;
    if (hid.enabled) {
      if (!cycle || notifications == 2) return;
      if (inserted && n::cpu.profile.cpuCycles - hid.heldAt < 100*ms) return;
      cycle = false;
      if (!inserted) {
        if (r[0x54/4] != 2) fail("Stale periodic endpoint after HID detach");
        hid.attach(true);
      }
    } else if (nic.enabled) {
      if (!cycle || notifications == 2 || nic.nak || ram[0x100/4] != 0xa0000180) return;
      cycle = false;
      if (!inserted) {
        nic.ready = nic.selected = false;
        nic.init = nic.inPID = nic.outPID = 0;
      }
    } else if (rw) {
      if (!cycle || notifications == 2) return;
      if (!notifications) {
        if (medium.dirty || (medium.directory ? !medium.flushes : medium.flushes != 2))
          fail("Write returned before flush");
        medium.changed = true;
        // Keep the stick detached until the shell checks the inventory.
        if (scenario == "shell") cycle = false;
      }
    } else if (scenario != "hubplug" || notifications == 3) return;
    if (change || (inserted && child.step != 6)) fail("Unfinished hub scan");
    inserted = !inserted;
    enabled = false;
    change = 1;
    ram[addr/4] = 1u << port;
    buf = (buf & ~0x400u) | 0x8000;
    r[0x5c/4] |= 4; // RP2040-E3: the periodic selector must be ignored.
    r[0x58/4] |= 4;
    ++notifications;
    armed = false;
  }

  void classRequest(unsigned request, unsigned value, unsigned index) {
    if (request == 0x06a0 && value == 0x2900 && !index && length == sizeof hubDesc) {
      described = true;
      payload = hubDesc;
      return;
    }
    if (!described || !index || index > hubDesc[2]) fail("Bad hub port or descriptor");
    if (request == 0x0323 && value == 8 && !length) {
      power |= 1u << index;
      return;
    }
    if (power != 0x1e) fail("Hub not powered");
    if (request == 0xa3 && !value && length == sizeof portStatus) {
      portStatus[0] = index == port ? unsigned(inserted) | (enabled ? 2 : 0) : 0;
      portStatus[1] = index == port && hid.combined ? 3 : 1;
      portStatus[2] = index == port ? change : 0;
      payload = portStatus;
      return;
    }
    if (index != port || length) fail("Bad port feature request");
    if (request == 0x0123 && (value == 16 || value == 20) && (change & (1u << (value - 16)))) {
      change &= ~(1u << (value - 16));
    } else if (request == 0x0323 && value == 4 && inserted && !change) {
      child = {};
      ++portResets;
      enabled = true;
      childResetAt = n::cpu.profile.cpuCycles;
      change = 0x10;
    } else fail("Unexpected hub port feature");
  }

  void setup(CartUSB& usb, u64 now) {
    unsigned address = usb.regs[0], request = usb.ram[0], index = usb.ram[1] & 0xffff;
    length = usb.ram[1] >> 16;
    bool downstream = hub && root.address && address != root.address;
    bool isHub = hub && !downstream;
    if (hid.enabled && bool(usb.regs[0x4c/4] & 0x40) != (downstream && hid.combined))
      fail("Incorrect control preamble for HID port speed");
    if (downstream && (!enabled || change || now - childResetAt < 10*ms))
      fail("Downstream request before port reset and recovery");
    target = downstream ? &child : &root;
    if (address != target->address || (address && now - target->addressAt < 2*ms))
      fail("Wrong USB target address or recovery interval");
    packet = isHub ? hubDevice[7] : device[7];
    offset = 0;
    pid = 1;
    payload = nullptr;
    unsigned step = target->step;
    if (step < 6) {
      unsigned next = downstream ? 2 : 1;
      const unsigned req[] = {0x01000680,(next << 16) | 0x0500,0x01000680,
                              0x02000680,0x02000680,0x00010900};
      auto cfg = isHub ? hubConfig : nic.enabled ? nic.config() : hid.enabled ? hid.config.data() : config;
      const unsigned len[] = {8,0,18,9,isHub || nic.enabled || hid.enabled ? unsigned(cfg[2]) : 32u,0};
      if (request != req[step] || index || length != len[step]) fail("Unexpected USB setup packet");
      payload = step < 3 ? (isHub ? hubDevice : device) : cfg;
    } else if (isHub) {
      classRequest(request & 0xffff, request >> 16, index);
    } else if (hid.enabled) {
      payload = hid.setup(request, index, length);
    } else if (nic.enabled) {
      payload = nic.setup(request, index, length);
    } else if (request == 0xfea1 && !index && length == 1) {
      ++medium.luns;
      payload = &medium.lun;
    } else fail("Unexpected request to configured device");
  }

  void finish(CartUSB& usb, u64 now) {
    if (target->step == 1) {
      target->address = usb.ram[0] >> 16;
      target->addressAt = now;
    }
    if (target->step < 6) {
      if (++target->step == 6 && (!hub || target == &child)) {
        ++complete;
        if (!nic.enabled && !hid.enabled) medium.attach(scenario);
      }
    } else if (usb.ram[0] == 0xa3 && (usb.ram[1] & 0xffff) == hubDesc[2]) {
      ++scans;
      scanAt = now;
    }
    phase = Setup;
  }

  // Sample attachment at the root port. Leave a device disconnected for
  // several polls after pulling it during the first device descriptor.
  void sample(CartUSB& usb) {
    auto& r = usb.regs;
    if (r[0x40/4] != 3) fail("Root port polled without HOST_NDEVICE");
    if (bulkAt && n::cpu.profile.cpuCycles >= bulkAt) {
      r[0x58/4] |= 1;
      r[0x50/4] |= 0x40000;
      bulkAt = 0;
    } else if (bulkAt && (r[0x50/4] & 0x10000000) && scenario == "hubrw" &&
               bulkAt - n::cpu.profile.cpuCycles < ms/2) {
      // A one-frame poll followed by delay(1) misses this window.
      if (medium.op == 0x28) polledRead = true;
      if (medium.op == 0x2a) polledWrite = true;
    }
    ++polls;
    if (hub && present) interrupt(usb);
    if (hid.direct && root.step == 6) hid.poll(usb, root.address);
    if (hid.enabled && inserted && child.step == 6) hid.poll(usb, child.address);
    if (scenario == "empty") return;
    // Announce the hub after the normal 15-second root timeout has expired.
    if (scenario == "root-verify" && n::cpu.profile.cpuCycles < 17000*ms) return;
    // On N64cart a full-speed drive did not register with just the
    // pull-downs enabled. Do not announce it until the host starts SOF.
    if (!present && !(r[CartUSB::sie/4] & 0x200)) return;
    if (!present && (!unplugged || polls >= 3)) {
      if (hub && unplugged) {
        if (r[0x54/4] || usb.ram[8/4] || usb.ram[0x88/4])
          fail("Detached hub still owns a periodic slot");
        power = 0;
        described = enabled = armed = false;
        change = 1;
      }
      present = true;
      connectedAt = n::cpu.profile.cpuCycles;
      r[0x50/4] |= hid.direct ? 0x100 : 0x200;
      r[0x8c/4] |= 1;
    } else if (!unplugged && ((scenario == "replug" && phase == Data) ||
               (scenario == "hubcycle" && armed && scans == 1 &&
                n::cpu.profile.cpuCycles - scanAt > 10*ms))) {
      present = false;
      unplugged = true;
      polls = 0;
      r[0x50/4] = 0;
      r[0x8c/4] |= 1;
      if (!hub) device[7] = 64;
    }
  }

  void write(CartUSB& usb, unsigned pa, unsigned value) {
    auto& r = usb.regs;
    auto& ram = usb.ram;
    if (pa == USB_CTRL) {
      if (value & ~1u) fail("Host enabled ECM interrupts or byte swap");
      usb.write(pa, value);
      if (value & 1) r[0x6c/4] = nakReset;
      return;
    }
    if (pa == CartUSB::regBase + 0x50) {
      if (value & 0x300) r[0x8c/4] &= ~1u;
      r[0x50/4] &= ~(value & ~0x300u);
      return;
    }
    if (pa == CartUSB::regBase + 0x58) {
      r[0x58/4] &= ~value;
      return;
    }
    if (pa == CartUSB::ramBase + 0x80 && (value & 0x400) &&
        ram[0x80/4] != (value & ~0x400u)) fail("EPX ownership published too early");
    unsigned prev = r[0x4c/4];
    usb.write(pa, value);
    if (pa != CartUSB::regBase + 0x4c) return;
    if (r[0x40/4] != 3 || r[0x74/4] != 9 || r[0x78/4] != 12 ||
        !(value & 0x8000) || (value & 0x10000)) fail("Bad USB host PHY setup");
    auto now = n::cpu.profile.cpuCycles;
    if (value & 0x2000) {
      if (!present || now - connectedAt < 100*ms) fail("USB debounce too short");
      ++resets;
      root = {};
      phase = Setup;
      resetAt = now;
      r[0x4c/4] &= ~0x2000u;
      return;
    }
    if (value & 0x10) {
      if (retryAt) {
        // Allow for 60 us of PI latency between a NAK and STOP.
        if (now + 60*ms/1000 >= retryAt) fail("Empty IN retry can overtake STOP");
        retryAt = 0;
      }
      if (lateBuffer) {
        // The last IN completed as STOP reached EPX. RP2040-E4 can
        // leave the low half unchanged, including the AVAIL bit.
        r[0x5c/4] = 1;
        ram[0x80/4] |= lateBuffer << 16;
        lateBuffer = 0;
        r[0x58/4] |= 1;
        r[0x50/4] |= 0x40000;
        nic.lateDone = true;
      }
      if (nic.nak) nic.nak = false;
      else ++aborts;
      r[0x4c/4] &= ~0x10u;
      return;
    }
    if (!(value & 1)) return;
    r[0x4c/4] &= ~1u;
    bool bulk = ram[0x100/4] == 0xa8000180;
    bool framing = hid.direct ? (value & 0x600) == 0x400 : bool(value & 0x200);
    if (bulkAt || !present || !resets || now - resetAt < 10*ms || !framing ||
        prev != (value & ~1u) || (!bulk && ram[0x100/4] != 0xa0000180) ||
        (r[0x50/4] & 0x40000) || (r[0x58/4] & 1))
      fail("Bad host transaction, address, recovery interval or stale completion");
    ++transactions;
    unsigned cmd = value & 14;
    if (bulk) {
      auto& dev = hub ? child : root;
      if (phase != Setup || dev.step != 6 || (r[0] & 0xffff) != dev.address ||
          (hub && (!enabled || !inserted)) || (!nic.enabled && !medium.luns))
        fail("Bulk transfer before configuration or to wrong address");
      if (nic.enabled) {
        unsigned poll = r[0x6c/4];
        if ((poll & 0x3ff) != (nakReset & 0x3ff))
          fail("Network poll changed the low-speed NAK delay");
        if ((cmd != 8 || nic.received) && poll != nakReset)
          fail("Network poll delay leaked into a data transaction");
        if (!nic.bulk(usb, cmd, r[0] >> 16)) {
          if (nic.sequence && cmd == 8 && (r[0x50/4] & 0x10000000))
            retryAt = now + ((poll >> 16) & 1023)*ms/1000;
          return;
        }
      } else {
        // Replay NAK_REC | RX_TIMEOUT mid-WRITE(10), as seen on the
        // cartridge. Preserve the already accepted prefix and PID.
        if (scenario == "hubrw" && medium.phase == USBMedium::DataOut &&
            medium.pos == 128 && !diskOutTimeout) {
          diskOutTimeout = true;
          r[0x50/4] |= 0x18000000;
          return;
        }
        medium.packet(usb, cmd, r[0] >> 16, ram[0x80/4]);
      }
    } else if (phase == Setup) {
      if (cmd != 2) fail("Expected SETUP");
      setup(usb, now);
      if (scenario == "timeout") return;
      if (scenario == "stall") {
        r[0x50/4] |= 0x20000000;
        return;
      }
      phase = length ? Data : Status;
    } else {
      unsigned n = std::min(packet, length - offset);
      bool in = (phase == Data) == bool(ram[0] & 0x80);
      unsigned buf = ram[0x80/4];
      if (cmd != (in ? 8u : 4u) || buf != (0x4400u | (pid << 13) | (in ? 0 : 0x8000) | n))
        fail("Bad control data or status direction, toggle or length");
      if (phase == Data) {
        if (!in && hid.enabled) {
          if (!hid.output(usb, n)) {
            r[0x50/4] |= 0x20000000;
            phase = Setup;
            return;
          }
          offset += n;
        } else if (!in) {
          if (!nic.enabled || n != 1) fail("Unexpected control OUT data");
          nic.reg(usb, ram[0] >> 16, usb.byte(0x180));
          ++offset;
        } else if (!payload) fail("Missing descriptor data");
        for (unsigned i = 0; in && i < n; ++i) {
          auto& w = ram[(0x180 + i)/4];
          if (!(i % 4)) w = 0;
          w |= unsigned(payload[offset++]) << (8*(i%4));
        }
        pid ^= 1;
        if (offset == length) phase = Status, pid = 1;
      } else {
        finish(usb, now);
      }
    }
    if (cmd != 2) {
      bool in = cmd == 8;
      unsigned buf = ram[0x80/4];
      // RP2040-E4. Leave the low half untouched on BUF1 completions.
      auto& select = r[0x5c/4];
      select ^= 1;
      unsigned result = (buf & ~0x8400u) | (in ? 0x8000 : 0);
      if (bulk && in && scenario == "hubrw" && !diskInSeq &&
          medium.op == 0x28 && medium.pos == 128) {
        // EPX has the expected IN despite a sticky sequence error.
        // STOP exposes the completed high half of the control word.
        diskInSeq = true;
        r[0x50/4] |= 0x80000000u;
        lateBuffer = result;
        return;
      }
      if (bulk && in && nic.sequence && usb.peer.reply.size() == 132) {
        // Replay TRANS_COMPLETE and DATA_SEQ_ERROR together. For
        // the next matching PID, publish BUF1 only when STOP arrives.
        r[0x50/4] |= 0x80000000u;
        if (++nic.seqPhase == 3) {
          lateBuffer = result;
          nic.nak = true;
          return;
        }
        select = 0;
        nic.nak = true;
      }
      if (bulk && in && nic.rxTest && nic.silentPackets == 2 && !nic.lateDone &&
          nic.received == 0 && (buf & 1023) == 46) {
        // 1514 bytes including Ethernet header plus the RTL status.
        lateBuffer = result;
        ram[0x80/4] = (buf & ~1023u) | 64;
        nic.nak = true;
        return;
      }
      if (bulk && in && nic.fault == USBNet::Silent) {
        // A retry took ownership before STOP. Deliver its completion
        // afterwards and verify the guest consumes the first 64 bytes.
        nic.fault = USBNet::LateIn;
        select = 0;
        ram[0x80/4] = result;
        r[0x50/4] |= 0x10000000;
        nic.nak = true;
        bulkAt = now + 60*ms/1000;
        return;
      }
      ram[0x80/4] = (select & 1) ? (result << 16) | buf : result;
      if (bulk && in && nic.pace && usb.peer.reply.size() == 1518 &&
          nic.received > 64 && nic.received <= 13 * 64) {
        // Each packet progresses inside 100 ms. The frame spans more
        // than 100 ms and the endpoint NAKs while waiting for data.
        r[0x50/4] |= 0x10000000;
        bulkAt = now + 10*ms;
        ++nic.paced;
        return;
      }
      // Hold bulk completion for 60 us. Also exercise the long wait on
      // a flash cache flush in the failure/recovery case.
      if (bulk && rw) {
        bulkAt = now + (medium.reject && medium.op == 0x35 ? 3*ms : 60*ms/1000);
        // NAK the first data packet of READ(10) and WRITE(10) for two frames.
        if (medium.pos == 64 && scenario == "hubrw" &&
            (medium.op == 0x28 || medium.op == 0x2a)) {
          r[0x50/4] |= 0x10000000;
          bulkAt = now + 2*ms;
        }
        return;
      }
      r[0x58/4] |= 1;
    }
    r[0x50/4] |= 0x40000;
  }

  void check() const {
    std::fprintf(stderr, "USB %s resets=%u transactions=%u complete=%u aborts=%u "
                 "port-resets=%u scans=%u reports=%u\n", scenario.c_str(), resets,
                 transactions, complete, aborts, portResets, scans, notifications);
    if (hid.enabled) hid.verify();
    else if (!nic.enabled) medium.check(scenario == "other" ? 0 : complete, rw);
    if (scenario == "empty") {
      if (!polls || resets || transactions || aborts) fail("Empty port failed");
    } else if (scenario == "timeout" || scenario == "stall" || scenario == "invalid") {
      if (complete || resets != 1 || (scenario == "invalid" ?
          root.step != 4 || aborts : transactions != 1 || aborts != 1))
        fail("USB error recovery failed");
    } else if (hub) {
      if (scenario == "hubrw" && (!polledRead || !polledWrite))
        fail("Host stopped polling during a short USB disk NAK");
      unsigned events = (rw && !medium.rootDisk) || nic.enabled || hid.enabled ? 2 : scenario == "hubplug" ? 3 : 0;
      unsigned boots = scenario == "hubcycle" ? 2 : 1;
      if (scenario == "hubrw" && (!diskOutTimeout || !diskInSeq))
        fail("Missing disk packet recovery");
      if (resets != boots || aborts != unsigned(hid.stalled) + diskOutTimeout + diskInSeq ||
          root.step != 6 || !described || !enabled || change ||
          complete != (events ? 2u : boots) || portResets != complete || !armed ||
          notifications != events || scans != events + boots)
        fail("Incomplete hub enumeration or change handling");
    } else if (complete != 1 || aborts != unsigned(unplugged) || resets != (scenario == "replug" ? 2u : 1u))
      fail("Missing USB enumeration");
  }
};
