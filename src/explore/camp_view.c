// camp_view.c: what the campaign's window shows, from a view model (camp_view.h): the coverage map and its figures,
// the worker tiles and the player's picture.  SDL (window, events, pads, fullscreen, filters) belongs to gui/livewin.c.
#define _GNU_SOURCE
#include "camp_view.h"
#include "campaign.h"
#include "view_grid.h"
#include "state_id.h"
#include "camp_trace.h"
#include "core.h"
#include "xpose.h"
#include "../core/dpmachine.h"
#include "../report/report.h"
#include "../gui/logpanel.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include "compat/proc.h"
#else
#define DP_MTIME_NS(st) ((long long)(st).st_mtim.tv_sec * 1000000000LL + (st).st_mtim.tv_nsec)
#endif

// Each ROM byte counts once.  Observed while running: code (executed by a natural path), else data (read, copied,
// decompressed).  Proven without running: code reached by direct transfers from executed code.  Suspect: forced (only
// executed on a forced or fabricated path), code (probable walk, inferred), data (inferred data, tables), padding
// (filler runs and the gaps against them).  known = observed, proven and other versions; classified adds the suspects.
CovStats camp_union_stats(const Union *un) {
    CovStats c = { 0 };
    for (size_t i = 0; i < un->n; i++) {
        uint8_t f = __atomic_load_n(&un->u[i], __ATOMIC_RELAXED), in = un->inf[i];
        if (f & DP_CORE_NATURAL) c.code++;
        else if (f & (DP_CORE_COPIED | DP_CORE_COMPRESSED | DP_CORE_DATA)) c.data++;
        else if (f & DP_CORE_STATIC) c.proven++;
        else if (un->xpo && un->xpo[i] == DP_XPOSE_CODE) c.xcode++;
        else if (un->xpo && un->xpo[i] == DP_XPOSE_DATA) c.xdata++;
        else if (f & DP_CORE_FORCED) c.forced++;
        else if (un->prov[i] || in == DP_MAP_INF_CODE) c.scode++;
        else if (in == DP_MAP_PAD || in == DP_MAP_INF_PAD) c.pad++;
        else if (in) c.sdata++;
    }
    c.known = c.code + c.data + c.proven + c.xcode + c.xdata;
    c.classified = c.known + c.forced + c.scode + c.sdata + c.pad;
    return c;
}
void camp_read_phase(Task *t) {
    if (!t->lfr[0]) return;
    char p[1160], ph[12]; snprintf(p, sizeof p, "%s.st", t->lfr);
    FILE *f = fopen(p, "r"); unsigned a, b; size_t q;
    if (!f) return;
    if (fscanf(f, "%11s %u %u %zu", ph, &a, &b, &q) == 4) { memcpy(t->ph, ph, sizeof ph); t->rnd_done = a; t->rnd_total = b; t->queued = q; }
    fclose(f);
}
// the main tile's progress block: one line per technique (grey: nothing yet, white: running, green: all done)
static void draw_phases(DpCanvas *c, int y, const Stack *s) {
    Task *tk = s->tk;
    size_t mt = 0, md = 0, mr = 0, ms = 0, ar = 0, bt = 0, bd = 0, br = 0, q = 0, fp = 0, sta = 0;
    size_t reserved = 0, scouts = 0;
    size_t run[STACK_TECHS] = { 0 }, wait[STACK_TECHS] = { 0 };
    for (size_t i = 0; i < s->nt; i++) {
        Task *t = &tk[i]; int on = running_task(t), att = on && !strcmp(t->ph, "attract");
        if (t->kind == K_SCOUT) { scouts += on; continue; }
        if (t->kind == K_MOVIE) { mt++; md += t->done && !t->cut; mr += on && !att; ar += att; ms += t->stalled; }
        else if (t->kind == K_BOOT) { bt++; bd += t->done; br += on; }
        else {
            const int k = t->kind == K_RANDOM ? 0 : t->kind == K_SPLICE ? 1 : t->kind == K_IDLE ? 3 : 2;
            run[k] += on; wait[k] += !t->pid && !t->done && !t->target_only;
            reserved += t->target_only && !t->pid && !t->done;
            if (!on) continue;
            if (k == 2) { fp += t->paused; q += t->queued; sta += !strcmp(t->ph, "static"); }
        }
    }
    enum { WAIT = 0, RUN = 1, DONE = 2 };
    static const uint32_t col[3] = { 0xff808088u, 0xffffffffu, 0xff80e090u };
    char l[200];
    snprintf(l, sizeof l, "TAS        %zu/%zu done, %zu running, %zu stagnation", md, mt, mr, ms);
    dp_canvas_text(c, 2, y, l, 1, col[mr ? RUN : md == mt && mt ? DONE : WAIT]);
    snprintf(l, sizeof l, "attract    boot %s, %zu after a movie", br ? "running" : bd == bt ? "done" : "waiting", ar);
    dp_canvas_text(c, 2, y + 10, l, 1, col[br || ar ? RUN : bd == bt ? DONE : WAIT]);
    static const char *const name[2] = { "random ", "splices" };
    for (int k = 0; k < 2; k++) {
        snprintf(l, sizeof l, "%s    %zu running, %llu done, %zu queued", name[k], run[k], s->played[k], wait[k]);
        dp_canvas_text(c, 2, y + 20 + 10 * k, l, 1, col[run[k] ? RUN : WAIT]);
    }
    snprintf(l, sizeof l, "forks      %zu running, %zu paused (disk), %llu done, %zu queued", run[2] - fp, fp, s->played[2], wait[2]);
    dp_canvas_text(c, 2, y + 40, l, 1, col[run[2] ? RUN : WAIT]);
    snprintf(l, sizeof l, "states     %zu queued in the running forks, %zu closing", q, sta);
    dp_canvas_text(c, 2, y + 50, l, 1, col[run[2] ? RUN : WAIT]);
    snprintf(l, sizeof l, "idle       %zu running, %llu done, %zu queued | %zu target reserve | scout %zu",
             run[3], s->played[3], wait[3], reserved, scouts);
    dp_canvas_text(c, 2, y + 60, l, 1, col[run[3] || scouts ? RUN : WAIT]);
}

