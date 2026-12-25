// Host-mode test adapters share the isolated Ethernet peer with the
// device-mode tests. The model sees RP2040 transactions, not guest calls.
struct USBNet {
  bool inject = false;
  bool rxTest = false, pace = false, drop = false, lateDone = false;
  bool sequence = false;
  unsigned seqPhase = 0;
  unsigned silentPackets = 0, paced = 0, dropPhase = 0;
  enum Stage { Start, Stalled, Resumed, LostAck, Wedged, Reset, OutCleared,
               InCleared, Silent, LateIn } fault = Start;
  bool enabled = false, rtl = false, nak = false, selected = false, ready = false;
  unsigned init = 0, received = 0, inPID = 0, outPID = 0, empty = 0, boundary = 0;
  static constexpr u8 realtek[] = {
    9,2,39,0,1,1,0,0x80,50, 9,4,0,0,3,255,0,0,0,
    7,5,0x81,2,64,0,0, 7,5,2,2,64,0,0, 7,5,0x83,3,8,0,100
  };
  static constexpr u8 ethernet[] = {
    9,2,80,0,2,1,0,0x80,50, 9,4,0,0,1,2,6,0,0,
    5,0x24,0,0x10,1, 5,0x24,6,0,1, 13,0x24,15,4,0,0,0,0,0xea,5,0,0,0,
    7,5,0x81,3,16,0,9, 9,4,1,0,0,10,0,0,0, 9,4,1,1,2,10,0,0,0,
    7,5,0x84,2,64,0,0, 7,5,5,2,64,0,0
  };
  const u8* config() const { return rtl ? realtek : ethernet; }
  const u8* setup(unsigned req, unsigned index, unsigned len) {
    static constexpr u8 lang[] = {4,3,9,4};
    static constexpr u8 mac[] = {26,3,'0',0,'2',0,'6',0,'4',0,'0',0,'0',0,
                                 '0',0,'0',0,'0',0,'0',0,'1',0,'0',0};
    static constexpr u8 zero = 0;
    if (inject && req == 0x0102 && !len && ready) {
      if ((fault == Stalled || fault == Reset) && index == 2) {
        outPID = 0;
        fault = fault == Stalled ? Resumed : OutCleared;
      } else if (fault == OutCleared && index == 0x81) {
        inPID = 0;
        fault = InCleared;
      } else fail("Wrong RTL8150 halt recovery");
      return nullptr;
    }
    if (rtl && !index) {
      if (req == 0x012e05c0 && len == 1 && init == 1) return &zero;
      if (req == 0x012005c0 && len == 6 && init == 1) return EchoPeer::guest;
      if ((req & 0xffff) == 0x540 && len == 1) return nullptr;
    }
    if (!rtl) {
      if (req == 0x03000680 && !index && len == 4) return lang;
      if (req == 0x03040680 && index == 0x409 && len == 26) return mac;
      if (req == 0x00010b01 && index == 1 && !len) {
        selected = true;
        return nullptr;
      }
      if (req == 0x000e4321 && !index && !len && selected) {
        ready = true;
        return nullptr;
      }
    }
    fail("Unexpected USB NIC request");
    return nullptr;
  }
  void reg(CartUSB& usb, unsigned offset, unsigned value) {
    static constexpr unsigned writes[] = {0x12e10,0x1309e,0x12fd8,0x12e0c};
    if (ready && fault == Wedged && usb.peer.packet.size() == 128) {
      usb.peer.packet.clear();
      ready = false;
      init = 0;
      fault = Reset;
    }
    if (!rtl || ready || writes[init++] != (offset << 8 | value)) fail("RTL8150 setup");
    ready = init == 4;
  }
  bool bulk(CartUSB& usb, unsigned cmd, unsigned ep) {
    auto& buf = usb.ram[0x80/4];
    bool in = cmd == 8;
    unsigned n = buf & 1023;
    auto& pid = in ? inPID : outPID;
    if (!ready || nak || (!in && cmd != 4) || (in ? n != 64 : n > 64) ||
        ep != (rtl ? (in ? 1 : 2) : (in ? 4 : 5)) ||
        buf != (0x4400u | (pid << 13) | (in ? 0 : 0x8000) | n))
      fail("Incorrect USB network endpoint, size or PID");
    auto& peer = usb.peer;
    peer.timeMode = EchoPeer::TimeMode::DNS;
    if (sequence && in && peer.reply.size() == 132 && seqPhase == 1) {
      // An old PID must never be consumed. Require the next IN to
      // request the same bytes with the original PID.
      ++seqPhase;
      buf = (buf ^ 0x2000u) & ~0x400u;
      usb.regs[0x5c/4] = 0;
      usb.regs[0x58/4] |= 1;
      usb.regs[0x50/4] |= 0x80040000u;
      buf |= 0x8000;
      nak = true;
      return false;
    }
    if (in && drop && peer.reply.size() == 132 && dropPhase < 5) {
      // Prepend a 70-byte transfer. Lose all three attempts after
      // byte 64. Its six-byte tail must not cause a second Ierrs.
      ++dropPhase;
      if (dropPhase > 1 && dropPhase < 5) {
        nak = true;
        return false;
      }
      pid ^= 1;
      for (unsigned i = 0; i < 64; i += 4) usb.ram[(0x180+i)/4] = 0;
      buf = (buf & ~1023u) | (dropPhase == 1 ? 64 : 6);
      return true;
    }
    if (rxTest && in && peer.reply.size() == 1518 &&
        ((!silentPackets && received == 896) || (silentPackets == 1 && received == 1408))) {
      // Match the two untouched buffers captured on the real adapter.
      // The next token must request the same bytes with the same PID.
      ++silentPackets;
      nak = true;
      return false;
    }
    if (inject && !in) {
      // First ICMP frame: STALL before accepting data, then lose a
      // handshake on packet two. Check the retry's PID above.
      if (fault == Start && n == 64 && peer.packet.empty() && usb.byte(0x180+23) == 1 &&
          usb.byte(0x180+12) == 8 && !usb.byte(0x180+13)) {
        usb.regs[0x50/4] |= 0x20000000;
        nak = true;
        fault = Stalled;
        return false;
      }
      if (fault == Resumed && peer.packet.size() == 64) {
        usb.regs[0x50/4] |= 0x08000000;
        nak = true;
        fault = LostAck;
        return false;
      }
      // Hardware trace: the terminal 42-byte packet stays AVAIL|FULL,
      // with no handshake or TRANS_COMPLETE. A MAC reset would lose it.
      if (fault == InCleared && peer.packet.size() == 1472 && n == 42) {
        fault = Silent;
        nak = true;
        return false;
      }
      // Never accept the third packet of the full-size frame until
      // a MAC reset discards the prefix. Do not reset the hub.
      if ((fault == LostAck || fault == Wedged) && peer.packet.size() == 128 && n == 64) {
        usb.regs[0x50/4] |= 0x10000000;
        nak = true;
        fault = Wedged;
        return false;
      }
    }
    if (in && peer.reply.empty()) {
      usb.regs[0x50/4] |= 0x10000000;
      nak = true;
      ++empty;
      return false;
    }
    pid ^= 1;
    if (in) {
      auto& data = peer.reply;
      n = std::min<size_t>(64, data.size() - received);
      for (unsigned i = 0; i < n; ++i) {
        auto& w = usb.ram[(0x180+i)/4];
        if (!(i % 4)) w = 0;
        w |= unsigned(data[received++]) << (8*(i%4));
      }
      buf = (buf & ~1023u) | n;
      if (n < 64) {
        data.clear();
        received = 0;
      }
    } else {
      for (unsigned i = 0; i < n; ++i) peer.packet.push_back(usb.byte(0x180+i));
      if (peer.packet.size() > 1514) fail("Oversized host Ethernet frame");
      if (n < 64) {
        if (rtl && n == 1 && peer.packet.size() == 129 && !peer.packet.back()) {
          ++boundary;
          peer.packet.pop_back();
        }
        if (!rtl && !n) ++boundary;
        if (!peer.reply.empty()) fail("Overlapping Ethernet test replies");
        peer.receive();
        peer.packet.clear();
        if (rtl && !peer.reply.empty()) peer.reply.insert(peer.reply.end(), {0,0,0,0});
      }
    }
    return true;
  }
  void check(const EchoPeer& p) const {
    if (sequence && (seqPhase != 3 || !lateDone))
      fail("Missing RTL8150 sequence recovery");
    if (rxTest && (silentPackets != 2 || !lateDone))
      fail("Missing RTL8150 receive recovery");
    if (pace && paced != 12) fail("Missing RTL8150 paced receive");
    if (drop && dropPhase != 5) fail("Missing RTL8150 frame discard");
    if (inject && fault != LateIn) fail("Incomplete RTL8150 recovery");
    std::fprintf(stderr, "USB NIC DHCP=%u ARP=%u ping=%u idle=%u boundary=%u\n",
                 p.dhcp, p.arp, p.echo, empty, boundary);
    if (!ready || !empty || !boundary || p.dhcp < 2 || !p.arp || p.echo != 3)
      fail("Incomplete USB adapter test");
  }
};
