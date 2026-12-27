// desync blink: find screen flicker and slow variations by itself, from numbered PPM frames or the "image"
// domain of a DSY4 capture, optionally against a reference sequence.  Frame numbers of the reference need not
// match: detections are compared by kind, area and frequency.
#include "desync/cli.h"
#include "dsy4/reader.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLINK_DEFAULT_BRIEF 8
#define BLINK_ALT_MIN_TRANS 3          // A B A B: three changes, four frames
#define BLINK_FADE_MIN_MOVES 3         // at least three brightness moves in a slow trend
#define BLINK_FADE_MIN_DELTA 24        // and a visible total luminance change

enum { KIND_ALT, KIND_BRIEF, KIND_FADE, KIND_N };

static const char *const kind_name[KIND_N] = { "alternation", "brief", "fade" };

typedef struct {
    uint8_t seen, rgb[3], p1[3];       // current and two-ago colours
    uint32_t last_frame, luma;
    // alternating one frame out of two
    uint8_t alt_on;
    uint32_t alt_start, alt_trans, alt_run_end;
    uint32_t alt_runs, alt_first, alt_last;
    uint64_t alt_trans_sum, alt_span_sum;
    // brief excursion away from a stable value
    uint8_t exc_on, exc_base[3];
    uint32_t exc_start;
    uint32_t br_count, br_first_start, br_last_end, br_max_dur, br_dur_sum;
    uint32_t pbr_count, pbr_first_start, pbr_last_end, pbr_max_dur, pbr_dur_sum;   // held while an alternation candidate is active
    // slow fade / periodic disappearance
    uint8_t seg_on, fpend_valid;
    int seg_dir, fpend_dir;
    uint32_t seg_start, seg_last_move, seg_moves;
    int seg_start_luma, seg_end_luma;
    uint32_t fpend_start;
    uint32_t fade_segments, fade_cycles, fade_first, fade_last;
    uint64_t fade_cycle_frames, fade_amp_max;
} PxState;

typedef struct {
    int w, h, tol, brief_n;
    PxState *px;
    uint32_t nframes, first_frame, last_frame;
    // A game drawing 30 pictures a second shows each one twice: repeats are dropped and the pixels are fed
    // picture indices, mapped back to frame numbers in the report.
    int every_frame;
    uint8_t *last_rgb;
    uint32_t *frame_of, npictures, cap, input_last;
} Analyzer;

static int every_frame;   // --every-frame: keep the repeats

typedef struct {
    int kind;
    int x0, y0, x1, y1;
    size_t pixels;
    double share, duration;
    uint32_t first_frame, last_frame;
    // alternation
    double frequency, period;
    uint64_t alt_trans, alt_runs;
    // brief
    uint32_t events, max_duration;
    // fade
    uint32_t segments, cycles;
    double amplitude;                  // fraction of full luminance range
    double raw_metric;                 // excursion frames for brief, luma delta for fade
} Zone;

typedef struct {
    Zone *z;
    size_t n, cap;
    int w, h;
    uint32_t frames;
} Zones;

static int color_changed(const uint8_t *a, const uint8_t *b, int tol) {
    return abs((int)a[0] - (int)b[0]) > tol || abs((int)a[1] - (int)b[1]) > tol || abs((int)a[2] - (int)b[2]) > tol;
}
static uint32_t color_luma(const uint8_t *p) {
    return (uint32_t)((299u * p[0] + 587u * p[1] + 114u * p[2] + 500u) / 1000u);
}

static void commit_pending_brief(PxState *s) {
    if (!s->pbr_count) return;
    if (!s->br_count || s->pbr_first_start < s->br_first_start) s->br_first_start = s->pbr_first_start;
    if (s->pbr_last_end > s->br_last_end) s->br_last_end = s->pbr_last_end;
    if (s->pbr_max_dur > s->br_max_dur) s->br_max_dur = s->pbr_max_dur;
    s->br_count += s->pbr_count;
    s->br_dur_sum += s->pbr_dur_sum;
    s->pbr_count = 0; s->pbr_first_start = 0; s->pbr_last_end = 0; s->pbr_max_dur = 0; s->pbr_dur_sum = 0;
}
static void clear_pending_brief(PxState *s) {
    s->pbr_count = 0; s->pbr_first_start = 0; s->pbr_last_end = 0; s->pbr_max_dur = 0; s->pbr_dur_sum = 0;
}
static void record_brief(PxState *s, uint32_t start, uint32_t end, uint32_t dur) {
    uint32_t *count = s->alt_on ? &s->pbr_count : &s->br_count;
    uint32_t *first = s->alt_on ? &s->pbr_first_start : &s->br_first_start;
    uint32_t *last = s->alt_on ? &s->pbr_last_end : &s->br_last_end;
    uint32_t *maxd = s->alt_on ? &s->pbr_max_dur : &s->br_max_dur;
    uint32_t *dsum = s->alt_on ? &s->pbr_dur_sum : &s->br_dur_sum;
    if (!*count || start < *first) *first = start;
    if (end > *last) *last = end;
    if (dur > *maxd) *maxd = dur;
    *dsum += dur; (*count)++;
}
static void finalize_alt(PxState *s) {
    if (s->alt_on && s->alt_trans >= BLINK_ALT_MIN_TRANS) {
        s->alt_runs++;
        if (!s->alt_first || s->alt_start < s->alt_first) s->alt_first = s->alt_start;
        if (s->alt_run_end > s->alt_last) s->alt_last = s->alt_run_end;
        s->alt_trans_sum += s->alt_trans;
        s->alt_span_sum += s->alt_run_end - s->alt_start;
        clear_pending_brief(s);           // one-frame returns belonged to the alternation itself
    } else {
        commit_pending_brief(s);          // not a real alternation: these were brief excursions
    }
    s->alt_on = 0; s->alt_trans = 0;
}
static void start_alt(PxState *s, uint32_t frame) {
    s->alt_on = 1; s->alt_start = frame - 1; s->alt_trans = 1; s->alt_run_end = frame;
}
static void close_fade_segment(PxState *s, uint32_t start, uint32_t end, int l0, int l1, int dir, uint32_t moves) {
    const uint32_t dur = end - start, amp = (uint32_t)abs(l1 - l0);
    if (moves < BLINK_FADE_MIN_MOVES || dur < BLINK_FADE_MIN_MOVES || amp < BLINK_FADE_MIN_DELTA) return;
    s->fade_segments++;
    if (!s->fade_first || start < s->fade_first) s->fade_first = start;
    if (end > s->fade_last) s->fade_last = end;
    if (amp > s->fade_amp_max) s->fade_amp_max = amp;
    if (s->fpend_valid && s->fpend_dir != dir) {
        s->fade_cycles++;
        s->fade_cycle_frames += end - s->fpend_start;
        s->fpend_valid = 0;
    } else {
        s->fpend_valid = 1; s->fpend_dir = dir; s->fpend_start = start;
    }
}
static void finalize_segment(PxState *s) {
    if (s->seg_on) close_fade_segment(s, s->seg_start, s->seg_last_move, s->seg_start_luma, s->seg_end_luma, s->seg_dir, s->seg_moves);
    s->seg_on = 0; s->seg_moves = 0;
}

