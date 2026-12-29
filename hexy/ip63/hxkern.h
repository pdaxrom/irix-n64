#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/file.h>
#include <sys/hwgraph.h>
#include <sys/systm.h>
#include <sys/immu.h>
#include <sys/sysmacros.h>
#include <sys/poll.h>
#include <sys/uio.h>
#include <sys/kmem.h>
#include <sys/invent.h>
#include <ksys/ddmap.h>
#include "hx.h"
#define HX_REG(a) ((volatile unsigned *)(0xa0000000u | (a)))
#define HX_PA(p) ((unsigned)(p) & 0x1fffffff)
#define HX_CLK (HX_REG(0x10000000)[3])
enum { FB, KBD, MOUSE, PCM, CTL, NPORT };
extern struct hx_stats hx_stats;
extern unsigned ip63_irq_mask;
extern int ip63_video_private;
extern unsigned char hx_busy[NPORT];
extern void flush_cache(void), __synchronize(void), hx_key(unsigned);
extern void *hx_dma(unsigned, unsigned);
extern int hx_node(int, const char *, int, int, int);
extern void hx_video(void), hx_text(void), hx_input(void), hx_audio(void), hx_net(void);
extern void hx_console_clear(void), hx_pcm_halt(void), hx_net_halt(void);
extern int hx_net_dma_snapshot(struct hx_net_dma *);
extern int hx_net_ring_snapshot(struct hx_net_ring *);
extern void hx_net_account(void);
extern int hx_net_snapshot(struct hx_net_diag *);
extern int hx_fb_io(uio_t *, int), hx_fb_ctl(int, void *), hx_map(vhandl_t *, int, int);
extern int hx_unmap(vhandl_t *);
extern int hx_events(int, uio_t *), hx_queued(int, struct pollhead **);
extern void hx_clear(int);
extern int hx_audio_io(uio_t *), hx_audio_ctl(int, void *);
