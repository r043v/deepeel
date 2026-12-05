// hwtrace_diff: compares two hardware-access traces (20-byte records {frame, pc, addr, value, info}, info = write | width << 8 | cpu << 16)
// written by the patched Yabause oracle (YB_HWTRACE) and by the core (DP_SATURN_HWTRACE).  Timing differs between emulators, so the streams are
// compared as sequences of *distinct* accesses: consecutive identical reads (same cpu, address, width, value) collapse into one, which removes
// the polling-loop count.  Writes are never collapsed.  Reports the first divergence per hardware area, with the surrounding accesses.
// After the divergences it prints two automatic reports so that a stall or a timing drift is seen without a manual analysis:
//   drift: per hardware block (first access of each 16-byte block, read or write), the frame in A and in B; each time the B-A frame gap changes
//          is listed (the gap appears between two blocks first touched at the same gap: the code in between is where the clocks disagree);
//   stall: per trace, the last frame's hottest (cpu, pc, address) spin loops, the CPUs that never wrote a hardware register, and the MINIT/SINIT
//          writes (a CPU waiting on its FRT input capture with no write ever seen is a lost wake-up).
//   progress: the last 16 writes of each trace are searched in the other one; when they are found, the trace that stops there is *behind*:
//          the report gives the frame where the other one passes the same point and the writes it goes on with (the next steps that the lagging
//          emulator never takes - a lost wake-up, a state machine that does not advance), with the code that issues them.
// usage: deepeel desync hw A.hw B.hw [--offset-b N] [--max N] [--area-limit N]
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t frame, pc, addr, value, info; uint32_t count; } Rec;
typedef struct { Rec *r; size_t n; } Trace;

static int load(const char *path, Trace *t, int frame_offset)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    uint32_t in[5]; size_t cap = 1 << 16;
    t->r = malloc(cap * sizeof *t->r); t->n = 0;
    while (fread(in, 4, 5, f) == 5) {
        const int write = in[4] & 1;
        Rec *p = t->n ? &t->r[t->n - 1] : NULL;
        // the physical address (cache/uncached mirrors compare equal) and the value as the CPU sees it for the width
        const uint32_t addr = in[2] >= 0xfffffe00u ? in[2] : in[2] & 0x1fffffffu;
        uint32_t value = in[3];
        const unsigned width = (in[4] >> 8) & 255;
        if (width == 1) value &= 0xff; else if (width == 2) value &= 0xffff;
        if (!write && p && !(p->info & 1) && p->addr == addr && p->value == value && p->info == in[4]) { p->count++; continue; }
        if (t->n == cap) { cap *= 2; t->r = realloc(t->r, cap * sizeof *t->r); }
        t->r[t->n++] = (Rec){ .frame = in[0] + (uint32_t)frame_offset, .pc = in[1], .addr = addr, .value = value, .info = in[4], .count = 1 };
    }
    fclose(f);
    return 1;
}

static const char *area(uint32_t a)
{
    if (a >= 0xfffffe00u) return a >= 0xffffff00u ? (a >= 0xffffff80u ? "sh2.dmac" : "sh2.divu") : a >= 0xfffffe80u ? "sh2.wdt/power/cache" : "sh2.sci/frt";
    a &= 0x1fffffffu;
    if (a < 0x00180000u) return "smpc";
    if (a >= 0x01000000u && a < 0x02000000u) return "minit/sinit";
    if (a >= 0x05800000u && a < 0x05900000u) return "cs2.cd-block";
    if (a >= 0x05b00000u && a < 0x05c00000u) return "scsp";
    if (a >= 0x05c80000u && a < 0x05c80020u) return "vdp1.regs";
    if (a >= 0x05f80000u && a < 0x05fc0000u) return "vdp2.regs";
    if (a >= 0x05fe0000u && a < 0x05ff0000u) return a >= 0x05fe0000u + 0x80u && a < 0x05fe0000u + 0xc0u ? "scu.regs" : "scu";
    return "other";
}

static void show(const char *tag, const Trace *t, size_t i)
{
    if (i >= t->n) { printf("  %s #%zu: end of trace\n", tag, i); return; }
    const Rec *r = &t->r[i];
    printf("  %s #%zu frame %u pc %08x %c%u %08x %s %0*x%s", tag, i, r->frame, r->pc, r->info & 1 ? 'W' : 'R', (r->info >> 8) & 255, r->addr,
           r->info & 1 ? "<-" : "->", (int)(((r->info >> 8) & 255) * 2), r->value, r->count > 1 ? "" : "\n");
    if (r->count > 1) printf(" (x%u)\n", r->count);
}

#define BLK_MAX 4096
typedef struct { uint32_t key; uint32_t frame; size_t idx; } First;

