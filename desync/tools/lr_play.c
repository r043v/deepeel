// lr_play: shows any libretro core in an SDL window, optionally replaying a pad movie (2 bytes per frame, little-endian libretro
// joypad bits, as written by tools/saturn_bkm.py).  Reference side of a manual "watch" when the core has no front end.
// usage: lr_play CORE.so CONTENT [pads.p1 [pads.p2]]   (run from the directory holding the BIOS the core wants)
#include "desync/libretro.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
    if (c < 3) { fprintf(stderr, "usage: lr_play CORE.so CONTENT [pads.p1 [pads.p2]]\n"); return 2; }
    char err[256] = "";
    DpLibretro *lr = dp_lr_open(v[1], err, sizeof err);
    if (!lr) { fprintf(stderr, "open: %s\n", err); return 1; }
    if (!dp_lr_load_rom(lr, v[2], err, sizeof err)) { fprintf(stderr, "load: %s\n", err); return 1; }
    FILE *p[2] = { c > 3 ? fopen(v[3], "rb") : NULL, c > 4 ? fopen(v[4], "rb") : NULL };
    if (SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_Window *win = SDL_CreateWindow("lr_play", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    SDL_Renderer *r = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = NULL;
    int tw = 0, th = 0, run = 1;
    for (long f = 1; run; f++) {
        for (int k = 0; k < 2; k++) {
            uint8_t b[2];
            if (p[k] && fread(b, 1, 2, p[k]) == 2) dp_lr_set_input(lr, k, (uint16_t)(b[0] | b[1] << 8));
        }
        dp_lr_advance(lr, 1);
        int w, h, pitch, fmt;
        const uint8_t *fb = dp_lr_framebuffer(lr, &w, &h, &pitch, &fmt);
        if (fb) {
            uint32_t *px = malloc((size_t)w * h * 4);
            dp_lr_to_xrgb(fb, w, h, pitch, fmt, px);
            if (!tex || w != tw || h != th) { if (tex) SDL_DestroyTexture(tex); tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h); tw = w; th = h; }
            SDL_UpdateTexture(tex, NULL, px, w * 4);
            SDL_RenderSetLogicalSize(r, w, h);
            SDL_RenderClear(r); SDL_RenderCopy(r, tex, NULL, NULL); SDL_RenderPresent(r);
            free(px);
        }
        if (f % 600 == 0) fprintf(stderr, "frame %ld\n", f);
        SDL_Event e;
        while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) run = 0;
        SDL_Delay(14);
    }
    dp_lr_close(lr);
    return 0;
}
