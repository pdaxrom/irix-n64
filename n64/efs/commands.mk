# Unmodified IRIX 6.2 commands and their o32 shared libraries. The compact
# root aliases /usr/bin to /sbin and /usr/lib to /lib. Development images
# also need the corresponding entries in their real /usr directories.
CMD_SBIN = basename chkconfig chmod chown csh dd env find ln mkdir pwd rm tar test touch who xargs
CMD_BIN = cksum cmp cut diff dirname egrep ex false fgrep id logname more nawk od \
          passwd pfmt printf rmdir sort tail tee tput tr true tty uniq whoami
CMD_BSD = clear ftp head which
CMD_LIB = libcrypt.so libcurses.so libgen.so libw.so
CMD_FILES = $(addprefix sbin/,$(CMD_SBIN)) $(addprefix usr/bin/,$(CMD_BIN)) \
            $(addprefix usr/bsd/,$(CMD_BSD)) usr/etc/ftpd usr/sbin/gzip lib/libmalloc.so $(addprefix usr/lib/,$(CMD_LIB))

# Keep the passwd executable separate from the account database.
define stage_commands
mkdir "$$tmp/cmd"; cp $(addprefix $(EOE_ROOT)/,$(CMD_FILES)) "$$tmp/cmd/";
endef
