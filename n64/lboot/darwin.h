/* Host-only definitions for IRIX lboot's static configuration path. */
#ifndef IP64_DARWIN_H
#define IP64_DARWIN_H
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <strings.h>
#include <sys/param.h>
#include <arpa/inet.h>

#define LBOOT_OFFLINE 1
typedef unsigned char unchar;
typedef unsigned int uint_t;
typedef uint32_t ulong_t;
typedef uint32_t ulong;
typedef short cpuid_t;

#define MAXNAMELEN 256
#define FMNAMESZ 8
#define MAX_VME_INTRS 255
#define N_STATIC 1
#define N_RUN 2

/* drivers.c reads raw target headers. libelf decodes the symbol tables. */
#define IS_ELF(h) (memcmp((h).e_ident, "\177ELF", 4) == 0 && \
                   (h).e_ident[EI_DATA] == ELFDATA2MSB && ntohs((h).e_machine) == EM_MIPS)
#define IS_ELF_AR_SYMTAB(s) (!memcmp((s), "/ ", 2))
#define IS_ELF_AR64_SYMTAB(s) (!memcmp((s), "/SYM64/ ", 8))
#define IS_ELF_AR_STRTAB(s) (!memcmp((s), "//", 2))
#ifndef EF_MIPS_ABI2
#define EF_MIPS_ABI2 0x20
#endif
#endif
