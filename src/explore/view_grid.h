// The live window's grid, as plain arithmetic: no SDL, no campaign state, tested by test_view_grid.
#ifndef DP_VIEW_GRID_H
#define DP_VIEW_GRID_H
#include <stddef.h>
#include <time.h>

typedef struct { size_t held, low_max; time_t low_since; } DpGridHold;
// The tile count the layout makes room for: it grows at once and shrinks only after the lower count has lasted
// `secs`, so tiles that blink out for a moment do not flip the column count.
size_t dp_grid_hold(DpGridHold *h, size_t tiles, time_t now, int secs);

// The text has its own cadence, slower than the pictures: a caption keeps what it said for `period_ms`, so that its
// figures can be read, and changes at once when it speaks of another thing (`owner`).
typedef struct { const void *owner; double at_ms; char text[192]; } DpTextHold;
const char *dp_text_hold(DpTextHold *h, const void *owner, const char *fresh, double now_ms, double period_ms);

typedef struct {
    int area_w, area_h, imposed;   // the window; imposed: the size is the user's
    int screen_w, screen_h;        // a console picture
    size_t tiles, rom;             // tiles to place, ROM bytes on the map
    int info_h, gap, cover_h, text_w;   // text under a tile, spacing, text under the map and its width
} DpGridIn;
typedef struct { int tile_w, tile_h, cell_w, cell_h, map_w, map_h, rows, cols; } DpGrid;
// The map on the left, exactly as wide as it draws; the tiles to its right fill a column down to the bottom, then the
// next one to the right.
DpGrid dp_grid_layout(const DpGridIn *in);

#endif
