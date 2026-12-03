// Boots a Saturn disc through a real BIOS and prints PC and CD block activity every N steps (diagnostic).
#include "saturn.h"
#include "saturn_image.h"
#include "saturn_vdp.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s BIOS ISO STEPS [OUT.ppm]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    uint8_t *bios = malloc(0x80000); size_t n = fread(bios, 1, 0x80000, f); fclose(f);
    SaturnImage img; char err[256];
    if (!saturn_image_open(&img, argv[2], 0, 0, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    Saturn *s = calloc(1, sizeof *s);
    s->bios = bios; s->bios_size = n;
    saturn_boot(s, &img);
    const unsigned long total = strtoul(argv[3], 0, 0);
    for (unsigned long i = 0; i < total; i++) {
        if (!saturn_step(s)) { printf("stopped at step %lu pc=%08x\n", i, s->state.cpu.pc); break; }
        if (i % (total / 20 ? total / 20 : 1) == 0)
            printf("step %lu pc=%08x cd commands=%u unhandled=%u last=%02x\n", i, s->state.cpu.pc,
                   s->state.cdb.commands, s->state.cdb.unhandled, s->state.cdb.last_unhandled);
    }
    if (argc > 4) {   // optional picture of the final state (PPM)
        static uint32_t px[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H]; unsigned w, h;
        saturn_render(s, px, &w, &h);
        FILE *o = fopen(argv[4], "wb");
        if (o) { fprintf(o, "P6\n%u %u\n255\n", w, h); for (unsigned i = 0; i < w * h; i++) { fputc(px[i] >> 16, o); fputc(px[i] >> 8, o); fputc(px[i], o); } fclose(o); }
    }
    return 0;
}
