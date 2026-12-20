// `deepeel desync cyclediff A.log B.log` — instruction-level diff of two cycle traces ("ct" lines, one per master instruction:
// frame, pc before/after, cycles spent, registers before the instruction).  Both Saturn cores emit the same format
// (DEEPEEL_SAT_CYCLETRACE=FROM:TO / REF_CYCLETRACE=FROM:TO), so the first difference names the exact instruction:
// a control-flow split (different pc), a register that differs before it (the previous instruction's effect), or a timing
// drift (same instruction, different cycle cost).  The traces start together at power-on (frame 0) and are read in lockstep, from
// files or from two FIFOs (live: the first difference ends the run, the writers die on SIGPIPE, nothing is stored).  The logs may be mixed with other stderr lines: only "ct " lines count.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { long f; uint32_t pc, npc; int d; uint32_t v[16 + 8]; } Ct;   // v: r0..r15, sr pr gbr vbr mach macl
static const char *const NAMES[24] = { "r0","r1","r2","r3","r4","r5","r6","r7","r8","r9","r10","r11","r12","r13","r14","r15","sr","pr","gbr","vbr","mach","macl" };

static int parse(const char *l, Ct *c) {
    if (strncmp(l, "ct ", 3)) return 0;
    char *q;
    const char *p = strstr(l, "f="); if (!p) return 0; c->f = strtol(p + 2, &q, 10);
    p = strstr(l, "pc="); if (!p) return 0; c->pc = (uint32_t)strtoul(p + 3, &q, 16);
    p = strstr(l, "npc="); if (!p) return 0; c->npc = (uint32_t)strtoul(p + 4, &q, 16);
    p = strstr(l, " d="); if (!p) return 0; c->d = (int)strtol(p + 3, &q, 10);
    p = strstr(l, " r="); if (!p) return 0; p += 3;
    for (int i = 0; i < 16; i++) { c->v[i] = (uint32_t)strtoul(p, &q, 16); p = *q == ',' ? q + 1 : q; }
    static const char *const k[4] = { " sr=", " pr=", " gbr=", " vbr=" };
    for (int i = 0; i < 4; i++) { p = strstr(l, k[i]); if (!p) return 0; c->v[16 + i] = (uint32_t)strtoul(p + strlen(k[i]), &q, 16); }
    p = strstr(l, " mac="); if (!p) return 0; c->v[20] = (uint32_t)strtoul(p + 5, &q, 16); c->v[21] = (uint32_t)strtoul(q + 1, &q, 16);
    return 1;
}

static int next(FILE *f, Ct *c, char *buf, size_t n) { while (fgets(buf, (int)n, f)) if (parse(buf, c)) return 1; return 0; }

static void show(const char *tag, const Ct *c, long idx) {
    printf("  %s #%ld f=%ld pc=%08x -> %08x d=%d  r4=%x r5=%x r15=%x sr=%x pr=%x\n", tag, idx, c->f, c->pc, c->npc, c->d, c->v[4], c->v[5], c->v[15], c->v[16], c->v[17]);
}

// Match successive visits, even when the cores expose different pipeline PCs.
static int probe(FILE *fa, FILE *fb, uint32_t pa, uint32_t pb, int reg) {
    Ct a, b;
    char line[2048];
    long visits = 0;
    for (;;) {
        int ha, hb;
        do { ha = next(fa, &a, line, sizeof line); } while (ha && a.pc != pa);
        do { hb = next(fb, &b, line, sizeof line); } while (hb && b.pc != pb);
        if (!ha || !hb) {
            printf("cyclediff: %ld matched visits, %s\n", visits,
                   ha ? "extra visit in A" : hb ? "extra visit in B" : "both traces ended");
            return ha != hb ? 1 : visits ? 0 : 2;
        }
        visits++;
        if (a.v[reg] != b.v[reg]) {
            printf("REGISTER %s differs on visit %ld: A f=%ld pc=%08x value=%08x, B f=%ld pc=%08x value=%08x\n",
                   NAMES[reg], visits, a.f, pa, a.v[reg], b.f, pb, b.v[reg]);
            return 1;
        }
    }
}