static void px_feed(PxState *s, uint32_t frame, const uint8_t *cur, int tol, int brief_n) {
    const uint32_t cur_luma = color_luma(cur);
    if (!s->seen) {
        s->seen = 1; s->last_frame = frame;
        memcpy(s->rgb, cur, 3); memcpy(s->p1, cur, 3); s->luma = cur_luma;
        return;
    }
    if (frame <= s->last_frame) return;   // duplicate or unordered input frame: ignored
    const int gap = frame != s->last_frame + 1;
    if (gap) {
        finalize_alt(s);
        s->exc_on = 0;
        finalize_segment(s);
        s->fpend_valid = 0;               // no cycle pairing across missing frames
        s->last_frame = frame;
        memcpy(s->rgb, cur, 3); memcpy(s->p1, cur, 3); s->luma = cur_luma;
        return;
    }
    uint8_t prev[3]; memcpy(prev, s->rgb, 3);
    const uint32_t prev_luma = s->luma;
    const int changed = color_changed(prev, cur, tol);

    // --- alternation one frame out of two: the new colour returns to the value two frames ago
    if (changed) {
        if (s->alt_on && !color_changed(cur, s->p1, tol)) {
            s->alt_trans++; s->alt_run_end = frame;
        } else {
            if (s->alt_on) finalize_alt(s);
            start_alt(s, frame);
        }
    } else if (s->alt_on) {
        finalize_alt(s);
    }

    // --- brief excursion: leave the value and come back to the identical one within N frames
    if (!s->exc_on) {
        if (changed) { s->exc_on = 1; memcpy(s->exc_base, prev, 3); s->exc_start = frame; }
    } else if (!color_changed(cur, s->exc_base, tol)) {
        const uint32_t dur = frame - s->exc_start;
        if (dur >= 1 && dur <= (uint32_t)brief_n) record_brief(s, s->exc_start, frame, dur);
        s->exc_on = 0;
    } else if (frame - s->exc_start > (uint32_t)brief_n) {
        s->exc_on = 0;                    // too long to be brief; a later change may start a new one
    }

    // --- slow fade: sustained monotonic luminance movement, paired on reversal into periodic cycles
    const int dy = (int)cur_luma - (int)prev_luma;
    const int luma_tol = tol / 4;
    if (abs(dy) > luma_tol) {
        const int dir = dy > 0 ? 1 : -1;
        if (!s->seg_on) {
            s->seg_on = 1; s->seg_dir = dir; s->seg_start = frame - 1; s->seg_last_move = frame;
            s->seg_moves = 1; s->seg_start_luma = (int)prev_luma; s->seg_end_luma = (int)cur_luma;
        } else if (dir == s->seg_dir) {
            s->seg_last_move = frame; s->seg_moves++; s->seg_end_luma = (int)cur_luma;
        } else {
            finalize_segment(s);
            s->seg_on = 1; s->seg_dir = dir; s->seg_start = frame - 1; s->seg_last_move = frame;
            s->seg_moves = 1; s->seg_start_luma = (int)prev_luma; s->seg_end_luma = (int)cur_luma;
        }
    }

    memcpy(s->p1, prev, 3); memcpy(s->rgb, cur, 3); s->luma = cur_luma; s->last_frame = frame;
}

