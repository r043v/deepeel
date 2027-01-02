// desync first | timeline | timing: comparators of the traces and captures a desync session records.
//   first    first divergence between two timing traces, down to the bus cycle
//   timeline DSY4 differences across the shared movie frames of two captures
//   timing   event timing differences between two timing traces
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------------------------- TSV reader
typedef struct { char *buf; char **f; int n; } TRow;
typedef struct { FILE *fp; char *names[32]; int ncol; char *line; size_t cap; } TSV;

static void row_free(TRow *r) { free(r->buf); free(r->f); r->buf = NULL; r->f = NULL; r->n = 0; }
static int tsv_open(TSV *t, const char *path) {
    memset(t, 0, sizeof *t);
    t->fp = fopen(path, "r");
    if (!t->fp) { fprintf(stderr, "cannot open %s\n", path); return 0; }
    ssize_t n = getline(&t->line, &t->cap, t->fp);
    if (n <= 0) return 0;
    if (t->line[n - 1] == '\n') t->line[--n] = 0;
    for (char *p = t->line; t->ncol < 32; ) {
        char *e = strchr(p, '\t');
        t->names[t->ncol++] = strndup(p, e ? (size_t)(e - p) : strlen(p));
        if (!e) break;
        p = e + 1;
    }
    return 1;
}
static void tsv_close(TSV *t) { if (t->fp) fclose(t->fp); free(t->line); for (int i = 0; i < t->ncol; i++) free(t->names[i]); }
static int col(const TSV *t, const char *name) { for (int i = 0; i < t->ncol; i++) if (!strcmp(t->names[i], name)) return i; return -1; }
// next data row; fields beyond the line are "" (never NULL)
static int tsv_next(TSV *t, TRow *r) {
    ssize_t n = getline(&t->line, &t->cap, t->fp);
    if (n <= 0) return 0;
    while (n && (t->line[n - 1] == '\n' || t->line[n - 1] == '\r')) t->line[--n] = 0;
    r->buf = strdup(t->line);
    r->f = calloc((size_t)t->ncol + 1, sizeof *r->f);
    r->n = t->ncol;
    char *p = r->buf;
    for (int i = 0; i < t->ncol; i++) {
        r->f[i] = p;
        char *e = p ? strchr(p, '\t') : NULL;
        if (e) { *e = 0; p = e + 1; } else { p = NULL; if (i + 1 < t->ncol) for (int k = i + 1; k < t->ncol; k++) r->f[k] = (char *)""; if (i + 1 < t->ncol) break; }
    }
    return 1;
}

// ---------------------------------------------------------------------------------------------- first
typedef struct { long frame, line, clock; char unit[8]; uint32_t addr; char value[24]; } Ev;
typedef struct { Ev *e; size_t n, cap; } Evs;

static int unit_bit(const char *u) { return !strcmp(u, "write") ? 1 : !strcmp(u, "read") ? 2 : !strcmp(u, "cpu") ? 4 : 0; }
static uint32_t g_alo = 0, g_ahi = 0xffffffffu;   // --addr-range LO:HI (hex): only the bus events in this window
static int load_ev(const char *path, int kinds, long first, long last, Evs *out) {
    TSV t; TRow r;
    if (!tsv_open(&t, path)) return 0;
    int cf = col(&t, "frame"), cl = col(&t, "line"), cu = col(&t, "unit"), cc = col(&t, "cpu_clock"), cp = col(&t, "pc"), ca = col(&t, "a");
    if (cf < 0 || cl < 0 || cu < 0 || cc < 0 || cp < 0 || ca < 0) { fprintf(stderr, "%s: not a timing trace\n", path); tsv_close(&t); return 0; }
    while (tsv_next(&t, &r)) {
        long fr = atol(r.f[cf]);
        if (fr > last) { row_free(&r); break; }
        if (fr >= first && (unit_bit(r.f[cu]) & kinds) && (strcmp(r.f[cu], "cpu") ? (uint32_t)strtoul(r.f[cp], NULL, 16) >= g_alo && (uint32_t)strtoul(r.f[cp], NULL, 16) <= g_ahi : 1)) {
            if (out->n == out->cap) { out->cap = out->cap ? out->cap * 2 : 4096; out->e = realloc(out->e, out->cap * sizeof *out->e); }
            Ev *e = &out->e[out->n++];
            e->frame = fr; e->line = atol(r.f[cl]); e->clock = atol(r.f[cc]);
            snprintf(e->unit, sizeof e->unit, "%s", r.f[cu]); e->addr = (uint32_t)strtoul(r.f[cp], NULL, 16);
            snprintf(e->value, sizeof e->value, "%s", r.f[ca]);
        }
        row_free(&r);
    }
    tsv_close(&t);
    return 1;
}
static void show_ev(const char *tag, const Ev *e) {
    if (!e) printf("  %s: (end of events)\n", tag);
    else printf("  %s: f%ld line %ld clk %ld %s %06x = %s\n", tag, e->frame, e->line, e->clock, e->unit, e->addr, e->value);
}
// --loops: two machines leave a wait loop after a different number of turns, and their traces then differ at the first
// poll without anything being wrong.  Repeated blocks (period up to LOOP_MAX) are folded to one turn, and a difference
// made only of addresses already run just before it is stepped over.  What remains is code one side alone ran.
enum { LOOP_MAX = 16, LOOP_SKIP = 64, LOOP_MATCH = 8, LOOP_NEAR = 1024, LOOP_LATE = 4 };
// bus events keep their value: a loop that counts in memory is not folded, and a different value is a difference
static int same_addr(const Ev *x, const Ev *y) { return x->addr == y->addr && !strcmp(x->unit, y->unit) && (x->unit[0] == 'c' || !strcmp(x->value, y->value)); }
static void fold_loops(Evs *t) {
    size_t n = 0;
    for (size_t i = 0; i < t->n; i++) {
        t->e[n++] = t->e[i];
        for (size_t p = 1; p <= LOOP_MAX && n >= 2 * p; p++) {
            size_t k = 0;
            while (k < p && same_addr(&t->e[n - 1 - k], &t->e[n - 1 - k - p])) k++;
            if (k == p) { n -= p; p = 0; }
        }
    }
    t->n = n;
}
// every skipped event of `from` was already run among the events before `at` in `t`
static int loop_only(const Evs *from, size_t i, size_t skip, const Evs *t, size_t at) {
    // a short slip (an interrupt taken an instruction later) may have run last long ago
    const size_t lo = skip > LOOP_LATE && at > LOOP_NEAR ? at - LOOP_NEAR : 0;
    for (size_t k = i; k < i + skip; k++) {
        size_t q = at + LOOP_MAX < t->n ? at + LOOP_MAX : t->n;
        while (q > lo && !same_addr(&from->e[k], &t->e[q - 1])) q--;
        if (q == lo) return 0;
    }
    return 1;
}
// --drift with --loops: also print the matched events where the clock offset between the two sides changes, so a re-run
// string instruction or a wait loop does not stop the scan.
static long delta_of(const Ev *x, const Ev *y);
static int loop_compare(const Evs *a, const Evs *b, long context, long drift, long drift_min) {
    size_t i = 0, j = 0, steps = 0;
    long lastd = 0, shown = 0; int have = 0;
    while (i < a->n && j < b->n) {
        if (same_addr(&a->e[i], &b->e[j])) {
            if (drift && shown < drift) {
                const long d = delta_of(&a->e[i], &b->e[j]);
                if (have && labs(d - lastd) >= drift_min) {
                    printf("offset %+ld -> %+ld (%+ld) after event %zu / %zu:\n", lastd, d, d - lastd, i - 1, j - 1);
                    show_ev("ref   ", &a->e[i - 1]); show_ev("cand  ", &b->e[j - 1]); shown++;
                }
                lastd = d; have = 1;
            }
            i++; j++; continue;
        }
        int found = 0;
        for (size_t total = 1; total <= LOOP_SKIP && !found; total++)
            for (size_t di = 0; di <= total && !found; di++) {
                size_t dj = total - di, k = 0;
                if (i + di > a->n || j + dj > b->n) continue;
                while (k < LOOP_MATCH && i + di + k < a->n && j + dj + k < b->n && same_addr(&a->e[i + di + k], &b->e[j + dj + k])) k++;
                if (k < LOOP_MATCH && i + di + k < a->n && j + dj + k < b->n) continue;
                if ((i || j) && (!loop_only(a, i, di, b, j) || !loop_only(b, j, dj, a, i))) continue;   // the captures start at different points
                i += di; j += dj; found = 1; steps++;
            }
        if (found) continue;
        printf("first difference outside wait loops: reference event %zu, candidate event %zu (%zu loop phase differences before)\n", i, j, steps);
        for (size_t k = i > (size_t)context ? i - (size_t)context : 0; k < i; k++) show_ev("both  ", &a->e[k]);
        for (size_t k = 0; k <= (size_t)context; k++) {
            if (i + k < a->n) show_ev("ref   ", &a->e[i + k]);
            if (j + k < b->n) show_ev("cand  ", &b->e[j + k]);
        }
        return 1;
    }
    printf("same code outside wait loops (%zu loop phase differences; %zu reference and %zu candidate events left at the end)\n",
           steps, a->n - i, b->n - j);
    return 0;
}

