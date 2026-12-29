// desync screens A B [--changes] [--range N] [--window N] [--tol N] [--pct P] [--cells WxH] [--limit N] [--in-progress]: compares two picture streams whose frame
// numbers need not agree.  A stream is a .scr record (DSC1), a fifo of one, a DSY4 capture with a picture block, a numbered picture
// sequence (a %05d pattern), or any video ffmpeg can read (a published recording is the only
// witness of a movie when the emulator that made it cannot be run).  The offset between the two is followed along the way: a lag frame
// one side has and the other has not opens a new segment, and the frame where no offset fits any more is the divergence.
#include "desync/util.h"
#include "dsy4/reader.h"
#include "dsy4/writer.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *px; uint32_t *frame; uint8_t *flat; uint64_t *hash; size_t n, cap; uint32_t (*len)[2]; size_t lens, lcap; } Strip;   // every picture reduced to cells of mean RGB
typedef struct { int cw, ch, tol, range, window; double pct; size_t cell_bytes, limit; int live; char block[32]; int bw, bh; } Opt;

static int strip_add(Strip *s, const Opt *o, uint32_t frame, const uint8_t *rgb, int w, int h) {
    if (s->n == s->cap) {
        const size_t cap = s->cap ? s->cap * 2 : 1024;
        uint8_t *px = realloc(s->px, cap * o->cell_bytes); if (!px) return 0; s->px = px;
        uint32_t *fr = realloc(s->frame, cap * sizeof *fr); if (!fr) return 0; s->frame = fr;
        uint8_t *fl = realloc(s->flat, cap); if (!fl) return 0; s->flat = fl;
        uint64_t *hs = realloc(s->hash, cap * sizeof *hs); if (!hs) return 0; s->hash = hs;
        s->cap = cap;
    }
    uint8_t *d = s->px + s->n * o->cell_bytes, lo = 255, hi = 0;
    for (int y = 0; y < o->ch; y++) for (int x = 0; x < o->cw; x++) {
        const int x0 = x * w / o->cw, y0 = y * h / o->ch; int x1 = (x + 1) * w / o->cw, y1 = (y + 1) * h / o->ch;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        uint32_t sum[3] = { 0, 0, 0 }; const uint32_t n = (uint32_t)(x1 - x0) * (uint32_t)(y1 - y0);
        for (int j = y0; j < y1; j++) for (const uint8_t *p = rgb + ((size_t)j * w + x0) * 3, *e = p + (x1 - x0) * 3; p < e; p += 3) { sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; }
        for (int c = 0; c < 3; c++) { const uint8_t v = (uint8_t)(sum[c] / n); *d++ = v; if (v < lo) lo = v; if (v > hi) hi = v; }
    }
    s->hash[s->n] = dp_dsy_hash(rgb, (size_t)w * h * 3);
    s->flat[s->n] = hi - lo <= o->tol;   // a blank picture fits everywhere and proves nothing
    s->frame[s->n++] = frame;
    return 1;
}

// The same picture as the one before: nothing to reduce again
static int strip_repeat(Strip *s, const Opt *o, uint32_t frame) {
    const size_t k = s->n - 1;
    if (s->n == s->cap) return -1;   // no room: the caller adds it the long way
    memcpy(s->px + s->n * o->cell_bytes, s->px + k * o->cell_bytes, o->cell_bytes);
    s->hash[s->n] = s->hash[k]; s->flat[s->n] = s->flat[k]; s->frame[s->n++] = frame;
    return 1;
}

static int load_scr(FILE *f, Strip *s, const Opt *o) {
    uint8_t hd[8], *rgb = NULL; uint16_t *raw = NULL; size_t cap = 0; int ok = 1;
    while (ok && s->n < o->limit && fread(hd, 1, 8, f) == 8) {
        const int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8; const size_t n = (size_t)w * h;
        if (!n) continue;
        if (n > cap) { free(raw); free(rgb); raw = malloc(n * 2); rgb = malloc(n * 3); cap = n; if (!raw || !rgb) { ok = 0; break; } }
        if (fread(raw, 2, n, f) != n) break;
        for (size_t i = 0; i < n; i++) {
            const unsigned r = raw[i] >> 11, g = raw[i] >> 5 & 63, b = raw[i] & 31;
            rgb[3 * i] = (uint8_t)(r << 3 | r >> 2); rgb[3 * i + 1] = (uint8_t)(g << 2 | g >> 4); rgb[3 * i + 2] = (uint8_t)(b << 3 | b >> 2);
        }
        ok = strip_add(s, o, hd[0] | hd[1] << 8 | hd[2] << 16 | (uint32_t)hd[3] << 24, rgb, w, h);
    }
    free(raw); free(rgb);
    return ok;
}

