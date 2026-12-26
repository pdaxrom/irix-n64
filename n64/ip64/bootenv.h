/* N64cart manager -> IP64. Byte order is the N64 view of SRAM, not .sra.
 * This header is shared by C89 (IRIX), libdragon and the ares frontend. */
#ifndef IP64_BOOTENV_H
#define IP64_BOOTENV_H

#define IP64_ENV_PI       0x08000000u
#define IP64_ENV_BYTES    512
#define IP64_ENV_MAGIC    "IP64ENV1"
#define IP64_ENV_CAPACITY (IP64_ENV_BYTES - 16)
#define IP64_ENV_KERNNAME "kernname="
#define IP64_ENV_VIDEO    "videotiming="
#define IP64_ENV_DEPTH    "videodepth="
#define IP64_ENV_ROOT     "root="
#define IP64_ENV_ROOTRW   "rootrw="
#define IP64_ENV_ROOTATIME "rootatime="
#define IP64_ENV_ROOTDELAY "rootdelay="
#define IP64_ENV_ROOTWAIT "rootwait="
#define IP64_ENV_INITSTATE "initstate="
#define IP64_ENV_USBMODE  "usbmode="
#define IP64_DEFAULT_ROOT "romfs://irix.efs"
#define IP64_VIDEO_LOW    "320x240"
#define IP64_VIDEO_HIGH   "640x480"

struct ip64_bootenv {
    unsigned char magic[8];        /* IP64ENV1 without a trailing NUL */
    unsigned char length_be[4];    /* payload bytes including both NULs */
    unsigned char crc32_be[4];     /* CRC-32/ISO-HDLC of those bytes */
    unsigned char payload[IP64_ENV_CAPACITY]; /* name=value\0...\0\0 */
};
typedef char ip64_bootenv_size_check[
    sizeof(struct ip64_bootenv) == IP64_ENV_BYTES ? 1 : -1];

#if defined(__GNUC__) || defined(__cplusplus)
static inline unsigned
#else
static unsigned
#endif
ip64_env_crc32(const unsigned char *p, unsigned n)
{
    unsigned crc = 0xffffffffu, i;
    while (n--) {
        crc ^= *p++;
        for (i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return crc ^ 0xffffffffu;
}

#endif
