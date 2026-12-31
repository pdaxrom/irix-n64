#ifndef IP63_HX_H
#define IP63_HX_H
/* Shared fixed-size o32 records. Values private to IP63 within each class. */
enum { HX_BOARD = 160, HX_UART, HX_SPI, HX_SD, HX_FB, HX_PS2, HX_PCM, HX_TE };
#define HX_MAC 2, 0x50, 0x4d, 0x41, 0x58, 0x63
enum {
    HX_INFO = 0x485800,
    HX_MODE,
    HX_SHOW,
    HX_PALETTE,
    HX_RECT,
    HX_CURSOR,
    HX_RETURN,
    HX_RATE,
    HX_DRAIN,
    HX_STOP,
    HX_STATS,
    HX_NET_DIAG,
    HX_NET_RING,
    HX_NET_DMA,
    HX_SD_DMA,
    HX_EFS_WRITE
};
struct hx_rect {
    unsigned x, y, w, h, sx, sy, copy, pixel;
};
struct hx_cursor {
    int x, y;
    unsigned show, replace, bg, fg, bits[64];
};
struct hx_mode {
    unsigned bits, page;
};
struct hx_color {
    unsigned index, value;
};
struct hx_rate {
    unsigned bits, hz;
};
struct hx_event {
    unsigned ticks;
    short x, y;
    unsigned code, flags;
};
struct hx_info {
    unsigned bits, rate, played, errors, irq, free;
};
struct hx_stats {
    unsigned irq[8], lost[2], bad[2], video_under, audio_under, tx, rx, drops, speed;
    unsigned bad_fcs, rx_full, filtered, rx_wrap;
};
/* Separate request so existing HX_STATS callers keep their original size. */
struct hx_net_diag {
    unsigned control, status, next_rx, bmcr, bmsr_first, bmsr, eee;
    unsigned watch_rx, restarts, no_mbuf, bad_length, resync;
    unsigned queued, highwater, queue_full;
};
/* Additive ioctl. Never change lengths of the previous records. */
struct hx_net_ring {
    unsigned active, accepted, missed, no_desc, bad, filtered, peak, max_age256;
    unsigned ready, pool, pool_empty, tx_depth, tx_peak, tx_full, tx_cancel;
};
struct hx_net_dma {
    unsigned active, status, published, returned, peak, blocked, cancelled, faults;
    unsigned wakes, batches, budget, max_ticks, max_irq;
};
struct hx_sd_dma {
    unsigned enabled, depth, peak, irqs, recovered, cancelled, errors, fallback;
    unsigned reads, writes, sectors_in, sectors_out;
};
struct hx_efs_write {
    unsigned pushes, deferred, clusters, sectors, errors;
};
#endif
