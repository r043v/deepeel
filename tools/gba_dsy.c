// gba_dsy: the m0boy Game Boy Advance machine as a DSY4 producer, on the same pad file as desync's tools/mgba_dsy.c.
//   usage: gba_dsy ROM BIOS|- PAD OUT.dsy FIRST LAST
// Frames are numbered from 1, the count of completed ones (aligned capture).
// PAD: one little-endian u16 per frame (A B Select Start Right Left Up Down R L); the domains have the reference's names and sizes.
#include "gba_core.h"
#include "dsy4/writer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*n + 1); if (!b || fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
    fclose(f); return b;
}
int main(int argc, char **argv) {
    if (argc != 7) { fprintf(stderr, "usage: gba_dsy ROM BIOS|- PAD OUT.dsy FIRST LAST\n"); return 2; }
    size_t rom_n, bios_n = 0, pad_n; uint8_t *rom = slurp(argv[1], &rom_n), *bios = strcmp(argv[2], "-") ? slurp(argv[2], &bios_n) : NULL, *pad = slurp(argv[3], &pad_n);
    GbaBus *g = malloc(sizeof *g);
    if (!g || !gba_init(g, bios, bios_n, rom, rom_n)) { fprintf(stderr, "gba_dsy: cartridge or BIOS refused\n"); return 2; }
    DpDsyWriter w = { 0 }; if (!dp_dsy_open_capture(&w, argv[4], 1)) { perror(argv[4]); return 2; }
    int first = atoi(argv[5]), last = atoi(argv[6]); uint32_t before = g->now;
    for (int f = 0; f <= last; f++) {
        gba_keys(g, (size_t)f * 2 + 1 < pad_n ? (pad[2 * f] | pad[2 * f + 1] << 8) & 1023u : 0);
        gba_run_frame(g); g->audio.count = 0;
        uint32_t info[2] = { g->now - before, 0 }; before = g->now;
        if (f < first) continue;
        const char *names[] = { "wram", "iwram", "vram", "palette", "oam", "cpu_regs", "cpsr", "frame_info" };
        const uint8_t *data[] = { g->ewram, g->iwram, g->vram, g->palette, g->oam, (uint8_t *)g->cpu.r, (uint8_t *)&g->cpu.cpsr, (uint8_t *)info };
        const uint32_t len[] = { 0x40000, 0x8000, 0x18000, 0x400, 0x400, 64, 4, 8 };
        if (!dp_dsy_frame(&w, (uint32_t)f + 1, 8, names, data, len)) { fprintf(stderr, "gba_dsy: write failed at frame %d\n", f); return 2; }
    }
    dp_dsy_close(&w); return 0;
}
