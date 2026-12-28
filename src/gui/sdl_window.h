#ifndef DP_SDL_WINDOW_H
#define DP_SDL_WINDOW_H
#ifndef SDL_h_
#include <SDL.h>
#endif

// All explorer views use the same resizable window and renderer fallback.
static inline SDL_Window *dp_sdl_window(const char *title, int w, int h, SDL_Renderer **renderer, int vsync) {
    SDL_Window *window = NULL;
    *renderer = NULL;
    const char *driver = SDL_getenv("SDL_RENDER_DRIVER");
    if (!driver || !SDL_strcasecmp(driver, "vulkan")) {
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
            SDL_RendererInfo info;
            if (SDL_GetRenderDriverInfo(i, &info) || SDL_strcasecmp(info.name, "vulkan")) continue;
            window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
            if (!window) break;
            *renderer = SDL_CreateRenderer(window, i, vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
            if (*renderer) { SDL_Log("deepeel: Vulkan renderer"); return window; }
            SDL_DestroyWindow(window);
            break;
        }
    }
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE);
    if (!window) return NULL;
    if (vsync) *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!*renderer) *renderer = SDL_CreateRenderer(window, -1, 0);
    if (!*renderer) *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!*renderer) { SDL_DestroyWindow(window); return NULL; }
    return window;
}
static inline int dp_sdl_close_event(const SDL_Event *e) {
    return e->type == SDL_QUIT || (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_CLOSE) ||
           (e->type == SDL_KEYDOWN && (e->key.keysym.sym == SDLK_ESCAPE || e->key.keysym.sym == SDLK_q));
}
#endif
