#include "livewin.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef DP_HAS_GUI
#include <SDL.h>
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
    if ((!d || !*d) && (!w || !*w)) { dead = 1; return 0; }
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
static SDL_Window *pwin; static SDL_Renderer *pren; static SDL_Texture *ptex; static int ptw, pth, pclick, pbtn, mclick, mx, my;
static SDL_GameController *pctl; static int pshown;   // pshown: the window is up
static int play_event(const SDL_Event *e) {   // 1: the event belonged to the player window (or its controller)
    if (e->type == SDL_CONTROLLERDEVICEADDED || e->type == SDL_CONTROLLERDEVICEREMOVED) return 0;   // handled when polling
    Uint32 id = pwin ? SDL_GetWindowID(pwin) : 0;
    if (e->type == SDL_WINDOWEVENT && e->window.windowID == id) {
        if (e->window.event == SDL_WINDOWEVENT_CLOSE) { SDL_HideWindow(pwin); pshown = 0; }
        return 1;
    }
    if (e->type == SDL_KEYDOWN && e->key.windowID == id) return 1;   // Escape/q in the player must not close the campaign
    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.windowID == id) {
        float lx = 0, ly = 0;
        lx = (float)e->button.x; ly = (float)e->button.y;   // SDL already maps mouse events to the logical size (letterbox included)
        const int top = pth - 22;   // the footer's first line holds the buttons, the screen holds the arrows
        if (ly >= top && ly < top + DP_PLAYWIN_BTN_H + 2 && lx >= ptw - 3 * DP_PLAYWIN_BTN_W) pbtn = 1 + (int)(lx - (ptw - 3 * DP_PLAYWIN_BTN_W)) / DP_PLAYWIN_BTN_W;
        else if (ly >= 0 && ly < top) pclick = lx < DP_PLAYWIN_ARROW_W ? -1 : lx >= ptw - DP_PLAYWIN_ARROW_W ? 1 : 0;
        return 1;
    }
    return 0;
}
int dp_playwin_show(const DpCanvas *c, const char *title) {
    if (!video()) return 0;
    if (!pwin) {
        pwin = SDL_CreateWindow(title ? title : "deepeel - play", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, c->w * 2, c->h * 2, SDL_WINDOW_RESIZABLE);
        pren = pwin ? SDL_CreateRenderer(pwin, -1, 0) : NULL;
        if (!pren) { if (pwin) SDL_DestroyWindow(pwin); pwin = NULL; return 0; }
    }
    if (!ptex || ptw != c->w || pth != c->h) {   // the machine's screen size changed: the logical size follows, the window keeps its own
        if (ptex) SDL_DestroyTexture(ptex);
        ptex = SDL_CreateTexture(pren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c->w, c->h);
        if (!ptex) return 0;
        SDL_RenderSetLogicalSize(pren, c->w, c->h);
        ptw = c->w; pth = c->h;
    }
    if (!pshown) { SDL_ShowWindow(pwin); pshown = 1; }
    SDL_UpdateTexture(ptex, NULL, c->px, c->w * 4);
    SDL_RenderClear(pren); SDL_RenderCopy(pren, ptex, NULL, NULL); SDL_RenderPresent(pren);
    return 1;
}
int dp_playwin_open(void) { return pwin && pshown; }
int dp_livewin_click(int *x, int *y) { if (!mclick) return 0; mclick = 0; *x = mx; *y = my; return 1; }
int dp_playwin_arrow(void) { int a = pclick; pclick = 0; return a; }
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
    if (!dev || mute || !frames) return;
    if (SDL_GetQueuedAudioSize(dev) > 44100u / 5 * 4) SDL_ClearQueuedAudio(dev);
    SDL_QueueAudio(dev, st, frames * 4u);
}
uint32_t dp_playwin_pad(void) {
    if (!pwin) return 0;
    uint32_t m = 0;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    if (SDL_GetKeyboardFocus() != NULL) {   // keys count while a deepeel window has them (the desktop may keep the focus on the campaign's)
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
            fprintf(stderr, "playpad: focus=%s pad=%04x controller=%s\n", !f ? "none" : f == pwin ? "play" : "campaign", (unsigned)m, pctl ? SDL_GameControllerName(pctl) : "none");
            last = m; lastf = f; said = 1;
        }
    }
    return m;
}
void dp_playwin_close(void) {
    if (pctl) SDL_GameControllerClose(pctl);
    if (ptex) SDL_DestroyTexture(ptex);
    if (pren) SDL_DestroyRenderer(pren);
    if (pwin) SDL_DestroyWindow(pwin);
    pctl = NULL; ptex = NULL; pren = NULL; pwin = NULL;
}
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title) {
    const char *dump = getenv("DEEPEEL_LIVE_DUMP"); static time_t dumped; if (dump && *dump && time(NULL) != dumped) { dumped = time(NULL); char tmp[4096]; snprintf(tmp, sizeof tmp, "%s.tmp", dump); if (dp_canvas_save_png(c, tmp)) rename(tmp, dump); }   /* whole file or the previous one */   // control output: what the window shows, once a second
    if (!video()) return DP_LIVEWIN_UNAVAILABLE;
    if (!win || tw != c->w || th != c->h) {   // a new layout resizes the same window: only the texture is made again
        if (tex) SDL_DestroyTexture(tex);
        if (!win) {
            SDL_Rect ub; int ww = c->w, wh = c->h;   // never ask for more than the display can hold
            if (!SDL_GetDisplayUsableBounds(0, &ub) && ub.w > 320 && ub.h > 320) { if (ww > ub.w) ww = ub.w; if (wh > ub.h) wh = ub.h; }
            ask_w = ww; ask_h = wh; ask_t = SDL_GetTicks();
            win = SDL_CreateWindow(title ? title : "deepeel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, SDL_WINDOW_RESIZABLE);
            ren = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
        } else {
            int cw, ch; SDL_GetWindowSize(win, &cw, &ch);
            if ((cw != c->w || ch != c->h) && !sized) {   // a size the user chose is not overridden
                SDL_Rect ub; int ww = c->w, wh = c->h;
                if (!SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &ub) && ub.w > 320 && ub.h > 320) { if (ww > ub.w) ww = ub.w; if (wh > ub.h) wh = ub.h; }
                if (ww != ask_w || wh != ask_h) { SDL_SetWindowSize(win, ww, wh); ask_w = ww; ask_h = wh; ask_t = SDL_GetTicks(); }   // asked once per new request: a window manager clamping it is not asked again every frame
            }
        }
        tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c->w, c->h) : NULL;
        if (!tex) { fprintf(stderr, "deepeel: live window unavailable: %s\n", SDL_GetError()); dead = 1; return DP_LIVEWIN_UNAVAILABLE; }
        SDL_RenderSetLogicalSize(ren, c->w, c->h);   // resizing keeps the aspect ratio (letterbox)
        tw = c->w; th = c->h;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (pwin && play_event(&e)) continue;
        if (e.type == SDL_MOUSEBUTTONDOWN && win && e.button.windowID == SDL_GetWindowID(win) && e.button.button == SDL_BUTTON_LEFT) {
            float lx = 0, ly = 0; lx = (float)e.button.x; ly = (float)e.button.y;
            mx = (int)lx; my = (int)ly; mclick = 1;
        }
        if (e.type == SDL_QUIT ||
            (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE) ||
            (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_q))) {
            dp_livewin_close();
            dead = 1;
            return DP_LIVEWIN_CLOSED;
        }
    }
    SDL_UpdateTexture(tex, NULL, c->px, c->w * 4);
    SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
    return DP_LIVEWIN_SHOWN;
}
void dp_livewin_close(void) {
    dp_playwin_close();
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    tex = NULL; ren = NULL; win = NULL;
#ifndef _WIN32
    if (decor_dir[0]) { char link[128]; snprintf(link, sizeof link, "%s/libdecor-cairo.so", decor_dir); unlink(link); rmdir(decor_dir); decor_dir[0] = 0; unsetenv("LIBDECOR_PLUGIN_DIR"); }
#endif
}
#else
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title) { (void)c; (void)title; return DP_LIVEWIN_UNAVAILABLE; }
int dp_livewin_area(int *w, int *h) { *w = 1900; *h = 1000; return 0; }
void dp_livewin_close(void) {}
int dp_playwin_show(const DpCanvas *c, const char *title) { (void)c; (void)title; return 0; }
uint32_t dp_playwin_pad(void) { return 0; }
int dp_playwin_arrow(void) { return 0; }
int dp_playwin_button(void) { return 0; }
int dp_livewin_click(int *x, int *y) { (void)x; (void)y; return 0; }
int dp_playwin_open(void) { return 0; }
void dp_play_audio(const int16_t *st, unsigned frames, int mute) { (void)st; (void)frames; (void)mute; }
void dp_playwin_close(void) {}
#endif