static void draw_log(DpCanvas *c, int x, int y, int width) {
    const int cw = dp_canvas_text_w("M", 1);
    const int fit = cw > 0 ? width / cw : 0;
    const unsigned n = dp_log_count(), first = n > LOG_LINES ? n - LOG_LINES : 0;
    for (unsigned i = first; i < n; i++) {
        char l[DP_LOG_LINE_MAX];
        if (!dp_log_get(i, l, sizeof l)) break;
        if (fit >= 0 && fit < (int)sizeof l) l[fit] = 0;
        dp_canvas_text(c, x, y + (int)(i - first) * 10, l, 1, 0xffa8b0a8u);
    }
}

static int read_live_frame(const char *path, LiveFrame *lf) {
    lf->source = NULL;
    FILE *f = fopen(path, "rb"); uint32_t hd[2]; if (!f) return 0;
    int ok = fread(hd, 4, 2, f) == 2 && hd[0] && hd[1] && hd[0] <= DP_PICTURE_MAX && hd[1] <= DP_PICTURE_MAX / hd[0] && fread(&lf->frame, 8, 1, f) == 1 && fread(&lf->total, 4, 1, f) == 1;
    if (ok) {
        size_t count = (size_t)hd[0] * hd[1];
        if (!lf->px || count != (size_t)lf->w * lf->h) {
            free(lf->px);
            lf->px = malloc(count * sizeof *lf->px);
        }
        lf->w = hd[0]; lf->h = hd[1];
        ok = lf->px && fread(lf->px, sizeof *lf->px, count, f) == count;

    }
    fclose(f); return ok;
}
void camp_close_screen(Task *t) {
    live_unmap(t->screen, t->screen_owner);
    t->screen = NULL;
    t->screen_owner = 0;
}
int camp_read_tile(Task *t, LiveFrame *lf) {
    DpLiveBuffer *b = t->screen;
    if (!b) return read_live_frame(t->lfr, lf);
    if (!live_claim(b)) return lf->source == b && lf->px;
    if (!b->ready) {
        live_release(b);
        return read_live_frame(t->lfr, lf);
    }
    const uint32_t w = b->w, h = b->h;   // the writer is another process: bound what it says before copying
    if ((lf->px && lf->source == b && lf->pid == (long)t->pid && lf->seq == b->seq) ||
        !w || !h || (uint64_t)w * h > DP_PICTURE_MAX) {
        live_release(b);
        return lf->source == b && lf->px;
    }
    if (!lf->px || lf->w != w || lf->h != h) {
        free(lf->px);
        lf->px = malloc((size_t)w * h * sizeof *lf->px);
    }
    if (lf->px) {
        lf->source = b;
        lf->seq = b->seq; lf->pid = (long)t->pid;
        lf->w = w; lf->h = h;
        lf->frame = b->frame; lf->total = b->total;
        memcpy(lf->px, b->pixels, (size_t)w * h * sizeof *lf->px);
    }
    live_release(b);
    return lf->px != NULL;
}
double camp_mono_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6; }
// emulated frames per second of a child, from the frame counter it publishes, averaged over one second
static unsigned live_fps(Task *t, uint64_t frame) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); double now = (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    if (!t->fps_t || frame < t->fps_frame) { t->fps_t = now; t->fps_frame = frame; t->fps = 0; }
    else if (now - t->fps_t >= 1.0) { t->fps = (unsigned)((double)(frame - t->fps_frame) / (now - t->fps_t) + 0.5); t->fps_t = now; t->fps_frame = frame; }
    return t->fps;
}
// The rate part of a tile caption. A picture whose frame counter stopped says for how long, so that an old image
// is not read as a running one; "wait" is a child that has published nothing yet, "paused" one the campaign suspended.
static const char *live_rate(Task *t, const LiveFrame *lf, const char *unit, char *buf, size_t n) {
    if (t->paused) { t->moved_ms = 0; t->fps_t = 0; return "paused"; }   // both measures start again on resume
    if (!lf->px) return "wait";
    const unsigned fps = live_fps(t, lf->frame);
    const double now = camp_mono_ms();
    if (!t->moved_ms || lf->frame != t->moved_frame) { t->moved_ms = now; t->moved_frame = lf->frame; }
    const double still = (now - t->moved_ms) / 1000.0;
    if (still >= 3.0) snprintf(buf, n, "still %.0fs", still);
    else snprintf(buf, n, "%u%s", fps, unit);
    return buf;
}
// Coverage map renderer: the stats pass and the map pixels (a walk of the whole ROM) run in their own thread, so the
// window thread only copies the last finished image.  Re-run when the union moved, the size changed, or every 5 s.
static pthread_t g_map_th; static int g_map_on;
static struct { pthread_mutex_t mu; DpCanvas *done; CovStats cs; size_t block, classified; int have, want_w, want_h, want_map; int stop; } g_map = { .mu = PTHREAD_MUTEX_INITIALIZER };
static void *map_render_main(void *arg) {
    const Union *un = arg; uint64_t rev = ~0ull; int lw = 0, lh = 0; time_t last = 0;
    while (!__atomic_load_n(&g_map.stop, __ATOMIC_RELAXED)) {
        usleep(200000);
        if (!un->n) continue;
        pthread_mutex_lock(&g_map.mu); int w = g_map.want_w, h = g_map.want_h, mp = g_map.want_map; pthread_mutex_unlock(&g_map.mu);
        time_t now = time(NULL); uint64_t r = __atomic_load_n(&un->revision, __ATOMIC_RELAXED);
        if (r == rev && w == lw && h == lh && now - last < 5) continue;
        if (now - last < 1 && w == lw && h == lh) continue;
        const double render0 = dp_trace_ms();
        CovStats cs = camp_union_stats(un); size_t block = 0; DpCanvas *c = NULL;
        if (mp > 0 && w > 0 && h > 0 && (c = dp_canvas_new(w, h, 0xff15151au))) block = dp_canvas_covmap(c, 0, 0, mp, mp, un->u, un->n, 0x4000, un->inf, un->prov, un->xpo);
        pthread_mutex_lock(&g_map.mu);
        if (c) { dp_canvas_free(g_map.done); g_map.done = c; }
        g_map.cs = cs; g_map.block = block; g_map.classified = cs.classified; g_map.have = 1;
        pthread_mutex_unlock(&g_map.mu);
        dp_trace_span("map_render", render0, 0.0);
        rev = r; lw = w; lh = h; last = now;
    }
    return NULL;
}
static int g_play_btn_x = -1, g_play_btn_y = -1;
static CampTile play_hits[64 * CAMP_QUADRANTS];
static size_t play_count;
// Captions use the shared fixed-width font. Keep the two-pixel margins.
static void tile_caption(DpCanvas *c, int x, int y, int width, char *line, uint32_t color) {
    if (width <= 4) return;
    size_t limit = (size_t)((width - 4) / dp_canvas_text_w("M", 1));
    if (strlen(line) > limit) {
        line[limit] = 0;
        if (limit >= 3) memcpy(line + limit - 3, "...", 3);
    }
    dp_canvas_text(c, x, y, line, 1, color);
}
// A caption under a tile, at the cadence of text (hover lines and the map detail answer the pointer at once instead).
static void held_caption(DpCanvas *c, DpTextHold *h, const void *owner, int x, int y, int width, const char *line, uint32_t color) {
    char shown[192];
    snprintf(shown, sizeof shown, "%s", dp_text_hold(h, owner, line, camp_mono_ms(), CAMP_TEXT_MS));
    tile_caption(c, x, y, width, shown, color);
}
// The state Play would start from for this task: its newest snapshot, else the one it was launched from.
// `why`: set when a newer state was passed over because it was made with another machine.
int camp_task_state(const Task *t, char *out, size_t cap, unsigned long long *frame_out, time_t *when, const char **why) {
    out[0] = 0;
    if (why) *why = NULL;
    char dir[1200];
    snprintf(dir, sizeof dir, "%s/snaps", t->dir);
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *entry;
        long long latest = -1;
        while ((entry = readdir(d))) {
            const char *file = entry->d_name;
            unsigned long long frame;
            const char *ext = strrchr(file, '.');
            if (!ext || strcmp(ext, ".state") ||
                (sscanf(file, "s%llu", &frame) != 1 && sscanf(file, "d%*u-%*u-%llu", &frame) != 1)) continue;
            char path[1400]; struct stat st;
            if (snprintf(path, sizeof path, "%s/%s", dir, file) >= (int)sizeof path ||
                stat(path, &st) || st.st_size <= 0 || DP_MTIME_NS(st) <= latest) continue;
            const char *no = state_id_refusal(path, NULL, NULL);
            if (no) { if (why) *why = no; continue; }
            latest = DP_MTIME_NS(st);
            snprintf(out, cap, "%s", path);
            *frame_out = frame;
            if (when) *when = st.st_mtime;
        }
        closedir(d);
    }
    struct stat st;
    const char *no = !out[0] && t->snap[0] ? state_id_refusal(t->snap, NULL, NULL) : NULL;
    if (no && why) *why = no;
    if (!out[0] && t->snap[0] && !no && !stat(t->snap, &st)) {
        snprintf(out, cap, "%s", t->snap);
        *frame_out = t->frame;
        if (when) *when = st.st_mtime;
    }
    return out[0] != 0;
}

