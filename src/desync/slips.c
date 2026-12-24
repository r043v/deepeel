// desync slips A.dsy B.dsy [--domain NAME]... [--hold N] [--show K]: finds the frame counters the program itself keeps in its memory,
// then the frames where one side's counter moves and the other's does not.  A slow load or a missed deadline shows as a lag that opens at
// one frame and stays, where a byte comparison only shows two memories that never agree again.
// A counter is a byte that steps by one (modulo 256) over most frames of its active life, on both sides; nothing about the machine is known.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsy4/reader.h"

enum { MAX_DOM = 32, MAX_COUNTERS = 64 };
typedef struct { char name[DSY_NAME_MAX]; uint32_t len; uint32_t *ones, *moves; uint8_t *prev; } Dom;
typedef struct { unsigned n; Dom d[MAX_DOM]; } Side;
typedef struct { unsigned dom; uint32_t at, score; } Counter;
typedef struct { uint32_t frame, last; int lag; } Lag;   // A's value minus B's, held from `frame` to `last`
typedef struct { Lag *v; size_t n; } Lags;

static void side_free(Side *s) {
    for (unsigned i = 0; i < s->n; i++) { free(s->d[i].ones); free(s->d[i].moves); free(s->d[i].prev); }
}

static int learn(const char *path, const char **want, int nwant, Side *s, uint32_t *records) {
    DsyReader r = {0}; DsyRec rec = {0}; int st;
    if (!dsy_open(&r, path, 0)) return 0;
    if (nwant) { r.want = want; r.nwant = nwant; }
    while ((st = dsy_next(&r, &rec)) == 1) {
        ++*records;
        for (unsigned i = 0; i < rec.n; i++) {
            const DsyBlk *b = &rec.b[i]; unsigned k = 0;
            while (k < s->n && strcmp(s->d[k].name, b->name)) k++;
            if (k == s->n) {
                if (k == MAX_DOM || !b->len) continue;
                Dom *d = &s->d[s->n];
                memcpy(d->name, b->name, sizeof d->name); d->len = b->len;
                d->ones = calloc(b->len, sizeof *d->ones); d->moves = calloc(b->len, sizeof *d->moves); d->prev = malloc(b->len);
                if (!d->ones || !d->moves || !d->prev) { fprintf(stderr, "desync slips: out of memory\n"); exit(2); }
                memcpy(d->prev, b->d, b->len); s->n++;
                continue;
            }
            Dom *d = &s->d[k];
            if (b->len != d->len || b->same) continue;
            for (uint32_t o = 0; o < d->len; o++) {
                const uint8_t step = (uint8_t)(b->d[o] - d->prev[o]);
                if (step) { d->moves[o]++; d->ones[o] += step == 1; }
            }
            memcpy(d->prev, b->d, d->len);
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    return st == 0;
}

static int by_score(const void *a, const void *b) {
    const Counter *x = a, *y = b;
    return x->score != y->score ? (x->score < y->score) - (x->score > y->score) : x->dom != y->dom ? (x->dom > y->dom) - (x->dom < y->dom) : (x->at > y->at) - (x->at < y->at);
}

static const Dom *twin(const Side *s, const Dom *d) {
    for (unsigned i = 0; i < s->n; i++) if (!strcmp(s->d[i].name, d->name) && s->d[i].len == d->len) return &s->d[i];
    return NULL;
}

// Next record holding a frame number >= f; 0 at the end.
static int reach(DsyReader *r, DsyRec *rec, uint32_t f, int *open) {
    while (!*open || rec->frame < f) {
        if (*open) dsy_rec_free(rec);
        *open = dsy_next(r, rec) == 1;
        if (!*open) return 0;
    }
    return 1;
}

static void keep(Lags *l, Lag g, unsigned hold) {
    if (g.last - g.frame + 1 < hold) return;
    if (l->n && l->v[l->n - 1].lag == g.lag) { l->v[l->n - 1].last = g.last; return; }
    Lag *v = realloc(l->v, (l->n + 1) * sizeof *v);
    if (!v) { fprintf(stderr, "desync slips: out of memory\n"); exit(2); }
    l->v = v; l->v[l->n++] = g;
}

int dp_desync_slips(int argc, char **argv) {
    const char *want[MAX_DOM]; int nwant = 0; unsigned hold = 8, show = 4;
    if (argc < 2) { fprintf(stderr, "usage: desync slips A.dsy B.dsy [--domain NAME]... [--hold N] [--show K]\n"); return 2; }
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc && nwant < MAX_DOM) want[nwant++] = argv[++i];
        else if (!strcmp(argv[i], "--hold") && i + 1 < argc) hold = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--show") && i + 1 < argc) show = (unsigned)atoi(argv[++i]);
        else { fprintf(stderr, "desync slips: unknown option %s\n", argv[i]); return 2; }
    }
    if (!hold) hold = 1;
    if (!show || show > MAX_COUNTERS) show = MAX_COUNTERS;
    Side a = {0}, b = {0}; uint32_t na = 0, nb = 0;
    if (!learn(argv[0], want, nwant, &a, &na) || !learn(argv[1], want, nwant, &b, &nb)) { side_free(&a); side_free(&b); return 2; }
    // Candidates: at least an eighth of the run, and nineteen steps in twenty are +1.
    Counter *c = NULL; size_t n = 0, cap = 0;
    const uint32_t least = (na < nb ? na : nb) / 8 > 8 ? (na < nb ? na : nb) / 8 : 8;
    for (unsigned k = 0; k < a.n; k++) {
        const Dom *x = &a.d[k], *y = twin(&b, x);
        if (!y) continue;
        for (uint32_t o = 0; o < x->len; o++) {
            const uint32_t low = x->ones[o] < y->ones[o] ? x->ones[o] : y->ones[o];
            if (low < least || x->ones[o] * 20ull < x->moves[o] * 19ull || y->ones[o] * 20ull < y->moves[o] * 19ull) continue;
            if (n == cap) { cap = cap ? cap * 2 : 64; Counter *g = realloc(c, cap * sizeof *c); if (!g) { free(c); return 2; } c = g; }
            c[n++] = (Counter){ k, o, low };
        }
    }
    if (!n) {
        printf("slips: no frame counter found in the domains both captures hold\n");
        free(c); side_free(&a); side_free(&b); return 2;
    }
    qsort(c, n, sizeof *c, by_score);
    const size_t found = n;
    if (n > show) n = show;

    // Second pass: the lag of each counter, frame by frame; only a lag held `hold` frames counts.
    Lags log[MAX_COUNTERS] = {0}; Lag cur[MAX_COUNTERS]; int live = 0;
    const char *need[MAX_COUNTERS]; int nneed = 0;
    for (size_t i = 0; i < n; i++) {
        int k = 0; while (k < nneed && strcmp(need[k], a.d[c[i].dom].name)) k++;
        if (k == nneed) need[nneed++] = a.d[c[i].dom].name;
    }
    DsyReader ra = {0}, rb = {0}; DsyRec fa = {0}, fb = {0}; int oa = 0, ob = 0; uint32_t f = 0;
    if (!dsy_open(&ra, argv[0], 0) || !dsy_open(&rb, argv[1], 0)) { free(c); side_free(&a); side_free(&b); return 2; }
    ra.want = rb.want = need; ra.nwant = rb.nwant = nneed;
    while (reach(&ra, &fa, f, &oa) && reach(&rb, &fb, fa.frame, &ob)) {
        if (fb.frame > fa.frame) { f = fb.frame; continue; }
        for (size_t i = 0; i < n; i++) {
            const DsyBlk *x = dsy_find(&fa, a.d[c[i].dom].name), *y = dsy_find(&fb, a.d[c[i].dom].name);
            const int lag = x && y && c[i].at < x->len && c[i].at < y->len ? (int8_t)(uint8_t)(x->d[c[i].at] - y->d[c[i].at]) : 0;
            if (live && lag == cur[i].lag) { cur[i].last = fa.frame; continue; }
            if (live) keep(&log[i], cur[i], hold);
            cur[i] = (Lag){ fa.frame, fa.frame, lag };
        }
        live = 1; f = fa.frame + 1;
    }
    if (oa) dsy_rec_free(&fa);
    if (ob) dsy_rec_free(&fb);
    int slipped = 0;
    for (size_t i = 0; live && i < n; i++) keep(&log[i], cur[i], hold);
    printf("slips: %zu frame counter(s) found, %zu shown; a lag counts once held %u frames\n", found, n, hold);
    for (size_t i = 0; i < n; i++) {
        printf("  %s+%05x: steps on %u frames\n", a.d[c[i].dom].name, c[i].at, c[i].score);
        for (size_t k = 0; k < log[i].n; k++) {
            const int before = k ? log[i].v[k - 1].lag : 0, lag = log[i].v[k].lag;
            if (lag != before) {
                slipped = 1;
                printf("    f%u: %s falls %d behind (A-B %+d -> %+d), until f%u\n", log[i].v[k].frame, lag < before ? "A" : "B", abs(lag - before), before, lag, log[i].v[k].last);
            }
        }
        if (!log[i].n) { printf("    the two sides never hold the same distance %u frames in a row\n", hold); slipped = 1; }
        else if (log[i].n == 1 && !log[i].v[0].lag) printf("    in step from f%u to f%u\n", log[i].v[0].frame, log[i].v[0].last);
        free(log[i].v);
    }
    dsy_close(&ra); dsy_close(&rb); free(c); side_free(&a); side_free(&b);
    return slipped;
}
