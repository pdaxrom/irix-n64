#ifndef IP64_VIDEO_H
#define IP64_VIDEO_H
/* Add the TV margins to the scanline, outside all 40 or 80 cells. */
#define IP64_VIDEO_MARGIN(w) ((w) / 32)
#define IP64_VIDEO_PITCH(w) ((w) + 2 * IP64_VIDEO_MARGIN(w))
#define IP64_VIDEO_COLS(w) ((w) / 8)
#define IP64_VIDEO_ROWS(h) (((h) - 32) / 8)
extern int ip64_video_private;
extern unsigned ip64_fb_base, ip64_fb_width, ip64_fb_height, ip64_fb_depth;
extern unsigned ip64_tv_type(void);
extern void ip64_video_start(void);
extern void ip64_video_init(const char *, const char *);
extern void ip64_video_clear(void);
extern void ip64_video_field(void);
extern void ip64_video_write(const unsigned char *, unsigned);
#endif