static Analyzer *an_new(int w, int h, int tol, int brief_n) {
    Analyzer *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->w = w; a->h = h; a->tol = tol; a->brief_n = brief_n; a->every_frame = every_frame;
    a->px = calloc((size_t)w * (size_t)h, sizeof *a->px);
    a->last_rgb = malloc((size_t)w * (size_t)h * 3);
    if (!a->px || !a->last_rgb) { free(a->px); free(a->last_rgb); free(a); return NULL; }
    return a;
}
static void an_free(Analyzer *a) { if (!a) return; free(a->px); free(a->last_rgb); free(a->frame_of); free(a); }
static void an_frame(Analyzer *a, uint32_t frame, const uint8_t *rgb) {
    if (!a->nframes) a->first_frame = frame;
    else if (frame <= a->input_last) return;   // duplicate or unordered input frame: ignored
    const size_t bytes = (size_t)a->w * (size_t)a->h * 3;
    const int gap = a->nframes && frame != a->input_last + 1;
    a->input_last = a->last_frame = frame; a->nframes++;
    if (!a->every_frame && a->npictures && !gap && !memcmp(a->last_rgb, rgb, bytes)) return;
    memcpy(a->last_rgb, rgb, bytes);
    const uint32_t index = a->npictures ? a->npictures + (gap ? 2 : 1) : 1;   // a hole in the input breaks the runs
    if (index >= a->cap) {
        const uint32_t cap = index * 2 + 64;
        uint32_t *grown = realloc(a->frame_of, cap * sizeof *grown);
        if (!grown) return;
        a->frame_of = grown; a->cap = cap;
    }
    if (gap) a->frame_of[index - 1] = a->frame_of[index - 2];
    a->frame_of[index] = frame; a->npictures = index;
    for (int y = 0; y < a->h; y++) for (int x = 0; x < a->w; x++) {
        const size_t p = (size_t)y * (size_t)a->w + (size_t)x;
        px_feed(&a->px[p], index, rgb + p * 3, a->tol, a->brief_n);
    }
}
static void an_finish(Analyzer *a) {
    const size_t n = (size_t)a->w * (size_t)a->h;
    for (size_t p = 0; p < n; p++) {
        PxState *s = &a->px[p];
        finalize_alt(s);
        finalize_segment(s);
        // A pixel fading smoothly can revisit a middle value within the brief window: that is the fade itself, not a separate brief loss
        if (s->fade_segments) {
            s->br_count = 0; s->br_first_start = 0; s->br_last_end = 0; s->br_max_dur = 0; s->br_dur_sum = 0;
            clear_pending_brief(s);
        }
    }
}

static int zone_push(Zones *zs, const Zone *z) {
    if (zs->n == zs->cap) {
        const size_t cap = zs->cap ? zs->cap * 2 : 16;
        Zone *nz = realloc(zs->z, cap * sizeof *nz);
        if (!nz) return 0;
        zs->z = nz; zs->cap = cap;
    }
    zs->z[zs->n++] = *z;
    return 1;
}

static int has_kind(const PxState *s, int kind) {
    if (kind == KIND_ALT) return s->alt_runs > 0;
    if (kind == KIND_BRIEF) return s->br_count > 0;
    return s->fade_segments > 0;
}

