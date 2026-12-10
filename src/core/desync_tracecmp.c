// deepeel desync trace-cmp A.txt B.txt [--context N] [--align K] [--names NA,NB] [--collapse] [--cycle-deltas]
// First divergence of two CPU instruction traces (any platform, any core).  A trace is text, one event per line:
//   I <pc> k=v ...   an executed instruction (hex fields; "t" is excluded from alignment)
//   R/W <addr>...    a register access (kept as context: the last ones before the divergence are printed)
// The two streams start at different points, so they are aligned on the first K consecutive instructions
// (default 12) that both contain, then compared instruction by instruction (pc and registers).
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t value; int valid; } Tick;

typedef struct { Tick *ticks; char **ins; uint64_t *h; long n, cap; char **acc; long *accat; long nacc, acccap; } Tr;

static uint64_t hstr(const char *s) { uint64_t h = 1469598103934665603ull; while (*s) h = (h ^ (uint8_t)*s++) * 1099511628211ull; return h; }
static int cmpkv(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void add_ins(Tr *t, char *s) {
    if (t->n == t->cap) { t->cap = t->cap ? t->cap * 2 : 4096; t->ins = realloc(t->ins, t->cap * sizeof *t->ins); t->h = realloc(t->h, t->cap * sizeof *t->h); }
    t->h[t->n] = hstr(s); t->ins[t->n++] = s;
}
// "I pc k=v k=v" -> "pc k=v k=v" with the t field dropped and the fields sorted; NULL when the line is not an instruction
static char *parse_ins(const char *l, Tick *tick) {
    if (l[0] != 'I' || l[1] != ' ') return NULL;
    const char *p = l + 2; const char *q = p;
    while (isxdigit((unsigned char)*q)) q++;
    if (q == p) return NULL;
    char *out = malloc(strlen(l) + 2); size_t n = 0;
    for (; p < q; p++) out[n++] = (char)tolower((unsigned char)*p);
    char *kv[32]; int nk = 0;
    while (*q == ' ') {
        const char *f = q + 1, *e = f;
        while (islower((unsigned char)*e)) e++;
        if (e == f || *e != '=') break;
        const char *v = e + 1, *ve = v;
        while (isxdigit((unsigned char)*ve)) ve++;
        if (ve == v) break;
        if (e - f == 1 && *f == 't') {
            if (tick) {
                char *end;
                errno = 0;
                tick->value = strtoull(v, &end, 16);
                tick->valid = errno == 0 && end == ve && (!*end || isspace((unsigned char)*end));
            }
        } else if (nk < 32) kv[nk++] = strndup(f, (size_t)(ve - f));
        q = ve;
    }
    qsort(kv, (size_t)nk, sizeof *kv, cmpkv);
    for (int i = 0; i < nk; i++) { out[n++] = ' '; size_t L = strlen(kv[i]); memcpy(out + n, kv[i], L); n += L; free(kv[i]); }
    out[n] = 0; return out;
}
static int load(const char *path, Tr *t, int collapse, int cycle_deltas) {
    FILE *f = fopen(path, "r"); if (!f) { perror(path); return 0; }
    memset(t, 0, sizeof *t);
    char *line = NULL; size_t cap = 0; ssize_t len;
    while ((len = getline(&line, &cap, f)) >= 0) {
        Tick tick = {0};
        char *s = parse_ins(line, cycle_deltas ? &tick : NULL);
        if (s) {
            if (collapse && t->n && !strcmp(t->ins[t->n - 1], s)) { free(s); continue; }
            const long old_capacity = t->cap;
            add_ins(t, s);
            if (cycle_deltas) {
                if (old_capacity != t->cap) {
                    Tick *ticks = realloc(t->ticks, (size_t)t->cap * sizeof *ticks);
                    if (!ticks) { free(line); fclose(f); return 0; }
                    t->ticks = ticks;
                }
                t->ticks[t->n - 1] = tick;
            }
        } else if (((line[0] == 'R' || line[0] == 'W') && line[1] == ' ') || !strncmp(line, "RV", 2)) {
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) line[--len] = 0;
            if (t->nacc == t->acccap) { t->acccap = t->acccap ? t->acccap * 2 : 1024; t->acc = realloc(t->acc, t->acccap * sizeof *t->acc); t->accat = realloc(t->accat, t->acccap * sizeof *t->accat); }
            t->acc[t->nacc] = strdup(line); t->accat[t->nacc++] = t->n;
        }
    }
    free(line); fclose(f); return 1;
}
static int window_eq(const Tr *a, long i, const Tr *b, long j, long k) {
    for (long q = 0; q < k; q++) if (a->h[i + q] != b->h[j + q] || strcmp(a->ins[i + q], b->ins[j + q])) return 0;
    return 1;
}
static uint64_t whash(const Tr *t, long i, long k) { uint64_t h = 0; for (long q = 0; q < k; q++) h = h * 1000003ull + t->h[i + q]; return h; }

