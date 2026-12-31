/* Runs as a normal O32 process. A separate diagnostic EFS can also
 * install this as PID 1 for short, direct-kernel development runs. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/syssgi.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/socket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/poll.h>
#include <invent.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include "hx.h"
#if defined(TE_IDO_LOAD) || defined(TE_SERVICES)
#include <sys/wait.h>
#endif
static int pid1;
static void fail(int line, const char *what)
{
    printf("HX FAIL %d %s errno=%d\n", line, what, errno);
    if (pid1)
        for (;;)
            pause();
    exit(1);
}
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            fail(__LINE__, #x);                                                                    \
    } while (0)
static int device(char *name, int flags)
{
    int fd = open(name, flags, 0600);
    if (fd < 0)
        fail(__LINE__, name);
    return fd;
}
static void ctl(int fd, int cmd, void *arg)
{
    if (ioctl(fd, cmd, arg) < 0) {
        printf("cmd %x ", cmd);
        fail(__LINE__, "ioctl");
    }
}
static struct hx_stats stats;
static void filesystem(void)
{
    int f;
    char data[4];
    struct statvfs root;
    CHECK(statvfs("/", &root) == 0);
    if (root.f_flag & ST_RDONLY)
        CHECK(open("/hx-test", O_CREAT | O_EXCL | O_WRONLY, 0600) < 0 && errno == EROFS);
    f = device("/var/hx-test", O_RDWR | O_CREAT);
    CHECK(write(f, "IRIX", 4) == 4 && lseek(f, 0, SEEK_SET) == 0);
    CHECK(read(f, data, 4) == 4 && !memcmp(data, "IRIX", 4));
    close(f);
    puts((root.f_flag & ST_RDONLY) ? "HX EROFS RAM PASS" : "HX RW RAM PASS");
}
static void status(void)
{
    int d = device("/dev/hxctl", O_RDONLY);
    struct hx_sd_dma sd;
    struct hx_efs_write efs;
    ctl(d, HX_STATS, &stats);
    if (ioctl(d, HX_SD_DMA, &sd) == 0)
        printf("HX SD DMA active=%u queue=%u peak=%u irq=%u read=%u/%u write=%u/%u "
               "fallback=%u recovered=%u cancel=%u errors=%u\n",
               sd.enabled, sd.depth, sd.peak, sd.irqs, sd.sectors_in, sd.reads,
               sd.sectors_out, sd.writes, sd.fallback, sd.recovered, sd.cancelled, sd.errors);
    if (ioctl(d, HX_EFS_WRITE, &efs) == 0)
        printf("HX EFS pushes=%u deferred=%u clusters=%u sectors=%u errors=%u\n",
               efs.pushes, efs.deferred, efs.clusters, efs.sectors, efs.errors);
    close(d);
    printf(
        "HX IRQ %u %u %u %u %u %u RX %u TX %u drop %u speed %u under %u/%u bad %u/%u lost %u/%u\n",
        stats.irq[2], stats.irq[3], stats.irq[4], stats.irq[5], stats.irq[6], stats.irq[7],
        stats.rx, stats.tx, stats.drops, stats.speed, stats.video_under, stats.audio_under,
        stats.bad[0], stats.bad[1], stats.lost[0], stats.lost[1]);
}
static void net_diag(void)
{
    struct hx_net_diag n;
    struct hx_net_ring r;
    int d = device("/dev/hxctl", O_RDONLY);
    if (ioctl(d, HX_NET_DIAG, &n) == 0) {
        printf("HX MAC ctl=%x status=%x next=%u BMCR=%x BMSR=%x/%x EEE=%x\n",
               n.control, n.status, n.next_rx, n.bmcr, n.bmsr_first, n.bmsr, n.eee);
        printf("HX RX poll=%u restart=%u resync=%u q=%u peak=%u qfull=%u nomem=%u len=%u\n",
               n.watch_rx, n.restarts, n.resync, n.queued, n.highwater,
               n.queue_full, n.no_mbuf, n.bad_length);
    }
    if (ioctl(d, HX_NET_RING, &r) == 0) {
        printf("HX RING active=%u accepted=%u missed=%u desc=%u space=%u bad=%u filtered=%u "
               "peak=%u age256=%u ready=%u\n", r.active, r.accepted, r.missed,
               r.no_desc, r.missed - r.no_desc, r.bad, r.filtered, r.peak, r.max_age256, r.ready);
        printf("HX POOL ready=%u empty=%u txq=%u peak=%u full=%u cancel=%u\n",
               r.pool, r.pool_empty, r.tx_depth, r.tx_peak, r.tx_full, r.tx_cancel);
    }
    {
        struct hx_net_dma dma;
        if (ioctl(d, HX_NET_DMA, &dma) == 0) {
            if (!dma.active)
                printf("HX PIO irqmax=%u\n", dma.max_irq);
            else
                printf("HX DDR status=%x pub=%u done=%u peak=%u stalls=%u cancel=%u faults=%u wakes=%u batches=%u budget=%u max=%u irqmax=%u\n",
                   dma.status, dma.published, dma.returned, dma.peak, dma.blocked,
                   dma.cancelled, dma.faults, dma.wakes, dma.batches, dma.budget, dma.max_ticks, dma.max_irq);
        }
    }
    close(d);
    printf("HX RX fcs=%u full=%u foreign=%u wraps=%u\n",
           stats.bad_fcs, stats.rx_full, stats.filtered, stats.rx_wrap);
}
static void inventory(int local)
{
    inventory_t raw[64], *p;
    struct stat st;
    int i = 0, j, n, ps2 = 0;
    CHECK(syssgi(SGI_INVENT, SGI_INV_SIZEOF) == sizeof(*p));
    n = syssgi(SGI_INVENT, SGI_INV_READ, raw, sizeof(raw));
    CHECK(n > 0 && n < sizeof(raw) && n % sizeof(*p) == 0);
    CHECK(setinvent() == 0);
    while ((p = getinvent()) != 0) {
        CHECK(i < n / sizeof(*p));
        CHECK(raw[i].inv_class == p->inv_class && raw[i].inv_type == p->inv_type &&
              raw[i].inv_unit == p->inv_unit && raw[i].inv_controller == p->inv_controller &&
              raw[i].inv_state == p->inv_state);
        printf("INV %d %d %d %d %x\n", p->inv_class, p->inv_type, p->inv_controller, p->inv_unit,
               p->inv_state);
        for (j = 0; j < i; j++)
            CHECK(raw[j].inv_class != p->inv_class || raw[j].inv_type != p->inv_type ||
                  raw[j].inv_unit != p->inv_unit || raw[j].inv_controller != p->inv_controller ||
                  raw[j].inv_state != p->inv_state);
        if (p->inv_class == INV_MISC && p->inv_type == INV_MISC_PCKM)
            ps2 |= 1 << p->inv_state;
        ++i;
    }
    endinvent();
    CHECK(i * sizeof(*p) == n);
    CHECK(ps2 == local);
    CHECK(stat("/hw/fb0", &st) == 0 && S_ISCHR(st.st_mode));
    CHECK(stat("/hw/audio", &st) == 0 && S_ISCHR(st.st_mode));
    CHECK(stat("/hw/ttyd1", &st) == 0 && S_ISCHR(st.st_mode));
    CHECK(stat("/hw/disk/root", &st) == 0 && S_ISBLK(st.st_mode));
    CHECK((stat("/hw/input/keyboard", &st) == 0) == !!(local & 2));
    CHECK((stat("/hw/input/mouse", &st) == 0) == !!(local & 1));
    printf("HX INVENT PASS %d\n", i);
}
static void rectangle(int fd, int x, int y, int w, int h, int color)
{
    struct hx_rect r;
    memset(&r, 0, sizeof(r));
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    r.pixel = color;
    ctl(fd, HX_RECT, &r);
}
static void cursor(int fd, int x, int y)
{
    struct hx_cursor c;
    memset(&c, 0, sizeof(c));
    c.x = x;
    c.y = y;
    c.replace = c.show = 1;
    c.fg = 0x00ff00;
    c.bg = 0xffffff;
    c.bits[0] = 6;
    c.bits[2] = 2;
    ctl(fd, HX_CURSOR, &c);
}
static void graphic(int fd, int bits)
{
    struct hx_cursor invalid;
    struct hx_mode mode;
    struct hx_color pal;
    struct hx_rect r;
    unsigned char bytes[128], expect[128];
    unsigned char *map;
    int i, k, b = bits / 8;
    mode.page = b - 1;
    mode.bits = bits;
    ctl(fd, HX_MODE, &mode);
    memset(&invalid, 0, sizeof(invalid));
    invalid.replace = 1;
    invalid.fg = 0x1000000;
    CHECK(ioctl(fd, HX_CURSOR, &invalid) < 0 && errno == EINVAL);
    invalid.fg = 0;
    invalid.x = -32;
    CHECK(ioctl(fd, HX_CURSOR, &invalid) < 0 && errno == EINVAL);
    CHECK(mmap(0, 640 * 480 * b + 4096, PROT_READ, MAP_SHARED, fd, 0) == MAP_FAILED);
    CHECK(mmap(0, 4096, PROT_READ, MAP_SHARED, fd, 4096) == MAP_FAILED);
    map = (unsigned char *)mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    CHECK((void *)map != MAP_FAILED);
    map[0] = 93;
    map[4095] = 37;
    CHECK(lseek(fd, 4095, SEEK_SET) == 4095 && read(fd, bytes, 1) == 1 && bytes[0] == 37);
    CHECK(munmap((void *)map, 4096) == 0);
    pal.index = 3;
    pal.value = 63 << 12;
    ctl(fd, HX_PALETTE, &pal);
    rectangle(fd, 0, 0, 640, 480, b == 1 ? 3 : 0xf800);
    memset(&r, 0, sizeof(r));
    r.w = 641;
    r.h = 1;
    CHECK(ioctl(fd, HX_RECT, &r) < 0 && errno == EINVAL);
    for (i = 0; i < 128; i++)
        expect[i] = (i * 7 + 1) & 255;
    CHECK(lseek(fd, 0, SEEK_SET) == 0);
    CHECK(write(fd, expect, 128) == 128);
    r.w = 23;
    r.h = 1;
    r.copy = 1;
    for (k = 0; k < 2; k++) {
        r.sx = k ? 8 : 1;
        r.x = k ? 1 : 8;
        memmove(expect + r.x * b, expect + r.sx * b, r.w * b);
        ctl(fd, HX_RECT, &r);
        CHECK(lseek(fd, 0, SEEK_SET) == 0);
        CHECK(read(fd, bytes, 128) == 128);
        CHECK(memcmp(bytes, expect, 128) == 0);
    }
    rectangle(fd, 0, 0, 128, 1, b == 1 ? 3 : 0xf800);
    r.w = 7;
    r.h = 3;
    r.sx = r.x = 3;
    for (k = 0; k < 2; k++) {
        r.sy = k ? 2 : 1;
        r.y = k ? 1 : 2;
        for (i = 0; i < 3; i++)
            rectangle(fd, 3, r.sy + i, 7, 1, 8 + i);
        ctl(fd, HX_RECT, &r);
        for (i = 0; i < 3; i++) {
            int j;
            CHECK(lseek(fd, ((r.y + i) * 640 + 2) * b, SEEK_SET) >= 0);
            CHECK(read(fd, bytes, 9 * b) == 9 * b);
            for (j = 0; j < 9; j++) {
                int color = (j == 0 || j == 8) ? (b == 1 ? 3 : 0xf800) : 8 + i;
                CHECK(bytes[j * b] == (color & 255) && (b == 1 || bytes[j * b + 1] == color >> 8));
            }
        }
    }
    rectangle(fd, 3, 1, 7, 4, b == 1 ? 3 : 0xf800);
    ctl(fd, HX_SHOW, 0);
    cursor(fd, 637, 478);
    printf("HX FRAME %d\n", bits);
    sginap(6);
    CHECK(lseek(fd, (478 * 640 + 637) * b, SEEK_SET) >= 0);
    CHECK(read(fd, bytes, b) == b);
    CHECK(b == 1 ? bytes[0] == 3 : (bytes[0] == 0 && bytes[1] == 248));
    cursor(fd, -1, 0);
    printf("HX CLIP %d\n", bits);
    sginap(5);
}
static void input(int fb)
{
    struct hx_event e;
    struct pollfd p;
    int kb = device("/dev/kbd0", O_RDONLY | O_NONBLOCK);
    int ms = device("/dev/mouse0", O_RDONLY | O_NONBLOCK);
    CHECK(read(ms, &e, sizeof(e)) < 0 && errno == EAGAIN);
    printf("HX INPUT READY\n");
    p.fd = kb;
    p.events = POLLIN;
    CHECK(poll(&p, 1, 1500) == 1);
    CHECK(read(kb, &e, sizeof(e)) == sizeof(e) && e.code == 0x1c && e.flags == 1);
    p.fd = ms;
    CHECK(poll(&p, 1, 1500) == 1);
    CHECK(read(ms, &e, sizeof(e)) == sizeof(e) && e.x == 7 && e.y == 3 && e.code == 5);
    cursor(fb, 300 + e.x, 200 + e.y);
    sginap(7);
    CHECK(read(kb, &e, sizeof(e)) == sizeof(e) && e.code == 0x1c && !e.flags);
    CHECK(read(kb, &e, sizeof(e)) == sizeof(e) && e.code == 0x175 && e.flags == 1);
    CHECK(read(kb, &e, sizeof(e)) == sizeof(e) && e.code == 0x175 && !e.flags);
    CHECK(read(kb, &e, sizeof(e)) < 0 && errno == EAGAIN);
    close(ms);
    ms = device("/dev/mouse0", O_RDONLY);
    puts("HX MOUSE SYNC");
    CHECK(read(ms, &e, sizeof(e)) == sizeof(e) && e.x == -9 && e.y == -4 && e.code == 2);
    puts("HX LED ON");
    sginap(12);
    puts("HX LED OFF");
    sginap(12);
    close(ms);
    close(kb);
    printf("HX INPUT PASS\n");
}
static void graphics(void)
{
    int fb = device("/dev/fb0", O_RDWR);
    CHECK(open("/dev/fb0", O_RDWR) < 0 && errno == EBUSY);
    graphic(fb, 8);
    graphic(fb, 16);
    input(fb);
    close(fb);
    printf("HX VIDEO PASS\n");
}
static unsigned char sound[32768];
static void audio_test(void)
{
    struct hx_rate r;
    struct hx_info v;
    int i, k, fd = device("/dev/audio", O_WRONLY);
    r.bits = 16;
    r.hz = 48001;
    CHECK(ioctl(fd, HX_RATE, &r) < 0 && errno == EINVAL);
    for (k = 0; k < 2; k++) {
        r.bits = k ? 16 : 8;
        r.hz = k ? 48000 : 8000;
        ctl(fd, HX_RATE, &r);
        CHECK(r.hz == (k ? 48000 : 8000));
        for (i = 0; i < 1024; i += 4) {
            sound[i] = k ? 0x12 : 0xa0;
            sound[i + 1] = k ? 0x34 : 0x60;
            sound[i + 2] = k ? 0xdc : 0xa0;
            sound[i + 3] = k ? 0xbb : 0x60;
        }
        if (k) {
            sound[0] = 0x80;
            sound[1] = 0;
            sound[2] = 0x7f;
            sound[3] = 0xff;
            memset(sound + 4, 0, 4);
        } else {
            sound[0] = 0;
            sound[1] = 255;
            sound[2] = sound[3] = 128;
        }
        CHECK(write(fd, sound, 7) == 7);
        CHECK(write(fd, sound + 7, 1017) == 1017);
        ctl(fd, HX_DRAIN, 0);
        ctl(fd, HX_INFO, &v);
        CHECK(v.played == (k ? 256 : 512) && v.irq && !v.errors);
    }
    CHECK(write(fd, sound, 64) == 64);
    sginap(3);
    ctl(fd, HX_STOP, 0);
    ctl(fd, HX_INFO, &v);
    CHECK(v.errors > 0);
    CHECK(write(fd, sound, 512) == 512);
    ctl(fd, HX_DRAIN, 0);
    ctl(fd, HX_INFO, &v);
    CHECK(v.played == 128);
    close(fd);
    puts("HX AUDIO PASS");
}
#ifdef TE_DMA_TEST
static int spacing, mode;
#endif
static void udp_batch(int n, int count, int port)
{
    struct sockaddr_in addr;
    struct pollfd p;
    unsigned char a[1472], b[1472];
    int s = socket(AF_INET, SOCK_DGRAM, 0), i;
    CHECK(s >= 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(0xc0000202u);
    for (i = 0; i < n; i++)
        a[i] = i * 17 + 3;
#ifdef TE_DMA_TEST
    if (port == 7005) {
        int size = 131072;
        CHECK(setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) == 0);
        a[0] = 0;
        a[1] = count;
        a[2] = spacing >> 8;
        a[3] = spacing;
        a[4] = mode;
    }
#endif
    CHECK(sendto(s, a, n, 0, (struct sockaddr *)&addr, sizeof(addr)) == n);
    p.fd = s;
    p.events = POLLIN;
    for (i = 0; i < count; i++) {
        if (count > 1)
            a[0] = i;
        CHECK(poll(&p, 1, 2000) == 1);
        CHECK(recv(s, b, sizeof(b), 0) == n && !memcmp(a, b, n));
    }
    close(s);
}
static void udp_packets(int n, int count)
{
    udp_batch(n, count, count == 1 ? 7000 : count == 4 ? 7001 : 7002);
}
static void udp_echo(int n) { udp_packets(n, 1); }
#ifdef TE_REGRESS
/* Only the private Verilator fixture can inject these faults. */
static void te_regress(void)
{
    struct hx_stats first = stats;
    struct ifdatareq data;
    struct hx_net_ring r;
    int ctl_fd, k;
    struct ifreq flags;
    struct sockaddr_in peer;
    struct pollfd wait;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(fd >= 0);
    memset(&data, 0, sizeof(data));
    strcpy(data.ifd_name, "te0");
    CHECK(ioctl(fd, SIOCGIFDATA, &data) == 0);
    printf("HX TX counts %u %u\n", data.ifd_ifd.ifi_opackets, stats.tx);
    puts("HX RX PACE");
    sginap(10);
    status();
    printf("HX PACE filtered %u full %u\n", stats.filtered - first.filtered,
           stats.rx_full - first.rx_full);
    first = stats;
    udp_packets(43, 16);
    status();
    CHECK(stats.rx == first.rx + 16 && stats.rx_full == first.rx_full);
    puts("HX PACE UDP 16 PASS");
    ctl_fd = device("/dev/hxctl", O_RDONLY);
    ctl(ctl_fd, HX_NET_RING, &r);
    if (r.active) {
        first = stats;
        for (k = 0; k < 5; ++k)
            udp_batch(43, 16, 7003);
        status();
        ctl(ctl_fd, HX_NET_RING, &r);
        {
            struct hx_net_dma dma;
            int active = ioctl(ctl_fd, HX_NET_DMA, &dma) == 0 && dma.active;
            CHECK(stats.rx == first.rx + 80 && !r.missed);
            CHECK(active ? dma.peak && !dma.faults && !dma.cancelled : r.peak >= 4);
        }
        CHECK(stats.rx_wrap - first.rx_wrap >= 2);
        puts("HX BURST UDP 80 PASS");
    }
    for (k = 60; k <= 63; ++k)
        udp_echo(k);
    udp_echo(1471);
    udp_echo(1470);
    udp_echo(1469);
    close(ctl_fd);
    status();
    first = stats;
    puts("HX RX POLL");
    sginap(130);
    status();
    printf("HX POLL received %u irq %u\n", stats.rx - first.rx,
           stats.irq[6] - first.irq[6]);
    puts("HX RX RESUME");
    sginap(4);
    udp_echo(37);
    memset(&flags, 0, sizeof(flags));
    strcpy(flags.ifr_name, "te0");
    CHECK(ioctl(fd, SIOCGIFFLAGS, &flags) == 0);
    memset(&peer, 0, sizeof(peer));
    peer.sin_family = AF_INET;
    peer.sin_port = htons(7000);
    peer.sin_addr.s_addr = htonl(0xc0000202u);
    wait.fd = fd;
    wait.events = POLLIN;
    status();
    first = stats;
    puts("HX PHY SILENT");
    CHECK(sendto(fd, "test", 4, 0, (struct sockaddr *)&peer, sizeof(peer)) == 4);
    CHECK(poll(&wait, 1, 100) == 0);
    status();
    CHECK(stats.speed && stats.rx == first.rx && stats.tx > first.tx);
    flags.ifr_flags &= ~IFF_UP;
    CHECK(ioctl(fd, SIOCSIFFLAGS, &flags) == 0);
    flags.ifr_flags |= IFF_UP;
    CHECK(ioctl(fd, SIOCSIFFLAGS, &flags) == 0);
    close(fd);
    sginap(10);
    udp_echo(37);
    status();
    net_diag();
    puts("HX PHY RECOVERY PASS");
}
#endif
static void stress(int seconds)
{
    int fb = device("/dev/fb0", O_RDWR), a = device("/dev/audio", O_WRONLY | O_NONBLOCK);
    int ms = device("/dev/mouse0", O_RDONLY | O_NONBLOCK);
    int kb = device("/dev/kbd0", O_RDONLY | O_NONBLOCK);
    int sys = device("/unix", O_RDONLY), ram = device("/var/hx", O_RDWR | O_CREAT);
    struct hx_rate r;
    struct hx_info v;
    struct hx_event e;
    struct hx_stats first = stats;
    struct hx_mode m;
    int i, n = 0, keys = 0, mice = 0, filled = 0;
    unsigned char buf[1024], copy[1024];
    time_t start;
    m.page = 1;
    m.bits = 16;
    ctl(fb, HX_MODE, &m);
    rectangle(fb, 0, 0, 640, 480, 0);
    ctl(fb, HX_SHOW, 0);
    r.bits = 8;
    r.hz = 8000;
    ctl(a, HX_RATE, &r);
    for (i = 0; i < sizeof(sound); i += 2) {
        sound[i] = 0xa0;
        sound[i + 1] = 0x60;
    }
    CHECK(write(a, sound, sizeof(sound)) == sizeof(sound));
    puts("HX MIX START");
    start = time(0);
    do {
        int len;
        rectangle(fb, n % 600, (n * 3) % 440, 40, 40, n & 65535);
        cursor(fb, n % 640, n % 480);
#ifdef TE_RING_TEST
        if (n < 5)
            udp_batch(43, 16, 7003);
        else
#endif
            udp_echo(31 + n % 47);
        CHECK(read(sys, buf, 1024) == 1024);
        CHECK(lseek(ram, 0, SEEK_SET) == 0 && write(ram, buf, 1024) == 1024);
        CHECK(lseek(ram, 0, SEEK_SET) == 0 && read(ram, copy, 1024) == 1024);
        CHECK(!memcmp(buf, copy, 1024));
        while (read(kb, &e, sizeof(e)) == sizeof(e)) {
            CHECK(e.code == 0x1c && e.flags == !(keys & 1));
            keys++;
        }
        while (read(ms, &e, sizeof(e)) == sizeof(e)) {
            CHECK(e.x == 1 && e.y == -2 && e.code == 0);
            mice++;
        }
        ctl(a, HX_INFO, &v);
        CHECK(v.errors == first.audio_under);
        len = v.free & ~63;
        if (len) {
            CHECK(write(a, sound, len) == len);
            filled += len;
        }
        if (!(n % 32))
            printf("HX MIX %d %d %d %d\n", n, keys, mice, filled);
        n++;
        sginap(10);
    } while (time(0) - start <= seconds);
    puts("HX MIX END");
    sginap(2);
    while (read(kb, &e, sizeof(e)) == sizeof(e)) {
        CHECK(e.code == 0x1c && e.flags == !(keys & 1));
        keys++;
    }
    while (read(ms, &e, sizeof(e)) == sizeof(e)) {
        CHECK(e.x == 1 && e.y == -2 && e.code == 0);
        mice++;
    }
    CHECK(keys == 2 * mice);
    ctl(a, HX_DRAIN, 0);
    close(a);
    close(ms);
    close(kb);
    close(sys);
    close(ram);
    close(fb);
    status();
    CHECK(stats.audio_under == first.audio_under && !stats.video_under);
    CHECK(stats.irq[2] > first.irq[2] && stats.irq[3] > first.irq[3] &&
          stats.irq[4] > first.irq[4] && stats.irq[5] > first.irq[5] &&
          stats.irq[6] > first.irq[6] && stats.irq[7] > first.irq[7]);
    CHECK(keys > 0 && mice > 0 && n > 1 && filled > 32768);
    CHECK(!stats.lost[0] && !stats.lost[1]);
    printf("HX MIX PASS %d loops %d PCM bytes %d keys %d mice\n", n, filled, keys, mice);
}
#ifdef TE_IDO_LOAD
static int start_ido(void)
{
    int child;
    CHECK(mkdir("/var/tmp",0755)==0 || errno==EEXIST);
    child=fork();
    CHECK(child>=0);
    if (!child) {
        execl("/sbin/sh","sh","-c",
              "PATH=/usr/bin:/usr/lib:/sbin; TMPDIR=/var/tmp; export PATH TMPDIR; "
              "echo 'int test(void){return 63;}' >/var/tmp/hx.c; "
              "cc -O0 -c /var/tmp/hx.c -o /var/tmp/hx.o && test -s /var/tmp/hx.o",(char *)0);
        _exit(127);
    }
    puts("HX IDO START");
    return child;
}
#endif
#ifdef TE_DMA_TEST
static void series(int bytes, int number, int us, int control)
{
    spacing = us;
    mode = control;
    udp_batch(bytes, number, 7005);
}
static void dma_test(void)
{
    static int sizes[] = {24,32,48,64};
    static int mtu[] = {5000,3000,2000,1500,1000,500,250,0};
    static int sweep[] = {1000,750,500,400,300,250,200,0};
    int i, j, d;
#ifdef TE_IDO_LOAD
    int child, rc;
#endif
    struct hx_net_dma dma;
    udp_echo(37);
    d = device("/dev/hxctl", O_RDONLY);
    ctl(d, HX_NET_DMA, &dma);
    CHECK(dma.active);
#ifdef TE_ONLY_SOAK
    puts("HX ONLY SOAK");
#else
#ifdef TE_ONLY_BURSTS
    puts("HX ONLY BURSTS");
#endif
#ifdef TE_IDO_LOAD
    child = start_ido();
#else
    puts("HX DELAY SHORT");
    series(43,64,0,1);
    net_diag();
    puts("HX DELAY MTU");
    series(1472,64,0,1);
    net_diag();
    ctl(d, HX_NET_DMA, &dma);
    CHECK(dma.peak == 64 && dma.published == dma.returned);
    for (i=0;i<6;++i) {
        series(1472,48,300,0);
        series(1472,48,0,0);
    }
    puts("HX 576 PASS");
#endif
    series(43,16,500,0);
    for (i=0;i<5;++i)
        series(43,16,0,0);
    for (i=0;i<4;++i)
        series(43,sizes[i],0,0);
    series(1472,1,0,0);
    puts("HX SHORT PASS");
    for (i=0;i<8;++i)
        series(1472,16,mtu[i],0);
    series(1472,1,0,0);
    puts("HX MTU PASS");
    for (j=0;j<3;++j)
        for (i=0;i<8;++i)
            series(1472,48,sweep[i],0);
    series(1472,1,0,0);
    puts("HX SWEEP PASS");
#ifdef TE_IDO_LOAD
    CHECK(waitpid(child, &rc, 0)==child && !rc);
    puts("HX IDO PASS");
    net_diag();
#else
    for (i=0;i<5;++i) {
        series(43,16,0,0);
        series(1472,16,3000,0);
        series(43,16,500,0);
    }
    series(1472,1,0,0);
    puts("HX MIXED PASS");
#endif
#endif
#ifndef TE_IDO_LOAD
    for (j=0;j<2;++j) {
#ifdef TE_ONLY_BURSTS
        if (j) break;
#elif defined(TE_ONLY_SOAK)
        if (!j) continue;
#endif
        for (i=0;i<(j ? 20 : 5);++i) {
            series(43,100,1000,j*2);
            series(1472,64,3000,j*2);
            if (j)
                series(1472,48,1000,2);
        }
        series(1472,1,0,0);
        puts(j ? "HX SOAK PASS" : "HX STEADY PASS");
        net_diag();
    }
#endif
    ctl(d, HX_NET_DMA, &dma);
    CHECK(!dma.cancelled && !dma.faults && dma.published == dma.returned);
    close(d);
}
#endif
#ifdef TE_RING_TEST
/* Private RTL fixture. Interrupt and RMII gates exist in the test PHY only. */
static void membership(int fd, int cmd, unsigned suffix)
{
    struct ifreq req;
    unsigned char group[] = {1, 0, 0x5e, 0x11, 0x22, 0};
    group[5] = suffix;
    memset(&req, 0, sizeof(req));
    strcpy(req.ifr_name, "te0");
    req.ifr_addr.sa_family = AF_UNSPEC;
    memcpy(req.ifr_addr.sa_data, group, sizeof(group));
    CHECK(ioctl(fd, cmd, &req) == 0);
}
static void ring_test(void)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0), d, i;
    struct hx_net_ring r;
    struct hx_stats prev;
    struct hx_net_dma dma;
    int active;
