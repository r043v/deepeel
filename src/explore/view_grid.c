#include "view_grid.h"
#include "../gui/canvas.h"
#include <stdio.h>

size_t dp_grid_hold(DpGridHold *h, size_t tiles, time_t now, int secs) {
    if (tiles >= h->held) { h->held = tiles; h->low_since = 0; }
    else {
        if (!h->low_since) { h->low_since = now; h->low_max = 0; }
        if (tiles > h->low_max) h->low_max = tiles;   // the shrink goes to the highest count seen, not to a dip
        if (now - h->low_since >= secs) { h->held = h->low_max; h->low_since = 0; }
    }
    return h->held;
}

const char *dp_text_hold(DpTextHold *h, const void *owner, const char *fresh, double now_ms, double period_ms) {
    if (h->owner != owner || !h->text[0] || now_ms - h->at_ms >= period_ms) {
        h->owner = owner;
        h->at_ms = now_ms;
        snprintf(h->text, sizeof h->text, "%s", fresh);
    }
    return h->text;
}

DpGrid dp_grid_layout(const DpGridIn *in) {
    const int w0 = in->screen_w, h0 = in->screen_h, gap = in->gap;
    DpGrid g;
    // whole zooms first, then 10% steps until everything fits the screen
    int ctw = in->imposed ? in->area_w : w0 * 2;
    for (;;) {
        g.tile_h = ctw * h0 / w0; g.cell_w = ctw + gap; g.cell_h = g.tile_h + in->info_h + gap;
        g.rows = (in->area_h - gap) / g.cell_h; if (g.rows < 1) g.rows = 1;
        g.cols = (int)((in->tiles + (size_t)g.rows - 1) / (size_t)g.rows); if (g.cols < 1) g.cols = 1;
        g.map_h = (in->imposed ? in->area_h : g.rows * g.cell_h + gap) - 2 * gap - in->cover_h; if (g.map_h < 64) g.map_h = 64;
        g.map_w = dp_canvas_covmap_width(in->rom, 0x4000, g.map_h, g.map_h);
        if (g.map_w < in->text_w) g.map_w = in->text_w;
        if (ctw <= 48 || (g.rows * g.cell_h + gap <= in->area_h && 2 * gap + g.map_w + g.cols * g.cell_w <= in->area_w)) break;
        // a window of the user's size: fine 5% steps to fill it
        ctw = in->imposed ? ctw - ctw / 20 - 1 : ctw > w0 ? ctw - w0 : ctw * 9 / 10;
    }
    g.tile_w = ctw;
    return g;
}
