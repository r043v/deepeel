// `desync cyclediff A.log B.log` — instruction-level diff of two cycle traces ("ct" lines, one per master instruction:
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

// --costs: mean cycle cost per instruction address, for traces that never run in step (one core is late, or waits in a
// loop the other has left).  A core may report a shifted pc (pipeline), so the shift of B that makes the means agree
// best is chosen first.  Ranked by the cycles A spends above B's mean for the instructions A executed.
typedef struct { uint32_t pc; long n; double cycles; } Cost;
typedef struct { Cost *e; size_t cap, used; } Costs;

static Cost *cost_slot(const Costs *t, uint32_t pc) {
    size_t i = (size_t)(pc * 2654435761u) & (t->cap - 1);
    while (t->e[i].n && t->e[i].pc != pc) i = (i + 1) & (t->cap - 1);
    return &t->e[i];
}

static int cost_add(Costs *t, uint32_t pc, long n, double cycles) {
    if (2 * (t->used + 1) > t->cap) {
        Costs g = { calloc(t->cap ? 2 * t->cap : 4096, sizeof *g.e), t->cap ? 2 * t->cap : 4096, t->used };
        if (!g.e) return 0;
        for (size_t i = 0; i < t->cap; i++) if (t->e[i].n) *cost_slot(&g, t->e[i].pc) = t->e[i];
        free(t->e);
        *t = g;
    }
    Cost *c = cost_slot(t, pc);
    if (!c->n) { c->pc = pc; t->used++; }
    c->n += n; c->cycles += cycles;
    return 1;
}

typedef struct { uint32_t pc; long na, nb; double ma, mb, excess; } Row;

static int by_excess(const void *a, const void *b) {
    const double x = ((const Row *)a)->excess, y = ((const Row *)b)->excess, ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    return ax < ay ? 1 : ax > ay ? -1 : ((const Row *)a)->pc < ((const Row *)b)->pc ? -1 : 1;
}

static int costs(FILE *fa, FILE *fb, long top) {
    Costs t[2] = { { 0 }, { 0 } };
    long count[2] = { 0, 0 }, total[2] = { 0, 0 };
    char line[2048];
    Ct c;
    for (int side = 0; side < 2; side++)
        while (next(side ? fb : fa, &c, line, sizeof line)) {
            if (!cost_add(&t[side], c.pc, 1, c.d)) { perror("cyclediff"); return 2; }
            count[side]++; total[side] += c.d;
        }
    if (!count[0] || !count[1]) { printf("cyclediff: no instruction in one of the traces\n"); return 2; }
    static const int shifts[] = { 0, 2, -2, 4, -4 };
    int shift = 0;
    double best = -1;
    for (unsigned k = 0; k < sizeof shifts / sizeof *shifts; k++) {
        double gap = 0, weight = 0;
        for (size_t i = 0; i < t[0].cap; i++) {
            const Cost *a = &t[0].e[i];
            if (!a->n) continue;
            const Cost *b = cost_slot(&t[1], a->pc + (uint32_t)shifts[k]);
            const long n = !b->n ? 0 : a->n < b->n ? a->n : b->n;
            const double d = n ? a->cycles / a->n - b->cycles / b->n : 0;
            gap += n * (d < 0 ? -d : d); weight += n;
        }
        // the share of A's instructions without a partner counts as a gap too, or a shift that matches little would win
        const double score = (weight ? gap / weight : 1e9) + 100.0 * (1.0 - weight / count[0]);
        if (best < 0 || score < best) { best = score; shift = shifts[k]; }
    }
    Row *rows = malloc((t[0].used ? t[0].used : 1) * sizeof *rows);
    if (!rows) { perror("cyclediff"); return 2; }
    size_t n = 0;
    for (size_t i = 0; i < t[0].cap; i++) {
        const Cost *a = &t[0].e[i];
        if (!a->n) continue;
        const Cost *b = cost_slot(&t[1], a->pc + (uint32_t)shift);
        if (!b->n) continue;
        const double ma = a->cycles / a->n, mb = b->cycles / b->n, excess = a->n * (ma - mb);
        if (excess > 0.5 || excess < -0.5) rows[n++] = (Row){ a->pc, a->n, b->n, ma, mb, excess };
    }
    qsort(rows, n, sizeof *rows, by_excess);
    printf("cyclediff: A %ld instructions, %.2f cycles each; B %ld instructions, %.2f; B pc = A pc %+d\n",
           count[0], (double)total[0] / count[0], count[1], (double)total[1] / count[1], shift);
    for (size_t i = 0; i < n && i < (size_t)top; i++)
        printf("COST pc=%08x: A %ld x %.2f cycles, B %ld x %.2f (A spends %+.0f)\n",
               rows[i].pc, rows[i].na, rows[i].ma, rows[i].nb, rows[i].mb, rows[i].excess);
    if (!n) printf("cyclediff: same mean cost at every common instruction\n");
    free(rows); free(t[0].e); free(t[1].e);
    return n ? 1 : 0;
}

