// lr_dsy: per-frame DSY producer (src/core/desync.h) for ANY libretro core: the reference side of `deepeel desync`
// for GB (gambatte), NES (mesen/fceumm), PCE (beetle-pce) ...  Emits "wram" (RETRO_MEMORY_SYSTEM_RAM), "vram" (id 3)
// and "sram" (id 0) when the core exposes them.
// usage: lr_dsy CORE.so ROM masks.bin out.dsy [FRAMES]
//   masks: one byte per frame, bits 0 Up 1 Down 2 Left 3 Right 4 B 5 A 6 Select 7 Start (libretro joypad ids B0 Select2 Start3 U4 D5 L6 R7 A8)
#include "dsy4/writer.h"
#include "desync/libretro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t to_retro(uint8_t m) {
    static const int id[8] = { 4, 5, 6, 7, 0, 8, 2, 3 };
    uint16_t r = 0;
    for (int i = 0; i < 8; i++) if (m & (1u << i)) r |= (uint16_t)(1u << id[i]);
    return r;
}
int main(int c, char **v) {
    if (c < 5) { fprintf(stderr, "usage: lr_dsy CORE.so ROM masks.bin out.dsy [FRAMES]\n"); return 2; }
    char err[256] = "";
    DpLibretro *lr = dp_lr_open(v[1], err, sizeof err);
    if (!lr) { fprintf(stderr, "open: %s\n", err); return 1; }
    if (!dp_lr_load_rom(lr, v[2], err, sizeof err)) { fprintf(stderr, "rom: %s\n", err); return 1; }
    FILE *f = fopen(v[3], "rb"); if (!f) { fprintf(stderr, "lr_dsy: cannot open masks %s\n", v[3]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *masks = malloc((size_t)n + 1); if (fread(masks, 1, (size_t)n, f) != (size_t)n) return 1; fclose(f);
    // LR_MASK16=1: masks.bin holds 2 bytes per frame, little-endian, as raw libretro joypad bits (Saturn: 12 buttons);
    // LR_MASKS_P2=file: the second port, same layout.
    const int m16 = getenv("LR_MASK16") != NULL;
    uint8_t *p2 = NULL;
    long n2 = 0;
    if (getenv("LR_MASKS_P2")) {
        FILE *g = fopen(getenv("LR_MASKS_P2"), "rb"); if (!g) return 1;
        fseek(g, 0, SEEK_END); n2 = ftell(g); fseek(g, 0, SEEK_SET);
        p2 = malloc((size_t)n2 + 1); if (fread(p2, 1, (size_t)n2, g) != (size_t)n2) return 1; fclose(g);
    }
    if (m16) n /= 2;
    if (c > 5 && atol(v[5]) > 0) n = atol(v[5]) < n ? atol(v[5]) : n;
    if (p2 && m16 && n > n2 / 2) {
        fprintf(stderr, "lr_dsy: port 2 input is shorter than the capture\n");
        free(p2); free(masks); dp_lr_close(lr);
        return 1;
    }
    // LR_DUMP_ID=N LR_DUMP_FILE=f: skip the DSY output, run all frames and write libretro memory block N at the end
    // (Saturn oracle: id 5 = colour RAM).
    if (getenv("LR_DUMP_ID") && getenv("LR_DUMP_FILE")) {
        for (long fr = 0; fr < n; fr++) {
            if (m16) dp_lr_set_input(lr, 0, (uint16_t)(masks[fr * 2] | masks[fr * 2 + 1] << 8));
            else dp_lr_set_input(lr, 0, to_retro(masks[fr]));
            dp_lr_advance(lr, 1);
        }
        size_t size = 0;
        const uint8_t *memory = dp_lr_memory(lr, atoi(getenv("LR_DUMP_ID")), &size);
        FILE *d = memory && size ? fopen(getenv("LR_DUMP_FILE"), "wb") : NULL;
        if (d) { fwrite(memory, 1, size, d); fclose(d); }
        free(p2); free(masks); dp_lr_close(lr);
        return d ? 0 : 1;
    }
    DpDsyWriter out;
    int ok = dp_dsy_open_ex(&out, v[4], 0, dp_dsy_env_interval());
    if (!ok) fprintf(stderr, "lr_dsy: cannot open the DSY output %s\n", v[4]);
    // libretro ids: 2 system RAM, 3 video RAM, 0 save RAM; LR_SATURN=1 selects the patched Yabause map (tools/yabause_dsy.patch):
    // 2 = HWRAM, 3 = LWRAM, 4 = VDP2 VRAM
    const int sat = getenv("LR_SATURN") != NULL;
    const struct { int id; const char *name; } blk[15] = {
        { 2, "wram" }, { 3, sat ? "lram" : "vram" }, { sat ? 4 : 0, sat ? "vram" : "sram" }, { 8, "cdlog" }, { 9, "sound" },
        { 5, "cram" }, { 6, "vdp2reg" }, { 7, "vdp1" },
        { 15, "vdp1reg" }, { 10, "sh2" }, { 11, "sh2s" }, { 12, "scu" }, { 13, "smpc" }, { 14, "scsp" } };   // ids 5-7: colour RAM, VDP2 registers, VDP1 VRAM (Saturn only)   // id 8: Saturn CD block command ring (oracle patch)
    for (long fr = 0; ok && fr < n; fr++) {
        if (m16) {
            dp_lr_set_input(lr, 0, (uint16_t)(masks[fr * 2] | masks[fr * 2 + 1] << 8));
            if (p2) dp_lr_set_input(lr, 1, (uint16_t)(p2[fr * 2] | p2[fr * 2 + 1] << 8));
        } else dp_lr_set_input(lr, 0, to_retro(masks[fr]));
        dp_lr_advance(lr, 1);
        const char *names[16];
        const uint8_t *data[16];
        uint32_t lengths[16];
        unsigned count = 0;
        static uint8_t image[320 * 224 * 3];   // Saturn: the video output cropped to 320x224, RGB888 (libretro RGB565/XRGB8888 converted)
        if (sat) {
            int w, h, pitch, fmt; const uint8_t *fb = dp_lr_framebuffer(lr, &w, &h, &pitch, &fmt);
            memset(image, 0, sizeof image);
            for (int y = 0; fb && y < 224 && y < h; y++) for (int x = 0; x < 320 && x < w; x++) {
                unsigned r, g, b;
                if (fmt == 2) { const unsigned v = fb[y * pitch + x * 2] | fb[y * pitch + x * 2 + 1] << 8; r = (v >> 11 & 31) << 3; g = (v >> 5 & 63) << 2; b = (v & 31) << 3; }
                else { r = fb[y * pitch + x * 4 + 2]; g = fb[y * pitch + x * 4 + 1]; b = fb[y * pitch + x * 4]; }
                uint8_t *o = image + (y * 320 + x) * 3; o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b;
            }
        }
        for (int i = 0; i < (sat ? 14 : 3); i++) {
            size_t size;
            const uint8_t *memory = dp_lr_memory(lr, blk[i].id, &size);
            if (!memory || !size) continue;
            if (size > UINT32_MAX) { ok = 0; break; }
            names[count] = blk[i].name;
            data[count] = memory;
            lengths[count++] = (uint32_t)size;
        }
        if (sat) { names[count] = "image"; data[count] = image; lengths[count++] = sizeof image; }
        if (ok && !count) { fprintf(stderr, "lr_dsy: the core exposes no memory block at frame %ld\n", fr + 1); ok = 0; }
        if (ok) ok = dp_dsy_frame(&out, (uint32_t)(fr + 1), count, names, data, lengths);
        if (!ok) fprintf(stderr, "lr_dsy: capture stopped at frame %ld\n", fr + 1);
    }
    if (getenv("LR_DIMS")) { int w, h, pi, f; dp_lr_framebuffer(lr, &w, &h, &pi, &f); fprintf(stderr, "fb %dx%d pitch %d fmt %d\n", w, h, pi, f); }
    if (out.f) dp_dsy_close(&out);
    free(p2);
    free(masks);
    dp_lr_close(lr);
    return ok ? 0 : 1;
}