// The first word of frame_info is the time the frame took: one that took much more swallowed the end of another, and its picture and input with it
static void strip_length(Strip *s, uint32_t frame, uint32_t cycles) {
    if (s->lens == s->lcap) {
        const size_t cap = s->lcap ? s->lcap * 2 : 1024; uint32_t (*l)[2] = realloc(s->len, cap * sizeof *l);
        if (!l) return;
        s->len = l; s->lcap = cap;
    }
    s->len[s->lens][0] = frame; s->len[s->lens++][1] = cycles;
}
static int by_value(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }
static void long_frames(const char *name, const Strip *s) {
    uint32_t *v = s->lens ? malloc(s->lens * sizeof *v) : NULL; size_t found = 0;
    if (!v) return;
    for (size_t i = 0; i < s->lens; i++) v[i] = s->len[i][1];
    qsort(v, s->lens, sizeof *v, by_value);
    const double usual = v[s->lens / 2]; free(v);
    if (usual <= 0) return;
    for (size_t i = 0; i < s->lens; i++) if (s->len[i][1] > 1.5 * usual && ++found <= 8) printf("  %s %u lasted %.2f frames: %s\n", name, s->len[i][0], s->len[i][1] / usual, s->len[i][1] >= 2 * usual ? "it went over the end of another" : "its end came late");
    if (found > 8) printf("  %s: %zu more long frames\n", name, found - 8);
}

// The pictures of a DSY4 capture: a block of 16-bit red-low pixels (a console's own 15-bit words), whose size the caller gives
static int load_dsy(const char *path, Strip *s, const Opt *o) {
    DsyReader r; memset(&r, 0, sizeof r); DsyRec rec; const size_t n = (size_t)o->bw * o->bh; int got = 1, ok = 1;
    const char *const want[] = { o->block, "frame_info" };
    if (!n) { fputs("desync screens: a capture needs --picture BLOCK:WxH\n", stderr); return 0; }
    if (!dsy_open(&r, path, 0)) return 0;
    r.want = want; r.nwant = 2; r.in_progress = o->live;   // opening clears the reader
    uint8_t *rgb = malloc(n * 3);
    while (rgb && ok && s->n < o->limit && (got = dsy_next(&r, &rec)) == 1) {
        const DsyBlk *b = dsy_find(&rec, "frame_info");
        if (b && b->len >= 4) strip_length(s, rec.frame, b->d[0] | (uint32_t)b->d[1] << 8 | (uint32_t)b->d[2] << 16 | (uint32_t)b->d[3] << 24);
        b = dsy_find(&rec, o->block);
        if (b && b->len == 2 * n && b->same && s->n && strip_repeat(s, o, rec.frame) == 1) { dsy_rec_free(&rec); continue; }
        if (b && b->len == 2 * n) {
            for (size_t i = 0; i < n; i++) {
                const unsigned v = b->d[2 * i] | (unsigned)b->d[2 * i + 1] << 8;
                for (int c = 0; c < 3; c++) { const unsigned x = v >> (5 * c) & 31; rgb[3 * i + (size_t)c] = (uint8_t)(x << 3 | x >> 2); }
            }
            ok = strip_add(s, o, rec.frame, rgb, o->bw, o->bh);
        }
        dsy_rec_free(&rec);
    }
    ok = ok && rgb && got >= 0; free(rgb); dsy_close(&r);
    if (ok && !s->n) { fprintf(stderr, "desync screens: %s: no %dx%d picture in block %s\n", path, o->bw, o->bh, o->block); return 0; }
    return ok;
}