// first access of each (16-byte block, direction) in trace order
static size_t firsts(const Trace *t, First *out, size_t cap)
{
    size_t n = 0;
    uint32_t *tab = calloc(1u << 20, sizeof *tab);   // open-addressed set of keys + 1
    for (size_t i = 0; i < t->n && n < cap; i++) {
        const Rec *r = &t->r[i];
        const uint32_t key = (r->addr >> 4) * 2 + (r->info & 1);
        uint32_t h = (key * 2654435761u) >> 12;
        while (tab[h & 0xfffff] && tab[h & 0xfffff] != key + 1) h++;
        if (tab[h & 0xfffff]) continue;
        tab[h & 0xfffff] = key + 1;
        out[n++] = (First){ key, r->frame, i };
    }
    free(tab);
    return n;
}

static void drift_report(const Trace *a, const Trace *b)
{
    First *fa = malloc(BLK_MAX * sizeof *fa), *fb = malloc(BLK_MAX * sizeof *fb);
    const size_t na = firsts(a, fa, BLK_MAX), nb = firsts(b, fb, BLK_MAX);
    printf("drift (first access of each hardware block; B-A frame gap changes):\n");
    long prev = 0; int have = 0; unsigned shown = 0;
    for (size_t i = 0; i < na && shown < 12; i++)
        for (size_t j = 0; j < nb; j++)
            if (fb[j].key == fa[i].key) {
                const long gap = (long)fb[j].frame - (long)fa[i].frame;
                if (!have || gap != prev) {
                    const Rec *r = &a->r[fa[i].idx];
                    printf("  A frame %u, B frame %u (gap %+ld) at %08x %c pc %08x [%s]\n", fa[i].frame, fb[j].frame, gap, r->addr, r->info & 1 ? 'W' : 'R', r->pc, area(r->addr));
                    prev = gap; have = 1; shown++;
                }
                break;
            }
    free(fa); free(fb);
}

static void stall_report(const char *tag, const Trace *t)
{
    if (!t->n) return;
    const uint32_t last = t->r[t->n - 1].frame;
    typedef struct { unsigned cpu; uint32_t pc, addr; uint64_t n; int w; } Spin;
    Spin sp[64]; unsigned ns = 0; uint64_t total = 0;
    int wrote[8] = {0}, seen[8] = {0};
    unsigned minit = 0, sinit = 0;
    for (size_t i = 0; i < t->n; i++) {
        const Rec *r = &t->r[i];
        const unsigned cpu = (r->info >> 16) & 7;
        seen[cpu] = 1;
        if ((r->info & 1) && r->addr < 0xfffffe00u) wrote[cpu] = 1;
        if ((r->info & 1) && r->addr >= 0x01000000u && r->addr < 0x02000000u) { if (r->addr & 0x800000u) sinit++; else minit++; }
        if (r->frame != last) continue;
        total += r->count;
        unsigned k = 0;
        while (k < ns && !(sp[k].cpu == cpu && sp[k].pc == r->pc && sp[k].addr == r->addr && sp[k].w == (int)(r->info & 1))) k++;
        if (k == ns && ns < 64) sp[ns++] = (Spin){ cpu, r->pc, r->addr, 0, (int)(r->info & 1) };
        if (k < 64 && k < ns) sp[k].n += r->count;
    }
    printf("stall [%s] last frame %u: %llu accesses\n", tag, last, (unsigned long long)total);
    for (unsigned pass = 0; pass < 4; pass++) {
        unsigned best = ns; uint64_t bn = 0;
        for (unsigned k = 0; k < ns; k++) if (sp[k].n > bn) { bn = sp[k].n; best = k; }
        if (best == ns) break;
        printf("  cpu %u pc %08x %c %08x [%s] x%llu%s\n", sp[best].cpu, sp[best].pc, sp[best].w ? 'W' : 'R', sp[best].addr, area(sp[best].addr),
               (unsigned long long)bn, total && bn * 2 > total ? "  <- spin" : "");
        sp[best].n = 0;
    }
    for (unsigned c = 0; c < 8; c++) if (seen[c] && !wrote[c]) printf("  cpu %u never wrote a hardware register\n", c);
    printf("  MINIT writes (-> slave FRT) %u, SINIT writes (-> master FRT) %u\n", minit, sinit);
}