static int build_zones(const Analyzer *a, int kind, Zones *zs) {
    const int w = a->w, h = a->h; const size_t n = (size_t)w * (size_t)h;
    uint8_t *seen = calloc(n, 1);
    int *stack = malloc(n * sizeof *stack);
    if (!seen || !stack) { free(seen); free(stack); return 0; }
    zs->w = w; zs->h = h; zs->frames = a->nframes;
    const double span = a->npictures ? (double)a->npictures : 1.0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const size_t start = (size_t)y * (size_t)w + (size_t)x;
        if (seen[start] || !has_kind(&a->px[start], kind)) continue;
        size_t top = 0; stack[top++] = (int)start; seen[start] = 1;
        Zone z; memset(&z, 0, sizeof z); z.kind = kind;
        z.x0 = x; z.y0 = y; z.x1 = x; z.y1 = y;
        z.first_frame = UINT32_MAX; z.last_frame = 0;
        uint64_t trans = 0, span_sum = 0, alt_runs = 0;
        uint64_t fade_segments = 0, fade_cycles = 0, fade_cycle_frames = 0, fade_amp = 0;
        uint64_t br_events = 0, br_dur_sum = 0;
        uint32_t max_dur = 0, max_events = 0;
        while (top) {
            const int q = stack[--top];
            const int qx = q % w, qy = q / w;
            const PxState *s = &a->px[q];
            z.pixels++;
            if (qx < z.x0) z.x0 = qx;
            if (qx > z.x1) z.x1 = qx;
            if (qy < z.y0) z.y0 = qy;
            if (qy > z.y1) z.y1 = qy;
            if (kind == KIND_ALT) {
                if (s->alt_first < z.first_frame) z.first_frame = s->alt_first;
                if (s->alt_last > z.last_frame) z.last_frame = s->alt_last;
                trans += s->alt_trans_sum; span_sum += s->alt_span_sum; alt_runs += s->alt_runs;
            } else if (kind == KIND_BRIEF) {
                if (s->br_first_start < z.first_frame) z.first_frame = s->br_first_start;
                if (s->br_last_end > z.last_frame) z.last_frame = s->br_last_end;
                br_events += s->br_count; br_dur_sum += s->br_dur_sum;
                if (s->br_max_dur > max_dur) max_dur = s->br_max_dur;
                if (s->br_count > max_events) max_events = s->br_count;
            } else {
                if (s->fade_first < z.first_frame) z.first_frame = s->fade_first;
                if (s->fade_last > z.last_frame) z.last_frame = s->fade_last;
                fade_segments += s->fade_segments; fade_cycles += s->fade_cycles;
                fade_cycle_frames += s->fade_cycle_frames;
                if (s->fade_amp_max > fade_amp) fade_amp = s->fade_amp_max;
            }
            static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++) {
                const int nx = qx + dx[k], ny = qy + dy[k];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                const size_t np = (size_t)ny * (size_t)w + (size_t)nx;
                if (seen[np] || !has_kind(&a->px[np], kind)) continue;
                seen[np] = 1; stack[top++] = (int)np;
            }
        }
        z.share = 100.0 * (double)z.pixels / ((double)w * (double)h);
        z.duration = (double)(z.last_frame - z.first_frame + 1);   // in pictures, like the period
        if (kind == KIND_ALT) {
            z.alt_trans = trans; z.alt_runs = alt_runs;
            z.frequency = span_sum ? ((double)trans / 2.0) / (double)span_sum : 0.0;
            z.period = z.frequency > 0 ? 1.0 / z.frequency : 0.0;
        } else if (kind == KIND_BRIEF) {
            z.events = max_events;
            z.max_duration = max_dur;
            z.raw_metric = (double)max_dur;
            z.amplitude = br_events ? (double)br_dur_sum / (double)br_events : 0.0;
            z.frequency = span > 0 ? (double)max_events / span : 0.0;
            z.period = z.frequency > 0 ? 1.0 / z.frequency : 0.0;
        } else {
            z.segments = (uint32_t)(fade_segments / (z.pixels ? z.pixels : 1));
            if (!z.segments && fade_segments) z.segments = 1;
            z.cycles = (uint32_t)(fade_cycles / (z.pixels ? z.pixels : 1));
            z.amplitude = (double)fade_amp / 255.0;
            z.raw_metric = (double)fade_amp;
            if (fade_cycles && fade_cycle_frames) {
                z.frequency = (double)fade_cycles / (double)fade_cycle_frames;
            } else {
                const double avg_segments = (double)fade_segments / (z.pixels ? (double)z.pixels : 1.0);
                z.frequency = z.duration > 0 ? avg_segments / z.duration : 0.0;
            }
            z.period = z.frequency > 0 ? 1.0 / z.frequency : 0.0;
        }
        if (z.first_frame && z.first_frame <= a->npictures) z.first_frame = a->frame_of[z.first_frame];
        if (z.last_frame && z.last_frame <= a->npictures) z.last_frame = a->frame_of[z.last_frame];
        if (!zone_push(zs, &z)) { free(seen); free(stack); return 0; }
    }
    free(seen); free(stack);
    return 1;
}

static int cmp_zone(const void *pa, const void *pb) {
    const Zone *a = pa, *b = pb;
    if (a->kind != b->kind) return a->kind - b->kind;
    if (a->first_frame != b->first_frame) return (a->first_frame > b->first_frame) - (a->first_frame < b->first_frame);
    if (a->y0 != b->y0) return a->y0 - b->y0;
    return a->x0 - b->x0;
}

static int zones_build(const Analyzer *a, Zones *out) {
    memset(out, 0, sizeof *out);
    for (int k = 0; k < KIND_N; k++) if (!build_zones(a, k, out)) return 0;
    qsort(out->z, out->n, sizeof *out->z, cmp_zone);
    return 1;
}
static void zones_free(Zones *zs) { free(zs->z); memset(zs, 0, sizeof *zs); }

// "1-30" or "1-30:2", inclusive frame numbers
static int parse_range(const char *s, uint32_t *first, uint32_t *last, uint32_t *step) {
    const char *dash = strchr(s, '-');
    if (!dash || dash == s) return 0;
    char *end = NULL;
    errno = 0;
    const unsigned long a = strtoul(s, &end, 10);
    if (errno || end != dash) return 0;
    errno = 0;
    const unsigned long b = strtoul(dash + 1, &end, 10);
    if (errno || end == dash + 1) return 0;
    unsigned long st = 1;
    if (*end == ':') {
        const char *q = end + 1;
        errno = 0;
        st = strtoul(q, &end, 10);
        if (errno || end == q) return 0;
    }
    if (*end || a > UINT32_MAX || b > UINT32_MAX || !st || st > UINT32_MAX || a > b) return 0;
    *first = (uint32_t)a; *last = (uint32_t)b; *step = (uint32_t)st;
    return 1;
}
static int pattern_valid(const char *pat) {
    int conv = 0;
    for (const char *p = pat; *p; p++) {
        if (*p != '%') continue;
        if (p[1] == '%') { p++; continue; }
        p++;
        while (*p && strchr("-+ #0'123456789.*", *p)) p++;
        if (*p != 'u') return 0;
        conv++;
    }
    return conv == 1;
}
static char *pattern_path(const char *pat, uint32_t frame) {
    const size_t n = strlen(pat) + 48;
    char *out = malloc(n);
    if (!out) return NULL;
    snprintf(out, n, pat, (unsigned)frame);
    return out;
}