/* Active H40 VRAM, initially empty. Each word reserves two consecutive
 * GPGX external slots. Reusing the oldest of four entries can stall the CPU. */
typedef struct { long long time, ready[4]; unsigned head; } MdQueue;
static void md_vram_long(MdQueue *q) {
    static const unsigned slots[] = {352,820,948,1076,1332,1460,1588,1844,1972,
                                     2100,2356,2484,2612,2868,2996,3124,3364,3380};
    for (unsigned word = 0; word < 2; ++word) {
        if (q->time < q->ready[q->head]) q->time = q->ready[q->head];
        long long last = q->ready[(q->head + 3) % 4];
        if (last < q->time) last = q->time;
        unsigned i = 0;
        while (i < 18 && slots[i] <= last % 3420) ++i;
        ++i;
        q->ready[q->head] = (last / 3420 + i / 18) * 3420 + slots[i % 18];
        q->head = (q->head + 1) % 4;
    }
}

/* Compare DP_MD_PCLOG frames with a GPGX byte table in master clocks.
 * Replay the observed path, without assuming the oracle took the same path. */
static int md_loop(int argc, char **argv) {
    unsigned entry;
    unsigned long offset;
    char tail;
    unsigned vram = 0, lo = 0, hi = 0, longs = 0, phases = 127;
    MdQueue queues[7] = {0};
    unsigned sites[64], nsites = 0, branches = 0;
    unsigned wait = 0, wrap = 0, scale = 1, until = UINT32_MAX;
    for (int i = 6; i < argc; i += 2) {
        if (i + 1 >= argc) return 2;
        if (!strcmp(argv[i], "--vram-h40") || !strcmp(argv[i], "--vram-h40-late")) {
            if (vram || sscanf(argv[i+1], "%x:%x%c", &lo, &hi, &tail) != 2 ||
                lo > hi || hi > 0xffffff) return 2;
            vram = !strcmp(argv[i], "--vram-h40") ? 1 : 2;
        } else if (!strcmp(argv[i], "--wait")) {
            if (sscanf(argv[i+1], "%u%c", &wait, &tail) != 1 || wait > 65535) return 2;
        } else if (!strcmp(argv[i], "--wait-at")) {
            if (nsites >= sizeof sites / sizeof sites[0] ||
                sscanf(argv[i+1], "%x%c", &sites[nsites], &tail) != 1 || sites[nsites] > 0xffffff) return 2;
            ++nsites;
        } else if (!strcmp(argv[i], "--wrap") || !strcmp(argv[i], "--wrap-master")) {
            if (wrap || argv[i+1][0] == '-') return 2;
            if (!strcmp(argv[i], "--wrap-master")) scale = 7;
            if (sscanf(argv[i+1], "%u%c", &wrap, &tail) != 1 || !wrap) return 2;
        } else if (!strcmp(argv[i], "--until")) {
            if (sscanf(argv[i+1], "%x%c", &until, &tail) != 1 || until > 0xffffff) return 2;
        } else return 2;
    }
    if (argc < 6 || (vram && (wait || wrap)) || (nsites && !wait) || sscanf(argv[5], "%x%c", &entry, &tail) != 1 ||
        sscanf(argv[4], "%lx%c", &offset, &tail) != 1 || offset > 0x7fffffffUL) {
        fprintf(stderr, "usage: cyclediff --md-loop LOG ROM TABLE_FILE HEX_OFFSET HEX_PC [--vram-h40[-late] LO:HI] [--wait CLOCKS [--wait-at HEX_PC]...] [--wrap CYCLES | --wrap-master CLOCKS] [--until HEX_PC]\n");
        return 2;
    }
    if (wait && !nsites) sites[nsites++] = entry;
    FILE *log = fopen(argv[1], "r"), *rom = fopen(argv[2], "rb"), *table = fopen(argv[3], "rb");
    static unsigned char costs[65536];
    int status = 2;
    if (!log || !rom || !table || fseek(table, offset, SEEK_SET) ||
        fread(costs, 1, sizeof costs, table) != sizeof costs) goto done;
    char line[512];
    unsigned pc = 0, next_pc, raw, visits = 0, differences = 0;
    long long expected = 0, total = 0, residual = 0;
    unsigned accesses = 0;
    /* Keep all timestamps in the same units as the requested frame period. */
    long long base = 0, first = 0, cycle = 0, start = 0;
    const int check_phase = wait || (scale == 7 && wrap % 7);
    const int clocks_per_unit = 7 / scale;
    const char *unit = scale == 7 ? "master_clocks" : "cycles";
    int low = 0, high = 6;
    while (fgets(line, sizeof line, log)) {
        if (sscanf(line, "PC %u %x", &raw, &next_pc) != 2) continue;
        long long now = (long long)raw * scale;
        if (now < cycle - base) {
            if (!wrap || cycle - base >= wrap || base > INT64_MAX / 7 - wrap) goto done;
            base += wrap;
        }
        if (now > INT64_MAX / 7 - base) goto done;
        now += base;
        if (visits) {
            unsigned char code[4];
            if (now < cycle || pc > 0xffffff || fseek(rom, pc, SEEK_SET) ||
                fread(code, 1, sizeof code, rom) != sizeof code) goto done;
            unsigned op = code[0] * 256u + code[1];
            int clocks = costs[op];
            if ((op & 0xfb80) == 0x4880 && (op & 0x38) >= 0x10) {
                unsigned mask = code[2] * 256u + code[3];
                for (; mask; mask &= mask - 1) clocks += (op & 64) ? 56 : 28;
            } else if ((op & 0xf020) == 0xe000 && (op & 0xc0) != 0xc0) {
                unsigned shift = (op >> 9) & 7;
                clocks += 14 * (shift ? shift : 8);
            } else if ((op & 0xfff8) == 0x51c8) {
                clocks += next_pc == pc + 4 ? 14 : -14;
            } else if (op >= 0x6200 && op <= 0x6fff) {
                /* A word displacement of two targets the fall-through PC.
                 * The PC alone cannot distinguish the two paths there. */
                int short_form = code[1] != 0;
                if (next_pc == pc + (short_form ? 2 : 4) &&
                    (short_form || code[2] != 0 || code[3] != 2)) {
                    clocks += short_form ? -14 : 14;
                    ++branches;
                }
            }
            for (unsigned i = 0; i < nsites; ++i) {
                if (pc != sites[i]) continue;
                clocks += (int)wait;
                ++accesses;
                break;
            }
            expected += clocks;
            total += clocks;
            /* An integer CPU timestamp truncates a common unknown initial
             * phase. Intersect the possible phases at every instruction. */
            residual = clocks_per_unit * (now - first) - total;
            if (vram) {
                int write = pc >= lo && pc <= hi;
                if (write && (op & 0xf1f8) != 0x2080) goto done; /* MOVE.L Dn,(An) */
                longs += write;
                for (unsigned i = 0; i < 7; ++i) {
                    MdQueue *q = &queues[i];
                    if (write && vram == 1) md_vram_long(q);
                    q->time += clocks;
                    if (write && vram == 2) md_vram_long(q);
                    if (q->time / 7 != now) phases &= ~(1u << i);
                }
                if (!phases) {
                    printf("  first FIFO mismatch after pc=%06x observed=%lld predicted=%lld..%lld cycles\n",
                           pc, now, queues[0].time / 7, queues[6].time / 7);
                    differences = 1;
                    break;
                }
            } else if (check_phase && residual <= high && residual + 6 >= low) {
                if (residual > low) low = (int)residual;
                if (residual + 6 < high) high = (int)residual + 6;
            } else if (check_phase) {
                if (!differences++)
                    printf("  first phase mismatch after pc=%06x op=%04x residual=%+lld master clocks at=%lld %s\n",
                           pc, op, residual, now, unit);
            } else if (clocks_per_unit * (now - cycle) != clocks && differences++ < 10)
                printf("  pc=%06x op=%04x observed=%lld table=%d master clocks\n",
                       pc, op, clocks_per_unit * (now - cycle), clocks);
        }
        if (next_pc == entry) {
            if (!visits) {
                first = now;
                if (vram) for (unsigned i = 0; i < 7; ++i) queues[i].time = first * 7 + i;
            }
            if (visits && (!vram && (!wait || visits <= 3))) printf("  loop %u start=%lld observed=%lld table=%lld/%d %s\n",
                               visits, start, now - start, expected, clocks_per_unit, unit);
            ++visits;
            start = now;
            expected = 0;
        }
        cycle = now;
        pc = next_pc;
        if (visits && pc == until) break;
    }
    if (vram) {
        printf("md-loop: H40 VRAM longs=%u initial_phase_mask=0x%02x\n", longs, phases);
        if (differences) { status = 1; goto done; }
        if (!longs) goto done;
    }
    if (until != UINT32_MAX && pc != until) goto done;
    if (visits && until != UINT32_MAX)
        printf("  segment start=%lld end=%lld %s=%lld untaken_bcc=%u\n", first, cycle, unit, cycle - first, branches);
    if (check_phase && visits) {
        printf("  accesses=%u observed=%lld expected=%lld residual=%+lld master clocks",
               accesses, clocks_per_unit * (cycle - first), total, residual);
        if (!differences) printf(" initial_phase=%d..%d final_phase=%lld..%lld", low, high, low-residual, high-residual);
        putchar('\n');
    }
    printf("md-loop: visits=%u last_start=%lld last_pc=%06x at=%lld %s=%u\n",
           visits, start, pc, cycle, check_phase ? "inconsistent timestamps" : "instruction differences", differences);
    if ((visits >= 2 || (visits && until != UINT32_MAX && cycle > first)) && !ferror(log)) status = differences ? 1 : 0;
done:
    if (status == 2) fprintf(stderr, "md-loop: need readable inputs and two visits or a complete --until segment\n");
    if (log) fclose(log);
    if (rom) fclose(rom);
    if (table) fclose(table);
    return status;
}