// writes only, as (addr, value, info) keys; the other trace is searched for the last K writes of this one
static void progress_report(const char *ta, const Trace *a, const char *tb, const Trace *b)
{
    enum { K = 16 };
    size_t na = 0, nb = 0;
    size_t *wa = malloc(a->n * sizeof *wa), *wb = malloc(b->n * sizeof *wb);
    for (size_t i = 0; i < a->n; i++) if (a->r[i].info & 1) wa[na++] = i;
    for (size_t i = 0; i < b->n; i++) if (b->r[i].info & 1) wb[nb++] = i;
    // consecutive identical writes (a spin that writes the same value) are one step; the search walks back from the end of A until a
    // window of K writes is found in B, so a loop that only exists in one trace does not hide the point where they were still alike
    size_t m = 0;
    for (size_t i = 0; i < na; i++) if (!m || a->r[wa[m - 1]].addr != a->r[wa[i]].addr || a->r[wa[m - 1]].value != a->r[wa[i]].value) wa[m++] = wa[i];
    na = m; m = 0;
    for (size_t i = 0; i < nb; i++) if (!m || b->r[wb[m - 1]].addr != b->r[wb[i]].addr || b->r[wb[m - 1]].value != b->r[wb[i]].value) wb[m++] = wb[i];
    nb = m;
    if (na >= K && nb >= K) {
        size_t lo = na > 20000 ? na - 20000 : K;
        for (size_t end = na; end >= lo; end--) {
            const size_t st = end - K;
            for (size_t at = nb - K + 1; at-- > 0;) {
                size_t k = 0;
                while (k < K && a->r[wa[st + k]].addr == b->r[wb[at + k]].addr && a->r[wa[st + k]].value == b->r[wb[at + k]].value
                       && (a->r[wa[st + k]].info & 0xffff) == (b->r[wb[at + k]].info & 0xffff)) k++;
                if (k < K) continue;
                const size_t after = at + K;
                if (after < nb && end < na + 1) {
                    printf("progress: %s writes %zu distinct steps after the window matched in %s; the %d writes ending at frame %u of %s are found in %s at frame %u;\n"
                           "  %s then goes on with %zu more writes (to frame %u):\n", ta, na - end, tb, K, a->r[wa[end - 1]].frame, ta, tb, b->r[wb[at]].frame, tb, nb - after, b->r[b->n - 1].frame);
                    for (size_t q = after; q < nb && q < after + 8; q++) {
                        const Rec *r = &b->r[wb[q]];
                        printf("    %s frame %u pc %08x W%u %08x <- %x [%s]\n", tb, r->frame, r->pc, (r->info >> 8) & 255, r->addr, r->value, area(r->addr));
                    }
                }
                goto done;
            }
        }
    }
done:
    free(wa); free(wb);
}

int dp_desync_hw(int argc0, char **argv0)
{
    char *argv[64]; int argc = argc0 + 1; if (argc > 63) argc = 63; argv[0] = "desync hw"; for (int k = 1; k < argc; k++) argv[k] = argv0[k - 1]; argv[argc] = NULL;
    if (argc < 3) { fprintf(stderr, "usage: deepeel desync hw A.hw B.hw [--offset-b N] [--max N]\n"); return 2; }
    int off_b = 0; unsigned max = 40;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--offset-b")) off_b = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--max")) max = (unsigned)atoi(argv[i + 1]);
    }
    Trace a, b;
    if (!load(argv[1], &a, 0) || !load(argv[2], &b, off_b)) return 2;
    printf("A %zu distinct accesses, B %zu\n", a.n, b.n);
    // Walk both streams; on a mismatch resynchronise per hardware area: a missing/extra access of area X does not hide the others.
    size_t i = 0, j = 0; unsigned shown = 0;
    while (i < a.n && j < b.n && shown < max) {
        const Rec *x = &a.r[i], *y = &b.r[j];
        if (x->addr == y->addr && x->info == y->info && x->value == y->value) { i++; j++; continue; }
        shown++;
        printf("divergence %u [%s] (A frame %u, B frame %u):\n", shown, area(x->addr), x->frame, y->frame);
        for (size_t k = i >= 2 ? i - 2 : 0; k < i; k++) show("A before", &a, k);
        show("A", &a, i); show("B", &b, j);
        // find the nearest re-match within a window (an insertion on one side), else skip the pair
        size_t bi = 0, bj = 0; int found = 0;
        for (size_t d = 1; d <= 64 && !found; d++)
            for (size_t k = 0; k <= d && !found; k++) {
                const size_t ii = i + k, jj = j + (d - k);
                if (ii < a.n && jj < b.n && a.r[ii].addr == b.r[jj].addr && a.r[ii].info == b.r[jj].info && a.r[ii].value == b.r[jj].value) { bi = ii; bj = jj; found = 1; }
            }
        if (found) { printf("  resync: A skips %zu, B skips %zu\n", bi - i, bj - j); i = bi; j = bj; }
        else { i++; j++; }
    }
    printf("compared up to A #%zu / B #%zu%s\n", i, j, shown >= max ? " (stopped at --max)" : "");
    drift_report(&a, &b);
    stall_report("A", &a); stall_report("B", &b);
    progress_report("A", &a, "B", &b); progress_report("B", &b, "A", &a);
    return shown ? 1 : 0;
}