static int next_ppm_token(FILE *f, char *buf, size_t cap) {
    int c;
    for (;;) {
        c = fgetc(f);
        if (c == EOF) return 0;
        if (isspace(c)) continue;
        if (c == '#') { while ((c = fgetc(f)) != EOF && c != '\n') {} continue; }
        break;
    }
    size_t n = 0;
    while (c != EOF && !isspace(c)) {
        if (c == '#') { while ((c = fgetc(f)) != EOF && c != '\n') {} break; }
        if (n + 1 < cap) buf[n++] = (char)c;
        c = fgetc(f);
    }
    buf[n] = 0;
    if (c == '\r') { const int nxt = fgetc(f); if (nxt != '\n' && nxt != EOF) ungetc(nxt, f); }
    return n > 0;
}
static int read_ppm(const char *path, uint8_t **rgb, size_t *cap, int *w, int *h) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char tok[64];
    if (!next_ppm_token(f, tok, sizeof tok) || (strcmp(tok, "P6") && strcmp(tok, "P3"))) { fclose(f); return 0; }
    const int ascii = !strcmp(tok, "P3");
    char tb[64];
    if (!next_ppm_token(f, tb, sizeof tb)) { fclose(f); return 0; }
    const int fw = atoi(tb);
    if (!next_ppm_token(f, tb, sizeof tb)) { fclose(f); return 0; }
    const int fh = atoi(tb);
    if (!next_ppm_token(f, tb, sizeof tb)) { fclose(f); return 0; }
    const int maxv = atoi(tb);
    if (fw < 1 || fh < 1 || fw > 8192 || fh > 8192 || maxv < 1 || maxv > 65535) { fclose(f); return 0; }
    if (*w && (*w != fw || *h != fh)) { fclose(f); return 0; }
    const size_t need = (size_t)fw * (size_t)fh * 3;
    if (need > *cap) {
        uint8_t *nr = realloc(*rgb, need);
        if (!nr) { fclose(f); return 0; }
        *rgb = nr; *cap = need;
    }
    uint8_t *d = *rgb;
    if (ascii) {
        for (size_t i = 0; i < need; i++) {
            if (!next_ppm_token(f, tok, sizeof tok)) { fclose(f); return 0; }
            long v = strtol(tok, NULL, 10);
            if (v < 0) v = 0;
            if (v > maxv) v = maxv;
            d[i] = (uint8_t)((v * 255 + maxv / 2) / maxv);
        }
    } else if (maxv == 255) {
        if (fread(d, 1, need, f) != need) { fclose(f); return 0; }
    } else {
        for (size_t i = 0; i < need; i++) {
            const int hi = fgetc(f), lo = fgetc(f);
            if (hi == EOF || lo == EOF) { fclose(f); return 0; }
            const unsigned v = (unsigned)hi << 8 | (unsigned)lo;
            if (v > (unsigned)maxv) { fclose(f); return 0; }
            d[i] = (uint8_t)((v * 255u + (unsigned)maxv / 2u) / (unsigned)maxv);
        }
    }
    fclose(f);
    *w = fw; *h = fh;
    return 1;
}

typedef struct {
    const char *src;                   // PPM pattern with %u, or a DSY4 path
    char *pattern;
    uint32_t first, last, step;
    int have_range;
    int is_ppm;
} Source;

static void source_free(Source *s) { free(s->pattern); memset(s, 0, sizeof *s); }

// Must return 1 on success. load_error_out receives a short diagnostic.
static int load_ppm_frames(const Source *s, Analyzer **out, int tol, int brief_n, char *err, size_t errcap) {
    uint8_t *rgb = NULL; size_t cap = 0; int w = 0, h = 0, missing = 0, loaded = 0;
    Analyzer *a = NULL;
    for (uint64_t f = s->first; f <= s->last; f += s->step) {
        char *path = pattern_path(s->pattern, (uint32_t)f);
        if (!path) { free(rgb); an_free(a); snprintf(err, errcap, "out of memory"); return 0; }
        int nw = w, nh = h;
        if (!read_ppm(path, &rgb, &cap, &nw, &nh)) {
            if (w && (nw != w || nh != h) && nw && nh) {
                snprintf(err, errcap, "%s: frame dimensions differ from the first picture", path);
                free(path); free(rgb); an_free(a); return 0;
            }
            missing++; free(path);
            if (f >= s->last) break;
            continue;
        }
        free(path);
        if (!a) {
            w = nw; h = nh;
            a = an_new(w, h, tol, brief_n);
            if (!a) { free(rgb); snprintf(err, errcap, "out of memory"); return 0; }
        }
        an_frame(a, (uint32_t)f, rgb);
        loaded++;
        if (s->last - f < s->step) break;
    }
    free(rgb);
    if (!a || !loaded) {
        snprintf(err, errcap, "no readable PPM picture in %s for frames %u-%u", s->pattern, s->first, s->last);
        an_free(a); return 0;
    }
    if (missing) fprintf(stderr, "desync blink: skipped %d missing picture(s)\n", missing);
    *out = a;
    return 1;
}

