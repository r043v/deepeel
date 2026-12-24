#include "desync/screencmp.h"
#include "dsy4/dsc1.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

// The writer thread owns the file: dp_scr_put copies the picture into a queue and returns, so a slow disk never stalls the
// emulation until DEEPEEL_QUEUE_MB (default 1024) of pictures are waiting.
typedef struct ScrJob { struct ScrJob *next; uint32_t frame; unsigned w, h; uint32_t px[]; } ScrJob;
struct DpScrWriter {
    FILE *f; uint32_t every;
    pthread_t th; pthread_mutex_t mu; pthread_cond_t cv;
    ScrJob *head, *tail; size_t queued, max; int stop, busy;
};

double dp_flight_compare_screens(const uint32_t *a, int aw, int ah,
                                 const uint32_t *b, int bw, int bh,
                                 uint8_t tol, uint32_t *diff_px_out,
                                 uint32_t *tot_px_out, double *mae_out) {
    if (!a || !b || aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) {
        if (diff_px_out) *diff_px_out = 0;
        if (tot_px_out) *tot_px_out = 0;
        if (mae_out) *mae_out = 0.0;
        return 0.0;
    }
    const int cw = aw < bw ? aw : bw;
    const int ch = ah < bh ? ah : bh;
    const uint32_t tot = (uint32_t)cw * (uint32_t)ch;
    uint32_t diff = 0;
    uint64_t abs_sum = 0;
    // Sizes that differ by a border (an oracle that pads the visible area, e.g. 352x240 around a 352x224 picture) are
    // compared on their centred common region; only genuinely different geometries (2x hi-res) are resampled.
    const int crop_ok = aw * 5 <= bw * 6 && bw * 5 <= aw * 6 && ah * 5 <= bh * 6 && bh * 5 <= ah * 6;
    if (crop_ok && !(aw == bw && ah == bh)) {
        const int ax0 = (aw - cw) / 2, ay0 = (ah - ch) / 2, bx0 = (bw - cw) / 2, by0 = (bh - ch) / 2;
        for (int y = 0; y < ch; y++) {
            const uint32_t *ra = a + (size_t)(ay0 + y) * aw + ax0;
            const uint32_t *rb = b + (size_t)(by0 + y) * bw + bx0;
            for (int x = 0; x < cw; x++) {
                uint32_t pa = ra[x], pb = rb[x];
                if (pa == pb) continue;
                int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
                int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
                int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
                abs_sum += (uint64_t)(dr + dg + db);
                int mx = dr > dg ? dr : dg;
                if (db > mx) mx = db;
                if (mx > (int)tol) diff++;
            }
        }
    } else if (aw == bw && ah == bh) {
        for (uint32_t i = 0; i < tot; i++) {
            uint32_t pa = a[i], pb = b[i];
            if (pa == pb) continue;
            int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
            int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
            int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
            abs_sum += (uint64_t)(dr + dg + db);
            int mx = dr > dg ? dr : dg;
            if (db > mx) mx = db;
            if (mx > (int)tol) diff++;
        }
    } else {
        for (int y = 0; y < ch; y++) {
            int ya = (int)((int64_t)y * ah / ch);
            int yb = (int)((int64_t)y * bh / ch);
            const uint32_t *ra = a + (size_t)ya * aw;
            const uint32_t *rb = b + (size_t)yb * bw;
            for (int x = 0; x < cw; x++) {
                uint32_t pa = ra[(int)((int64_t)x * aw / cw)];
                uint32_t pb = rb[(int)((int64_t)x * bw / cw)];
                if (pa == pb) continue;
                int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
                int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
                int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
                abs_sum += (uint64_t)(dr + dg + db);
                int mx = dr > dg ? dr : dg;
                if (db > mx) mx = db;
                if (mx > (int)tol) diff++;
            }
        }
    }
    if (diff_px_out) *diff_px_out = diff;
    if (tot_px_out) *tot_px_out = tot;
    if (mae_out) *mae_out = tot ? (double)abs_sum / (3.0 * (double)tot) : 0.0;
    return tot ? 100.0 * (double)diff / (double)tot : 0.0;
}

