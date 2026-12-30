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
typedef struct { char k[16]; unsigned x; uint32_t a; unsigned long long n[2], frame, at[2], seen, since; int diverged; } Key;
static int by_frame(const void *p, const void *q) {
    const Ev *a = p, *b = q; return a->f < b->f ? -1 : a->f > b->f;
}
static size_t key_hash(const char *kind, unsigned cpu, uint32_t a) {
    size_t h = 2166136261u;
    while (*kind) h = (h ^ (unsigned char)*kind++) * 16777619u;
    h = (h ^ cpu) * 16777619u;
    h = (h ^ a) * 16777619u;
    return h ^ (h >> 17);
}
static int by_divergence(const void *p, const void *q) {
    const Key *x = p, *y = q;
    if (x->diverged != y->diverged) return y->diverged - x->diverged;
    if (x->frame != y->frame) return x->frame < y->frame ? -1 : 1;
    return x->a < y->a ? -1 : x->a > y->a;
}
static int counts(Ev *A, size_t na, Ev *B, size_t nb, long long lag, unsigned long long persist) {
    Key *keys = NULL; size_t nk = 0, ck = 0;
    size_t *slot = NULL, slots = 0;   // open addressing: key index + 1, 0 empty
    for (size_t j = 0; j < nb; j++) B[j].f = (unsigned long long)((long long)B[j].f - lag);
    size_t *touched = NULL, nt = 0, ct = 0;
    unsigned long long last = 0;
    // streams are written in execution order; a stable order by frame is all that is needed
    Ev *side[2] = {A, B}; size_t len[2] = {na, nb}, pos[2] = {0, 0};
    qsort(A, na, sizeof *A, by_frame); qsort(B, nb, sizeof *B, by_frame);
    while (pos[0] < na || pos[1] < nb) {
        unsigned long long f = ~0ull;
        for (int s = 0; s < 2; s++) if (pos[s] < len[s] && side[s][pos[s]].f < f) f = side[s][pos[s]].f;
        nt = 0;
        for (int s = 0; s < 2; s++) for (; pos[s] < len[s] && side[s][pos[s]].f == f; pos[s]++) {
            const Ev *e = &side[s][pos[s]];
            if (2 * (nk + 1) > slots) {
                size_t grown = slots ? slots * 2 : 1024;
                size_t *wide = calloc(grown, sizeof *wide);
                if (!wide) { free(slot); free(keys); return 2; }
                for (size_t k = 0; k < nk; k++) {
                    size_t h = key_hash(keys[k].k, keys[k].x, keys[k].a) & (grown - 1);
                    while (wide[h]) h = (h + 1) & (grown - 1);
                    wide[h] = k + 1;
                }
                free(slot); slot = wide; slots = grown;
            }
            size_t h = key_hash(e->k, e->x, e->a) & (slots - 1);
            while (slot[h] && (keys[slot[h] - 1].a != e->a || keys[slot[h] - 1].x != e->x || strcmp(keys[slot[h] - 1].k, e->k))) h = (h + 1) & (slots - 1);
            size_t i = slot[h] ? slot[h] - 1 : nk;
            if (i == nk) {
                if (nk == ck) keys = realloc(keys, (ck = ck ? ck * 2 : 64) * sizeof *keys);
                memset(&keys[nk], 0, sizeof *keys); memcpy(keys[nk].k, e->k, sizeof e->k); keys[nk].x = e->x; keys[nk++].a = e->a;
                slot[h] = nk;
            }
            if (keys[i].seen != f + 1) {
                if (nt == ct) touched = realloc(touched, (ct = ct ? ct * 2 : 64) * sizeof *touched);
                touched[nt++] = i; keys[i].seen = f + 1;
            }
            keys[i].n[s]++;
        }
        // a count only changes in a frame where the key is met: a difference starts and ends there
        for (size_t t = 0; t < nt; t++) {
            Key *k = &keys[touched[t]];
            if (k->diverged) continue;
            if (k->n[0] != k->n[1]) {
                if (!k->since) { k->since = f + 1; k->at[0] = k->n[0]; k->at[1] = k->n[1]; }
                if (!persist) k->diverged = 1, k->frame = f;
            } else if (k->since) {
                if (f - (k->since - 1) >= persist) k->diverged = 1, k->frame = k->since - 1;
                else k->since = 0;
            }
        }
        last = f;
    }
    for (size_t i = 0; i < nk; i++) if (!keys[i].diverged && keys[i].since && last - (keys[i].since - 1) >= persist)
        keys[i].diverged = 1, keys[i].frame = keys[i].since - 1;
    size_t differ = 0;
    for (size_t i = 0; i < nk; i++) if (keys[i].diverged) differ++;
    if (differ) {
        qsort(keys, nk, sizeof *keys, by_divergence);
        printf("counts per (kind, cpu, a): %zu of %zu keys differ", differ, nk);
        if (persist) printf(" for %llu frames or more", persist);
        printf(", earliest first\n");
        for (size_t i = 0; i < differ && i < 40; i++) {
            const Key *k = &keys[i];
            printf("  %-10s cpu=%u a=%08x A=%llu B=%llu  first differ at end of f=%llu (A=%llu B=%llu)\n",
                   k->k, k->x, k->a, k->n[0], k->n[1], k->frame, k->at[0], k->at[1]);
        }
        if (differ > 40) printf("  ... %zu more\n", differ - 40);
        printf("first count difference: f=%llu %s a=%08x\n", keys[0].frame, keys[0].k, keys[0].a);
    } else printf("counts identical at the end of every frame (%zu keys)\n", nk);
    free(keys); free(slot); free(touched);
    return differ != 0;
}

