// Change the emulator user's own password via getty and passwd, then
// authenticate on a second, read-only boot of the saved test cartridge.
struct CommandTest {
  unsigned step = 0;
  bool admin = false;
  bool checkedFlags = false;
  bool finishing = false;

  std::string next(const std::string& line, const Consoles& c, bool writable) {
    // Independent of the private image. The test accounts use lowercase
    // letters and digits, so the first four characters always change.
    const std::string changed = "IR!X7" + c.user.substr(5);
    if (line.find(c.root) != std::string::npos || line.find(c.user) != std::string::npos ||
        line.find(changed) != std::string::npos) fail("Test password echoed on UART");
    if (line == "Login incorrect" || line.ends_with("ERROR: Login incorrect"))
      fail("Console test login failed");
    if (line.ends_with(" console login: ")) {
      if (line != "IRIS console login: ") fail("Missing IRIS hostname after sysetup");
      return admin ? "root\r" : "user\r";
    }
    if (line == "Password:") return (admin ? c.root : writable ? c.user : changed) + "\r";
    if (line == "Old password:") return c.user + "\r";
    if (line == "New password:" || line == "Re-enter new password:") return changed + "\r";
    if (admin && line == "# ") {
      if (!checkedFlags) {
        checkedFlags = true;
        // Only the disposable cartridge is modified. The next boot must
        // still start syslogd and DHCP but skip inetd.
        // SGI returns the new state (1 for off), or 2 on a write error.
        if (writable)
          return "chkconfig && ps -e && /etc/chkconfig inetd || echo COMMAND-FAILED; "
                 "chkconfig inetd off; echo FLAGS-OFF-$?\r";
        return "chkconfig -s; chkconfig inetd; echo FLAGS-RESTORED-$?; "
               "chkconfig inetd on 2>/tmp/flag.err; echo FLAGS-READONLY-$?\r";
      }
      if (finishing) fail("Console test did not complete");
      finishing = true;
      if (writable) return "echo READONLY-OK >/rw-test && sync && /sbin/halt\r";
      // dd also opens its output with O_CREAT | O_TRUNC. Require EROFS
      // for an existing regular file even when the caller is root.
      return "if dd if=/etc/sys_id of=/rw-test 2>/tmp/dd.err; then echo COMMAND-FAILED; "
             "else grep 'Read-only file system' /tmp/dd.err >/dev/null && cat /rw-test; fi; echo ARES-DONE\r";
    }
    if (line != "$ ") return {};
    if (!writable) {
      admin = true;
      return "id && whoami && cat /etc/mtab && passwd -s && ps -e || echo COMMAND-FAILED; exit\r";
    }
    static constexpr const char* commands[] = {
      "id && whoami && cat /etc/mtab && tty && logname && who",
      "ls -ld /tmp /var/tmp /usr/bin/passwd && passwd -s",
      "passwd && echo PASSWORD-CHANGED",
      "which passwd which vi awk && which -a ls",
      "mkdir /tmp/check && cd /tmp/check && pwd",
      "printf 'b\\na\\na\\n' >a && cp a b && mv b c && cmp a c && chmod 600 c",
      "sort a | uniq | tr a-z A-Z | awk '{print NR, $1}' | tee sorted",
      // Exercise lex input across program files as well as the inline form.
      "echo 'function dbl(n) {return 2*n}' >def && echo '$2 ~ /^B/ {print dbl($1),$NF}' >run && "
      "awk -f def -f run sorted >result && echo '4 B' >expected && cmp result expected",
      "head -1 sorted && tail -1 sorted && find . -name sorted -print",
      "tar cf check.tar sorted && gzip check.tar && gunzip check.tar.gz && tar tf check.tar",
      "printf '1s/A/C/\\nwq\\n' | ex -s sorted && more sorted | grep '^1 C'",
      "clear >cl && test -s cl && vi -c 'wq saved' sorted && cmp sorted saved && echo && echo VI-OK",
      "touch file && ln -s file link && chgrp users file && test -f link",
      "cd / && rm -f /tmp/check/* && rmdir /tmp/check && echo COMMANDS-OK"
    };
    if (step < sizeof(commands)/sizeof(*commands))
      return std::string(commands[step++]) + " || echo COMMAND-FAILED\r";
    admin = true;
    return "exit\r";
  }
};