static void *scr_main(void *arg) {
    DpScrWriter *w = arg;
    pthread_mutex_lock(&w->mu);
    for (;;) {
        while (!w->head && !w->stop) pthread_cond_wait(&w->cv, &w->mu);
        if (!w->head) break;
        ScrJob *j = w->head; w->head = j->next; if (!w->head) w->tail = NULL;
        w->busy = 1;
        pthread_mutex_unlock(&w->mu);
        dp_dsc1_record(w->f, j->frame, j->px, j->w, j->h);
        fflush(w->f);   // a live reader sees each picture as soon as it is complete
        pthread_mutex_lock(&w->mu);
        w->queued -= sizeof *j + (size_t)j->w * j->h * 4; w->busy = 0;
        pthread_cond_broadcast(&w->cv);
        free(j);
    }
    pthread_mutex_unlock(&w->mu);
    return NULL;
}

DpScrWriter *dp_scr_open_env(void) {
    const char *p = getenv("DEEPEEL_SCREEN_OUT");
    if (!p || !*p) return NULL;
    FILE *f = fopen(p, "wb");
    if (!f) return NULL;
    dp_dsc1_magic(f);
    DpScrWriter *w = calloc(1, sizeof *w);
    const char *e = getenv("DEEPEEL_SCREEN_EVERY");
    w->f = f; w->every = e && atoi(e) > 0 ? (uint32_t)atoi(e) : 1; w->max = dp_queue_limit_bytes();
    fflush(f);
    pthread_mutex_init(&w->mu, NULL); pthread_cond_init(&w->cv, NULL);
    if (pthread_create(&w->th, NULL, scr_main, w)) { fclose(f); free(w); return NULL; }
    return w;
}

int dp_scr_wants(const DpScrWriter *w, uint64_t frame) { return w && frame % w->every == 0; }

void dp_scr_put(DpScrWriter *w, uint64_t frame, const uint32_t *px, int width, int height) {
    if (!w || !px || width <= 0 || height <= 0 || width > 0xffff || height > 0xffff) return;
    size_t bytes = sizeof(ScrJob) + (size_t)width * height * 4;
    ScrJob *j = malloc(bytes);
    if (!j) return;
    j->next = NULL; j->frame = (uint32_t)frame; j->w = (unsigned)width; j->h = (unsigned)height;
    memcpy(j->px, px, (size_t)width * height * 4);
    pthread_mutex_lock(&w->mu);
    while (w->queued > w->max) pthread_cond_wait(&w->cv, &w->mu);   // back-pressure only past the limit
    if (w->tail) w->tail->next = j; else w->head = j;
    w->tail = j; w->queued += bytes;
    pthread_cond_broadcast(&w->cv);
    pthread_mutex_unlock(&w->mu);
}

void dp_scr_close(DpScrWriter *w) {
    if (!w) return;
    pthread_mutex_lock(&w->mu); w->stop = 1; pthread_cond_broadcast(&w->cv); pthread_mutex_unlock(&w->mu);
    pthread_join(w->th, NULL);
    pthread_mutex_destroy(&w->mu); pthread_cond_destroy(&w->cv);
    fclose(w->f); free(w);
}

// Cores whose picture is a scaled panel (a handheld LCD target) and oracles at native size meet on the smaller grid:
// every destination pixel is the mean of the source pixels it covers (proportional boxes)
static void box_resample(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        int y0 = y * sh / dh, y1 = (y + 1) * sh / dh; if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; x++) {
            int x0 = x * sw / dw, x1 = (x + 1) * sw / dw; if (x1 <= x0) x1 = x0 + 1;
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { uint32_t p = src[(size_t)j * sw + i]; r += (p >> 16) & 255; g += (p >> 8) & 255; b += p & 255; n++; }
            dst[(size_t)y * dw + x] = (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    }
}