// The map's square under the pointer, said in words (the map's colours are not needed to read it); a click pins it.
static struct { int x, y, side; size_t n, lo, hi; } g_mapv;
static void map_detail(DpCanvas *c, const Union *un, int w) {
    int x, y; size_t lo = g_mapv.lo, hi = g_mapv.hi, a, b;
    if (dp_livewin_hover(&x, &y) && dp_canvas_covmap_hit(un->n, 0x4000, g_mapv.side, g_mapv.side, x - g_mapv.x, y - g_mapv.y, &a, &b)) { lo = a; hi = b; }
    if (!hi || hi > un->n) return;
    const Union part = { .u = un->u + lo, .n = hi - lo, .inf = un->inf + lo, .prov = un->prov + lo, .xpo = un->xpo ? un->xpo + lo : NULL };
    const CovStats s = camp_union_stats(&part);
    const struct { const char *name; size_t v; } f[] = { { "code", s.code }, { "data", s.data }, { "proven", s.proven }, { "suspect code", s.scode },
        { "suspect data", s.sdata }, { "padding", s.pad }, { "other versions", s.xcode + s.xdata }, { "unseen", part.n - s.classified } };
    char l[240]; int k = snprintf(l, sizeof l, "0x%06zX-0x%06zX:", lo, hi - 1);
    for (size_t i = 0; i < sizeof f / sizeof *f && k < (int)sizeof l; i++) if (f[i].v) k += snprintf(l + k, sizeof l - (size_t)k, " %s %zu", f[i].name, f[i].v);
    dp_canvas_rect(c, g_mapv.x, g_mapv.y, w, 11, 0xff000000u);
    tile_caption(c, g_mapv.x + 2, g_mapv.y + 2, w, l, 0xffffd060u);
}