// smallest (ia, ib) with a[ia..ia+k) == b[ib..ib+k), looking at most `limit` windows into each trace
static int align(const Tr *a, const Tr *b, long k, long limit, long *ia, long *ib) {
    if (a->n < k || b->n < k) return 0;
    const long windows_a = a->n - k + 1, windows_b = b->n - k + 1;
    const long na = windows_a < limit ? windows_a : limit;
    const long nb = windows_b < limit ? windows_b : limit;
    size_t sz = 1; while (sz < (size_t)nb * 2) sz <<= 1;
    long *tab = malloc(sz * sizeof *tab); for (size_t i = 0; i < sz; i++) tab[i] = -1;
    for (long j = 0; j < nb; j++) {
        size_t s = whash(b, j, k) & (sz - 1); int dup = 0;
        while (tab[s] >= 0) { if (window_eq(b, tab[s], b, j, k)) { dup = 1; break; } s = (s + 1) & (sz - 1); }
        if (!dup) tab[s] = j;
    }
    for (long i = 0; i < na; i++) {
        size_t s = whash(a, i, k) & (sz - 1);
        while (tab[s] >= 0) { if (window_eq(a, i, b, tab[s], k)) { *ia = i; *ib = tab[s]; free(tab); return 1; } s = (s + 1) & (sz - 1); }
    }
    free(tab); return 0;
}
static void last_accesses(const Tr *t, long pos, const char *name) {
    long idx[6], n = 0;
    for (long j = t->nacc - 1; j >= 0 && n < 6; j--) if (t->accat[j] <= pos) idx[n++] = j;
    printf("last accesses before it, %s:\n", name);
    if (!n) printf("    (none)\n");
    for (long q = n - 1; q >= 0; q--) printf("    %s\n", t->acc[idx[q]]);
}

static int compare_gaps(const Tr *a, long i, const Tr *b, long j, const char *name_a, const char *name_b) {
    const Tick a0 = a->ticks[i - 1], a1 = a->ticks[i];
    const Tick b0 = b->ticks[j - 1], b1 = b->ticks[j];
    if (!a0.valid || !a1.valid || !b0.valid || !b1.valid || a1.value < a0.value || b1.value < b0.value) {
        fprintf(stderr, "--cycle-deltas needs monotonic hexadecimal t= fields in the aligned trace (entries #%ld / #%ld)\n", i, j);
        return 2;
    }
    const uint64_t delta_a = a1.value - a0.value, delta_b = b1.value - b0.value;
    if (delta_a == delta_b) return 0;
    printf("FIRST CYCLE DIVERGENCE at entries #%ld / #%ld\n", i, j);
    printf("  %s +%" PRIu64 " cycles, %s +%" PRIu64 " cycles\n", name_a, delta_a, name_b, delta_b);
    printf("  from %s\n    to %s\n", a->ins[i - 1], a->ins[i]);
    return 1;
}

int dp_desync_tracecmp(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL; long ctx = 8, k = 12; int collapse = 0, cycle_deltas = 0; char names[2][64] = {"A", "B"};
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--collapse")) collapse = 1;
        else if (!strcmp(argv[i], "--cycle-deltas")) cycle_deltas = 1;
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atol(argv[++i]);
        else if (!strcmp(argv[i], "--align") && i + 1 < argc) k = atol(argv[++i]);
        else if (!strcmp(argv[i], "--names") && i + 1 < argc) { char *s = argv[++i], *c = strchr(s, ','); snprintf(names[0], 64, "%.*s", c ? (int)(c - s) : 63, s); if (c) snprintf(names[1], 64, "%s", c + 1); }
        else if (argv[i][0] != '-' && !pa) pa = argv[i];
        else if (argv[i][0] != '-' && !pb) pb = argv[i];
        else { fprintf(stderr, "desync trace-cmp: unknown option %s\n", argv[i]); return 2; }
    }
    if (!pa || !pb || k < 1) { fprintf(stderr, "usage: deepeel desync trace-cmp A.txt B.txt [--context N] [--align K] [--names NA,NB] [--collapse] [--cycle-deltas]\n"); return 2; }
    Tr a, b; if (!load(pa, &a, collapse, cycle_deltas) || !load(pb, &b, collapse, cycle_deltas)) return 2;
    printf("%s: %ld instructions, %s: %ld instructions\n", names[0], a.n, names[1], b.n);
    long ia, ib;
    if (!align(&a, &b, k, 60000, &ia, &ib)) { fprintf(stderr, "no common window of %ld instructions: the traces never meet\n", k); return 2; }
    printf("aligned: %s from #%ld, %s from #%ld\n", names[0], ia, names[1], ib);
    long n = a.n - ia < b.n - ib ? a.n - ia : b.n - ib;
    for (long d = 0; d < n; d++) {
        if (strcmp(a.ins[ia + d], b.ins[ib + d])) {
            printf("\nFIRST DIVERGENCE after %ld identical instructions\n", d);
            for (long q = d - ctx > 0 ? d - ctx : 0; q < d; q++) printf("  = %s\n", a.ins[ia + q]);
            printf("  %s: %s\n  %s: %s\n", names[0], a.ins[ia + d], names[1], b.ins[ib + d]);
            last_accesses(&a, ia + d, names[0]); last_accesses(&b, ib + d, names[1]);
            return 1;
        }
        if (d && cycle_deltas) {
            const int result = compare_gaps(&a, ia + d, &b, ib + d, names[0], names[1]);
            if (result) return result;
        }
    }
    printf("identical over %ld instructions\n", n);
    return 0;
}
