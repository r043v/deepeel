// `desync evdiff A B` : compare two cycle-stamped event logs (src/core/evlog.c format) written by any pair of cores.
// Events are paired in order per (cpu, kind) stream; reports the first CONTENT difference (pc/args), the first TIMING difference
// above --tol ticks, per-kind counts, the frame holding each, and with --dsy A.dsy:B.dsy hands that frame to the domain diff.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include "dsy4/select.h"
#include "dsy4/typemap.h"

typedef struct { unsigned long long f, t; unsigned x; char k[16]; uint32_t pc, a, b, v; int ok; } Ev;
static struct { char name[16], classes[64]; int level; } g_kind[32]; static unsigned g_nkind;
static void kind_decl(const char *line) {   // "#kind NAME a=.. b=.. v=.. class=c1,c2 level=notice"
    char name[16] = ""; sscanf(line, "#kind %15s", name);
    const char *c = strstr(line, " class="), *l = strstr(line, " level=");
    unsigned i = 0; while (i < g_nkind && strcmp(g_kind[i].name, name)) i++;
    if (i == g_nkind) { if (g_nkind == 32) return; g_nkind++; }
    snprintf(g_kind[i].name, sizeof g_kind[i].name, "%s", name); g_kind[i].classes[0] = 0; g_kind[i].level = DP_LV_INFO;
    if (c) { sscanf(c + 7, "%63[^ \n]", g_kind[i].classes); if (!strcmp(g_kind[i].classes, "-")) g_kind[i].classes[0] = 0; }
    if (l) { char lv[16] = ""; sscanf(l + 7, "%15s", lv); g_kind[i].level = dp_sel_level(lv, DP_LV_INFO); }
}
static int kind_wanted(const char *rules, const char *name, unsigned long long frame) {
    for (unsigned i = 0; i < g_nkind; i++) if (!strcmp(g_kind[i].name, name)) return dp_sel_match(rules, name, g_kind[i].classes, g_kind[i].level, frame);
    return dp_sel_match(rules, name, NULL, DP_LV_INFO, frame);
}
static DpTypes *g_types;   // what the bus addresses are: from the log's platform, or declared in the log itself
static void header_line(const char *line) {
    if (!g_types) g_types = dp_types_new();
    char plat[16] = "";
    if (!strncmp(line, "#evlog", 6) && g_types) { const char *p = strstr(line, "platform="); if (p && sscanf(p + 9, "%15s", plat) == 1) { const char *t = dp_platform_types(plat); if (t) dp_types_text(g_types, t); } }
    else if (g_types) dp_types_line(g_types, line);
}
static int rd(FILE *f, Ev *e) {
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "#kind ", 6)) kind_decl(line); else if (line[0] == '#') header_line(line);
        if (line[0] != 'e' || line[1] != 'v') continue;
        unsigned pc, a, b, v;
        if (sscanf(line, "ev f=%llu t=%llu x=%u k=%15s pc=%x a=%x b=%x v=%x", &e->f, &e->t, &e->x, e->k, &pc, &a, &b, &v) == 8) { e->pc = pc; e->a = a; e->b = b; e->v = v; e->ok = 1; return 1; }
    }
    e->ok = 0; return 0;
}
static void show(const char *tag, const Ev *e) {
    char nm[48]; const char *acc = NULL, *r = (!strncmp(e->k, "reg", 3)) ? dp_types_addr(g_types, e->a, nm, sizeof nm, &acc) : NULL;
    printf("  %s f=%llu t=%llu cpu=%u %-6s pc=%08x a=%08x b=%08x v=%08x%s%s%s\n", tag, e->f, e->t, e->x, e->k, e->pc, e->a, e->b, e->v, r ? "  [" : "", r ? r : "", r ? "]" : "");
}