// What a click on the tile under the pointer would do, drawn at its top.
static void hover_line(DpCanvas *c, const Movie *mv, size_t nm) {
    int x, y;
    if (!dp_livewin_hover(&x, &y)) return;
    for (size_t i = 0; i < play_count; i++) {
        const CampTile *r = &play_hits[i];
        if (x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + r->h) continue;
        const Task *t = r->task;
        char l[64], path[1400]; unsigned long long frame = 0; time_t when = 0;
        if ((size_t)t->movie < nm && mv[t->movie].rom[0]) snprintf(l, sizeof l, "other ROM: no play");
        else {
            const char *why = NULL; DpStateId id;
            if (camp_task_state(t, path, sizeof path, &frame, &when, &why)) {
                state_id_refusal(path, NULL, &id);
                snprintf(l, sizeof l, "play f%llu, %lds old%s%s", frame, (long)(time(NULL) - when),
                         !id.verified ? ", unverified" : strcmp(id.version, DEEPEEL_VERSION) ? ", v" : "",
                         id.verified && strcmp(id.version, DEEPEEL_VERSION) ? id.version : "");
            }
            else if (why) snprintf(l, sizeof l, "state refused: %s", why);
            else snprintf(l, sizeof l, "no state yet");
        }
        dp_canvas_rect(c, r->x, r->y, r->w, 11, 0xff000000u);
        tile_caption(c, r->x + 2, r->y + 2, r->w, l, 0xffffd060u);
        return;
    }
}