typedef struct { FILE *f; uint32_t frame, w, h; uint16_t *buf; size_t cap; int have; } Rd;

static int rd_next(Rd *r) {
    uint8_t h[8];
    if (fread(h, 1, 8, r->f) != 8) { r->have = 0; return 0; }
    r->frame = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; r->w = h[4] | h[5] << 8; r->h = h[6] | h[7] << 8;
    size_t n = (size_t)r->w * r->h;
    if (n > r->cap) { r->buf = realloc(r->buf, n * 2); r->cap = n; }
    if (fread(r->buf, 2, n, r->f) != n) { r->have = 0; return 0; }
    r->have = 1; return 1;
}

static uint32_t expand(uint16_t v) {   // RGB565 back to 0x00RRGGBB, replicating the high bits into the low ones
    uint32_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

static int rd_open(Rd *r, const char *path) {
    memset(r, 0, sizeof *r);
    r->f = fopen(path, "rb");
    char m[4];
    if (!r->f || fread(m, 1, 4, r->f) != 4 || memcmp(m, "DSC1", 4)) { if (r->f) fclose(r->f); return 0; }
    rd_next(r); return 1;
}

// Palette-invariant comparison: cores of one platform legitimately render the same colour index with different RGB (the NES palette
// above all).  For two pictures of equal size each colour of A is replaced by the colour of B it most often sits on, so only the
// structure of the picture (which pixels share a colour, where the edges are) is compared, not the palette.
typedef struct { uint32_t ca, cb, n; } ColPair;
static int colpair_cmp(const void *x, const void *y) {
    const ColPair *p = x, *q = y;
    if (p->ca != q->ca) return p->ca < q->ca ? -1 : 1;
    if (p->n != q->n) return p->n > q->n ? -1 : 1;
    return p->cb < q->cb ? -1 : p->cb > q->cb;
}
static int cmp64(const void *x, const void *y) { uint64_t p = *(const uint64_t *)x, q = *(const uint64_t *)y; return p < q ? -1 : p > q; }
static void remap_palette(uint32_t *xa, const uint32_t *xb, size_t n) {
    uint64_t *key = malloc(n * sizeof *key); ColPair *pr = malloc(n * sizeof *pr);
    if (!key || !pr) { free(key); free(pr); return; }
    for (size_t i = 0; i < n; i++) key[i] = (uint64_t)xa[i] << 32 | xb[i];
    // count distinct (a,b) pairs: sort the keys, run-length encode
    qsort(key, n, sizeof *key, cmp64);
    size_t np = 0;
    for (size_t i = 0; i < n;) { size_t j = i; while (j < n && key[j] == key[i]) j++; pr[np++] = (ColPair){ (uint32_t)(key[i] >> 32), (uint32_t)key[i], (uint32_t)(j - i) }; i = j; }
    qsort(pr, np, sizeof *pr, colpair_cmp);
    // first entry of each ca is its majority partner; look the colour of each pixel up by bisection
    size_t nu = 0; for (size_t i = 0; i < np; i++) if (!i || pr[i].ca != pr[i - 1].ca) pr[nu++] = pr[i];
    for (size_t i = 0; i < n; i++) {
        size_t lo = 0, hi = nu;
        while (lo < hi) { size_t m = (lo + hi) / 2; if (pr[m].ca < xa[i]) lo = m + 1; else hi = m; }
        if (lo < nu && pr[lo].ca == xa[i]) xa[i] = pr[lo].cb;
    }
    free(key); free(pr);
}

int dp_scr_compare(const char *pa, const char *pb, double threshold, uint8_t tol, DpScrStats *o) {
    memset(o, 0, sizeof *o); o->threshold_pct = threshold; o->tol = tol;
    Rd a, b;
    if (!rd_open(&a, pa)) return 0;
    if (!rd_open(&b, pb)) { fclose(a.f); free(a.buf); return 0; }
    const char *rm = getenv("DEEPEEL_SCREEN_REMAP"); int remap = !(rm && rm[0] == '0');   // 0: compare the RGB values themselves
    uint32_t *xa = NULL, *xb = NULL; size_t cap = 0; uint32_t run = 0; double sum = 0;
    while (a.have && b.have) {
        if (a.frame < b.frame) { rd_next(&a); continue; }
        if (b.frame < a.frame) { rd_next(&b); continue; }
        size_t na = (size_t)a.w * a.h, nb = (size_t)b.w * b.h, nm = na > nb ? na : nb;
        if (nm > cap) { xa = realloc(xa, nm * 4); xb = realloc(xb, nm * 4); cap = nm; }
        for (size_t i = 0; i < na; i++) xa[i] = expand(a.buf[i]);
        for (size_t i = 0; i < nb; i++) xb[i] = expand(b.buf[i]);
        // same width, different height: one side shows the overscan the other crops (NES 256x240 against BizHawk's 256x224):
        // crop the taller picture symmetrically so the rows line up and the comparison stays exact instead of coarse
        uint32_t aw = a.w, ah = a.h, bw = b.w, bh = b.h;
        if (aw == bw && ah != bh) {
            uint32_t d = ah > bh ? ah - bh : bh - ah, top = d / 2;
            if (ah > bh) { memmove(xa, xa + (size_t)top * aw, (size_t)bh * aw * 4); ah = bh; }
            else { memmove(xb, xb + (size_t)top * bw, (size_t)ah * bw * 4); bh = ah; }
        }
        int cw = (int)aw, ch = (int)ah;
        if (aw != bw || ah != bh) {
            o->size_mismatch++; cw = (int)(aw < bw ? aw : bw); ch = (int)(ah < bh ? ah : bh); if (cw > DP_SCR_COARSE_W) cw = DP_SCR_COARSE_W; if (ch > DP_SCR_COARSE_H) ch = DP_SCR_COARSE_H;
            size_t nc = (size_t)cw * ch; uint32_t *ra = malloc(nc * 4), *rb = malloc(nc * 4);
            box_resample(xa, (int)aw, (int)ah, ra, cw, ch); box_resample(xb, (int)bw, (int)bh, rb, cw, ch);
            memcpy(xa, ra, nc * 4); memcpy(xb, rb, nc * 4); free(ra); free(rb);
        }
        if (aw == bw && ah == bh && remap) remap_palette(xa, xb, (size_t)cw * ch);
        uint32_t dpx, tpx; double mae;
        double pct = dp_flight_compare_screens(xa, cw, ch, xb, cw, ch, (aw != bw || ah != bh) && tol < DP_SCR_COARSE_TOL ? DP_SCR_COARSE_TOL : tol, &dpx, &tpx, &mae);
        o->compared++; sum += pct;
        if (pct > o->max_pct) { o->max_pct = pct; o->max_frame = a.frame; }
        int off = pct >= threshold;
        o->last_frame_off = (uint32_t)off;
        if (off) { o->off++; if (!o->first_off) o->first_off = a.frame; if (++run > o->longest_run) o->longest_run = run; } else run = 0;
        rd_next(&a); rd_next(&b);
    }
    o->mean_pct = o->compared ? sum / o->compared : 0;
    fclose(a.f); fclose(b.f); free(a.buf); free(b.buf); free(xa); free(xb);
    return 1;
}

const char *dp_scr_verdict(const DpScrStats *s) {
    if (s->longest_run >= DP_SCR_SUSTAINED_RUN || (s->last_frame_off && s->longest_run >= DP_SCR_TRANSIENT_RUN)) return "diverged";
    if (s->longest_run >= DP_SCR_TRANSIENT_RUN) return "transient";
    return "match";
}
