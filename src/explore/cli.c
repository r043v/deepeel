// cli.c: see cli.h.
#include "cli.h"
#include "../core/sysmem.h"
#include "stop.h"
#include "../gui/fbwatch.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Options of the retired engines: named, so that an old script learns why it stops.
static const char *const retired[] = {
    "--bank-dispatch", "--checkpoints", "--closure-rounds", "--covered-keep", "--ctx-cap", "--ctx-live", "--demo",
    "--epoch", "--export-playable", "--export-slot", "--export-state", "--fork-paths", "--frames", "--from-png",
    "--frontier-cap-gb", "--gui", "--heat", "--html", "--human", "--input", "--inputs", "--irq-fork-cap", "--json",
    "--loop-cap", "--lot", "--lot-drain", "--max-paths", "--mem-cap", "--no-context-evict", "--no-covered-prune",
    "--no-irq-fork", "--no-key-fork", "--no-p1-fork", "--no-provenance", "--no-siblings", "--no-static",
    "--no-tas-rng", "--nocredit-cut", "--novelty", "--novelty-archive", "--novelty-cells", "--novelty-frames",
    "--pad-fork-cap", "--png", "--queue", "--queue-mem", "--ram-code", "--ram-code-forced", "--search-limit",
    "--second-pass", "--seed", "--seed-cap", "--seed-vectors", "--session-cells", "--spool", "--spool-cap-mb",
    "--spool-to-frontier", "--stagnation", "--stall", "--tas-ckpt", "--tas-ckpt-live", "--tas-ckpt-max",
    "--tas-ckpt-secs", "--tas-rng-frames", "--tas-rng-per", "--tas-rng-share", "--tas-solo", "--tier",
    "--tree", "--uniform-hold", "--until-static", "--yield-min", "--yield-window",
};

// --jobs auto: one explorer per core left free (all but two), bounded by available RAM at ~1.5 GiB
// per explorer. Decided once at launch (not re-tuned while running); stderr says what was chosen.
unsigned dp_cli_auto_jobs(void) {
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    long n = cpus > 2 ? cpus - 2 : 1;
    DpSysMem sm;
    if (dp_sysmem(&sm)) { long byram = (long)(sm.avail / (1536ull << 10)); if (byram < n) n = byram; }
    if (n < 1) n = 1;
    fprintf(stderr, "deepeel: --jobs auto -> %ld explorers (%ld cores online)\n", n, cpus);
    return (unsigned)n;
}

static int number(const char *option, const char *text, uint64_t max, uint64_t *value) {
    char *end;
    errno = 0;
    unsigned long long v = strtoull(text, &end, 0);
    if (errno || end == text || *end || *text == '-' || v > max) {
        fprintf(stderr, "deepeel: invalid value for %s: %s\n", option, text);
        return 0;
    }
    *value = v;
    return 1;
}

int dp_cli_option(DpCli *x, DpCoreConfig *c, int argc, char **argv, int *i) {
    const char *a = argv[*i];
    const int more = *i + 1 < argc;
    uint64_t v;
    if (!strcmp(a, "--core")) return 1;   // the kernel is the only engine
    if (!strcmp(a, "--mapwin")) {   // the live ROM map is installed by main(); only its scale is skipped here
        if (more && argv[*i + 1][0] >= '1' && argv[*i + 1][0] <= '8' && !argv[*i + 1][1]) ++*i;
        return 1;
    }
    if (!strcmp(a, "--watch")) {   // 1..60 images per second, 30 by default
        int fps = 30;
        if (more && argv[*i + 1][0] >= '0' && argv[*i + 1][0] <= '9') fps = atoi(argv[++*i]);
        if (fps < 1) fps = 1;
        if (fps > 60) fps = 60;
        c->watch_every = (unsigned)(60 / fps);
        x->watch = 1;
        return 1;
    }
    if (more) {
        const char *value = argv[*i + 1];
        const char **path = !strcmp(a, "--text") ? &x->text : !strcmp(a, "--summary") ? &x->summary :
                            !strcmp(a, "--map") ? &x->map : !strcmp(a, "--cov") ? &x->cov :
                            !strcmp(a, "--rtcode") ? &x->rtcode : !strcmp(a, "--spx") ? &x->spx : NULL;
        if (path) { *path = value; ++*i; return 1; }
        if (!strcmp(a, "--watch-dump")) {
            x->watch_dump = value; ++*i;
            setenv("DP_WATCH_SMOOTH", "0", 0);
            if (!c->watch_every) c->watch_every = 2;
            return 1;
        }
        if (!strcmp(a, "--tas")) {
            if (x->tas_n == DP_CLI_TAS_MAX) { fprintf(stderr, "deepeel: at most %d TAS movies\n", DP_CLI_TAS_MAX); return -1; }
            x->tas[x->tas_n++] = value; ++*i;
            return 1;
        }
        if (!strcmp(a, "--jobs")) {
            ++*i;
            if (!strcmp(value, "auto")) { c->jobs = dp_cli_auto_jobs(); c->adaptive = 1; return 1; }
            if (!number(a, value, 65536, &v) || !v) return -1;
            c->jobs = (unsigned)v;
            return 1;
        }
        if (!strcmp(a, "--max-total")) { if (!number(a, value, UINT64_MAX, &v)) return -1; c->max_total = v; ++*i; return 1; }
        if (!strcmp(a, "--max-steps")) { if (!number(a, value, UINT32_MAX, &v)) return -1; c->max_path_steps = v; ++*i; return 1; }
        // fork counters are bytes
        if (!strcmp(a, "--fork-cap")) { if (!number(a, value, 255, &v)) return -1; c->fork_site_cap = (unsigned)v; ++*i; return 1; }
        if (!strcmp(a, "--progress")) { if (!number(a, value, UINT32_MAX, &v)) return -1; c->progress_secs = (unsigned)v; ++*i; return 1; }
        if (!strcmp(a, "--cov-every")) { if (!number(a, value, UINT32_MAX, &v)) return -1; c->snap_secs = (unsigned)v; ++*i; return 1; }
        if (!strcmp(a, "--time-limit")) { if (!number(a, value, UINT32_MAX, &v)) return -1; x->time_limit = (unsigned)v; ++*i; return 1; }
        if (!strcmp(a, "--play")) { if (!number(a, value, UINT32_MAX, &v)) return -1; c->play_frames = (uint32_t)v; ++*i; return 1; }
    }
    int used = dp_core_parse_option(c, argc, argv, *i);
    if (used) { *i += used - 1; return 1; }
    for (size_t k = 0; k < sizeof retired / sizeof *retired; k++)
        if (!strcmp(a, retired[k])) { fprintf(stderr, "deepeel: %s: retired option\n", a); return -1; }
    return 0;
}