static int same(const Ev *x, const Ev *y) { return !strcmp(x->unit, y->unit) && x->addr == y->addr && !strcmp(x->value, y->value); }
static long delta_of(const Ev *x, const Ev *y) { return (y->frame - x->frame) * 262 * 1364 + (y->line - x->line) * 1364 + y->clock - x->clock; }

static int cmp_u32(const void *x, const void *y) { uint32_t a = *(const uint32_t *)x, b = *(const uint32_t *)y; return a < b ? -1 : a > b; }

// --final-words: per frame, compare the bytes finally written, not the event stream. Needed on MD where BizHawk's bus hook reports the
// 68000 accesses (a word write = one event at an even address, value up to $ffff, width unknown) while m0boy reports every byte.
// A reference value <= $ff at an even address is ambiguous (byte write, or word $00vv): either reading is accepted when the candidate fits.
static int final_words(const Evs *a, const Evs *b, long context) {
    size_t span = (size_t)g_ahi - g_alo + 2; if (span > (1u << 24) + 2) span = (1u << 24) + 2;
    uint16_t *R = calloc(span, 2), *C = calloc(span, 2); uint8_t *cov = calloc(span, 1);   // value | 0x100 when written
    if (!R || !C || !cov) { fprintf(stderr, "desync first: out of memory\n"); return 2; }
    size_t ia = 0, ib = 0; long shown = 0, frames = 0;
    typedef struct { uint32_t a; unsigned v; } Amb;
    while (ia < a->n || ib < b->n) {
        long f = ia < a->n && (ib >= b->n || a->e[ia].frame <= b->e[ib].frame) ? a->e[ia].frame : b->e[ib].frame;
        size_t sa = ia, sb = ib; Amb *amb = NULL; size_t na = 0;
        for (; ia < a->n && a->e[ia].frame == f; ia++) {
            const Ev *e = &a->e[ia]; unsigned v = (unsigned)strtoul(e->value, NULL, 16); size_t o = e->addr - g_alo;
            if (o + 1 >= span) continue;
            if (strlen(e->value) > 2) { R[o] = (v >> 8 & 0xff) | 0x100; R[o + 1] = (v & 0xff) | 0x100; }
            else if (e->addr & 1) R[o] = v | 0x100;
            else { amb = realloc(amb, (na + 1) * sizeof *amb); amb[na++] = (Amb){ e->addr, v }; }
        }
        for (; ib < b->n && b->e[ib].frame == f; ib++) { const Ev *e = &b->e[ib]; size_t o = e->addr - g_alo; if (o < span) C[o] = ((unsigned)strtoul(e->value, NULL, 16) & 0xff) | 0x100; }
        int bad = 0;
        for (size_t k = 0; k < na; k++) {
            size_t o = amb[k].a - g_alo; unsigned v = amb[k].v;
            if ((C[o] & 0x1ff) == 0x100 && (C[o + 1] & 0x1ff) == (v | 0x100)) { cov[o] = cov[o + 1] = 1; R[o] = 0x100; R[o + 1] = v | 0x100; }   // word $00vv
            else if ((C[o] & 0x1ff) == (v | 0x100)) { cov[o] = 1; R[o] = v | 0x100; }   // byte vv
            else { R[o] = v | 0x100; }   // neither reading fits: report as a plain byte difference below
        }
        for (size_t o = 0; o < span; o++) {
            if (R[o] == C[o]) continue;
            if (!bad) printf("first FINAL-STATE difference at frame %ld (%zu ref / %zu cand events in the frame)\n", f, ia - sa, ib - sb);
            bad = 1;
            if (shown < context * 8) { printf("  %06x: ref %s%02x   cand %s%02x\n", (unsigned)(o + g_alo), R[o] ? "" : "(none) ", R[o] & 0xff, C[o] ? "" : "(none) ", C[o] & 0xff); shown++; }
        }
        if (bad) { free(amb); free(R); free(C); free(cov); return 1; }
        frames++;
        for (size_t k = sa; k < ia; k++) { size_t o = a->e[k].addr - g_alo; if (o + 1 < span) R[o] = R[o + 1] = 0; }
        for (size_t k = sb; k < ib; k++) { size_t o = b->e[k].addr - g_alo; if (o < span) C[o] = 0; }
        free(amb);
    }
    printf("%ld frames: the final written bytes agree\n", frames);
    free(R); free(C); free(cov); return 0;
}

int dp_desync_first(int argc, char **argv) {
    const char *ref = NULL, *cand = NULL;
    int kinds = 0; long first = 1, last = 0xffffffffL, tol = -1, context = 3, drift = 0, drift_min = 2; int common = 0, finalw = 0, loops = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--unit") && i + 1 < argc) { int b = unit_bit(argv[++i]); if (!b) { fprintf(stderr, "desync first: --unit write|read|cpu\n"); return 2; } kinds |= b; }
        else if (!strcmp(a, "--first-frame") && i + 1 < argc) first = atol(argv[++i]);
        else if (!strcmp(a, "--last-frame") && i + 1 < argc) last = atol(argv[++i]);
        else if (!strcmp(a, "--time-tolerance") && i + 1 < argc) tol = atol(argv[++i]);
        else if (!strcmp(a, "--common-only")) common = 1;
        else if (!strcmp(a, "--final-words")) finalw = 1;
        else if (!strcmp(a, "--loops")) loops = 1;
        else if (!strcmp(a, "--addr-range") && i + 1 < argc) { if (sscanf(argv[++i], "%x:%x", &g_alo, &g_ahi) != 2) { fprintf(stderr, "desync first: --addr-range LO:HI (hex)\n"); return 2; } }
        else if (!strcmp(a, "--context") && i + 1 < argc) context = atol(argv[++i]);
        else if (!strcmp(a, "--drift") && i + 1 < argc) drift = atol(argv[++i]);
        else if (!strcmp(a, "--drift-min") && i + 1 < argc) drift_min = atol(argv[++i]);
        else if (a[0] != '-' && !ref) ref = a;
        else if (a[0] != '-' && !cand) cand = a;
        else { fprintf(stderr, "desync first: unknown option %s\n", a); return 2; }
    }
    if (!ref || !cand) { fprintf(stderr, "usage: desync first REF.tsv CAND.tsv [--unit write|read|cpu]... [--first-frame N] [--last-frame N] [--time-tolerance N] [--common-only] [--addr-range LO:HI] [--final-words] [--loops] [--context N] [--drift N] [--drift-min N]\n"); return 2; }
    if (!kinds) kinds = 1;
    Evs a = {0}, b = {0};
    if (!load_ev(ref, kinds, first, last, &a) || !load_ev(cand, kinds, first, last, &b)) return 2;
    if (loops) {
        fold_loops(&a); fold_loops(&b);
        printf("%zu reference / %zu candidate events with wait loops folded\n", a.n, b.n);
        int rc = loop_compare(&a, &b, context, drift, drift_min); free(a.e); free(b.e); return rc;
    }
    if (finalw) { int rc = final_words(&a, &b, context); return rc; }
    if (common) {
        uint32_t *sa = malloc((a.n + 1) * sizeof *sa), *sb = malloc((b.n + 1) * sizeof *sb);
        for (size_t k = 0; k < a.n; k++) sa[k] = a.e[k].addr;
        for (size_t k = 0; k < b.n; k++) sb[k] = b.e[k].addr;
        qsort(sa, a.n, sizeof *sa, cmp_u32); qsort(sb, b.n, sizeof *sb, cmp_u32);
        for (int side = 0; side < 2; side++) {
            Evs *me = side ? &b : &a; const uint32_t *oth = side ? sa : sb; size_t no = side ? a.n : b.n, k = 0;
            for (size_t q = 0; q < me->n; q++)
                if (bsearch(&me->e[q].addr, oth, no, sizeof *oth, cmp_u32)) me->e[k++] = me->e[q];
            me->n = k;
        }
        free(sa); free(sb);
    }
    printf("%zu reference / %zu candidate events\n", a.n, b.n);
    size_t both = a.n < b.n ? a.n : b.n;
    int have_timing = 0; size_t t_i = 0; long t_delta = 0;
    if (drift) {
        long shown = 0, lastd = 0; int have = 0;
        for (size_t i = 0; i < both; i++) {
            if (!same(&a.e[i], &b.e[i])) { printf("drift scan stops at the content difference (event %zu)\n", i); break; }
            long d = delta_of(&a.e[i], &b.e[i]);
            if (have && labs(d - lastd) >= drift_min && i) {
                printf("offset %+ld -> %+ld (%+ld) after event %zu:\n", lastd, d, d - lastd, i - 1);
                show_ev("ref   ", &a.e[i - 1]); show_ev("cand  ", &b.e[i - 1]);
                if (++shown >= drift) break;
            }
            lastd = d; have = 1;
        }
    }
    size_t i;
    for (i = 0; i < both; i++) {
        if (!same(&a.e[i], &b.e[i])) {
            printf("first CONTENT difference at event %zu\n", i);
            for (size_t k = i > (size_t)context ? i - (size_t)context : 0; k < i; k++) show_ev("both  ", &a.e[k]);
            show_ev("ref   ", &a.e[i]); show_ev("cand  ", &b.e[i]);
            for (size_t k = i + 1; k < both && k < i + 1 + (size_t)context; k++) { show_ev("ref+  ", &a.e[k]); show_ev("cand+ ", &b.e[k]); }
            break;
        }
        if (tol >= 0 && !have_timing) {
            long d = delta_of(&a.e[i], &b.e[i]);
            if (labs(d) > tol) { have_timing = 1; t_i = i; t_delta = d; }
        }
    }
    if (i == both) {
        if (a.n != b.n) {
            printf("streams agree for %zu events, then one ends\n", both);
            show_ev("ref   ", a.n > both ? &a.e[both] : NULL); show_ev("cand  ", b.n > both ? &b.e[both] : NULL);
        } else printf("streams identical in content\n");
    }
    if (have_timing) {
        printf("first TIMING difference > %ld clocks at event %zu: %+ld master clocks\n", tol, t_i, t_delta);
        show_ev("ref   ", &a.e[t_i]); show_ev("cand  ", &b.e[t_i]);
    }
    free(a.e); free(b.e);
    return 0;
}

