// Isolated Ethernet peer for the guest. No host networking.
struct EchoPeer {
  using Frame = std::vector<unsigned char>;
  static constexpr unsigned char host[] = {2, 0x64, 0, 0, 0, 1};
  static constexpr unsigned char guest[] = {2, 0x64, 0, 0, 0, 0x10};
  static constexpr unsigned char hostIP[] = {192, 0, 2, 1};
  static constexpr unsigned char guestIP[] = {192, 0, 2, 2};
  static constexpr unsigned char dnsIP[] = {192, 168, 2, 1};
  static constexpr unsigned char renewedDNS[] = {203, 0, 113, 53};
  static constexpr unsigned char remoteIP[] = {198, 51, 100, 7};
  Frame packet, reply;
  unsigned arp = 0, echo = 0, dns = 0, remote = 0;
  unsigned dhcp = 0, xid = 0, ntp = 0;
  enum class TimeMode { None, DNS, DHCP, Offline };
  TimeMode timeMode = TimeMode::None;
  bool dropRenewal = false, dropped = false;

  // Unsolicited ARP for an unused address. No guest reply is expected.
  void probe() {
    reply.assign(60, 0);
    std::memset(reply.data(), 0xff, 6);
    std::memcpy(reply.data() + 6, host, 6);
    static constexpr unsigned char request[] = {8, 6, 0, 1, 8, 0, 6, 4, 0, 1};
    std::memcpy(reply.data() + 12, request, sizeof(request));
    std::memcpy(reply.data() + 22, host, 6);
    std::memcpy(reply.data() + 28, hostIP, 4);
    std::memcpy(reply.data() + 38, guestIP, 4);
    reply[41] = 254;
  }

  static unsigned word(const unsigned char* p) { return p[0] << 8 | p[1]; }
  static void put(unsigned char* p, unsigned value) { p[0] = value >> 8; p[1] = value; }
  static unsigned checksum(const unsigned char* p, unsigned len) {
    unsigned sum = 0;
    for (; len >= 2; len -= 2, p += 2) sum += word(p);
    if (len) sum += *p << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return ~sum & 0xffff;
  }

  // Preserve the guest's fractional transmit time and step from 2000 to
  // 2025. No host clock or external time service is involved.
  void answerNTP() {
    auto* ip = packet.data() + 14;
    auto* udp = ip + 20;
    auto* msg = udp + 8;
    if (timeMode == TimeMode::None || dhcp != 2 || (timeMode != TimeMode::DHCP && !dns) || ntp >= 3 ||
        packet.size() != 14 + 20 + 8 + 48 || word(udp + 4) != 56 ||
        word(udp) == 123 || std::memcmp(ip + 16, remoteIP, 4) ||
        (msg[0] & 7) != 3 || !word(msg + 40))
      fail("Unexpected NTP request");
    std::fprintf(stderr, "ECM NTP %s sample=%u via=%s\n", timeMode == TimeMode::Offline ? "drop" : "reply",
                 ++ntp, timeMode == TimeMode::DHCP ? "DHCP" : "DNS");
    if (timeMode == TimeMode::Offline) return;
    put(udp + 2, word(udp));
    put(udp, 123);
    put(udp + 6, 0);
    std::memcpy(ip + 12, remoteIP, 4);
    std::memcpy(ip + 16, guestIP, 4);
    unsigned seconds = (word(msg + 40) << 16 | word(msg + 42)) + 789004800u;
    std::memcpy(msg + 24, msg + 40, 8);  // originate
    msg[0] = (msg[0] & 0x38) | 4;
    msg[1] = 2;
    msg[3] = 0xec;
    std::memset(msg + 4, 0, 20);
    std::memcpy(msg + 12, hostIP, 4);
    put(msg + 16, (seconds - 1) >> 16);
    put(msg + 18, seconds - 1);
    put(msg + 40, seconds >> 16);
    put(msg + 42, seconds);
    std::memcpy(msg + 32, msg + 40, 8);  // receive
  }

