// One in-order Telnet session over the isolated ECM link. Use the
// emulator-only user account and never print the password or packets.
struct TelnetClient {
  enum Phase { Idle, Connecting, Login, Password, Reject, Shell, Commands, Bulk, Logout, Closing, Done };
  Phase phase = Idle;
  bool rejected = false, root = false;
  unsigned seq = 1000, ack = 0, option = 0;
  u64 bulkStart = 0;
  unsigned segments = 0;
  std::string password, output;

  std::string consume(const unsigned char* data, unsigned size) {
    std::string reply;
    std::string name = root ? "root" : "user";
    const char* prompt = root ? "# " : "$ ";
    for (unsigned i = 0; i < size; ++i) {
      unsigned c = data[i];
      if (option == 255) {
        if (c < 251 || c > 254) fail("Unexpected Telnet command");
        option = c;
      } else if (option) {
        // Accept server ECHO and SUPPRESS-GO-AHEAD. Refuse client options.
        if (option == 251 || option == 253) {
          reply += char(255);
          reply += char(option == 253 ? 252 : (c == 1 || c == 3) ? 253 : 254);
          reply += char(c);
        }
        option = 0;
      } else if (c == 255) option = c;
      else if (c && c != '\r') output += char(c);
    }
    if (output.find(password) != std::string::npos) fail("Password echoed on Telnet");
    if (output.size() > (phase == Bulk ? 10000 : 4096)) fail("Excessive Telnet output");
    if (phase == Login && output.ends_with("login: ")) {
      phase = Password;
      reply += name + "\r\n";
    } else if (phase == Password && output.find("Password:") != std::string::npos) {
      phase = rejected ? Shell : Reject;
      reply += (rejected ? password : "invalid") + "\r\n";
    } else if (phase == Reject && output.ends_with("\nlogin: ")) {
      if (output.find("Login incorrect") == std::string::npos) fail("Missing Telnet password rejection");
      rejected = true;
      output.clear();
      phase = Password;
      reply += name + "\r\n";
    } else if (phase == Shell && output.ends_with(prompt)) {
      phase = Commands;
      reply += "echo $LOGNAME:$HOME:$SHELL:$REMOTEHOST; hostname -s; ";
      if (root) reply += "ping -n -c 1 192.0.2.1; ";
      reply += "uname -a; ps -f\r\n";
    } else if (phase == Commands && output.ends_with(prompt) && output.find("IRIX IRIS 6.5-IP64_O32") != std::string::npos) {
      if (output.find("ttyq0") == std::string::npos || output.find("-sh") == std::string::npos)
        fail("Missing Telnet PTY or shell");
      auto home = root ? "/root" : "/usr/people/user";
      if (output.find("\n" + name + ":" + home + ":/sbin/sh:") == std::string::npos || output.find("\nIRIS\n") == std::string::npos)
        fail("Missing Telnet login environment or hostname on PATH");
      if (output.find(":/sbin/sh:192.0.2.1\n") == std::string::npos) fail("Missing Telnet REMOTEHOST");
      // The SGI 6.5 ping prints one decimal place. The 6.2 binary prints integers.
      if (root && output.find("1 packets transmitted, 1 packets received, 0% packet loss") == std::string::npos &&
          output.find("1 packets transmitted, 1 packets received, 0.0% packet loss") == std::string::npos)
        fail("Missing Telnet root ping on PATH");
      // Generate a TCP burst using only the stock IRIX shell. Check the
      // entire stream, including the order of the eight 1 KiB lines.
      output.clear();
      phase = Bulk;
      bulkStart = n::cpu.profile.cpuCycles;
      reply += "x=0123456789abcdef; x=$x$x$x$x; x=$x$x$x$x; "
               "for i in 1 2 3 4 5 6 7 8; do echo $i$x$x$x$x; done\r\n";
    } else if (phase == Bulk && output.ends_with(prompt)) {
      std::string block, expected;
      for (unsigned i = 0; i < 64; ++i) block += "0123456789abcdef";
      for (unsigned i = 1; i <= 8; ++i) expected += std::to_string(i) + block + "\n";
      if (!output.ends_with("\n" + expected + prompt)) fail("Incorrect Telnet bulk transfer");
      std::fprintf(stderr, "ECM Telnet bulk bytes=%zu segments=%u guest_ms=%u\n", expected.size(),
                   segments, unsigned((n::cpu.profile.cpuCycles - bulkStart) / 93750));
      output.clear();
      phase = Logout;
      reply += "exit\r\n";
    }
    return reply;
  }
};