// --counts: cumulative number of events per (kind, cpu, a) stream. Cores which legitimately differ in pc and clock
// (a port without cycle counting) still have to agree on HOW MANY of each event happened by the end of every frame.
typedef struct { char k[16]; unsigned x; uint32_t a; unsigned long long n[2], frame, at[2]; int diverged; } Key;
static int by_frame(const void *p, const void *q) {
    const Ev *a = p, *b = q; return a->f < b->f ? -1 : a->f > b->f;
}
static int counts(Ev *A, size_t na, Ev *B, size_t nb, long long lag) {
    Key *keys = NULL; size_t nk = 0, ck = 0;
    for (size_t j = 0; j < nb; j++) B[j].f = (unsigned long long)((long long)B[j].f - lag);
    // streams are written in execution order; a stable order by frame is all that is needed
    Ev *side[2] = {A, B}; size_t len[2] = {na, nb}, pos[2] = {0, 0};
    qsort(A, na, sizeof *A, by_frame); qsort(B, nb, sizeof *B, by_frame);
    while (pos[0] < na || pos[1] < nb) {
        unsigned long long f = ~0ull;
        for (int s = 0; s < 2; s++) if (pos[s] < len[s] && side[s][pos[s]].f < f) f = side[s][pos[s]].f;
        for (int s = 0; s < 2; s++) for (; pos[s] < len[s] && side[s][pos[s]].f == f; pos[s]++) {
            const Ev *e = &side[s][pos[s]];
            size_t i = 0; while (i < nk && (keys[i].a != e->a || keys[i].x != e->x || strcmp(keys[i].k, e->k))) i++;
            if (i == nk) {
                if (nk == ck) keys = realloc(keys, (ck = ck ? ck * 2 : 64) * sizeof *keys);
                memset(&keys[nk], 0, sizeof *keys); memcpy(keys[nk].k, e->k, sizeof e->k); keys[nk].x = e->x; keys[nk++].a = e->a;
            }
            keys[i].n[s]++;
        }
        for (size_t i = 0; i < nk; i++) if (!keys[i].diverged && keys[i].n[0] != keys[i].n[1]) {
            keys[i].diverged = 1; keys[i].frame = f; keys[i].at[0] = keys[i].n[0]; keys[i].at[1] = keys[i].n[1];
        }
    }
    int rc = 0; const Key *first = NULL;
    printf("counts per (kind, cpu, a):\n");
    for (size_t i = 0; i < nk; i++) {
        const Key *k = &keys[i];
        printf("  %-10s cpu=%u a=%08x A=%llu B=%llu", k->k, k->x, k->a, k->n[0], k->n[1]);
        if (k->diverged) {
            printf("  first differ at end of f=%llu (A=%llu B=%llu)", k->frame, k->at[0], k->at[1]);
            if (!first || k->frame < first->frame) first = k;
            rc = 1;
        }
        printf("\n");
    }
    if (first) printf("first count difference: f=%llu %s a=%08x\n", first->frame, first->k, first->a);
    else printf("counts identical at the end of every frame\n");
    free(keys);
    return rc;
}

int dp_desync_evdiff(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL, *kinds = NULL, *dsy = NULL; long long tol = 0, lag = 0, tshift = 0; long long pctol = 0; int align = 0, by_counts = 0, lagset = 0, tshiftset = 0, nopc = 0, novalue = 0, ctx = 3, cpu = -1; long long skipf = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--tol") && i + 1 < argc) tol = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--lag") && i + 1 < argc) lag = atoll(argv[++i]), lagset = 1;          // pairs frame f of A with f+lag of B
        else if (!strcmp(argv[i], "--tshift") && i + 1 < argc) tshift = atoll(argv[++i]), tshiftset = 1;    // constant added to B ticks (clock bases differ)
        else if (!strcmp(argv[i], "--kinds") && i + 1 < argc) kinds = argv[++i];
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) skipf = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--pc-tol") && i + 1 < argc) pctol = atoll(argv[++i]);   // spin loops: the interrupted pc is phase noise
        else if (!strcmp(argv[i], "--align")) align = 1;
        else if (!strcmp(argv[i], "--counts")) by_counts = 1;
        else if (!strcmp(argv[i], "--no-value")) novalue = 1;
        else if (!strcmp(argv[i], "--no-pc")) nopc = 1;
        else if (!strcmp(argv[i], "--dsy") && i + 1 < argc) dsy = argv[++i];
        else if (!pa) pa = argv[i]; else if (!pb) pb = argv[i];
    }
    if (!pa || !pb) { fprintf(stderr, "usage: desync evdiff A.ev B.ev [--tol TICKS] [--lag N] [--tshift T] [--kinds RULES (names, .class, #level, -exclusion)] [--from FRAME] [--cpu N] [--align] [--counts] [--pc-tol BYTES] [--no-pc] [--no-value] [--context K] [--dsy A.dsy:B.dsy]\n"); return 2; }
    FILE *fa = fopen(pa, "r"), *fb = fopen(pb, "r");
    if (!fa || !fb) { perror("evdiff"); return 2; }
    // Load both streams (kind/cpu filtered).  Two cores never start at the same event, so --align first finds the earliest
    // pair of equal events (kind, cpu, args; pc too unless --no-pc) and takes their tick difference as the clock offset.
    Ev *A = NULL, *B = NULL; size_t na = 0, nb = 0, ca_ = 0, cb_ = 0; Ev e;