int dp_desync_cyclediff(int argc, char **argv) {
    unsigned probe_a = 0, probe_b = 0;
    int reg = -1;
    const char *pa = NULL, *pb = NULL; long lag = 0, ctx = 6, drift_show = 8; int lag_given = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--probe")) {
            char tail;
            if (i + 2 >= argc || sscanf(argv[i+1], "%8x:%8x%c", &probe_a, &probe_b, &tail) != 2) return 2;
            i += 2;
            for (reg = 0; reg < 22 && strcmp(argv[i], NAMES[reg]); reg++) {}
            if (reg == 22) return 2;
        }
        else if (!strcmp(argv[i], "--lag") && i + 1 < argc) { lag = atol(argv[++i]); lag_given = 1; }
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atol(argv[++i]);
        else if (!strcmp(argv[i], "--drift") && i + 1 < argc) drift_show = atol(argv[++i]);
        else if (!pa) pa = argv[i]; else if (!pb) pb = argv[i];
    }
    if (!pa || !pb || (reg >= 0 && lag_given)) { fprintf(stderr, "usage: deepeel desync cyclediff A B [--lag N | --probe HEX_PC_A:HEX_PC_B REGISTER] [--context K] [--drift K]\n  lockstep from the first line of each (traces started at frame 0); --lag N instead pairs A frame f with B frame f+N; logs from DEEPEEL_SAT_CYCLETRACE / REF_CYCLETRACE\n"); return 2; }
    FILE *fa = fopen(pa, "r"), *fb = fopen(pb, "r");
    if (!fa || !fb) { perror("cyclediff"); return 2; }
    if (reg >= 0) {
        int result = probe(fa, fb, probe_a, probe_b, reg);
        fclose(fa); fclose(fb);
        return result;
    }
    static char la[2048], lb[2048]; Ct a, b, ring[64]; long idx = 0, ndrift = 0, tot_a = 0, tot_b = 0, nreg = 0, drift_first = -1;
    int have_a = next(fa, &a, la, sizeof la), have_b = next(fb, &b, lb, sizeof lb);
    if (lag_given) while (have_a && have_b && b.f - lag < a.f) have_b = next(fb, &b, lb, sizeof lb);   // start both on the same frame
    if (lag_given) while (have_a && have_b && a.f < b.f - lag) have_a = next(fa, &a, la, sizeof la);
    if (!have_a || !have_b) { printf("cyclediff: no common frame in the two traces\n"); return 2; }
    printf("cyclediff: starting at A frame %ld / B frame %ld\n", a.f, b.f);
    int split = 0; long cum = 0;
    while (have_a && have_b) {
        ring[idx & 63] = a;
        tot_a += a.d; tot_b += b.d; cum += a.d - b.d;
        if (a.pc != b.pc) {
            printf("CONTROL FLOW split at instruction #%ld: A pc=%08x, B pc=%08x (cumulative cycle drift before it: %+ld)\n", idx, a.pc, b.pc, cum - (a.d - b.d));
            for (long k = ctx; k >= 1; k--) if (idx - k >= 0) show("A prev", &ring[(idx - k) & 63], idx - k);
            show("A", &a, idx); show("B", &b, idx);
            split = 1; break;
        }
        for (int r = 0; r < 22; r++) if (a.v[r] != b.v[r]) {
            if (!nreg++) {
                printf("REGISTER %s differs before instruction #%ld at pc=%08x: A=%x B=%x (the previous instruction wrote it, or an interrupt/DMA did)\n", NAMES[r], idx, a.pc, a.v[r], b.v[r]);
                for (long k = ctx; k >= 1; k--) if (idx - k >= 0) show("prev", &ring[(idx - k) & 63], idx - k);
                show("A", &a, idx); show("B", &b, idx);
            }
            break;
        }
        if (a.d != b.d) {
            if (ndrift++ < drift_show) printf("TIMING #%ld pc=%08x: A spends %d cycles, B spends %d (cumulative A-B %+ld)\n", idx, a.pc, a.d, b.d, cum);
            if (drift_first < 0) drift_first = idx;
        }
        idx++;
        have_a = next(fa, &a, la, sizeof la); have_b = next(fb, &b, lb, sizeof lb);
        if (nreg) break;   // the first register difference is the answer; control flow after it is a consequence
    }
    printf("cyclediff: %ld instruction(s) compared, A %ld cycles, B %ld cycles, %ld timing difference(s)%s\n", idx, tot_a, tot_b, ndrift,
           split || nreg ? "" : "; identical control flow and registers over the whole range");
    fclose(fa); fclose(fb);
    return split || nreg || ndrift ? 1 : 0;
}
