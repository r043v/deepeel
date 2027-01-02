// The campaign window's view model and drawing (camp_view.h) from a hand made stack, without a campaign: which tiles a
// click reaches, the play button, the map's squares, and the pixels of a worker's picture.
#include "../src/explore/camp_view.h"
#include "../src/explore/campaign.h"
#include "../src/explore/core.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static Uint32 window_id;
static int SDLCALL observe(void *data, SDL_Event *event) {
    (void)data;
    if (!window_id && event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_SHOWN) window_id = event->window.windowID;
    return 1;
}
static uint32_t pixel(int x, int y) {
    uint32_t p = 0; const SDL_Rect r = { x, y, 1, 1 };
    SDL_RenderReadPixels(SDL_GetRenderer(SDL_GetWindowFromID(window_id)), &r, SDL_PIXELFORMAT_ARGB8888, &p, 4);
    return p;
}
static DpLiveBuffer *picture(uint32_t color) {
    DpLiveBuffer *b = calloc(1, sizeof *b);
    b->version = DP_LIVE_VERSION; b->ready = 1; b->seq = 1; b->w = 160; b->h = 144; b->frame = 7;
    for (size_t i = 0; i < 160 * 144; i++) b->pixels[i] = color;
    return b;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_AddEventWatch(observe, NULL);
    enum { N = 0x10000 };
    static uint8_t u[N], inf[N], prov[N];
    memset(u, DP_CORE_NATURAL, N / 4);
    Union un = { .u = u, .inf = inf, .prov = prov, .n = N, .revision = 1 };
    const CovStats all = camp_union_stats(&un);
    CHECK(all.code == N / 4 && all.known == N / 4 && all.classified == N / 4);

    static Task tk[3];
    static Movie mv[1];
    snprintf(mv[0].path, sizeof mv[0].path, "/nowhere/film.bk2"); mv[0].frames = 100; snprintf(mv[0].emu, sizeof mv[0].emu, "test");
    static const uint32_t color[3] = { 0xff3060c0u, 0xffc06030u, 0xff30c060u };
    for (int i = 0; i < 3; i++) {
        tk[i].kind = i ? K_RANDOM : K_MOVIE; tk[i].pid = getpid(); tk[i].slot = i ? i - 1 : 0; tk[i].movie = 0;
        tk[i].screen = picture(color[i]);
        snprintf(tk[i].dir, sizeof tk[i].dir, "/nowhere/t%d", i);
    }
    Stack stack = { .tk = tk, .nt = 3, .max = 3 };
    const CampGridView view = { .un = &un, .name = "game", .started = time(NULL), .stack = &stack, .movies = mv, .nmovies = 1,
                                .cap = 4, .phase = "Native: - | Inference: -" };
    uint32_t sw = 0, sh = 0; int bx, by;
    CHECK(!camp_view_play_button(&bx, &by));   // nothing drawn yet
    camp_map_start(&un);
    CHECK(camp_view_grid(&view, &sw, &sh) == DP_LIVEWIN_SHOWN);
    for (int i = 0; i < 100 && !camp_map_classified(); i++) { SDL_Delay(50); CHECK(camp_view_grid(&view, &sw, &sh) == DP_LIVEWIN_SHOWN); }
    CHECK(camp_map_classified() == N / 4 && camp_map_code() == N / 4);
    CHECK(camp_view_grid(&view, &sw, &sh) == DP_LIVEWIN_SHOWN);
    CHECK(sw == 160 && sh == 144);
    CHECK(camp_view_tiles() == 3 && camp_view_play_button(&bx, &by));
    int w, h;
    CHECK(SDL_GetRendererOutputSize(SDL_GetRenderer(SDL_GetWindowFromID(window_id)), &w, &h) == 0);
    for (size_t i = 0; i < 3; i++) {
        const CampTile *r = camp_view_tile(i);
        CHECK(r->task == &tk[i] && r->w > 0 && r->h > 0 && r->x >= 0 && r->y >= 0 && r->x + r->w <= w && r->y + r->h <= h);
        CHECK(pixel(r->x + r->w / 2, r->y + r->h / 2) == color[i]);
        for (size_t j = 0; j < i; j++) {
            const CampTile *o = camp_view_tile(j);
            CHECK(r->x >= o->x + o->w || o->x >= r->x + r->w || r->y >= o->y + o->h || o->y >= r->y + r->h);
        }
    }
    CHECK(camp_view_map_click(40, 40) && !camp_view_map_click(bx, by));   // a square of the map; the button is not one
    camp_view_map_page(1);
    CHECK(camp_view_grid(&view, &sw, &sh) == DP_LIVEWIN_SHOWN);

    LiveFrame lf = { 0 };
    CHECK(camp_read_tile(&tk[1], &lf) && lf.w == 160 && lf.px[0] == color[1]);
    const CampPlayView play = { .frame = &lf, .name = "snap", .msg = "saved", .phase = view.phase, .alive = 1, .snaps = 2, .frame_ns = 16666667u };
    CHECK(camp_view_play(&play) == 1);
    CHECK(pixel(DP_PLAYWIN_ARROW_W + 80, 72) != 0);
    CHECK(camp_view_play(&(CampPlayView){ .name = "none", .msg = "", .phase = "", .frame_ns = 1 }) == 1);   // no picture yet
    camp_map_stop();
    camp_map_stop();   // twice: nothing left to join
    free(lf.px);
    for (int i = 0; i < 3; i++) free(tk[i].screen);
    SDL_Quit();
    printf("ok\n");
    return 0;
}