// ---------------------------------------------------------------------------------------------- timeline
#include "dsy4/reader.h"
typedef DsyBlk Dom;
typedef DsyRec Frame;
typedef DsyReader Cap;
static void frame_free(Frame *fr) { dsy_rec_free(fr); }
// 1 frame read, 0 end (or an incomplete record while in progress), -1 error
static int cap_next(Cap *c, Frame *fr) {
    int r = dsy_next(c, fr);
    if (r == 1 && fr->n != (unsigned)c->nwant) { fprintf(stderr, "%s: a requested domain is missing at frame %u\n", c->path, fr->frame); frame_free(fr); return -1; }
    return r;
}
// The next candidate record, renumbered into the reference's frames; the records a negative shift puts before frame 0 are skipped.
static int cap_next_shifted(Cap *c, Frame *fr, long shift) {
    int r;
    while ((r = cap_next(c, fr)) > 0 && (int64_t)fr->frame + shift < 0) frame_free(fr);
    if (r > 0) fr->frame += (uint32_t)shift;
    return r;
}
static int cap_open(Cap *c, const char *path, const char **want, int nwant, int in_progress, int aligned_only) {
    if (!dsy_open(c, path, aligned_only)) return 0;
    c->want = want; c->nwant = nwant; c->in_progress = in_progress; c->check_order = 1;
    return 1;
}
static const Dom *dom_find(const Frame *f, const char *n) { return dsy_find(f, n); }

// ---------------------------------------------------------------------------------------------- auto alignment
// Captures recorded from different starting points (a reference that begins at movie frame 4400, a candidate that
// begins at its own frame 1) share no frame number even when they are the same run.  The shift is found on the
// content of one stable domain: every sampled candidate frame must meet an equal reference frame at the same shift.
typedef struct { uint32_t frame; uint64_t hash; } AlignFrame;
static int align_cmp_long(const void *x, const void *y) { const long a = *(const long *)x, b = *(const long *)y; return a < b ? -1 : a > b; }

static uint64_t align_hash(const uint8_t *d, uint32_t n) {
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i = 0; i < n; i++) { h ^= d[i]; h *= 1099511628211ull; }
    return h;
}

static int align_collect(const char *path, const char *domain, AlignFrame **out, size_t *n) {
    DsyReader r;
    if (!dsy_open(&r, path, 0)) return 0;
    const char *want[1] = { domain };
    r.want = want; r.nwant = 1; r.check_order = 1; r.quiet = 1;
    AlignFrame *v = NULL; size_t k = 0, cap = 0;
    DsyRec rec = {0};
    int st;
    while ((st = dsy_next(&r, &rec)) == 1) {
        const DsyBlk *b = dsy_find(&rec, domain);
        if (!b) { fprintf(stderr, "desync align: %s: no %s at frame %u\n", path, domain, rec.frame); dsy_rec_free(&rec); free(v); dsy_close(&r); return 0; }
        if (k == cap) { cap = cap ? cap * 2 : 256; v = realloc(v, cap * sizeof *v); if (!v) { dsy_rec_free(&rec); dsy_close(&r); return 0; } }
        v[k].frame = rec.frame; v[k].hash = align_hash(b->d, b->len); k++;
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (st < 0 || !k) { free(v); return 0; }
    *out = v; *n = k;
    return 1;
}

// Finds the shift S with candidate frame f pairing reference frame f+S on `domain`.  Three consecutive frame
// hashes name the position: a single frame repeats too often (idle menus, a static picture), three in a row do
// not.  Every candidate triple votes for the reference frame that carries the same three hashes; the shift with
// the most votes wins, and an equal runner-up is refused (the content cannot name the origin).
static uint64_t align_triple(uint64_t x, uint64_t y, uint64_t z) {
    uint64_t h = x * 0x9e3779b97f4a7c15ull;
    h ^= y + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h ^= z + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h ? h : 1;
}
static int align_streams(const char *pa, const char *pb, const char *domain, long max_shift,
                         long *out_shift, long *matched, long *overlap) {
    AlignFrame *a = NULL, *b = NULL; size_t na = 0, nb = 0;
    if (!align_collect(pa, domain, &a, &na) || !align_collect(pb, domain, &b, &nb)) { free(a); free(b); return 0; }
    if (na < 3 || nb < 3) { free(a); free(b); fprintf(stderr, "desync align: captures too short for a three-frame signature\n"); return 0; }
    // open-addressed {(triple hash) -> first reference frame}; first occurrence is enough for a vote
    size_t cap = 1; while (cap < na * 2) cap <<= 1;
    uint64_t *key = calloc(cap, sizeof *key);
    uint32_t *at = calloc(cap, sizeof *at);
    if (!key || !at) { free(a); free(b); free(key); free(at); return 0; }
    for (size_t j = 0; j + 2 < na; j++) {
        const uint64_t h = align_triple(a[j].hash, a[j + 1].hash, a[j + 2].hash);
        size_t k = (size_t)h & (cap - 1);
        while (key[k] && key[k] != h) k = (k + 1) & (cap - 1);
        if (!key[k]) { key[k] = h; at[k] = (uint32_t)j; }
    }
    long *votes = malloc((nb - 2) * sizeof *votes); size_t nv = 0;
    for (size_t i = 0; i + 2 < nb; i++) {
        const uint64_t h = align_triple(b[i].hash, b[i + 1].hash, b[i + 2].hash);
        size_t k = (size_t)h & (cap - 1);
        while (key[k] && key[k] != h) k = (k + 1) & (cap - 1);
        if (!key[k]) continue;
        const long s = (long)a[at[k]].frame - (long)b[i].frame;
        if (max_shift > 0 && labs(s) > max_shift) continue;
        votes[nv++] = s;
    }
    free(key); free(at);
    if (!nv) { free(a); free(b); free(votes); fprintf(stderr, "desync align: no three-frame signature is shared on %s\n", domain); return 0; }
    qsort(votes, nv, sizeof *votes, align_cmp_long);
    size_t best_at = 0, best_n = 0, second_n = 0; long best = votes[0];
    for (size_t i = 0; i < nv; ) {
        size_t j = i + 1; while (j < nv && votes[j] == votes[i]) j++;
        const size_t n = j - i;
        if (n > best_n) { second_n = best_n; best_n = n; best = votes[i]; best_at = i; }
        else if (n > second_n) second_n = n;
        i = j;
    }
    (void)best_at;
    if (best_n == second_n) {
        free(a); free(b); free(votes);
        fprintf(stderr, "desync align: several shifts explain %zu signatures each on %s (periodic data)\n", best_n, domain);
        return 0;
    }
    // matched/overlap: sampled frames of the winning shift, as the standalone report promises
    const size_t step = nb > 512 ? nb / 512 : 1;
    long match = 0, seen = 0;
    for (size_t i = 0; i < nb; i += step) {
        const int64_t target = (int64_t)b[i].frame + best;
        if (target < (int64_t)a[0].frame || target > (int64_t)a[na - 1].frame) continue;
        size_t l = 0, h = na;
        while (l < h) { size_t m = l + (h - l) / 2; if (a[m].frame < (uint32_t)target) l = m + 1; else h = m; }
        if (l >= na || a[l].frame != (uint32_t)target) continue;
        seen++; match += a[l].hash == b[i].hash;
    }
    free(a); free(b); free(votes);
    *out_shift = best; *matched = match; *overlap = seen;
    return 1;
}

int dp_desync_align(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL, *domain = NULL; long max_shift = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc) domain = argv[++i];
        else if (!strcmp(argv[i], "--max-shift") && i + 1 < argc) max_shift = atol(argv[++i]);
        else if (argv[i][0] != '-' && !pa) pa = argv[i];
        else if (argv[i][0] != '-' && !pb) pb = argv[i];
        else { fprintf(stderr, "desync align: unknown option %s\n", argv[i]); return 2; }
    }
    if (!pa || !pb || !domain || max_shift < 0) {
        fprintf(stderr, "usage: desync align REF.dsy CAND.dsy --domain NAME [--max-shift N]\n");
        return 2;
    }
    long shift, matched, overlap;
    if (!align_streams(pa, pb, domain, max_shift, &shift, &matched, &overlap)) return 2;
    printf("shift %ld: candidate frame f pairs reference frame f%+ld (%ld/%ld sampled frames equal on %s)\n",
           shift, shift, matched, overlap, domain);
    return 0;
}

