/* IP63 on-board character devices. Identity comes from hwgraph. */
#include "hxkern.h"
#ifdef IP63_RESCUE
#include "../rescue/io.h"
extern int rescue_ioctl(int, void *, int, cred_t *);
#endif
int hxdevflag;
unsigned char hx_busy[NPORT];
static dev_t port[NPORT];
static int indexof(dev_t dev)
{
    int i;
    for (i = 0; i < NPORT; i++)
        if (port[i] == dev && dev != NODEV)
            return i;
    return -1;
}
void *hx_dma(unsigned size, unsigned alignment)
{
    void *k;
    unsigned pa;
#ifdef HX_FAULT_TEST
    if (size == 32768) {
        printf("HX TEST PCM allocation failure\n");
        return 0;
    }
#endif
    k = kmem_contig_alloc(size, alignment, KM_NOSLEEP);
    pa = HX_PA(k);
    if (!k)
        return 0;
    if (((unsigned)k >> 29) != 4 || (pa & (alignment - 1)) || pa < 0x20000 ||
        pa > 0x07f80000 - size) {
        kmem_contig_free(k, size);
        return 0;
    }
    printf("HX DMA %x %x\n", pa, size);
    return (void *)(pa | 0xa0000000);
}
int hx_node(int id, const char *name, int cls, int type, int state)
{
    vertex_hdl_t v;
    if (hwgraph_char_device_add(hwgraph_root, (char *)name, "hx", &v) != GRAPH_SUCCESS)
        return 0;
    hwgraph_chmod(v, 0600);
    port[id] = vhdl_to_dev(v);
    if (cls)
        device_inventory_add(port[id], cls, type, 0, 0, state);
    return 1;
}
void hx_attach(void)
{
    int i;
    for (i = 0; i < NPORT; i++)
        port[i] = NODEV;
    hx_node(CTL, "hxctl", 0, 0, 0);
    hx_video();
    hx_input();
    hx_audio();
    hx_net();
    printf("HX IRQ mask %x\n", ip63_irq_mask);
}
/* lboot places this in io_halt. On IP63, mprboot runs it at spl7 on
 * the only CPU. No interrupts, allocation or sleeping locks here. */
void hxhalt(void)
{
    hx_net_halt();
    hx_pcm_halt();
    if (ip63_video_private && !panicstr) {
        /* getty leaves tport private even after the last close. */
        hx_console_clear();
        hx_text();
    }
    ip63_video_private = 0;
}
int hxopen(dev_t *d, int flags, int otype, cred_t *cr)
{
    int i = indexof(*d);
    if (i < 0)
        return ENXIO;
    if (i == CTL)
        return 0;
    if ((i == PCM || i == FB) && !(flags & FWRITE))
        return EACCES;
    if (hx_busy[i])
        return EBUSY;
    if (i == KBD || i == MOUSE)
        hx_clear(i);
    hx_busy[i] = 1;
    return 0;
}
int hxclose(dev_t d, int flags, int otype, cred_t *cr)
{
    int i = indexof(d);
    if (i < 0)
        return ENXIO;
    if (i == FB)
        hx_text();
    if (i == PCM && hx_audio_ctl(HX_DRAIN, 0))
        hx_audio_ctl(HX_STOP, 0);
    hx_busy[i] = 0;
    return 0;
}
int hxread(dev_t d, uio_t *u, cred_t *c)
{
    int i = indexof(d);
    if (i == FB)
        return hx_fb_io(u, 0);
    if (i == KBD || i == MOUSE)
        return hx_events(i, u);
    return ENXIO;
}
int hxwrite(dev_t d, uio_t *u, cred_t *c)
{
    int i = indexof(d);
    if (i == FB)
        return hx_fb_io(u, 1);
    if (i == PCM)
        return hx_audio_io(u);
    return ENXIO;
}
int hxioctl(dev_t d, int cmd, void *a, int flags, cred_t *c, int *rv)
{
    int i = indexof(d);
#ifdef IP63_RESCUE
    if (i == CTL && (cmd == RES_PROBE || cmd == RES_CHECK || cmd == RES_APPLY))
        return rescue_ioctl(cmd, a, flags, c);
#endif
    if (i == CTL && cmd == HX_STATS) {
        extern unsigned ip63_uart_irqs, ip63_compare_irqs;
        hx_net_account();
        hx_stats.irq[2] = ip63_uart_irqs;
        hx_stats.irq[7] = ip63_compare_irqs;
        return copyout(&hx_stats, a, sizeof(hx_stats)) ? EFAULT : 0;
    }
#ifndef IP63_RESCUE
    if (i == CTL && cmd == HX_EFS_WRITE) {
        extern void ip63_efs_snapshot(struct hx_efs_write *);
        struct hx_efs_write info;
        ip63_efs_snapshot(&info);
        return copyout(&info, a, sizeof(info)) ? EFAULT : 0;
    }
    if (i == CTL && cmd == HX_SD_DMA) {
        extern void ip63_sd_snapshot(struct hx_sd_dma *);
        struct hx_sd_dma info;
        ip63_sd_snapshot(&info);
        return copyout(&info, a, sizeof(info)) ? EFAULT : 0;
    }
#endif
    if (i == CTL && cmd == HX_NET_DMA) {
        struct hx_net_dma info;
        int error = hx_net_dma_snapshot(&info);
        if (error)
            return error;
        return copyout(&info, a, sizeof(info)) ? EFAULT : 0;
    }
    if (i == CTL && cmd == HX_NET_RING) {
        struct hx_net_ring info;
        int error = hx_net_ring_snapshot(&info);
        if (error)
            return error;
        return copyout(&info, a, sizeof(info)) ? EFAULT : 0;
    }
    if (i == CTL && cmd == HX_NET_DIAG) {
        struct hx_net_diag diag;
        int error = hx_net_snapshot(&diag);
        if (error)
            return error;
        return copyout(&diag, a, sizeof(diag)) ? EFAULT : 0;
    }
    if (i == FB)
        return hx_fb_ctl(cmd, a);
    if (i == PCM)
        return hx_audio_ctl(cmd, a);
    return ENOTTY;
}
int hxmap(dev_t d, vhandl_t *v, off_t off, int len, int prot)
{
    if (indexof(d) != FB || off)
        return EINVAL;
    return hx_map(v, len, prot);
}
int hxunmap(dev_t d, vhandl_t *v) { return indexof(d) == FB ? hx_unmap(v) : EINVAL; }
int hxpoll(dev_t d, short ev, int any, short *rev, struct pollhead **head, unsigned *gen)
{
    int i = indexof(d), s = spl7();
    struct pollhead *h;
    *rev = 0;
    if (i == KBD || i == MOUSE) {
        if (hx_queued(i, &h))
            *rev = ev & (POLLIN | POLLRDNORM);
        *gen = POLLGEN(h);
        if (!*rev && !any)
            *head = h;
    } else if (i == FB)
        *rev = ev & (POLLIN | POLLOUT);
    else
        *rev = POLLERR;
    splx(s);
    return 0;
}