const char *dp_cli_movie(const DpCli *x) {
    if (!x->tas_n) return NULL;
    for (int i = 1; i < x->tas_n; i++)
        fprintf(stderr, "deepeel: --tas %s left out: one exploration replays one movie (`deepeel ROM` replays them all)\n", x->tas[i]);
    return x->tas[0];
}

#ifndef _WIN32
static void on_time_limit(int sig) { (void)sig; dp_stop = 1; }
#endif

int dp_cli_run(const DpCli *x, const char *id, DpMachine *m, size_t rom_size, DpCoreConfig *c, DpCoreResult *r) {
    dp_stop = 0;
    if (!c->snap_cov) c->snap_cov = x->cov;   // periodic coverage snapshot next to the final one
#ifdef _WIN32
    void *timer = x->time_limit ? dp_timer_start(x->time_limit, &dp_stop) : NULL;
    if (x->time_limit && !timer) { fprintf(stderr, "deepeel: cannot start time limit timer\n"); return 0; }
#else
    if (x->time_limit) { signal(SIGALRM, on_time_limit); alarm(x->time_limit); }
#endif
    if (x->watch) {
        char title[64];
        snprintf(title, sizeof title, "deepeel %s watch", id);
        if (c->tas_frames && c->dsy_movie) {   // the title names the replayed movie
            const char *base = strrchr(c->dsy_movie, '/');
            dp_fbwatch_caption(base ? base + 1 : c->dsy_movie);
        }
        dp_fbwatch_start(title);
    }
    const int ok = dp_core_explore_cli(m, rom_size, c, r, x->summary ? x->summary : x->text ? x->text : x->cov);
#ifdef _WIN32
    dp_timer_stop(timer);
#else
    if (x->time_limit) alarm(0);
#endif
    if (x->watch) dp_fbwatch_stop();
    if (x->watch_dump && dp_fb_dump_ppm(x->watch_dump)) fprintf(stderr, "deepeel: no frame to dump\n");
    return ok;
}

static void cannot(const char *path) { fprintf(stderr, "deepeel: cannot write %s\n", path); }

void dp_cli_report(const DpCli *x, FILE *out, const char *id, const char *rom, const DpMachine *m,
                   const DpCoreConfig *c, const DpCoreResult *r) {
    dp_core_report(out, id, r);
    if (m && m->report_extra) m->report_extra(m, out);
    if (x->spx) {   // the machine-readable driver export, next to the coverage
        FILE *f = fopen(x->spx, "w");
        if (!f) cannot(x->spx);
        else {
            if (m && m->export_extra) m->export_extra(m, f);
            fclose(f);
        }
    }
    if (dp_core_write_romdata(c->romdata_out, r) < 0) cannot(c->romdata_out);
    if (dp_core_write_evidence(c->evidence_out, id, r) < 0) cannot(c->evidence_out);
    dp_core_write_cov(x->cov, id, m, r);
    const char *ram = getenv("DEEPEEL_RAM_LINES");
    if (ram && *ram) {
        if (r->ra.n) {
            FILE *f = fopen(ram, "a");
            if (f) { dp_ramarch_write_cov(&r->ra, f); fclose(f); } else cannot(ram);
        }
        if (x->cov && x->cov[0]) dp_ramarch_append_lines(ram, x->cov);
    }
    if (x->rtcode && r->ra.n) {
        FILE *f = fopen(x->rtcode, "w");
        if (f) { dp_ramarch_write(&r->ra, f, id); fclose(f); } else cannot(x->rtcode);
    }
    if (dp_core_write_map(x->map, id, rom, r) < 0) cannot(x->map);
    if (dp_core_write_summary(x->summary, id, r) < 0) cannot(x->summary);
    if (x->text) {
        FILE *f = fopen(x->text, "w");
        if (f) { dp_core_report(f, id, r); fclose(f); } else cannot(x->text);
    }
}
