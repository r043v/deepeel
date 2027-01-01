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
    if (!window_id && event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_SHOWN)   // the first one: ours
        window_id = event->window.windowID;
    return 1;
}

int main(void) {
    // Whatever pad the machine running the test has stays out of it.
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x1209/0x0001");
    SDL_SetHint("SDL_GAMEPAD_IGNORE_DEVICES_EXCEPT", "0x1209/0x0001");   // the same hint under sdl2-compat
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
    dp_livewin_push_key("Shift+PageUp");   // every branch of a frame, not only the next frame
    CHECK(dp_playwin_show(play, "play") && dp_playwin_arrow() == -2);
    CHECK(press(SDLK_F9) && dp_playwin_show(play, "play") && dp_playwin_button() == 1);
    CHECK(press(SDLK_m) && dp_playwin_show(play, "play") && dp_playwin_button() == 3);
    // A pad plugged, unplugged and plugged again during play: it is picked up each time, and holds nothing once gone.
    CHECK(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0);
    for (int round = 0; round < 2; round++) {
        SDL_VirtualJoystickDesc desc;
        SDL_zero(desc);
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.naxes = SDL_CONTROLLER_AXIS_MAX;
        desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        desc.vendor_id = 0x1209; desc.product_id = 0x0001;
        const int index = SDL_JoystickAttachVirtualEx(&desc);
        CHECK(index >= 0);
        SDL_Joystick *virtual_pad = SDL_JoystickOpen(index);
        CHECK(virtual_pad);
        dp_playwin_pad();   // the player opens it; its buttons show from the next update on
        CHECK(SDL_JoystickSetVirtualButton(virtual_pad, SDL_CONTROLLER_BUTTON_A, 1) == 0);
        SDL_GameControllerUpdate();
        const uint32_t held = dp_playwin_pad();
        if (SDL_GetKeyboardFocus() == window) CHECK((held & 16u) != 0);
        else { CHECK(held == 0u); fprintf(stderr, "no keyboard focus: pad bits not checked\n"); }
        if (round) {   // once, on the last round: the dummy driver does not give the focus back
            // The keyboard goes to another window with the button still down: the game gets nothing until it comes back.
            SDL_Window *other = SDL_CreateWindow("other", 0, 0, 64, 64, SDL_WINDOW_SHOWN);
            CHECK(other);
            SDL_RaiseWindow(other);
            SDL_PumpEvents();
            if (SDL_GetKeyboardFocus() != window) { CHECK(dp_playwin_pad() == 0u); fprintf(stderr, "focus lost: pad released\n"); }
            else fprintf(stderr, "focus could not be taken away: not checked\n");
            SDL_DestroyWindow(other);
            SDL_RaiseWindow(window);
            SDL_PumpEvents();
        }
        SDL_JoystickClose(virtual_pad);
        CHECK(SDL_JoystickDetachVirtual(index) == 0);
        SDL_GameControllerUpdate();
        CHECK(dp_playwin_pad() == 0u);
    }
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