#ifdef TE_IDO_LOAD
    int child, rc;
#endif
    struct sockaddr_in peer;
    unsigned char buf[128];
    CHECK(fd >= 0);
    udp_echo(37);
    d = device("/dev/hxctl", O_RDONLY);
    ctl(d, HX_NET_RING, &r);
    CHECK(r.active);
    /* 0x01 and 0x33 select the same LAF bit. Dropping one subscription
     * must keep the other. Verify final removal with another injection. */
    membership(fd, SIOCADDMULTI, 0x01);
    membership(fd, SIOCADDMULTI, 0x33);
    membership(fd, SIOCDELMULTI, 0x01);
    status();
    prev = stats;
    puts("HX GROUP INJECT");
    sginap(3);
    status();
    CHECK(stats.rx == prev.rx + 1 && stats.filtered == prev.filtered);
    membership(fd, SIOCDELMULTI, 0x33);
    prev = stats;
    puts("HX GROUP INJECT");
    sginap(3);
    status();
    CHECK(stats.filtered == prev.filtered + 1 && stats.rx == prev.rx);
    puts("HX GROUP PASS");
    /* Pause the peer RMII clock, queue seven frames, then drain via TX_DONE. */
    memset(&peer, 0, sizeof(peer));
    peer.sin_family = AF_INET;
    peer.sin_port = htons(7004);
    peer.sin_addr.s_addr = htonl(0xc0000202u);
    prev = stats;
    puts("HX TX HOLD");
    for (i = 0; i < 8; ++i) {
        memset(buf, i + 17, sizeof(buf));
        CHECK(sendto(fd, buf, sizeof(buf), 0, (struct sockaddr *)&peer, sizeof(peer)) == sizeof(buf));
    }
    puts("HX TX RELEASE");
    sginap(12);
    status();
    net_diag();
    ctl(d, HX_NET_RING, &r);
    CHECK(stats.tx == prev.tx + 8 && r.tx_depth == 0 && r.tx_peak == 7 && !r.tx_full);
    puts("HX TX QUEUE PASS");
    prev = stats;
    active = ioctl(d, HX_NET_DMA, &dma) == 0 && dma.active;
    puts(active ? "HX DMA SATURATE" : "HX RING SATURATE");
    sginap(20);
    status();
    net_diag();
    ctl(d, HX_NET_RING, &r);
    CHECK(r.peak == 32 && r.missed == r.no_desc && !r.ready);
    CHECK(stats.rx_full == prev.rx_full + r.missed);
    if (active) {
        ctl(d, HX_NET_DMA, &dma);
        CHECK(dma.peak == 64 && dma.blocked && dma.returned == dma.published);
        CHECK(!dma.faults && !dma.cancelled && (r.missed == 8 || r.missed == 9));
        CHECK(stats.rx == prev.rx + 106 - r.missed);
    } else
        CHECK(r.missed == 8 && stats.rx == prev.rx + 32);
    udp_echo(1472);
    puts("HX RING RECOVERY PASS");
    close(d);
    close(fd);
    status();
