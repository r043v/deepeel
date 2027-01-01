// The live window draws its primitives on the renderer (Vulkan when there is one): the same scene must give the
// pixels of the CPU canvas, which stays the reference; unchanged tiles are not sent again; the window survives
// what a desktop does to it.  Runs with no display (SDL offscreen or dummy video driver).
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/gui/livewin.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #x, SDL_GetError()); return 1; } } while (0)
enum { W = 640, H = 400, SW = 80, SH = 50 };
static uint32_t screen[SH * (SW + 7)];   // a picture with a pitch wider than its width

static void scene(DpCanvas *c) {
    dp_canvas_rect(c, 0, 0, W, H, 0xff101018);   // the background, drawn rather than assumed
    dp_canvas_rect(c, 10, 10, 100, 40, 0xff336699);
    dp_canvas_frame(c, 8, 8, 104, 44, 2, 0xffffd060);
    dp_canvas_rect(c, -5, H - 10, 30, 30, 0xff80e090);   // clipped by the edges
    dp_canvas_text(c, 20, 60, "Native: 59.7 fps ~{|}", 1, 0xffc8c8d0);
    dp_canvas_text(c, 20, 74, "GAME OVER", 3, 0xffd0b060);
    dp_canvas_tile(c, 200, 100, SW * 3, SH * 3, screen, SW, SH);          // whole zoom
    dp_canvas_tile_crop(c, 20, 100, SW, SH, screen, SW + 7, SW, SH);      // 1:1 with its own pitch
    dp_canvas_rect(c, 210, 110, 8, 8, 0xffff0000);                        // over the tile: order is kept
    dp_canvas_tile(c, 500, 100, 31, 19, screen, SW, SH);                  // reduced by more than two: a mean
}

static int compare(const char *what) {
    DpCanvas *cpu = dp_canvas_new(W, H, 0xff000000);
    static uint32_t got[W * H];
    CHECK(cpu);
    scene(cpu);
    DpCanvas *gpu = dp_livewin_canvas(W, H, 0xff000000, 0);
    CHECK(gpu && !gpu->px);   // no full-window picture is composed on the CPU
    scene(gpu);
    CHECK(dp_livewin_read(got, W, H));
    size_t bad = 0, first = 0;
    for (size_t i = 0; i < (size_t)W * H; i++) if ((got[i] ^ cpu->px[i]) & 0xffffffu) { if (!bad) first = i; bad++; }
    if (bad) { fprintf(stderr, "%s: %zu pixels differ, first at %zu,%zu: %06x for %06x\n", what, bad, first % W, first / W, got[first] & 0xffffffu, cpu->px[first] & 0xffffffu); return 1; }
    CHECK(dp_livewin_show(gpu, what) == DP_LIVEWIN_SHOWN);
    dp_canvas_free(gpu);
    dp_canvas_free(cpu);
    return 0;
}

