/* Model an IRIX scheduling delay between a BUSY sample and a timer read. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#define HEXY_CPU_HZ 96000000u
static unsigned tx, reads, polls, ticks, delta, last;
static uint32_t sd_ticks(void)
{
    /* Cross the 32-bit timer wrap in the first wait iteration. */
    assert(tx == 1);
    return 0xfffffff0u + ticks++ * delta;
}
static unsigned mock_status(void)
{
    assert(++polls <= 2);
    return polls == 1 ? 2 : last;
}
#define SPI_TX(b) do { assert((b) == 255 && !tx); ++tx; } while (0)
#define SPI_RX() (++reads, 0xfeu)
#define SPI_STATUS() mock_status()
#include "../ip63/spi-byte.h"

static void check(unsigned wait, unsigned final, int expected, unsigned late)
{
    tx = reads = polls = ticks = late_ready = 0;
    delta = wait;
    last = final;
    assert(sd_transfer(255) == expected);
    assert(tx == 1 && polls == 2 && reads == (expected == 0xfe));
    assert(late_ready == late);
}
int main(void)
{
    check(96, 4, 0xfe, 0);
    check(960000, 4, 0xfe, 1);
    check(2199148, 4, 0xfe, 1);
    check(2162093, 5, 0xfe, 1);
    check(2199148, 2, -1, 0);   /* still busy */
    check(2199148, 6, -1, 0);   /* busy with stale data */
    check(2199148, 12, -1, 0);  /* sticky hardware fault */
    check(2199148, 0, -1, 0);   /* missing RX_VALID */
    puts("IP63 SPI byte PASS (late completion, wrap, real timeout and fault)");
    return 0;
}
