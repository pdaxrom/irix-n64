#include <sys/types.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/param.h>
#include <sys/signal.h>
#include <sys/stream.h>
#include <sys/strids.h>
#include <sys/strmp.h>
#include <sys/stropts.h>
#include <sys/stty_ld.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/hwgraph.h>
#include <sys/invent.h>
#include "ip64invent.h"
#include "hidinput.h"
#include "cart.h"
#include <machine/joybus.h>
#include "video.h"

#define ipcu_tx n64_try_write
#define ipcu_has_uart() (n64_caps & CAP_UART)
#define ipcu_video_rows() IP64_VIDEO_ROWS(ip64_fb_height)
#define ipcu_video_cols() IP64_VIDEO_COLS(ip64_fb_width)
#define ipcu_video_write ip64_video_write

static void ipcu_inventory(dev_t serial, dev_t display)
{
    if (ipcu_has_uart())
        device_inventory_add(serial, INV_SERIAL, INV_IP64_UART, 0, 1, n64_caps);
    if (ip64_fb_width)
        device_inventory_add(display, INV_GRAPHICS, INV_IP64_FB, 0, 0,
            IP64_FB_MODE(ip64_fb_width, ip64_fb_height, ip64_fb_depth));
}

static int ipcu_ready(int local)
{
    return local ? n64keyboard_console_poll() || iphid_ready() : n64_readable();
}

static int ipcu_getc(int local)
{
    if (!local) return n64_getc();
    return n64keyboard_console_poll() ? n64keyboard_console_getc() : iphid_getc();
}

static void ipcu_video_tick(void)
{
    n64keyboard_console_intr();
    iphid_repeat();
}

static void ipcu_video_open(void)
{
    iphid_console(1);
    ip64_video_private = 1;
    ip64_video_clear();
}

static void ipcu_video_close(void)
{
    iphid_console(0);
    n64keyboard_console_close();
}

#include "../common/ipcu.h"

void ip64_input_register(void)
{
    extern void ipjb_register(void);
    ipcu_register();
    ipjb_register();
}