#define WANT(e) (kind_wanted(kinds, (e).k, (e).f) && (cpu < 0 || (int)(e).x == cpu) && (long long)(e).f >= skipf)
    while (rd(fa, &e)) if (WANT(e)) { if (na == ca_) A = realloc(A, (ca_ = ca_ ? ca_ * 2 : 4096) * sizeof *A); A[na++] = e; }
    while (rd(fb, &e)) if (WANT(e)) { if (nb == cb_) B = realloc(B, (cb_ = cb_ ? cb_ * 2 : 4096) * sizeof *B); B[nb++] = e; }
#define EQ(P, Q) (!strcmp((P).k, (Q).k) && (P).x == (Q).x && (P).a == (Q).a && (P).b == (Q).b && (novalue || (P).v == (Q).v) && (nopc || ((long long)(P).pc - (long long)(Q).pc <= pctol && (long long)(Q).pc - (long long)(P).pc <= pctol)))
    size_t i0 = 0, j0 = 0;
    if (align) {
        size_t best = (size_t)-1; const size_t win = 4000;
        for (size_t i = 0; i < na && i < win; i++) for (size_t j = 0; j < nb && j < win && i + j < best; j++) if (EQ(A[i], B[j])) { best = i + j; i0 = i; j0 = j; break; }
        if (best == (size_t)-1) { printf("evdiff: --align found no common event in the first %zu of each log\n", win); return 1; }
        if (!tshiftset) tshift = (long long)A[i0].t - (long long)B[j0].t;
        printf("aligned: skipped %zu events of A and %zu of B; clock offset B->A %+lld ticks, frame lag %+lld\n", i0, j0, tshift, (long long)A[i0].f - (long long)B[j0].f);
        if (!lagset) lag = (long long)B[j0].f - (long long)A[i0].f;
    }
    if (by_counts) { int rc = counts(A, na, B, nb, lag); free(A); free(B); fclose(fa); fclose(fb); return rc; }
    Ev hist[16]; unsigned nh = 0; unsigned long long n = 0, nt = 0; long long maxd = 0;
    int content = 0, timing = 0; Ev ca, cb, ta, tb; long long td = 0;
    for (size_t i = i0, j = j0; i < na && j < nb; i++, j++) {
        const Ev *ea = &A[i], *eb = &B[j];
        n++;
        long long dt = ((long long)eb->t + tshift) - (long long)ea->t, d = dt < 0 ? -dt : dt;
        if (EQ(*ea, *eb)) {
            if (d > tol) { nt++; if (d > maxd) maxd = d; if (!timing) { timing = 1; ta = *ea; tb = *eb; td = dt; } }
            hist[nh++ & 15] = *ea;
        } else { content = 1; ca = *ea; cb = *eb; break; }
    }
    if (novalue) printf("evdiff: ignoring field v (values)\n");
    if (lag) printf("(frame lag %+lld between A and B)\n", lag);
    printf("evdiff: %llu paired events, %llu with |dt| > %lld ticks (max %lld)\n", n, nt, tol, maxd);
    if (timing) { printf("first TIMING difference (B-A = %+lld ticks):\n", td); show("A", &ta); show("B", &tb); }
    if (content) {
        printf("first CONTENT difference:\n"); show("A", &ca); show("B", &cb);
        unsigned have = nh < 16 ? nh : 16; if ((unsigned)ctx < have) have = (unsigned)ctx;
        if (have) { printf("previous %u identical events (A):\n", have); for (unsigned i = nh - have; i < nh; i++) show("  ", &hist[i & 15]); }
        printf("-> replay the window with DEEPEEL_EVLOG_FRAMES=%llu:%llu and REF_EVLOG_FRAMES likewise; add EVLOG_KINDS=regr,memw / EVLOG_MEM for wider kinds\n", ca.f > 1 ? ca.f - 1 : 0, ca.f + 1);
        if (dsy) {
            char a[1024], b[1024]; const char *c = strchr(dsy, ':');
            if (c && (size_t)(c - dsy) < sizeof a) {
                snprintf(a, sizeof a, "%.*s", (int)(c - dsy), dsy); snprintf(b, sizeof b, "%s", c + 1);
                char exe[1024] = "deepeel"; ssize_t el = readlink("/proc/self/exe", exe, sizeof exe - 1); if (el > 0) exe[el] = 0;
                char cmd[4096]; snprintf(cmd, sizeof cmd, "\"%s\" desync \"%s\" \"%s\" --offset-a %llu --offset-b %lld --persist 1 --ranges --show 4", exe, a, b, ca.f, (long long)ca.f + lag);
                printf("domain diff at frame %llu:\n", ca.f); fflush(stdout); if (system(cmd)) {}
            }
        }
    } else if (!timing) printf("logs identical over the paired range\n");
    fclose(fa); fclose(fb);
    return content ? 1 : 0;
}
