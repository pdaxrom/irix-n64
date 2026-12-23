/* Run the selected ReBSD transport against in-memory DPRAM and registers. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "cart.h"

static unsigned regs[0x4000/4], dpram[4096/4], ctrl, deliveries, completed;
static unsigned char frame[128];
static unsigned *reg_at(unsigned addr)
{
    assert(!(addr & 3));
    if (addr == 0x1fd01020) return &ctrl;
    if (addr >= 0x1fe10000 && addr < 0x1fe14000)
        return &regs[(addr - 0x1fe10000) / 4];
    assert(addr >= 0x1fe00000 && addr < 0x1fe01000);
    return &dpram[(addr - 0x1fe00000) / 4];
}

#define panic(msg) assert(0)
#include "usb-host.c"

unsigned n64_irq_mask;
int n64pi_bus_enter(char *owner) { return 0; }
void n64pi_bus_leave(char *owner) {}
void usbn_input(int unit, const unsigned char *data, unsigned len)
{
    assert(!unit && len == sizeof(frame) && !memcmp(data, frame, len));
    deliveries++;
}
void usbn_input_error(int unit) { assert(0); }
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
    n64usb_ep1_out(frame, 64);
    n64usb_ep1_out(frame + 64, 64);
    assert(!deliveries);
    n64usb_ep1_out(NULL, 0);
    assert(deliveries == 1);
    puts("PASS USB CDC ECM configuration, TX, RX and zero-length packets");
}