// Each picture arrives as a binary PPM, which carries its own size; a video frame is numbered from 1
static int load_video(const char *path, Strip *s, const Opt *o) {
    int fd = -1, ok = 1; Proc p; memset(&p, 0, sizeof p);
    const char *const args[] = { "ffmpeg", "-v", "error", "-nostdin", "-i", path, "-map", "0:v:0", "-fps_mode", "passthrough", "-c:v", "ppm", "-pix_fmt", "rgb24", "-f", "image2pipe" };
    for (size_t i = 0; i < sizeof args / sizeof *args; i++) sv_add(&p.argv, args[i]);
    if (o->limit != SIZE_MAX) { sv_add(&p.argv, "-frames:v"); sv_addf(&p.argv, "%zu", o->limit); }
    sv_add(&p.argv, "-");
    const pid_t pid = du_spawn(&p, &fd);
    sv_free(&p.argv);
    if (pid < 0) return 0;
    FILE *f = fdopen(fd, "rb"); uint8_t *rgb = NULL; size_t cap = 0; int w, h, max;
    while (ok && f && fscanf(f, "P6 %d %d %d", &w, &h, &max) == 3 && fgetc(f) != EOF && w > 0 && h > 0) {
        const size_t n = (size_t)w * h * 3;
        if (n > cap) { free(rgb); rgb = malloc(n); cap = n; if (!rgb) { ok = 0; break; } }
        if (fread(rgb, 1, n, f) != n) break;
        ok = strip_add(s, o, (uint32_t)s->n + 1, rgb, w, h);
    }
    free(rgb); if (f) fclose(f);
    return du_wait(pid, 0) == 0 && ok;
}

static int load(const char *path, Strip *s, const Opt *o) {
    FILE *f = fopen(path, "rb"); char m[4]; int ok;
    // a numbered picture sequence (frames/i%05d.ppm) names no file: ffmpeg reads the pattern itself
    if (!f && strchr(path, '%')) ok = load_video(path, s, o);
    else if (!f) { fprintf(stderr, "desync screens: cannot open %s\n", path); return 0; }
    else if (fread(m, 1, 4, f) == 4 && !memcmp(m, "DSC1", 4)) { ok = load_scr(f, s, o); fclose(f); }
    else if (!memcmp(m, "DSY4", 4)) { fclose(f); ok = load_dsy(path, s, o); }
    else { fclose(f); ok = load_video(path, s, o); }
    if (!ok || !s->n) { fprintf(stderr, "desync screens: no picture read from %s\n", path); return 0; }
    return 1;
}

