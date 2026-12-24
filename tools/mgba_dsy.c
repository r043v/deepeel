// mgba_dsy: Game Boy Advance reference producer.  Replays a pad file on the libmgba built for BizHawk (libmgba.dll.so, loaded at run
// time) and writes one DRP1 frame per emulated frame; `desync ingest OUT.drp OUT.dsy --aligned --platform gba` makes the capture.
//   usage: mgba_dsy LIBMGBA ROM BIOS PAD OUT.drp FIRST LAST [--skip-bios] [--save KIND] [--ppm DIR EVERY]
// Frames are numbered from 1, the count of completed ones.
// PAD: one little-endian u16 per frame (A B Select Start Right Left Up Down R L).  OUT.drp may be "-" (pictures only).
#include "dsy4/drp_out.h"
#include <dlfcn.h>
#include <stdlib.h>
typedef struct { int save, hardware; uint32_t idle_loop; uint8_t vba_bugs, detect_poke; } Overrides;
static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*n + 1); if (!b || fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
    fclose(f); return b;
}
static void on_input(void) {}
static void on_rumble(int on) { (void)on; }
static void picture(const char *dir, int frame, const uint32_t *px) {
    char p[1024]; snprintf(p, sizeof p, "%s/%06d.ppm", dir, frame);
    FILE *f = fopen(p, "wb"); if (!f) { perror(p); exit(2); }
    fputs("P6\n240 160\n255\n", f);
    for (int i = 0; i < 240 * 160; i++) { fputc((int)(px[i] >> 16 & 255), f); fputc((int)(px[i] >> 8 & 255), f); fputc((int)(px[i] & 255), f); }
    fclose(f);
}
int main(int argc, char **argv) {
    if (argc < 8) { fprintf(stderr, "usage: mgba_dsy LIBMGBA ROM BIOS PAD OUT.drp FIRST LAST [--skip-bios] [--save KIND] [--ppm DIR EVERY]\n"); return 2; }
    size_t rom_n, bios_n, pad_n; uint8_t *rom = slurp(argv[2], &rom_n), *bios = slurp(argv[3], &bios_n), *pad = slurp(argv[4], &pad_n);
    int first = atoi(argv[6]), last = atoi(argv[7]), skip = 0, every = 0; const char *dir = NULL;
    Overrides ov = { -1, 128 | 256 | 512 | 1024, 0xffffffffu, 0, 0 };   // save type, hardware and idle loops left to the library
    for (int i = 8; i < argc; i++) {
        if (!strcmp(argv[i], "--skip-bios")) skip = 1;
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) ov.save = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ppm") && i + 2 < argc) { dir = argv[++i]; every = atoi(argv[++i]); }
        else { fprintf(stderr, "mgba_dsy: unknown option %s\n", argv[i]); return 2; }
    }
    if (bios_n != 0x4000) { fprintf(stderr, "mgba_dsy: %s is not a 16 KiB BIOS\n", argv[3]); return 2; }
    dlopen("libm.so.6", RTLD_NOW | RTLD_GLOBAL);   // the library uses it without naming it
    void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL | RTLD_DEEPBIND);
    if (!h) { fprintf(stderr, "%s\n", dlerror()); return 2; }
#define SYM(type, name, args) type (*name) args = (type (*) args)dlsym(h, #name); if (!name) { fprintf(stderr, "mgba_dsy: %s not found\n", #name); return 2; }
    SYM(void *, BizCreate, (void *, void *, int, Overrides *, uint8_t))
    SYM(uint8_t, BizAdvance, (void *, uint16_t, uint32_t *, int *, short *, int64_t, int16_t, int16_t, int16_t, uint8_t, int *))
    SYM(void, BizGetMemoryAreas, (void *, void **))
    SYM(void, BizGetRegisters, (void *, uint32_t *))
    SYM(void, BizSetInputCallback, (void *, void (*)(void)))
    SYM(void, BizSetRumbleCallback, (void *, void (*)(int)))
    SYM(void, BizSetPalette, (void *, uint32_t *))
    void *g = BizCreate(bios, rom, (int)rom_n, &ov, (uint8_t)skip);
    if (!g) { fprintf(stderr, "mgba_dsy: the library refused the cartridge\n"); return 2; }
    BizSetInputCallback(g, on_input); BizSetRumbleCallback(g, on_rumble);
    static uint32_t color[65536];   // the host colour of each BGR555 value
    for (unsigned i = 0; i < 65536; i++) color[i] = 0xff000000u | (i & 31) * 255 / 31 << 16 | (i >> 5 & 31) * 255 / 31 << 8 | (i >> 10 & 31) * 255 / 31;
    BizSetPalette(g, color);
    FILE *out = strcmp(argv[5], "-") ? fopen(argv[5], "wb") : NULL;
    if (out) drp_head(out); else if (strcmp(argv[5], "-")) { perror(argv[5]); return 2; }
    static uint32_t px[240 * 160]; static short snd[16384]; long lagged = 0;
    for (int f = 0; f <= last; f++) {
        uint16_t keys = (size_t)f * 2 + 1 < pad_n ? (uint16_t)(pad[2 * f] | pad[2 * f + 1] << 8) : 0;
        int samples = 8192, cycles = 0;
        uint8_t lag = BizAdvance(g, keys, px, &samples, snd, 1262304000 + f / 60, 0, 0, 0, 155, &cycles);
        lagged += lag;
        if (dir && every > 0 && f % every == 0) picture(dir, f, px);
        if (!out || f < first) continue;
        void *a[9] = { 0 }; BizGetMemoryAreas(g, a);   // bios, ewram, iwram, io, palette, vram, oam, rom, save
        uint32_t r[18] = { 0 }; BizGetRegisters(g, r);
        uint32_t clock[2] = { (uint32_t)cycles, lag };
        const char *names[] = { "wram", "iwram", "vram", "palette", "oam", "io", "cpu_regs", "cpsr", "frame_info" };
        const void *data[] = { a[1], a[2], a[5], a[4], a[6], a[3], r, r + 16, clock };
        const uint32_t len[] = { 0x40000, 0x8000, 0x18000, 0x400, 0x400, 0x400, 64, 4, 8 };
        drp_frame(out, (uint32_t)f + 1, 9, names, data, len);
    }
    if (out && fclose(out)) { perror(argv[5]); return 2; }
    fprintf(stderr, "mgba_dsy: %d frames, %ld lagged\n", last + 1, lagged);
    return 0;
}
