/* Preserve public symbols used by IRIX overlays, link scripts and GDB. */
#ifndef IRIX_BOARD_NAMES_H
#define IRIX_BOARD_NAMES_H
#if defined(IP63)
#define IP_BOOT(name) ip63_ ## name
#define IP_BOARD(name) ip63_ ## name
#elif defined(IP64)
#define IP_BOOT(name) n64_ ## name
#define IP_BOARD(name) ip64_ ## name
#else
#error Expected IP63 or IP64
#endif
#endif
