/* Run the selected ReBSD transport against in-memory DPRAM and registers. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "cart.h"

static unsigned regs[0x4000/4], dpram[4096/4], ctrl, deliveries, completed;
static unsigned ints_reads, bad_ints, errors, ctrl_accesses;
static unsigned char frame[128];
static unsigned *reg_at(unsigned addr)
{
    assert(!(addr & 3));
    if (addr == 0x1fd01020) {
        ++ctrl_accesses;
        return &ctrl;
    }
    if (addr == 0x1fe10098 && ++ints_reads == 1 && bad_ints)
        return &bad_ints;
    if (addr >= 0x1fe10000 && addr < 0x1fe14000)
        return &regs[(addr - 0x1fe10000) / 4];
    assert(addr >= 0x1fe00000 && addr < 0x1fe01000);
    return &dpram[(addr - 0x1fe00000) / 4];
}

#define panic(msg) assert(0)
#include "usb-host.c"

unsigned n64_irq_mask;
static int paused, pi_busy;
int n64pi_bus_enter(char *owner) { return pi_busy; }
void n64pi_bus_leave(char *owner) {}
int usbn_rx_full(void) { return paused; }
void usbn_input(int unit, const unsigned char *data, unsigned len)
{
    assert(!unit && len == sizeof(frame) && !memcmp(data, frame, len));
    deliveries++;
}
void usbn_input_error(int unit) { assert(!unit); ++errors; }
void usbn_link_reset(int unit) {}
void usbn_tx_done(int unit, int error) { assert(!unit && !error); completed++; }

int main(void)
{
    unsigned char mac[6], setup[8] = {0, USB_REQUEST_SET_CONFIGURATION, 1};
    for (unsigned i = 0; i < sizeof(frame); i++) frame[i] = i;
    assert(usbn_hw_init(0, mac) && n64_irq_mask == 0x801);
    assert(!memcmp(mac, "\002\144\0\0\0\020", 6));
    assert(usbn_hw_send(0, frame, 128) == EBUSY);
    memcpy(dpram, setup, sizeof(setup));
    n64usb_handle_setup();
    assert(usbn_hw_send(0, frame, 128) == 0);
    assert(!memcmp((char *)dpram + USB_DPRAM_EP2_IN_BUF, frame, 64));
    assert(usbn_hw_send(0, frame, 128) == EBUSY);
    n64usb_ep2_in(NULL, 64);
    assert(!memcmp((char *)dpram + USB_DPRAM_EP2_IN_BUF, frame + 64, 64));
    n64usb_ep2_in(NULL, 64);
    assert(!completed);
    n64usb_ep2_in(NULL, 0);
    assert(completed == 1);
    /* Real PI trace. A second read must service the pending EP2
     * completion without waiting for another interrupt. */
    assert(!errors && !n64_usb_int_retries);
    assert(!usbn_hw_send(0, frame, 60));
    regs[USB_BUFF_STATUS / 4] = 1u << 4;
    regs[USB_INTS / 4] = USB_INTS_BUFF_STATUS;
    bad_ints = 0x00980000;
    ints_reads = 0;
    usbn_hw_poll();
    assert(ints_reads == 2 && n64_usb_int_retries == 1);
    assert(completed == 2 && !errors);

    /* Even two invalid samples with plausible low bits must not
     * complete the transfer or reset the link. Keep the IRQ armed. */
    assert(!usbn_hw_send(0, frame, 60));
    regs[USB_INTS / 4] = bad_ints | USB_INTS_BUS_RESET | USB_INTS_BUFF_STATUS;
    ints_reads = ctrl_accesses = 0;
    usbn_hw_poll();
    assert(ints_reads == 2 && n64_usb_int_retries == 2 && ctrl_accesses == 1);
    assert(completed == 2 && n64usb_configured && errors == 1);
    bad_ints = ints_reads = 0;
    regs[USB_INTS / 4] = USB_INTS_BUFF_STATUS;
    usbn_hw_poll();
    assert(ints_reads == 1 && completed == 3 && errors == 1);
    puts("PASS USB INTS resample, persistent fault, IRQ rearm and recovery");
    n64usb_ep1_out(frame, 64);
    n64usb_ep1_out(frame + 64, 64);
    assert(!deliveries);
    struct n64usb_ep *ep = n64usb_find_ep(EP1_OUT_ADDR);
    unsigned *ctrl_out = &dpram[ep->buf_ctrl_offset / 4];
    unsigned toggle = ep->next_pid;
    *ctrl_out = 0; /* completed OUT ZLP */
    paused = 1;
    n64usb_ep1_out(NULL, 0);
    assert(deliveries == 1 && n64usb_rx_paused && !*ctrl_out);
    assert(ep->next_pid == toggle);
    paused = 0;
    pi_busy = 1;
    assert(usbn_hw_rx_resume() == EBUSY && !*ctrl_out);
    pi_busy = 0;
    assert(!usbn_hw_rx_resume() && (*ctrl_out & USB_BUF_CTRL_AVAIL));
    assert(!n64usb_rx_paused && ep->next_pid != toggle);
    assert(!usbn_hw_rx_resume() && ep->next_pid != toggle);
    paused = 1;
    *ctrl_out = 0;
    n64usb_arm_rx();
    assert(n64usb_rx_paused);
    n64usb_reset_state();
    paused = 0;
    assert(!n64usb_rx_paused && !usbn_hw_rx_resume() && !*ctrl_out && errors == 1);
    puts("PASS USB CDC ECM configuration, TX, RX, ZLP, OUT pause, toggle and reset");
}