// ---------------------------------------------------------------------------------------------- phase
// Ranges excluded from a comparison.  A TAS state has two parts that are not game state: the stack scratch
// above the live stack pointer, and the program counter of the instruction that happened to be executing at
// the frame boundary.  --ignore-range DOMAIN:LO:HI (hex) states that rule explicitly, next to the report.
typedef struct { char name[DSY_NAME_MAX]; uint32_t lo, hi; } PhaseIgnore;
static int phase_ignored(const PhaseIgnore *ig, int n, const char *name, size_t off) {
    for (int i = 0; i < n; i++)
        if (!strcmp(ig[i].name, name) && off >= ig[i].lo && off <= ig[i].hi) return 1;
    return 0;
}

// Two emulators stop a movie frame at different points of the same instruction stream: a write that one
// has already issued is still pending in the other.  A block that differs at frame N is therefore not a
// divergence when it equals that block at frame N-1 or N+1 on the other side.  What remains is a real state
// difference; `phase` counts both, so a full run can be declared identical up to the frame boundary.
typedef struct { DsyReader r; DsyRec f; int got, end; } PhaseStream;
static int phase_open(PhaseStream *s, const char *path, const char *const *want, int nwant) {
    memset(s, 0, sizeof *s);
    if (!dsy_open(&s->r, path, 0)) return 0;
    s->r.want = want; s->r.nwant = nwant; s->r.check_order = 1; s->r.in_progress = 1;
    return 1;
}
static int phase_next(PhaseStream *s) {
    if (s->f.b) { dsy_rec_free(&s->f); memset(&s->f, 0, sizeof s->f); }
    if (s->end) return 0;
    int r = dsy_next(&s->r, &s->f);
    if (r == 1) { s->got = 1; return 1; }
    s->end = 1; s->got = 0;
    return r < 0 ? -1 : 0;
}
static void phase_close(PhaseStream *s) { if (s->f.b) dsy_rec_free(&s->f); dsy_close(&s->r); }
static int phase_block_eq(const DsyRec *x, const DsyRec *y, const char *name) {
    const DsyBlk *a = dsy_find(x, name), *b = dsy_find(y, name);
    return a && b && a->len == b->len && !memcmp(a->d, b->d, a->len);
}

int dp_desync_phase(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL, *domains[32]; int nd = 0;
    PhaseIgnore ign[32]; int nig = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc && nd < 32) domains[nd++] = argv[++i];
        else if (!strcmp(argv[i], "--ignore-range") && i + 1 < argc && nig < 32) {
            char *v = argv[++i], *c1 = strchr(v, ':'), *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
            if (!c2) { fprintf(stderr, "desync phase: --ignore-range DOMAIN:LO:HI (hex)\n"); return 2; }
            snprintf(ign[nig].name, sizeof ign[nig].name, "%.*s", (int)(c1 - v) < DSY_NAME_MAX - 1 ? (int)(c1 - v) : DSY_NAME_MAX - 1, v);
            ign[nig].lo = (uint32_t)strtoul(c1 + 1, NULL, 16); ign[nig].hi = (uint32_t)strtoul(c2 + 1, NULL, 16);
            if (ign[nig].lo > ign[nig].hi) { fprintf(stderr, "desync phase: invalid range %s\n", v); return 2; }
            nig++;
        }
        else if (argv[i][0] != '-' && !pa) pa = argv[i];
        else if (argv[i][0] != '-' && !pb) pb = argv[i];
        else { fprintf(stderr, "desync phase: unknown option %s\n", argv[i]); return 2; }
    }
    if (!pa || !pb) { fprintf(stderr, "usage: desync phase REF.dsy CAND.dsy [--domain NAME]... [--ignore-range DOMAIN:LO:HI]...\n"); return 2; }
    PhaseStream A, B; memset(&A, 0, sizeof A); memset(&B, 0, sizeof B);
    const char *const *want = nd ? domains : NULL;
    if (!phase_open(&A, pa, want, nd) || !phase_open(&B, pb, want, nd)) { phase_close(&A); phase_close(&B); return 2; }
    if (phase_next(&A) < 1 || phase_next(&B) < 1) { phase_close(&A); phase_close(&B); fprintf(stderr, "desync phase: a capture is empty\n"); return 2; }
    DsyRec a_cur = A.f, a_next = {0}, b_cur = B.f, b_next = {0};  // ownership moves below
    memset(&A.f, 0, sizeof A.f); memset(&B.f, 0, sizeof B.f);
    if (phase_next(&A) < 0 || phase_next(&B) < 0) { dsy_rec_free(&a_cur); dsy_rec_free(&b_cur); phase_close(&A); phase_close(&B); return 2; }
    a_next = A.f; b_next = B.f; memset(&A.f, 0, sizeof A.f); memset(&B.f, 0, sizeof B.f);
    DsyRec a_prev = {0}, b_prev = {0};
    long compared = 0, phase_frames = 0, hard_frames = 0;
    int first_hard = 0; char first_name[DSY_NAME_MAX] = ""; uint32_t first_frame = 0;
    while (a_cur.frame && b_cur.frame) {
        if (a_cur.frame != b_cur.frame) { fprintf(stderr, "desync phase: frame numbering differs (%u/%u)\n", a_cur.frame, b_cur.frame); break; }
        compared++;
        int phased = 0, hard = 0;
        for (unsigned k = 0; k < a_cur.n && k <= b_cur.n; k++) {
            const DsyBlk *x = &a_cur.b[k];
            const DsyBlk *y = dsy_find(&b_cur, x->name);
            if (!y) continue;
            if (x->len == y->len && !memcmp(x->d, y->d, x->len)) continue;
            const size_t n = x->len < y->len ? x->len : y->len;
            const int crc = strlen(x->name) > 4 && !strcmp(x->name + strlen(x->name) - 4, "_crc");
            if (crc) {
                if (phase_ignored(ign, nig, x->name, 0) && phase_ignored(ign, nig, x->name, x->len ? x->len - 1 : 0)) continue;
                // A whole-bank CRC only says that bank moved; the neighbour frame decides whether it is the same move.
                const int ahead = (a_prev.b && phase_block_eq(&a_prev, &b_cur, x->name)) ||
                                  (b_prev.b && phase_block_eq(&a_cur, &b_prev, x->name));
                const int behind = (a_next.frame && phase_block_eq(&a_next, &b_cur, x->name)) ||
                                   (b_next.frame && phase_block_eq(&a_cur, &b_next, x->name));
                if (ahead || behind) phased = 1;
                else {
                    hard = 1;
                    if (!first_hard) { first_hard = 1; first_frame = a_cur.frame; snprintf(first_name, sizeof first_name, "%s", x->name); }
                }
                continue;
            }
            const DsyBlk *ap = a_prev.b ? dsy_find(&a_prev, x->name) : NULL; const DsyBlk *an = a_next.frame ? dsy_find(&a_next, x->name) : NULL;
            const DsyBlk *bp = b_prev.b ? dsy_find(&b_prev, x->name) : NULL; const DsyBlk *bn = b_next.frame ? dsy_find(&b_next, x->name) : NULL;
            int block_phased = 0, block_hard = 0;
            for (size_t i = 0; i < n; i++) {
                if (x->d[i] == y->d[i] || phase_ignored(ign, nig, x->name, i)) continue;
                // Byte-level: the same byte written one frame earlier or later on the other core.
                const int ok = (ap && ap->len == x->len && y->d[i] == ap->d[i]) ||
                               (an && an->len == x->len && y->d[i] == an->d[i]) ||
                               (bp && bp->len == y->len && x->d[i] == bp->d[i]) ||
                               (bn && bn->len == y->len && x->d[i] == bn->d[i]);
                if (ok) block_phased = 1; else block_hard = 1;
            }
            if (block_phased) phased = 1;
            if (block_hard) {
                hard = 1;
                if (!first_hard) { first_hard = 1; first_frame = a_cur.frame; snprintf(first_name, sizeof first_name, "%s", x->name); }
            }
        }
        phase_frames += phased;
        hard_frames += hard;
        // advance one frame: prev <- cur, cur <- next, next <- read
        if (a_prev.b) dsy_rec_free(&a_prev);
        if (b_prev.b) dsy_rec_free(&b_prev);
        a_prev = a_cur; b_prev = b_cur;
        a_cur = a_next; b_cur = b_next;
        memset(&a_next, 0, sizeof a_next); memset(&b_next, 0, sizeof b_next);
        int ra = phase_next(&A), rb = phase_next(&B);
        if (ra < 0 || rb < 0) { if (a_cur.b) dsy_rec_free(&a_cur); if (b_cur.b) dsy_rec_free(&b_cur); phase_close(&A); phase_close(&B); return 2; }
        if (ra > 0) { a_next = A.f; memset(&A.f, 0, sizeof A.f); }
        if (rb > 0) { b_next = B.f; memset(&B.f, 0, sizeof B.f); }
    }
    if (a_prev.b) dsy_rec_free(&a_prev);
    if (b_prev.b) dsy_rec_free(&b_prev);
    if (a_cur.b) dsy_rec_free(&a_cur); if (b_cur.b) dsy_rec_free(&b_cur);
    if (a_next.b) dsy_rec_free(&a_next); if (b_next.b) dsy_rec_free(&b_next);
    phase_close(&A); phase_close(&B);
    if (nig) {
        printf("excluded from the TAS state: ");
        for (int i = 0; i < nig; i++) printf("%s%s:%x-%x", i ? ", " : "", ign[i].name, ign[i].lo, ign[i].hi);
        printf("\n");
    }
    printf("%ld compared, %ld frame(s) with a boundary-phase write, %ld persistent frame(s)\n", compared, phase_frames, hard_frames);
    if (first_hard) printf("first persistent difference: frame %u block %s\n", first_frame, first_name);
    else printf("identical over %ld frame(s) up to the frame boundary\n", compared);
    return first_hard ? 1 : 0;
}

