/* Included by the driver and its mock-MMIO test. RX_VALID is sticky until
 * DATA is read. Only the transaction owner touches DATA or starts a byte. */
static unsigned late_ready;

int sd_transfer(uint8_t byte)
{
    unsigned status, start;
    SPI_TX(byte);
    start = sd_ticks();
    for (;;) {
        status = SPI_STATUS();
        if (!(status & 2))
            break;
        if (sd_ticks() - start >= HEXY_CPU_HZ / 100u) {
            /* IRIX may deschedule us between the busy sample and the
             * clock read. Never discard a completed response or token. */
            status = SPI_STATUS();
            if ((status & 14) == 4)
                ++late_ready;
            break;
        }
    }
    return (status & 14) == 4 ? (int)(SPI_RX() & 255) : -1;
}