DpLiveWinStatus camp_view_grid(const CampGridView *v, uint32_t *sw, uint32_t *sh_) {
    const Union *un = v->un; const char *name = v->name; const time_t t_start = v->started; const Stack *stk = v->stack;
    const Movie *mv = v->movies; const size_t nm = v->nmovies; const long cap = v->cap;
    Task *const tk = stk->tk; const size_t nt = stk->nt;
    enum { COVINFO = 130 + LOG_LINES * 10 + 4, GAP = 4, TILES = 64, TEXTW = 400 };   // COVINFO: the four text lines and the phases
    typedef struct { Task *film, *q[CAMP_QUADRANTS]; } Tile;
    static LiveFrame lf[TILES][CAMP_QUADRANTS]; static Tile tl[TILES]; size_t ns = 0;
    unsigned active = 0;
    // Collect films first in display order and track the high-water mark
    // of worker slots in the same pass as phase updates.
    static size_t slot_high;
    static LiveFrame by_slot[TILES * CAMP_QUADRANTS], by_film[TILES]; static const Task *film_of[TILES];
    for (size_t i = 0; i < nt; i++) {
        Task *t = &tk[i];
        if (!running_task(t)) continue;
        const double phase0 = dp_trace_ms();
        camp_read_phase(t);
        dp_trace_span("read_phase", phase0, 1.0);
        active += !t->paused;
        if (is_film(t)) {
            if (ns < TILES) tl[ns++] = (Tile){ .film = t };
        } else if (t->slot >= 0 && (size_t)t->slot >= slot_high) {
            slot_high = (size_t)t->slot + 1;
        }
    }
    const size_t first = ns, nq = (slot_high + CAMP_QUADRANTS - 1) / CAMP_QUADRANTS;
    for (size_t k = 0; k < nq && ns < TILES; k++) memset(&tl[ns++], 0, sizeof tl[0]);
    for (size_t i = 0; i < nt; i++) {
        Task *t = &tk[i]; if (!running_task(t) || is_film(t)) continue;
        if (t->slot >= 0 && first + (size_t)t->slot / CAMP_QUADRANTS < ns) tl[first + (size_t)t->slot / CAMP_QUADRANTS].q[t->slot % CAMP_QUADRANTS] = t;
    }
    for (size_t k = 0; k < ns; k++) for (int j = 0; j < CAMP_QUADRANTS; j++) {
        Task *t = tl[k].film ? (j ? NULL : tl[k].film) : tl[k].q[j];
        LiveFrame *kept = NULL;
        if (tl[k].film) {   // a film's picture follows its task
            if (!j) {
                size_t e = TILES;
                for (size_t v = 0; v < TILES && e == TILES; v++) if (film_of[v] == t) e = v;
                for (size_t v = 0; v < TILES && e == TILES; v++) if (!film_of[v] || !running_task(film_of[v])) { e = v; film_of[v] = t; free(by_film[v].px); by_film[v] = (LiveFrame){0}; }
                if (e < TILES) kept = &by_film[e];
            }
        } else if ((k - first) * CAMP_QUADRANTS + (size_t)j < TILES * CAMP_QUADRANTS) kept = &by_slot[(k - first) * CAMP_QUADRANTS + (size_t)j];
        if (t && kept) {   // a failed read leaves the last picture
            const double read0 = dp_trace_ms();
            if (camp_read_tile(t, kept) && !t->shown) {
                t->shown = 1;
                dp_trace("first_image", "\"pid\":%d,\"slot\":%d,\"ms\":%.3f", (int)t->pid, t->slot, dp_trace_ms() - t->launched_ms);
            }
            dp_trace_span("read_tile", read0, 1.0);
        }
        lf[k][j] = kept ? *kept : (LiveFrame){0};   // borrowed: the pixels belong to by_slot / by_film
        if (!*sw && lf[k][j].px) { *sw = lf[k][j].w; *sh_ = lf[k][j].h; }
    }
    static DpGridHold hold;
    const size_t lns = dp_grid_hold(&hold, ns, time(NULL), CAMP_LAYOUT_HOLD_SECS);   // tiles the layout makes room for
    int film_tiles = 0; for (size_t k = 0; k < ns; k++) film_tiles |= tl[k].film != NULL;
    const int INFO = film_tiles ? 32 : 13;   // text under a tile: three lines for a movie tile, one for the others
    int aw, ah; const int imposed = dp_livewin_area(&aw, &ah);
    const DpGrid g = dp_grid_layout(&(DpGridIn){ .area_w = aw, .area_h = ah, .imposed = imposed, .screen_w = *sw ? (int)*sw : 160,
        .screen_h = *sh_ ? (int)*sh_ : 144, .tiles = lns, .info_h = INFO, .gap = GAP, .cover_h = COVINFO, .text_w = TEXTW, .rom = un->n });
    const int ctw = g.tile_w, cth = g.tile_h, cw = g.cell_w, chh = g.cell_h, mapw = g.map_w, maph = g.map_h, rows = g.rows, cols = g.cols;
    int cwid = mapw, chei = maph + COVINFO;
    DpCanvas *c = dp_livewin_canvas(imposed ? aw : cwid + cols * cw + 2 * GAP, imposed ? ah : chei + 2 * GAP, 0xff15151au, 0); if (!c) return DP_LIVEWIN_UNAVAILABLE;
    // coverage tile: the map is rendered by map_render_main; here only its last image is copied and the text drawn
    int cx = GAP, cy = GAP;
    char l[200];
    const double map_wait = dp_trace_ms();
    pthread_mutex_lock(&g_map.mu);
    dp_trace_span("wait_map", map_wait, 1.0);
    g_map.want_w = cwid; g_map.want_h = chei; g_map.want_map = maph;
    if (g_map.done && g_map.done->w == cwid && g_map.done->h == chei)
        dp_canvas_tile(c, cx, cy, cwid, chei, g_map.done->px, cwid, chei);
    CovStats cs = g_map.cs; size_t block = g_map.block; int have = g_map.have;
    pthread_mutex_unlock(&g_map.mu);
    static DpTextHold head;
    g_mapv.x = cx; g_mapv.y = cy; g_mapv.side = maph; g_mapv.n = un->n;
    if (have) {
        double pc = un->n ? 100.0 / (double)un->n : 0.0; long el = (long)(time(NULL) - t_start); int ty0 = cy + chei - COVINFO;
        snprintf(l, sizeof l, "%s  %02ld:%02ld:%02ld  known %.1f%%", name, el / 3600, el / 60 % 60, el % 60, cs.known * pc);
        dp_canvas_text(c, cx + 2, ty0 + 3, dp_text_hold(&head, name, l, camp_mono_ms(), CAMP_TEXT_MS), 1, 0xff80e090u);
        // the text carries the map's colours: each figure is drawn in the colour of its squares
        const struct { int y; const char *fmt; uint32_t col; double v; } seg[] = {
            {13, "code %.1f%%", 0xff5a8ff0u, cs.code * pc}, {13, "data %.1f%%", 0xff50c060u, cs.data * pc}, {13, "proven static %.1f%%", 0xff9cc4f0u, cs.proven * pc},
            {23, "suspect code %.1f%%", 0xffe09038u, cs.scode * pc}, {23, "data %.1f%%", 0xffe0d040u, cs.sdata * pc}, {23, "padding %.1f%%", 0xff9a9aa2u, cs.pad * pc},
            {33, "other versions: code %.1f%%", 0xffb878e8u, cs.xcode * pc}, {33, "data %.1f%%", 0xff40b8a8u, cs.xdata * pc} };
        int sx = cx + 2, sy = -1;
        for (size_t q = 0; q < sizeof seg / sizeof seg[0]; q++) {
            if (seg[q].y != sy) { sy = seg[q].y; sx = cx + 2; if (sy == 33) { snprintf(l, sizeof l, "workers %u/%ld | ", active, cap); dp_canvas_text(c, sx, ty0 + sy, l, 1, 0xffc8c8d0u); sx += dp_canvas_text_w(l, 1); } }
            snprintf(l, sizeof l, seg[q].fmt, seg[q].v); dp_canvas_text(c, sx, ty0 + seg[q].y, l, 1, seg[q].col); sx += dp_canvas_text_w(l, 1) + 8;
            if (q == 5) { snprintf(l, sizeof l, "| 1 square %zu B", block); dp_canvas_text(c, sx, ty0 + 23, l, 1, 0xffc8c8d0u); }
        }
        draw_phases(c, ty0 + 46, stk);
        draw_log(c, cx + 2, ty0 + 134, cwid - 4);
    }
    int phase_y = cy + chei - COVINFO + 118;
    dp_canvas_rect(c, cx, phase_y, cwid, 13, v->busy ? 0xff473719u : 0xff213044u);
    dp_canvas_text(c, cx + 2, phase_y + 3, v->phase, 1, v->busy ? 0xffffd060u : 0xff96c8ffu);
    play_count = 0;
    static DpTextHold said[TILES][CAMP_QUADRANTS + 2];   // a film tile has three lines, a group tile one a quadrant
    // the group tiles
    for (size_t k = 0; k < ns; ) {
        int tx = 2 * GAP + cwid + (int)(k / (size_t)rows) * cw, ty = GAP + (int)(k % (size_t)rows) * chh, tw = ctw, th = cth;
        Tile *g = &tl[k]; LiveFrame *f = lf[k]; k++;
        dp_canvas_rect(c, tx, ty, tw, th + INFO, 0xff0c0c10u);
        if (g->film) {   // the movie, or an attract run (no input): a full screen
            play_hits[play_count++] = (CampTile){tx, ty, tw, th, g->film};
            Task *t = g->film; int att = !strcmp(t->ph, "attract");
            const char *b = "power-on"; if (t->movie < (int)nm) { b = strrchr(mv[t->movie].path, '/'); b = b ? b + 1 : mv[t->movie].path; }
            if (f[0].px) dp_canvas_tile(c, tx, ty, tw, th, f[0].px, (int)f[0].w, (int)f[0].h);
            unsigned long long fr = f[0].px ? (unsigned long long)f[0].frame : 0; char rbuf[24]; const char *rate = live_rate(t, &f[0], " fps", rbuf, sizeof rbuf);
            DpTextHold *h = said[k - 1];
            snprintf(l, sizeof l, "%.40s", b); tile_caption(c, tx + 2, ty + th + 3, tw, l, 0xffc8c8d0u);
            if (t->kind == K_BOOT) snprintf(l, sizeof l, "attract (no input)  frame %llu  %s", fr, rate);
            else if (att) snprintf(l, sizeof l, "movie over, no input  frame %llu  %s", fr, rate);
            else snprintf(l, sizeof l, "%llu/%u  %u%%  %s", fr, mv[t->movie].frames, mv[t->movie].frames ? (unsigned)(100ull * fr / mv[t->movie].frames) : 0u, rate);
            held_caption(c, &h[0], t, tx + 2, ty + th + 13, tw, l, 0xff96c8ffu);
            if (t->kind == K_MOVIE) { snprintf(l, sizeof l, "source: %.24s%s", mv[t->movie].emu, mv[t->movie].rom[0] ? " | on its own ROM" : ""); tile_caption(c, tx + 2, ty + th + 23, tw, l, 0xffd0b060u); }
            continue;
        }
        int hw = CAMP_QUADRANTS > 1 ? tw / 2 : tw, hh = CAMP_QUADRANTS > 1 ? th / 2 : th;
        for (int j = 0; j < CAMP_QUADRANTS; j++) {
            Task *t = g->q[j];
            if (f[j].px) dp_canvas_tile(c, tx + (j & 1) * hw, ty + (j >> 1) * hh, hw, hh, f[j].px, (int)f[j].w, (int)f[j].h);
            if (!t) continue;
            play_hits[play_count++] = (CampTile){tx + (j & 1) * hw, ty + (j >> 1) * hh, hw, hh, t};
            char from[24]; if (t->snap[0]) snprintf(from, sizeof from, "%u", t->frame); else snprintf(from, sizeof from, "boot");
            if (t->pass) snprintf(from + strlen(from), sizeof from - strlen(from), " p%u", t->pass + 1);
            char rbuf[24]; const char *rate = live_rate(t, &f[j], "f", rbuf, sizeof rbuf);
            if (t->kind == K_SCOUT)
                snprintf(l, sizeof l, "scout %lds %s", (long)(time(NULL) - t->t0), rate);
            else if (t->targeting)
                snprintf(l, sizeof l, "%s @%zx %s", t->kind == K_FORK ? "fork" : t->kind == K_SPLICE ? "film" : t->kind == K_IDLE ? "idle" : "rand",
                         (t->target - 1) * CAMP_TARGET_BLOCK, rate);
            else if (t->kind == K_FORK) snprintf(l, sizeof l, "fork %s %zuq %s", from, t->queued, rate);
            else if (t->kind == K_IDLE) snprintf(l, sizeof l, "idle %s %s", from, rate);
            else snprintf(l, sizeof l, "%s %s %u/%u %s", t->kind == K_SPLICE ? "film" : "rand", from, t->rnd_done < t->rnd_total ? t->rnd_done + 1 : t->rnd_done, t->rnd_total, rate);
            held_caption(c, &said[k - 1][j], t, tx + 2 + (j & 1) * hw, ty + th + 3 + (j >> 1) * 10, hw, l, t->targeting ? 0xffe6a8ffu : t->kind == K_SPLICE ? 0xff96ffc8u : t->kind == K_FORK ? 0xffffc896u : 0xffc8c8d0u);
        }
    }
    {   // the play button, top right: switches to the player view
        const int bx = c->w - 30, by = 4;
        dp_canvas_rect(c, bx, by, 26, 16, 0xff2c5a2cu);
        for (int i = 0; i < 6; i++) dp_canvas_rect(c, bx + 9 + i, by + 3 + i, 1, 10 - 2 * i, 0xffe0e0e8u);
        g_play_btn_x = bx; g_play_btn_y = by;
    }
    hover_line(c, mv, nm);
    map_detail(c, un, mapw);
    DpLiveWinStatus status = dp_livewin_show(c, "deepeel - live coverage");
    dp_canvas_free(c);
    return status;
}