int dp_desync_timeline(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL, *domains[32]; int nd = 0, in_progress = 0, persistent = 0; long offsets = 4, sustain = 0, min_diffs = 0, shift = 0;
    int64_t extract = -1;
    const char *align_domain = NULL; long max_shift = 0;
    uint32_t selected_frame = 0;
    struct { char name[32]; uint32_t lo, hi; } ranges[32]; int nr = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc && nd < 32) domains[nd++] = argv[++i];
        else if (!strcmp(argv[i], "--offsets") && i + 1 < argc) offsets = atol(argv[++i]);
        else if (!strcmp(argv[i], "--in-progress")) in_progress = 1;
        else if (!strcmp(argv[i], "--persistent")) persistent = 1;
        else if (!strcmp(argv[i], "--sustain") && i + 1 < argc) sustain = atol(argv[++i]);
        else if (!strcmp(argv[i], "--min-diffs") && i + 1 < argc) min_diffs = atol(argv[++i]);
        else if (!strcmp(argv[i], "--shift") && i + 1 < argc) shift = atol(argv[++i]);
        else if (!strcmp(argv[i], "--frame") && i + 1 < argc) {
            const char *arg = argv[++i];
            char *end;
            const unsigned long frame = strtoul(arg, &end, 10);
            if (end == arg || *end || *arg == '-' || !frame || frame > UINT32_MAX) {
                fprintf(stderr, "desync timeline: invalid --frame %s\n", arg);
                return 2;
            }
            selected_frame = (uint32_t)frame;
        }
        else if (!strcmp(argv[i], "--extract") && i + 1 < argc) {
            const char *arg = argv[++i];
            char *end;
            errno = 0;
            unsigned long value = strtoul(arg, &end, arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X') ? 16 : 10);
            if (!isdigit((unsigned char)*arg) || *end || errno == ERANGE || value > UINT32_MAX) {
                fprintf(stderr, "desync timeline: invalid --extract %s\n", arg);
                return 2;
            }
            extract = value;
        }
        else if (!strcmp(argv[i], "--align") && i + 1 < argc) align_domain = argv[++i];
        else if (!strcmp(argv[i], "--max-shift") && i + 1 < argc) max_shift = atol(argv[++i]);
        else if (!strcmp(argv[i], "--range") && i + 1 < argc && nr < 32) {
            char *s = argv[++i], *c1 = strchr(s, ':'), *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
            if (!c2) { fprintf(stderr, "desync timeline: --range DOMAIN:START:STOP\n"); return 2; }
            snprintf(ranges[nr].name, sizeof ranges[nr].name, "%.*s", (int)(c1 - s) < 31 ? (int)(c1 - s) : 31, s);
            ranges[nr].lo = (uint32_t)strtoul(c1 + 1, NULL, 0); ranges[nr].hi = (uint32_t)strtoul(c2 + 1, NULL, 0); nr++;
        } else if (argv[i][0] != '-' && !pa) pa = argv[i];
        else if (argv[i][0] != '-' && !pb) pb = argv[i];
        else { fprintf(stderr, "desync timeline: unknown option %s\n", argv[i]); return 2; }
    }
    if (!pa || !pb || !nd || offsets < 0 || max_shift < 0) { fprintf(stderr, "usage: desync timeline REF.dsy CAND.dsy --domain NAME... [--align DOMAIN] [--max-shift N] [--offsets N] [--range D:START:STOP] [--in-progress] [--persistent] [--sustain N] [--min-diffs M] [--shift S] [--frame N] [--extract OFFSET]\n"); return 2; }
    if (align_domain) {   // a common origin found on the content, instead of the record offsets two sessions started from
        long matched = 0, overlap = 0;
        if (selected_frame) { fprintf(stderr, "desync timeline: --align and --frame are exclusive\n"); return 2; }
        if (!align_streams(pa, pb, align_domain, max_shift, &shift, &matched, &overlap)) return 2;
        fprintf(stderr, "timeline: aligned on %s: shift %ld, %ld/%ld sampled frames equal\n", align_domain, shift, matched, overlap);
    }
    if (selected_frame && (shift > (long)selected_frame ||
                           shift < (int64_t)selected_frame - UINT32_MAX)) {
        fprintf(stderr, "desync timeline: candidate frame outside the capture frame range\n");
        return 2;
    }
    const uint32_t candidate_frame = selected_frame - (uint32_t)shift;
    Cap ca, cb;
    // A selected pair can be compared even when neither capture is movie-aligned.
    const int version = selected_frame || align_domain ? 0 : 1;   // aligned captures only unless a frame or domain alignment is asked
    if (!cap_open(&ca, pa, domains, nd, in_progress, version) ||
        !cap_open(&cb, pb, domains, nd, in_progress, version)) return 2;
    Frame a = {0}, b = {0};
    int ra = cap_next(&ca, &a), rb = cap_next(&cb, &b);
    if (selected_frame) {
        while (ra > 0 && a.frame < selected_frame) { frame_free(&a); ra = cap_next(&ca, &a); }
        while (rb > 0 && b.frame < candidate_frame) { frame_free(&b); rb = cap_next(&cb, &b); }
    }
    if (rb > 0 && (int64_t)b.frame + shift < 0) { frame_free(&b); rb = cap_next_shifted(&cb, &b, shift); }
    else if (rb > 0) b.frame += (uint32_t)shift;   // --shift S: candidate frame f pairs with reference frame f+S
    long compared = 0, skipped = 0, last_compared = 0, mism[32] = {0};
    long streak = 0, first_bad = -1, first_sust = -1, nruns = 0, runcap = 0; struct { long start, len; } *runs = NULL;
    while (ra > 0 && rb > 0) {
        if (selected_frame && (a.frame != selected_frame || b.frame != selected_frame)) break;
        if (a.frame == b.frame) {
            compared++; last_compared = (long)a.frame;
            long ftot = 0;
            if (extract >= 0) {
                const Dom *l = dom_find(&a, domains[0]), *r = dom_find(&b, domains[0]);
                if (!l || !r || (uint32_t)extract >= l->len || (uint32_t)extract >= r->len) { fprintf(stderr, "desync timeline: --extract offset outside %s\n", domains[0]); return 2; }
                printf("f%u: %02x %02x\n", a.frame, l->d[extract], r->d[extract]);
                if (selected_frame) break;
                frame_free(&a); frame_free(&b); ra = cap_next(&ca, &a); rb = cap_next_shifted(&cb, &b, shift);
                continue;
            }
            for (int k = 0; k < nd; k++) {
                const Dom *l = dom_find(&a, domains[k]), *r = dom_find(&b, domains[k]);
                if (!l || !r) { fprintf(stderr, "desync timeline: frame %u: missing domain %s\n", a.frame, domains[k]); return 2; }
                if (l->len != r->len) { fprintf(stderr, "desync timeline: frame %u: unequal sizes for %s\n", a.frame, domains[k]); return 2; }
                uint32_t lo = 0, hi = l->len;
                for (int q = 0; q < nr; q++) if (!strcmp(ranges[q].name, domains[k])) { lo = ranges[q].lo; hi = ranges[q].hi; }
                if (lo > hi || hi > l->len) { fprintf(stderr, "desync timeline: invalid range for %s\n", domains[k]); return 2; }
                if (!memcmp(l->d + lo, r->d + lo, hi - lo)) continue;
                long count = 0, listed = 0; char changes[4096] = "";
                for (uint32_t x = lo; x < hi; x++) if (l->d[x] != r->d[x]) {
                    count++;
                    if (listed < offsets && strlen(changes) < sizeof changes - 40) { char t[48]; snprintf(t, sizeof t, " %#x=%02x/%02x", x, l->d[x], r->d[x]); strcat(changes, t); listed++; }
                }
                mism[k]++; ftot += count;
                printf("f%u %s: %ld bytes%s\n", a.frame, domains[k], count, changes);
            }
            if (ftot > min_diffs) {
                if (first_bad < 0) first_bad = a.frame;
                if (++streak == 1) {
                    if (nruns == runcap) { runcap = runcap ? runcap * 2 : 64; runs = realloc(runs, runcap * sizeof *runs); }
                    runs[nruns].start = a.frame; runs[nruns++].len = 0;
                }
                runs[nruns - 1].len++;
                if (sustain > 0 && streak == sustain && first_sust < 0) first_sust = a.frame - sustain + 1;
            } else streak = 0;
            if (selected_frame) break;
            frame_free(&a); frame_free(&b); ra = cap_next(&ca, &a); rb = cap_next_shifted(&cb, &b, shift);
        } else if (a.frame < b.frame) { skipped++; streak = 0; frame_free(&a); ra = cap_next(&ca, &a); }
        else { skipped++; streak = 0; frame_free(&b); rb = cap_next_shifted(&cb, &b, shift); }
    }
    if (ra < 0 || rb < 0) return 2;
    if (selected_frame) {
        frame_free(&a); frame_free(&b);
        dsy_close(&ca); dsy_close(&cb);
        if (!compared) {
            fprintf(stderr, "desync timeline: no pair at reference frame %u\n", selected_frame);
            return 2;
        }
        printf("reference frame %u, candidate frame %u\n", selected_frame, candidate_frame);
    } else {
        skipped += (ra > 0) + (rb > 0);
        for (Frame f = {0}; ra > 0 && (frame_free(&a), (ra = cap_next(&ca, &a)) > 0); ) skipped++, (void)f;
        for (Frame f = {0}; rb > 0 && (frame_free(&b), (rb = cap_next(&cb, &b)) > 0); ) skipped++, (void)f;
    }
    if (!compared) { fprintf(stderr, "desync timeline: the streams have no shared frame numbers\n"); return 2; }
    if (extract >= 0) {
        printf("%ld compared, %ld unpaired; extracted %s+0x%x\n", compared, skipped, domains[0], (unsigned)extract);
        return 0;
    }
    printf("%ld compared, %ld unpaired; frames with differences by domain: ", compared, skipped);
    int idx[32]; for (int i = 0; i < nd; i++) idx[i] = i;
    for (int i = 0; i < nd; i++) for (int j = i + 1; j < nd; j++) if (strcmp(domains[idx[j]], domains[idx[i]]) < 0) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    int any = 0;
    for (int i = 0; i < nd; i++) { printf("%s%s=%ld", i ? ", " : "", domains[idx[i]], mism[idx[i]]); any |= mism[idx[i]] != 0; }
    printf("\n");
    if (sustain > 0) {
        printf("first difference %ld, first sustained(%ld) %ld\n", first_bad, sustain, first_sust);
        printf("longest difference runs:");
        for (int t = 0; t < 8 && t < nruns; t++) {
            long bi = t; for (long j = t + 1; j < nruns; j++) if (runs[j].len > runs[bi].len) bi = j;
            long ts = runs[t].start, tl = runs[t].len; runs[t].start = runs[bi].start; runs[t].len = runs[bi].len; runs[bi].start = ts; runs[bi].len = tl;
            printf("%s f%ld+%ld", t ? "," : "", runs[t].start, runs[t].len);
        }
        printf("\n");
    }
    if (persistent) {
        int stuck = 0;
        for (long t = 0; t < nruns; t++)
            if (runs[t].start + runs[t].len - 1 == last_compared) { stuck = 1; printf("persistent difference at f%ld+%ld\n", runs[t].start, runs[t].len); }
        printf("persistent state over %ld compared frame(s): %s (%ld transient run(s))\n",
               compared, stuck ? "DIVERGED" : "identical", nruns);
        free(runs);
        return stuck;
    }
    free(runs);
    return any;
}

