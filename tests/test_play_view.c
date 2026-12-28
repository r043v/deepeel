#include "../src/gui/livewin.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #x, SDL_GetError()); return 1; } } while (0)

static Uint32 window_id;
static int press(SDL_Keycode key) {
    SDL_Event e = {0};
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.windowID = window_id;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(key);
    e.key.keysym.sym = key;
    return SDL_PushEvent(&e);
}

static int SDLCALL observe(void *data, SDL_Event *event) {
    (void)data;
    if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_SHOWN)
        window_id = event->window.windowID;
    return 1;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_AddEventWatch(observe, NULL);
    DpCanvas *grid = dp_canvas_new(800, 500, 0xff101010);
    CHECK(grid);
    CHECK(dp_livewin_show(grid, "grid") == DP_LIVEWIN_SHOWN);
    SDL_Window *window = SDL_GetWindowFromID(window_id);
    DpCanvas *play = dp_livewin_canvas(288, 178, 0xff202020, 1);
    CHECK(play && window);
    SDL_RendererInfo info;
    CHECK(SDL_GetRendererInfo(SDL_GetRenderer(window), &info) == 0);
    fprintf(stderr, "renderer %s\n", info.name);
    if (SDL_getenv("DP_TEST_VULKAN")) CHECK(!strcmp(info.name, "vulkan"));
    dp_canvas_rect(play, 0, 0, 288, 178, 0xff556677);
    dp_canvas_text(play, 10, 10, "Native: COMPILING", 1, 0xffffffff);
    dp_canvas_tile(play, 30, 30, 160, 100, grid->px, grid->w, grid->h);
    CHECK(dp_playwin_show(play, "play"));
    CHECK(dp_playwin_open() && !strcmp(SDL_GetWindowTitle(window), "play"));
    int w, h;
    SDL_GetWindowSize(window, &w, &h);
    CHECK(w == 800 && h == 500);
    CHECK(press(SDLK_F5) && press(SDLK_PAGEDOWN));
    CHECK(dp_playwin_show(play, "play"));
    CHECK(dp_playwin_show(play, "play"));
    CHECK(dp_playwin_button() == 2 && dp_playwin_button() == 0);
    CHECK(dp_playwin_arrow() == 1 && dp_playwin_arrow() == 0);
    CHECK(press(SDLK_F9) && dp_playwin_show(play, "play") && dp_playwin_button() == 1);
    CHECK(press(SDLK_m) && dp_playwin_show(play, "play") && dp_playwin_button() == 3);
    CHECK(press(SDLK_ESCAPE) && dp_playwin_show(play, "play"));
    CHECK(!dp_playwin_open());
    dp_playwin_close();
    CHECK(dp_livewin_show(grid, "grid") == DP_LIVEWIN_SHOWN);
    CHECK(SDL_GetWindowFromID(window_id) == window && !strcmp(SDL_GetWindowTitle(window), "grid"));
    CHECK(press(SDLK_ESCAPE) && dp_livewin_show(grid, "grid") == DP_LIVEWIN_CLOSED);
    dp_canvas_free(grid);
    dp_canvas_free(play);
    return 0;
}