void camp_map_start(const Union *un) { g_map.stop = 0; g_map_on = pthread_create(&g_map_th, NULL, map_render_main, (void *)un) == 0; }
void camp_map_stop(void) {
    if (!g_map_on) return;
    __atomic_store_n(&g_map.stop, 1, __ATOMIC_RELAXED); pthread_join(g_map_th, NULL); g_map_on = 0;
}
size_t camp_map_classified(void) { pthread_mutex_lock(&g_map.mu); const size_t n = g_map.classified; pthread_mutex_unlock(&g_map.mu); return n; }
size_t camp_map_code(void) { pthread_mutex_lock(&g_map.mu); const size_t n = g_map.cs.code; pthread_mutex_unlock(&g_map.mu); return n; }
size_t camp_view_tiles(void) { return play_count; }
const CampTile *camp_view_tile(size_t i) { return &play_hits[i]; }
int camp_view_play_button(int *x, int *y) {
    if (g_play_btn_x < 0) return 0;
    *x = g_play_btn_x; *y = g_play_btn_y; return 1;
}
int camp_view_map_click(int x, int y) {
    size_t lo, hi;
    if (!dp_canvas_covmap_hit(g_mapv.n, 0x4000, g_mapv.side, g_mapv.side, x - g_mapv.x, y - g_mapv.y, &lo, &hi)) return 0;
    const int same = lo == g_mapv.lo && hi == g_mapv.hi;   // clicked again: unpinned
    g_mapv.lo = same ? 0 : lo; g_mapv.hi = same ? 0 : hi;
    return 1;
}
// Page Up/Down: the pinned square moves to the previous or next one (the map without a mouse).
void camp_view_map_page(int step) {
    size_t lo = 0, hi = 0;
    for (int y = 0; y < g_mapv.side && !hi; y++)   // the first square drawn gives the size of all of them
        for (int x = 0; x < g_mapv.side; x++)
            if (dp_canvas_covmap_hit(g_mapv.n, 0x4000, g_mapv.side, g_mapv.side, x, y, &lo, &hi)) break;
    const size_t size = hi - lo, n = g_mapv.n;
    if (!size || !n) return;
    const size_t count = (n + size - 1) / size;
    size_t at = g_mapv.hi ? g_mapv.lo / size : step > 0 ? count - 1 : 0;
    at = (at + count + (size_t)(ptrdiff_t)step) % count;
    g_mapv.lo = at * size; g_mapv.hi = g_mapv.lo + size < n ? g_mapv.lo + size : n;
}

