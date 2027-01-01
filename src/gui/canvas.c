#include "canvas.h"
#include "font5x7.h"
#include "../core/snapshot_png.h"
#include "../report/report.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

DpCanvas *dp_canvas_new(int w, int h, uint32_t bg) {
    DpCanvas *c = calloc(1, sizeof *c); if (!c) return NULL;
    c->px = malloc((size_t)w * h * 4); if (!c->px) { free(c); return NULL; }
    c->w = w; c->h = h;
    for (size_t i = 0; i < (size_t)w * h; i++) c->px[i] = bg;
    return c;
}
void dp_canvas_free(DpCanvas *c) { if (c) { free(c->px); free(c); } }

void dp_canvas_rect(DpCanvas *c, int x, int y, int w, int h, uint32_t argb) {
    if (c->rect) { c->rect(x, y, w, h, argb); return; }
    int x1 = x + w, y1 = y + h; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    for (int j = y; j < y1; j++) for (int i = x; i < x1; i++) c->px[(size_t)j * c->w + i] = argb;
}
void dp_canvas_frame(DpCanvas *c, int x, int y, int w, int h, int t, uint32_t argb) {
    dp_canvas_rect(c, x, y, w, t, argb); dp_canvas_rect(c, x, y + h - t, w, t, argb);
    dp_canvas_rect(c, x, y, t, h, argb); dp_canvas_rect(c, x + w - t, y, t, h, argb);
}
int dp_canvas_text_w(const char *s, int scale) { return (int)strlen(s) * 6 * scale; }
void dp_canvas_text(DpCanvas *c, int x, int y, const char *s, int scale, uint32_t argb) {
    if (c->text) { c->text(x, y, s, scale, argb); return; }
    for (; *s; s++, x += 6 * scale) {
        unsigned ch = (unsigned char)*s; if (ch < 0x20 || ch > 0x7E) ch = '?';
        const uint8_t *g = dp_font5x7[ch - 0x20];
        for (int cx = 0; cx < 5; cx++) for (int cy = 0; cy < 7; cy++) if (g[cx] & (1 << cy)) dp_canvas_rect(c, x + cx * scale, y + cy * scale, scale, scale, argb);
    }
}

int dp_canvas_fit(int w, int h, int cw, int ch, int *dw, int *dh) {
    if (w < 1 || h < 1) { *dw = *dh = 0; return 1; }
    int z = cw / w < ch / h ? cw / w : ch / h;
    if (z >= 1) { *dw = w * z; *dh = h * z; return z; }
    int d = 2; while ((w + d - 1) / d > cw || (h + d - 1) / d > ch) d++;
    *dw = (w + d - 1) / d; *dh = (h + d - 1) / d; return -d;
}
int dp_canvas_tile(DpCanvas *c, int cx, int cy, int cw, int ch, const uint32_t *src, int sw, int sh) { return dp_canvas_tile_crop(c, cx, cy, cw, ch, src, sw, sw, sh); }

// Same for a window of the picture: src points at its top-left pixel, `stride` is the pixel pitch of the whole picture.
// Row y of a picture reduced to dw x dh: each pixel is the mean of the source block under it.
static void reduce_row(uint32_t *dst, int y, int x0, int x1, int dw, int dh, const uint32_t *src, int stride, int sw, int sh) {
    int j0 = (int)((long)y * sh / dh), j1 = (int)((long)(y + 1) * sh / dh); if (j1 <= j0) j1 = j0 + 1;
    int xs = (int)((long)x0 * sw / dw);
    for (int x = x0; x < x1; x++) {
        int i0 = xs, i1 = (int)((long)(x + 1) * sw / dw); if (i1 <= i0) i1 = i0 + 1; xs = i1;
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (int j = j0; j < j1 && j < sh; j++) for (int i = i0; i < i1 && i < sw; i++) { uint32_t q = src[(size_t)j * stride + i]; r += (q >> 16) & 255; g += (q >> 8) & 255; b += q & 255; n++; }
        dst[x] = n ? 0xff000000u | (r / n) << 16 | (g / n) << 8 | (b / n) : 0xff000000u;
    }
}
void dp_canvas_reduce(uint32_t *dst, int dw, int dh, const uint32_t *src, int stride, int sw, int sh) {
    for (int y = 0; y < dh; y++) reduce_row(dst + (size_t)y * dw, y, 0, dw, dw, dh, src, stride, sw, sh);
}
int dp_canvas_tile_crop(DpCanvas *c, int cx, int cy, int cw, int ch, const uint32_t *src, int stride, int sw, int sh) {
    if (sw <= 0 || sh <= 0 || cw <= 0 || ch <= 0) return 0;
    int dw, dh;   // the picture fills the cell (aspect kept) at any scale: fractional nearest zoom up, box average down
    if ((long)cw * sh <= (long)ch * sw) { dw = cw; dh = (int)((long)sh * cw / sw); } else { dh = ch; dw = (int)((long)sw * ch / sh); }
    if (dw < 1 || dh < 1) return 0;
    const int up = dw >= sw && dh >= sh, f = up ? 1 : -1;
    int ox = cx + (cw - dw) / 2, oy = cy + (ch - dh) / 2;
    if (c->tile) { c->tile(ox, oy, dw, dh, src, stride, sw, sh); return f; }
    int x0c = ox < 0 ? -ox : 0, x1c = ox + dw > c->w ? c->w - ox : dw;   // columns of the tile that land inside the canvas
    if (x1c <= x0c) return f;
    for (int y = 0; y < dh; y++) {
        int Y = oy + y; if (Y < 0 || Y >= c->h) continue;
        uint32_t *dst = c->px + (size_t)Y * c->w + ox;
        if (up) {   // nearest source pixel, stepped in 16.16 fixed point (no per-pixel division)
            const uint32_t *row = src + (size_t)((long)y * sh / dh) * stride;
            const uint32_t step = (uint32_t)((((uint64_t)sw << 16) + (uint32_t)dw - 1) / (uint32_t)dw);   // rounded up: a whole zoom repeats each pixel exactly
            uint32_t sx = step * (uint32_t)x0c;
            for (int x = x0c; x < x1c; x++, sx += step) dst[x] = row[sx >> 16] | 0xff000000u;
        } else {    // mean of the source block under the destination pixel
            reduce_row(dst, y, x0c, x1c, dw, dh, src, stride, sw, sh);
        }
    }
    return f;
}