  // Only answer fixture A questions, without using the host resolver.
  void answerDNS() {
    static constexpr unsigned char question[] = {
      4, 'i','p','6','4', 4, 't','e','s','t', 0, 0,1, 0,1
    };
    static constexpr unsigned char pool[] = {
      4, 'p','o','o','l', 3, 'n','t','p', 3, 'o','r','g', 0, 0,1, 0,1
    };
    auto* expected = timeMode != TimeMode::None ? pool : question;
    auto length = timeMode != TimeMode::None ? sizeof(pool) : sizeof(question);
    auto* ip = packet.data() + 14;
    auto* udp = ip + 20;
    auto* q = udp + 8;
    if (packet.size() != 14 + 20 + 8 + 12 + length ||
        std::memcmp(ip + 16, dhcp >= 3 ? renewedDNS : dnsIP, 4) || word(udp + 2) != 53 ||
        word(udp + 4) != packet.size() - 34 || word(q + 4) != 1 ||
        std::memcmp(q + 12, expected, length)) fail("Unexpected DNS query");
    put(q + 2, 0x8180);
    put(q + 6, 1);
    put(udp + 2, word(udp));
    put(udp, 53);
    put(udp + 6, 0); // UDP checksum is optional for IPv4.
    std::memcpy(ip + 12, ip + 16, 4);
    std::memcpy(ip + 16, guestIP, 4);
    packet.insert(packet.end(), {0xc0,12, 0,1, 0,1, 0,0,0,60, 0,4});
    packet.insert(packet.end(), remoteIP, remoteIP + 4);
    ip = packet.data() + 14;
    put(ip + 24, packet.size() - 34);
    put(ip + 2, packet.size() - 14);
    put(ip + 10, 0);
    put(ip + 10, checksum(ip, 20));
    ++dns;
  }

  // One lease for the console. Check DISCOVER and REQUEST on the wire.
  void answerDHCP() {
    auto* ip = packet.data() + 14;
    auto* udp = ip + 20;
    auto* bp = udp + 8;
    static constexpr unsigned char broadcast[] = {255,255,255,255,255,255};
    // IRIX in_pcb maps INADDR_BROADCAST to the primary interface's broadcast.
    static constexpr unsigned char subnetBroadcast[] = {192,0,2,255};
    bool renew = dhcp == 2;
    bool rebind = renew && dropped;
    bool unicast = renew && !rebind;
    static constexpr unsigned char zero[] = {0,0,0,0};
    std::fprintf(stderr, "ECM DHCP tx=%u dest=%u.%u.%u.%u count=%08x\n",
                 dhcp, ip[16], ip[17], ip[18], ip[19], unsigned(n::cpu.scc.count));
    if (packet.size() != 42 + 548 || std::memcmp(packet.data(), unicast ? host : broadcast, 6) ||
        std::memcmp(ip + 12, renew ? guestIP : zero, 4) ||
        std::memcmp(bp + 12, renew ? guestIP : zero, 4) ||
        std::memcmp(ip + 16, unicast ? hostIP : rebind ? subnetBroadcast : broadcast, 4) ||
        word(udp + 4) != 556 || word(bp) != 0x0101 || bp[2] != 6 ||
        word(bp + 10) != (renew ? 0 : 0x8000) || std::memcmp(bp + 28, guest, 6) || word(bp + 236) != 0x6382 ||
        word(bp + 238) != 0x5363 || dhcp > 2) fail("Invalid DHCP client frame");
    unsigned id = word(bp + 4) << 16 | word(bp + 6);
    if (dhcp == 1 && xid != id) fail("Changed DHCP transaction ID");
    xid = id;
    bool type = false, address = false, server = false;
    bool mask = false, router = false, resolver = false;
    unsigned i = 240;
    while (i < 548 && bp[i] != 255) {
      unsigned tag = bp[i++];
      if (!tag) continue;
      if (i == 548) fail("Missing DHCP option length");
      unsigned n = bp[i++];
      if (n > 548 - i) fail("Truncated DHCP option");
      if (renew && (tag == 50 || tag == 54)) fail("Selecting options sent on renewal");
      if (tag == 53) type = n == 1 && bp[i] == (dhcp ? 3 : 1);
      if (tag == 50) address = n == 4 && !std::memcmp(bp + i, guestIP, 4);
      if (tag == 54) server = n == 4 && !std::memcmp(bp + i, hostIP, 4);
      if (tag == 55) {
        mask = std::memchr(bp + i, 1, n);
        router = std::memchr(bp + i, 3, n);
        resolver = std::memchr(bp + i, 6, n);
        if (timeMode != TimeMode::None && !std::memchr(bp + i, 42, n)) fail("Missing DHCP option 42 request");
      }
      i += n;
    }
    if (i == 548 || !mask || !router || !resolver) fail("Missing DHCP parameters or END tag");
    if (!type || (dhcp == 1 && !(address && server))) fail("Unexpected DHCP request");
    if (unicast && dropRenewal) {
      dropped = true;
      std::fprintf(stderr, "ECM DHCP dropped unicast renewal\n");
      return;
    }
    bp[0] = 2;
    std::memcpy(bp + 16, guestIP, 4);
    Frame options = {
      53,1,(unsigned char)(dhcp ? 5 : 2), 54,4,192,0,2,1, 51,4,0,0,14,16,
      1,4,255,255,255,0, 3,4,192,0,2,1, 6,4,192,168,2,1,
      58,4,0,0,0,16, 59,4,0,0,0,22
    };
    if (timeMode == TimeMode::DHCP && !renew) options.insert(options.end(), {42,4,198,51,100,7});
    options.push_back(255);
    if (renew) {
      std::memcpy(options.data() + 29, renewedDNS, 4);
      options[33] = 255;  // use default timers on the new lease
      std::memcpy(ip + 16, guestIP, 4);
      std::memcpy(packet.data(), guest, 6);
    }
    std::memset(bp + 240, 0, 60);
    std::memcpy(bp + 240, options.data(), options.size());
    std::memcpy(ip + 12, hostIP, 4);
    put(udp, 67);
    put(udp + 2, 68);
    put(udp + 4, 308);
    put(udp + 6, 0);
    put(ip + 2, 328);
    put(ip + 10, 0);
    put(ip + 10, checksum(ip, 20));
    std::memcpy(packet.data() + 6, host, 6);
    packet.resize(342);
    reply.swap(packet);
    std::fprintf(stderr, "ECM DHCP %s\n", rebind ? "REBIND ACK" :
                 renew ? "RENEW ACK" : dhcp ? "ACK" : "OFFER");
    ++dhcp;
  }

