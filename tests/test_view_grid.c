// The live window's grid over window sizes, picture sizes, tile counts and ROM sizes: what it returns fits, or is the
// smallest tile; the hold grows at once and shrinks late.
#include <stdio.h>
#include <string.h>
#include "../src/explore/view_grid.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    static const int area[][2] = { { 640, 480 }, { 1280, 720 }, { 1900, 1000 }, { 3800, 2100 } };
    static const int pic[][2] = { { 160, 144 }, { 256, 224 }, { 320, 224 }, { 640, 400 }, { 224, 320 } };
    static const size_t rom[] = { 0x8000, 0x40000, 0x400000, 0x2000000 };
    for (unsigned a = 0; a < 4; a++) for (unsigned p = 0; p < 5; p++) for (unsigned r = 0; r < 4; r++)
        for (size_t tiles = 0; tiles <= 64; tiles += 7) for (int imposed = 0; imposed < 2; imposed++) {
            const DpGridIn in = { .area_w = area[a][0], .area_h = area[a][1], .imposed = imposed, .screen_w = pic[p][0],
                .screen_h = pic[p][1], .tiles = tiles, .info_h = 13, .gap = 4, .cover_h = 190, .text_w = 400, .rom = rom[r] };
            const DpGrid g = dp_grid_layout(&in);
            CHECK(g.rows >= 1 && g.cols >= 1 && (size_t)(g.rows * g.cols) >= tiles);
            CHECK(g.tile_w <= 48 || (g.rows * g.cell_h + in.gap <= in.area_h && 2 * in.gap + g.map_w + g.cols * g.cell_w <= in.area_w));
            CHECK(g.map_h >= 64 && g.map_w >= in.text_w);
        }
    DpGridHold h = { 0, 0, 0 };
    CHECK(dp_grid_hold(&h, 12, 100, 30) == 12);
    CHECK(dp_grid_hold(&h, 4, 101, 30) == 12);
    CHECK(dp_grid_hold(&h, 7, 110, 30) == 12);
    CHECK(dp_grid_hold(&h, 2, 131, 30) == 7);    // the highest count of the wait
    CHECK(dp_grid_hold(&h, 9, 132, 30) == 9);    // grows at once
    static DpTextHold t;
    int a, b;
    CHECK(!strcmp(dp_text_hold(&t, &a, "frame 1", 1000, 250), "frame 1"));
    CHECK(!strcmp(dp_text_hold(&t, &a, "frame 2", 1033, 250), "frame 1"));    // a picture later
    CHECK(!strcmp(dp_text_hold(&t, &a, "frame 9", 1250, 250), "frame 9"));    // a text period later
    CHECK(!strcmp(dp_text_hold(&t, &b, "other", 1260, 250), "other"));        // another task: at once
    printf("%s\n", fails ? "view grid: FAILED" : "view grid: passed");
    return fails != 0;
}
