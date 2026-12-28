// `desync syncpoints REF CAND [--context N]` : a block-level recompiled run against an instruction-level one.  Both are
// text logs of `sp <clock> <pc hex>` lines in execution order: the reference has one per instruction, the candidate only
// the points where it can be observed (block entries, interpreter fallbacks).  Every candidate point must lie on the
// reference's path, same clock and same pc; the first that does not is reported with the last common point and the
// reference's instructions from there, which is where the candidate's block went its own way.  A candidate point after
// the reference's last point is a divergence too: the candidate ran past the reference's stop deadline or state.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "desync/cli.h"

typedef struct { unsigned long long clock; unsigned long pc; } Point;

static int next_point(FILE *f, Point *p) {
    char line[160];
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "sp %llu %lx", &p->clock, &p->pc) == 2) return 1;
    return 0;
}

int dp_desync_syncpoints(int argc, char **argv) {
    const char *ref_path = NULL, *cand_path = NULL;
    unsigned context = 8;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--context") && i + 1 < argc) context = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!ref_path) ref_path = argv[i];
        else if (!cand_path) cand_path = argv[i];
        else { cand_path = NULL; break; }
    }
    if (!cand_path) { fprintf(stderr, "usage: desync syncpoints REFERENCE CANDIDATE [--context N]\n"); return 2; }
    FILE *fr = fopen(ref_path, "r"), *fc = fopen(cand_path, "r");
    if (!fr || !fc) {
        fprintf(stderr, "desync syncpoints: cannot open %s\n", fr ? cand_path : ref_path);
        if (fr) fclose(fr);
        if (fc) fclose(fc);
        return 2;
    }
    Point r = {0, 0}, c, common = {0, 0};
    int have_ref = next_point(fr, &r), rc = 0;
    long common_at = -1;   // file offset of the reference right after the last common point
    unsigned long long matched = 0;
    while (next_point(fc, &c)) {
        while (have_ref && (r.clock < c.clock || (r.clock == c.clock && r.pc != c.pc))) have_ref = next_point(fr, &r);
        if (!have_ref && common_at >= 0 && c.clock > common.clock) {
            fseek(fr, common_at, SEEK_SET);
            Point last = common, p;
            while (next_point(fr, &p)) last = p;
            if (c.clock > last.clock) {
                printf("DIVERGENCE at sync point %llu: candidate at clock %llu pc %05lx, "
                       "after the reference ended at clock %llu pc %05lx\n",
                       matched + 1, c.clock, c.pc, last.clock, last.pc);
                printf("  last common point: clock %llu pc %05lx\n", common.clock, common.pc);
                rc = 1;
                break;
            }
        }
        if (have_ref && r.clock == c.clock && r.pc == c.pc) {
            common = c;
            common_at = ftell(fr);
            matched++;
            continue;
        }
        printf("DIVERGENCE at sync point %llu: candidate at clock %llu pc %05lx, the reference never passes there\n",
               matched + 1, c.clock, c.pc);
        if (common_at < 0) printf("  no common point before it\n");
        else printf("  last common point: clock %llu pc %05lx\n", common.clock, common.pc);
        fseek(fr, common_at < 0 ? 0 : common_at, SEEK_SET);
        printf("  reference from there:\n");
        Point p;
        for (unsigned n = 0; n < context && next_point(fr, &p); n++) printf("    clock %llu pc %05lx\n", p.clock, p.pc);
        rc = 1;
        break;
    }
    if (!rc && !matched) { printf("no sync point in %s\n", cand_path); rc = 2; }
    if (!rc) printf("identical: %llu sync points on the reference path\n", matched);
    fclose(fr);
    fclose(fc);
    return rc;
}
