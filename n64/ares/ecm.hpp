#include "telnet.hpp"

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
  static constexpr unsigned char backupIP[] = {198, 51, 100, 8};
  Frame packet, reply;
  TelnetClient telnet;
  unsigned arp = 0, echo = 0, dns = 0, remote = 0;
  static constexpr unsigned burst = 6;
  unsigned sent = 0, received = 0, lastSeq = 0;
  unsigned dhcp = 0, xid = 0, ntp = 0;
  enum class TimeMode { None, DNS, DHCP, Retry, Offline };
  TimeMode timeMode = TimeMode::None;
  bool dropRenewal = false, dropped = false;
  bool renewingDuringLogin = false;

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

  // Six one-transaction requests fit in the guest's eight-frame RX queue.
  // Finish this OUT burst before reading EP2 IN so replies must queue.
  void echoBurst() {
    if (echo != 1 || !reply.empty() || sent == burst) return;
    reply.assign(60, 0);
    std::memcpy(reply.data(), guest, 6);
    std::memcpy(reply.data() + 6, host, 6);
    put(reply.data() + 12, 0x0800);
    auto* ip = reply.data() + 14;
    ip[0] = 0x45;
    put(ip + 2, 46);
    put(ip + 4, ++sent);
    ip[8] = 64;
    ip[9] = 1;
    std::memcpy(ip + 12, hostIP, 4);
    std::memcpy(ip + 16, guestIP, 4);
    put(ip + 10, checksum(ip, 20));
    ip[20] = 8;
    put(ip + 24, 0x6400);
    put(ip + 26, sent);
    std::memset(ip + 28, sent, 18);
    put(ip + 22, checksum(ip + 20, 26));
  }

  // Step a fresh image from 2000 to 2025. A writable EFS saves the
  // synchronized clock at shutdown. Adding another 25 years on reboot
  // would overflow the guest's signed 32-bit time_t.
  void answerNTP() {
    auto* ip = packet.data() + 14;
    auto* udp = ip + 20;
    auto* msg = udp + 8;
    auto* server = dns == 2 ? backupIP : remoteIP;
    if (timeMode == TimeMode::None || dhcp != 2 || (timeMode != TimeMode::DHCP && !dns) ||
        ntp >= (dns == 2 ? 6 : 3) ||
        packet.size() != 14 + 20 + 8 + 48 || word(udp + 4) != 56 ||
        word(udp) == 123 || std::memcmp(ip + 16, server, 4) ||
        (msg[0] & 7) != 3 || !word(msg + 40))
      fail("Unexpected NTP request");
    std::fprintf(stderr, "ECM NTP %s sample=%u via=%s\n", timeMode == TimeMode::Offline ? "drop" : "reply",
                 ++ntp, timeMode == TimeMode::DHCP ? "DHCP" : "DNS");
    if (timeMode == TimeMode::Offline) return;
    put(udp + 2, word(udp));
    put(udp, 123);
    put(udp + 6, 0);
    std::memcpy(ip + 12, server, 4);
    std::memcpy(ip + 16, guestIP, 4);
    constexpr unsigned jan2000 = 3155673600u, jan2025 = 3944678400u;
    unsigned seconds = (word(msg + 40) << 16) | word(msg + 42);
    if (seconds - jan2000 < 366u * 86400u) seconds += jan2025 - jan2000;
    std::memcpy(msg + 24, msg + 40, 8);  // originate
    msg[0] = (msg[0] & 0x38) | 4;
    if (timeMode == TimeMode::Retry && dns == 1) msg[0] |= 0xc0; // unsynchronized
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

  // Exercise missing PTRs and the numeric PTR returned by Mac Internet Sharing.
  void answerDNS() {
    static constexpr unsigned char question[] = {
      4, 'i','p','6','4', 4, 't','e','s','t', 0, 0,1, 0,1
    };
    static constexpr unsigned char backup[] = {
      1,'1', 4, 'p','o','o','l', 3, 'n','t','p', 3, 'o','r','g', 0, 0,1, 0,1
    };
    auto* expected = timeMode != TimeMode::None ? backup + 2 : question;
    auto length = timeMode != TimeMode::None ? sizeof(backup) - 2 : sizeof(question);
    auto* ip = packet.data() + 14;
    auto* udp = ip + 20;
    auto* q = udp + 8;
    static constexpr unsigned char reverse[] = {
      1,'1', 1,'2', 1,'0', 3,'1','9','2', 7,'i','n','-','a','d','d','r', 4,'a','r','p','a',0, 0,12, 0,1
    };
    // ftpd tries to canonicalize the local hostname before its greeting.
    static constexpr unsigned char iris[] = {4,'I','R','I','S',0, 0,1, 0,1};
    bool local = std::getenv("IP64_FTP") && packet.size() == 54 + sizeof(iris) &&
                 !std::memcmp(q + 12, iris, sizeof(iris));
    bool ptr = telnet.phase == TelnetClient::Login && packet.size() == 54 + sizeof(reverse) &&
               !std::memcmp(q + 12, reverse, sizeof(reverse));
    if (local) {
      expected = iris;
      length = sizeof(iris);
    } else if (ptr) {
      expected = reverse;
      length = sizeof(reverse);
    } else if (dns == 1 && (timeMode == TimeMode::Retry || timeMode == TimeMode::Offline)) {
      expected = backup;
      length = sizeof(backup);
    }
    // telnetd may already have read resolv.conf when Proclaim receives
    // the renewal ACK. Only that in-flight PTR may use the previous DNS.
    bool oldPTR = ptr && renewingDuringLogin && !std::memcmp(ip + 16, dnsIP, 4);
    if (packet.size() != 14 + 20 + 8 + 12 + length ||
        (!oldPTR && std::memcmp(ip + 16, dhcp >= 3 ? renewedDNS : dnsIP, 4)) || word(udp + 2) != 53 ||
        word(udp + 4) != packet.size() - 34 || word(q + 4) != 1 ||
        std::memcmp(q + 12, expected, length)) {
      std::fprintf(stderr, "ECM DNS dst=%u.%u.%u.%u dhcp=%u ptr=%d local=%d bytes=%zu\n",
                   ip[16], ip[17], ip[18], ip[19], dhcp, ptr, local, packet.size());
      fail("Unexpected DNS query");
    }
    bool missing = local || (ptr && !telnet.root);
    put(q + 2, missing ? 0x8183 : 0x8180);
    put(q + 6, missing ? 0 : 1);
    put(udp + 2, word(udp));
    put(udp, 53);
    put(udp + 6, 0); // UDP checksum is optional for IPv4.
    std::memcpy(ip + 12, ip + 16, 4);
    std::memcpy(ip + 16, guestIP, 4);
    if (missing) return;
    if (ptr) {
      packet.insert(packet.end(), {0xc0,12, 0,12, 0,1, 0,0,0,15, 0,11, 3,'1','9','2',1,'0',1,'2',1,'1',0});
    } else {
      packet.insert(packet.end(), {0xc0,12, 0,1, 0,1, 0,0,0,60, 0,4});
      auto* server = expected == backup ? backupIP : remoteIP;
      packet.insert(packet.end(), server, server + 4);
      ++dns;
    }
    ip = packet.data() + 14;
    put(ip + 24, packet.size() - 34);
    put(ip + 2, packet.size() - 14);
    put(ip + 10, 0);
    put(ip + 10, checksum(ip, 20));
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
    // The multiuser image loads ntpdate from cold EFS before renewal.
    unsigned char t1 = timeMode == TimeMode::None ? 16 : 24;
    unsigned char t2 = t1 + 6;
    Frame options = {
      53,1,(unsigned char)(dhcp ? 5 : 2), 54,4,192,0,2,1, 51,4,0,0,14,16,
      1,4,255,255,255,0, 3,4,192,0,2,1, 6,4,192,168,2,1,
      58,4,0,0,0,t1, 59,4,0,0,0,t2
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
    if (dhcp == 2 && telnet.phase == TelnetClient::Login) renewingDuringLogin = true;
    ++dhcp;
  }

  static unsigned read32(const unsigned char* p) { return word(p) << 16 | word(p + 2); }
  static void put32(unsigned char* p, unsigned v) { put(p, v >> 16); put(p + 2, v); }

  // Reuse the disposable IPv4 header for the TCP pseudo-header. The
  // checksum is independent of the order of the 16-bit words.
  static unsigned tcpChecksum(unsigned char* ip, unsigned length) {
    std::memset(ip, 0, 12);
    ip[1] = 6;
    put(ip + 2, length - 20);
    return checksum(ip, length);
  }

  void sendTCP(unsigned flags, const std::string& data = {}) {
    unsigned length = 40 + data.size();
    reply.assign(std::max(60u, 14 + length), 0);
    auto* ip = reply.data() + 14;
    auto* tcp = ip + 20;
    std::memcpy(reply.data(), guest, 6);
    std::memcpy(reply.data() + 6, host, 6);
    put(reply.data() + 12, 0x0800);
    std::memcpy(ip + 12, hostIP, 4);
    std::memcpy(ip + 16, guestIP, 4);
    put(tcp, 49152);
    put(tcp + 2, 23);
    put32(tcp + 4, telnet.seq);
    put32(tcp + 8, telnet.ack);
    tcp[12] = 0x50;
    tcp[13] = flags;
    put(tcp + 14, 8192);
    std::memcpy(tcp + 20, data.data(), data.size());
    put(tcp + 16, tcpChecksum(ip, length));
    ip[0] = 0x45;
    ip[1] = 0;
    put(ip + 2, length);
    ip[8] = 64;
    ip[9] = 6;
    put(ip + 10, checksum(ip, 20));
    telnet.seq += data.size() + !!(flags & 3);
  }

  void receiveTCP(unsigned char* ip, unsigned length) {
    auto* tcp = ip + 20;
    if (length < 40 || std::memcmp(ip + 16, hostIP, 4) || word(tcp) != 23 || word(tcp + 2) != 49152 ||
        telnet.phase == TelnetClient::Idle || !(tcp[13] & 16) || (tcp[13] & 4)) fail("Unexpected TCP response");
    unsigned header = (tcp[12] >> 4) * 4, flags = tcp[13], seq = read32(tcp + 4);
    if (header < 20 || header + 20 > length) fail("Invalid TCP header");
    unsigned count = length - 20 - header;
    if (tcpChecksum(ip, length)) fail("Invalid TCP checksum");
    if (telnet.phase == TelnetClient::Connecting) {
      if (!(flags & 2) || read32(tcp + 8) != telnet.seq) fail("Expected SYN ACK from inetd");
      telnet.ack = seq + 1;
      telnet.phase = TelnetClient::Login;
      return sendTCP(16);
    }
    if (telnet.phase == TelnetClient::Closing && read32(tcp + 8) == telnet.seq) {
      telnet.phase = TelnetClient::Done;
      std::fprintf(stderr, "ECM Telnet %s login, uname, ps and logout on ttyq0\n", telnet.root ? "root" : "user");
      return;
    }
    if (!count && !(flags & 1)) return;
    if (seq != telnet.ack) return sendTCP(16);
    if (telnet.phase == TelnetClient::Bulk) ++telnet.segments;
    auto data = telnet.consume(tcp + header, count);
    telnet.ack += count;
    if (flags & 1) {
      if (telnet.phase != TelnetClient::Logout) fail("Premature Telnet disconnect");
      telnet.phase = TelnetClient::Closing;
      ++telnet.ack;
      return sendTCP(17);
    }
    sendTCP(data.empty() ? 16 : 24, data);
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
          std::max(60u, len + 14) != packet.size() || checksum(p, 20)) fail("Invalid guest IPv4 frame");
      if (p[9] == 17 && word(p + 20) == 68 && word(p + 22) == 67) return answerDHCP();
      if (std::memcmp(eth, host, 6) || std::memcmp(p + 12, guestIP, 4)) fail("Unexpected gateway or sender");
      if (p[9] == 6) return receiveTCP(p, len);
      if (p[9] == 17) {
        if (word(p + 22) == 123) {
          answerNTP();
          if (timeMode == TimeMode::Offline) return;
        } else answerDNS();
        eth = packet.data();
      } else {
        bool local = !std::memcmp(p + 16, hostIP, 4);
        if (p[9] == 1 && word(p + 20) == 0 && local) {
          unsigned seq = word(p + 26);
          std::fprintf(stderr, "ECM burst seq=%u bytes=%u\n", seq, len);
          if (len != 46 || checksum(p + 20, 26) || word(p + 24) != 0x6400 ||
              seq <= lastSeq || seq > sent)
            fail("Invalid or out-of-order ECM burst reply");
          lastSeq = seq;
          ++received;
          for (unsigned i = 28; i < len; ++i)
            if (p[i] != seq) fail("Corrupt ECM burst payload");
          return;
        }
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