// ---------------------------------------------------------------------------------------------- timing
typedef struct { TRow r; long frame; } TEv;
typedef struct { TEv *e; size_t n, cap; } TEvs;
typedef struct { TSV t; int cf, cl, cu; int units; long first_frame, last_frame, first_line, last_line; uint32_t *addr; int naddr; TRow pend; int has_pend; int done; int cpc; } TStream;

static const char *const SEQ_FIELDS[] = { "line","unit","cpu_clock","apu_clock_or_credit","pc","op","a","x","y","sp","out0","out1","out2","out3","state", NULL };
static int unit_mask(const char *u) { return !strcmp(u, "cpu") ? 1 : !strcmp(u, "smp") ? 2 : !strcmp(u, "read") ? 4 : !strcmp(u, "write") ? 8 : 0; }
static const char *fld(const TStream *s, const TRow *r, const char *name) { int c = col(&s->t, name); return c >= 0 && c < r->n && r->f[c] ? r->f[c] : ""; }

static int ts_accept(TStream *s, const TRow *r) {
    long fr = atol(r->f[s->cf]);
    if (fr < s->first_frame) return 0;
    if (!(unit_mask(r->f[s->cu]) & s->units)) return 0;
    long ln = atol(r->f[s->cl]);
    if (ln < s->first_line || ln > s->last_line) return 0;
    if (s->naddr) {
        uint32_t pc = (uint32_t)strtoul(r->f[s->cpc], NULL, 16); int hit = 0;
        for (int i = 0; i < s->naddr; i++) hit |= s->addr[i] == pc;
        if (!hit) return 0;
    }
    return 1;
}
// fill `row` with the next accepted event; 0 at the end
static int ts_event(TStream *s, TRow *row, long *frame) {
    if (s->has_pend) { *row = s->pend; s->has_pend = 0; *frame = atol(row->f[s->cf]); return 1; }
    TRow r;
    while (!s->done && tsv_next(&s->t, &r)) {
        long fr = atol(r.f[s->cf]);
        if (fr > s->last_frame) { row_free(&r); s->done = 1; break; }
        if (ts_accept(s, &r)) { *row = r; *frame = fr; return 1; }
        row_free(&r);
    }
    return 0;
}
// all events of the next frame
static int ts_frame(TStream *s, TEvs *out, long *frame) {
    TRow r; long fr;
    for (size_t i = 0; i < out->n; i++) row_free(&out->e[i].r);
    out->n = 0;
    if (!ts_event(s, &r, &fr)) return 0;
    *frame = fr;
    for (;;) {
        if (out->n == out->cap) { out->cap = out->cap ? out->cap * 2 : 1024; out->e = realloc(out->e, out->cap * sizeof *out->e); }
        out->e[out->n].r = r; out->e[out->n].frame = fr; out->n++;
        if (!ts_event(s, &r, &fr)) break;
        if (fr != *frame) { s->pend = r; s->has_pend = 1; break; }
    }
    return 1;
}

