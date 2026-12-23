/* IRIX o32 target settings for SGI Freeware ntpdate and libntp.
 * Use select, setitimer and settimeofday with the nonshared 6.2 runtime. */
#define SIZEOF_INT 4
#define SIZEOF_LONG 4
#define SIZEOF_SIGNED_CHAR 1
#define WORDS_BIGENDIAN 1
#define RETSIGTYPE void
#define NEED_S_CHAR_TYPEDEF 1

#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_GETUID 1
#define HAVE_MEMCPY 1
#define HAVE_MEMORY_H 1
#define HAVE_NICE 1
#define HAVE_PROTOTYPES 1
#define HAVE_RANDOM 1
#define HAVE_SETTIMEOFDAY 1
#define HAVE_SETVBUF 1
#define HAVE_SIGACTION 1
#define HAVE_SRANDOM 1
#define HAVE_STDARG_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRERROR 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYSLOG_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_TERMIOS_H 1
#define HAVE_UNISTD_H 1
#define HAVE_VSPRINTF 1
#define STDC_HEADERS 1
#define TIME_WITH_SYS_TIME 1
