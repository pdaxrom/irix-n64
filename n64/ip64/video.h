#ifndef IP64_VIDEO_H
#define IP64_VIDEO_H
#define IP64_FB_WIDTH 320
#define IP64_FB_HEIGHT 240
#define IP64_FB_BYTES (IP64_FB_WIDTH * IP64_FB_HEIGHT * 2u)
#define IP64_FB_BASE ((IP64_RDRAM_BYTES - IP64_FB_BYTES) & ~4095u)
extern void ip64_video_init(void);
extern void ip64_video_write(const unsigned char *, unsigned);
#endif
