/* Create the fixture with N64cart's own ROMFS writer, entirely in memory. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "romfs.h"
#include "cart.h"

#ifndef FLASH_MIB
#define FLASH_MIB 8
#endif
#ifndef FW
#define FW 0x12345
#endif
#define ALIGN_FW ((FW + 32767u) & ~32767u)
#define S ROMFS_FLASH_SECTOR
static unsigned char bytes[FLASH_MIB << 20], list[2*S], image[1024*S + 512], result[sizeof(image)];
static uint16_t links[sizeof(bytes) / S];
static uint32_t list_size;
static int io_error;
static unsigned writes, reads;

bool romfs_flash_sector_erase(uint32_t a)
{
    assert(a <= sizeof(bytes) - S);
    memset(bytes + a, 255, S);
    writes++;
    return true;
}
bool romfs_flash_sector_write(uint32_t a, uint8_t *buf)
{
    assert(a <= sizeof(bytes) - S);
    memcpy(bytes + a, buf, S);
    writes++;
    return true;
}
bool romfs_flash_sector_read(uint32_t a, uint8_t *buf, uint32_t n)
{
    assert(a <= sizeof(bytes) && n <= sizeof(bytes) - a);
    memcpy(buf, bytes + a, n);
    return true;
}
unsigned ip64_flash_info(unsigned *fw) { *fw = FW; return sizeof(bytes); }
int ip64_flash_read(unsigned a, unsigned char *buf, unsigned n)
{
    ++reads;
    return !io_error && romfs_flash_sector_read(a, buf, n);
}
/* Feed the same fragmented layout to the QEMU kernel with a real EFS. */
static void pack(const char *path, const char *output, const char *second)
{
    unsigned char buf[S], a[S], b[S];
    romfs_file root, gap;
    FILE *in = fopen(path, "rb");
    assert(in);
    assert(!romfs_create_file("irix.efs", &root, 0, ROMFS_TYPE_MISC, a));
    assert(!romfs_create_file("gap", &gap, 0, ROMFS_TYPE_MISC, b));
    assert(fread(buf, 1, S, in) == S);
    assert(romfs_write_file(buf, S, &root) == S);
    assert(romfs_write_file(buf, S, &gap) == S);
    assert(!romfs_close_file(&gap));
    size_t n;
    while ((n = fread(buf, 1, S, in)))
        assert(romfs_write_file(buf, n, &root) == n);
    assert(!ferror(in));
    assert(!romfs_close_file(&root) && !romfs_sync());
    assert(ip64_root_probe() && ip64_root_bytes == (unsigned)ftell(in));
    assert(!fclose(in));
    if (second) {
        in = fopen(second,"rb");
        assert(in && !romfs_create_path("/dev/sdk.efs",&root,0,ROMFS_TYPE_MISC,a,true));
        while ((n = fread(buf,1,S,in)))
            assert(romfs_write_file(buf,n,&root) == n);
        assert(!ferror(in) && !romfs_close_file(&root) && !romfs_sync());
        assert(ip64_root_probe_path("romfs://dev/sdk.efs") &&
               ip64_root_bytes == (unsigned)ftell(in));
        assert(!fclose(in));
    }
    FILE *out = fopen(output, "wb");
    assert(out && fwrite(bytes, 1, sizeof(bytes), out) == sizeof(bytes));
    assert(!fclose(out));
}

/* Read a saved emulator cartridge with the kernel's own fragmented reader. */
static void extract(const char *flash, const char *path)
{
    FILE *in = fopen(flash, "rb");
    unsigned char buf[S];
    assert(in && fread(bytes,1,sizeof(bytes),in) == sizeof(bytes));
    assert(fgetc(in) == EOF && !ferror(in) && !fclose(in));
    assert(ip64_root_probe_path(path));
    for (unsigned i = 0; i < ip64_root_bytes; i += S) {
        unsigned n = ip64_root_bytes-i < S ? ip64_root_bytes-i : S;
        assert(ip64_root_read(i,buf,n) && fwrite(buf,1,n,stdout) == n);
    }
}

