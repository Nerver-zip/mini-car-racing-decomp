/*
 * Differential oracle for the intro and ending decoder. Maps the pinned
 * AsphaltDuell.exe at its image base and calls the original routines
 * (constructor 0x405c30, setup 0x4061e0, decode 0x406190, convert 0x4061b0)
 * with RGB565 masks. Built and run by mcr_msd_oracle.py on x86 Linux only.
 * Usage: oracle EXE FRAMES(u32 length + bytes)... OUTPUT(320x168 RGB565 each)
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define THIS __attribute__((thiscall))
typedef void(THIS* construct_t)(void*);
typedef int(THIS* setup_t)(void*, void*, int, int, unsigned, unsigned, unsigned, int);
typedef void(THIS* decode_t)(void*, const void*);
typedef void(THIS* convert_t)(void*, void*, int);

static uint32_t u32(const unsigned char* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const unsigned char* p) { uint16_t v; memcpy(&v, p, 2); return v; }

int main(int argc, char** argv) {
    static unsigned char exe[4U << 20], object[0x400], frame[(1U << 16) + 64];
    static uint16_t pixels[320 * 168];
    if (argc != 4) return 1;
    FILE* file = fopen(argv[1], "rb");
    if (!file || fread(exe, 1, sizeof exe, file) == 0) return 1;
    fclose(file);

    const uint32_t pe = u32(exe + 0x3c);
    const int sections = u16(exe + pe + 6), optional = u16(exe + pe + 20);
    const uint32_t base = u32(exe + pe + 52), size = u32(exe + pe + 80);
    unsigned char* image = mmap((void*)(uintptr_t)base, size,
                                PROT_READ | PROT_WRITE | PROT_EXEC,
                                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (image != (void*)(uintptr_t)base) { perror("mmap"); return 1; }
    for (int i = 0; i < sections; ++i) {
        const unsigned char* s = exe + pe + 24 + optional + 40 * i;
        const uint32_t virtual_size = u32(s + 8), rva = u32(s + 12);
        const uint32_t raw_size = u32(s + 16), raw = u32(s + 20);
        memcpy(image + rva, exe + raw, raw_size < virtual_size ? raw_size : virtual_size);
    }

    void* work = calloc(1, 32U << 20);
    ((construct_t)0x405c30)(object);
    if (!work || !((setup_t)0x4061e0)(object, work, 320, 168, 0xf800, 0x07e0, 0x001f, 16))
        return 2;
    FILE* input = fopen(argv[2], "rb");
    FILE* output = fopen(argv[3], "wb");
    if (!input || !output) return 1;
    uint32_t length;
    while (fread(&length, 4, 1, input) == 1) {
        if (length > 1U << 16) return 3;
        memset(frame, 0, sizeof frame);
        if (fread(frame, 1, length, input) != length) return 3;
        ((decode_t)0x406190)(object, frame);
        ((convert_t)0x4061b0)(object, pixels, 320);
        if (fwrite(pixels, 2, 320 * 168, output) != 320 * 168) return 4;
    }
    return fclose(output) == 0 ? 0 : 4;
}
