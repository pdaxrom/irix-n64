// Both ends run in the guest. Use only the disposable emulator accounts.
struct FtpTest {
  bool enabled = std::getenv("IP64_FTP") != nullptr;
  unsigned shell = 0, ftp = 0;
  bool admin = false;

  std::string next(const std::string& line, const Consoles& c, bool rw) {
    if (line.find(c.root) != std::string::npos || line.find(c.user) != std::string::npos)
      fail("Test password echoed on UART");
    if (line == "IRIS console login: ") return admin ? "root\r" : "user\r";
    if (line == "Password:") return (admin ? c.root : c.user) + "\r";
    if (line == "ftp> ") {
      const char* cmds[] = {
        "user user", "pwd", "binary", rw ? "cd /usr/people/user" : "cd /var/tmp",
        "put /usr/bin/tty test.bin", "dir test.bin", "get test.bin /tmp/download",
        "delete test.bin", "quote PASV", "bye"
      };
      if (ftp >= sizeof(cmds)/sizeof(*cmds)) fail("Unexpected FTP prompt");
      return std::string(cmds[ftp++]) + "\r";
    }
    if (line == "# " && admin)
      return std::string("test \"$HOME\" = /root && test \"`pwd`\" = /root && echo ROOT-HOME; df -i /var; "
                         "netstat -inq && netstat -an && netstat -rn && echo NETSTAT-OK; ") +
             (rw ? "sync; /sbin/halt\r" : "echo ARES-DONE\r");
    if (line != "$ ") return {};
    switch (shell++) {
    case 0: return "test \"$HOME\" = /usr/people/user && test \"`pwd`\" = \"$HOME\" && echo USER-HOME; "
                   "ls -ld . /root; uptime; w; who; df -i /var; /usr/etc/netstat -p tcp\r";
    case 1: return "ftp -n -v localhost\r";
    case 2: return "cmp /usr/bin/tty /tmp/download && rm /tmp/download && echo FTP-OK\r";
    case 3: return "mkdir /tmp/inodes && cd /tmp/inodes && for x in a b c d e f; do "
                   "for y in 1 2 3 4 5 6 7 8; do >$x$y || break; done; done; "
                   "sync; set -- *; test $# = 48 && echo FILES-48; df -i /var\r";
    case 4: return "rm -f /tmp/inodes/* && cd && rmdir /tmp/inodes && echo INODES-OK\r";
    default: admin = true; return "exit\r";
    }
  }
};