#ifdef TE_IDO_LOAD
    child = start_ido();
#endif
    stress(4);
#ifdef TE_IDO_LOAD
    CHECK(waitpid(child, &rc, 0) == child && !rc);
    puts("HX IDO PASS");
    d = device("/dev/hxctl", O_RDONLY);
    ctl(d, HX_NET_DMA, &dma);
    CHECK(dma.active && !dma.cancelled && !dma.faults && dma.published == dma.returned);
    close(d);
#endif
    net_diag();
    CHECK(stats.rx_full == r.missed);
}
#endif
static void errors(void)
{
    struct hx_stats first = stats;
    puts("HX IRQ TEST");
    puts("HX FCS TEST");
    sginap(20);
    status();
    CHECK(stats.bad[0] > first.bad[0] && stats.bad[1] > first.bad[1]);
    CHECK(stats.drops > first.drops);
    printf("HX RX bad FCS %u full %u foreign %u\n", stats.bad_fcs, stats.rx_full, stats.filtered);
    CHECK(stats.bad_fcs > first.bad_fcs &&
          (stats.rx_full > first.rx_full || stats.filtered == first.filtered + 8) &&
          stats.filtered > first.filtered && stats.rx == first.rx);
    /* Exercise a complete descriptor wrap regardless of the producer
     * position. The old nine-frame sequence suffices on 2/4-slot MACs. */
    {
        struct hx_net_ring info;
        int k, d = device("/dev/hxctl", O_RDONLY);
        int extra = ioctl(d, HX_NET_RING, &info) == 0 && info.active ? 6 : 0;
        close(d);
        udp_packets(43, 4);
        udp_echo(33);
        udp_packets(47, 4);
        for (k = 0; k < extra; ++k)
            udp_packets(44 + k, 4);
        status();
        CHECK(stats.rx == first.rx + 9 + 4 * extra && stats.rx_wrap > first.rx_wrap);
    }
    printf("HX RX ORDER PASS %u\n", stats.rx_wrap - first.rx_wrap);
    puts("HX LINK OFF");
    sginap(175);
    status();
    CHECK(!stats.speed);
    puts("HX LINK ON");
    sginap(175);
    status();
    CHECK(stats.speed);
    udp_echo(33);
    status();
    net_diag();
    puts("HX ERRORS PASS");
}
#ifdef TE_STREAM
#include <sys/time.h>
#include <sys/sysmp.h>
#include <sys/tcpipstats.h>
static struct udpstat udp_stats(void)
{
    static struct kna kna;
    CHECK(sysmp(MP_SAGET, MPSA_TCPIPSTATS, &kna, sizeof(kna)) >= 0);
    return kna.udpstat;
}
/* The peer fills one train per request. Measure through the last recv()
 * and allow a bounded quiet period to collect drops after a full queue. */
