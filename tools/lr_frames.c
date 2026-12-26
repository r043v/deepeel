// lr_frames: runs any libretro core headless and writes the frame buffer of chosen frames as PPM, plus the
// per-frame RAM domains' hashes.  Oracle side for rendering comparisons (Saturn: Yabause, Ymir core drivers).
// usage: lr_frames CORE.so CONTENT out_prefix FRAMES [every]   (run from the directory holding the BIOS the core wants)
#include "desync/libretro.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
    if (c < 5) { fprintf(stderr, "usage: lr_frames CORE.so CONTENT out_prefix FRAMES [every]\n"); return 2; }
    char err[256] = "";
    DpLibretro *lr = dp_lr_open(v[1], err, sizeof err);
    if (!lr) { fprintf(stderr, "open: %s\n", err); return 1; }
    if (!dp_lr_load_rom(lr, v[2], err, sizeof err)) { fprintf(stderr, "load: %s\n", err); return 1; }
    const long n = atol(v[4]), every = c > 5 ? atol(v[5]) : n;
    for (long f = 1; f <= n; f++) {
        dp_lr_advance(lr, 1);
        if (f % every && f != n) continue;
        if (getenv("LR_DUMP_RAM")) {   // LR_DUMP_RAM=prefix: HWRAM (id 2) and VDP2 VRAM (id 4) of the patched Yabause
            for (int id = 2; id <= 4; id += 2) {
                size_t sz; const uint8_t *m = dp_lr_memory(lr, id, &sz);
                char rn[512]; snprintf(rn, sizeof rn, "%s%06ld.%d.bin", getenv("LR_DUMP_RAM"), f, id);
                FILE *r = m ? fopen(rn, "wb") : NULL; if (r) { fwrite(m, 1, sz, r); fclose(r); }
            }
        }
        int w, h, pitch, fmt;
        const uint8_t *fb = dp_lr_framebuffer(lr, &w, &h, &pitch, &fmt);
        if (!fb) { printf("frame %ld: no video\n", f); continue; }
        uint32_t *px = malloc((size_t)w * h * 4);
        dp_lr_to_xrgb(fb, w, h, pitch, fmt, px);
        char name[512]; snprintf(name, sizeof name, "%s%06ld.ppm", v[3], f);
        FILE *o = fopen(name, "wb");
        fprintf(o, "P6\n%d %d\n255\n", w, h);
        for (int i = 0; i < w * h; i++) { const uint8_t rgb[3] = { px[i] >> 16, px[i] >> 8, px[i] }; fwrite(rgb, 1, 3, o); }
        fclose(o); free(px);
        printf("frame %ld: %dx%d -> %s\n", f, w, h, name);
    }
    dp_lr_close(lr);
    return 0;
}