int dp_desync_evdiff(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL, *kinds = NULL, *dsy = NULL; long long tol = 0, lag = 0, tshift = 0; long long pctol = 0; int align = 0, by_counts = 0, lagset = 0, tshiftset = 0, nopc = 0, novalue = 0, ctx = 3, cpu = -1; long long skipf = 0; unsigned long long persist = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--tol") && i + 1 < argc) tol = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--lag") && i + 1 < argc) lag = atoll(argv[++i]), lagset = 1;          // pairs frame f of A with f+lag of B
        else if (!strcmp(argv[i], "--tshift") && i + 1 < argc) tshift = atoll(argv[++i]), tshiftset = 1;    // constant added to B ticks (clock bases differ)
        else if (!strcmp(argv[i], "--kinds") && i + 1 < argc) kinds = argv[++i];
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) skipf = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--pc-tol") && i + 1 < argc) pctol = atoll(argv[++i]);   // spin loops: the interrupted pc is phase noise
        else if (!strcmp(argv[i], "--persist") && i + 1 < argc) persist = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--align")) align = 1;
        else if (!strcmp(argv[i], "--counts")) by_counts = 1;
        else if (!strcmp(argv[i], "--no-value")) novalue = 1;
        else if (!strcmp(argv[i], "--no-pc")) nopc = 1;
        else if (!strcmp(argv[i], "--dsy") && i + 1 < argc) dsy = argv[++i];
        else if (!pa) pa = argv[i]; else if (!pb) pb = argv[i];
    }
    if (!pa || !pb) { fprintf(stderr, "usage: desync evdiff A.ev B.ev [--tol TICKS] [--lag N] [--tshift T] [--kinds RULES (names, .class, #level, -exclusion)] [--from FRAME] [--cpu N] [--align] [--counts [--persist FRAMES]] [--pc-tol BYTES] [--no-pc] [--no-value] [--context K] [--dsy A.dsy:B.dsy]\n"); return 2; }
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
    if (by_counts) { int rc = counts(A, na, B, nb, lag, persist); free(A); free(B); fclose(fa); fclose(fb); return rc; }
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