static int load_dsy_frames(const Source *s, int w, int h, const char *block, uint32_t rfirst, uint32_t rlast, uint32_t rstep,
                           int have_range, Analyzer **out, int tol, int brief_n, char *err, size_t errcap) {
    DsyReader r; DsyRec rec; memset(&r, 0, sizeof r);
    if (!dsy_open(&r, s->src, 0)) { snprintf(err, errcap, "cannot open capture %s", s->src); return 0; }
    const char *want[1] = { block };
    r.want = want; r.nwant = 1;
    const size_t need = (size_t)w * (size_t)h * 3;
    Analyzer *a = NULL;
    int rc = 0, loaded = 0, done = 0;
    while (!done && (rc = dsy_next(&r, &rec)) > 0) {
        const int in_range = !have_range || (rec.frame >= rfirst && rec.frame <= rlast &&
                                             (rstep <= 1 || (rec.frame - rfirst) % rstep == 0));
        if (have_range && rec.frame > rlast) done = 1;
        if (in_range) {
            const DsyBlk *b = dsy_find(&rec, block);
            if (b && b->len >= need) {
                if (!a) {
                    a = an_new(w, h, tol, brief_n);
                    if (!a) { snprintf(err, errcap, "out of memory"); dsy_rec_free(&rec); dsy_close(&r); return 0; }
                }
                an_frame(a, rec.frame, b->d);
                loaded++;
            }
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (rc < 0) { snprintf(err, errcap, "cannot read capture %s", s->src); an_free(a); return 0; }
    if (!a || !loaded) {
        snprintf(err, errcap, "%s: no %dx%d picture in block %s", s->src, w, h, block);
        an_free(a); return 0;
    }
    *out = a;
    return 1;
}

static int looks_range(const char *s) { uint32_t a, b, st; return parse_range(s, &a, &b, &st); }

static int parse_source(const char *src, const char *range, int is_ppm, Source *out, char *err, size_t errcap) {
    memset(out, 0, sizeof *out);
    out->src = src; out->is_ppm = is_ppm;
    if (is_ppm) {
        if (!pattern_valid(src)) { snprintf(err, errcap, "PPM pattern must contain one %%u conversion: %s", src); return 0; }
        if (!range || !parse_range(range, &out->first, &out->last, &out->step)) {
            snprintf(err, errcap, "PPM input needs a frame range FIRST-LAST[:STEP]"); return 0;
        }
        out->have_range = 1; out->pattern = strdup(src);
        if (!out->pattern) { snprintf(err, errcap, "out of memory"); return 0; }
    } else if (range) {
        if (!parse_range(range, &out->first, &out->last, &out->step)) {
            snprintf(err, errcap, "bad frame range: %s", range); return 0;
        }
        out->have_range = 1;
    }
    return 1;
}

static int load_source(const Source *s, int w, int h, const char *block,
                       int tol, int brief_n, Analyzer **out, char *err, size_t errcap) {
    if (s->is_ppm) return load_ppm_frames(s, out, tol, brief_n, err, errcap);
    const int have_range = s->have_range;
    return load_dsy_frames(s, w, h, block,
                           have_range ? s->first : 0, have_range ? s->last : UINT32_MAX,
                           have_range ? s->step : 1, have_range, out, tol, brief_n, err, errcap);
}

static double bbox_iou(const Zone *a, const Zone *b) {
    const int ix0 = a->x0 > b->x0 ? a->x0 : b->x0, iy0 = a->y0 > b->y0 ? a->y0 : b->y0;
    const int ix1 = a->x1 < b->x1 ? a->x1 : b->x1, iy1 = a->y1 < b->y1 ? a->y1 : b->y1;
    if (ix1 < ix0 || iy1 < iy0) return 0.0;
    const double inter = (double)(ix1 - ix0 + 1) * (double)(iy1 - iy0 + 1);
    const double aa = (double)(a->x1 - a->x0 + 1) * (double)(a->y1 - a->y0 + 1);
    const double bb = (double)(b->x1 - b->x0 + 1) * (double)(b->y1 - b->y0 + 1);
    return inter / (aa + bb - inter);
}
static int freq_close(double a, double b) {
    const double m = a > b ? a : b;
    return fabs(a - b) <= 0.25 * m + 0.002;
}
static int zone_matches(const Zone *a, const Zone *b) {
    if (a->kind != b->kind || bbox_iou(a, b) < 0.2) return 0;
    if (!freq_close(a->frequency, b->frequency)) return 0;
    if (a->kind == KIND_BRIEF) {
        const double step = fmax(1.0, 0.25 * fmax((double)a->max_duration, (double)b->max_duration));
        if (fabs((double)a->max_duration - (double)b->max_duration) > step) return 0;
    } else if (a->kind == KIND_FADE) {
        if (fabs(a->raw_metric - b->raw_metric) > 0.25 * fmax(a->raw_metric, b->raw_metric) + 8.0) return 0;
    }
    return 1;
}

static void print_zone(const Zone *z, size_t index, int kind) {
    printf("  zone %zu: frames %u-%u, duration %.0f frames, bbox %d,%d-%d,%d (%dx%d), %zu px (%.2f%% of screen)",
           index, z->first_frame, z->last_frame, z->duration, z->x0, z->y0, z->x1, z->y1,
           z->x1 - z->x0 + 1, z->y1 - z->y0 + 1, z->pixels, z->share);
    if (kind == KIND_ALT)
        printf(", frequency %.3f cycle/frame (period %.2f frames), %llu transitions, %llu run(s)",
               z->frequency, z->period, (unsigned long long)z->alt_trans, (unsigned long long)z->alt_runs);
    else if (kind == KIND_BRIEF)
        printf(", %u event(s), max excursion %u frames, rate %.3f/frame",
               z->events, z->max_duration, z->frequency);
    else
        printf(", frequency %.3f/frame (period %.2f frames), %u cycle(s), %u slow segment(s), amplitude up to %.0f%% (luma %.0f)" ,
               z->frequency, z->period, z->cycles, z->segments, z->amplitude * 100.0, z->raw_metric);
    putchar('\n');
}

static int write_mark_ppm(const char *path, int w, int h, const Zones *zs) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *img = calloc((size_t)w * (size_t)h * 3, 1);
    if (!img) { fclose(f); return 0; }
    static const uint8_t col[KIND_N][3] = { { 255, 48, 48 }, { 255, 224, 32 }, { 32, 224, 255 } };
    for (size_t i = 0; i < zs->n; i++) {
        const Zone *z = &zs->z[i];
        const uint8_t *c = col[z->kind];
        for (int y = z->y0; y <= z->y1; y++) for (int x = z->x0; x <= z->x1; x++) {
            uint8_t *p = img + ((size_t)y * (size_t)w + (size_t)x) * 3;
            const int edge = x == z->x0 || x == z->x1 || y == z->y0 || y == z->y1;
            for (int k = 0; k < 3; k++) {
                int v = edge ? c[k] : (int)p[k] + c[k] / 4;
                p[k] = (uint8_t)(v > 255 ? 255 : v);
            }
        }
    }
    const int ok = fwrite(img, 1, (size_t)w * (size_t)h * 3, f) == (size_t)w * (size_t)h * 3;
    free(img);
    return fclose(f) == 0 && ok;
}

static void usage(void) {
    fputs("usage: desync blink PPM_PATTERN FIRST-LAST[:STEP] [options]\n"
          "       desync blink CAPTURE.dsy [FIRST-LAST[:STEP]] [options]\n"
          "  input: numbered P6 PPM pictures whose name contains %u, or the DSY4 image domain (default 320x224)\n"
          "  options: --ref INPUT [RANGE]       compare detections with another sequence (frequencies, not paired frames)\n"
          "           --every-frame             keep repeated pictures (dropped by default: a 30 pictures/s game shows each twice)\n"
          "           --brief N | -n N          brief disappearance threshold in pictures (default 8)\n"
          "           --ppm OUT.ppm             write a small PPM marking the zones (alias --mark)\n"
          "           --width W --height H      DSY image dimensions (default 320x224; alias --size WxH)\n"
          "           --block NAME              DSY picture domain (default image; alias --domain)\n"
          "           --tol N                   per-channel difference tolerance (default 0)\n", stderr);
}

static int parse_one_source(const char *src, const char *range, Source *out, char *err, size_t errcap) {
    const int ppm = strstr(src, "%") != NULL;
    return parse_source(src, range, ppm, out, err, errcap);
}

int dp_desync_blink(int argc, char **argv) {
    const char *pos[4]; int npos = 0;
    const char *ref_src = NULL, *ref_range = NULL;
    const char *ppm_out = NULL, *block = "image";
    int w = 320, h = 224, tol = 0, brief_n = BLINK_DEFAULT_BRIEF;
    char err[512] = "";
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(); return 0; }
        if (a[0] != '-') { if (npos >= 4) { usage(); return 2; } pos[npos++] = a; continue; }
        if (!strcmp(a, "--ref") || !strcmp(a, "--reference")) {
            if (i + 1 >= argc) { usage(); return 2; }
            ref_src = argv[++i];
            if (strstr(ref_src, "%")) {
                if (i + 1 >= argc) { usage(); return 2; }
                ref_range = argv[++i];
            } else if (i + 1 < argc && argv[i + 1][0] != '-' && looks_range(argv[i + 1])) {
                ref_range = argv[++i];
            }
            continue;
        }
        if (!strcmp(a, "--every-frame")) { every_frame = 1; continue; }
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v) { usage(); return 2; }
        if (!strcmp(a, "--ppm") || !strcmp(a, "--mark")) ppm_out = argv[++i];
        else if (!strcmp(a, "--brief") || !strcmp(a, "--transient") || !strcmp(a, "-n")) { brief_n = atoi(argv[++i]); }
        else if (!strcmp(a, "--tol")) tol = atoi(argv[++i]);
        else if (!strcmp(a, "--width")) w = atoi(argv[++i]);
        else if (!strcmp(a, "--height")) h = atoi(argv[++i]);
        else if (!strcmp(a, "--block") || !strcmp(a, "--domain")) block = argv[++i];
        else if (!strcmp(a, "--size")) {
            int sw = 0, sh = 0;
            if (sscanf(v, "%dx%d", &sw, &sh) != 2) { usage(); return 2; }
            w = sw; h = sh; i++;
        } else { fprintf(stderr, "desync blink: unknown option %s\n", a); return 2; }
    }
    if (npos < 1) { usage(); return 2; }
    if (w < 1 || h < 1 || w > 8192 || h > 8192 || tol < 0 || tol > 255 || brief_n < 1 || brief_n > 100000) {
        fputs("desync blink: option out of range\n", stderr); return 2;
    }
    const int main_ppm = strstr(pos[0], "%") != NULL;
    Source main;
    if (main_ppm) {
        if (npos != 2) { usage(); return 2; }
        if (!parse_one_source(pos[0], pos[1], &main, err, sizeof err)) { fprintf(stderr, "desync blink: %s\n", err); return 2; }
    } else {
        if (npos > 2) { usage(); return 2; }
        const char *range = npos == 2 ? pos[1] : NULL;
        if (range && !looks_range(range)) { usage(); return 2; }
        if (!parse_source(pos[0], range, 0, &main, err, sizeof err)) { fprintf(stderr, "desync blink: %s\n", err); return 2; }
    }
    Source ref; memset(&ref, 0, sizeof ref);
    int has_ref = ref_src != NULL;
    if (has_ref) {
        if (!parse_one_source(ref_src, ref_range, &ref, err, sizeof err)) {
            fprintf(stderr, "desync blink: reference: %s\n", err); source_free(&main); return 2;
        }
    }
    // PPM inputs carry their own size; DSY inputs use --width/--height (default 320x224)
    Analyzer *a = NULL;
    if (!load_source(&main, w, h, block, tol, brief_n, &a, err, sizeof err)) {
        fprintf(stderr, "desync blink: %s\n", err); source_free(&main); if (has_ref) source_free(&ref); return 2;
    }
    const int W = a->w, H = a->h;
    an_finish(a);
    Zones zones; memset(&zones, 0, sizeof zones);
    if (!zones_build(a, &zones)) { fputs("desync blink: out of memory\n", stderr); an_free(a); source_free(&main); if (has_ref) source_free(&ref); return 2; }
    printf("desync blink: %u frames (%u-%u), %dx%d\n", a->nframes, a->first_frame, a->last_frame, W, H);
    for (int k = 0; k < KIND_N; k++) {
        size_t count = 0, px = 0;
        for (size_t i = 0; i < zones.n; i++) if (zones.z[i].kind == k) { count++; px += zones.z[i].pixels; }
        if (k == KIND_ALT) printf("alternation (1/2 frames): %zu pixel(s), %zu zone(s)\n", px, count);
        else if (k == KIND_BRIEF) printf("brief (return within %d frames): %zu pixel(s), %zu zone(s)\n", brief_n, px, count);
        else printf("fade/slow periodic: %zu pixel(s), %zu zone(s)\n", px, count);
        size_t zi = 0;
        for (size_t i = 0; i < zones.n; i++) if (zones.z[i].kind == k) print_zone(&zones.z[i], ++zi, k);
    }
    if (ppm_out) {
        if (!write_mark_ppm(ppm_out, W, H, &zones)) {
            fprintf(stderr, "desync blink: cannot write %s\n", ppm_out);
            zones_free(&zones); an_free(a); source_free(&main); if (has_ref) source_free(&ref); return 2;
        }
        printf("marked zones: %s (%dx%d)\n", ppm_out, W, H);
    }
    Analyzer *ra = NULL;
    Zones rz; memset(&rz, 0, sizeof rz);
    if (has_ref) {
        if (!load_source(&ref, W, H, block, tol, brief_n, &ra, err, sizeof err)) {
            fprintf(stderr, "desync blink: reference: %s\n", err);
            zones_free(&zones); an_free(a); source_free(&main); source_free(&ref); return 2;
        }
        if (ra->w != W || ra->h != H) {
            fprintf(stderr, "desync blink: reference size %dx%d differs from %dx%d\n", ra->w, ra->h, W, H);
            an_free(ra); zones_free(&zones); an_free(a); source_free(&main); source_free(&ref); return 2;
        }
        an_finish(ra);
        if (!zones_build(ra, &rz)) { fputs("desync blink: out of memory\n", stderr); an_free(ra); zones_free(&zones); an_free(a); source_free(&main); source_free(&ref); return 2; }
        printf("reference: %u frames (%u-%u), %dx%d\n", ra->nframes, ra->first_frame, ra->last_frame, ra->w, ra->h);
        uint8_t *used = calloc(rz.n ? rz.n : 1, 1);
        size_t matched = 0, matched_zones = 0, extra = 0;
        printf("reference comparison (same kind, overlapping area, close frequency):\n");
        for (size_t i = 0; i < zones.n; i++) {
            const Zone *z = &zones.z[i];
            size_t best = SIZE_MAX; double best_iou = 0.0;
            if (used) for (size_t j = 0; j < rz.n; j++) {
                if (used[j] || !zone_matches(z, &rz.z[j])) continue;
                const double iou = bbox_iou(z, &rz.z[j]);
                if (best == SIZE_MAX || iou > best_iou) { best = j; best_iou = iou; }
            }
            if (best != SIZE_MAX) {
                used[best] = 1; matched++; matched_zones++;
                const Zone *r = &rz.z[best];
                printf("  %s zone frames %u-%u: reference same (ref frames %u-%u, bbox overlap %.0f%%, freq %.3f vs %.3f)\n",
                       kind_name[z->kind], z->first_frame, z->last_frame, r->first_frame, r->last_frame,
                       best_iou * 100.0, z->frequency, r->frequency);
            } else {
                printf("  %s zone frames %u-%u: reference does not do the same\n", kind_name[z->kind], z->first_frame, z->last_frame);
            }
        }
        for (size_t j = 0; j < rz.n; j++) if (used && !used[j]) extra++;
        for (int k = 0; k < KIND_N; k++) {
            size_t a_n = 0, r_n = 0;
            for (size_t i = 0; i < zones.n; i++) a_n += zones.z[i].kind == k;
            for (size_t j = 0; j < rz.n; j++) r_n += rz.z[j].kind == k;
            printf("  %s: %zu zone(s) here, %zu in reference\n", kind_name[k], a_n, r_n);
        }
        const int same = matched_zones == zones.n && extra == 0 && rz.n == zones.n;
        if (same) printf("reference: same behaviour (%zu zone(s) matched)\n", matched);
        else printf("reference: different behaviour (%zu of %zu zone(s) matched, %zu extra in reference)\n", matched, zones.n, extra);
        free(used);
    }
    zones_free(&rz);
    an_free(ra);
    zones_free(&zones);
    an_free(a);
    source_free(&main);
    if (has_ref) source_free(&ref);
    return 0;
}
