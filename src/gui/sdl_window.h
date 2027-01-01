#ifndef DP_SDL_WINDOW_H
#define DP_SDL_WINDOW_H
#ifndef SDL_h_
#include <SDL.h>
#endif

// All explorer views use the same resizable window and renderer fallback.
static inline SDL_Window *dp_sdl_window(const char *title, int w, int h, SDL_Renderer **renderer, int vsync) {
    SDL_Window *window = NULL;
    *renderer = NULL;
#ifdef DP_NO_WINDOW_VULKAN
    if (0) {
#else
    const char *driver = SDL_getenv("SDL_RENDER_DRIVER");   // the explicit choice; unset: Vulkan when it works
    if (!driver || !SDL_strcasecmp(driver, "vulkan")) {
#endif
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
            SDL_RendererInfo info;
            if (SDL_GetRenderDriverInfo(i, &info) || SDL_strcasecmp(info.name, "vulkan")) continue;
            window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
            if (!window) break;
            // asking for a driver by its number turns batching off, and every call then goes to the GPU on its own
            SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
            *renderer = SDL_CreateRenderer(window, i, vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
            if (*renderer) { SDL_Log("deepeel: Vulkan renderer"); return window; }
            SDL_DestroyWindow(window);
            break;
        }
    }
#ifndef DP_NO_WINDOW_VULKAN
    if (!driver || !SDL_strcasecmp(driver, "vulkan")) SDL_Log("deepeel: no Vulkan renderer (%s), using another one", SDL_GetError());
#endif
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE);
    if (!window) return NULL;
    if (vsync) *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!*renderer) *renderer = SDL_CreateRenderer(window, -1, 0);
    if (!*renderer) *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!*renderer) { SDL_DestroyWindow(window); return NULL; }
    return window;
}
// The one table of the actions every view has: Escape, q or the window's button close; F11 or Alt+Return switch to full
// screen (done here).  Each event loop gives its events here first; HANDLED ones are not looked at again.
enum { DP_SDL_OTHER, DP_SDL_CLOSE, DP_SDL_HANDLED };
static inline int dp_sdl_action(const SDL_Event *e) {
    if (e->type == SDL_QUIT || (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_CLOSE)) return DP_SDL_CLOSE;
    if (e->type != SDL_KEYDOWN) return DP_SDL_OTHER;
    const SDL_Keycode k = e->key.keysym.sym;
    if (k == SDLK_F11 || (k == SDLK_RETURN && (e->key.keysym.mod & KMOD_ALT))) {
        SDL_Window *w = SDL_GetWindowFromID(e->key.windowID);
        if (w && !e->key.repeat) SDL_SetWindowFullscreen(w, SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        return DP_SDL_HANDLED;
    }
    return k == SDLK_ESCAPE || k == SDLK_q ? DP_SDL_CLOSE : DP_SDL_OTHER;
}
#endif