int dp_desync_cyclediff(int argc, char **argv) {
    if (argc && !strcmp(argv[0], "--md-loop")) return md_loop(argc, argv);
    unsigned probe_a = 0, probe_b = 0;
    int reg = -1;
    long top = 0;
    const char *pa = NULL, *pb = NULL; long lag = 0, ctx = 6, drift_show = 8; int lag_given = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--probe")) {
            char tail;
            if (i + 2 >= argc || sscanf(argv[i+1], "%8x:%8x%c", &probe_a, &probe_b, &tail) != 2) return 2;
            i += 2;
            for (reg = 0; reg < 22 && strcmp(argv[i], NAMES[reg]); reg++) {}
            if (reg == 22) return 2;
        }
        else if (!strcmp(argv[i], "--costs")) { if (!top) top = 20; }
        else if (!strcmp(argv[i], "--top") && i + 1 < argc) top = atol(argv[++i]);
        else if (!strcmp(argv[i], "--lag") && i + 1 < argc) { lag = atol(argv[++i]); lag_given = 1; }
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = atol(argv[++i]);
        else if (!strcmp(argv[i], "--drift") && i + 1 < argc) drift_show = atol(argv[++i]);
        else if (!pa) pa = argv[i]; else if (!pb) pb = argv[i];
    }
    if (!pa || !pb || (reg >= 0 && lag_given) || (top && (reg >= 0 || lag_given))) { fprintf(stderr, "usage: desync cyclediff A B [--lag N | --probe HEX_PC_A:HEX_PC_B REGISTER | --costs [--top N]] [--context K] [--drift K]\n  lockstep from the first line of each (traces started at frame 0); --lag N instead pairs A frame f with B frame f+N; logs from DEEPEEL_SAT_CYCLETRACE / REF_CYCLETRACE\n"); return 2; }
    FILE *fa = fopen(pa, "r"), *fb = fopen(pb, "r");
    if (!fa || !fb) { perror("cyclediff"); return 2; }
    if (top) {
        const int result = costs(fa, fb, top);
        fclose(fa); fclose(fb);
        return result;
    }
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