// The player's picture: the machine's screen between the two arrows, the buttons and the status under it.
int camp_view_play(const CampPlayView *v) {
    enum { AW = DP_PLAYWIN_ARROW_W, FOOT = DP_PLAYWIN_FOOT };
    const int ready = v->frame != NULL;
    int w = ready ? (int)v->frame->w : 240, h = ready ? (int)v->frame->h : 144;
    if (w < 240) w = 240;
    DpCanvas *c = dp_livewin_canvas(w + 2 * AW, h + FOOT, 0xff15151au, 1);
    if (!c) return -1;
    if (ready) dp_canvas_tile(c, AW, 0, w, h, v->frame->px, (int)v->frame->w, (int)v->frame->h);
    else dp_canvas_text(c, AW, h / 2, v->alive ? "Starting..." : v->refused ? "State refused by this machine: Origin or another snapshot." : "Player stopped. Esc to return.", 1, 0xffffd060u);
    const int cy = h / 2;
    for (int i = 0; i < 10; i++) {   // the arrows: a triangle on each side, dim when there is nowhere to go
        const uint32_t col = v->snaps > 1 ? 0xff96c8ffu : 0xff505058u;
        dp_canvas_rect(c, 6 + i, cy - i, 1, 2 * i + 1, col);                              // left: the tip is on the left
        dp_canvas_rect(c, w + 2 * AW - 7 - i, cy - i, 1, 2 * i + 1, col);   // right: the tip is on the right
    }
    char l[200], l2[200];
    snprintf(l, sizeof l, "%.22s", v->name);
    snprintf(l2, sizeof l2, "f%llu %.1ffps x%.2f ui%.0f", (unsigned long long)(v->frame ? v->frame->frame : v->last_frame), v->emu, v->emu * v->frame_ns * 1e-9, v->ui);
    dp_canvas_text(c, 2, h + 12, l2, 1, 0xff9fd89fu);
    {   // the buttons: load (a folder), save (a floppy), mute (a speaker, crossed out when muted)
        const int bx = c->w - 3 * DP_PLAYWIN_BTN_W, by = h + 1; const uint32_t ink = 0xffd8d8e0u, dim = 0xff70707cu;
        dp_canvas_rect(c, bx + 3, by + 3, 5, 2, ink); dp_canvas_rect(c, bx + 3, by + 5, 12, 6, ink);   // load
        dp_canvas_rect(c, bx + 5, by + 7, 8, 2, 0xff15151au);
        dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 3, by + 2, 11, 10, ink); dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 5, by + 2, 6, 4, 0xff15151au);   // save
        dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 5, by + 8, 7, 4, 0xff15151au);
        const int sx = bx + 2 * DP_PLAYWIN_BTN_W + 3; const uint32_t sc = v->mute ? dim : ink;   // mute
        dp_canvas_rect(c, sx, by + 5, 3, 4, sc); dp_canvas_rect(c, sx + 3, by + 3, 2, 8, sc); dp_canvas_rect(c, sx + 5, by + 1, 2, 12, sc);
        if (v->mute) for (int i = 0; i < 6; i++) { dp_canvas_rect(c, sx + 8 + i, by + 3 + i, 1, 1, 0xffff5050u); dp_canvas_rect(c, sx + 8 + i, by + 8 - i, 1, 1, 0xffff5050u); }
        else { dp_canvas_rect(c, sx + 9, by + 4, 1, 6, sc); dp_canvas_rect(c, sx + 12, by + 2, 1, 10, sc); }
    }
    if (v->msg[0]) dp_canvas_text(c, 142, h + 2, v->msg, 1, 0xffffd060u);
    dp_canvas_text(c, 2, h + 2, l, 1, 0xffc8c8d0u);
    dp_canvas_text(c, 2, h + 23, "Esc F5/F9 M mute P pause N step R replay", 1, 0xff96c8ffu);
    char title[160];
    snprintf(title, sizeof title, "deepeel - play | %s", v->phase);
    const int shown = dp_playwin_show(c, title);
    dp_canvas_free(c);
    return shown ? 1 : 0;
}