static void check_image(unsigned size, int fixture)
{
    romfs_file root, other;
    unsigned char tmp[S], tmp2[S];
    assert(romfs_format());
    assert(!ip64_root_probe());
    for (unsigned i = 0; i < size; i++) image[i] = i * 17 + (i / S);
    memset(image + 512, 0, 32);
    image[514] = 2;
    image[541] = 7;
    image[542] = 0x29;
    image[543] = 0x5a;
    assert(!romfs_create_file("irix.efs", &root, 0, ROMFS_TYPE_MISC, tmp));
    assert(!romfs_create_file("gap", &other, 0, ROMFS_TYPE_MISC, tmp2));
    assert(romfs_write_file(image, S, &root) == S);
    assert(romfs_write_file(image, S, &other) == S);
    assert(!romfs_close_file(&other));
    assert(romfs_write_file(image + S, size-S, &root) == size-S);
    assert(!romfs_close_file(&root));
    assert(!romfs_sync());
    assert(!romfs_open_file("irix.efs", &root, NULL));
    unsigned start = root.entry.start;
    assert(!romfs_close_file(&root));
    assert(links[start] != start + 1);
    if (fixture) {
        assert(!romfs_create_path("/dev/sdk.efs",&root,0,ROMFS_TYPE_MISC,tmp,true));
        image[514] = 0;
        image[515] = 2*S/512;
        assert(romfs_write_file(image,2*S,&root) == 2*S);
        assert(!romfs_close_file(&root) && !romfs_sync());
        assert(fwrite(bytes,1,sizeof(bytes),stdout) == sizeof(bytes));
        return;
    }
    writes = 0;
    assert(ip64_root_probe() && ip64_root_bytes == size);
    reads = 0;
    assert(ip64_root_read(0, result, size) && !memcmp(result, image, size));
    /* A full index needs exactly one data read per sector, even across gaps. */
    if (size <= 1024*S) assert(reads == (size+S-1)/S);
    else assert(reads > (size+S-1)/S);
    assert(ip64_root_read(size-512, result, 512) && !memcmp(result, image+size-512, 512));
    assert(ip64_root_read(64*S-17, result, S+17) && !memcmp(result, image+64*S-17, S+17));
    assert(ip64_root_read(64*S+9, result, 4000) && !memcmp(result, image+64*S+9, 4000));
    assert(!ip64_root_read(size-1, result, 2));
    assert(!ip64_root_read(~0u, result, 1));
    io_error = 1;
    assert(!ip64_root_read(0, result, 512));
    io_error = 0;
    bytes[start*S + 543] = 0;
    assert(!ip64_root_probe() && !ip64_root_bytes);
    bytes[start*S + 543] = 0x59;
    assert(ip64_root_probe());
    bytes[ALIGN_FW + list_size + start*2] = start;
    bytes[ALIGN_FW + list_size + start*2 + 1] = start >> 8;
    assert(!ip64_root_probe() && !ip64_root_bytes && !writes);
}

int main(int argc, char **argv)
{
    uint32_t map_size;
    romfs_get_buffers_sizes(sizeof(bytes), &map_size, &list_size);
    assert(map_size <= sizeof(links) && list_size <= sizeof(list));
    memset(bytes, 255, sizeof(bytes));
    assert(romfs_start(FW, sizeof(bytes), links, list));
    if (argc == 4 && !strcmp(argv[1],"--extract")) {
        extract(argv[2],argv[3]);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--fixture")) {
        check_image(1024*S+512,1);
        return 0;
    }
    if (argc == 3 || argc == 4) {
        assert(romfs_format());
        if (argc == 3 && !strcmp(argv[1],"--empty")) {
            FILE *out = fopen(argv[2], "wb");
            assert(out && fwrite(bytes, 1, sizeof(bytes), out) == sizeof(bytes));
            assert(!fclose(out));
            return 0;
        }
        pack(argv[1], argv[2], argc == 4 ? argv[3] : NULL);
        return 0;
    }
    assert(argc == 1);
    check_image(65*S + 512,0);
    check_image(1024*S,0);
    check_image(1024*S + 512,0);
    puts("PASS N64cart ROMFS, full and sparse indexes, fragmented EFS, bounds, corruption and I/O errors");
}
