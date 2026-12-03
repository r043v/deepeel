// hwtrace_diff: compares two hardware-access traces (20-byte records {frame, pc, addr, value, info}, info = write | width << 8 | cpu << 16)
// written by the patched Yabause oracle (YB_HWTRACE) and by the core (DP_SATURN_HWTRACE).  Timing differs between emulators, so the streams are
// compared as sequences of *distinct* accesses: consecutive identical reads (same cpu, address, width, value) collapse into one, which removes
// the polling-loop count.  Writes are never collapsed.  Reports the first divergence per hardware area, with the surrounding accesses.
// usage: hwtrace_diff A.hw B.hw [--offset-b N] [--max N] [--area-limit N]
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
    if (a >= 0x05d00000u && a < 0x05d00020u) return "vdp1.regs";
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

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: hwtrace_diff A.hw B.hw [--offset-b N] [--max N]\n"); return 2; }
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
    return shown ? 1 : 0;
}
