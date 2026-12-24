// `desync costs A.ev B.ev`: what each service costs on both sides.  A producer logs a kind whose `v` word is declared as "cycles"
// (a service of the BIOS, a job of a coprocessor, a transfer), `a` naming the service; nothing else is known of the machine.  The calls
// of each service are paired by content, so a side that runs early or misses calls does not shift the comparison, and the services
// are listed by the time they gain or lose over the log.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t kind, a, b, pc, v, seq; unsigned long long f; } Call;
typedef struct { Call *c; size_t n, cap; unsigned timed; char name[32][16]; unsigned names; } Log;

static int load(const char *path, Log *l, unsigned long long from, unsigned long long to) {
    FILE *f = fopen(path, "r"); if (!f) { perror(path); return 0; }
    char line[256], name[16];
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "#kind ", 6)) {
            if (strstr(line, " v=cycles ") && l->names < 32 && sscanf(line, "#kind %15s", name) == 1) strcpy(l->name[l->names++], name);
            continue;
        }
        Call c; unsigned long long t; unsigned x, pc, a, b, v;
        if (sscanf(line, "ev f=%llu t=%llu x=%u k=%15s pc=%x a=%x b=%x v=%x", &c.f, &t, &x, name, &pc, &a, &b, &v) != 8 || c.f < from || c.f > to) continue;
        unsigned k = 0; while (k < l->names && strcmp(l->name[k], name)) k++;
        if (k == l->names) continue;
        c.kind = k; c.a = a; c.b = b; c.pc = pc; c.v = v; c.seq = (uint32_t)l->n;
        if (l->n == l->cap) { l->c = realloc(l->c, (l->cap = l->cap ? l->cap * 2 : 4096) * sizeof *l->c); if (!l->c) exit(2); }
        l->c[l->n++] = c;
    }
    fclose(f); return 1;
}
static int by_service(const Call *x, const Call *y) { return x->kind != y->kind ? (x->kind < y->kind ? -1 : 1) : x->a != y->a ? (x->a < y->a ? -1 : 1) : 0; }
static int order(const void *p, const void *q) {
    const Call *x = p, *y = q; const int s = by_service(x, y);
    if (s) return s;
    if (x->pc != y->pc) return x->pc < y->pc ? -1 : 1;
    if (x->b != y->b) return x->b < y->b ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
static int content(const Call *x, const Call *y) { const int s = by_service(x, y); return s ? s : x->pc != y->pc ? (x->pc < y->pc ? -1 : 1) : x->b != y->b ? (x->b < y->b ? -1 : 1) : 0; }

typedef struct { uint32_t kind, a; size_t pairs, differ; long long sum_a, sum_b, abs, worst; Call wa, wb; double least, most; } Service;
static int by_loss(const void *p, const void *q) { const long long x = ((const Service *)p)->abs, y = ((const Service *)q)->abs; return x < y ? 1 : x > y ? -1 : 0; }

int dp_desync_costs(int argc, char **argv) {
    const char *path[2] = { NULL, NULL }; unsigned long long from = 0, to = ~0ull; long long tol = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--range") && i + 1 < argc && sscanf(argv[i + 1], "%llu:%llu", &from, &to) == 2) i++;
        else if (!strcmp(argv[i], "--tol") && i + 1 < argc) tol = atoll(argv[++i]);
        else if (argv[i][0] != '-' && !path[0]) path[0] = argv[i]; else if (argv[i][0] != '-' && !path[1]) path[1] = argv[i];
        else { path[1] = NULL; break; }
    }
    if (!path[1]) { fprintf(stderr, "usage: desync costs A.ev B.ev [--range FROM:TO] [--tol CYCLES]\n"); return 2; }
    static Log l[2];
    for (int i = 0; i < 2; i++) {
        if (!load(path[i], &l[i], from, to)) return 2;
        if (!l[i].names) { fprintf(stderr, "desync costs: %s declares no kind whose v word is \"cycles\"\n", path[i]); return 2; }
    }
    for (unsigned k = 0; k < l[0].names; k++) if (k >= l[1].names || strcmp(l[0].name[k], l[1].name[k])) { fprintf(stderr, "desync costs: the logs do not declare the same kinds\n"); return 2; }
    for (int i = 0; i < 2; i++) if (l[i].n) qsort(l[i].c, l[i].n, sizeof *l[i].c, order);
    Service *s = NULL; size_t n = 0, cap = 0, alone[2] = { 0, 0 };
    for (size_t i = 0, j = 0; i < l[0].n || j < l[1].n;) {
        const int c = i == l[0].n ? 1 : j == l[1].n ? -1 : content(&l[0].c[i], &l[1].c[j]);
        if (c) { alone[c > 0]++; if (c < 0) i++; else j++; continue; }
        const Call *a = &l[0].c[i++], *b = &l[1].c[j++];
        if (!n || s[n - 1].kind != a->kind || s[n - 1].a != a->a) {
            if (n == cap) { s = realloc(s, (cap = cap ? cap * 2 : 64) * sizeof *s); if (!s) return 2; }
            memset(&s[n], 0, sizeof *s); s[n].kind = a->kind; s[n].a = a->a; s[n].least = 1e30; n++;
        }
        Service *t = &s[n - 1]; const long long d = (long long)b->v - a->v, m = d < 0 ? -d : d; const double r = a->v ? (double)b->v / a->v : 1;
        t->pairs++; t->sum_a += a->v; t->sum_b += b->v; if (m > tol) { t->differ++; t->abs += m; }
        if (r < t->least) t->least = r;
        if (r > t->most) t->most = r;
        if (m > t->worst) { t->worst = m; t->wa = *a; t->wb = *b; }
    }
    if (n) qsort(s, n, sizeof *s, by_loss);
    size_t off = 0; long long lost = 0;
    for (size_t i = 0; i < n; i++) { off += s[i].differ > 0; lost += s[i].sum_b - s[i].sum_a; }
    printf("costs: %zu service(s), %zu with a different cost; B spends %+lld cycles; unpaired calls: %zu in A, %zu in B\n", n, off, lost, alone[0], alone[1]);
    for (size_t i = 0; i < n; i++) {
        const Service *t = &s[i];
        printf("  %-6s %4x  %7zu calls  mean A %.0f B %.0f (B/A %.2f to %.2f)", l[0].name[t->kind], t->a, t->pairs, (double)t->sum_a / (double)t->pairs, (double)t->sum_b / (double)t->pairs, t->least, t->most);
        if (!t->differ) { puts("  same"); continue; }
        printf("  %zu differ, total %+lld\n         widest: A f%llu %u cycles, B f%llu %u cycles, back to %08x with b=%08x\n", t->differ, t->sum_b - t->sum_a, t->wa.f, t->wa.v, t->wb.f, t->wb.v, t->wa.pc, t->wa.b);
    }
    free(s); for (int i = 0; i < 2; i++) free(l[i].c);
    return off || alone[0] || alone[1] ? 1 : 0;
}