// The box of the cells that differ between two pictures: with --cells at the picture size, its lines and columns.
static void print_box(const Strip *a, size_t i, const Strip *b, size_t j, const Opt *o) {
    int x0 = o->cw, y0 = o->ch, x1 = -1, y1 = -1; size_t n = 0;
    const uint8_t *p = a->px + i * o->cell_bytes, *q = b->px + j * o->cell_bytes;
    for (int y = 0; y < o->ch; y++) for (int x = 0; x < o->cw; x++, p += 3, q += 3) {
        if (abs(p[0] - q[0]) <= o->tol && abs(p[1] - q[1]) <= o->tol && abs(p[2] - q[2]) <= o->tol) continue;
        n++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (n) printf("      first: A %u against B %u, %zu cell(s), columns %d-%d, lines %d-%d of %dx%d\n",
                  a->frame[i], b->frame[j], n, x0, x1, y0, y1, o->cw, o->ch);
}

static double distance(const Strip *a, size_t i, const Strip *b, size_t j, const Opt *o) {
    const uint8_t *p = a->px + i * o->cell_bytes, *q = b->px + j * o->cell_bytes; const int cells = o->cw * o->ch; int off = 0;
    for (int k = 0; k < cells; k++, p += 3, q += 3) off += (abs(p[0] - q[0]) > o->tol) | (abs(p[1] - q[1]) > o->tol) | (abs(p[2] - q[2]) > o->tol);
    return 100.0 * off / cells;
}

static int within_threshold(double pct, const Opt *o) {
    return o->pct == 0 ? pct == 0 : pct < o->pct;
}

// How many pictures of the window starting at `i` fit at this offset; 0 as soon as fewer than `least` can
static int fits(const Strip *a, size_t i, const Strip *b, long shift, const Opt *o, int least) {
    int n = 0, seen = 0, solid = 0;
    const int len = (int)(a->n - i < (size_t)o->window ? a->n - i : (size_t)o->window);
    for (int k = 0; k < len; k++) {
        const long j = (long)i + k + shift;
        if (j >= 0 && (size_t)j < b->n && within_threshold(distance(a, i + k, b, (size_t)j, o), o)) { n++; solid += !a->flat[i + k]; }
        if (++seen - n > len - least) return 0;
    }
    return solid * 4 >= len ? n : 0;
}

static int bad(const char *what) { fprintf(stderr, "desync screens: %s\n", what); return 2; }

typedef struct { const char *path; Strip *s; const Opt *o; int ok; } Job;
static void *load_job(void *p) { Job *j = p; j->ok = load(j->path, j->s, j->o); return NULL; }

int dp_desync_screens(int argc, char **argv) {
    Opt o = { .cw = 30, .ch = 20, .tol = 24, .range = 900, .window = 60, .pct = 5.0, .limit = SIZE_MAX }; const char *path[2]; int np = 0, changes = 0;
    for (int i = 0; i < argc; i++) {
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (argv[i][0] != '-') { if (np == 2) return bad("two streams at most"); path[np++] = argv[i]; continue; }
        if (!strcmp(argv[i], "--changes")) { changes = 1; continue; }
        if (!strcmp(argv[i], "--in-progress")) { o.live = 1; continue; }   // a capture still being written ends at its last whole record
        if (!v) return bad("option without a value");
        if (!strcmp(argv[i], "--range")) o.range = atoi(v);
        else if (!strcmp(argv[i], "--window")) o.window = atoi(v);
        else if (!strcmp(argv[i], "--tol")) o.tol = atoi(v);
        else if (!strcmp(argv[i], "--pct")) o.pct = atof(v);
        else if (!strcmp(argv[i], "--limit")) o.limit = strtoull(v, NULL, 0);
        else if (!strcmp(argv[i], "--cells")) { if (sscanf(v, "%dx%d", &o.cw, &o.ch) != 2) return bad("--cells WxH"); }
        else if (!strcmp(argv[i], "--picture")) { if (sscanf(v, "%31[^:]:%dx%d", o.block, &o.bw, &o.bh) != 3 || o.bw < 1 || o.bh < 1) return bad("--picture BLOCK:WxH"); }
        else return bad("unknown option");
        i++;
    }
    if (np != 2) { fputs("usage: desync screens A B [--changes] [--range N] [--window N] [--tol N] [--pct P] [--cells WxH] [--limit N] [--picture BLOCK:WxH] [--in-progress]\n"
                         "       A, B: a .scr record, a DSY4 capture (its pictures are in BLOCK) a numbered sequence (i%05d.ppm) or a video (read through ffmpeg)\n", stderr); return 2; }
    if (o.cw < 1 || o.ch < 1 || o.cw > 1024 || o.ch > 1024 || o.window < 4 || o.range < 0 || o.tol < 0 || !o.limit) return bad("option out of range");
    o.cell_bytes = (size_t)o.cw * o.ch * 3;
    Strip a = { 0 }, b = { 0 };
    Job ja = { path[0], &a, &o, 0 }, jb = { path[1], &b, &o, 0 }; pthread_t t;   // two streams, two threads (a fifo of each side never waits for the other)
    const int threaded = !pthread_create(&t, NULL, load_job, &ja);
    if (!threaded) load_job(&ja);
    load_job(&jb);
    if (threaded) pthread_join(t, NULL);
    if (!ja.ok || !jb.ok) return 2;
    printf("%zu pictures against %zu\n", a.n, b.n);
    if (changes) {
        for (int stream = 0; stream < 2; stream++) {
            const Strip *s = stream ? &b : &a;
            for (size_t i = 1; i < s->n; i++) {
                const double pct = distance(s, i - 1, s, i, &o);
                if (!within_threshold(pct, &o)) printf("change %c %u -> %u %.2f%%\n", 'A' + stream, s->frame[i - 1], s->frame[i], pct);
            }
        }
    }
    long shift = 0; int placed = 0; size_t start = 0, off = 0, lost = 0, matched = 0, last = 0, segments = 0;
    size_t inexact = 0, run = SIZE_MAX, spansn = 0; char spans[256] = "";   // pictures that fit but are not equal to the pixel: a rendering difference, the program being in step
#define SPAN(end) do { if (run != SIZE_MAX) { if (spansn + 32 < sizeof spans) spansn += (size_t)snprintf(spans + spansn, sizeof spans - spansn, \
        " %u-%u", a.frame[run], a.frame[end]); run = SIZE_MAX; } } while (0)