// DP_BENCH=1: a campaign-like picture (1900x1000, 14 moving screens, captions, a map of squares), 300 times, composed
// on the renderer then on a CPU canvas.  Wall and processor time per picture; no figure is a pass condition.
static void busy(DpCanvas *c, int f) {
    static uint32_t pic[14][224 * 256];
    dp_canvas_rect(c, 0, 0, 1900, 1000, 0xff15151au);
    for (int t = 0; t < 14; t++) {
        for (int i = f % 7; i < 224 * 256; i += 7) pic[t][i] = 0xff000000u | (uint32_t)(i * (t + 1) + f);
        const int x = (t % 5) * 380, y = (t / 5) * 250;
        dp_canvas_tile(c, x, y, 376, 224, pic[t], 256, 224);
        for (int l = 0; l < 3; l++) dp_canvas_text(c, x + 2, y + 226 + l * 8, "random 12:345 | 59.7 fps x42 gain 0.31", 1, 0xff96c8ffu);
    }
    for (int j = 0; j < 60; j++) for (int i = 0; i < 300; i++) dp_canvas_rect(c, 4 + i * 6, 760 + j * 4, 5, 3, (i + j) % 5 ? 0xff2f6fd6u : 0xff26262eu);
}
static double seconds(clockid_t id) { struct timespec t; clock_gettime(id, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int bench(void) {
    static uint32_t got[1900 * 1000];
    for (int cpu = 0; cpu < 2; cpu++) {
        const double w0 = seconds(CLOCK_MONOTONIC), p0 = seconds(CLOCK_PROCESS_CPUTIME_ID);
        for (int f = 0; f < 300; f++) {
            DpCanvas *c = cpu ? dp_canvas_new(1900, 1000, 0xff15151au) : dp_livewin_canvas(1900, 1000, 0xff15151au, 0);
            CHECK(c);
            busy(c, f);
            if (f == 0 && !cpu) CHECK(dp_livewin_read(got, 1900, 1000));   // waits for the renderer to have drawn it all
            CHECK(dp_livewin_show(c, "bench") == DP_LIVEWIN_SHOWN);
            dp_canvas_free(c);
        }
        printf("%s: %.2f ms per picture, %.2f ms of processor\n", cpu ? "CPU canvas" : "renderer", (seconds(CLOCK_MONOTONIC) - w0) / 0.3,
               (seconds(CLOCK_PROCESS_CPUTIME_ID) - p0) / 0.3);
    }
    dp_livewin_close();
    return 0;
}

int main(void) {
    for (int y = 0; y < SH; y++) for (int x = 0; x < SW + 7; x++) screen[y * (SW + 7) + x] = 0xff000000u | (uint32_t)((x * 3) << 16 | (y * 5) << 8 | ((x ^ y) * 2));
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    {   // the fallback has nothing to compare: it is the CPU canvas itself
        DpCanvas *c = dp_livewin_canvas(W, H, 0xff000000, 0);
        CHECK(c);
        const int software = c->px != NULL;
        dp_canvas_free(c);
        if (software) { CHECK(!SDL_getenv("DP_TEST_VULKAN")); puts("no GPU renderer: the window shows the CPU canvas itself, nothing to compare"); return 0; }
    }
    if (SDL_getenv("DP_BENCH")) return bench();
    if (compare("first")) return 1;
    SDL_Window *window = NULL;
    for (Uint32 id = 1; id < 64 && !window; id++) window = SDL_GetWindowFromID(id);
    CHECK(window);
    SDL_RendererInfo info;
    CHECK(SDL_GetRendererInfo(SDL_GetRenderer(window), &info) == 0);
    fprintf(stderr, "renderer %s\n", info.name);
    if (SDL_getenv("DP_TEST_VULKAN")) CHECK(!strcmp(info.name, "vulkan"));
    const size_t sent = dp_livewin_uploads();
    CHECK(sent == 3);
    for (int i = 0; i < 20; i++) if (compare("steady")) return 1;
    CHECK(dp_livewin_uploads() == sent);          // nothing changed, nothing sent
    screen[3 * (SW + 7) + 4] = 0xff00ff00u;
    if (compare("one pixel")) return 1;
    CHECK(dp_livewin_uploads() >= sent + 2);      // the tiles that show that picture (the reduced one if its mean moved)
    const size_t before = dp_livewin_uploads();
    SDL_Event lost; SDL_zero(lost); lost.type = SDL_RENDER_DEVICE_RESET;   // the textures are gone: made and sent again
    SDL_PushEvent(&lost);
    if (compare("losing the device") || compare("after a lost device")) return 1;
    CHECK(dp_livewin_uploads() == before + 3);
    // what a desktop does to a window: resize (a stale swapchain), minimise, hide, then close while drawing
    for (int i = 0; i < 30; i++) {
        if (i % 6 == 0) SDL_SetWindowSize(window, 320 + i * 20, 240 + i * 10);
        if (i == 10) SDL_MinimizeWindow(window);
        if (i == 14) SDL_RestoreWindow(window);
        if (i == 18) SDL_HideWindow(window);
        if (i == 22) SDL_ShowWindow(window);
        DpCanvas *c = dp_livewin_canvas(W, H, 0xff000000, 0);
        CHECK(c);
        scene(c);
        CHECK(dp_livewin_show(c, "desktop") == DP_LIVEWIN_SHOWN);
        dp_canvas_free(c);
    }
    SDL_SetWindowSize(window, W, H);
    SDL_PumpEvents();
    if (compare("after the desktop")) return 1;
    DpCanvas *c = dp_livewin_canvas(W, H, 0xff000000, 0);
    CHECK(c);
    scene(c);
    dp_livewin_push_close();
    CHECK(dp_livewin_show(c, "closing") == DP_LIVEWIN_CLOSED);
    dp_canvas_free(c);
    puts("live window on the renderer: passed");
    return 0;
}
