#include "font5x7.h"
#include "livewin.h"
#include "../explore/camp_trace.h"
#include "logpanel.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef DP_HAS_GUI
#include "sdl_window.h"
#include <unistd.h>
#ifndef _WIN32
static char decor_dir[64];
// a private plugin directory holding only libdecor-cairo (LIBDECOR_PLUGIN_DIR); 1 when it is in place
static int cairo_decor_only(void) {
    if (getenv("LIBDECOR_PLUGIN_DIR")) return 1;   // the user's choice
    static const char *const cand[] = { "/usr/lib/libdecor/plugins-1/libdecor-cairo.so", "/usr/lib64/libdecor/plugins-1/libdecor-cairo.so",
        "/usr/lib/x86_64-linux-gnu/libdecor/plugins-1/libdecor-cairo.so", "/usr/lib/aarch64-linux-gnu/libdecor/plugins-1/libdecor-cairo.so" };
    for (size_t i = 0; i < sizeof cand / sizeof *cand; i++) {
        if (access(cand[i], R_OK)) continue;
        snprintf(decor_dir, sizeof decor_dir, "/dev/shm/deepeel-decor-XXXXXX");
        if (!mkdtemp(decor_dir)) return 0;
        char link[128]; snprintf(link, sizeof link, "%s/libdecor-cairo.so", decor_dir);
        if (symlink(cand[i], link)) { rmdir(decor_dir); decor_dir[0] = 0; return 0; }
        setenv("LIBDECOR_PLUGIN_DIR", decor_dir, 1);
        return 1;
    }
    return 0;
}
#endif
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *tex; static int tw, th, dead, inited, sized, ask_w, ask_h; static Uint32 ask_t;   // sized: the size is the user's
static int video(void) {   // SDL started on first use; 0: no window to be had
    if (dead) return 0;
    if (inited) return 1;
    inited = 1;
#ifdef _WIN32
    SDL_SetMainReady();
#else
    const char *d = getenv("DISPLAY"), *w = getenv("WAYLAND_DISPLAY");
    if ((!d || !*d) && (!w || !*w) && !getenv("SDL_VIDEODRIVER")) { dead = 1; return 0; }
    // same minimal decoration as the --watch window: libdecor with its cairo plugin only. Its GTK plugin (picked when SDL runs
    // on the main thread) pulls libglycin, which segfaults. Without that plugin: X11, where the window manager draws the frame.
    if (w && *w && !cairo_decor_only()) { if (d && *d) SDL_SetHint(SDL_HINT_VIDEODRIVER, "x11"); SDL_SetHint(SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR, "0"); }
#endif
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");   // the supervisor owns SIGINT/SIGTERM
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0 && (SDL_SetHint(SDL_HINT_VIDEODRIVER, ""), SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)) { fprintf(stderr, "deepeel: live window unavailable: %s\n", SDL_GetError()); dead = 1; return 0; }
    return 1;
}
int dp_livewin_area(int *w, int *h) {
    enum { W = 1900, H = 1000, BARS = 90 };   // without a display; BARS: the desktop's top bar and the window's title bar
    *w = W; *h = H;
    if (!video()) return 0;
    if (win) {
        int cw, ch; SDL_GetWindowSize(win, &cw, &ch);
        // the window manager may clamp what was asked (decorations, panels): a size differing from the request is the user's only once the
        // request has settled; otherwise the layout would grow to the request, shrink to the clamp and flash
        if ((SDL_GetTicks() - ask_t > 1500 && (cw != ask_w || ch != ask_h)) || (SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED)) sized = 1;
        if (sized) {   // the user's size is adopted once it has stopped changing (a drag does not relayout at every step)
            static int rw, rh, aw, ah; static Uint32 rt;
            if (cw != rw || ch != rh) { rw = cw; rh = ch; rt = SDL_GetTicks(); }
            if (!aw || SDL_GetTicks() - rt >= 250) { aw = rw; ah = rh; }
            *w = aw; *h = ah; return 1;
        }
    }
    SDL_Rect r;
    // the window is asked once for the room the desktop has and the layout always fills it: the window never follows the content (tile count),
    // which made it grow and shrink as the layout changed
    if (!SDL_GetDisplayUsableBounds(win ? SDL_GetWindowDisplayIndex(win) : 0, &r) && r.w > 320 && r.h > 320) { *w = r.w - 20; *h = r.h - BARS; return 1; }
    return 0;
}

