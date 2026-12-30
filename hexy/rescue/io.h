/* Private o32 ABI. These commands exist only in the RAM rescue kernel. */
#define RES_PROBE 0x485850
#define RES_CHECK 0x485851
#define RES_APPLY 0x485852
#define RES_BYTES 16384u
#define RES_SECTORS (RES_BYTES / 512u)
struct rescue_range {
    unsigned part, start, sectors, offset, changed;
    unsigned read_us, write_us, verify_us;
    const unsigned char *payload;
};
struct rescue_request {
    struct rescue_range range;
    unsigned char data[RES_BYTES];
};