#define EXACT(j) do { if (a.hash[i] != b.hash[j]) { inexact++; if (run == SIZE_MAX) run = i; } else if (run != SIZE_MAX) SPAN(i - 1); } while (0)
    const size_t none = SIZE_MAX; size_t gap = none;
#define SEGMENT(end) do { if (placed) { segments++; printf("  A %u-%u = B %u-%u  shift %+ld  (%zu differ, %zu not identical%s%s)\n", a.frame[start], a.frame[end], \
        b.frame[start + shift], b.frame[(end) + shift], (long)b.frame[start + shift] - (long)a.frame[start], off, inexact, inexact ? ": A" : "", spans); } } while (0)
#define GAP(end) do { if (gap != none) { printf("  A %u-%u  %s\n", a.frame[gap], a.frame[end], (end) + 1 == a.n ? "no offset fits to the end" : "no offset fits"); \
        if ((long)gap + shift >= 0 && gap + (size_t)shift < b.n) print_box(&a, gap, &b, gap + (size_t)shift, &o); gap = none; } } while (0)
    for (size_t i = 0; i < a.n; i++) {
        const long j = (long)i + shift;
        if (placed && gap == none && j >= 0 && (size_t)j < b.n && within_threshold(distance(&a, i, &b, (size_t)j, &o), &o)) { matched++; last = i; EXACT(j); continue; }
        const int len = (int)(a.n - i < (size_t)o.window ? a.n - i : (size_t)o.window); int best = 0; long at = 0;
        for (long k = 0; k <= 2L * o.range; k++) {   // nearest first: 0 -1 +1 -2 +2 ...
            const long s = shift + (k & 1 ? -(k + 1) / 2 : k / 2);
            // A segment must start inside B even if the rest of the window fits.
            if ((long)i + s < 0 || (size_t)((long)i + s) >= b.n) continue;
            const int n = fits(&a, i, &b, s, &o, best > len * 4 / 5 ? best + 1 : len * 4 / 5 + 1);
            if (n > best) { best = n; at = s; if (n == len) break; }
        }
        if (i) SPAN(i - 1);
        if (best) {
            if (!placed || at != shift || gap != none) {
                if (gap == none && placed) SEGMENT(i - 1);
                if (i) GAP(i - 1);
                shift = at; start = i; off = inexact = 0; placed = 1; spansn = 0; spans[0] = 0;
            }
            const long q = (long)i + shift;
            if (q >= 0 && (size_t)q < b.n && within_threshold(distance(&a, i, &b, (size_t)q, &o), &o)) { matched++; last = i; EXACT((size_t)q); } else off++;
        } else {
            if (gap == none) { if (placed) SEGMENT(i - 1); gap = i; }
            lost++;
        }
    }
    if (a.n) SPAN(a.n - 1);
    if (gap == none) SEGMENT(a.n - 1); else GAP(a.n - 1);
    long_frames("A", &a); long_frames("B", &b);
    const int diverged = lost && last + (size_t)o.window < a.n;
    if (diverged) printf("diverged: last picture in common A %u\n", matched ? a.frame[last] : 0);
    else printf("%s: %zu of %zu pictures in common, %zu segments\n", lost ? "transient" : "match", matched, a.n, segments);
    free(a.px); free(a.frame); free(a.flat); free(a.hash); free(a.len); free(b.len); free(b.px); free(b.frame); free(b.flat); free(b.hash);
    return diverged ? 1 : 0;
}
