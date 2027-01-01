// The coverage map over a matrix of ROM sizes (partial last bank included) and cell sizes: every rectangle stays in its
// cell, the reported width is the drawn one, and the last byte of the ROM colours a square.
#include "../src/gui/canvas.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cx = 7, cy = 11, cw, ch, right, bottom, out, marked;
static size_t rom, squares, wrong;
static void record(int x, int y, int w, int h, uint32_t color) {
    size_t lo, hi;   // every square (not a bank's background) maps back to its own bytes, in drawing order
    if (color != 0xff101014u) {
        if (!dp_canvas_covmap_hit(rom, 0x4000, cw, ch, x - cx, y - cy, &lo, &hi) || lo != squares) wrong++;
        else squares = hi;
    }
    if (x < cx || y < cy || x + w > cx + cw || y + h > cy + ch) out++;
    if (x + w > right) right = x + w;
    if (y + h > bottom) bottom = y + h;
    if (color == 0xff2f6fd6u) marked++;
}

int main(void) {
    static const size_t sizes[] = { 0x4000, 0x8000, 0x8001, 0x2A000, 0x80000, 0x100000 + 123, 0x240000, 0x400000, 0x600000 + 1, 0x2000000 };
    static const int cells[][2] = { { 64, 64 }, { 120, 90 }, { 200, 600 }, { 640, 360 }, { 900, 900 }, { 1920, 1080 }, { 3840, 300 } };
    int failed = 0;
    for (size_t s = 0; s < sizeof sizes / sizeof *sizes; s++) {
        const size_t n = sizes[s];
        uint8_t *flags = calloc(n, 1); if (!flags) return 2;
        rom = n;
        flags[n - 1] = 1;   // natural code, the only reached byte
        for (size_t k = 0; k < sizeof cells / sizeof *cells; k++) {
            cw = cells[k][0]; ch = cells[k][1]; right = bottom = cx; out = marked = 0; squares = wrong = 0;
            DpCanvas c = { .w = cx + cw, .h = cy + ch, .rect = record };
            const size_t block = dp_canvas_covmap(&c, cx, cy, cw, ch, flags, n, 0x4000, NULL, NULL, NULL);
            const int width = dp_canvas_covmap_width(n, 0x4000, cw, ch);
            if (!block || out || marked != 1 || wrong || squares != n || right - cx > width) {
                printf("size %zu cell %dx%d: block %zu outside %d last-byte squares %d drawn %d width %d, inverse wrong %zu reached %zu\n", n, cw, ch, block, out, marked, right - cx, width, wrong, squares);
                failed++;
            }
        }
        free(flags);
    }
    printf("covmap rectangles: %d failure(s)\n", failed);
    return failed != 0;
}