  void receive() {
    auto* eth = packet.data();
    if (packet.size() < 60 || packet.size() > 1514 || std::memcmp(eth + 6, guest, 6))
      fail("Invalid ECM Ethernet frame");
    auto* p = eth + 14;
    if (word(eth + 12) == 0x0806) {
      if (word(p) != 1 || word(p + 2) != 0x800 || word(p + 4) != 0x0604 ||
          word(p + 6) != 1 || std::memcmp(p + 8, guest, 6))
        fail("Invalid ARP request");
      if (!std::memcmp(p + 14, p + 24, 4) &&
          (!std::memcmp(p + 24, guestIP, 4) || (!word(p + 24) && !word(p + 26)))) return;
      if (std::memcmp(p + 24, hostIP, 4) || std::memcmp(p + 14, guestIP, 4))
        fail("Unexpected ARP addresses");
      p[7] = 2;
      std::memcpy(p + 18, p + 8, 10);
      std::memcpy(p + 8, host, 6);
      std::memcpy(p + 14, hostIP, 4);
      ++arp;
    } else {
      unsigned len = word(p + 2);
      if (word(eth + 12) != 0x800 || p[0] != 0x45 || len < 28 ||
          len + 14 != packet.size() || checksum(p, 20)) fail("Invalid guest IPv4 frame");
      if (p[9] == 17 && word(p + 20) == 68 && word(p + 22) == 67) return answerDHCP();
      if (std::memcmp(eth, host, 6) || std::memcmp(p + 12, guestIP, 4)) fail("Unexpected gateway or sender");
      if (p[9] == 17) {
        if (word(p + 22) == 123) {
          answerNTP();
          if (timeMode == TimeMode::Offline) return;
        } else answerDNS();
        eth = packet.data();
      } else {
        bool local = !std::memcmp(p + 16, hostIP, 4);
        if (p[9] != 1 || (!local && (!dns || std::memcmp(p + 16, remoteIP, 4))) ||
            word(p + 20) != 0x0800 || checksum(p + 20, len - 20))
          fail("Invalid IPv4 ICMP echo request");
        // Swapping source and destination preserves the IPv4 checksum.
        std::memcpy(p + 12, p + 16, 4);
        std::memcpy(p + 16, guestIP, 4);
        p[20] = p[22] = p[23] = 0;
        put(p + 22, checksum(p + 20, len - 20));
        if (local) ++echo;
        else ++remote;
      }
    }
    std::memcpy(eth, guest, 6);
    std::memcpy(eth + 6, host, 6);
    reply.swap(packet);
    std::fprintf(stderr, "ECM reply type=%04x bytes=%zu\n", word(reply.data() + 12), reply.size());
  }
};