// --- the hands-on player ---------------------------------------------------------------------------------------------
static int pclick, pbtn, mclick, mx, my, pshown;
static int over, ox, oy, mstep, mpage;
static SDL_GameController *pctl;
static Uint8 held[SDL_NUM_SCANCODES];
static int play_event(const SDL_Event *e) {
    if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        memset(held, 0, sizeof held);
    if (e->type == SDL_KEYDOWN || e->type == SDL_KEYUP) {
        unsigned code = e->key.keysym.scancode;
        if (code && code < SDL_NUM_SCANCODES) {
            if (e->type == SDL_KEYDOWN && held[code]) return 1;
            held[code] = e->type == SDL_KEYDOWN;
        }
        if (e->type == SDL_KEYUP) return 1;
        switch (e->key.keysym.sym) {
        case SDLK_ESCAPE: pshown = 0; break;
        case SDLK_PAGEUP: pclick = e->key.keysym.mod & KMOD_SHIFT ? -2 : -1; break;   // Shift: every branch of a frame
        case SDLK_PAGEDOWN: pclick = e->key.keysym.mod & KMOD_SHIFT ? 2 : 1; break;
        case SDLK_F5: pbtn = 2; break;
        case SDLK_F9: pbtn = 1; break;
        case SDLK_m: pbtn = 3; break;
        case SDLK_p: pbtn = 4; break;
        case SDLK_n: pbtn = 5; break;
        case SDLK_HOME: pbtn = 6; break;
        case SDLK_r: pbtn = 7; break;
        default: break;
        }
        return 1;
    }
    if (e->type != SDL_MOUSEBUTTONDOWN) return 0;
    int x = e->button.x, y = e->button.y, top = th - DP_PLAYWIN_FOOT;
    if (e->button.button != SDL_BUTTON_LEFT || x < 0 || y < 0 || x >= tw || y >= th) return 1;
    if (y >= top && y < top + DP_PLAYWIN_BTN_H + 2 && x >= tw - 3 * DP_PLAYWIN_BTN_W)
        pbtn = 1 + (x - (tw - 3 * DP_PLAYWIN_BTN_W)) / DP_PLAYWIN_BTN_W;
    else if (y < top) pclick = (x < DP_PLAYWIN_ARROW_W ? -1 : x >= tw - DP_PLAYWIN_ARROW_W ? 1 : 0) * (SDL_GetModState() & KMOD_SHIFT ? 2 : 1);
    return 1;
}
// The log panel's keys: F8 shows or hides it; while shown, the wheel scrolls, and so do the arrows, PageUp/Down,
// Home and End when no player owns the keyboard.
static int log_event(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F8) { if (!e->key.repeat) dp_log_toggle(); return 1; }
    if (!dp_log_visible()) return 0;
    if (e->type == SDL_MOUSEWHEEL) { if (e->wheel.y) dp_log_scroll(e->wheel.y > 0 ? 3 : -3); return 1; }
    if (pshown || e->type != SDL_KEYDOWN) return 0;
    switch (e->key.keysym.sym) {
    case SDLK_UP: dp_log_scroll(1); return 1;
    case SDLK_DOWN: dp_log_scroll(-1); return 1;
    case SDLK_PAGEUP: dp_log_scroll(10); return 1;
    case SDLK_PAGEDOWN: dp_log_scroll(-10); return 1;
    case SDLK_HOME: dp_log_scroll(DP_LOG_CAPACITY); return 1;
    case SDLK_END: dp_log_follow(); return 1;
    default: return 0;
    }
}
int dp_playwin_show(const DpCanvas *c, const char *title) {
    pshown = 1;
    return dp_livewin_show(c, title) == DP_LIVEWIN_SHOWN;
}
int dp_playwin_open(void) { return win && pshown; }
int dp_livewin_click(int *x, int *y) { if (!mclick) return 0; mclick = 0; *x = mx; *y = my; return 1; }
int dp_livewin_hover(int *x, int *y) { if (!win || !over) return 0; *x = ox; *y = oy; return 1; }
int dp_playwin_arrow(void) { int a = pclick; pclick = 0; return a; }
int dp_livewin_step(void) { int s = mstep; mstep = 0; return s; }
int dp_livewin_page(void) { int s = mpage; mpage = 0; return s; }
void dp_livewin_point(int x, int y) { ox = x; oy = y; over = 1; }
int dp_playwin_button(void) { int b = pbtn; pbtn = 0; return b; }
// The machine's sound, played by the child that runs it: a queue on the default device; what is too far ahead is dropped (latency).
void dp_play_audio(const int16_t *st, unsigned frames, int mute) {
    static SDL_AudioDeviceID dev; static int tried;
    if (!tried) {
        tried = 1;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
            SDL_AudioSpec want = { 0 }; want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
            dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
            if (dev) SDL_PauseAudioDevice(dev, 0);
        }
    }
    if (!dev || !frames) return;
    if (mute) { SDL_ClearQueuedAudio(dev); return; }
    if (SDL_GetQueuedAudioSize(dev) > 44100u / 5 * 4) SDL_ClearQueuedAudio(dev);
    SDL_QueueAudio(dev, st, frames * 4u);
}
uint32_t dp_playwin_pad(void) {
    if (!pshown || !win || SDL_GetKeyboardFocus() != win) return 0;
    uint32_t m = 0;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    {
        m |= (k[SDL_SCANCODE_UP] ? 1u : 0) | (k[SDL_SCANCODE_DOWN] ? 2u : 0) | (k[SDL_SCANCODE_LEFT] ? 4u : 0) | (k[SDL_SCANCODE_RIGHT] ? 8u : 0);
        m |= (k[SDL_SCANCODE_Z] ? 16u : 0) | (k[SDL_SCANCODE_X] ? 32u : 0) | (k[SDL_SCANCODE_RETURN] ? 64u : 0) | (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE] ? 128u : 0);
        m |= (k[SDL_SCANCODE_C] ? 1u << 8 : 0) | (k[SDL_SCANCODE_A] ? 1u << 9 : 0) | (k[SDL_SCANCODE_S] ? 1u << 10 : 0) | (k[SDL_SCANCODE_D] ? 1u << 11 : 0) | (k[SDL_SCANCODE_V] ? 1u << 12 : 0);
    }
    if (pctl && !SDL_GameControllerGetAttached(pctl)) { SDL_GameControllerClose(pctl); pctl = NULL; }
    if (!pctl) for (int i = 0; i < SDL_NumJoysticks() && !pctl; i++) if (SDL_IsGameController(i)) pctl = SDL_GameControllerOpen(i);
    if (pctl) {   // any USB pad the system knows: the d-pad or the left stick, south/east/west/north buttons, shoulders, start/back
        #define B(b) SDL_GameControllerGetButton(pctl, SDL_CONTROLLER_BUTTON_##b)
        const int ax = SDL_GameControllerGetAxis(pctl, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(pctl, SDL_CONTROLLER_AXIS_LEFTY);
        m |= (B(DPAD_UP) || ay < -16000 ? 1u : 0) | (B(DPAD_DOWN) || ay > 16000 ? 2u : 0) | (B(DPAD_LEFT) || ax < -16000 ? 4u : 0) | (B(DPAD_RIGHT) || ax > 16000 ? 8u : 0);
        m |= (B(A) ? 16u : 0) | (B(B) ? 32u : 0) | (B(START) ? 64u : 0) | (B(BACK) ? 128u : 0) | (B(RIGHTSHOULDER) ? 1u << 8 : 0) | (B(X) ? 1u << 9 : 0) | (B(Y) ? 1u << 10 : 0) | (B(LEFTSHOULDER) ? 1u << 11 : 0);
        #undef B
    }
    {   // DEEPEEL_PADLOG=1: where the keyboard is and what the player sends, on every change
        static int on = -1; static uint32_t last = ~0u; static SDL_Window *lastf; static int said;
        if (on < 0) on = getenv("DEEPEEL_PADLOG") != NULL;
        SDL_Window *f = SDL_GetKeyboardFocus();
        if (on && (m != last || f != lastf || !said)) {
            fprintf(stderr, "playpad: focus=%s pad=%04x controller=%s\n", !f ? "none" : "deepeel", (unsigned)m, pctl ? SDL_GameControllerName(pctl) : "none");
            last = m; lastf = f; said = 1;
        }
    }
    return m;
}
void dp_playwin_close(void) {
    if (pctl) SDL_GameControllerClose(pctl);
    pctl = NULL;
    memset(held, 0, sizeof held);
    pshown = pclick = pbtn = mclick = 0;
}
static void renew_renderer(void);
static int prepare(const DpCanvas *c, const char *title) {
    if (!video()) return 0;
    SDL_Event reset;   // seen before anything is drawn: the old textures must not be touched again
    if (ren && SDL_PeepEvents(&reset, 1, SDL_GETEVENT, SDL_RENDER_DEVICE_RESET, SDL_RENDER_DEVICE_RESET) > 0) renew_renderer();
    if (dead) return 0;
    if (!win || tw != c->w || th != c->h) {   // a new layout resizes the same window: only the texture is made again
        if (tex) { SDL_DestroyTexture(tex); tex = NULL; }
        if (!win) {
            SDL_Rect ub; int ww = c->w, wh = c->h;   // never ask for more than the display can hold
            if (!SDL_GetDisplayUsableBounds(0, &ub) && ub.w > 320 && ub.h > 320) { if (ww > ub.w) ww = ub.w; if (wh > ub.h) wh = ub.h; }
            ask_w = ww; ask_h = wh; ask_t = SDL_GetTicks();
            win = dp_sdl_window(title ? title : "deepeel", ww, wh, &ren, 0);
        } else {
            int cw, ch; SDL_GetWindowSize(win, &cw, &ch);
            if ((cw != c->w || ch != c->h) && !sized && !pshown) {   // a size the user chose is not overridden
                SDL_Rect ub; int ww = c->w, wh = c->h;
                if (!SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &ub) && ub.w > 320 && ub.h > 320) { if (ww > ub.w) ww = ub.w; if (wh > ub.h) wh = ub.h; }
                if (ww != ask_w || wh != ask_h) { SDL_SetWindowSize(win, ww, wh); ask_w = ww; ask_h = wh; ask_t = SDL_GetTicks(); }   // asked once per new request: a window manager clamping it is not asked again every frame
            }
        }
        if (!ren) { dead = 1; return 0; }
        SDL_RenderSetLogicalSize(ren, c->w, c->h);
        tw = c->w; th = c->h;
    }
    return 1;
}