static void describe(const TStream *s, const TRow *r) {
    if (!r) { printf("(end of events)"); return; }
    static const char *const f[] = { "line","unit","cpu_clock","apu_clock_or_credit","pc","op","a","x","y","sp","out0","out1","out2","out3" };
    for (size_t i = 0; i < sizeof f / sizeof *f; i++) printf("%s%s=%s", i ? " " : "", f[i], fld(s, r, f[i]));
    const char *st = fld(s, r, "state");
    if (*st) printf(" %s", st);
}
static const char *seq_value(const TStream *s, const TRow *r, const char *field, char *buf, size_t cap) {
    if (strncmp(field, "state.", 6)) return fld(s, r, field);
    char key[64]; snprintf(key, sizeof key, "%s=", field + 6);
    const char *st = fld(s, r, "state"), *p = st;
    while (*p) {
        while (*p == ' ') p++;
        if (!strncmp(p, key, strlen(key))) { const char *v = p + strlen(key); size_t n = strcspn(v, " "); snprintf(buf, cap, "%.*s", (int)n, v); return buf; }
        p += strcspn(p, " ");
    }
    return NULL;
}

typedef struct { long clocks_per_line, min_change; const char *clock; } TOpt;
typedef struct { long ai, bi, off; } Pair;

static int cmp_long(const void *x, const void *y) { long a = *(const long *)x, b = *(const long *)y; return a < b ? -1 : a > b; }

// Pairs reference/candidate events with the same (unit pc a x y sp) key, only when that key occurs equally often on both sides.
static size_t make_pairs(const TStream *sa, const TStream *sb, const TEvs *a, const TEvs *b, const TOpt *o, Pair **out) {
    typedef struct { char *key; long cnt_a, cnt_b; long *cand; long used; size_t nc; } Slot;
    size_t cap = 1; while (cap < (a->n + b->n) * 2 + 8) cap <<= 1;
    Slot *tab = calloc(cap, sizeof *tab);
    char kb[512];
    #define KEY(S, R) (snprintf(kb, sizeof kb, "%s|%s|%s|%s|%s|%s", fld(S, R, "unit"), fld(S, R, "pc"), fld(S, R, "a"), fld(S, R, "x"), fld(S, R, "y"), fld(S, R, "sp")), kb)
    #define FIND(K) ({ uint64_t h = 1469598103934665603ull; for (const char *q = (K); *q; q++) h = (h ^ (unsigned char)*q) * 1099511628211ull; \
        size_t i_ = h & (cap - 1); while (tab[i_].key && strcmp(tab[i_].key, (K))) i_ = (i_ + 1) & (cap - 1); \
        if (!tab[i_].key) { tab[i_].key = strdup(K); } &tab[i_]; })
    for (size_t i = 0; i < a->n; i++) FIND(KEY(sa, &a->e[i].r))->cnt_a++;
    for (size_t j = 0; j < b->n; j++) {
        Slot *s = FIND(KEY(sb, &b->e[j].r));
        s->cand = realloc(s->cand, (s->nc + 1) * sizeof *s->cand); s->cand[s->nc++] = (long)j; s->cnt_b++;
    }
    Pair *pairs = malloc((a->n + 1) * sizeof *pairs); size_t np = 0;
    for (size_t i = 0; i < a->n; i++) {
        Slot *s = FIND(KEY(sa, &a->e[i].r));
        if (s->cnt_a != s->cnt_b || s->used >= (long)s->nc) continue;
        long j = s->cand[s->used++];
        const char *oa = fld(sa, &a->e[i].r, "op"), *ob = fld(sb, &b->e[j].r, "op");
        if (strcmp(oa, ob) && strcmp(oa, "-1") && strcmp(ob, "-1")) continue;
        long off = (atol(fld(sb, &b->e[j].r, "line")) - atol(fld(sa, &a->e[i].r, "line"))) * o->clocks_per_line
                 + atol(fld(sb, &b->e[j].r, o->clock)) - atol(fld(sa, &a->e[i].r, o->clock));
        pairs[np++] = (Pair){ (long)i, j, off };
    }
    for (size_t i = 0; i < cap; i++) { free(tab[i].key); free(tab[i].cand); }
    free(tab);
    *out = pairs;
    return np;
}

static void frame_offsets(const TStream *sa, const TStream *sb, long frame, const TEvs *a, const TEvs *b, const TOpt *o) {
    Pair *p; size_t n = make_pairs(sa, sb, a, b, o, &p);
    long *vals = malloc((n + 1) * sizeof *vals), *uniq = malloc((n + 1) * sizeof *uniq), *cnt = malloc((n + 1) * sizeof *cnt); size_t nu = 0;
    for (size_t i = 0; i < n; i++) {   // counts in first-seen order, as Counter does
        size_t k; for (k = 0; k < nu && uniq[k] != p[i].off; k++);
        if (k == nu) { uniq[nu] = p[i].off; cnt[nu++] = 0; }
        cnt[k]++;
    }
    for (size_t i = 1; i < nu; i++) for (size_t j = i; j > 0 && cnt[j] > cnt[j - 1]; j--) { long t = cnt[j]; cnt[j] = cnt[j - 1]; cnt[j - 1] = t; t = uniq[j]; uniq[j] = uniq[j - 1]; uniq[j - 1] = t; }
    printf("f%ld: %zu paired of %zu/%zu; candidate-reference clocks {", frame, n, a->n, b->n);
    for (size_t i = 0; i < nu && i < 8; i++) printf("%s%ld: %ld", i ? ", " : "", uniq[i], cnt[i]);
    printf("}\n");
    for (size_t i = 1; i < n; i++) {
        long change = p[i].off - p[i - 1].off;
        if (p[i].ai == p[i - 1].ai + 1 && p[i].bi == p[i - 1].bi + 1 && labs(change) >= o->min_change)
            printf("  line %s after %s: %+ld -> %+ld (%+ld)\n", fld(sa, &a->e[p[i].ai].r, "line"), fld(sa, &a->e[p[i - 1].ai].r, "pc"), p[i - 1].off, p[i].off, change);
    }
    free(p); free(vals); free(uniq); free(cnt);
    (void)sb;
}