static void rate_test(void)
{
#ifdef TE_RATE_SLOW
    static const unsigned periods[] = {12000,9000,7500};
#else
    static const unsigned periods[] = {6000,3000,2000,1000,500,0};
#endif
    struct sockaddr_in peer;
    struct pollfd p;
    struct hx_net_ring before, after;
    struct hx_net_dma dma;
    struct timeval first, last;
    struct udpstat start_udp, end_udp;
    int j,i,s,d,n,previous,got,size=131072;
    unsigned us;
    unsigned char a[1472],b[1472];
    udp_echo(37);
    d=device("/dev/hxctl",O_RDONLY);
    s=socket(AF_INET,SOCK_DGRAM,0);
    CHECK(s>=0);
    CHECK(setsockopt(s,SOL_SOCKET,SO_RCVBUF,&size,sizeof(size))==0);
    memset(&peer,0,sizeof(peer));
    peer.sin_family=AF_INET;
    peer.sin_addr.s_addr=htonl(0xc0000202u);
    peer.sin_port=htons(7005);
    CHECK(connect(s,(struct sockaddr*)&peer,sizeof(peer))==0);
    p.fd=s;p.events=POLLIN;
    for(j=0;j<sizeof(periods)/sizeof(periods[0]);++j) {
        for(i=5;i<sizeof(a);++i) a[i]=i*17+3+j;
        a[0]=0;a[1]=192;a[2]=periods[j]>>8;a[3]=periods[j];a[4]=0;
        ctl(d,HX_NET_RING,&before);
        start_udp=udp_stats();
        previous=-1;got=0;
        CHECK(gettimeofday(&first,0)==0);
        CHECK(send(s,a,sizeof(a),0)==sizeof(a));
        while(got<192) {
            n=poll(&p,1,200);
            CHECK(n>=0);
            if (!n)break;
            CHECK(recv(s,b,sizeof(b),0)==sizeof(b));
            CHECK(b[0]>previous && b[0]<192 && !memcmp(a+1,b+1,sizeof(b)-1));
            previous=b[0];
            ++got;
            CHECK(gettimeofday(&last,0)==0);
        }
        CHECK(got>0);
        us=(last.tv_sec-first.tv_sec)*1000000+last.tv_usec-first.tv_usec;
        ctl(d,HX_NET_RING,&after);
        ctl(d,HX_NET_DMA,&dma);
        CHECK(!dma.cancelled && !dma.faults && dma.published==dma.returned);
        CHECK(!after.ready && after.accepted-before.accepted+after.missed-before.missed==192);
        printf("HX TRAIN us=%u got=%d/192 accepted=%u missed=%u desc=%u elapsed=%u\n",
            periods[j],got,after.accepted-before.accepted,after.missed-before.missed,
            after.no_desc-before.no_desc,us);
        end_udp=udp_stats();
        printf("HX UDP in=%u fullsock=%u\n",
            (unsigned)(end_udp.udps_ipackets-start_udp.udps_ipackets),
            (unsigned)(end_udp.udps_fullsock-start_udp.udps_fullsock));
    }
    close(d);close(s);
    udp_echo(1472);
    net_diag();
    puts("HX STREAM PASS");
}
#endif
#ifdef TE_ALLOC_TEST
static void allocation_test(void)
{
    int d = device("/dev/hxctl", O_RDONLY);
    struct hx_net_dma dma;
    struct hx_net_diag diag;
    udp_echo(37);
    puts("HX NO MBUF");
    sginap(10);
    ctl(d,HX_NET_DMA,&dma);
    ctl(d,HX_NET_DIAG,&diag);
    CHECK(dma.active && dma.cancelled == 1 && !dma.faults);
    CHECK(dma.published == dma.returned && diag.no_mbuf == 1 && !diag.queue_full);
    udp_echo(1472);
    puts("HX RATE 10");
    sginap(115);
    status();
    CHECK(stats.speed == 10);
    udp_echo(1472);
    puts("HX RATE 100");
    sginap(115);
    status();
    CHECK(stats.speed == 100);
    udp_echo(1472);
    net_diag();
    close(d);
    puts("HX ALLOC AND RATE PASS");
}
#endif
#ifdef TE_SERVICES
static void run_guest(char *path, char **args)
{
    int rc, child = fork();
    CHECK(child>=0);
    if (!child) {
        execv(path,args);
        _exit(127);
    }
    CHECK(waitpid(child,&rc,0)==child && !rc);
}
static void services(void)
{
    struct sockaddr_in addr;
    int i, s, n;
    unsigned char a[1024], b[1024];
    char *inv[] = {"hinv","-c","network",0};
    char *dhcp[] = {"proclaim","-e","te0",0};
    char *ping[] = {"ping","-n","-c","1","192.0.2.1",0};
    mkdir("/var/adm", 0755);
    run_guest("/sbin/hinv",inv);
    run_guest("/usr/etc/proclaim",dhcp);
    run_guest("/sbin/ping",ping);
    s = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(s >= 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(7006);
    addr.sin_addr.s_addr = htonl(0xc0000201u);
    CHECK(connect(s, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    for (i=0;i<sizeof(a);++i)
        a[i]=i*17+3;
    CHECK(write(s,a,sizeof(a)) == sizeof(a));
    for (i=0;i<sizeof(b);i+=n) {
        n=read(s,b+i,sizeof(b)-i);
        CHECK(n>0);
    }
    CHECK(!memcmp(a,b,sizeof(a)));
    close(s);
    puts("HX TCP PASS");
    net_diag();
}
#endif
#ifdef MIX_BOOT
static void configure(void)
{
    struct ifreq ifr;
    struct sockaddr_in *addr = (struct sockaddr_in *)&ifr.ifr_addr;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(s >= 0);
    memset(&ifr, 0, sizeof(ifr));
    strcpy(ifr.ifr_name, "te0");
    addr->sin_family = AF_INET;
    addr->sin_addr.s_addr = htonl(0xc0000201u);
    CHECK(ioctl(s, SIOCSIFADDR, &ifr) == 0);
    close(s);
}
#endif
int main(int argc, char **argv)
{
    char *name = argc > 1 ? argv[1] : "local";
    pid1 = getpid() == 1;
    if (pid1) {
        int c = open("/dev/console", O_RDWR);
        if (c >= 0) {
            dup2(c, 1);
            dup2(c, 2);
        }
        name = "local";
#ifdef MIX_BOOT
        name = "mix";
#ifdef NET_CHECK
        name = "errors";
#endif
#ifndef TE_SERVICES
        configure();
#endif
#endif
    }
    setbuf(stdout, 0);
    printf("HX CHECK %s\n", name);
    filesystem();
    status();
    if (!strcmp(name, "local")) {
        inventory(3);
        graphics();
        audio_test();
    } else if (!strcmp(name, "audio"))
        audio_test();
    else if (!strcmp(name, "release")) {
        int fb = device("/dev/fb0", O_RDWR);
        rectangle(fb, 0, 0, 640, 480, 0);
        ctl(fb, HX_SHOW, 0);
        /* Deliberately leave the descriptor open across process exit. */
        _exit(0);
    } else if (!strcmp(name, "bare"))
        inventory(0);
    else if (!strcmp(name, "keyboard"))
        inventory(2);
    else if (!strcmp(name, "stress")) {
        inventory(3);
        stress(92);
    } else if (!strcmp(name, "mix"))
#ifdef TE_STREAM
        rate_test();
#elif defined(TE_ALLOC_TEST)
        allocation_test();
#elif defined(TE_SERVICES)
        services();
#elif defined(TE_DMA_TEST)
        dma_test();
#elif defined(TE_RING_TEST)
        ring_test();
#else
        stress(4);
#endif
    else if (!strcmp(name, "errors")) {
#ifdef NET_CHECK
        /* The early PID 1 test runs the two shell commands in one
         * process. Account for the successful ARP/UDP exchange first. */
        udp_echo(37);
        udp_echo(1472);
        puts("HX NET PASS");
        status();
#ifdef TE_REGRESS
        te_regress();
#endif
#endif
        errors();
    } else if (!strcmp(name, "net")) {
        udp_echo(37);
        udp_echo(1472);
        puts("HX NET PASS");
    } else if (!strcmp(name, "stat"))
        net_diag();
    else
        return 2;
    status();
    puts("HX CHECK PASS");
    if (pid1)
        for (;;)
            pause();
    return 0;
}