// Rectangles and glyphs are one stream of coloured quads over one texture (the font, and a white cell for the plain
// rectangles), so a map of thousands of squares and its captions are a handful of draw calls.  A tile ends a run.
static double upload_ms;
static size_t uploads;   // tile pictures sent since the start
size_t dp_livewin_uploads(void) { return uploads; }
static size_t upload_count, upload_bytes;
enum { GLYPHS = 95, ATLAS_W = GLYPHS * 6 + 4, ATLAS_H = 8, QUADS = 4096 };
static SDL_Texture *atlas;
static SDL_Vertex vertices[QUADS * 4];
static int indices[QUADS * 6];
static int quads;
static int make_atlas(void) {
    static uint32_t px[ATLAS_H][ATLAS_W];
    memset(px, 0, sizeof px);
    for (int g = 0; g < GLYPHS; g++) for (int cx = 0; cx < 5; cx++) for (int cy = 0; cy < 7; cy++)
        if (dp_font5x7[g][cx] & (1 << cy)) px[cy][g * 6 + cx] = 0xffffffffu;
    for (int y = 0; y < 3; y++) for (int x = GLYPHS * 6; x < ATLAS_W; x++) px[y][x] = 0xffffffffu;
    atlas = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, ATLAS_W, ATLAS_H);
    if (!atlas) return 0;
    SDL_UpdateTexture(atlas, NULL, px, sizeof px[0]);
    SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(atlas, SDL_ScaleModeNearest);
    for (int q = 0; q < QUADS; q++) {
        static const int corner[6] = { 0, 1, 2, 2, 1, 3 };
        for (int k = 0; k < 6; k++) indices[q * 6 + k] = q * 4 + corner[k];
    }
    return 1;
}
static void drop_textures(void);
static void forget_textures(int destroy);
static void flush_quads(void) {
    if (quads) SDL_RenderGeometry(ren, atlas, vertices, quads * 4, indices, quads * 6);
    quads = 0;
}
static void quad(int x, int y, int w, int h, float u0, float v0, float u1, float v1, uint32_t color) {
    if (!atlas && !make_atlas()) return;
    if (quads == QUADS) flush_quads();
    SDL_Vertex *v = &vertices[quads++ * 4];
    const SDL_Color c = { (Uint8)(color >> 16), (Uint8)(color >> 8), (Uint8)color, 255 };
    for (int k = 0; k < 4; k++) {
        v[k].position.x = (float)(x + (k & 1 ? w : 0));
        v[k].position.y = (float)(y + (k & 2 ? h : 0));
        v[k].color = c;
        v[k].tex_coord.x = k & 1 ? u1 : u0;
        v[k].tex_coord.y = k & 2 ? v1 : v0;
    }
}
static void live_rect(int x, int y, int w, int h, uint32_t color) {
    const float u = (GLYPHS * 6 + 2) / (float)ATLAS_W, v = 1.5f / ATLAS_H;   // the middle of the white cell
    if (w > 0 && h > 0) quad(x, y, w, h, u, v, u, v, color);
}
static void live_text(int x, int y, const char *s, int scale, uint32_t color) {
    for (; *s; s++, x += 6 * scale) {
        unsigned ch = (unsigned char)*s; if (ch < 0x20 || ch > 0x7E) ch = '?';
        if (ch == ' ') continue;
        const float u = (ch - 0x20) * 6;
        quad(x, y, 5 * scale, 7 * scale, u / ATLAS_W, 0.f, (u + 5) / ATLAS_W, 7.f / ATLAS_H, color);
    }
}
// A tile keeps its texture and a copy of what it holds: an unchanged picture is not sent again.
typedef struct { SDL_Texture *texture; int w, h; uint32_t *held; } Image;
static Image *images;
static size_t used, capacity;
static void live_tile(int x, int y, int w, int h, const uint32_t *pixels, int stride, int sw, int sh) {
    flush_quads();
    // A reduced picture is averaged here, exactly as on the CPU canvas (a filter of the GPU only looks at four pixels),
    // and only what is shown is sent.
    static uint32_t *small; static size_t small_cap;
    if (w < sw || h < sh) {
        if ((size_t)w * h > small_cap) {
            uint32_t *more = realloc(small, (size_t)w * h * 4);
            if (!more) return;
            small = more; small_cap = (size_t)w * h;
        }
        dp_canvas_reduce(small, w, h, pixels, stride, sw, sh);
        pixels = small; stride = sw = w; sh = h;
    }
    if (used == capacity) {
        size_t next = capacity ? capacity * 2 : 8;
        Image *more = realloc(images, next * sizeof *more);
        if (!more) return;
        memset(more + capacity, 0, (next - capacity) * sizeof *more);
        images = more; capacity = next;
    }
    Image *im = &images[used++];
    int fresh = 0;
    if (!im->texture || im->w != sw || im->h != sh) {
        if (im->texture) SDL_DestroyTexture(im->texture);
        free(im->held);
        im->held = malloc((size_t)sw * sh * 4);
        fresh = 1;
        im->texture = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, sw, sh);
        if (!im->texture) return;
        SDL_SetTextureScaleMode(im->texture, SDL_ScaleModeNearest);
        im->w = sw; im->h = sh;
    }
    SDL_Rect dst = {x, y, w, h};
    const double t0 = dp_trace_ms();
    int same = !fresh && im->held != NULL;
    for (int j = 0; same && j < sh; j++) same = !memcmp(im->held + (size_t)j * sw, pixels + (size_t)j * stride, (size_t)sw * 4);
    if (!same) {
        SDL_UpdateTexture(im->texture, NULL, pixels, stride * 4);
        if (im->held) for (int j = 0; j < sh; j++) memcpy(im->held + (size_t)j * sw, pixels + (size_t)j * stride, (size_t)sw * 4);
        upload_ms += dp_trace_ms() - t0; upload_count++; upload_bytes += (size_t)sw * sh * 4;
        uploads++;
    }
    SDL_RenderCopy(ren, im->texture, NULL, &dst);
}
DpCanvas *dp_livewin_canvas(int w, int h, uint32_t bg, int play) {
    pshown = play;
    if (getenv("DEEPEEL_LIVE_DUMP")) return dp_canvas_new(w, h, bg);
    DpCanvas *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->w = w; c->h = h;
    if (!prepare(c, "deepeel")) { free(c); return NULL; }
    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(ren, &info) || (info.flags & SDL_RENDERER_SOFTWARE)) {   // no GPU: our own canvas, sent whole
        free(c);
        return dp_canvas_new(w, h, bg);
    }
    c->rect = live_rect; c->tile = live_tile; c->text = live_text;
    used = 0; quads = 0;
    SDL_SetRenderDrawColor(ren, bg >> 16, bg >> 8, bg, 255);
    SDL_RenderClear(ren);
    return c;
}
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title) {
    dp_log_overlay((DpCanvas *)c);   // drawn last, on the frame the caller has just built
    const char *dump = getenv("DEEPEEL_LIVE_DUMP"); static time_t dumped; if (c->px && dump && *dump && time(NULL) != dumped) { dumped = time(NULL); char tmp[4096]; snprintf(tmp, sizeof tmp, "%s.tmp", dump); if (dp_canvas_save_png(c, tmp)) rename(tmp, dump); }   /* whole file or the previous one */   // control output: what the window shows, once a second
    if (!prepare(c, title)) return DP_LIVEWIN_UNAVAILABLE;
    if (title && strcmp(title, SDL_GetWindowTitle(win))) SDL_SetWindowTitle(win, title);
    SDL_Event e;
    const double events0 = dp_trace_ms();
    while (SDL_PollEvent(&e)) {
        if (dp_trace_on()) {   // how long the event waited for this loop
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_KEYDOWN)
                dp_trace("input", "\"kind\":\"%s\",\"age\":%u", e.type == SDL_KEYDOWN ? "key" : "click", SDL_GetTicks() - e.common.timestamp);
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                dp_trace("resize", "\"w\":%d,\"h\":%d,\"age\":%u", e.window.data1, e.window.data2, SDL_GetTicks() - e.common.timestamp);
        }
        if (e.type == SDL_RENDER_DEVICE_RESET) { renew_renderer(); if (dead) return DP_LIVEWIN_UNAVAILABLE; continue; }
        if (e.type == SDL_RENDER_TARGETS_RESET) { drop_textures(); continue; }
        const int act = dp_sdl_action(&e);
        if (act == DP_SDL_HANDLED) continue;
        if (log_event(&e)) continue;
        if (pshown && play_event(&e)) { if (!pshown) break; continue; }
        if (e.type == SDL_KEYDOWN) {   // the grid without a mouse: arrows or Tab choose a tile, Return opens it
            const SDL_Keycode k = e.key.keysym.sym;
            if (k == SDLK_LEFT || k == SDLK_UP || (k == SDLK_TAB && (e.key.keysym.mod & KMOD_SHIFT))) mstep = -1;
            else if (k == SDLK_RIGHT || k == SDLK_DOWN || k == SDLK_TAB) mstep = 1;
            else if (k == SDLK_PAGEUP) mpage = -1;
            else if (k == SDLK_PAGEDOWN) mpage = 1;
            else if (k == SDLK_RETURN && over) { mx = ox; my = oy; mclick = 1; }
        }
        if (e.type == SDL_MOUSEBUTTONDOWN && win && e.button.windowID == SDL_GetWindowID(win) && e.button.button == SDL_BUTTON_LEFT) {
            float lx = 0, ly = 0; lx = (float)e.button.x; ly = (float)e.button.y;
            mx = (int)lx; my = (int)ly; mclick = 1;
        }
        if (win && e.type == SDL_MOUSEMOTION && e.motion.windowID == SDL_GetWindowID(win)) { ox = e.motion.x; oy = e.motion.y; over = 1; }
        if (win && e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_LEAVE && e.window.windowID == SDL_GetWindowID(win)) over = 0;
        if (act == DP_SDL_CLOSE) {
            dp_livewin_close();
            dead = 1;
            return DP_LIVEWIN_CLOSED;
        }
    }
    dp_trace_span("events", events0, 1.0);
    const double present0 = dp_trace_ms();
    if (c->px) {
        if (!tex) tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c->w, c->h);
        if (!tex) return DP_LIVEWIN_UNAVAILABLE;
        const double canvas0 = dp_trace_ms();
        SDL_UpdateTexture(tex, NULL, c->px, c->w * 4);
        upload_ms += dp_trace_ms() - canvas0; upload_count++; upload_bytes += (size_t)c->w * c->h * 4;
        SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL);
    } else flush_quads();
    SDL_RenderPresent(ren);
    dp_trace_span("present", present0, 0.0);
    if (upload_count) dp_trace("upload", "\"ms\":%.3f,\"count\":%zu,\"bytes\":%zu", upload_ms, upload_count, upload_bytes);
    upload_ms = 0; upload_count = upload_bytes = 0;
    return DP_LIVEWIN_SHOWN;
}
// The picture drawn so far, read back from the renderer (tests and snapshots only); before dp_livewin_show presents it.
int dp_livewin_read(uint32_t *argb, int w, int h) {
    if (!ren || w != tw || h != th) return 0;
    flush_quads();
    const SDL_Rect all = { 0, 0, w, h };
    return !SDL_RenderReadPixels(ren, &all, SDL_PIXELFORMAT_ARGB8888, argb, w * 4);
}
// Scripted commands travel the same path as the user's: the window manager for a size, the event queue for the rest.
void dp_livewin_resize(int w, int h) {
    if (win) SDL_SetWindowSize(win, w, h);
}
void dp_livewin_push_click(int x, int y) {
    if (!win) return;
    int wx = x, wy = y;
    SDL_RenderLogicalToWindow(ren, (float)x, (float)y, &wx, &wy);
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.timestamp = SDL_GetTicks();
    e.button.windowID = SDL_GetWindowID(win);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = SDL_PRESSED;
    e.button.clicks = 1;
    e.button.x = wx; e.button.y = wy;
    SDL_PushEvent(&e);
}
void dp_livewin_push_key(const char *name) {
    if (!win) return;
    SDL_Event e;
    memset(&e, 0, sizeof e);
    if (!strncmp(name, "Shift+", 6)) { e.key.keysym.mod = KMOD_LSHIFT; name += 6; }
    e.key.keysym.sym = SDL_GetKeyFromName(name);
    if (e.key.keysym.sym == SDLK_UNKNOWN) return;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
    e.key.windowID = SDL_GetWindowID(win);
    e.type = SDL_KEYDOWN; e.key.state = SDL_PRESSED; e.key.timestamp = SDL_GetTicks();
    SDL_PushEvent(&e);
    e.type = SDL_KEYUP; e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}
