/* Layout of the synthetic USB disk in 512-byte sectors. A gap at
 * either end permits an in-place migration to GPT with ReBSD gpt -m. */
#define TEST_USB_SECTORS (47 * 2048)
static const struct test_slice {
    const char *name;
    unsigned type, start, count;
} test_volumes[] = {
    {"fat32", 0x0c,  1*2048, 36*2048},
    {"efs",   0x07, 37*2048,  1*2048},
    {"swap",  0x82, 38*2048,  4*2048},
    {"fat16", 0x06, 42*2048,  4*2048}
};
