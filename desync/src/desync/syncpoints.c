// `desync syncpoints REF CAND [--context N]` : a block-level recompiled run against an instruction-level one.  Both are
// text logs of `sp <clock> <pc hex>` lines in execution order: the reference has one per instruction, the candidate only
// the points where it can be observed (block entries, interpreter fallbacks).  Every candidate point must lie on the
// reference's path, same clock and same pc; the first that does not is reported with the last common point and the
// reference's instructions from there, which is where the candidate's block went its own way.  A candidate point after
// the reference's last point is a divergence too: the candidate ran past the reference's stop deadline or state.
// Optional `st <clock> <pc hex>` lines mark where a run paused (end of a scheduler slice). Both runs schedule the same
// slices, so when both logs carry them the two sequences must be equal: a block that overruns a slice end shows there,
// long before an interrupt taken one instruction late leaves the reference's path.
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

static int next_stop(FILE *f, Point *p) {
    char line[160];
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "st %llu %lx", &p->clock, &p->pc) == 2) return 1;
    return 0;
}

// The first stop the two logs disagree on: returns its 1-based index, 0 when they agree or one log has none.
static unsigned long long first_stop_diff(FILE *fr, FILE *fc, Point *ref, Point *cand, int *ref_ok, int *cand_ok) {
    unsigned long long n = 0, found = 0;
    for (;;) {
        *ref_ok = next_stop(fr, ref);
        *cand_ok = next_stop(fc, cand);
        if (n == 0 && (!*ref_ok || !*cand_ok)) break;
        if (!*ref_ok && !*cand_ok) break;
        n++;
        if (*ref_ok != *cand_ok || ref->clock != cand->clock || ref->pc != cand->pc) { found = n; break; }
    }
    rewind(fr);
    rewind(fc);
    return found;
}

static void report_stop(unsigned long long index, Point ref, Point cand, int ref_ok, int cand_ok) {
    printf("DIVERGENCE at slice stop %llu:", index);
    if (cand_ok) printf(" candidate stopped at clock %llu pc %05lx,", cand.clock, cand.pc);
    else printf(" the candidate has no more stops,");
    if (ref_ok) printf(" reference at clock %llu pc %05lx\n", ref.clock, ref.pc);
    else printf(" the reference has no more stops\n");
}

/* The state line a trace may print after a point (registers, I/O): the next
 * line, unless it is a point itself.  The file position is kept. */
static int state_line(FILE *f, char *line, size_t size) {
    const long at = ftell(f);
    const int got = fgets(line, (int)size, f) != NULL && strncmp(line, "sp ", 3) && strncmp(line, "st ", 3);
    fseek(f, at, SEEK_SET);
    if (got) line[strcspn(line, "\r\n")] = 0;
    return got;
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
    int have_ref = 0, rc = 0;
    long common_at = -1;   // file offset of the reference right after the last common point
    unsigned long long matched = 0;
    Point stop_ref = {0, 0}, stop_cand = {0, 0};
    int ref_ok = 0, cand_ok = 0;
    const unsigned long long stop = first_stop_diff(fr, fc, &stop_ref, &stop_cand, &ref_ok, &cand_ok);
    const unsigned long long stop_clock = !ref_ok ? stop_cand.clock : !cand_ok ? stop_ref.clock :
        stop_ref.clock < stop_cand.clock ? stop_ref.clock : stop_cand.clock;
    have_ref = next_point(fr, &r);
    while (next_point(fc, &c)) {
        if (stop && c.clock > stop_clock) break;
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
            char ref_state[512], cand_state[512];
            if (state_line(fr, ref_state, sizeof ref_state) && state_line(fc, cand_state, sizeof cand_state) &&
                strcmp(ref_state, cand_state)) {
                printf("DIVERGENCE at sync point %llu: same clock %llu pc %05lx, different state\n",
                       matched + 1, c.clock, c.pc);
                printf("  reference %s\n  candidate %s\n", ref_state, cand_state);
                rc = 1;
                break;
            }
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
    if (!rc && stop) {
        report_stop(stop, stop_ref, stop_cand, ref_ok, cand_ok);
        rc = 1;
    }
    if (!rc && !matched) { printf("no sync point in %s\n", cand_path); rc = 2; }
    if (!rc) printf("identical: %llu sync points on the reference path\n", matched);
    fclose(fr);
    fclose(fc);
    return rc;
}