void dp_livewin_push_close(void) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_QUIT;
    e.quit.timestamp = SDL_GetTicks();
    SDL_PushEvent(&e);
}
// Every texture is made again at its next use: after the renderer lost them, or before it goes.
static void forget_textures(int destroy) {
    for (size_t i = 0; i < capacity; i++) { if (destroy && images[i].texture) SDL_DestroyTexture(images[i].texture); free(images[i].held); }
    free(images); images = NULL; capacity = used = 0;
    if (destroy && atlas) SDL_DestroyTexture(atlas);
    atlas = NULL;
    if (destroy && tex) SDL_DestroyTexture(tex);
    tex = NULL;
    quads = 0;
}
static void drop_textures(void) { forget_textures(1); }
// The device was lost and SDL made a new one: its textures are gone, and destroying one with draws still queued on it
// crashes SDL 3.4, so the whole renderer goes (it discards the queue) and one of the same kind is made on the window.
static void renew_renderer(void) {
    SDL_RendererInfo info;
    int driver = -1;
    if (!SDL_GetRendererInfo(ren, &info)) {
        const char *name = info.name;
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
            SDL_RendererInfo other;
            if (!SDL_GetRenderDriverInfo(i, &other) && !strcmp(other.name, name)) { driver = i; break; }
        }
    }
    forget_textures(0);
    SDL_DestroyRenderer(ren);
    ren = SDL_CreateRenderer(win, driver, 0);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) { fprintf(stderr, "deepeel: live window lost its renderer: %s\n", SDL_GetError()); dead = 1; return; }
    SDL_RenderSetLogicalSize(ren, tw, th);
    SDL_Log("deepeel: renderer made again after a device reset");
}
void dp_livewin_close(void) {
    dp_playwin_close();
    drop_textures();
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    tex = NULL; ren = NULL; win = NULL;
#ifndef _WIN32
    if (decor_dir[0]) { char link[128]; snprintf(link, sizeof link, "%s/libdecor-cairo.so", decor_dir); unlink(link); rmdir(decor_dir); decor_dir[0] = 0; unsetenv("LIBDECOR_PLUGIN_DIR"); }
#endif
}
#else
size_t dp_livewin_uploads(void) { return 0; }
int dp_livewin_read(uint32_t *argb, int w, int h) { (void)argb; (void)w; (void)h; return 0; }
DpCanvas *dp_livewin_canvas(int w, int h, uint32_t bg, int play) { (void)play; return dp_canvas_new(w, h, bg); }
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title) { (void)c; (void)title; return DP_LIVEWIN_UNAVAILABLE; }
int dp_livewin_area(int *w, int *h) { *w = 1900; *h = 1000; return 0; }
void dp_livewin_close(void) {}
void dp_livewin_resize(int w, int h) { (void)w; (void)h; }
void dp_livewin_push_click(int x, int y) { (void)x; (void)y; }
void dp_livewin_push_key(const char *name) { (void)name; }
void dp_livewin_push_close(void) {}
int dp_playwin_show(const DpCanvas *c, const char *title) { (void)c; (void)title; return 0; }
uint32_t dp_playwin_pad(void) { return 0; }
int dp_playwin_arrow(void) { return 0; }
int dp_livewin_step(void) { return 0; }
int dp_livewin_page(void) { return 0; }
void dp_livewin_point(int x, int y) { (void)x; (void)y; }
int dp_playwin_button(void) { return 0; }
int dp_livewin_click(int *x, int *y) { (void)x; (void)y; return 0; }
int dp_livewin_hover(int *x, int *y) { (void)x; (void)y; return 0; }
int dp_playwin_open(void) { return 0; }
void dp_play_audio(const int16_t *st, unsigned frames, int mute) { (void)st; (void)frames; (void)mute; }
void dp_playwin_close(void) {}
#endif
