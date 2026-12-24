// One in-order Telnet session over the isolated ECM link. Use the
// emulator-only user account and never print the password or packets.
struct TelnetClient {
  enum Phase { Idle, Connecting, Login, Password, Reject, Shell, Commands, Logout, Closing, Done };
  Phase phase = Idle;
  bool rejected = false, root = false;
  unsigned seq = 1000, ack = 0, option = 0;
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
    if (output.size() > 4096) fail("Excessive Telnet output");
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
      if (root && output.find("1 packets received, 0% packet loss") == std::string::npos)
        fail("Missing Telnet root ping on PATH");
      phase = Logout;
      reply += "exit\r\n";
    }
    return reply;
  }
};