typedef struct { char unit[8]; uint32_t addr; long *d; size_t n, cap; double med; } Cost;
static int cost_cmp(const void *x, const void *y) {
    const Cost *a = x, *b = y; double ka = -(double)a->n * a->med, kb = -(double)b->n * b->med;
    ka = ka < 0 ? -ka : ka; kb = kb < 0 ? -kb : kb;
    if (ka != kb) return ka > kb ? -1 : 1;   // larger |count*median| first
    int c = strcmp(a->unit, b->unit); if (c) return c;
    return a->addr < b->addr ? -1 : a->addr > b->addr;
}
static void frame_costs(const TStream *sa, const TStream *sb, long frame, const TEvs *a, const TEvs *b, const TOpt *o) {
    Pair *p; size_t n = make_pairs(sa, sb, a, b, o, &p);
    Cost *c = NULL; size_t nc = 0;
    for (size_t i = 0; i + 1 < n; i++) {
        if (p[i + 1].ai != p[i].ai + 1 || p[i + 1].bi != p[i].bi + 1) continue;
        if (strcmp(fld(sa, &a->e[p[i].ai].r, "line"), fld(sa, &a->e[p[i + 1].ai].r, "line")) ||
            strcmp(fld(sb, &b->e[p[i].bi].r, "line"), fld(sb, &b->e[p[i + 1].bi].r, "line"))) continue;
        const char *u = fld(sa, &a->e[p[i].ai].r, "unit"); uint32_t ad = (uint32_t)strtoul(fld(sa, &a->e[p[i].ai].r, "pc"), NULL, 16);
        size_t k; for (k = 0; k < nc && (strcmp(c[k].unit, u) || c[k].addr != ad); k++);
        if (k == nc) { c = realloc(c, (nc + 1) * sizeof *c); memset(&c[nc], 0, sizeof *c); snprintf(c[nc].unit, sizeof c[nc].unit, "%s", u); c[nc].addr = ad; nc++; }
        if (c[k].n == c[k].cap) { c[k].cap = c[k].cap ? c[k].cap * 2 : 8; c[k].d = realloc(c[k].d, c[k].cap * sizeof *c[k].d); }
        c[k].d[c[k].n++] = p[i + 1].off - p[i].off;
    }
    size_t m = 0;
    for (size_t k = 0; k < nc; k++) {
        qsort(c[k].d, c[k].n, sizeof *c[k].d, cmp_long);
        c[k].med = c[k].n % 2 ? (double)c[k].d[c[k].n / 2] : (c[k].d[c[k].n / 2 - 1] + c[k].d[c[k].n / 2]) / 2.0;
        if (fabs(c[k].med) >= (double)o->min_change) c[m++] = c[k]; else free(c[k].d);
    }
    qsort(c, m, sizeof *c, cost_cmp);
    printf("f%ld: candidate-reference cost for adjacent paired events within one scanline\n", frame);
    for (size_t k = 0; k < m; k++) { printf("  %s %06x: median %+g, %zu observations\n", c[k].unit, c[k].addr, c[k].med, c[k].n); free(c[k].d); }
    free(c); free(p);
}

static int ts_open(TStream *s, const char *path, int units, long ff, long lf, long fl, long ll, uint32_t *addr, int naddr) {
    memset(s, 0, sizeof *s);
    if (!tsv_open(&s->t, path)) return 0;
    s->cf = col(&s->t, "frame"); s->cl = col(&s->t, "line"); s->cu = col(&s->t, "unit"); s->cpc = col(&s->t, "pc");
    if (s->cf < 0 || s->cl < 0 || s->cu < 0 || s->cpc < 0) { fprintf(stderr, "desync timing: %s: not a timing trace\n", path); return 0; }
    s->units = units; s->first_frame = ff; s->last_frame = lf; s->first_line = fl; s->last_line = ll; s->addr = addr; s->naddr = naddr;
    return 1;
}

static void compare_sequence(long frame, const TStream *sa, const TStream *sb, const TEvs *a, const TEvs *b, char **fields, int nf) {
    size_t n = a->n > b->n ? a->n : b->n;
    for (size_t i = 0; i < n; i++) {
        const TRow *x = i < a->n ? &a->e[i].r : NULL, *y = i < b->n ? &b->e[i].r : NULL;
        int diff = !x || !y;
        for (int k = 0; !diff && k < nf; k++) {
            char b1[128], b2[128];
            const char *v1 = seq_value(sa, x, fields[k], b1, sizeof b1), *v2 = seq_value(sb, y, fields[k], b2, sizeof b2);
            diff = (!v1 != !v2) || (v1 && strcmp(v1, v2));
        }
        if (!diff) continue;
        printf("f%ld: first sequence difference at event %zu\n", frame, i + 1);
        if (i) { printf("  preceding reference "); describe(sa, &a->e[i - 1].r); printf("\n"); }
        printf("  reference "); describe(sa, x); printf("\n");
        printf("  candidate "); describe(sb, y); printf("\n");
        return;
    }
}

int dp_desync_timing(int argc, char **argv) {
    const char *ref = NULL, *cand = NULL; int units = 0, events = 0, cost = 0;
    long ff = 1, lf = 0xffffffffL, fl = 0, ll = 0xffffffffL; TOpt o = { 1368, 42, "cpu_clock" };
    uint32_t addr[256]; int naddr = 0; char *seq[32]; int nseq = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        #define NEXT (i + 1 < argc ? argv[++i] : (fprintf(stderr, "desync timing: %s needs a value\n", a), exit(2), (char *)0))
        if (!strcmp(a, "--unit")) { int m = unit_mask(NEXT); if (!m) { fprintf(stderr, "desync timing: --unit cpu|smp|read|write\n"); return 2; } units |= m; }
        else if (!strcmp(a, "--first-frame")) ff = atol(NEXT);
        else if (!strcmp(a, "--last-frame")) lf = atol(NEXT);
        else if (!strcmp(a, "--first-line")) fl = atol(NEXT);
        else if (!strcmp(a, "--last-line")) ll = atol(NEXT);
        else if (!strcmp(a, "--events")) events = 1;
        else if (!strcmp(a, "--cost-summary")) cost = 1;
        else if (!strcmp(a, "--sequence")) {
            char *f = NEXT; int ok = 0;
            for (int k = 0; SEQ_FIELDS[k]; k++) ok |= !strcmp(f, SEQ_FIELDS[k]);
            ok |= !strncmp(f, "state.", 6) && f[6];
            if (!ok) { fprintf(stderr, "desync timing: unknown timing field: %s\n", f); return 2; }
            if (nseq < 32) seq[nseq++] = f;
        }
        else if (!strcmp(a, "--address") && naddr < 256) addr[naddr++] = (uint32_t)strtoul(NEXT, NULL, 0);
        else if (!strcmp(a, "--clocks-per-line")) o.clocks_per_line = atol(NEXT);
        else if (!strcmp(a, "--clock")) { o.clock = NEXT; if (strcmp(o.clock, "cpu_clock") && strcmp(o.clock, "apu_clock_or_credit")) { fprintf(stderr, "desync timing: --clock cpu_clock|apu_clock_or_credit\n"); return 2; } }
        else if (!strcmp(a, "--min-change")) o.min_change = atol(NEXT);
        else if (a[0] != '-' && !ref) ref = a;
        else if (a[0] != '-' && !cand) cand = a;
        else { fprintf(stderr, "desync timing: unknown option %s\n", a); return 2; }
    }
    if (!ref || !cand) { fprintf(stderr, "usage: desync timing REF.tsv CAND.tsv [--unit cpu|smp|read|write]... [--events|--sequence FIELD...|--cost-summary] [--first-frame N] [--last-frame N] [--first-line N] [--last-line N] [--address A]... [--clocks-per-line N] [--clock cpu_clock|apu_clock_or_credit] [--min-change N]\n"); return 2; }
    if (!units) units = 1;
    if (o.min_change <= 0 || o.clocks_per_line <= 0 || ff < 1 || ff > lf || fl < 0 || fl > ll) { fprintf(stderr, "desync timing: invalid timing range\n"); return 2; }
    TStream sa, sb;
    if (!ts_open(&sa, ref, units, ff, lf, fl, ll, addr, naddr) || !ts_open(&sb, cand, units, ff, lf, fl, ll, addr, naddr)) return 2;
    if (events) {
        TStream *ss[2] = { &sa, &sb }; const char *names[2] = { "reference", "candidate" };
        for (int k = 0; k < 2; k++) { TRow r; long fr; while (ts_event(ss[k], &r, &fr)) { printf("%s f%ld ", names[k], fr); describe(ss[k], &r); printf("\n"); row_free(&r); } }
        return 0;
    }
    TEvs a = {0}, b = {0}; long fa = 0, fb = 0;
    int ha = ts_frame(&sa, &a, &fa), hb = ts_frame(&sb, &b, &fb);
    TEvs empty = {0};
    while (ha || hb) {
        long frame = ha && hb ? (fa < fb ? fa : fb) : ha ? fa : fb;
        const TEvs *x = ha && fa == frame ? &a : &empty, *y = hb && fb == frame ? &b : &empty;
        if (nseq) compare_sequence(frame, &sa, &sb, x, y, seq, nseq);
        else if (cost) frame_costs(&sa, &sb, frame, x, y, &o);
        else frame_offsets(&sa, &sb, frame, x, y, &o);
        if (ha && fa == frame) ha = ts_frame(&sa, &a, &fa);
        if (hb && fb == frame) hb = ts_frame(&sb, &b, &fb);
    }
    return 0;
}