int dp_canvas_grid(int n, int tw, int th, int w, int h, int *rows) {
    int best = 1, br = n, bs = 0;
    for (int cols = 1; cols <= n; cols++) {
        int r = (n + cols - 1) / cols, s = w / cols < h / r ? w / cols : h / r;   // cell side budget, the tile aspect is applied by the caller
        (void)tw; (void)th;
        if (s > bs) { bs = s; best = cols; br = r; }
    }
    *rows = br; return best;
}

// class colour of a coverage flag byte (bits of core.h: natural 1, forced 2, copied 4, compressed 8, data 16, static 32); 0 = not reached
static uint32_t cov_color(uint8_t f) {
    if (f & 1) return 0xff2f6fd6u;    // natural code
    if (f & 2) return 0xff5aa0e8u;    // forced code
    if (f & 32) return 0xff9cc4f0u;   // static code
    if (f & 16) return 0xff6cc06cu;   // data read
    if (f & 12) return 0xff30a040u;   // copied / compressed data
    return 0xff26262eu;
}
static uint32_t cov_square(const uint8_t *fl, size_t lo, size_t hi) {   // dominant class of the bytes [lo,hi): reached classes outweigh unreached
    size_t cnt[7] = {0}; uint32_t col[7] = { 0xff26262eu, 0xff2f6fd6u, 0xff5aa0e8u, 0xff9cc4f0u, 0xff6cc06cu, 0xff30a040u, 0 };
    for (size_t j = lo; j < hi; j++) { uint32_t c = cov_color(fl[j]); for (int k = 0; k < 6; k++) if (c == col[k]) { cnt[k]++; break; } }
    int best = 0; size_t bc = 0; for (int k = 1; k < 6; k++) if (cnt[k] > bc) { bc = cnt[k]; best = k; }
    return bc ? col[best] : col[0];
}
// A big image (a disc): at most 12x12 tiles, each 16x16 squares (256 px), so a square stands for bank'/256 bytes where bank' is the 16 KiB
// bank doubled until the tiles fit. Smaller ROMs keep one tile per bank (*grouped = 0) and the adaptive square size below.
static size_t map_bank(size_t n, size_t bank, int *grouped) {
    *grouped = 0;
    while ((n + bank - 1) / bank > 144) { bank <<= 1; *grouped = 1; }
    return bank;
}
// one tile per ROM bank, one square per `block` bytes; the block is the smallest power of two whose squares stay >= 3 px, so a square is
// never one byte except for tiny ROMs. Returns the block used.
// The one layout of the map: banks in a grid, each a square of per*per squares of sq px.  A square grows in bytes until it
// is 3 px wide; past 144 banks the banks are grouped and 16x16 squares suffice, fewer when the cell cannot hold them.
typedef struct { size_t bank, banks, block; int cols, per, sq, gap; } MapLayout;
static MapLayout map_layout(size_t n, size_t bank, int cw, int ch) {
    MapLayout m; int grouped, rows; m.bank = map_bank(n, bank, &grouped);
    m.banks = (n + m.bank - 1) / m.bank;
    m.cols = dp_canvas_grid((int)m.banks, 1, 1, cw, ch, &rows);
    int tile = cw / m.cols < ch / rows ? cw / m.cols : ch / rows;
    m.gap = tile > 24 ? 4 : 1; tile -= m.gap;
    for (m.block = grouped ? m.bank / 256 : 1;; m.block <<= 1) {
        m.per = 1; while ((size_t)m.per * m.per * m.block < m.bank) m.per++;
        if ((grouped ? m.per <= tile : tile / m.per >= 3) || m.block >= m.bank) break;
    }
    m.sq = tile / m.per; if (m.sq < 1) m.sq = 1;
    return m;
}
int dp_canvas_covmap_width(size_t n, size_t bank, int cw, int ch) {   // the width dp_canvas_covmap really draws in a (cw, ch) cell
    if (!n || !bank || cw < 8 || ch < 8) return 0;
    const MapLayout m = map_layout(n, bank, cw, ch);
    return m.cols * m.per * m.sq + (m.cols - 1) * m.gap;
}
int dp_canvas_covmap_hit(size_t n, size_t bank, int cw, int ch, int x, int y, size_t *lo, size_t *hi) {
    if (!n || !bank || cw < 8 || ch < 8 || x < 0 || y < 0) return 0;
    const MapLayout m = map_layout(n, bank, cw, ch);
    const int tile = m.per * m.sq, pitch = tile + m.gap, col = x / pitch;
    if (col >= m.cols || x % pitch >= tile || y % pitch >= tile) return 0;
    const size_t b = (size_t)(y / pitch) * m.cols + col, i = (size_t)(y % pitch / m.sq) * m.per + x % pitch / m.sq;
    if (b >= m.banks || i * m.block >= m.bank || b * m.bank + i * m.block >= n) return 0;
    *lo = b * m.bank + i * m.block; *hi = *lo + m.block < n ? *lo + m.block : n;
    return 1;
}
size_t dp_canvas_covmap(DpCanvas *c, int cx, int cy, int cw, int ch, const uint8_t *fl, size_t n, size_t bank, const uint8_t *inf, const uint8_t *prov, const uint8_t *xpo) {
    if (!n || !bank || cw < 8 || ch < 8) return 0;
    const MapLayout m = map_layout(n, bank, cw, ch);
    const size_t banks = m.banks, block = m.block; bank = m.bank;
    const int cols = m.cols, per = m.per, sq = m.sq, gap = m.gap, tile = per * sq;   // the banks are packed: what rounding leaves over stays outside the map
    for (size_t b = 0; b < banks; b++) {
        int tx = cx + (int)(b % cols) * (tile + gap), ty = cy + (int)(b / cols) * (tile + gap);
        dp_canvas_rect(c, tx, ty, per * sq, per * sq, 0xff101014u);
        for (size_t i = 0; i * block < bank; i++) {
            size_t lo = b * bank + i * block, hi = lo + block; if (lo >= n) break; if (hi > n) hi = n;
            int x = tx + (int)(i % per) * sq, y = ty + (int)(i / per) * sq;
            uint32_t col = cov_square(fl, lo, hi);
            if (col == 0xff26262eu) {
                size_t padding = 0, code = 0, data = 0, scode = 0, sdata = 0;   // scode/sdata: suspect (provisional or inferred) code / data
                for (size_t k = lo; k < hi; k++) {
                    uint8_t hint = inf ? inf[k] : 0;
                    if ((prov && prov[k]) || hint == DP_MAP_INF_CODE) scode++;
                    else if (hint && hint != DP_MAP_INF_PAD && hint != DP_MAP_PAD) sdata++;
                    else if (hint) padding++;
                    if (xpo) { code += xpo[k] == 1; data += xpo[k] == 2; }
                }
                if (scode || sdata) col = scode >= sdata ? 0xffe09038u : 0xffe0d040u;   // suspect code orange, suspect data yellow
                if (code || data) col = code > data ? 0xffa060d0u : 0xff309890u;
                else if (padding == hi - lo) col = 0xff62626au;
            }
            dp_canvas_rect(c, x, y, sq > 2 ? sq - 1 : sq, sq > 2 ? sq - 1 : sq, col);
        }
    }
    return block;
}

int dp_canvas_save_png(const DpCanvas *c, const char *path) {
    uint8_t *rgb = malloc((size_t)c->w * c->h * 3); if (!rgb) return 1;
    for (size_t i = 0; i < (size_t)c->w * c->h; i++) { rgb[3 * i] = c->px[i] >> 16; rgb[3 * i + 1] = c->px[i] >> 8; rgb[3 * i + 2] = c->px[i]; }
    int rc = dp_png_save(path, c->w, c->h, rgb, NULL, 0); free(rgb); return rc;
}
