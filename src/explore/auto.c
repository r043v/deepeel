// auto.c: the autonomous coverage campaign.  `deepeel ROM [OVERFLOW_DIR]` is the whole interface: this
// supervisor fetches the TAS movies of the ROM (TASVideos API through the tasdb module), replays them in
// parallel longest first (each replay = a child process with machine snapshots
// and a stagnation detector that logs desynced/incompatible movies), then works through one stack (stack.h) of what
// can be done from every snapshot (random pads, movie splices, both sides of every conditional), most promising
// first, one child per core, merges the coverage bytes of every child and writes the final PNG.  A campaign run
// again in the same directory resumes its stack.  CPU workers, RAM and swap, disk and overflow are managed here, with no script.
// Individual runs have their own stagnation limits. The campaign keeps serving pending regions.
#define _GNU_SOURCE
#ifdef _WIN32
#include "compat/proc.h"
#else
#define DP_MTIME_NS(st) ((long long)(st).st_mtim.tv_sec * 1000000000LL + (st).st_mtim.tv_nsec)
#endif
#include "../core/zfile.h"
#include "../core/sysmem.h"
#include "../core/emuprofile.h"
#include "auto.h"
#include "profile_set.h"
#include "../core/platforms.h"
#include "../core/machine.h"
#include "../core/dpmachine.h"
#include "core.h"
#include "tas.h"
#include "xpose.h"
#include "../core/dpmovie.h"
#include "../core/sha1.h"
#include "../core/shquote.h"
#include <dirent.h>
#include <ctype.h>
#include <glob.h>
#include <strings.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <pthread.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#include <sys/syscall.h>
#endif

#include "campaign.h"
#include "view_grid.h"
#include "scout_sig.h"
#include "live_buffer.h"
#include "../core/tasdb.h"
#include "stack.h"
#include "state_id.h"
#include "camp_trace.h"
#include "camp_script.h"
#include "padding.h"
#include "tasshot.h"
#include "../report/report.h"
#include "../gui/livewin.h"
#include "../gui/logpanel.h"
#include "static_walk.h"
#define CHILD_RSS_CAP g_child_rss_cap
static uint64_t g_child_rss_cap = CAMP_CHILD_RSS_CAP;   // per platform: a big machine starts near the small ones' cap
#define HUGE_STEPS "4611686018427387904"
#define LOCAL_MIN_FREE CAMP_LOCAL_MIN_FREE
#define SHED_FREE CAMP_SHED_FREE
#define HARD_MIN_FREE CAMP_HARD_MIN_FREE
/* The memory a child is expected to take: the largest of what the last CAMP_RSS_KEPT children held on average, and a
 * quarter more.  A child ends on a short peak, twice what it runs with, writing its report: charged to every running
 * child it left memory unused.  The reserve takes those peaks, and the newest child is killed when it does not. */
static size_t task_rss(const Task *t) { return t->rss_samples ? (size_t)(t->rss_sum / t->rss_samples) : t->rss_peak; }
typedef struct { size_t peaks[CAMP_RSS_KEPT]; unsigned n; } Rss;
static void rss_learn(Rss *r, size_t *est, size_t peak) {
    if (!peak) return;   // a child that died before it was ever sampled teaches nothing (an estimate of 0 divides by zero)
    if (peak > CHILD_RSS_CAP) peak = CHILD_RSS_CAP;
    r->peaks[r->n++ % CAMP_RSS_KEPT] = peak;
    size_t most = 0;
    for (unsigned i = 0; i < CAMP_RSS_KEPT; i++) if (r->peaks[i] > most) most = r->peaks[i];
    if (r->n >= CAMP_RSS_SAMPLES) *est = most + most / 4;
    else if (most > *est) *est = most;
}

typedef struct { char path[1100]; unsigned frames; unsigned long size; char emu[48]; uint64_t input; char rom[1100]; } Movie;   // emu: the source emulator, from the TASVideos API; rom: the ROM of another version it was recorded on (empty: ours)
static void read_phase(Task *t) {
    if (!t->lfr[0]) return;
    char p[1160], ph[12]; snprintf(p, sizeof p, "%s.st", t->lfr);
    FILE *f = fopen(p, "r"); unsigned a, b; size_t q;
    if (!f) return;
    if (fscanf(f, "%11s %u %u %zu", ph, &a, &b, &q) == 4) { memcpy(t->ph, ph, sizeof ph); t->rnd_done = a; t->rnd_total = b; t->queued = q; }
    fclose(f);
}
// the main tile's progress block: one line per technique (grey: nothing yet, white: running, green: all done)
static void draw_phases(DpCanvas *c, int y, const Stack *s) {
    Task *tk = s->tk;
    size_t mt = 0, md = 0, mr = 0, ms = 0, ar = 0, bt = 0, bd = 0, br = 0, q = 0, fp = 0, sta = 0;
    size_t reserved = 0, scouts = 0;
    size_t run[STACK_TECHS] = { 0 }, wait[STACK_TECHS] = { 0 };
    for (size_t i = 0; i < s->nt; i++) {
        Task *t = &tk[i]; int on = running_task(t), att = on && !strcmp(t->ph, "attract");
        if (t->kind == K_SCOUT) { scouts += on; continue; }
        if (t->kind == K_MOVIE) { mt++; md += t->done && !t->cut; mr += on && !att; ar += att; ms += t->stalled; }
        else if (t->kind == K_BOOT) { bt++; bd += t->done; br += on; }
        else {
            const int k = t->kind == K_RANDOM ? 0 : t->kind == K_SPLICE ? 1 : t->kind == K_IDLE ? 3 : 2;
            run[k] += on; wait[k] += !t->pid && !t->done && !t->target_only;
            reserved += t->target_only && !t->pid && !t->done;
            if (!on) continue;
            if (k == 2) { fp += t->paused; q += t->queued; sta += !strcmp(t->ph, "static"); }
        }
    }
    enum { WAIT = 0, RUN = 1, DONE = 2 };
    static const uint32_t col[3] = { 0xff808088u, 0xffffffffu, 0xff80e090u };
    char l[200];
    snprintf(l, sizeof l, "TAS        %zu/%zu done, %zu running, %zu stagnation", md, mt, mr, ms);
    dp_canvas_text(c, 2, y, l, 1, col[mr ? RUN : md == mt && mt ? DONE : WAIT]);
    snprintf(l, sizeof l, "attract    boot %s, %zu after a movie", br ? "running" : bd == bt ? "done" : "waiting", ar);
    dp_canvas_text(c, 2, y + 10, l, 1, col[br || ar ? RUN : bd == bt ? DONE : WAIT]);
    static const char *const name[2] = { "random ", "splices" };
    for (int k = 0; k < 2; k++) {
        snprintf(l, sizeof l, "%s    %zu running, %llu done, %zu queued", name[k], run[k], s->played[k], wait[k]);
        dp_canvas_text(c, 2, y + 20 + 10 * k, l, 1, col[run[k] ? RUN : WAIT]);
    }
    snprintf(l, sizeof l, "forks      %zu running, %zu paused (disk), %llu done, %zu queued", run[2] - fp, fp, s->played[2], wait[2]);
    dp_canvas_text(c, 2, y + 40, l, 1, col[run[2] ? RUN : WAIT]);
    snprintf(l, sizeof l, "states     %zu queued in the running forks, %zu closing", q, sta);
    dp_canvas_text(c, 2, y + 50, l, 1, col[run[2] ? RUN : WAIT]);
    snprintf(l, sizeof l, "idle       %zu running, %llu done, %zu queued | %zu target reserve | scout %zu",
             run[3], s->played[3], wait[3], reserved, scouts);
    dp_canvas_text(c, 2, y + 60, l, 1, col[run[3] || scouts ? RUN : WAIT]);
}

static volatile sig_atomic_t g_stop;
static int g_time_hit;   // the --time limit ended the campaign: it did not reach its end
static void on_int(int s) { (void)s; g_stop = 1; }

static uint64_t meminfo(const char *key) {   // key: MemAvailable:, MemTotal:, SwapTotal: or SwapFree:
    DpSysMem m; dp_sysmem(&m);
    return !strcmp(key, "MemAvailable:") ? m.avail : !strcmp(key, "MemTotal:") ? m.total : !strcmp(key, "SwapTotal:") ? m.swap_total : m.swap_free;
}
static double io_pressure(void) {   // share of the last 10 s with every task stalled on IO (%), 0 where the kernel does not report it
    FILE *f = fopen("/proc/pressure/io", "r"); char l[256]; double v = 0;
    while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "full avg10=", 11)) v = strtod(l + 11, NULL);
    if (f) fclose(f);
    return v;
}
static uint64_t swap_used(void) { return meminfo("SwapTotal:") - meminfo("SwapFree:"); }
static uint64_t free_bytes(const char *p) { struct statvfs s; return statvfs(p, &s) ? 0 : (uint64_t)s.f_bavail * s.f_frsize; }
static uint64_t proc_spool(pid_t pid) {   // bytes of the child's unlinked spool files (queue + deferred states)
    char d[64]; snprintf(d, sizeof d, "/proc/%d/fd", (int)pid);
    DIR *dir = opendir(d); if (!dir) return 0;
    uint64_t sum = 0; struct dirent *e;
    while ((e = readdir(dir))) {
        char lp[96], tg[600]; snprintf(lp, sizeof lp, "%s/%s", d, e->d_name);
        ssize_t n = readlink(lp, tg, sizeof tg - 1); if (n <= 0) continue; tg[n] = 0;
        if (!strstr(tg, "deepeel-spool-") && !strstr(tg, "deepeel-deferred-")) continue;
        struct stat st; if (stat(lp, &st) == 0) sum += (uint64_t)st.st_size;
    }
    closedir(dir); return sum;
}
static size_t proc_rss(pid_t pid) {
    char p[64]; snprintf(p, sizeof p, "/proc/%d/statm", (int)pid);
    FILE *f = fopen(p, "r"); unsigned long a = 0, b = 0;
    if (f) { if (fscanf(f, "%lu %lu", &a, &b) != 2) b = 0; fclose(f); }
    return (size_t)b * (size_t)sysconf(_SC_PAGESIZE);
}
#ifdef _WIN32
static double dp_cpu_seconds(pid_t pid) { return dp_proc_cpu_seconds(pid); }
#else
static double dp_cpu_seconds(pid_t pid) {   // CPU time a child process has used so far
    clockid_t id; struct timespec used;
    return !clock_getcpuclockid(pid, &id) && !clock_gettime(id, &used) ? (double)used.tv_sec + (double)used.tv_nsec * 1e-9 : 0;
}
#endif
typedef struct {
    unsigned long long idle, total;
    double ours;
} CpuSample;

static long cpu_capacity(CpuSample *last, const Stack *s, double reaped_cpu,
                         long ncpu, long cores, long threads, pid_t inference) {
    CpuSample now = { .ours = reaped_cpu };
    long max_workers = cores / threads > 0 ? cores / threads : 1;
    if (!dp_core_read_cpu(&now.idle, &now.total)) return max_workers;
    for (size_t i = 0; i < s->nt; i++) {
        const Task *t = &s->tk[i];
        now.ours += running_task(t) ? dp_cpu_seconds(t->pid) : 0;
    }
    if (inference > 0) now.ours += dp_cpu_seconds(inference);
    // Nothing measured yet: half.  What is launched keeps running, so the count only climbs on measured free cores.
    long want = last->total ? max_workers : (max_workers + 1) / 2;
    if (last->total && now.total > last->total && now.idle >= last->idle) {
        double elapsed = (double)(now.total - last->total) / sysconf(_SC_CLK_TCK);
        double idle = (double)(now.idle - last->idle) / (now.total - last->total);
        double own = now.ours > last->ours ? (now.ours - last->ours) * ncpu / elapsed : 0;
        double free_cores = idle * ncpu + own - CAMP_SPARE_CPUS;
        if (free_cores < cores) want = (long)(free_cores / threads + 0.5);
    }
    *last = now;
    return want > 0 ? want : 1;
}

static double child_cpu(const struct rusage *r) {
    return (double)(r->ru_utime.tv_sec + r->ru_stime.tv_sec) +
           (double)(r->ru_utime.tv_usec + r->ru_stime.tv_usec) * 1e-6;
}

static void copy_file(const char *from, const char *to) {
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL; char buf[1 << 16]; size_t n;
    while (b && (n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
    if (a) fclose(a);
    if (b) fclose(b);
}
// A child only takes what nothing else wants: lowest nice and, on Linux, the idle CPU and disk classes (threads inherit them)
static void background_priority(void) {
#ifndef _WIN32
    setpriority(PRIO_PROCESS, 0, CAMP_NICE);
#ifdef __linux__
    struct sched_param sp = { 0 };
    if (CAMP_IDLE_CPU) sched_setscheduler(0, 5 /* SCHED_IDLE */, &sp);
    if (CAMP_IDLE_IO) syscall(SYS_ioprio_set, 1 /* this process */, 0, 3 << 13 /* idle class */);
#endif
#endif
}
static int g_spawn_fg;   // 1: the next child keeps normal priority (the hands-on player must never be starved)
// What the supervisor says goes to the common rolling log of the live window (F8: the whole history).
#define LOG_LINES 10
__attribute__((format(printf, 1, 2))) static void log_line(const char *fmt, ...) {
    char line[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
    dp_log_add(line);
}

__attribute__((format(printf, 1, 2))) static void note(const char *fmt, ...) {
    char s[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
    fprintf(stderr, "deepeel auto: %s", s);
    // the periodic inference reports would push everything else out of the window
    if (strncmp(s, "unresolved ", 11) && !strstr(s, "static inference")) log_line("%s", s);
}

static const char *kind_word(int kind) {
    return kind == K_BOOT ? "attract" : kind == K_MOVIE ? "movie" : kind == K_RANDOM ? "random" : kind == K_FORK ? "forks"
         : kind == K_SPLICE ? "splice" : kind == K_IDLE ? "idle" : "scout";
}

static void draw_log(DpCanvas *c, int x, int y, int width) {
    const int cw = dp_canvas_text_w("M", 1);
    const int fit = cw > 0 ? width / cw : 0;
    const unsigned n = dp_log_count(), first = n > LOG_LINES ? n - LOG_LINES : 0;
    for (unsigned i = first; i < n; i++) {
        char l[DP_LOG_LINE_MAX];
        if (!dp_log_get(i, l, sizeof l)) break;
        if (fit >= 0 && fit < (int)sizeof l) l[fit] = 0;
        dp_canvas_text(c, x, y + (int)(i - first) * 10, l, 1, 0xffa8b0a8u);
    }
}

static int contains_ci(const char *s, const char *needle) {
    const size_t n = strlen(needle);
    for (; *s; s++) {
        size_t i = 0;
        while (i < n && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}
static int tail_useful(const char *s) {
    if (!strncmp(s, "deepeel:", 8)) return 1;
    static const char *const keys[] = { "fail", "error", "cannot", "could not", "invalid", "incomplete",
        "interrupted", "stagnation", "killed", "refused", "unable", "missing", "not found", "warning",
        "assert", "crash", "out of memory", "snapshot" };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if (contains_ci(s, keys[i])) return 1;
    return 0;
}

// Child output is written to per-child log files: follow them so build, scout and
// error lines reach the common log panel without changing the child's streams.
enum { LOG_TAILS = 256, LOG_TAIL_LINE = 1024 };
typedef struct { char path[1200], tag[24]; unsigned long long offset, used; int all, active; } LogTail;
static LogTail g_tails[LOG_TAILS];
static unsigned long long g_tail_tick;

static void tail_clear(void) { memset(g_tails, 0, sizeof g_tails); g_tail_tick = 0; }

static void tail_reset(const char *path, const char *tag, int all) {
    if (!path || !*path) return;
    LogTail *slot = NULL;
    unsigned oldest = 0;
    for (unsigned i = 0; i < LOG_TAILS; i++) {
        if (g_tails[i].active && !strcmp(g_tails[i].path, path)) { slot = &g_tails[i]; break; }
        if (!g_tails[i].active) { slot = &g_tails[i]; break; }
        if (g_tails[i].used < g_tails[oldest].used) oldest = i;
    }
    if (!slot) slot = &g_tails[oldest];
    memset(slot, 0, sizeof *slot);
    snprintf(slot->path, sizeof slot->path, "%s", path);
    snprintf(slot->tag, sizeof slot->tag, "%s", tag ? tag : "child");
    slot->all = all;
    slot->active = 1;
    slot->used = ++g_tail_tick;
}

static void tail_poll(void) {
    static time_t at; static long ns;
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    if ((now.tv_sec - at) * 1000000000L + now.tv_nsec - ns < 500000000L) return;
    at = now.tv_sec; ns = now.tv_nsec;
    for (unsigned i = 0; i < LOG_TAILS; i++) {
        LogTail *t = &g_tails[i];
        if (!t->active) continue;
        struct stat st;
        if (stat(t->path, &st) || (unsigned long long)st.st_size == t->offset) continue;   // nothing new: not opened
        FILE *f = fopen(t->path, "rb");
        if (!f) continue;
        if (!fseek(f, 0, SEEK_END)) {
            long size = ftell(f);
            if (size < 0 || (unsigned long long)size < t->offset) t->offset = 0;
        }
        char buf[LOG_TAIL_LINE];
        unsigned long long pos = t->offset;
        for (;;) {
            if (fseek(f, (long)pos, SEEK_SET)) break;
            if (!fgets(buf, sizeof buf, f)) break;
            size_t len = strlen(buf);
            int complete = len > 0 && buf[len - 1] == '\n';
            if (!complete && len == sizeof buf - 1) {   // long line: drain the rest
                int ch;
                while ((ch = fgetc(f)) != EOF && ch != '\n') {}
                complete = 1;
            }
            if (!complete) break;   // partial last line: wait for the next write
            long after = ftell(f);
            if (after < 0) break;
            buf[strcspn(buf, "\r\n")] = 0;
            if (buf[0] && (t->all || tail_useful(buf))) log_line("[%s] %s", t->tag, buf);
            pos = (unsigned long long)after;
            t->offset = pos;
        }
        t->used = ++g_tail_tick;
        fclose(f);
    }
}

static pid_t spawn(const char *exe, char **av, const char *log) {
    if (getenv("DEEPEEL_AUTO_ECHO")) { fprintf(stderr, "deepeel auto: spawn"); for (char **a = av; *a; a++) fprintf(stderr, " [%s]", *a); fputc('\n', stderr); }
#ifdef _WIN32
    (void)exe; return dp_spawn(av, NULL, NULL, log, NULL, !g_spawn_fg);
#else
    pid_t pid = vfork();   // no copy of the supervisor's memory (the union is large): the child only prepares its descriptors and execs
    if (pid == 0) {
        int fd = open(log, 1 | 64 | 512, 0666);   // O_WRONLY|O_CREAT|O_TRUNC
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
        setpgid(0, 0);
        if (!g_spawn_fg) background_priority();   // the rest of the machine comes first
        execv(exe, av);
        _exit(127);
    }
    return pid;
#endif
}
static void mkdirs(const char *path) {
    char t[1100]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(t, 0777); *p = '/'; }
    mkdir(t, 0777);
}
static const char *bulk_base(const char *local, const char *overflow) {   // where the next heavy data goes
    uint64_t lf = free_bytes(local);
    const char *cap = getenv("DEEPEEL_LOCAL_FREE_CAP_GB");   // test control: pretend the local disk has at most N GiB free
    if (cap && *cap && ((uint64_t)strtoull(cap, NULL, 10) << 30) < lf) lf = (uint64_t)strtoull(cap, NULL, 10) << 30;
    if (lf >= LOCAL_MIN_FREE || !overflow) return local;
    return free_bytes(overflow) > lf ? overflow : local;
}

static int cmp_movie(const void *a, const void *b) {
    const Movie *x = a, *y = b;
    return x->frames < y->frames ? 1 : x->frames > y->frames ? -1 : strcmp(x->path, y->path);
}
static uint8_t *read_rom(const char *path, size_t *n) {   // a Game Boy ROM file, NULL if it is not of a plausible size
    FILE *f = fopen(path, "rb"); struct stat sb; uint8_t *d = NULL;
    if (f && !fstat(fileno(f), &sb) && S_ISREG(sb.st_mode) && sb.st_size >= 0x8000 && sb.st_size <= (16 << 20)) {
        d = malloc((size_t)sb.st_size);
        if (d && fread(d, 1, (size_t)sb.st_size, f) != (size_t)sb.st_size) { free(d); d = NULL; }
        if (d) *n = (size_t)sb.st_size;
    }
    if (f) fclose(f);
    return d;
}
// The whole DOS program: read_rom above refuses the small ones a DOS program can be.
static uint8_t *read_dos(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); struct stat sb; uint8_t *d = NULL;
    if (f && !fstat(fileno(f), &sb) && S_ISREG(sb.st_mode) && sb.st_size > 0 && sb.st_size <= (32 << 20)) {
        d = malloc((size_t)sb.st_size);
        if (d && fread(d, 1, (size_t)sb.st_size, f) != (size_t)sb.st_size) { free(d); d = NULL; }
        if (d) *n = (size_t)sb.st_size;
    }
    if (f) fclose(f);
    return d;
}
// How the campaign reaches each platform: its explore command, TASVideos systems and ROM extensions come from the one
// platform registry (src/profiles); everything else (kernel options, coverage file, snapshots, live frames) is common.
typedef DpPlatInfo Plat;
static const Plat *plat;   // the campaign's platform
#define PLAT_CLI(av, n) for (int c_ = 0; c_ < 3 && plat->cli[c_]; c_++) av[n++] = (char *)plat->cli[c_]
static int rom_ext(const char *name) {
    const char *ext = strrchr(name, '.'); char key[12];
    if (!ext || strlen(ext) > 8) return 0;
    snprintf(key, sizeof key, " %s ", ext); for (char *p = key; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    return strstr(plat->exts, key) != NULL;
}
// the ROM of that SHA1 among the files beside ours: another version of the game, on which its movies replay
static int find_sibling(const char *rom, const char *sha1, char *out, size_t cap) {
    char *real = realpath(rom, NULL); if (!real) return 0;
    char *sl = strrchr(real, '/'); if (sl) *sl = 0;
    DIR *d = opendir(real); struct dirent *de; int found = 0;
    while (d && !found && (de = readdir(d))) {
        if (!rom_ext(de->d_name)) continue;
        char p[1100]; if ((size_t)snprintf(p, sizeof p, "%s/%s", real, de->d_name) >= sizeof p) continue;
        size_t n; uint8_t *b = read_rom(p, &n); if (!b) continue;
        uint8_t h[20]; char hex[41]; dp_sha1(b, n, h); free(b);
        for (int i = 0; i < 20; i++) sprintf(hex + 2 * i, "%02x", h[i]);
        if (!strcasecmp(hex, sha1)) { snprintf(out, cap, "%s", p); found = 1; }
    }
    if (d) closedir(d);
    free(real);
    return found;
}
static int movie_ext(const char *ext) {   // the recording formats the platform loaders read
    static const char *const e[] = { ".bk2", ".vbm", ".vmv", ".gbm", ".gmv", ".fm2", ".mmv", ".mc2", ".fmv", ".smv", ".lsmv", ".gm2" };
    for (size_t i = 0; i < sizeof e / sizeof *e; i++) if (!strcasecmp(ext, e[i])) return 1;
    return 0;
}
// the movies of the ROM, from the TASVideos-backed database (sync on demand, fetch the files): the `tasdb find
// ROM --fetch` listing gives "game N" and one "  <id>M|S ... N frames" line per publication/submission; the files
// live in <db>/movies/<game>/<id>/
static const char *g_child_args[32]; static int g_nchild_args;
void dp_auto_add_child_arg(const char *arg) { if (g_nchild_args < 32) g_child_args[g_nchild_args++] = arg; }
int dp_auto_child_option(const char *opt) {   // the kernel options every platform's campaign accepts and hands to its children (one option set for all)
    static const char *const flag[] = { "--unbounded", "--no-pointer-scan", NULL };
    static const char *const val[] = { "--entry", "--load", "--bios", "--bios-hle", "--hle-boot", "--card", "--fork-cap", "--cpi", "--ntsc", "--snap-window", "--snap-radius", NULL };
    if (!strncmp(opt, "--bios-hle=", 11)) return 1;
    for (int i = 0; flag[i]; i++) if (!strcmp(opt, flag[i])) return 1;
    for (int i = 0; val[i]; i++) if (!strcmp(opt, val[i])) return 2;
    return 0;
}
static const char *g_forced_movie;
void dp_auto_force_movie(const char *path) { g_forced_movie = path; }
static unsigned g_time_limit, g_plateau;   // seconds, 0: none
void dp_auto_set_limits(unsigned seconds, unsigned plateau_seconds) { g_time_limit = seconds; g_plateau = plateau_seconds; }
static int g_scout;
void dp_auto_set_scout(int enabled) { g_scout = enabled; }
static int movie_frames(const char *path, unsigned *frames, uint64_t *input, char *error, size_t error_n) {
    uint64_t hash = 0xcbf29ce484222325ull;
    DpMovie movie;
    if (!dp_movie_load(plat->id, path, &movie, error, error_n)) return 0;
    *frames = movie.timeline_frames ? movie.timeline_frames : movie.frames;
    if (input) for (uint32_t f = 0; f < movie.frames; f++) hash = (hash ^ movie.masks[f]) * 0x100000001b3ull;
    dp_movie_free(&movie);
    if (input) *input = hash;
    return 1;
}

static size_t fetch_movies(const char *exe, const char *rom, Movie **out, const char *const *ids, size_t nids) {
    size_t n = 0, cap = 0; *out = NULL;
    if (!nids && !g_forced_movie && getenv("DEEPEEL_NO_TAS")) return 0;
    if (g_forced_movie) {
        char terr[160];
        unsigned frames;
        if (!movie_frames(g_forced_movie, &frames, NULL, terr, sizeof terr)) { note("--movie-file %s: %s\n", g_forced_movie, terr); return 0; }
        char emu[sizeof ((Movie *)0)->emu];
        dp_tasshot_emu(rom, frames, g_forced_movie, emu, sizeof emu);
        if (!*emu) {
            note("TASVideos could not resolve %s (%u frames)\n", g_forced_movie, frames);
            return 0;
        }
        struct stat sb; if (stat(g_forced_movie, &sb)) memset(&sb, 0, sizeof sb);
        *out = calloc(1, sizeof **out);
        snprintf((*out)[0].path, sizeof (*out)[0].path, "%s", g_forced_movie);
        (*out)[0].frames = frames; (*out)[0].size = (unsigned long)sb.st_size;
        snprintf((*out)[0].emu, sizeof (*out)[0].emu, "%s", emu);
        return 1;
    }
    if (!plat->systems) return 0;
    char db[1100]; snprintf(db, sizeof db, "%s", exe); { char *sl = strrchr(db, '/'); if (sl) *sl = 0; }
    { size_t l = strlen(db); snprintf(db + l, sizeof db - l, "/tasdb"); }
    if (getenv("DEEPEEL_TASDB")) snprintf(db, sizeof db, "%s", getenv("DEEPEEL_TASDB"));   // the same root as the tasdb module
    for (int attempt = 0; attempt < 2 && !n; attempt++) {
        if (attempt) {
            char c[2400], qe[2300]; snprintf(c, sizeof c, "%s tasdb sync --systems %s >&2", dp_shquote(exe, qe, sizeof qe), plat->systems);
            if (dp_system(c)) break;
        }
        // the listing is parsed only once the command is over: its lines come out before their downloads are written
        char c[7000], qe[2300], qr[4400]; snprintf(c, sizeof c, "%s tasdb find %s --fetch 2>&1", dp_shquote(exe, qe, sizeof qe), dp_shquote(rom, qr, sizeof qr));
        FILE *p = tmpfile(), *in = dp_popen(c, "r"); char cp[4096]; size_t got;
        while (p && in && (got = fread(cp, 1, sizeof cp, in)) > 0) fwrite(cp, 1, got, p);
        if (in) pclose(in);
        if (p) rewind(p);
        char *line = NULL; size_t lc = 0; unsigned game = 0, ver = 0;   // ver: the ROM's own version in the listed game; a movie replays on its own ROM only
        char own[41] = "";   // the identity the database knows our ROM under
        struct { unsigned id; char sha1[44], path[1100]; int looked; } vs[64]; size_t nvs = 0;
        while (p && getline(&line, &lc, p) > 0) {
            sscanf(line, "ROM md5 %*32s sha1 %40s", own);
            unsigned g; if (sscanf(line, "game %u", &g) == 1) { if (g != game) { ver = 0; nvs = 0; } game = g; }   // one block per game the ROM belongs to
            { unsigned v; const char *sh = strstr(line, ", sha1 ");
              if (sh && sscanf(line, " version %u:", &v) == 1 && nvs < 64) { vs[nvs].id = v; vs[nvs].looked = 0; vs[nvs].path[0] = 0; snprintf(vs[nvs].sha1, sizeof vs[nvs].sha1, "%.40s", sh + 7); vs[nvs].sha1[strcspn(vs[nvs].sha1, "\n")] = 0;
                  if (own[0] && !strcasecmp(vs[nvs].sha1, own)) ver = v;
                  nvs++; } }
            char id[32]; unsigned frames = 0;
            char *fr = strstr(line, " frames");
            if (!game || !fr || sscanf(line, " %31s", id) != 1 || !strchr("MS", id[strlen(id) - 1]) || id[0] < '0' || id[0] > '9') continue;
            if (nids) {
                size_t k = 0;
                while (k < nids && strcmp(ids[k], id)) k++;
                if (k == nids) continue;
            }
            char *q = fr; while (q > line && q[-1] >= '0' && q[-1] <= '9') q--;
            frames = (unsigned)strtoul(q, NULL, 10);
            const char *mrom = rom, *sibling = "";
            if (ver) { char tag[24]; snprintf(tag, sizeof tag, "[v%u]", ver); if (!strstr(line, tag)) {   // recorded on another version
                char *tg = strstr(line, "[v"); unsigned other = tg ? (unsigned)strtoul(tg + 2, NULL, 10) : 0;
                size_t k = 0; while (k < nvs && vs[k].id != other) k++;
                if (k < nvs && !vs[k].looked) { vs[k].looked = 1; if (vs[k].sha1[0]) find_sibling(rom, vs[k].sha1, vs[k].path, sizeof vs[k].path); }
                if (k == nvs || !vs[k].path[0]) {
                    note("%s skipped: recorded on another version of the game; put the ROM of SHA1 %s beside ours to replay it there\n", id, k < nvs ? vs[k].sha1 : "?"); continue;
                }
                mrom = sibling = vs[k].path;
            } }
            char dir[1300]; snprintf(dir, sizeof dir, "%s/movies/%u/%s", db, game, id);
            DIR *d = opendir(dir); if (!d) continue;
            struct dirent *de; char best[1100] = ""; off_t bsz = 0;
            while ((de = readdir(d))) {
                if (de->d_name[0] == '.') continue;
                char f[1500]; snprintf(f, sizeof f, "%s/%s", dir, de->d_name); struct stat sb;
                if (stat(f, &sb) || !S_ISREG(sb.st_mode)) continue;
                const char *ext = strrchr(de->d_name, '.');
                if (ext && movie_ext(ext) && sb.st_size > bsz) { snprintf(best, sizeof best, "%.1099s", f); bsz = sb.st_size; }
            }
            closedir(d);
            if (!best[0]) continue;
            uint64_t input = 0;
            unsigned decoded;
            char decode_error[160];
            movie_frames(best, &decoded, &input, decode_error, sizeof decode_error);
            int dup = 0; for (size_t i = 0; i < n; i++) if ((*out)[i].frames == frames && ((*out)[i].size == (unsigned long)bsz || (input && (*out)[i].input == input))) dup = 1;   // the same movie as publication and submission
            if (dup) continue;
            if (n == cap) { cap = cap ? cap * 2 : 16; *out = realloc(*out, cap * sizeof **out); }
            snprintf((*out)[n].path, sizeof (*out)[n].path, "%s", best); snprintf((*out)[n].rom, sizeof (*out)[n].rom, "%s", sibling); (*out)[n].frames = frames; (*out)[n].size = (unsigned long)bsz; (*out)[n].input = input;
            snprintf((*out)[n].emu, sizeof (*out)[n].emu, "unresolved");
            { char q2[7000]; snprintf(q2, sizeof q2, "%s tasdb emu %s %u --id %s 2>" DP_DEVNULL, dp_shquote(exe, qe, sizeof qe), dp_shquote(mrom, qr, sizeof qr), frames, id);
              FILE *e = dp_popen(q2, "r"); char el[256];
              while (e && fgets(el, sizeof el, e)) if (!strncmp(el, "emulator=", 9)) { char *k = strstr(el, " kind="); if (k) *k = 0; el[strcspn(el, "\n")] = 0; snprintf((*out)[n].emu, sizeof (*out)[n].emu, "%.47s", el + 9); break; }
              if (e) { while (fgets(el, sizeof el, e)) {} pclose(e); } }
            if (!strcmp((*out)[n].emu, "unresolved")) { note("%s skipped: the TASVideos API does not name its emulator\n", best); continue; }
            if (!getenv("DEEPEEL_VBA") && plat->skip_emulator && !strncmp((*out)[n].emu, plat->skip_emulator, strlen(plat->skip_emulator))) { note("%s skipped: %s movies are disabled for now (desync)\n", best, (*out)[n].emu); continue; }
            n++;
        }
        free(line); if (p) fclose(p);
    }
    /* Movies the container hash cannot see (a repacked MVS set): the requested
     * ids resolve through the shared database path, the API stays the source. */
    for (size_t k = 0; nids && k < nids; ++k) {
        char component[80];
        snprintf(component, sizeof component, "/%s/", ids[k]);
        size_t listed = 0;
        while (listed < n && !strstr((*out)[listed].path, component)) listed++;
        if (listed < n) continue;
        char path[1100], merr[256];
        long game = 0;
        if (dp_tasdb_movie(ids[k], path, sizeof path, &game, merr, sizeof merr)) {
            note("%s skipped: %s\n", ids[k], merr);
            continue;
        }
        char terr[160];
        unsigned frames;
        uint64_t input;
        if (!movie_frames(path, &frames, &input, terr, sizeof terr)) {
            note("%s: %s\n", path, terr);
            continue;
        }
        struct stat sb;
        if (stat(path, &sb)) memset(&sb, 0, sizeof sb);
        int dup = 0;
        for (size_t i = 0; i < n; i++) if ((*out)[i].frames == frames && ((*out)[i].size == (unsigned long)sb.st_size || (input && (*out)[i].input == input))) dup = 1;
        if (dup) continue;
        if (n == cap) { cap = cap ? cap * 2 : 16; *out = realloc(*out, cap * sizeof **out); }
        Movie *mv = *out + n;
        snprintf(mv->path, sizeof mv->path, "%s", path);
        mv->frames = frames; mv->size = (unsigned long)sb.st_size; mv->input = input; mv->rom[0] = 0;
        snprintf(mv->emu, sizeof mv->emu, "unresolved");
        char c2[7000], qe[2300], qr[4400];
        snprintf(c2, sizeof c2, "%s tasdb emu %s %u --id %s 2>" DP_DEVNULL, dp_shquote(exe, qe, sizeof qe), dp_shquote(rom, qr, sizeof qr), frames, ids[k]);
        FILE *e = dp_popen(c2, "r"); char el[256];
        while (e && fgets(el, sizeof el, e)) if (!strncmp(el, "emulator=", 9)) { char *kk = strstr(el, " kind="); if (kk) *kk = 0; el[strcspn(el, "\n")] = 0; snprintf(mv->emu, sizeof mv->emu, "%.47s", el + 9); break; }
        if (e) { while (fgets(el, sizeof el, e)) {} pclose(e); }
        if (!strcmp(mv->emu, "unresolved")) { note("%s skipped: the TASVideos API does not name its emulator\n", path); continue; }
        n++;
        note("%s resolved by id: %u frames, emulator %s\n", ids[k], frames, mv->emu);
    }
    if (n) qsort(*out, n, sizeof **out, cmp_movie);
    return n;
}

typedef struct { uint8_t *u; size_t n; uint8_t *inf, *prov, *xpo, *jt, *mode, *one, *fill, *win; uint32_t *hit, *dhit; uint64_t revision;
    // where the observed bytes came from, and how many of the new ones ran (code) or were only read (data)
    uint64_t from_load, from_tasks, from_player, from_reports, from_infer, code_new, data_new;
    int guessed;   // n is the file's size: a machine may index less (NES PRG, a copier header); revisable while the union is blank
} Union;   // observed flags, the two suspect classes, what other ROM versions showed (DP_XPOSE_*)
// The recompiler's profile (Saturn: the SH-2 opcodes executed, .sh2; GBA: the instructions met in RAM, .ram) is merged across every child, every
// restart (coverage.<ext> is read back) and every recompiled run (found/*.<ext>): what one run has seen is compiled in the next native build.
static DpProfileSet *g_prof;
static void prof_merge(const char *dir, const char *stem) {   // <dir>/<stem>.<ext>
    char p[1400];
    if (plat->profile_opt && snprintf(p, sizeof p, "%s/%s.%s", dir, stem, plat->profile_ext) < (int)sizeof p) dp_profile_merge(g_prof, p);
}
static void prof_merge_found(const char *outdir) {
    char p[1300]; snprintf(p, sizeof p, "%s/found", outdir);
    if (plat->profile_opt) dp_profile_merge_dir(g_prof, p, plat->profile_ext);
}
static void prof_save(const char *outdir) {
    char p[1300];
    if (plat->profile_opt && snprintf(p, sizeof p, "%s/coverage.%s", outdir, plat->profile_ext) < (int)sizeof p) dp_profile_save(g_prof, p, plat->id, plat->profile_ext);
}
// Folds `l` flag bytes `src` into the union at offset `o`; returns the bytes that get their first evidence other than forced execution.
// Sixty-four bytes at a time: a block with nothing new is skipped.
static inline int or_flag(Union *un, uint8_t *u, uint8_t src) {
    const int fresh = (src & ~DP_CORE_FORCED) && !(*u & ~DP_CORE_FORCED);
    if (fresh) { if (src & DP_CORE_NATURAL) un->code_new++; else un->data_new++; }
    if (src & ~*u) {   // relaxed stores: map_render_main reads the union while it moves, for display only
        __atomic_store_n(u, (uint8_t)(*u | src), __ATOMIC_RELAXED); __atomic_store_n(&un->revision, un->revision + 1, __ATOMIC_RELAXED);
    }
    return fresh;
}
static size_t or_flags(Union *un, size_t o, const uint8_t *src, size_t l) {
    size_t added = 0, i = 0; uint8_t *u = un->u + o;
    for (; i + 64 <= l; i += 64) {   // most blocks bring nothing: one vector test for each
        uint64_t bw[8], uw[8], any = 0; memcpy(bw, src + i, 64); memcpy(uw, u + i, 64);
        for (int k = 0; k < 8; k++) any |= bw[k] & ~uw[k];
        if (!any) continue;
        for (size_t k = i; k < i + 64; k++) added += or_flag(un, u + k, src[k]);
    }
    for (; i < l; i++) added += or_flag(un, u + i, src[i]);
    return added;
}
static unsigned g_merge_rejected;   // coverage files present but refused or cut short (under g_merge_mu)
// The section folds, written without conditional stores so that they vectorise: a finished child's file is the size of
// the ROM several times over, and this is the supervisor's hottest loop.
static void fold_first(uint8_t *restrict d, const uint8_t *restrict s, size_t n) { for (size_t i = 0; i < n; i++) d[i] |= (uint8_t)(s[i] & -(d[i] == 0)); }
static void fold_or(uint8_t *restrict d, const uint8_t *restrict s, size_t n) { for (size_t i = 0; i < n; i++) d[i] |= s[i]; }
static void fold_max(uint32_t *restrict d, const uint32_t *restrict s, size_t n) { for (size_t i = 0; i < n; i++) d[i] = s[i] > d[i] ? s[i] : d[i]; }
static int union_is_blank(const Union *un) {
    for (size_t i = 0; i < un->n; i++) if (un->u[i]) return 0;
    return 1;
}
static size_t merge_flags_unlocked(Union *un, const char *path) {   // header "COV1" + size, one flag byte per ROM index, then optional sections
    FILE *f = dp_zopen(path, "rb"); uint32_t hd[2];
    if (!f) return 0;
    const size_t got = fread(hd, 4, 2, f);
    if (got != 2) { fclose(f); g_merge_rejected += got != 0; return 0; }   // empty: the child wrote nothing yet
    const int live = hd[0] == 0x3156444Cu;   // LDV1 carries the same compact size as COV1
    uint32_t bs = 0, cnt = 0;
    if (un->guessed && (live || hd[0] == 0x31564F43u) && hd[1] && hd[1] != un->n && union_is_blank(un)) {
        // room for both sizes, and the old buffers stay: the map thread reads them without the lock
        const size_t room = hd[1] > un->n ? hd[1] : un->n;
        uint8_t *u = calloc(room, 1), *inf = calloc(room, 1), *prov = calloc(room, 1);
        if (u && inf && prov) {
            if (hd[1] > un->n) { un->xpo = un->jt = un->mode = un->one = un->win = NULL; un->hit = un->dhit = NULL; }   // too short now
            un->u = u; un->inf = inf; un->prov = prov; un->fill = NULL; un->n = hd[1];
        }
        else { free(u); free(inf); free(prov); }
    }
    if ((!live && hd[0] != 0x31564F43u) || !hd[1] || (un->n && hd[1] != un->n)) { fclose(f); g_merge_rejected++; return 0; }
    if (live && (fread(&bs, 4, 1, f) != 1 || fread(&cnt, 4, 1, f) != 1 ||
                 !bs || bs > 65536 || cnt > 1 + (hd[1] - 1) / bs)) { fclose(f); g_merge_rejected++; return 0; }
    if (!un->n) {
        uint8_t *u = calloc(hd[1], 1), *inf = calloc(hd[1], 1), *prov = calloc(hd[1], 1);
        if (!u || !inf || !prov) { free(u); free(inf); free(prov); fclose(f); return 0; }
        un->u = u; un->inf = inf; un->prov = prov;
        un->n = hd[1];
    }
    if (live) {
        size_t added = 0;
        uint8_t blk[65536];
        for (uint32_t k = 0; k < cnt; k++) {
            uint32_t idx; if (fread(&idx, 4, 1, f) != 1 || fread(blk, 1, bs, f) != bs) { g_merge_rejected++; break; }
            size_t o = (size_t)idx * bs; if (o >= un->n) continue;
            added += or_flags(un, o, blk, un->n - o < bs ? un->n - o : bs);
        }
        fclose(f); return added;
    }
    static uint8_t *mbuf; static size_t mcap;   // one scratch buffer for every merge (callers hold g_merge_mu)
    if (mcap < un->n) { free(mbuf); mbuf = malloc(un->n); mcap = mbuf ? un->n : 0; }
    uint8_t *b = mbuf; size_t added = 0;
    if (b && fread(b, 1, un->n, f) == un->n) {
        added = or_flags(un, 0, b, un->n);
        // a finished child's coverage.bin appends its suspects: "INF1" (static inference) and "PRV1" (probable-code walks)
        uint32_t sh[2];
        while (fread(sh, 4, 2, f) == 2 && sh[1] == un->n) {
            uint8_t *dst = sh[0] == 0x31464E49u ? un->inf : sh[0] == 0x31565250u ? un->prov : NULL;
            if (sh[0] == 0x314F5058u) { if (!un->xpo) un->xpo = calloc(un->n, 1); dst = un->xpo; }   // "XPO1": kept across runs
            if (sh[0] == COV_ONE_TEST) { if (!un->one) un->one = calloc(un->n, 1); dst = un->one; }
            if (sh[0] == 0x3154504Au) { if (!un->jt) un->jt = calloc(un->n, 1); dst = un->jt; }   // "JPT1": the pointer tables seen behind computed jumps
            if (sh[0] == 0x31444F4Du) { if (!un->mode) un->mode = calloc(un->n, 1); dst = un->mode; }   // "MOD1": ARM or Thumb, per instruction head
            if (sh[0] == 0x314E4957u) {   // "WIN1": CPU windows, a union
                if (!un->win) un->win = calloc(un->n, 1);
                if (fread(b, 1, un->n, f) != un->n) break;
                if (un->win) fold_or(un->win, b, un->n);
                continue;
            }
            if (dst) { if (fread(b, 1, un->n, f) != un->n) break; fold_first(dst, b, un->n); continue; }
            if (sh[0] == 0x31544948u || sh[0] == 0x31544448u) {   // "HIT1" / "HDT1": execution hits per ROM index, the heat of the map; the maximum of the children wins
                uint32_t **heat = sh[0] == 0x31544948u ? &un->hit : &un->dhit;
                if (!*heat) *heat = calloc(un->n, sizeof **heat);
                if (!*heat) break;
                size_t at = 0;
                for (uint32_t hb[4096]; at < un->n; ) {
                    const size_t part = un->n - at < 4096 ? un->n - at : 4096;
                    if (fread(hb, sizeof *hb, part, f) != part) break;
                    fold_max(*heat + at, hb, part); at += part;
                }
                if (at < un->n) break;
                continue;
            }
            long skip = sh[0] == 0x31524353u ? 4l * (long)un->n : (long)un->n;   // SCR1, HIT1 are words
            if (fseek(f, skip, SEEK_CUR)) break;
        }
    } else g_merge_rejected++;
    fclose(f);
    return added;
}
static pthread_mutex_t g_merge_mu = PTHREAD_MUTEX_INITIALIZER;   // one merge at a time: the supervisor and the live merge thread both fold flags into the unions
static size_t merge_flags(Union *un, const char *path) {
    pthread_mutex_lock(&g_merge_mu); size_t r = merge_flags_unlocked(un, path); pthread_mutex_unlock(&g_merge_mu); return r;
}
// A generated binary reports what it had to interpret (m0boy's m0_partial_cov.h).  The lines are in each platform's
// recompiler format; beside each, "# rom OFFSET" gives the instruction's place in the ROM, the same index as the
// union's on every platform; "# rom OFFSET+BYTES" a whole block of them.  Those instructions ran: they join it as natural code.  Returns the bytes that were new.
static size_t eat_partial_file(Union *un, const char *path) {
    FILE *f = fopen(path, "r"); if (!f) return 0;
    char line[512]; size_t added = 0;
    size_t head = SIZE_MAX;
    unsigned size = 1, mode = 0;   // the ARM maps name both on the line before: "OFFSET SIZE natural arm|thumb"
    while (fgets(line, sizeof line, f)) {
        size_t i, n; char set[8];
        if (line[0] != '#') {
            if (dp_cov_line_is_ram(line)) continue;
            size = 1; mode = 0;
            // Coverage v1 uses bit 5 for instruction starts. The address
            // can be a CPU address or the offset within the 16 KiB bank.
            enum { V1_EXEC_START = 1 | 32 };
            unsigned bank, offset, flags;
            unsigned long long hits;
            head = SIZE_MAX;
            if (sscanf(line, "%x %x %x %llu", &bank, &offset, &flags, &hits) == 4 &&
                (flags & V1_EXEC_START) == V1_EXEC_START && offset <= UINT16_MAX && bank <= UINT32_MAX / 0x4000)
                head = dp_rom_index(bank, (uint16_t)offset);
            if (sscanf(line, "%*x %u natural %7s", &size, set) == 2 && size <= 4) mode = !strcmp(set, "thumb") ? 2 : !strcmp(set, "arm");
            if (!mode) size = 1;
            continue;
        }
        const int got = sscanf(line, "# rom %zx+%zx", &i, &n);
        if (got < 1 || i >= un->n || (got == 1 && size > un->n - i)) continue;
        const unsigned m = got == 1 ? mode : 0;   // a whole block ("+BYTES") has no instruction set of its own
        if (got == 1) n = size;
        if (m && !un->mode) un->mode = calloc(un->n, 1);
        if (m && un->mode && !un->mode[i]) un->mode[i] = (uint8_t)m;
        // Preserve a v1 instruction head across the union and the next profile export.
        if ((m || (got == 1 && i == head)) && !(un->u[i] & DP_CORE_START_NATURAL)) {
            un->from_reports += !(un->u[i] & ~DP_CORE_FORCED);
            un->u[i] |= DP_CORE_START_NATURAL;
            un->revision++;
        }
        head = SIZE_MAX;
        for (; n-- && i < un->n; i++) {
            if (un->u[i] & DP_CORE_NATURAL) continue;
            un->from_reports += !(un->u[i] & ~DP_CORE_FORCED);
            un->u[i] |= DP_CORE_NATURAL; un->revision++; added++;
        }
    }
    fclose(f);
    return added;
}
// Every *.partial.cov of `dir`.
static size_t eat_partial_dir(Union *un, const char *dir) {
    DIR *d = opendir(dir); if (!d) return 0;
    size_t added = 0;
    for (struct dirent *e; (e = readdir(d));) {
        const size_t l = strlen(e->d_name);
        if (l <= 12 || strcmp(e->d_name + l - 12, ".partial.cov") || !strncmp(e->d_name, "code-", 5)) continue;   // code- : rows for the recompiler alone
        char p[1600]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name); added += eat_partial_file(un, p);
    }
    closedir(d);
    return added;
}
// Where binaries of this game leave their reports: beside the ROM, in the campaign directory, and in the build
// directory deepeel hands to m0boy (<outdir>/build and its releases).
static size_t eat_partials(Union *un, const char *rom, const char *outdir, const char *name) {
    char p[1600]; const char *dot = strrchr(rom, '.'), *slash = strrchr(rom, '/');
    snprintf(p, sizeof p, "%.*s.partial.cov", (int)(dot && (!slash || dot > slash) ? dot - rom : (ptrdiff_t)strlen(rom)), rom);
    size_t added = eat_partial_file(un, p) + eat_partial_dir(un, outdir);
    char built[1200]; snprintf(built, sizeof built, "%s/build", outdir);
    added += eat_partial_dir(un, built);
    char old[1200]; snprintf(old, sizeof old, "%s.m0boy", name);   // builds of earlier versions
    added += eat_partial_dir(un, old);
    DIR *d = opendir(built); if (!d) return added;
    for (struct dirent *e; (e = readdir(d));) {
        const size_t l = strlen(e->d_name);
        if (l <= 8 || strcmp(e->d_name + l - 8, "-release")) continue;
        snprintf(p, sizeof p, "%s/%s", built, e->d_name); added += eat_partial_dir(un, p);
    }
    closedir(d);
    return added;
}
static int save_union(const Union *un, const char *path);
static void take_partials(Union *un, const char *rom, const char *outdir, const char *name, const char *cb) {
    const size_t reported = un->n ? eat_partials(un, rom, outdir, name) : 0;
    if (!reported) return;
    note("%zu instructions first seen by generated binaries (*.partial.cov)\n", reported);
    save_union(un, cb);
}
// Each ROM byte counts once.  Observed while running: code (executed by a natural path), else data (read, copied,
// decompressed).  Proven without running: code reached by direct transfers from executed code.  Suspect: forced (only
// executed on a forced or fabricated path), code (probable walk, inferred), data (inferred data, tables), padding
// (filler runs and the gaps against them).  known = observed, proven and other versions; classified adds the suspects.
typedef struct { size_t code, data, proven, xcode, xdata, forced, scode, sdata, pad, known, classified; } CovStats;
static CovStats union_stats(const Union *un) {
    CovStats c = { 0 };
    for (size_t i = 0; i < un->n; i++) {
        uint8_t f = __atomic_load_n(&un->u[i], __ATOMIC_RELAXED), in = un->inf[i];
        if (f & DP_CORE_NATURAL) c.code++;
        else if (f & (DP_CORE_COPIED | DP_CORE_COMPRESSED | DP_CORE_DATA)) c.data++;
        else if (f & DP_CORE_STATIC) c.proven++;
        else if (un->xpo && un->xpo[i] == DP_XPOSE_CODE) c.xcode++;
        else if (un->xpo && un->xpo[i] == DP_XPOSE_DATA) c.xdata++;
        else if (f & DP_CORE_FORCED) c.forced++;
        else if (un->prov[i] || in == DP_MAP_INF_CODE) c.scode++;
        else if (in == DP_MAP_PAD || in == DP_MAP_INF_PAD) c.pad++;
        else if (in) c.sdata++;
    }
    c.known = c.code + c.data + c.proven + c.xcode + c.xdata;
    c.classified = c.known + c.forced + c.scode + c.sdata + c.pad;
    return c;
}
// Bytes with any evidence other than forced execution: what the merges count as gained.
static size_t observed_bytes(const Union *un) {
    size_t n = 0;
    for (size_t i = 0; i < un->n; i++) n += (un->u[i] & ~DP_CORE_FORCED) != 0;
    return n;
}
static void union_free(Union *un) {
    free(un->u); free(un->inf); free(un->prov); free(un->xpo); free(un->jt); free(un->mode); free(un->one); free(un->fill); free(un->win); free(un->hit); free(un->dhit);
}
// The bytes the campaign knew when a child was launched: its own coverage is compared with them at its end.
static uint8_t *observed_bitmap(const Union *un) {
    uint8_t *b = un->n ? calloc((un->n + 7) / 8, 1) : NULL;
    for (size_t i = 0; b && i < un->n; i++) if (un->u[i] & ~DP_CORE_FORCED) b[i / 8] |= (uint8_t)(1u << (i % 8));
    return b;
}
// What the child observed itself and the campaign did not know at its launch: its unique gain plus the bytes others
// brought in meanwhile (duplicates).
static size_t local_gain(const Task *t, size_t rom_size, const char *coverage) {
    if (!t->seen) return 0;
    Union own = { .n = rom_size, .u = calloc(rom_size, 1), .inf = calloc(rom_size, 1), .prov = calloc(rom_size, 1) };
    size_t n = 0;
    if (own.u && own.inf && own.prov) {
        merge_flags(&own, coverage);
        merge_flags(&own, t->live);
        for (size_t i = 0; i < rom_size; i++) n += (own.u[i] & ~DP_CORE_FORCED) && !(t->seen[i / 8] >> (i % 8) & 1);
    }
    union_free(&own);
    return n;
}
// Folds a child's published coverage into the union and credits the task, by class.
static size_t credit_task(Union *un, Task *t, const char *path) {
    pthread_mutex_lock(&g_merge_mu);
    const uint64_t code = un->code_new, data = un->data_new;
    const unsigned rejected = g_merge_rejected;
    const size_t added = merge_flags_unlocked(un, path);
    if (g_merge_rejected != rejected) {
        note("coverage lost in part: %s is unreadable or cut short\n", path);
        dp_trace("reject", "\"uid\":%llu,\"file\":\"%s\"", t->uid, path);
    }
    un->from_tasks += added;
    t->gain += added; t->gain_code += un->code_new - code; t->gain_data += un->data_new - data;
    pthread_mutex_unlock(&g_merge_mu);
    return added;
}
static void credit_player(Union *un, const char *path) {
    pthread_mutex_lock(&g_merge_mu);
    un->from_player += merge_flags_unlocked(un, path);
    pthread_mutex_unlock(&g_merge_mu);
}
static void cov_line(const Union *un, char *out, size_t n) {
    CovStats c = union_stats(un); double t = un->n ? 100.0 / (double)un->n : 0.0;
    snprintf(out, n, "observed: code %.1f%% data %.1f%% | proven static code %.1f%% | from other versions: code %.1f%% data %.1f%% | suspect: forced %.1f%% code %.1f%% data %.1f%% padding %.1f%% | known without suspects %.1f%% of %zu bytes",
             c.code * t, c.data * t, c.proven * t, c.xcode * t, c.xdata * t, c.forced * t, c.scode * t, c.sdata * t, c.pad * t, c.known * t, un->n);
}
static int save_union(const Union *un, const char *path) {   // "COV1" flags, then the suspects: "INF1", "PRV1"; atomic.  0: not written
    if (!un->n) return 1;
    char tmp[1300]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = dp_zopen(tmp, "wb"); if (!f) goto failed;
    uint32_t hd[2] = { 0x31564F43u, (uint32_t)un->n }, is[2] = { 0x31464E49u, (uint32_t)un->n }, ps[2] = { 0x31565250u, (uint32_t)un->n };
    int ok = fwrite(hd, 4, 2, f) == 2 && fwrite(un->u, 1, un->n, f) == un->n && fwrite(is, 4, 2, f) == 2 && fwrite(un->inf, 1, un->n, f) == un->n &&
             fwrite(ps, 4, 2, f) == 2 && fwrite(un->prov, 1, un->n, f) == un->n;
    uint32_t xs[2] = { 0x314F5058u, (uint32_t)un->n };   // "XPO1"
    if (un->xpo) ok = ok && fwrite(xs, 4, 2, f) == 2 && fwrite(un->xpo, 1, un->n, f) == un->n;
    uint32_t js[2] = { 0x3154504Au, (uint32_t)un->n };   // "JPT1"
    if (un->jt) ok = ok && fwrite(js, 4, 2, f) == 2 && fwrite(un->jt, 1, un->n, f) == un->n;
    uint32_t ms[2] = { 0x31444F4Du, (uint32_t)un->n };   // "MOD1"
    if (un->mode) ok = ok && fwrite(ms, 4, 2, f) == 2 && fwrite(un->mode, 1, un->n, f) == un->n;
    uint32_t ws[2] = { 0x314E4957u, (uint32_t)un->n };   // "WIN1"
    if (un->win) ok = ok && fwrite(ws, 4, 2, f) == 2 && fwrite(un->win, 1, un->n, f) == un->n;
    uint32_t hs[2] = { 0x31544948u, (uint32_t)un->n };   // "HIT1"
    if (un->hit) ok = ok && fwrite(hs, 4, 2, f) == 2 && fwrite(un->hit, sizeof *un->hit, un->n, f) == un->n;
    uint32_t dh[2] = { 0x31544448u, (uint32_t)un->n };   // "HDT1": the data heat
    if (un->dhit) ok = ok && fwrite(dh, 4, 2, f) == 2 && fwrite(un->dhit, sizeof *un->dhit, un->n, f) == un->n;
    uint32_t os[2] = { COV_ONE_TEST, (uint32_t)un->n };
    if (un->one) ok = ok && fwrite(os, 4, 2, f) == 2 && fwrite(un->one, 1, un->n, f) == un->n;
    if (!fclose(f) && ok && !rename(tmp, path)) return 1;
    unlink(tmp);
failed:
    fprintf(stderr, "deepeel auto: cannot write %s: %s\n", path, strerror(errno));
    return 0;
}
static int seed_state(const Union *un, const char *sdir, int forced) {   // a child resumes from everything observed so far: "new" means new for the whole campaign
    if (!un->n) return 0;
    mkdirs(sdir);
    char cp[1300]; snprintf(cp, sizeof cp, "%s/coverage.bin", sdir);
    FILE *cf = dp_zopen(cp, "wb"); uint32_t hd[2] = { 0x31564F43u, (uint32_t)un->n };
    if (!cf) return 0;
    uint8_t *u = malloc(un->n);
    if (!u) { fclose(cf); return 0; }
    for (size_t i = 0; i < un->n; i++) u[i] = forced ? un->u[i] : un->u[i] & ~DP_CORE_FORCED;   // an observing run must see a forced-only byte as unknown
    int ok = fwrite(hd, 4, 2, cf) == 2 && fwrite(u, 1, un->n, cf) == un->n;
    free(u);
    uint32_t js[2] = { 0x3154504Au, (uint32_t)un->n };   // "JPT1": the final pass proves the tables' neighbours
    if (un->jt) ok = ok && fwrite(js, 4, 2, cf) == 2 && fwrite(un->jt, 1, un->n, cf) == un->n;
    uint32_t ms[2] = { 0x31444F4Du, (uint32_t)un->n };   // "MOD1": the final pass names the instruction set in the code map
    if (un->mode) ok = ok && fwrite(ms, 4, 2, cf) == 2 && fwrite(un->mode, 1, un->n, cf) == un->n;
    uint32_t ws[2] = { 0x314E4957u, (uint32_t)un->n };   // "WIN1": the final pass writes the windows into coverage.cov
    if (un->win) ok = ok && fwrite(ws, 4, 2, cf) == 2 && fwrite(un->win, 1, un->n, cf) == un->n;
    uint32_t os[2] = { COV_ONE_TEST, (uint32_t)un->n };
    if (forced && un->one) ok = ok && fwrite(os, 4, 2, cf) == 2 && fwrite(un->one, 1, un->n, cf) == un->n;
    return fclose(cf) == 0 && ok;
}
// what each other version of the ROM showed, moved onto ours by content (recomputed whole: the sources only grow)
static void transpose(Union *un, const char *rom, const Union *other, const Movie *mv, size_t nm) {
    size_t n; uint8_t *dst = un->n ? read_rom(rom, &n) : NULL; if (!dst) return;
    if (!un->xpo) un->xpo = calloc(un->n, 1);
    if (n > un->n) n = un->n;
    for (size_t m = 0; m < nm && un->xpo; m++) {
        if (!mv[m].rom[0] || !other[m].n) continue;
        size_t sn; uint8_t *src = read_rom(mv[m].rom, &sn);
        if (src) { size_t sl = sn < other[m].n ? sn : other[m].n; if (!strcmp(plat->id, "gb") || !strcmp(plat->id, "gbc")) dp_xpose_gb(src, sl, other[m].u, dst, n, un->xpo); else dp_xpose(0, 0, src, sl, other[m].u, dst, n, un->xpo); }
        free(src);
    }
    free(dst);
}
// the merged coverage, and each other version's as observed on its ROM
static int save_all(const Union *un, const char *cb, const Union *other, const Movie *mv, size_t nm, const char *outdir) {
    int ok = save_union(un, cb); prof_save(outdir);
    for (size_t m = 0; m < nm; m++) if (other[m].n) {
        const char *b = strrchr(mv[m].path, '/'); char p[1300]; snprintf(p, sizeof p, "%s/versions", outdir); mkdir(p, 0777);
        snprintf(p, sizeof p, "%s/versions/%s.cov", outdir, b ? b + 1 : mv[m].path); ok &= save_union(&other[m], p);
    }
    return ok;
}
// The periodic save runs in a forked child: it holds a copy-on-write snapshot of the union and the stack, so a slow or throttled disk
// (iowait, dirty-page limits) never freezes the window or the scheduler. One saver at a time; every synchronous write waits for it first.
static pid_t g_saver;
static void saver_wait(int block) {
    if (g_saver <= 0) return;
    int st = 0;
    pid_t r = waitpid(g_saver, &st, block ? 0 : WNOHANG);
    if (r == g_saver && (!WIFEXITED(st) || WEXITSTATUS(st))) fprintf(stderr, "deepeel auto: the periodic save failed, the previous one is kept\n");
    if (r == g_saver || r < 0) g_saver = 0;
}
// stops a child's process group; after `secs` without an exit it is killed (the live coverage it published is kept)
static void stop_child(pid_t pid, int secs) {
    kill(-pid, SIGCONT); kill(-pid, SIGINT);
    for (int i = 0; i < secs * 20; i++) { if (waitpid(pid, NULL, WNOHANG) != 0) return; usleep(50000); }
    kill(-pid, SIGKILL); waitpid(pid, NULL, 0);
}
// Infer from a consistent copy of the merged observations, never a partial child view.
typedef struct {
    pid_t pid;
    char coverage[1300], log[1250];
    uint64_t revision;   // of the union it was seeded from, for the trace
    double t0;
} Inference;

// outputs: NULL, or the prefix of the files a recompiler reads (<prefix>.cov, .json, .txt, the platform's map); a map
// that also describes what the profile holds (map_profile) is given a copy of the merged one
static void start_inference(Inference *job, const char *exe, const char *rom,
                            const char *dir, Union *un, const char *outputs) {
    char state[1250], cov[1300], json[1300], text[1300], map[1300], prof[1300];
    job->pid = 0;
    snprintf(state, sizeof state, "%s/state", dir);
    snprintf(job->log, sizeof job->log, "%s/log.txt", dir);
    snprintf(job->coverage, sizeof job->coverage, "%s/coverage.bin", state);
    mkdirs(dir);
    if (!seed_state(un, state, 1)) return;
    char *av[32]; int n = 0; av[n++] = (char *)exe; PLAT_CLI(av, n);
    const char *const args[] = { rom, "--jobs", "1", "--state-dir", state,
        "--no-frontier", "--lean-state", "--resume", "--observe", "--no-start-attract", "--random", "0" };
    for (size_t i = 0; i < sizeof args / sizeof *args; i++) av[n++] = (char *)args[i];
    if (outputs) {
        snprintf(cov, sizeof cov, "%s.cov", outputs); av[n++] = "--cov"; av[n++] = cov;
        snprintf(json, sizeof json, "%s.json", outputs); av[n++] = "--summary"; av[n++] = json;
        snprintf(text, sizeof text, "%s.txt", outputs); av[n++] = "--text"; av[n++] = text;
        if (plat->map_opt) { snprintf(map, sizeof map, "%s%s", outputs, plat->map_ext); av[n++] = (char *)plat->map_opt; av[n++] = map; }
        if (plat->map_profile) {
            snprintf(prof, sizeof prof, "%s/profile.%s", dir, plat->profile_ext);
            unlink(prof);
            if (dp_profile_save(g_prof, prof, plat->id, plat->profile_ext)) { av[n++] = (char *)plat->profile_opt; av[n++] = prof; }
        }
    }
    av[n] = NULL;
    tail_reset(job->log, "infer", 0);
    job->pid = spawn(exe, av, job->log);
    if (job->pid > 0) {
        job->revision = un->revision;
        job->t0 = dp_trace_ms();
        dp_trace("inference", "\"what\":\"start\",\"revision\":%llu,\"final\":%d", (unsigned long long)job->revision, outputs != NULL);
        note("static inference on merged coverage (%s)\n", dir);
    }
}

// Lean snapshots can contain HIT1 and HDT1 before INF1. Older snapshots omit them.
static int inference_header(FILE *f, size_t count) {
    uint32_t hd[2];
    while (fread(hd, sizeof *hd, 2, f) == 2 && hd[1] == count) {
        if (hd[0] == 0x31464e49u) return 1;
        if (hd[0] != 0x31544948u && hd[0] != 0x31544448u) return 0;
        size_t bytes = count * sizeof(uint32_t);
        while (bytes) {
            long step = bytes > (1u << 30) ? (1l << 30) : (long)bytes;
            if (fseek(f, step, SEEK_CUR)) return 0;
            bytes -= step;
        }
    }
    return 0;
}

static int finish_inference(Inference *job, Union *un, int block, double *cpu) {
    if (job->pid <= 0) return 0;
    int status;
    struct rusage usage;
    pid_t result;
    do { result = wait4(job->pid, &status, block ? 0 : WNOHANG, &usage); }
    while (result < 0 && errno == EINTR);
    if (!result) return 0;
    job->pid = 0;
    const double used = result > 0 ? child_cpu(&usage) : 0;
    *cpu += used;
    const size_t rss = result > 0 ? (size_t)usage.ru_maxrss * 1024 : 0;
    const uint64_t added_before = un->from_infer;
    if (result < 0 || !WIFEXITED(status) || WEXITSTATUS(status)) {
        dp_trace("inference", "\"what\":\"failed\",\"revision\":%llu,\"ms\":%.0f,\"cpu_s\":%.3f,\"rss\":%zu",
                 (unsigned long long)job->revision, dp_trace_ms() - job->t0, used, rss);
        note("static inference failed, see %s\n", job->log);
        return 0;
    }
    // A seed contains no INF1 or PRV1 sections. Require both complete products.
    FILE *f = dp_zopen(job->coverage, "rb");
    uint8_t *flags = malloc(un->n), *inf = malloc(un->n), *prov = malloc(un->n);
    uint32_t hd[2];
    int valid = f && flags && inf && prov &&
        fread(hd, sizeof *hd, 2, f) == 2 && hd[0] == 0x31564f43u && hd[1] == un->n &&
        fread(flags, 1, un->n, f) == un->n &&
        inference_header(f, un->n) &&
        fread(inf, 1, un->n, f) == un->n &&
        fread(hd, sizeof *hd, 2, f) == 2 && hd[0] == 0x31565250u && hd[1] == un->n &&
        fread(prov, 1, un->n, f) == un->n;
    if (valid) {
        memcpy(un->inf, inf, un->n);
        memcpy(un->prov, prov, un->n);
        for (size_t i = 0; i < un->n; i++) {
            const uint8_t s = flags[i] & DP_CORE_STATIC;
            un->from_infer += s && !(un->u[i] & ~DP_CORE_FORCED);
            un->u[i] |= s;
        }
    }
    if (f) fclose(f);
    free(flags); free(inf); free(prov);
    if (!valid) note("incomplete static inference, see %s\n", job->log);
    if (valid) note("published static inference (%s)\n", job->log);
    dp_trace("inference", "\"what\":\"%s\",\"revision\":%llu,\"now\":%llu,\"ms\":%.0f,\"cpu_s\":%.3f,\"rss\":%zu,\"added\":%llu",
             valid ? "done" : "incomplete", (unsigned long long)job->revision, (unsigned long long)un->revision,
             dp_trace_ms() - job->t0, used, rss, (unsigned long long)(un->from_infer - added_before));
    return valid;
}

static int write_png(const Union *un, const char *png, const char *id, const char *name) {
    if (!un->n) return 0;
    DpCoreResult r; memset(&r, 0, sizeof r);
    r.rom_size = un->n; r.flags = un->u; r.inferred = un->inf; r.prov = un->prov; r.hits = un->hit; r.data_hits = un->dhit;   // the heat: without it the PNG carried no heat map   // transposed bytes stay out of the map file: it shows this ROM's own evidence
    snprintf(r.rom_title, sizeof r.rom_title, "%s", name);
    char tmp[1300];
    if (snprintf(tmp, sizeof tmp, "%s.tmp.png", png) >= (int)sizeof tmp) return 0;
    if (dp_core_write_map(tmp, id, name, &r) == 0 && !rename(tmp, png)) return 1;
    unlink(tmp);
    return 0;
}


// ---- live window: one tile per view (coverage, then one per running movie replay), composed on a canvas ----
// A tile has a fixed size: the source machine's screen (learned from the first frame a child publishes) at zoom 2 (or 1 when the
// window would not fit the display) plus an info strip; the coverage tile spans 2x2 cells.
typedef struct { uint32_t w, h, total; uint64_t frame; DpLiveBuffer *source; uint32_t *px;
                 unsigned seq; long pid; } LiveFrame;   // the publication `px` holds, and whose it is
static int read_live_frame(const char *path, LiveFrame *lf) {
    lf->source = NULL;
    FILE *f = fopen(path, "rb"); uint32_t hd[2]; if (!f) return 0;
    int ok = fread(hd, 4, 2, f) == 2 && hd[0] && hd[1] && hd[0] <= DP_PICTURE_MAX && hd[1] <= DP_PICTURE_MAX / hd[0] && fread(&lf->frame, 8, 1, f) == 1 && fread(&lf->total, 4, 1, f) == 1;
    if (ok) {
        size_t count = (size_t)hd[0] * hd[1];
        if (!lf->px || count != (size_t)lf->w * lf->h) {
            free(lf->px);
            lf->px = malloc(count * sizeof *lf->px);
        }
        lf->w = hd[0]; lf->h = hd[1];
        ok = lf->px && fread(lf->px, sizeof *lf->px, count, f) == count;

    }
    fclose(f); return ok;
}
static void close_screen(Task *t) {
    live_unmap(t->screen, t->screen_owner);
    t->screen = NULL;
    t->screen_owner = 0;
}
static int read_tile(Task *t, LiveFrame *lf) {
    DpLiveBuffer *b = t->screen;
    if (!b) return read_live_frame(t->lfr, lf);
    if (!live_claim(b)) return lf->source == b && lf->px;
    if (!b->ready) {
        live_release(b);
        return read_live_frame(t->lfr, lf);
    }
    const uint32_t w = b->w, h = b->h;   // the writer is another process: bound what it says before copying
    if ((lf->px && lf->source == b && lf->pid == (long)t->pid && lf->seq == b->seq) ||
        !w || !h || (uint64_t)w * h > DP_PICTURE_MAX) {
        live_release(b);
        return lf->source == b && lf->px;
    }
    if (!lf->px || lf->w != w || lf->h != h) {
        free(lf->px);
        lf->px = malloc((size_t)w * h * sizeof *lf->px);
    }
    if (lf->px) {
        lf->source = b;
        lf->seq = b->seq; lf->pid = (long)t->pid;
        lf->w = w; lf->h = h;
        lf->frame = b->frame; lf->total = b->total;
        memcpy(lf->px, b->pixels, (size_t)w * h * sizeof *lf->px);
    }
    live_release(b);
    return lf->px != NULL;
}
static double mono_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6; }
// emulated frames per second of a child, from the frame counter it publishes, averaged over one second
static unsigned live_fps(Task *t, uint64_t frame) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); double now = (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    if (!t->fps_t || frame < t->fps_frame) { t->fps_t = now; t->fps_frame = frame; t->fps = 0; }
    else if (now - t->fps_t >= 1.0) { t->fps = (unsigned)((double)(frame - t->fps_frame) / (now - t->fps_t) + 0.5); t->fps_t = now; t->fps_frame = frame; }
    return t->fps;
}
// The rate part of a tile caption. A picture whose frame counter stopped says for how long, so that an old image
// is not read as a running one; "wait" is a child that has published nothing yet, "paused" one the campaign suspended.
static const char *live_rate(Task *t, const LiveFrame *lf, const char *unit, char *buf, size_t n) {
    if (t->paused) { t->moved_ms = 0; t->fps_t = 0; return "paused"; }   // both measures start again on resume
    if (!lf->px) return "wait";
    const unsigned fps = live_fps(t, lf->frame);
    const double now = mono_ms();
    if (!t->moved_ms || lf->frame != t->moved_frame) { t->moved_ms = now; t->moved_frame = lf->frame; }
    const double still = (now - t->moved_ms) / 1000.0;
    if (still >= 3.0) snprintf(buf, n, "still %.0fs", still);
    else snprintf(buf, n, "%u%s", fps, unit);
    return buf;
}
// Coverage map renderer: the stats pass and the map pixels (a walk of the whole ROM) run in their own thread, so the
// window thread only copies the last finished image.  Re-run when the union moved, the size changed, or every 5 s.
static struct { pthread_mutex_t mu; DpCanvas *done; CovStats cs; size_t block, classified; int have, want_w, want_h, want_map; int stop; } g_map = { .mu = PTHREAD_MUTEX_INITIALIZER };
static void *map_render_main(void *arg) {
    const Union *un = arg; uint64_t rev = ~0ull; int lw = 0, lh = 0; time_t last = 0;
    while (!__atomic_load_n(&g_map.stop, __ATOMIC_RELAXED)) {
        usleep(200000);
        if (!un->n) continue;
        pthread_mutex_lock(&g_map.mu); int w = g_map.want_w, h = g_map.want_h, mp = g_map.want_map; pthread_mutex_unlock(&g_map.mu);
        time_t now = time(NULL); uint64_t r = __atomic_load_n(&un->revision, __ATOMIC_RELAXED);
        if (r == rev && w == lw && h == lh && now - last < 5) continue;
        if (now - last < 1 && w == lw && h == lh) continue;
        const double render0 = dp_trace_ms();
        CovStats cs = union_stats(un); size_t block = 0; DpCanvas *c = NULL;
        if (mp > 0 && w > 0 && h > 0 && (c = dp_canvas_new(w, h, 0xff15151au))) block = dp_canvas_covmap(c, 0, 0, mp, mp, un->u, un->n, 0x4000, un->inf, un->prov, un->xpo);
        pthread_mutex_lock(&g_map.mu);
        if (c) { dp_canvas_free(g_map.done); g_map.done = c; }
        g_map.cs = cs; g_map.block = block; g_map.classified = cs.classified; g_map.have = 1;
        pthread_mutex_unlock(&g_map.mu);
        dp_trace_span("map_render", render0, 0.0);
        rev = r; lw = w; lh = h; last = now;
    }
    return NULL;
}
static char campaign_phase[96];
static int phase_busy;
static int g_play_btn_x = -1, g_play_btn_y = -1;
typedef struct { int x, y, w, h; const Task *task; } PlayHit;
static PlayHit play_hits[64 * CAMP_QUADRANTS];
static size_t play_count;
// Captions use the shared fixed-width font. Keep the two-pixel margins.
static void tile_caption(DpCanvas *c, int x, int y, int width, char *line, uint32_t color) {
    if (width <= 4) return;
    size_t limit = (size_t)((width - 4) / dp_canvas_text_w("M", 1));
    if (strlen(line) > limit) {
        line[limit] = 0;
        if (limit >= 3) memcpy(line + limit - 3, "...", 3);
    }
    dp_canvas_text(c, x, y, line, 1, color);
}
// A caption under a tile, at the cadence of text (hover lines and the map detail answer the pointer at once instead).
static void held_caption(DpCanvas *c, DpTextHold *h, const void *owner, int x, int y, int width, const char *line, uint32_t color) {
    char shown[192];
    snprintf(shown, sizeof shown, "%s", dp_text_hold(h, owner, line, mono_ms(), CAMP_TEXT_MS));
    tile_caption(c, x, y, width, shown, color);
}
// The state Play would start from for this task: its newest snapshot, else the one it was launched from.
// `why`: set when a newer state was passed over because it was made with another machine.
static int task_state(const Task *t, char *out, size_t cap, unsigned long long *frame_out, time_t *when, const char **why) {
    out[0] = 0;
    if (why) *why = NULL;
    char dir[1200];
    snprintf(dir, sizeof dir, "%s/snaps", t->dir);
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *entry;
        long long latest = -1;
        while ((entry = readdir(d))) {
            const char *file = entry->d_name;
            unsigned long long frame;
            const char *ext = strrchr(file, '.');
            if (!ext || strcmp(ext, ".state") ||
                (sscanf(file, "s%llu", &frame) != 1 && sscanf(file, "d%*u-%*u-%llu", &frame) != 1)) continue;
            char path[1400]; struct stat st;
            if (snprintf(path, sizeof path, "%s/%s", dir, file) >= (int)sizeof path ||
                stat(path, &st) || st.st_size <= 0 || DP_MTIME_NS(st) <= latest) continue;
            const char *no = state_id_refusal(path, NULL, NULL);
            if (no) { if (why) *why = no; continue; }
            latest = DP_MTIME_NS(st);
            snprintf(out, cap, "%s", path);
            *frame_out = frame;
            if (when) *when = st.st_mtime;
        }
        closedir(d);
    }
    struct stat st;
    const char *no = !out[0] && t->snap[0] ? state_id_refusal(t->snap, NULL, NULL) : NULL;
    if (no && why) *why = no;
    if (!out[0] && t->snap[0] && !no && !stat(t->snap, &st)) {
        snprintf(out, cap, "%s", t->snap);
        *frame_out = t->frame;
        if (when) *when = st.st_mtime;
    }
    return out[0] != 0;
}

// The map's square under the pointer, said in words (the map's colours are not needed to read it); a click pins it.
static struct { int x, y, side; size_t n, lo, hi; } g_mapv;
static void map_detail(DpCanvas *c, const Union *un, int w) {
    int x, y; size_t lo = g_mapv.lo, hi = g_mapv.hi, a, b;
    if (dp_livewin_hover(&x, &y) && dp_canvas_covmap_hit(un->n, 0x4000, g_mapv.side, g_mapv.side, x - g_mapv.x, y - g_mapv.y, &a, &b)) { lo = a; hi = b; }
    if (!hi || hi > un->n) return;
    const Union part = { .u = un->u + lo, .n = hi - lo, .inf = un->inf + lo, .prov = un->prov + lo, .xpo = un->xpo ? un->xpo + lo : NULL };
    const CovStats s = union_stats(&part);
    const struct { const char *name; size_t v; } f[] = { { "code", s.code }, { "data", s.data }, { "proven", s.proven }, { "suspect code", s.scode },
        { "suspect data", s.sdata }, { "padding", s.pad }, { "other versions", s.xcode + s.xdata }, { "unseen", part.n - s.classified } };
    char l[240]; int k = snprintf(l, sizeof l, "0x%06zX-0x%06zX:", lo, hi - 1);
    for (size_t i = 0; i < sizeof f / sizeof *f && k < (int)sizeof l; i++) if (f[i].v) k += snprintf(l + k, sizeof l - (size_t)k, " %s %zu", f[i].name, f[i].v);
    dp_canvas_rect(c, g_mapv.x, g_mapv.y, w, 11, 0xff000000u);
    tile_caption(c, g_mapv.x + 2, g_mapv.y + 2, w, l, 0xffffd060u);
}

// What a click on the tile under the pointer would do, drawn at its top.
static void hover_line(DpCanvas *c, const Movie *mv, size_t nm) {
    int x, y;
    if (!dp_livewin_hover(&x, &y)) return;
    for (size_t i = 0; i < play_count; i++) {
        const PlayHit *r = &play_hits[i];
        if (x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + r->h) continue;
        const Task *t = r->task;
        char l[64], path[1400]; unsigned long long frame = 0; time_t when = 0;
        if ((size_t)t->movie < nm && mv[t->movie].rom[0]) snprintf(l, sizeof l, "other ROM: no play");
        else {
            const char *why = NULL; DpStateId id;
            if (task_state(t, path, sizeof path, &frame, &when, &why)) {
                state_id_refusal(path, NULL, &id);
                snprintf(l, sizeof l, "play f%llu, %lds old%s%s", frame, (long)(time(NULL) - when),
                         !id.verified ? ", unverified" : strcmp(id.version, DEEPEEL_VERSION) ? ", v" : "",
                         id.verified && strcmp(id.version, DEEPEEL_VERSION) ? id.version : "");
            }
            else if (why) snprintf(l, sizeof l, "state refused: %s", why);
            else snprintf(l, sizeof l, "no state yet");
        }
        dp_canvas_rect(c, r->x, r->y, r->w, 11, 0xff000000u);
        tile_caption(c, r->x + 2, r->y + 2, r->w, l, 0xffffd060u);
        return;
    }
}

static DpLiveWinStatus draw_live(const Union *un, const char *name, time_t t_start, const Stack *stk, const Movie *mv, size_t nm, long cap, uint32_t *sw, uint32_t *sh_) {
    Task *const tk = stk->tk; const size_t nt = stk->nt;
    enum { COVINFO = 130 + LOG_LINES * 10 + 4, GAP = 4, TILES = 64, TEXTW = 400 };   // COVINFO: the four text lines and the phases
    typedef struct { Task *film, *q[CAMP_QUADRANTS]; } Tile;
    static LiveFrame lf[TILES][CAMP_QUADRANTS]; static Tile tl[TILES]; size_t ns = 0;
    unsigned active = 0;
    // Collect films first in display order and track the high-water mark
    // of worker slots in the same pass as phase updates.
    static size_t slot_high;
    static LiveFrame by_slot[TILES * CAMP_QUADRANTS], by_film[TILES]; static const Task *film_of[TILES];
    for (size_t i = 0; i < nt; i++) {
        Task *t = &tk[i];
        if (!running_task(t)) continue;
        const double phase0 = dp_trace_ms();
        read_phase(t);
        dp_trace_span("read_phase", phase0, 1.0);
        active += !t->paused;
        if (is_film(t)) {
            if (ns < TILES) tl[ns++] = (Tile){ .film = t };
        } else if (t->slot >= 0 && (size_t)t->slot >= slot_high) {
            slot_high = (size_t)t->slot + 1;
        }
    }
    const size_t first = ns, nq = (slot_high + CAMP_QUADRANTS - 1) / CAMP_QUADRANTS;
    for (size_t k = 0; k < nq && ns < TILES; k++) memset(&tl[ns++], 0, sizeof tl[0]);
    for (size_t i = 0; i < nt; i++) {
        Task *t = &tk[i]; if (!running_task(t) || is_film(t)) continue;
        if (t->slot >= 0 && first + (size_t)t->slot / CAMP_QUADRANTS < ns) tl[first + (size_t)t->slot / CAMP_QUADRANTS].q[t->slot % CAMP_QUADRANTS] = t;
    }
    for (size_t k = 0; k < ns; k++) for (int j = 0; j < CAMP_QUADRANTS; j++) {
        Task *t = tl[k].film ? (j ? NULL : tl[k].film) : tl[k].q[j];
        LiveFrame *kept = NULL;
        if (tl[k].film) {   // a film's picture follows its task
            if (!j) {
                size_t e = TILES;
                for (size_t v = 0; v < TILES && e == TILES; v++) if (film_of[v] == t) e = v;
                for (size_t v = 0; v < TILES && e == TILES; v++) if (!film_of[v] || !running_task(film_of[v])) { e = v; film_of[v] = t; free(by_film[v].px); by_film[v] = (LiveFrame){0}; }
                if (e < TILES) kept = &by_film[e];
            }
        } else if ((k - first) * CAMP_QUADRANTS + (size_t)j < TILES * CAMP_QUADRANTS) kept = &by_slot[(k - first) * CAMP_QUADRANTS + (size_t)j];
        if (t && kept) {   // a failed read leaves the last picture
            const double read0 = dp_trace_ms();
            if (read_tile(t, kept) && !t->shown) {
                t->shown = 1;
                dp_trace("first_image", "\"pid\":%d,\"slot\":%d,\"ms\":%.3f", (int)t->pid, t->slot, dp_trace_ms() - t->launched_ms);
            }
            dp_trace_span("read_tile", read0, 1.0);
        }
        lf[k][j] = kept ? *kept : (LiveFrame){0};   // borrowed: the pixels belong to by_slot / by_film
        if (!*sw && lf[k][j].px) { *sw = lf[k][j].w; *sh_ = lf[k][j].h; }
    }
    static DpGridHold hold;
    const size_t lns = dp_grid_hold(&hold, ns, time(NULL), CAMP_LAYOUT_HOLD_SECS);   // tiles the layout makes room for
    int film_tiles = 0; for (size_t k = 0; k < ns; k++) film_tiles |= tl[k].film != NULL;
    const int INFO = film_tiles ? 32 : 13;   // text under a tile: three lines for a movie tile, one for the others
    int aw, ah; const int imposed = dp_livewin_area(&aw, &ah);
    const DpGrid g = dp_grid_layout(&(DpGridIn){ .area_w = aw, .area_h = ah, .imposed = imposed, .screen_w = *sw ? (int)*sw : 160,
        .screen_h = *sh_ ? (int)*sh_ : 144, .tiles = lns, .info_h = INFO, .gap = GAP, .cover_h = COVINFO, .text_w = TEXTW, .rom = un->n });
    const int ctw = g.tile_w, cth = g.tile_h, cw = g.cell_w, chh = g.cell_h, mapw = g.map_w, maph = g.map_h, rows = g.rows, cols = g.cols;
    int cwid = mapw, chei = maph + COVINFO;
    DpCanvas *c = dp_livewin_canvas(imposed ? aw : cwid + cols * cw + 2 * GAP, imposed ? ah : chei + 2 * GAP, 0xff15151au, 0); if (!c) return DP_LIVEWIN_UNAVAILABLE;
    // coverage tile: the map is rendered by map_render_main; here only its last image is copied and the text drawn
    int cx = GAP, cy = GAP;
    char l[200];
    const double map_wait = dp_trace_ms();
    pthread_mutex_lock(&g_map.mu);
    dp_trace_span("wait_map", map_wait, 1.0);
    g_map.want_w = cwid; g_map.want_h = chei; g_map.want_map = maph;
    if (g_map.done && g_map.done->w == cwid && g_map.done->h == chei)
        dp_canvas_tile(c, cx, cy, cwid, chei, g_map.done->px, cwid, chei);
    CovStats cs = g_map.cs; size_t block = g_map.block; int have = g_map.have;
    pthread_mutex_unlock(&g_map.mu);
    static DpTextHold head;
    g_mapv.x = cx; g_mapv.y = cy; g_mapv.side = maph; g_mapv.n = un->n;
    if (have) {
        double pc = un->n ? 100.0 / (double)un->n : 0.0; long el = (long)(time(NULL) - t_start); int ty0 = cy + chei - COVINFO;
        snprintf(l, sizeof l, "%s  %02ld:%02ld:%02ld  known %.1f%%", name, el / 3600, el / 60 % 60, el % 60, cs.known * pc);
        dp_canvas_text(c, cx + 2, ty0 + 3, dp_text_hold(&head, name, l, mono_ms(), CAMP_TEXT_MS), 1, 0xff80e090u);
        // the text carries the map's colours: each figure is drawn in the colour of its squares
        const struct { int y; const char *fmt; uint32_t col; double v; } seg[] = {
            {13, "code %.1f%%", 0xff5a8ff0u, cs.code * pc}, {13, "data %.1f%%", 0xff50c060u, cs.data * pc}, {13, "proven static %.1f%%", 0xff9cc4f0u, cs.proven * pc},
            {23, "suspect code %.1f%%", 0xffe09038u, cs.scode * pc}, {23, "data %.1f%%", 0xffe0d040u, cs.sdata * pc}, {23, "padding %.1f%%", 0xff9a9aa2u, cs.pad * pc},
            {33, "other versions: code %.1f%%", 0xffb878e8u, cs.xcode * pc}, {33, "data %.1f%%", 0xff40b8a8u, cs.xdata * pc} };
        int sx = cx + 2, sy = -1;
        for (size_t q = 0; q < sizeof seg / sizeof seg[0]; q++) {
            if (seg[q].y != sy) { sy = seg[q].y; sx = cx + 2; if (sy == 33) { snprintf(l, sizeof l, "workers %u/%ld | ", active, cap); dp_canvas_text(c, sx, ty0 + sy, l, 1, 0xffc8c8d0u); sx += dp_canvas_text_w(l, 1); } }
            snprintf(l, sizeof l, seg[q].fmt, seg[q].v); dp_canvas_text(c, sx, ty0 + seg[q].y, l, 1, seg[q].col); sx += dp_canvas_text_w(l, 1) + 8;
            if (q == 5) { snprintf(l, sizeof l, "| 1 square %zu B", block); dp_canvas_text(c, sx, ty0 + 23, l, 1, 0xffc8c8d0u); }
        }
        draw_phases(c, ty0 + 46, stk);
        draw_log(c, cx + 2, ty0 + 134, cwid - 4);
    }
    int phase_y = cy + chei - COVINFO + 118;
    dp_canvas_rect(c, cx, phase_y, cwid, 13, phase_busy ? 0xff473719u : 0xff213044u);
    dp_canvas_text(c, cx + 2, phase_y + 3, campaign_phase, 1, phase_busy ? 0xffffd060u : 0xff96c8ffu);
    play_count = 0;
    static DpTextHold said[TILES][CAMP_QUADRANTS + 2];   // a film tile has three lines, a group tile one a quadrant
    // the group tiles
    for (size_t k = 0; k < ns; ) {
        int tx = 2 * GAP + cwid + (int)(k / (size_t)rows) * cw, ty = GAP + (int)(k % (size_t)rows) * chh, tw = ctw, th = cth;
        Tile *g = &tl[k]; LiveFrame *f = lf[k]; k++;
        dp_canvas_rect(c, tx, ty, tw, th + INFO, 0xff0c0c10u);
        if (g->film) {   // the movie, or an attract run (no input): a full screen
            play_hits[play_count++] = (PlayHit){tx, ty, tw, th, g->film};
            Task *t = g->film; int att = !strcmp(t->ph, "attract");
            const char *b = "power-on"; if (t->movie < (int)nm) { b = strrchr(mv[t->movie].path, '/'); b = b ? b + 1 : mv[t->movie].path; }
            if (f[0].px) dp_canvas_tile(c, tx, ty, tw, th, f[0].px, (int)f[0].w, (int)f[0].h);
            unsigned long long fr = f[0].px ? (unsigned long long)f[0].frame : 0; char rbuf[24]; const char *rate = live_rate(t, &f[0], " fps", rbuf, sizeof rbuf);
            DpTextHold *h = said[k - 1];
            snprintf(l, sizeof l, "%.40s", b); tile_caption(c, tx + 2, ty + th + 3, tw, l, 0xffc8c8d0u);
            if (t->kind == K_BOOT) snprintf(l, sizeof l, "attract (no input)  frame %llu  %s", fr, rate);
            else if (att) snprintf(l, sizeof l, "movie over, no input  frame %llu  %s", fr, rate);
            else snprintf(l, sizeof l, "%llu/%u  %u%%  %s", fr, mv[t->movie].frames, mv[t->movie].frames ? (unsigned)(100ull * fr / mv[t->movie].frames) : 0u, rate);
            held_caption(c, &h[0], t, tx + 2, ty + th + 13, tw, l, 0xff96c8ffu);
            if (t->kind == K_MOVIE) { snprintf(l, sizeof l, "source: %.24s%s", mv[t->movie].emu, mv[t->movie].rom[0] ? " | on its own ROM" : ""); tile_caption(c, tx + 2, ty + th + 23, tw, l, 0xffd0b060u); }
            continue;
        }
        int hw = CAMP_QUADRANTS > 1 ? tw / 2 : tw, hh = CAMP_QUADRANTS > 1 ? th / 2 : th;
        for (int j = 0; j < CAMP_QUADRANTS; j++) {
            Task *t = g->q[j];
            if (f[j].px) dp_canvas_tile(c, tx + (j & 1) * hw, ty + (j >> 1) * hh, hw, hh, f[j].px, (int)f[j].w, (int)f[j].h);
            if (!t) continue;
            play_hits[play_count++] = (PlayHit){tx + (j & 1) * hw, ty + (j >> 1) * hh, hw, hh, t};
            char from[24]; if (t->snap[0]) snprintf(from, sizeof from, "%u", t->frame); else snprintf(from, sizeof from, "boot");
            if (t->pass) snprintf(from + strlen(from), sizeof from - strlen(from), " p%u", t->pass + 1);
            char rbuf[24]; const char *rate = live_rate(t, &f[j], "f", rbuf, sizeof rbuf);
            if (t->kind == K_SCOUT)
                snprintf(l, sizeof l, "scout %lds %s", (long)(time(NULL) - t->t0), rate);
            else if (t->targeting)
                snprintf(l, sizeof l, "%s @%zx %s", t->kind == K_FORK ? "fork" : t->kind == K_SPLICE ? "film" : t->kind == K_IDLE ? "idle" : "rand",
                         (t->target - 1) * CAMP_TARGET_BLOCK, rate);
            else if (t->kind == K_FORK) snprintf(l, sizeof l, "fork %s %zuq %s", from, t->queued, rate);
            else if (t->kind == K_IDLE) snprintf(l, sizeof l, "idle %s %s", from, rate);
            else snprintf(l, sizeof l, "%s %s %u/%u %s", t->kind == K_SPLICE ? "film" : "rand", from, t->rnd_done < t->rnd_total ? t->rnd_done + 1 : t->rnd_done, t->rnd_total, rate);
            held_caption(c, &said[k - 1][j], t, tx + 2 + (j & 1) * hw, ty + th + 3 + (j >> 1) * 10, hw, l, t->targeting ? 0xffe6a8ffu : t->kind == K_SPLICE ? 0xff96ffc8u : t->kind == K_FORK ? 0xffffc896u : 0xffc8c8d0u);
        }
    }
    {   // the play button, top right: switches to the player view
        const int bx = c->w - 30, by = 4;
        dp_canvas_rect(c, bx, by, 26, 16, 0xff2c5a2cu);
        for (int i = 0; i < 6; i++) dp_canvas_rect(c, bx + 9 + i, by + 3 + i, 1, 10 - 2 * i, 0xffe0e0e8u);
        g_play_btn_x = bx; g_play_btn_y = by;
    }
    hover_line(c, mv, nm);
    map_detail(c, un, mapw);
    DpLiveWinStatus status = dp_livewin_show(c, "deepeel - live coverage");
    dp_canvas_free(c);
    return status;
}

static unsigned bitrev(unsigned v) { unsigned r = 0; for (int i = 0; i < 16; i++) { r = (r << 1) | (v & 1); v >>= 1; } return r; }
typedef struct { unsigned frame; size_t score; char name[256]; } FilmSnapshot;

static int cmp_snap(const void *a, const void *b) {
    unsigned x = ((const FilmSnapshot *)a)->frame, y = ((const FilmSnapshot *)b)->frame;
    return (x > y) - (x < y);
}

// returns the snapshots a full stack left for later (0: all taken)
static size_t collect_movie(Stack *s, Task *task, int splice, int forks) {
    if (!task->pid || task->collected) return 0;
    char dir[1250]; snprintf(dir, sizeof dir, "%s/snaps", task->dir);
    DIR *d = opendir(dir);
    if (!d) { task->collected = task->done; return 0; }
    FilmSnapshot *snap = NULL;
    size_t n = 0, cap = 0;
    struct dirent *entry;
    while ((entry = readdir(d))) {
        unsigned frame;
        size_t score = 0;
        int end = 0;
        if (sscanf(entry->d_name, "s%u-%zu.state%n", &frame, &score, &end) != 2 || !end) {
            if (sscanf(entry->d_name, "s%u.state%n", &frame, &end) != 1 || !end) continue;
        }
        if (entry->d_name[end] || frame <= s->gsnap[task->movie]) continue;
        if (n == cap) {
            size_t new_cap = cap ? cap * 2 : 64;
            FilmSnapshot *grown = realloc(snap, new_cap * sizeof *snap);
            if (!grown) {
                note("cannot collect film snapshots (out of memory)\n");
                free(snap);
                closedir(d);
                return 0;
            }
            snap = grown;
            cap = new_cap;
        }
        snap[n] = (FilmSnapshot){ .frame = frame, .score = score };
        snprintf(snap[n++].name, sizeof snap[0].name, "%s", entry->d_name);
    }
    closedir(d);
    if (n > 1) qsort(snap, n, sizeof *snap, cmp_snap);
    for (size_t i = 0; i < n; i++) {
        const FilmSnapshot *item = &snap[i];
        if (item->frame <= s->gsnap[task->movie]) continue;
        char path[1100];
        if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, item->name) >= sizeof path) continue;
        if (!stack_add_snapshot(s, task->movie, path, item->frame, bitrev(item->frame / CAMP_SNAP_EVERY),
                                item->score, 0, splice, forks, task->uid, 0)) {
            free(snap);
            return n - i;
        }
        if (forks && item->frame % (CAMP_SNAP_EVERY * CAMP_IDLE_EVERY) == 0 &&
            s->nt < s->max / 2) {
            Task *idle = stack_add(s, K_IDLE, task->movie);
            snprintf(idle->snap, sizeof idle->snap, "%s", path);
            idle->frame = item->frame;
            idle->key = bitrev(item->frame / (CAMP_SNAP_EVERY * CAMP_IDLE_EVERY));
            idle->score = item->score;
        }
        s->gsnap[task->movie] = item->frame;
    }
    free(snap);
    task->collected = task->done;
    return 0;
}

static int free_slot(const Task *tk, size_t nt) {
    for (int s = 0;; s++) { size_t i = 0; while (i < nt && !(running_task(&tk[i]) && !is_film(&tk[i]) && tk[i].slot == s)) i++; if (i == nt) return s; }
}
// The snapshots a pad child saved where it found new bytes: items like any other
// (a scout is collected while it plays: t->collected counts the snapshots already queued)
static void collect_deep(Stack *s, Task *t, int splice, int forks, unsigned *count) {
    const unsigned from = t->kind == K_SCOUT ? (unsigned)t->collected : 0;
    char sd[1250]; snprintf(sd, sizeof sd, "%s/snaps", t->dir);
    DIR *d = opendir(sd); if (!d) return;
    struct dirent *de;
    size_t added = 0; unsigned added_frame = 0, added_found = 0;
    while ((de = readdir(d))) {
        unsigned found, run, fr; int end = 0;
        unsigned signature = 0;
        if (sscanf(de->d_name, "d%u-%u-%u-%x.state%n", &found, &run, &fr, &signature, &end) != 4 || !end) {
            signature = 0;
            if (sscanf(de->d_name, "d%u-%u-%u.state%n", &found, &run, &fr, &end) != 3 || !end) continue;
        }
        if (de->d_name[end] || run < from) continue;
        if (t->kind == K_SCOUT && run >= (unsigned)t->collected) t->collected = (int)run + 1;
        char p[1100]; if ((size_t)snprintf(p, sizeof p, "%s/%s", sd, de->d_name) >= sizeof p) continue;
        unsigned key = bitrev((*count)++);
        if (signature) key |= (1 + signature % (STACK_REGIONS - 1)) << 16;
        // Different snapshots at the same frame used to get identical inputs.
        const unsigned first = signature ? ((signature >> 12) ^ fr ^ run) % 48 : 0;
        if (!stack_add_snapshot(s, t->movie, p, fr, key, found, t->depth + 1, splice, forks, t->uid, first))
            s->dropped += 1u + !!splice + !!forks;
        else { added++; added_frame = fr; added_found = found; }
    }
    closedir(d);
    if (added) log_line("snapshots %s #%d: +%zu new (last frame %u, score %u)", kind_word(t->kind), t->slot, added, added_frame, added_found);
}

// The scout: as soon as there is code, the game is recompiled from what was found and played
// natively, many times faster; the build is made again as the coverage grows.  It reports the code it had to interpret and the states where it found it.
// early: the Saturn holds its random runs until the first build is there (a fork of this machine shows nothing meanwhile)
// built_code, built_t: the coverage the last build was made from, and when it started
// dry: passes in a row without new code; found: new code since the last build; films: movies still to play
// DP_SCOUT_FILMS: a first build, still without a map, is made at once and plays the movies whole; the game is then
// recompiled from what they ran, and again each time the scouts find enough.
typedef struct { int state, early, failed; pid_t build; char bin[1500]; unsigned dry; size_t found, built_code; time_t built_t; int films, late; DpScoutSig sig; DpScoutCost cost; } Scout;   // state: 0 not yet, 1 building, 2 ready, 3 exporting coverage, -1 none
// The recompiler reads what the campaign keeps in its directory as it is: no profile to export first.
static int scout_direct(const DpPlatInfo *p) { return !strcmp(p->id, "saturn"); }
// The built games that replay a movie frame by frame (deepeel scout-run with a movie).
static int scout_replays(const DpPlatInfo *p) { return !strcmp(p->id, "gba") || !strcmp(p->id, "gb") || !strcmp(p->id, "gbc") || !strcmp(p->id, "nes") || !strcmp(p->id, "ngp") || !strcmp(p->id, "saturn"); }

static void scout_build(Scout *sc, const char *exe, const char *rom, const char *outdir, const char *profile, const char *why) {
    sc->found = 0;
    sc->dry = 0;
    sc->built_t = time(NULL);
    pthread_mutex_lock(&g_map.mu); sc->built_code = g_map.cs.code; pthread_mutex_unlock(&g_map.mu);
    char out[1200], log[1200];
    snprintf(out, sizeof out, "%s/scout", outdir);
    snprintf(log, sizeof log, "%s/scout.log", outdir);
    char *av[] = { (char *)exe, (char *)"scout-build", (char *)rom, (char *)profile, out, (char *)plat->native_system, NULL };
    tail_reset(log, "build", 1);
    sc->build = spawn(exe, av, log);
    sc->state = sc->build > 0 ? 1 : -1;
    sc->failed = sc->state < 0;
    if (sc->state == 1) note("%s: building a native scout (%s)\n", why, log);
}

// The scouts run a published copy of the last good build, outside the build tree a rebuild empties: one that fails
// or is stopped leaves it whole (scout_sig.c), and the next run of the campaign reuses it when its inputs are the same.
static void scout_poll(Scout *sc, const char *outdir) {
    int st;
    struct rusage ru;
    if (sc->state != 1 || wait4(sc->build, &st, WNOHANG, &ru) != sc->build) return;
    sc->state = -1;
    sc->cost.builds++;
    sc->cost.build_cpu += child_cpu(&ru);
    char path[1200]; snprintf(path, sizeof path, "%s/scout/program", outdir);
    FILE *f = WIFEXITED(st) && !WEXITSTATUS(st) ? fopen(path, "r") : NULL;
    if (f) {
        char built[sizeof sc->bin], good[sizeof sc->bin];
        if (fgets(built, sizeof built, f) && !access(built, X_OK)) {
            snprintf(sc->bin, sizeof sc->bin, "%s",
                     dp_scout_publish(&sc->sig, built, outdir, sc->built_code, good, sizeof good) ? good : built);
            sc->state = 2;
        }
        fclose(f);
    } else if (sc->bin[0] && !access(sc->bin, X_OK)) sc->state = 2;   // a rebuild that failed: the previous one plays on
    sc->failed = sc->state < 0;
    note(sc->state == 2 ? "native scout ready\n" : "no native scout (see %s/scout.log)\n", outdir);
}

// Up to CAMP_SCOUT_STATES of the campaign's snapshots, spread over all of them, as the scout's starting points.
// None yet: it plays from the boot.
static int scout_list(const Stack *s, const char *path) {
    size_t n = 0;
    for (size_t i = 0; i < s->nt; i++) n += s->tk[i].snap[0] && strstr(s->tk[i].snap, ".state");
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    const size_t step = n > CAMP_SCOUT_STATES ? n / CAMP_SCOUT_STATES : 1;
    size_t seen = 0;
    for (size_t i = 0; i < s->nt; i++) {
        if (!s->tk[i].snap[0] || !strstr(s->tk[i].snap, ".state") || seen++ % step) continue;
        char *absolute = realpath(s->tk[i].snap, NULL);
        if (absolute) fprintf(f, "%s\n", absolute);
        free(absolute);
    }
    return !fclose(f);
}

// A scout takes a worker slot and shows its screen in a tile like the others.
// film: the movie it plays (group `group`), NULL for random buttons from the snapshots.
static int scout_start(Stack *s, Task *tk, const Scout *sc, const char *exe, const char *rom, const char *base, const char *outdir, const Movie *film, int group) {
    if (s->nt >= s->max / 2) return 0;
    char id[64], dir[1100];
    snprintf(id, sizeof id, "n%llu", s->next_id++);
    snprintf(dir, sizeof dir, "%s/%s", base, id);
    char snaps[1150], list[1150];
    snprintf(snaps, sizeof snaps, "%s/snaps", dir);
    snprintf(list, sizeof list, "%s/states.txt", dir);
    mkdirs(snaps);
    if (!film && !scout_list(s, list)) return 0;
    Task *t = stack_add(s, K_SCOUT, group);
    if (!t) return 0;
    t->film = film != NULL;
    snprintf(t->dir, sizeof t->dir, "%s", dir);
    snprintf(t->log, sizeof t->log, "%s/log.txt", dir);
    snprintf(t->rep, sizeof t->rep, "%s/%s.partial.cov", outdir, id);   // what the scout reports, kept for the builds
    snprintf(t->lfr, sizeof t->lfr, "%s/deepeel-%d-%s.frame", dp_shm_dir(), (int)getpid(), id);
    memcpy(t->ph, "scout", 6);
    char secs[16], seed[24];
    snprintf(secs, sizeof secs, "%d", CAMP_SCOUT_SECS);
    snprintf(seed, sizeof seed, "%llu", s->next_id);
    char *av[] = { (char *)exe, (char *)"scout-run", (char *)sc->bin, film ? (char *)"-" : list, snaps, t->lfr, t->rep, secs, seed,
                   (char *)plat->id, (char *)rom, (char *)"", film ? (char *)film->path : NULL, film ? (char *)film->emu : NULL, NULL };
    for (int i = 0; i + 1 < g_nchild_args; i++) if (!strcmp(g_child_args[i], "--bios")) av[11] = (char *)g_child_args[i + 1];
    t->t0 = time(NULL);
    t->slot = free_slot(tk, s->nt);
    tail_reset(t->log, "scout", 1);
    t->pid = spawn(exe, av, t->log);
    if (t->pid < 0) { t->pid = 0; t->done = 1; return 0; }
    return 1;
}

static const char *const trace_kind[K_KINDS] = { "", "movie", "fork", "boot", "random", "splice", "idle", "scout" };
static void trace_task(void *ctx, const Task *t, const char *what) {
    (void)ctx;
    dp_trace("task", "\"what\":\"%s\",\"uid\":%llu,\"parent\":%llu,\"kind\":\"%s\",\"group\":%d,\"pass\":%u,\"first\":%u,\"frame\":%u",
             what, t->uid, t->parent, trace_kind[t->kind], t->movie, t->pass, t->first, t->frame);
}
// why nothing more is started; written when the reason changes
static void trace_refusal(const char *why) {
    static const char *last;
    if (why != last && why) dp_trace("refuse", "\"why\":\"%s\"", why);
    last = why;
}
typedef struct { unsigned long long launched, done, stopped, failed, killed, capped, unstarted; } Account;
static void trace_end(const Task *t, const char *why, const struct rusage *ru, double cpu, size_t gross, unsigned long long requeued) {
    dp_trace("end", "\"uid\":%llu,\"why\":\"%s\",\"kind\":\"%s\",\"slot\":%d,\"gain\":%zu,\"code\":%zu,\"data\":%zu,\"gross\":%zu,\"duplicates\":%zu,"
             "\"cpu_s\":%.3f,\"rss\":%zu,\"read_blocks\":%ld,\"written_blocks\":%ld,\"requeued\":%llu",
             t->uid, why, trace_kind[t->kind], t->slot, t->gain, t->gain_code, t->gain_data, gross, gross > t->gain ? gross - t->gain : 0,
             cpu, t->rss_peak, ru ? (long)ru->ru_inblock : 0l, ru ? (long)ru->ru_oublock : 0l, requeued);
}

#define FORK_CAP (cap / CAMP_FORK_SHARE > 1 ? cap / CAMP_FORK_SHARE : 1)
#define FILM_CAP (cap * CAMP_FILM_PCT / 100 > 1 ? cap * CAMP_FILM_PCT / 100 : 1)
typedef struct {
    uint64_t offset, reader;
    unsigned address;
    int seen;
} TargetRead;

typedef struct {
    uint64_t distance, score, first, last;
    TargetRead before, after;
    char *state;
} SnapshotMatch;

static uint64_t interval_distance(uint64_t first, uint64_t last, uint64_t low, uint64_t high) {
    return high < first ? first - high : low > last ? low - last : 0;
}

static int read_snapshot_header(FILE *file, char **line, size_t *capacity, unsigned long long *score) {
    if (getline(line, capacity, file) <= 0 ||
        sscanf(*line, "deepeel-snapshot 1 %llu", score) != 1 ||
        getline(line, capacity, file) <= 0) return 0;
    (*line)[strcspn(*line, "\n")] = 0;
    return (*line)[0] == '/';
}

// The fields of the access records and of the snapshot index, read without sscanf: it was a sixth of the supervisor's time
// on these lines.  Each returns 0 when no digit follows.
static int edge_field(const char **p, unsigned long long *value) {
    const char *c = *p;
    while (*c == ' ') c++;
    unsigned long long v = 0;
    const char *start = c;
    for (;; c++) {
        const unsigned d = (unsigned)(*c - '0'), a = (unsigned)((*c | 32) - 'a');
        if (d < 10) v = v << 4 | d;
        else if (a < 6) v = v << 4 | (a + 10);
        else break;
    }
    *p = c; *value = v;
    return c != start;
}
static int count_field(const char **p, unsigned long long *value) {   // the decimal ones
    const char *c = *p;
    while (*c == ' ') c++;
    unsigned long long v = 0;
    const char *start = c;
    for (; (unsigned)(*c - '0') < 10; c++) v = v * 10 + (unsigned)(*c - '0');
    *p = c; *value = v;
    return c != start;
}
// The first `n` fields of a line into v[], hexadecimal where `hex` has the field's bit; returns how many were there.
static int record_fields(const char *line, unsigned long long *v, int n, unsigned hex) {
    int k = 0;
    while (k < n && (hex >> k & 1 ? edge_field(&line, &v[k]) : count_field(&line, &v[k]))) k++;
    return k;
}

// age: frames between the interval's latest access and the snapshot (optional third field, ~0 when the index predates it)
static int read_snapshot_interval_age(FILE *file, char **line, size_t *capacity,
                                      unsigned long long *low, unsigned long long *high, unsigned long long *age) {
    if (getline(line, capacity, file) <= 0) return 0;
    unsigned long long v[3] = {0, 0, ~0ull};
    const int n = record_fields(*line, v, 3, 7u);
    *low = v[0]; *high = v[1]; *age = n < 3 ? ~0ull : v[2];
    return n >= 2 && *low <= *high;
}
static int read_snapshot_interval(FILE *file, char **line, size_t *capacity,
                                  unsigned long long *low, unsigned long long *high) {
    unsigned long long age;
    return read_snapshot_interval_age(file, line, capacity, low, high, &age);
}

static void read_target_edges(FILE *f, char **line, size_t *capacity,
                              uint64_t first, uint64_t last, int gb,
                              TargetRead *before, TargetRead *after) {
    if (!*line || (*line)[0] != 'R') return;
    do {
        unsigned long long offset, reader, at;
        if (**line == 'H' || **line == 'I' || **line == 'J') break;
        const char *p = *line + 1;
        if (**line != 'R' || !edge_field(&p, &offset) || !edge_field(&p, &reader) || !edge_field(&p, &at)) continue;
        const unsigned address = (unsigned)at;
        if (offset < first && (!gb || offset / 0x4000 == first / 0x4000) &&
            (!before->seen || offset > before->offset))
            *before = (TargetRead){ offset, reader, address, 1 };
        if (offset > last && (!gb || offset / 0x4000 == last / 0x4000) &&
            (!after->seen || offset < after->offset))
            *after = (TargetRead){ offset, reader, address, 1 };
    } while (getline(line, capacity, f) > 0);
}

static int same_reader(const TargetRead *before, const TargetRead *after) {
    return before->seen && after->seen && before->reader == after->reader;
}

static int compare_matches(const void *a, const void *b) {
    const SnapshotMatch *x = a, *y = b;
    if (x->distance != y->distance) return x->distance < y->distance ? -1 : 1;
    int same_x = same_reader(&x->before, &x->after), same_y = same_reader(&y->before, &y->after);
    if (same_x != same_y) return same_y - same_x;
    if (x->score != y->score) return x->score > y->score ? -1 : 1;
    return strcmp(x->state, y->state);
}

static int target_number(const char *s, char **end, int base, uint64_t *value) {
    if (*s < '0' || (*s > '9' && (base != 16 || (!strchr("abcdefABCDEF", *s))))) return 0;
    errno = 0;
    *value = strtoull(s, end, base);
    return !errno && *end != s;
}

static int target_offset(const char *s, char **end, int gb, uint64_t *offset) {
    const char *colon = strchr(s, ':'), *dash = strchr(s, '-');
    if (!colon || (dash && dash < colon))
        return target_number(s, end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10, offset);
    uint64_t bank, address;
    if (!gb || !target_number(s, end, 16, &bank) || *end != colon ||
        !target_number(colon + 1, end, 16, &address) ||
        bank > UINT64_MAX / 0x4000 || address >= 0x8000) return 0;
    *offset = bank * 0x4000 + (address & 0x3fff);
    return 1;
}

int dp_auto_snapshot_search(const char *outdir, const char *platform, const char *target) {
    char *end;
    uint64_t first, last;
    int gb = !strcmp(platform, "gb") || !strcmp(platform, "gbc");
    if (!target_offset(target, &end, gb, &first)) goto invalid;
    last = first;
    if (*end == '-' && !target_offset(end + 1, &end, gb, &last)) goto invalid;
    if (*end || first > last) goto invalid;

    char dir[1200];
    snprintf(dir, sizeof dir, "%s/snapshot-index", outdir);
    DIR *d = opendir(dir);
    SnapshotMatch *matches = NULL;
    size_t n = 0, capacity = 0;
    int error = 0;
    struct dirent *entry;
    while (d && (entry = readdir(d))) {
        size_t length = strlen(entry->d_name);
        if (length <= 7 || strcmp(entry->d_name + length - 7, ".access")) continue;
        char path[1500];
        snprintf(path, sizeof path, "%s/%s", dir, entry->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char *line = NULL;
        size_t line_cap = 0;
        unsigned long long score, low, high;
        SnapshotMatch match = { .distance = UINT64_MAX };
        if (read_snapshot_header(f, &line, &line_cap, &score)) {
            if (!access(line, R_OK)) {
                match.state = strdup(line);
                if (!match.state) error = 1;
                match.score = score;
                while (match.state && read_snapshot_interval(f, &line, &line_cap, &low, &high)) {
                    uint64_t distance = interval_distance(first, last, low, high);
                    if (distance < match.distance) {
                        match.first = low;
                        match.last = high;
                        match.distance = distance;
                    }
                }
                if (match.state)
                    read_target_edges(f, &line, &line_cap, first, last, gb, &match.before, &match.after);
            }
        }
        free(line);
        fclose(f);
        if (match.state && match.distance < UINT64_MAX) {
            if (n == capacity) {
                size_t next = capacity ? capacity * 2 : 64;
                SnapshotMatch *grown = realloc(matches, next * sizeof *matches);
                if (!grown) error = 1;
                else { matches = grown; capacity = next; }
            }
            if (!error) { matches[n++] = match; continue; }
        }
        free(match.state);
        if (error) break;
    }
    if (d) closedir(d);
    if (error) fprintf(stderr, "deepeel: cannot load snapshot matches (out of memory)\n");
    else if (!n) fprintf(stderr, "deepeel: no accessible indexed snapshots in %s (legacy snapshots have no access history)\n", dir);
    else {
        qsort(matches, n, sizeof *matches, compare_matches);
        printf("distance_bytes_at_64B_resolution\tscore\tclosest_rom_interval\tread_before\tread_after\tstate\n");
        for (size_t i = 0; i < n; i++) {
            const SnapshotMatch *m = &matches[i];
            printf("%llu\t%llu\t0x%llx-0x%llx",
                   (unsigned long long)m->distance, (unsigned long long)m->score,
                   (unsigned long long)m->first, (unsigned long long)m->last);
            const TargetRead edges[] = { m->before, m->after };
            for (size_t j = 0; j < sizeof edges / sizeof *edges; j++) {
                const TargetRead *edge = &edges[j];
                if (edge->seen)
                    printf("\t0x%llx@0x%llx(bus=0x%x)", (unsigned long long)edge->offset,
                           (unsigned long long)edge->reader, edge->address);
                else printf("\t-");
            }
            printf("\t%s\n", m->state);
        }
    }
    for (size_t i = 0; i < n; i++) free(matches[i].state);
    free(matches);
    return error || !n;

invalid:
    fprintf(stderr, "deepeel: invalid snapshot target %s (expected OFFSET or FIRST-LAST, GB also BANK:ADDR)\n", target);
    return 2;
}

typedef struct {
    const Union *coverage;
    TargetSector *sectors;
    uint16_t *weight;
    size_t blocks, bytes, cursor, radius, logged;
    unsigned every;
    unsigned plain_runs, plain_gained;   // finished fork/random runs that were not targeting a hole, and how many of them gained bytes (the control for the targeting runs)
    unsigned idle_runs;   // consecutive targeting runs that gained nothing anywhere: each 8 of them halve the targeting rate (a gain resets it)
} Targets;

static unsigned target_byte(const Union *un, size_t i) {
    if (un->u[i] & ~DP_CORE_FORCED) return 0;
    if (un->prov[i] || un->inf[i] == DP_MAP_INF_CODE) return 4;
    if ((un->fill && un->fill[i]) || un->inf[i] == DP_MAP_PAD) return 0;
    if (un->u[i] & DP_CORE_FORCED) return 1;
    if (!un->inf[i]) return 3;
    return un->inf[i] == DP_MAP_INF_PAD ? 1 : 2;
}

static unsigned target_sector_remaining(const Union *un, size_t sector) {
    size_t first = sector * CAMP_TARGET_SECTOR, end = first + CAMP_TARGET_SECTOR;
    if (end > un->n) end = un->n;
    unsigned count = 0;
    for (size_t i = first; i < end; i++) count += target_byte(un, i) != 0;
    return count;
}

static size_t target_sector(size_t target) {
    return (target - 1) / (CAMP_TARGET_SECTOR / CAMP_TARGET_BLOCK);
}

static void refresh_target_map(Targets *targets, const Union *un, Stack *stack) {
    if (!un->n || !stack->targets_enabled) return;
    targets->coverage = un;
    if (!targets->blocks) {
        size_t blocks = (un->n - 1) / CAMP_TARGET_BLOCK + 1;
        size_t sectors = (un->n - 1) / CAMP_TARGET_SECTOR + 1;
        targets->weight = calloc(blocks, sizeof *targets->weight);
        targets->sectors = calloc(sectors, sizeof *targets->sectors);
        if (!targets->weight || !targets->sectors) {
            free(targets->weight); free(targets->sectors);
            targets->weight = NULL; targets->sectors = NULL;
            return;
        }
        targets->blocks = blocks;
        targets->bytes = un->n;
        stack->target_sectors = targets->sectors;
        stack->target_sector_count = sectors;
    }
    size_t remaining = 0, content = 0, cause[5] = {0};   // cause[w]: unresolved bytes of target weight w (4 provisional/inferred code, 3 never inferred, 2 inferred data, 1 forced or inferred padding)
    unsigned sector_remaining = 0;
    for (size_t block = 0; block < targets->blocks; block++) {
        size_t first = block * CAMP_TARGET_BLOCK, end = first + CAMP_TARGET_BLOCK;
        if (end > un->n) end = un->n;
        unsigned weight = 0;
        for (size_t i = first; i < end; i++) {
            unsigned value = target_byte(un, i);
            weight += value;
            cause[value]++;
            sector_remaining += value != 0;
            content += value != 0 || (un->u[i] & ~DP_CORE_FORCED);
        }
        targets->weight[block] = (uint16_t)weight;
        if (end % CAMP_TARGET_SECTOR == 0 || end == un->n) {
            TargetSector *sector = &targets->sectors[target_sector(block + 1)];
            if (sector_remaining < sector->remaining) { sector->misses = 0; sector->tried = 0; }
            sector->remaining = sector_remaining;
            remaining += sector_remaining;
            sector_remaining = 0;
        }
    }
    unsigned every = !remaining ? 0 : remaining <= content / 5 ? 2 : remaining <= content / 2 ? 4 : 8;
    for (unsigned k = targets->idle_runs / 8; every && k && every < 64; k--) every *= 2;   // targeting that finds nothing costs cores: back off, never stop
    if (every != targets->every || remaining != targets->logged)
        note("unresolved %zu bytes (provisional code %zu, never inferred %zu, inferred data %zu, forced/padding %zu), a target every %u launches\n",
                remaining, cause[4], cause[3], cause[2], cause[1], every);
    targets->logged = remaining;
    targets->every = every;
}

static void consider_target(const Targets *targets, Task *task, size_t block,
                            uint64_t distance, double evidence) {
    if (!targets->weight[block] || distance > targets->radius) return;
    const TargetSector *sector = &targets->sectors[target_sector(block + 1)];
    if (sector->active || (sector->misses >= CAMP_TARGET_LIMIT(targets->every) && !(distance * 2 + 1 < sector->tried))) return;
    double value = evidence * (32.0 + targets->weight[block]) /
        ((1.0 + (double)distance / CAMP_TARGET_BLOCK) * (1.0 + sector->misses));
    if (value > task->target_value) {
        task->target = block + 1;
        task->target_value = value;
        task->target_dist = distance;
    }
}

static void rank_target(const Targets *targets, const char *index_dir, Task *task) {
    task->index_pad = 0;
    task->table_aim = 0;
    task->target = 0;
    task->target_value = 0;
    task->target_dist = 0;
    // The writer uses <run>-<snapshot filename>.access in the shared index.
    const char *name = strrchr(task->snap, '/');
    if (!name || name - task->snap < 7 || strncmp(name - 6, "/snaps", 6)) return;
    const char *run = name - 6, *start = run;
    while (start > task->snap && start[-1] != '/') start--;
    char index[1500];
    if (snprintf(index, sizeof index, "%s/%.*s-%s.access", index_dir,
                 (int)(run - start), start, name + 1) >= (int)sizeof index) return;
    FILE *f = fopen(index, "r");
    if (!f) return;
    char *line = NULL;
    size_t capacity = 0;
    unsigned long long score, low, high;
    int matches = read_snapshot_header(f, &line, &capacity, &score);
    if (matches && strcmp(line, task->snap)) {
        char *absolute = realpath(task->snap, NULL);
        matches = absolute && !strcmp(line, absolute);
        free(absolute);
    }
    if (matches) {
        const size_t limit = targets->bytes;
        const int gb = !strcmp(plat->id, "gb") || !strcmp(plat->id, "gbc");
        size_t previous = limit;
        unsigned long long age;
        while (read_snapshot_interval_age(f, &line, &capacity, &low, &high, &age) && low < limit) {
            // an access made just before the snapshot says the game is about to go there: worth up to 2x
            const double fresh = age == ~0ull ? 1.0 : 1.0 + 1.0 / (1.0 + (double)age / 600.0);
            if (high >= limit) high = limit - 1;
            size_t first = low > targets->radius ? low - targets->radius : 0;
            size_t last = targets->radius < limit - high ? high + targets->radius : limit - 1;
            for (size_t block = first / CAMP_TARGET_BLOCK; block <= last / CAMP_TARGET_BLOCK; block++) {
                size_t start_byte = block * CAMP_TARGET_BLOCK;
                size_t end_byte = start_byte + CAMP_TARGET_BLOCK - 1;
                if (gb && (end_byte / 0x4000 < low / 0x4000 || start_byte / 0x4000 > high / 0x4000))
                    continue;
                uint64_t distance = interval_distance(start_byte, end_byte, low, high);
                consider_target(targets, task, block, distance, fresh);
                // Both gap edges were touched in the same snapshot window.
                if (previous < start_byte && end_byte < low &&
                    low - previous <= 2 * targets->radius &&
                    (!gb || previous / 0x4000 == low / 0x4000)) {
                    uint64_t left = start_byte - previous;
                    consider_target(targets, task, block, left > distance ? left : distance, 2.0 * fresh);
                }
            }
            previous = high;
        }
        if (task->target) {
            TargetRead before = {0}, after = {0};
            size_t start_byte = (task->target - 1) * CAMP_TARGET_BLOCK;
            size_t end_byte = start_byte + CAMP_TARGET_BLOCK - 1;
            read_target_edges(f, &line, &capacity, start_byte, end_byte, gb, &before, &after);
            if (same_reader(&before, &after) && start_byte - before.offset <= targets->radius &&
                after.offset - end_byte <= targets->radius)
                task->target_value *= 1.5;
            // Small holes otherwise lose to mostly empty blocks. Keep the
            // existing quota, sector eviction and failed-attempt backoff.
            while (line && (*line == 'H' || *line == 'I' || *line == 'J')) {
                int branch = *line == 'J', domain = branch || *line == 'I';
                // "I"/"J": key reader load addr cell lo hi value follow pad; "H": key reader stride
                unsigned long long v[10] = {0};
                const int valid = domain ? record_fields(line + 1, v, 10, 0x21Fu) == 10 &&
                                               v[2] < limit && v[5] < v[7] && v[7] < v[6] && v[6] <= 255 && v[8] < (branch ? 128u : 32u)
                                         : record_fields(line + 1, v, 3, 3u) == 3;
                const unsigned long long k = v[0], reader = v[1];
                const unsigned follow = domain ? (unsigned)v[8] : 0, pad = domain ? (unsigned)v[9] : 0;
                if (valid && k < limit && reader < limit && target_byte(targets->coverage, k)) {
                    double old = task->target_value;
                    consider_target(targets, task, k / CAMP_TARGET_BLOCK, 0,
                                    branch ? 20.0 : domain ? (follow ? 18.0 : 24.0) : 16.0);
                    if (task->target_value > old) {
                        task->table_aim = k + 1;
                        task->index_pad = pad;
                    }
                }
                if (getline(&line, &capacity, f) <= 0) break;
            }
        }
    }
    free(line);
    fclose(f);
}

static void refresh_target_tasks(Targets *targets, Stack *stack, const char *index_dir, size_t budget) {
    if (!targets->every || !stack->nt) return;
    if (targets->cursor >= stack->nt) targets->cursor = 0;
    for (size_t n = 0; n < stack->nt && budget; n++) {
        Task *t = &stack->tk[targets->cursor++];
        if (targets->cursor == stack->nt) targets->cursor = 0;
        if (t->done || t->pid || !t->snap[0] || stack->sibling[t->movie]) continue;
        rank_target(targets, index_dir, t);
        budget--;
    }
}

static void validate_targets(const Targets *targets, Stack *stack) {
    for (size_t i = 0; i < stack->nt; i++) {
        Task *t = &stack->tk[i];
        if (!t->target_value || !t->target || t->pid || t->done) continue;
        if (!targets->weight[t->target - 1] ||
            (t->table_aim && !target_byte(targets->coverage, t->table_aim - 1))) t->target_value = 0;
    }
}

static size_t task_target_offset(const Task *task) {
    return task->table_aim ? task->table_aim - 1 : (task->target - 1) * CAMP_TARGET_BLOCK;
}

static void release_target(Targets *targets, const Union *un, const Task *task, int finished) {
    if (!task->targeting) return;
    size_t index = target_sector(task->target);
    TargetSector *sector = &targets->sectors[index];
    sector->active = 0;
    if (!finished) return;
    unsigned remaining = target_sector_remaining(un, index);
    if (remaining < task->target_remaining) { sector->misses = 0; sector->tried = 0; }
    else sector->misses++;
    sector->remaining = remaining;
    if (task->gain) targets->idle_runs = 0; else targets->idle_runs++;
    // "used": the run started for this hole resolved something in its sector ("table": it was aimed at a named entry)
    dp_trace("target", "\"offset\":%zu,\"table\":%s,\"before\":%u,\"after\":%u,\"used\":%s,\"gain\":%zu",
             task_target_offset(task), task->table_aim ? "true" : "false", task->target_remaining, remaining,
             remaining < task->target_remaining ? "true" : "false", (size_t)task->gain);
    note("target 0x%zx: %u -> %u unresolved bytes in sector, %u misses (run gained %zu bytes anywhere; control: %u of %u untargeted runs gained)\n",
            task_target_offset(task), task->target_remaining, remaining, sector->misses, (size_t)task->gain, targets->plain_gained, targets->plain_runs);
}

// Live merge thread: folds each running child's live flags into the unions off the supervisor/window thread
// (decompression and the 28 MB ORs no longer stall the blit).  A file is read again only when its mtime moved.
typedef struct {
    int on, gen, cur, started; pid_t pid; int padfd;
    Task display;
    char live[1100], padf[1100], sdir[1250], log[1300], name[300];
    char **snaps; time_t *mt; size_t ns, cap; time_t listed;
    LiveFrame lf; uint64_t f0; double t0, emu, ui; int ticks;
    char origin[1400]; unsigned long long origin_frame; int mute, quick, paused; uint32_t steps, replays; uint32_t load_seq;
    uint32_t save_seq; char quickp[1300]; time_t msg_t; char msg[40];   // quick: restart from the quick save
    int saving; long long saving_from;   // F5 asked for, and the stamp the quick save had then
    int seed_save;   // a quick save was just written: the campaign takes a copy as a starting state
    int loading; time_t loading_t;       // a snapshot asked for, waiting for the child's <pad file>.ack
    int from_state, refused;   // the child was started on a state, and the machine would not take it
} Player;
static pthread_mutex_t play_live_mu = PTHREAD_MUTEX_INITIALIZER;
static Player g_pl = { .padfd = -1 };
static unsigned play_frame_ns(void) {   // the console's, as the child wrote it
    static unsigned ns;
    char rp[1400]; snprintf(rp, sizeof rp, "%s.rate", g_pl.padf);
    FILE *f = fopen(rp, "r"); unsigned v = 0;
    if (f) { if (fscanf(f, "%u", &v) == 1 && v) ns = v; fclose(f); }
    return ns ? ns : 16666667u;
}
static int play_log_says(const char *what) {
    FILE *f = fopen(g_pl.log, "r"); if (!f) return 0;
    char line[2048]; int found = 0;
    while (!found && fgets(line, sizeof line, f)) found = strstr(line, what) != NULL;
    fclose(f);
    return found;
}
static long long play_save_stamp(void) {
    struct stat st;
    return g_pl.quickp[0] && !stat(g_pl.quickp, &st) && st.st_size > 0 ? (long long)DP_MTIME_NS(st) : 0;
}

// Page Up/Down: the pinned square moves to the previous or next one (the map without a mouse).
static void map_page(int step) {
    size_t lo = 0, hi = 0;
    for (int y = 0; y < g_mapv.side && !hi; y++)   // the first square drawn gives the size of all of them
        for (int x = 0; x < g_mapv.side; x++)
            if (dp_canvas_covmap_hit(g_mapv.n, 0x4000, g_mapv.side, g_mapv.side, x, y, &lo, &hi)) break;
    const size_t size = hi - lo, n = g_mapv.n;
    if (!size || !n) return;
    const size_t count = (n + size - 1) / size;
    size_t at = g_mapv.hi ? g_mapv.lo / size : step > 0 ? count - 1 : 0;
    at = (at + count + (size_t)(ptrdiff_t)step) % count;
    g_mapv.lo = at * size; g_mapv.hi = g_mapv.lo + size < n ? g_mapv.lo + size : n;
}

// A click on a running session asks its worker for the state of now; the latest snapshot serves when none comes.
static struct { char dir[1100]; unsigned want; double until; unsigned long long frame; } g_ask;   // frame: shown at the click
static int play_fallback(const Task *t) {
    const char *why = NULL;
    if (task_state(t, g_pl.origin, sizeof g_pl.origin, &g_pl.origin_frame, NULL, &why)) return 1;
    if (why) note("play: this worker's states are refused: %s\n", why);
    else note("play: no snapshot yet for this worker\n");
    return 0;
}
// test control: "refused" or "fork" force the two cases a campaign cannot provoke at will
static int play_test(const char *what) { const char *v = getenv("DEEPEEL_TEST_ASK"); return v && !strcmp(v, what); }
static int play_asked(void) {   // 1: g_pl.origin is ready
    if (!g_ask.until) return 0;
    for (size_t i = 0; i < play_count; i++) {
        const Task *t = play_hits[i].task;
        if (strcmp(t->dir, g_ask.dir)) continue;
        DpLiveBuffer *b = t->screen;
        if (b && __atomic_load_n(&b->got, __ATOMIC_ACQUIRE) == g_ask.want) {
            g_ask.until = 0;
            if (snprintf(g_pl.origin, sizeof g_pl.origin, "%s.state", t->lfr) >= (int)sizeof g_pl.origin) return play_fallback(t);
            const char *why = play_test("refused") ? "test" : state_id_refusal(g_pl.origin, NULL, NULL);
            if (why) { note("play: the worker's state of now is refused: %s\n", why); return play_fallback(t); }
            g_pl.origin_frame = b->state_frame;
            return 1;
        }
        if (b && !t->done && dp_trace_ms() < g_ask.until) return 0;
        g_ask.until = 0;
        note("play: the worker gave no state of now, using its latest snapshot\n");
        return play_fallback(t);
    }
    g_ask.until = 0;
    note("play: the worker left the window\n");
    return 0;
}

// Only use states belonging to the selected task. The worker keeps running.
static int play_select(int x, int y, const Movie *mv, size_t nm) {
    g_pl.origin[0] = 0;
    size_t lo, hi;
    if (dp_canvas_covmap_hit(g_mapv.n, 0x4000, g_mapv.side, g_mapv.side, x - g_mapv.x, y - g_mapv.y, &lo, &hi)) {
        const int same = lo == g_mapv.lo && hi == g_mapv.hi;   // clicked again: unpinned
        g_mapv.lo = same ? 0 : lo; g_mapv.hi = same ? 0 : hi;
        return 0;
    }
    if (x >= g_play_btn_x && x < g_play_btn_x + 26 && y >= g_play_btn_y && y < g_play_btn_y + 16) return 1;
    for (size_t i = 0; i < play_count; i++) {
        const PlayHit *r = &play_hits[i];
        if (x < r->x || x >= r->x + r->w || y < r->y || y >= r->y + r->h) continue;
        const Task *t = r->task;
        if ((size_t)t->movie < nm && mv[t->movie].rom[0]) {
            note("play: this worker uses another ROM version\n");
            return 0;
        }
        g_ask.until = 0;   // a new click cancels the previous request
        g_ask.frame = 0;
        const int forking = !t->done && (play_test("fork") || !strcmp(t->ph, "fork"));
        if (forking) note("play: this worker follows forks, which show no image; using its latest snapshot\n");
        if (t->screen && !t->done && !forking) {   // a session publishes frames: ask for its state of now
            snprintf(g_ask.dir, sizeof g_ask.dir, "%s", t->dir);
            g_ask.want = __atomic_add_fetch(&t->screen->want, 1, __ATOMIC_ACQ_REL);
            g_ask.until = dp_trace_ms() + 2000;
            g_ask.frame = __atomic_load_n(&t->screen->frame, __ATOMIC_RELAXED);
            return 0;
        }
        return play_fallback(t);
    }
    return 0;
}
typedef struct { Task *tk; const Stack *stk; Union *un, *other; const Movie *mv; size_t nm; _Atomic int stop; int other_new; pthread_mutex_t tasks; } LiveMerge;
static void *live_merge_main(void *arg) {
    LiveMerge *m = arg;
    while (!m->stop) {
        // A task can move during compaction. Keep its identity stable until
        // the delta has been credited, including the last delta before reap.
        const double wait0 = dp_trace_ms();
        pthread_mutex_lock(&m->tasks);
        dp_trace_span("wait_tasks_merge", wait0, 1.0);
        for (size_t i = 0; i < m->stk->nt && !m->stop; i++) {
            Task *t = &m->tk[i];
            if (!running_task(t) || getenv("DEEPEEL_NO_LIVE_MERGE")) continue;   // test control: every delta arrives at the end
            struct stat ls; if (stat(t->live, &ls)) continue;
            long long st = DP_MTIME_NS(ls);
            if (st == t->live_stamp) continue;
            int sib = (size_t)t->movie < m->nm && m->mv[t->movie].rom[0];
            const double t0 = dp_trace_ms();
            const size_t a = credit_task(sib ? &m->other[t->movie] : m->un, t, t->live);
            dp_trace("merge", "\"pid\":%d,\"file_bytes\":%lld,\"added\":%zu,\"ms\":%.3f,\"late\":0", (int)t->pid, (long long)ls.st_size, a, dp_trace_ms() - t0);
            t->live_stamp = st;
            if (a && sib) m->other_new = 1;
            pthread_mutex_unlock(&m->tasks);
            if (ls.st_size > 1024 * 1024) usleep(40000);
            pthread_mutex_lock(&m->tasks);
        }
        pthread_mutex_lock(&play_live_mu);
        if (g_pl.live[0]) {   // the player's discoveries count like any worker's
            struct stat ls;
            if (!stat(g_pl.live, &ls)) {
                static long long stamp; long long st = DP_MTIME_NS(ls);
                if (st != stamp) { stamp = st; credit_player(m->un, g_pl.live); }
            }
        }
        pthread_mutex_unlock(&play_live_mu);
        pthread_mutex_unlock(&m->tasks);
        for (int k = 0; k < 3 && !m->stop; k++) usleep(100000);
    }
    return NULL;
}
// `<outdir>/<name>.state`: which deepeel wrote the coverage and whether the campaign reached its end
static void write_state(const char *outdir, const char *name, const char *status, size_t rom_size, unsigned long long refused, unsigned long long on_disk) {
    char p[1300];
    snprintf(p, sizeof p, "%s/%s.state", outdir, name);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "version %s\nstatus %s\nrom_size %zu\nrefused %llu\non_disk %llu\n", DEEPEEL_VERSION, status, rom_size, refused, on_disk);
    fclose(f);
}

// What a previous run left in outdir: 1 = finished by this very version (nothing to run), 0 = run the campaign.
// Same version cut short: the saved stack resumes it. Another version: the stack is set aside, so every film and fork
// is explored again by the new code, over the coverage already found.
int dp_auto_state(const char *outdir, const char *name) {
    char p[1300], line[128], ver[64] = "", st[64] = "";
    snprintf(p, sizeof p, "%s/%s.state", outdir, name);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) { sscanf(line, "version %63s", ver); sscanf(line, "status %63s", st); }
    fclose(f);
    if (!strcmp(ver, DEEPEEL_VERSION)) return !strcmp(st, "complete");
    char from[1300], to[1400];
    snprintf(from, sizeof from, "%s/stack.tsv", outdir);
    snprintf(to, sizeof to, "%s/stack.tsv.%s", outdir, ver[0] ? ver : "unknown");
    if (!rename(from, to)) note("coverage written by deepeel %s, this is %s: exploring again (old stack kept as %s)\n", ver[0] ? ver : "?", DEEPEEL_VERSION, to);
    char over[1320], over_to[1420];   // its overflow goes with it
    snprintf(over, sizeof over, "%s.overflow", from);
    snprintf(over_to, sizeof over_to, "%s.overflow", to);
    rename(over, over_to);
    return 0;
}

// ---- the hands-on player: a second window, one machine the user plays with the keyboard or a USB pad ----
// The machine is a child like the others (a single random run, observed, its discoveries merged into the union), except that
// its pad is the player window's (--pad-file) and it runs at the real speed. The arrows on each side of the screen restart it
// from the previous or the next snapshot of the campaign (the first entry is the power-on state).
typedef struct { char *path; time_t mt; } SnapRef;   // mt: the game frame of the snapshot (s<frame>-<score>.state), the order the arrows walk
static int cmp_snapref(const void *a, const void *b) {
    const SnapRef *x = a, *y = b;
    if (x->mt != y->mt) return x->mt > y->mt ? 1 : -1;
    return strcmp(x->path, y->path);   // the same frame in several lineages: a fixed order, so next/previous never swap
}
// every snapshot file the campaign has made so far, oldest first; entry 0 is the power-on state
// The states of a task that plays another ROM version are marked at its launch: Play never walks into them.
static int snap_other_rom(const char *path) {
    char mark[1400];
    const char *end = strstr(path, "/snaps/");
    return end && snprintf(mark, sizeof mark, "%.*s/other-rom", (int)(end - path), path) < (int)sizeof mark && !access(mark, F_OK);
}
// The campaign whose heavy data sits in an overflow directory is named in its task directory.
static char g_overflow[1100], g_owner[PATH_MAX];
static int overflow_owner(const char *state) {   // 1: this campaign's, 0: another's, -1: not said
    char mark[1400], line[PATH_MAX + 2] = "";
    const char *end = strstr(state, "/snaps/");
    if (!end || snprintf(mark, sizeof mark, "%.*s/campaign", (int)(end - state), state) >= (int)sizeof mark) return -1;
    FILE *f = fopen(mark, "r");
    if (!f) return -1;
    if (!fgets(line, sizeof line, f)) line[0] = 0;
    fclose(f);
    line[strcspn(line, "\n")] = 0;
    return !strcmp(line, g_owner);
}
static void glob_escape(const char *in, char *out, size_t cap) {   // ROM names carry [!] and the like
    size_t n = 0;
    for (; *in && n + 3 < cap; in++) {
        if (strchr("*?[\\", *in)) out[n++] = '\\';
        out[n++] = *in;
    }
    out[n] = 0;
}
// states and shots (.png: a machine that saves portable snapshots), appended to `g`
static void glob_snaps(const char *base, const char *middle, glob_t *g, int *found) {
    static const char *const ext[2] = { "state", "png" };
    for (int i = 0; i < 2; i++) {
        char pat[2700];
        snprintf(pat, sizeof pat, "%s%s/snaps/*.%s", base, middle, ext[i]);
        if (!glob(pat, *found ? GLOB_APPEND : 0, NULL, g)) *found = 1;
    }
}
static void play_list(const char *outdir) {
    const double span0 = dp_trace_ms();
    char esc[2600];
    glob_t g; SnapRef *r = NULL; size_t n = 0;
    int found = 0;
    glob_escape(outdir, esc, sizeof esc);
    glob_snaps(esc, "/data/*", &g, &found);
    const size_t local_count = found ? g.gl_pathc : 0;
    if (g_overflow[0]) {   // the heavy data that went to the overflow disk
        glob_escape(g_overflow, esc, sizeof esc);
        glob_snaps(esc, "/*", &g, &found);
    }
    char pads[80] = "";   // what the player's machine has plugged, once it has said so
    if (g_pl.padf[0]) {
        char path[1400]; snprintf(path, sizeof path, "%s.pads", g_pl.padf);
        FILE *f = fopen(path, "r");
        if (f) { if (!fgets(pads, sizeof pads, f)) pads[0] = 0; fclose(f); }
        pads[strcspn(pads, "\n")] = 0;
    }
    unsigned refused = 0, unmarked = 0; const char *why = NULL;
    if (found) {
        r = calloc(g.gl_pathc ? g.gl_pathc : 1, sizeof *r);
        for (size_t i = 0; r && i < g.gl_pathc; i++) {
            if (snap_other_rom(g.gl_pathv[i])) continue;
            if (i >= local_count) {   // an overflow directory may serve several campaigns
                const int mine = overflow_owner(g.gl_pathv[i]);
                if (mine <= 0) { unmarked += mine < 0; continue; }
            }
            const size_t len = strlen(g.gl_pathv[i]);
            if (len > 8 && !strcmp(g.gl_pathv[i] + len - 8, ".tmp.png")) continue;
            const char *no = state_id_refusal(g.gl_pathv[i], pads[0] ? pads : NULL, NULL);
            if (no) { refused++; why = no; continue; }
            r[n].path = strdup(g.gl_pathv[i]);
            const char *b = strrchr(g.gl_pathv[i], '/'); r[n].mt = b && b[1] == 's' ? (time_t)strtoll(b + 2, NULL, 10) : 0;   // the game frame
            unsigned long long frame;
            if (b && sscanf(b + 1, "d%*u-%*u-%llu", &frame) == 1) r[n].mt = (time_t)frame;
            n++;
        }
        globfree(&g);
    }
    static unsigned said_refused, said_unmarked;
    if (refused > said_refused) { said_refused = refused; note("play: %u states not offered (%s)\n", refused, why); }
    if (unmarked > said_unmarked) { said_unmarked = unmarked; note("play: %u states of unmarked overflow directories not offered\n", unmarked); }
    if (r) qsort(r, n, sizeof *r, cmp_snapref);
    char *cur = g_pl.cur > 0 && (size_t)g_pl.cur < g_pl.ns ? strdup(g_pl.snaps[g_pl.cur]) : NULL;
    for (size_t i = 1; i < g_pl.ns; i++) free(g_pl.snaps[i]);
    if (g_pl.cap < n + 1) { g_pl.cap = n + 64; g_pl.snaps = realloc(g_pl.snaps, g_pl.cap * sizeof *g_pl.snaps); g_pl.mt = realloc(g_pl.mt, g_pl.cap * sizeof *g_pl.mt); }
    if (!g_pl.ns) { g_pl.snaps[0] = strdup(""); g_pl.mt[0] = 0; }
    g_pl.ns = n + 1;
    for (size_t i = 0; i < n; i++) { g_pl.snaps[i + 1] = r[i].path; g_pl.mt[i + 1] = r[i].mt; }
    if (cur) {   // the list grew behind the running snapshot: keep the index pointing at it
        g_pl.cur = 0;
        for (size_t i = 1; i < g_pl.ns; i++) if (!strcmp(g_pl.snaps[i], cur)) g_pl.cur = (int)i;
        free(cur);
    }
    free(r);
    g_pl.listed = time(NULL);
    dp_trace_span("play_list", span0, 1.0);
}
static void play_stop(Union *un) {
    const double span0 = dp_trace_ms();
    if (g_pl.pid > 0) { kill(-g_pl.pid, SIGKILL); waitpid(g_pl.pid, NULL, 0); g_pl.pid = 0; }   // nothing to save: its flags file has the discoveries, at once
    close_screen(&g_pl.display);
    g_pl.lf.source = NULL;
    pthread_mutex_lock(&play_live_mu);
    if (un && g_pl.live[0]) { credit_player(un, g_pl.live); unlink(g_pl.live); g_pl.live[0] = 0; }
    pthread_mutex_unlock(&play_live_mu);
    dp_trace_span("play_stop", span0, 1.0);
}
// the word of the pad file the child reads: mute, pause and the count of frame steps asked
static uint32_t play_flags(void) { return (uint32_t)g_pl.mute | (uint32_t)g_pl.paused << 1 | (g_pl.steps & 0xFFFFu) << 8 | g_pl.replays << 24; }
static void play_start(const char *exe, const char *rom, const char *outdir, int idx, Union *un) {
    const double span0 = dp_trace_ms();
    play_stop(un);
    g_pl.cur = idx; g_pl.t0 = 0; g_pl.emu = 0;
    g_pl.gen++;
    pthread_mutex_lock(&play_live_mu);
    snprintf(g_pl.live, sizeof g_pl.live, "%s/deepeel-%d-p%d.flags", dp_shm_dir(), (int)getpid(), g_pl.gen);
    pthread_mutex_unlock(&play_live_mu);
    snprintf(g_pl.display.lfr, sizeof g_pl.display.lfr, "%s/deepeel-%d-play.frame", dp_shm_dir(), (int)getpid());
    snprintf(g_pl.padf, sizeof g_pl.padf, "%s/deepeel-%d-play.pad", dp_shm_dir(), (int)getpid());
    snprintf(g_pl.sdir, sizeof g_pl.sdir, "%s/play/state%d", outdir, g_pl.gen);
    snprintf(g_pl.log, sizeof g_pl.log, "%s/play/log%d.txt", outdir, g_pl.gen);
    char pd[1300]; snprintf(pd, sizeof pd, "%s/play", outdir); mkdirs(pd); mkdirs(g_pl.sdir);
    if (g_pl.padfd < 0) g_pl.padfd = open(g_pl.padf, O_RDWR | O_CREAT | O_TRUNC, 0600);
    { uint32_t w3[4] = { 0, play_flags(), g_pl.save_seq, g_pl.load_seq }; if (g_pl.padfd >= 0 && pwrite(g_pl.padfd, w3, sizeof w3, 0) != (ssize_t)sizeof w3) {} }
    unlink(g_pl.display.lfr);
    char *av[96]; int n = 0;
#define A(x) av[n++] = (char *)(x)
    A(exe); PLAT_CLI(av, n); A(rom);
    A("--jobs"); A("1"); A("--max-total"); A(HUGE_STEPS); A("--queue-max"); A("64");
    A("--state-dir"); A(g_pl.sdir); A("--lean-state"); A("--no-frontier"); A("--spool-max"); A("268435456");
    A("--live-flags"); A(g_pl.live); A("--live-frame"); A(g_pl.display.lfr); A("--live-frame-ms"); A("16");
    char token[64];
    g_pl.display.screen = live_map(token, 1, &g_pl.display.screen_owner);
    if (g_pl.display.screen) { A("--live-buffer"); A(token); }
    A("--observe"); A("--no-closure"); A("--no-tas-ckpt"); A("--no-tas-jitter"); A("--fabricated-forced");
    A("--random"); A("1"); A("--no-infer"); A("--no-spec"); A("--no-start-attract");
    A("--pad-file"); A(g_pl.padf);
    snprintf(g_pl.quickp, sizeof g_pl.quickp, "%s/play/quick.state", outdir); setenv("DEEPEEL_PLAY_SAVE", g_pl.quickp, 1);
    { char recp[1300]; snprintf(recp, sizeof recp, "%s/play/session.rec", outdir); setenv("DEEPEEL_PLAY_RECORD", recp, 1); }
    g_pl.from_state = g_pl.quick || g_pl.origin[0] || g_pl.snaps[idx][0]; g_pl.refused = 0;
    if (g_pl.quick) { A("--from-state"); A(g_pl.quickp); }
    else if (g_pl.origin[0]) { A("--from-state"); A(g_pl.origin); }
    else if (g_pl.snaps[idx][0]) { A("--from-state"); A(g_pl.snaps[idx]); }
    for (int i = 0; i < g_nchild_args; i++) A(g_child_args[i]);
#undef A
    av[n] = NULL;
    tail_reset(g_pl.log, "play", 0);
    g_spawn_fg = 1; g_pl.pid = spawn(exe, av, g_pl.log); g_spawn_fg = 0;
    if (g_pl.pid < 0) g_pl.pid = 0;
    g_pl.msg[0] = 0;
    const char *b = g_pl.snaps[idx][0] ? strrchr(g_pl.snaps[idx], '/') : NULL;
    if (g_pl.snaps[idx][0]) snprintf(g_pl.name, sizeof g_pl.name, "snap %d/%zu  %s", idx, g_pl.ns - 1, b ? b + 1 : g_pl.snaps[idx]);
    else snprintf(g_pl.name, sizeof g_pl.name, "power-on");
    // what is about to be opened says when nothing tells how it was made
    const char *opened = g_pl.quick ? g_pl.quickp : g_pl.origin[0] ? g_pl.origin : g_pl.snaps[idx];
    DpStateId id = { 0 };
    const int unverified = opened[0] && !state_id_refusal(opened, NULL, &id) && !id.verified;
    if (g_pl.origin[0]) {   // a state older than the click says so
        if (g_ask.frame > g_pl.origin_frame) snprintf(g_pl.name, sizeof g_pl.name, "worker f%llu (asked f%llu)", g_pl.origin_frame, g_ask.frame);
        else snprintf(g_pl.name, sizeof g_pl.name, "worker f%llu", g_pl.origin_frame);
        g_ask.frame = 0;
    }
    if (unverified) note("play: this state does not say how it was made (older campaign or native scout): loaded unverified\n");
    else if (id.verified && strcmp(id.version, DEEPEEL_VERSION)) note("play: this state was written by deepeel %s\n", id.version);
    if (id.verified && id.emu[0] && strcmp(id.emu, "-")) note("play: this state comes from a movie replayed as %s\n", id.emu);
    g_pl.origin[0] = 0;
    g_pl.quick = 0;
    dp_trace_span("play_start", span0, 1.0);
}
// Another snapshot in the running machine: the path goes in <pad file>.load, a counter tells the child; no process is started or stopped.
// 0 when there is no running player to ask (the caller then starts one).
static int play_jump(const char *path, const char *label) {
    if (g_pl.pid <= 0 || g_pl.padfd < 0) return 0;
    char lp[1400], tmp[1410]; snprintf(lp, sizeof lp, "%s.load", g_pl.padf); snprintf(tmp, sizeof tmp, "%s.tmp", lp);
    FILE *f = fopen(tmp, "w"); if (!f) return 0;
    fprintf(f, "%s\n", path); fclose(f);
    if (rename(tmp, lp)) return 0;
    snprintf(lp, sizeof lp, "%s.ack", g_pl.padf); unlink(lp);
    g_pl.load_seq++; g_pl.loading = 1; g_pl.loading_t = time(NULL);
    g_pl.t0 = 0; g_pl.emu = 0;
    snprintf(g_pl.name, sizeof g_pl.name, "%s", label);
    return 1;
}
// one tick of the player window: the pad out, the arrows in, the child's last screen on the canvas
static void play_tick(const char *exe, const char *rom, const char *outdir, Union *un) {
    if (!g_pl.on) return;
    if (!g_pl.started) {
        play_list(outdir);
        int idx = 0;
        if (g_pl.origin[0]) for (size_t i = 1; i < g_pl.ns; i++)
            if (!strcmp(g_pl.origin, g_pl.snaps[i])) { idx = (int)i; break; }
        play_start(exe, rom, outdir, idx, un);
        g_pl.started = 1;
    }
    int btn = dp_playwin_button();
    if (dp_trace_on()) {   // the child answers through its files: the quick save it writes, the frames it publishes
        static long long saved;
        const long long stamp = play_save_stamp();
        if (stamp && stamp != saved) dp_trace("state_written", NULL);
        saved = stamp;
        if (btn) dp_trace("play_command", "\"button\":\"%s\",\"frame\":%llu", btn == 1 ? "load" : btn == 2 ? "save" : btn == 3 ? "mute" : btn == 4 ? "pause" : btn == 5 ? "step" : btn == 7 ? "replay" : "restart", (unsigned long long)g_pl.lf.frame);
    }
    if (btn == 3) g_pl.mute = !g_pl.mute;
    if (btn == 4) { g_pl.paused = !g_pl.paused; snprintf(g_pl.msg, sizeof g_pl.msg, g_pl.paused ? "paused" : "resumed"); g_pl.msg_t = time(NULL); }
    if (btn == 5) { g_pl.paused = 1; g_pl.steps++; snprintf(g_pl.msg, sizeof g_pl.msg, "frame step"); g_pl.msg_t = time(NULL); }
    if (btn == 7) { g_pl.replays++; snprintf(g_pl.msg, sizeof g_pl.msg, "replay"); g_pl.msg_t = time(NULL); }
    if (btn == 2) { g_pl.save_seq++; g_pl.saving = 1; g_pl.saving_from = play_save_stamp(); snprintf(g_pl.msg, sizeof g_pl.msg, "saving"); g_pl.msg_t = time(NULL); }
    if (g_pl.saving) {   // the child writes it aside then renames: a new stamp is a whole save, an old one is kept otherwise
        const long long stamp = play_save_stamp();
        const int late = time(NULL) - g_pl.msg_t >= 3;
        if ((stamp && stamp != g_pl.saving_from) || late) {
            snprintf(g_pl.msg, sizeof g_pl.msg, stamp && stamp != g_pl.saving_from ? "saved" : "not saved");
            g_pl.seed_save = stamp && stamp != g_pl.saving_from;
            g_pl.msg_t = time(NULL); g_pl.saving = 0;
        }
    }
    { uint32_t w3[4] = { dp_playwin_pad(), play_flags(), g_pl.save_seq, g_pl.load_seq }; if (g_pl.padfd >= 0 && pwrite(g_pl.padfd, w3, sizeof w3, 0) != (ssize_t)sizeof w3) {} }
    if (g_pl.loading) {
        char ap[1400]; unsigned seq = 0; int ok = 0, got = 0;
        snprintf(ap, sizeof ap, "%s.ack", g_pl.padf);
        FILE *af = fopen(ap, "r");
        if (af) { got = fscanf(af, "%u %d", &seq, &ok) == 2 && seq == g_pl.load_seq; fclose(af); }
        if (got || time(NULL) - g_pl.loading_t >= 3) {
            snprintf(g_pl.msg, sizeof g_pl.msg, got && ok ? "loaded" : "load failed");
            g_pl.msg_t = time(NULL); g_pl.loading = 0;
        }
    }
    if (btn == 1) {
        int loaded = 0; struct stat qs;
        const char *why = state_id_refusal(g_pl.quickp, NULL, NULL);
        if (stat(g_pl.quickp, &qs) || qs.st_size <= 0) snprintf(g_pl.msg, sizeof g_pl.msg, "no save yet");
        else if (why) { snprintf(g_pl.msg, sizeof g_pl.msg, "save refused"); note("play: quick save refused: %s\n", why); }
        else if (play_jump(g_pl.quickp, "quick save")) { loaded = 1; snprintf(g_pl.msg, sizeof g_pl.msg, "loading"); }
        else { const int keep = g_pl.cur; g_pl.quick = 1; play_start(exe, rom, outdir, keep, un); loaded = 1; snprintf(g_pl.name, sizeof g_pl.name, "quick save"); snprintf(g_pl.msg, sizeof g_pl.msg, "loading"); }
        g_pl.msg_t = time(NULL);
        if (loaded) return;
    }
    if (btn == 6) {   // back to the start: a fresh machine
        play_start(exe, rom, outdir, 0, un);
        g_pl.msg_t = time(NULL); snprintf(g_pl.msg, sizeof g_pl.msg, "power-on");
        return;
    }
    int arrow = dp_playwin_arrow();
    if (arrow && time(NULL) != g_pl.listed) play_list(outdir);   // a click before the first snapshot exists: look again now
    if (arrow && g_pl.ns > 1) {
        // the next (previous) game frame: snapshots of the same frame in other lineages are skipped, they would look like no move at all
        int idx = g_pl.cur; const time_t here = g_pl.mt[g_pl.cur];
        const int dir = arrow > 0 ? 1 : -1, every = arrow < -1 || arrow > 1;   // Shift walks the branches of a frame too
        for (size_t step = 0; step < g_pl.ns; step++) {
            idx += dir;
            if (idx < 0) idx = (int)g_pl.ns - 1; else if ((size_t)idx >= g_pl.ns) idx = 0;
            if (every || g_pl.mt[idx] != here) break;
        }
        const char *sp = g_pl.snaps[idx], *sb = sp[0] ? strrchr(sp, '/') : NULL; char label[300];
        if (sp[0]) snprintf(label, sizeof label, "snap %d/%zu  %s", idx, g_pl.ns - 1, sb ? sb + 1 : sp); else snprintf(label, sizeof label, "power-on");
        dp_trace("play_nav", "\"from\":%d,\"to\":%d,\"state\":\"%s\"", g_pl.cur, idx, sb ? sb + 1 : "");
        if (sp[0] && play_jump(sp, label)) g_pl.cur = idx;   // the running machine loads it: no process to stop and start
        else play_start(exe, rom, outdir, idx, un);          // power-on (a fresh machine), or no running player
        return;
    }
    int status = 0;
    if (g_pl.pid > 0 && waitpid(g_pl.pid, &status, WNOHANG) == g_pl.pid) {   // it ended by itself (a crash, a finished run)
        g_pl.pid = 0;
        if (g_pl.from_state && play_log_says(": not a state")) { g_pl.refused = 1; dp_trace("play_refused", NULL); }
    }
    const int ready = g_pl.pid > 0 && read_tile(&g_pl.display, &g_pl.lf) && g_pl.lf.px;
    if (ready && dp_trace_on()) {
        static uint64_t seen;
        if (g_pl.lf.frame != seen) dp_trace("play_image", "\"frame\":%llu", (unsigned long long)g_pl.lf.frame);
        seen = g_pl.lf.frame;
    }
    enum { AW = DP_PLAYWIN_ARROW_W, FOOT = DP_PLAYWIN_FOOT };
    int w = ready ? (int)g_pl.lf.w : 240, h = ready ? (int)g_pl.lf.h : 144;
    if (w < 240) w = 240;
    DpCanvas *c = dp_livewin_canvas(w + 2 * AW, h + FOOT, 0xff15151au, 1);
    if (!c) return;
    if (ready) dp_canvas_tile(c, AW, 0, w, h, g_pl.lf.px, (int)g_pl.lf.w, (int)g_pl.lf.h);
    else dp_canvas_text(c, AW, h / 2, g_pl.pid > 0 ? "Starting..." : g_pl.refused ? "State refused by this machine: Origin or another snapshot." : "Player stopped. Esc to return.", 1, 0xffffd060u);
    const int cy = h / 2;
    for (int i = 0; i < 10; i++) {   // the arrows: a triangle on each side, dim when there is nowhere to go
        const uint32_t col = g_pl.ns > 1 ? 0xff96c8ffu : 0xff505058u;
        dp_canvas_rect(c, 6 + i, cy - i, 1, 2 * i + 1, col);                              // left: the tip is on the left
        dp_canvas_rect(c, w + 2 * AW - 7 - i, cy - i, 1, 2 * i + 1, col);   // right: the tip is on the right
    }
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    const double now = ts.tv_sec + ts.tv_nsec * 1e-9;
    g_pl.ticks++;
    if (now - g_pl.t0 >= 0.5) {   // emulated frames per real second, and how often this window is redrawn
        if (g_pl.t0 > 0 && g_pl.lf.frame >= g_pl.f0) { g_pl.emu = (double)(g_pl.lf.frame - g_pl.f0) / (now - g_pl.t0); g_pl.ui = g_pl.ticks / (now - g_pl.t0); }
        g_pl.t0 = now; g_pl.f0 = g_pl.lf.frame; g_pl.ticks = 0;
    }
    char l[200], l2[200];
    snprintf(l, sizeof l, "%.22s", g_pl.name);
    snprintf(l2, sizeof l2, "f%llu %.1ffps x%.2f ui%.0f", (unsigned long long)g_pl.lf.frame, g_pl.emu, g_pl.emu * play_frame_ns() * 1e-9, g_pl.ui);
    dp_canvas_text(c, 2, h + 12, l2, 1, 0xff9fd89fu);
    {   // the buttons: load (a folder), save (a floppy), mute (a speaker, crossed out when muted)
        const int bx = c->w - 3 * DP_PLAYWIN_BTN_W, by = h + 1; const uint32_t ink = 0xffd8d8e0u, dim = 0xff70707cu;
        dp_canvas_rect(c, bx + 3, by + 3, 5, 2, ink); dp_canvas_rect(c, bx + 3, by + 5, 12, 6, ink);   // load
        dp_canvas_rect(c, bx + 5, by + 7, 8, 2, 0xff15151au);
        dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 3, by + 2, 11, 10, ink); dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 5, by + 2, 6, 4, 0xff15151au);   // save
        dp_canvas_rect(c, bx + DP_PLAYWIN_BTN_W + 5, by + 8, 7, 4, 0xff15151au);
        const int sx = bx + 2 * DP_PLAYWIN_BTN_W + 3; const uint32_t sc = g_pl.mute ? dim : ink;   // mute
        dp_canvas_rect(c, sx, by + 5, 3, 4, sc); dp_canvas_rect(c, sx + 3, by + 3, 2, 8, sc); dp_canvas_rect(c, sx + 5, by + 1, 2, 12, sc);
        if (g_pl.mute) for (int i = 0; i < 6; i++) { dp_canvas_rect(c, sx + 8 + i, by + 3 + i, 1, 1, 0xffff5050u); dp_canvas_rect(c, sx + 8 + i, by + 8 - i, 1, 1, 0xffff5050u); }
        else { dp_canvas_rect(c, sx + 9, by + 4, 1, 6, sc); dp_canvas_rect(c, sx + 12, by + 2, 1, 10, sc); }
    }
    if (g_pl.msg[0] && (g_pl.paused || time(NULL) - g_pl.msg_t < 3)) dp_canvas_text(c, 142, h + 2, g_pl.msg, 1, 0xffffd060u);
    dp_canvas_text(c, 2, h + 2, l, 1, 0xffc8c8d0u);
    dp_canvas_text(c, 2, h + 23, "Esc F5/F9 M mute P pause N step R replay", 1, 0xff96c8ffu);
    char title[160];
    snprintf(title, sizeof title, "deepeel - play | %s", campaign_phase);
    if (!dp_playwin_show(c, title)) g_stop = 1;
    if (!dp_playwin_open()) {
        dp_playwin_close();
        g_pl.on = g_pl.started = g_pl.paused = 0;
        play_stop(un);
    }
    dp_canvas_free(c);
}

// The machine this campaign builds, as its states describe it (state_id.h): platform profile, BIOS, machine options.
static void set_state_config(const char *platform) {
    char bios[1100] = "none", options[1024] = "";
    for (int c = 0; c < 3 && plat->cli[c]; c++) snprintf(options + strlen(options), sizeof options - strlen(options), " %s", plat->cli[c]);
    for (int i = 0; i < g_nchild_args; i++) {
        const char *a = g_child_args[i], *v = i + 1 < g_nchild_args ? g_child_args[i + 1] : "";
        if (!strcmp(a, "--bios")) {   // by content: a BIOS moved is the same, a BIOS replaced is not
            size_t n; uint8_t *b = read_rom(v, &n);
            if (b) { uint8_t h[20]; dp_sha1(b, n, h); for (int k = 0; k < 20; k++) sprintf(bios + 2 * k, "%02x", h[k]); free(b); }
            else snprintf(bios, sizeof bios, "%s", v);
            i++;
        } else if (!strcmp(a, "--bios-hle")) { snprintf(bios, sizeof bios, "hle:%s", v); i++; }
        else if (!strncmp(a, "--bios-hle=", 11)) snprintf(bios, sizeof bios, "hle:%s", a + 11);
        else if (!strcmp(a, "--entry") || !strcmp(a, "--load") || !strcmp(a, "--hle-boot") || !strcmp(a, "--card") || !strcmp(a, "--cpi") || !strcmp(a, "--ntsc")) {
            snprintf(options + strlen(options), sizeof options - strlen(options), " %s %s", a, v);
            i++;
        }
    }
    char config[2300];
    snprintf(config, sizeof config, "platform %s\nbios %s\noptions%s \nformat %u\n", platform, bios, options, plat->state_format);
    setenv(DP_STATE_CONFIG_ENV, config, 1);
}

int dp_auto_campaign(const char *exe, const char *platform, const char *rom, const char *overflow, size_t rom_size, const char *outdir, const char *name, const char *const *ids, size_t nids, const char *boot_profile) {
    if (boot_profile && (strcmp(platform, "neogeo") || nids != 1 || g_forced_movie || access(boot_profile, R_OK))) {
        note("--boot-profile requires a readable profile and a single Neo Geo --movie-id\n");
        return 2;
    }
    plat = dp_platform_find(platform);
    if (!plat || !plat->exts) { note("no campaign for platform %s\n", platform); return 2; }
    dp_log_clear(); tail_clear();
    if (!strcmp(platform, "dos")) {   // an LE program carries an MZ stub: its workers must not explore the stub
        static Plat le_plat;
        size_t n = 0;
        uint8_t *image = read_dos(rom, &n);
        const int le = image && dp_dos_is_le(image, n);
        free(image);
        if (le) { le_plat = *plat; le_plat.cli[1] = "explore-hle"; plat = &le_plat; }
        note("DOS mode: %s\n", le ? "flat LE" : "real mode MZ/COM");
    }
    // The coverage union is indexed by ROM bytes.  Its size is the program image's, known before any child runs for
    // every platform whose file is the image.  Neo Geo coverage indexes the assembled cartridge (a zip holds several
    // ROMs) and a Saturn disc is a container the image walk owns: those discover their size from the children.
    int guessed_size = 0;
    if (!rom_size && strcmp(platform, "neogeo") && strcmp(platform, "saturn")) {
        guessed_size = 1;
        struct stat sb;
        if (!stat(rom, &sb) && S_ISREG(sb.st_mode) && sb.st_size > 0) rom_size = (size_t)sb.st_size;
    }
    if (!strcmp(platform, "vectrex")) setenv("DEEPEEL_CART_INDEX", "1", 1);
    signal(SIGINT, on_int); signal(SIGTERM, on_int);
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN); if (ncpu < 1) ncpu = 1;
    long cap = ncpu > CAMP_SPARE_CPUS ? ncpu - CAMP_SPARE_CPUS : 1;   // one worker per core, all at the lowest priority
    if (!strcmp(platform, "saturn")) g_child_rss_cap = 3 * CAMP_CHILD_RSS_CAP;
    long wthreads = !strcmp(platform, "saturn") ? 2 : 1;   // host threads one worker of this platform occupies: it counts that many cores of the cap
    long cores = cap;
#ifdef __linux__
#ifndef _WIN32
    cpu_set_t affinity;
    if (!sched_getaffinity(0, sizeof affinity, &affinity) && CPU_COUNT(&affinity) < cores)
        cores = CPU_COUNT(&affinity);
#endif
#endif
    cap = cores / wthreads > 0 ? cores / wthreads : 1;
    const char *mode = getenv("DEEPEEL_SAT_TAS_ATTRACT");
    const int films_only = !strcmp(platform, "saturn") && mode && !strcmp(mode, "1");
    if (films_only) note("Saturn TAS + attract, then static inference\n");
    if (films_only) cap = 2;
    CpuSample cpu_sample = {0};
    double reaped_cpu = 0;

    uint64_t swap0 = swap_used(), swap_ref = swap0;   // swap_ref: the level growth is measured from
    char local[1100]; snprintf(local, sizeof local, "%s/data", outdir); mkdirs(local);
    {   // one campaign per output directory: a second one (or one still stopping) would write over the same children
        char lk[1200]; snprintf(lk, sizeof lk, "%s/lock", outdir);
        int fd = open(lk, O_RDWR | O_CREAT | O_CLOEXEC, 0666);   // held until this process exits
        if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) { note("another campaign is running (or still stopping) in %s\n", outdir); return 1; }
    }
    char index_dir[1200], live_inference[1200], final_inference[1200];
    snprintf(index_dir, sizeof index_dir, "%s/snapshot-index", outdir);
    snprintf(live_inference, sizeof live_inference, "%s/live-inference", local);
    snprintf(final_inference, sizeof final_inference, "%s/final", local);
    mkdirs(index_dir);
    if (overflow) mkdirs(overflow);
    {   // deepeel's coverage v1 lines with the CPU context its generator needs (NES bank, PCE MPR, SNES
        // flags and direct page): m0boy's instrumented runtimes append them as they run (m0_partial_cov.h), in every
        // child of this campaign; the build reads the same v1 format.
        char dir[PATH_MAX], ctx[PATH_MAX + 300];
        if (!getenv("M0_COVERAGE") && realpath(outdir, dir)) {
            snprintf(ctx, sizeof ctx, "%s/%s.ctx.cov", dir, name);
            setenv("M0_COVERAGE", ctx, 1);
        }
        // the children's RAM-copy records, which the merged union does not carry: the published coverage gets them back
        if (!getenv("DEEPEEL_RAM_LINES") && realpath(outdir, dir)) {
            snprintf(ctx, sizeof ctx, "%s/%s.ram.lines", dir, name);
            setenv("DEEPEEL_RAM_LINES", ctx, 1);
        }
    }
    if (plat->profile_opt) { char pp[1300]; g_prof = dp_profile_new(); prof_merge(outdir, "coverage"); snprintf(pp, sizeof pp, "%s/found", outdir); mkdirs(pp); prof_merge_found(outdir); }
    note("%s | %ld cpu (%ld per worker) -> up to %ld workers | RAM %llu MiB available | swap in use %llu MiB (never grown) | disk local %llu GiB free%s%s\n",
            name, ncpu, wthreads, cap, (unsigned long long)(meminfo("MemAvailable:") >> 20), (unsigned long long)(swap0 >> 20),
            (unsigned long long)(free_bytes(local) >> 30), overflow ? ", overflow " : "", overflow ? overflow : "");
    const char *movie_stop = getenv("DEEPEEL_MOVIE_STOP_FRAME");
    if (movie_stop && (!*movie_stop || strspn(movie_stop, "0123456789") != strlen(movie_stop) ||
                       !strtoull(movie_stop, NULL, 10) || strtoull(movie_stop, NULL, 10) > UINT32_MAX)) {
        note("invalid DEEPEEL_MOVIE_STOP_FRAME\n");
        return 2;
    }
    Movie *mv; size_t nm = fetch_movies(exe, rom, &mv, ids, nids);
    if ((g_forced_movie && !nm) || (nids && !g_forced_movie && nm != nids)) {
        note("resolved %zu of %zu requested TASVideos films\n", nm, nids);
        free(mv);
        return 2;
    }
    note("%zu movie(s) for this ROM%s\n", nm, nm ? ", longest first" : " (no TAS: exploration from the power-on state only)");

    Union un = { .n = rom_size, .guessed = guessed_size };
    if (rom_size) {
        un.u = calloc(rom_size, 1);
        un.inf = calloc(rom_size, 1);
        un.prov = calloc(rom_size, 1);
    }
    Union *other = calloc(nm + 1, sizeof *other);   // per movie recorded on another ROM version: its coverage, on that ROM
    int other_new = 0; time_t t_xpose = 0;
#define SIBLING(t) ((size_t)(t)->movie < nm && mv[(t)->movie].rom[0])   // the group of a movie recorded on another ROM version
#define UNION_OF(t) (SIBLING(t) ? &other[(t)->movie] : &un)
    // the work stack, kept in <out>/stack.tsv; groups: the movies, then power-on
    const char **gname = calloc(nm + 1, sizeof *gname); uint8_t *gsib = calloc(nm + 1, 1);
    for (size_t m = 0; m < nm; m++) { gname[m] = mv[m].path; gsib[m] = mv[m].rom[0] != 0; }
    gname[nm] = "power-on";
    size_t splice_from = nm;   // the movie the power-on snapshots splice from: the longest on our ROM
    for (size_t m = 0; m < nm; m++) if (!mv[m].rom[0]) { splice_from = m; break; }
#define SPLICES(g) ((g) < nm || splice_from < nm)
    Stack stk;
    size_t stack_max = 2 * nm + 64 + CAMP_SNAPSHOT_TASKS;
    const char *max_override = getenv("DEEPEEL_STACK_MAX");   // test control: a full stack at will
    if (max_override && strtoul(max_override, NULL, 10) > nm + 1) stack_max = strtoul(max_override, NULL, 10);
    if (!stack_init(&stk, stack_max, nm + 1, gname, gsib)) { note("out of memory\n"); return 1; }
    Task *const tk = stk.tk;
    char stk_path[1200]; snprintf(stk_path, sizeof stk_path, "%s/%s", outdir, films_only ? "films.tsv" : "stack.tsv");
    snprintf(stk.spill, sizeof stk.spill, "%s.overflow", stk_path);
    for (int i = 0; i < g_nchild_args; i++) stk.spill_new |= !strcmp(g_child_args[i], "--unbounded");
    if (dp_trace_on()) stk.event = trace_task;
    char cb[1200]; snprintf(cb, sizeof cb, "%s/coverage.bin", outdir);
    size_t kept = merge_flags(&un, cb);   // a campaign run again in the same directory keeps what it had found
    un.from_load = kept;
    if (kept) note("%zu ROM bytes already known from %s\n", kept, cb);
    if (!strcmp(platform, "gb") || !strcmp(platform, "gbc")) {
        size_t image_n = 0;
        uint8_t *image = read_rom(rom, &image_n);
        if (image && image_n % 0x4000 == 0) {
            if (!un.n) {
                Union initial = { .u = calloc(image_n, 1), .n = image_n, .inf = calloc(image_n, 1), .prov = calloc(image_n, 1) };
                if (initial.u && initial.inf && initial.prov) un = initial;
                else { free(initial.u); free(initial.inf); free(initial.prov); }
            }
            if (un.n == image_n) {
                size_t padding = 0;
                un.fill = calloc(image_n, 1);
                for (size_t i = 0; i < image_n;) {
                    size_t end = i + 1;
                    while (end < image_n && image[end] == image[i]) end++;
                    if (dp_likely_padding(image + i, end - i)) {
                        if (un.fill) memset(un.fill + i, 1, end - i);
                        for (size_t k = i; k < end; k++)
                            if (!un.inf[k] && !un.u[k]) { un.inf[k] = DP_MAP_PAD; padding++; }
                    }
                    i = end;
                }
                note("initial ROM scan: %zu bytes of probable padding\n", padding);
            }
        }
        free(image);
    }
    take_partials(&un, rom, outdir, name, cb);
    Targets targets = { .radius = CAMP_TARGET_RADIUS };
    for (int i = 0; i + 1 < g_nchild_args; i++)
        if (!strcmp(g_child_args[i], "--snap-radius"))
            targets.radius = (unsigned)strtoul(g_child_args[i + 1], NULL, 0);
    const char *target_toggle = getenv("DEEPEEL_SNAP_TARGETS");
    stk.targets_enabled = !films_only && (!target_toggle || strcmp(target_toggle, "0"));
    refresh_target_map(&targets, &un, &stk);
    const size_t restored = stack_load(&stk, stk_path);
    stack_rescan(&stk);
    for (size_t m = 0; m < nm; m++) if (other[m].n == 0 && mv[m].rom[0]) {   // what other ROM versions showed in earlier runs
        const char *b = strrchr(mv[m].path, '/'); char p[1300]; snprintf(p, sizeof p, "%s/versions/%s.cov", outdir, b ? b + 1 : mv[m].path); merge_flags(&other[m], p);
    }
    if (!restored && !films_only) {
        const Task boot = { .kind = K_BOOT, .movie = (int)nm }, fork_ = { .kind = K_FORK, .movie = (int)nm };
        stack_push(&stk, &boot, NULL);    // attract from the power-on state, shown like a movie
        stack_push(&stk, &fork_, NULL);   // forks from the power-on state
        for (unsigned j = 0; j < CAMP_BOOT_RANDOM_TASKS; j++) { const Task t = { .kind = K_RANDOM, .movie = (int)nm, .first = j, .key = j }; stack_push(&stk, &t, NULL); }   // pad runs from power-on
        if (splice_from < nm) { const Task t = { .kind = K_SPLICE, .movie = (int)nm }; stack_push(&stk, &t, NULL); }
    }
    for (size_t m = 0; m < nm; m++) {   // every movie has its film task, also one found since the last run
        size_t i = 0; while (i < stk.nt && !(tk[i].kind == K_MOVIE && tk[i].movie == (int)m)) i++;
        if (i == stk.nt) stack_add(&stk, K_MOVIE, (int)m);
    }
    if (films_only && !restored) stack_add(&stk, K_BOOT, (int)nm);
    stack_refill(&stk);
    Account account = { 0 };
    if (restored) { size_t p = 0, d = 0; for (size_t i = 0; i < stk.nt; i++) { p += !tk[i].done; d += tk[i].done; } note("stack resumed: %zu items pending, %zu films already done\n", p, d); }
    unsigned deep = (unsigned)stk.launches;   // snapshots saved by pad runs
    int ram_wait = 0, ram_wait_said = 0;   // ram_wait: this tick left an item queued for lack of RAM (shown in the status line)
    size_t rss_light = CAMP_LIGHT_RSS, rss_heavy = CAMP_HEAVY_RSS, last_total = 0; Rss seen_light = { { 0 }, 0 }, seen_heavy = { { 0 }, 0 }; int no_gain = 0, forks_done = 0, failed = 0;
    write_state(outdir, name, "running", rom_size, 0, 0);   // a killed run never keeps the previous run's "complete"
    time_t t_start = time(NULL), t_log = 0, t_png = time(NULL), t_save = 0; uint32_t scr_w = 0, scr_h = 0; int win_on = !getenv("DEEPEEL_NO_WINDOW");
    char png[1200]; snprintf(png, sizeof png, "%s/%s.map.png", outdir, name);
    char rep_all[1200]; snprintf(rep_all, sizeof rep_all, "%s/movies.txt", outdir);
    FILE *repf = fopen(rep_all, "a");
    char snap_all[1200]; snprintf(snap_all, sizeof snap_all, "%s/snapshots.tsv", outdir);
    FILE *snapf = fopen(snap_all, "a");
    if (snapf && !ftell(snapf)) fprintf(snapf, "movie\tframe\tpass\tscore\tnew_bytes\ttechnique\tdepth\tcpu_secs\n");
    int stopping = 0; time_t last_shed = 0, stop_t = 0, grown_t = t_start; size_t grown_code = 0;

    Inference inference = {0};
    time_t last_target_scan = 0;
    const char *interval = getenv("DEEPEEL_INFER_EVERY");
    const unsigned long infer_every = films_only ? 0 : interval ? strtoul(interval, NULL, 10) : 60;
    time_t last_infer = t_start;
    uint64_t last_observed = 0;
    int map_dirty = 0;

    LiveMerge lm = { .tk = tk, .stk = &stk, .un = &un, .other = other, .mv = mv, .nm = nm };
    char scout_profile[1250];
    snprintf(scout_profile, sizeof scout_profile, "%s/scout-profile", local);
    Scout scout = { .state = !films_only && g_scout && plat->scout ? 0 : -1, .early = !strcmp(platform, "saturn") };
    if (scout.state == 0 && !strcmp(platform, "saturn")) {   // the workers hand the code they execute to the native build
        mkdirs(scout_profile);
        char *absolute = realpath(outdir, NULL);   // both kinds of build read one of these two directories
        setenv("DEEPEEL_SAT_CODE_DIR", absolute ? absolute : outdir, 1);
        free(absolute);
    }
    if (!strcmp(platform, "saturn")) {   // the game calls BIOS services (backup memory, system calls): the HLE ones by default
        int bios = 0;
        for (int i = 0; i < g_nchild_args; i++) bios |= !strncmp(g_child_args[i], "--bios", 6);
        if (!bios) {
            dp_auto_add_child_arg("--bios-hle");
            dp_auto_add_child_arg("auto");
            note("no --bios: using the HLE BIOS for the BIOS services (--bios-hle auto)\n");
        }
    }
    set_state_config(platform);
    if (!realpath(outdir, g_owner)) snprintf(g_owner, sizeof g_owner, "%s", outdir);
    snprintf(g_overflow, sizeof g_overflow, "%s", overflow ? overflow : "");
    for (int i = 0; i < g_nchild_args; i++) {   // the machine of the scout is the one of the explorer
        if (!strcmp(g_child_args[i], "--bios") && i + 1 < g_nchild_args) {
            char *bios = realpath(g_child_args[i + 1], NULL);
            if (bios) setenv("M0_SCOUT_BIOS", bios, 1);
            free(bios);
        } else if (!strcmp(g_child_args[i], "--cart-ram-4m")) setenv("M0_SCOUT_CART", "1", 1);
    }
    uint8_t *film_scouted = calloc(nm + 1, 1);
    const int scout_films = !scout.state && plat->scout == DP_SCOUT_FILMS && film_scouted;
    if (!scout.state && scout_replays(plat) && film_scouted)
        for (size_t i = 0; i < stk.nt; i++) if (tk[i].kind == K_MOVIE && (size_t)tk[i].movie < nm) film_scouted[tk[i].movie] = tk[i].done || mv[tk[i].movie].rom[0];
    if (!scout.state && scout_replays(plat) && film_scouted)
        for (size_t m = 0; m < nm; m++) scout.films += !film_scouted[m];
    int scout_reused = 0;
    if (!scout.state) {
        dp_scout_sig(&scout.sig, rom, plat->native_system, getenv(DP_STATE_CONFIG_ENV));
        char good[sizeof scout.bin];
        const char *why;
        size_t code;
        if (scout.sig.text[0] && dp_scout_reuse(&scout.sig, outdir, good, sizeof good, &code, &why)) {
            snprintf(scout.bin, sizeof scout.bin, "%s", good);
            scout.state = 2;
            scout.late = 1;
            scout.built_code = code;
            scout.built_t = t_start;
            scout_reused = 1;
            note("native scout reused from the previous run (%zu bytes of code, no build)\n", code);
        } else if (why) note("native scout of the previous run not reused: %s\n", why);
    }
    if (scout_films && !scout_reused) {
        scout_build(&scout, exe, rom, outdir, outdir, "start of the campaign");
    }
    pthread_t mp_th; int mp_on = pthread_create(&mp_th, NULL, map_render_main, &un) == 0;
    pthread_mutex_init(&lm.tasks, NULL);
    pthread_mutex_lock(&lm.tasks);
    pthread_t lm_th; int lm_on = pthread_create(&lm_th, NULL, live_merge_main, &lm) == 0;
    dp_core_read_cpu(&cpu_sample.idle, &cpu_sample.total);
    CampScript script;
    dp_script_load(&script);
    double last_present = 0;
    uint64_t traced_revision = 0;
    dp_trace("config", "\"cap\":%ld,\"cores\":%ld,\"ncpu\":%ld,\"queue\":%zu,\"window\":%d,\"window_ms\":%d,\"unbounded\":%d,"
             "\"ram_reserve_min\":%llu,\"ram_reserve_div\":%d,\"child_rss_cap\":%llu,\"light_rss\":%llu,\"heavy_rss\":%llu,\"infer_every_s\":%lu",
             cap, cores, ncpu, stk.max, win_on, CAMP_WINDOW_MS, stk.spill_new, (unsigned long long)CAMP_RAM_RESERVE_MIN, CAMP_RAM_RESERVE_DIV,
             (unsigned long long)g_child_rss_cap, (unsigned long long)CAMP_LIGHT_RSS, (unsigned long long)CAMP_HEAVY_RSS, infer_every);
    for (;;) {
        const double tick_t0 = mono_ms();
        double step_t0 = dp_trace_ms();
#define STEP(name) do { dp_trace_span(name, step_t0, 0.0); step_t0 = dp_trace_ms(); } while (0)
        // 1. reap
        const double cpu_before = reaped_cpu;
        int inferred = finish_inference(&inference, &un, 0, &reaped_cpu);
        if (scout.state == 3 && inference.pid <= 0) {
            scout.cost.build_cpu += reaped_cpu - cpu_before;
            if (inferred && !g_stop && !stopping) scout_build(&scout, exe, rom, outdir, scout_films ? outdir : scout_profile, "coverage exported");
            else scout.state = -1;
        }
        map_dirty |= inferred;
        stack_compact(&stk);
        stack_refill(&stk);
        int running = 0, paused = 0, run_kind[K_KINDS] = { 0 };
        static Task *gone[256]; size_t ngone = 0;
        for (size_t i = 0; i < stk.nt; i++) {
            Task *t = &tk[i];
            if (!running_task(t)) continue;
            size_t rss = proc_rss(t->pid); if (rss > t->rss_peak) t->rss_peak = rss;
            if (rss) { t->rss_sum += rss; t->rss_samples++; }
            int st; struct rusage ru; pid_t w = ngone < 256 ? wait4(t->pid, &st, WNOHANG, &ru) : 0;
            // The native runtime checks its deadline at frame boundaries.
            // A stalled guest may never reach the next one.
            if (!w && t->kind == K_SCOUT && !t->film && !t->over_t && time(NULL) - t->t0 >= CAMP_SCOUT_SECS + CAMP_SCOUT_GRACE) {
                t->over_t = time(NULL);
                kill(-t->pid, SIGKILL);
                note("scout deadline exceeded, stopping its process group\n");
            }
            if (!w && t->kind == K_SCOUT && time(NULL) - t->eaten >= 5) {
                t->eaten = time(NULL);
                const size_t found = eat_partial_file(&un, t->rep);
                t->gain += found; scout.found += found; map_dirty |= found > 0;
                collect_deep(&stk, t, t->film && SPLICES((size_t)t->movie), 1, &deep);
            }
            if (w != t->pid) { running++; paused += t->paused; run_kind[t->kind]++; continue; }
            close_screen(t);
            t->done = 1; t->paused = 0; read_phase(t);
            if (t->kind == K_SCOUT) {
                reaped_cpu += child_cpu(&ru);
                const size_t found = eat_partial_file(&un, t->rep);
                t->gain += found; scout.found += found; map_dirty |= found > 0;
                scout.cost.pass_cpu += child_cpu(&ru);
                scout.cost.bytes += t->gain;
                collect_deep(&stk, t, t->film && SPLICES((size_t)t->movie), 1, &deep);
                const int bad = !WIFEXITED(st) || WEXITSTATUS(st);
                if (t->film) {
                    note("native scout %s %s after %ld s, +%zu bytes of code, %d snapshots\n", bad ? "stopped in" : "played",
                         mv[t->movie].path, (long)(time(NULL) - t->t0), t->gain, t->collected);
                } else {
                    // a pass killed at its deadline is one dry pass among the others
                    if (bad) note("native scout interrupted or failed (see %s/log.txt)\n", t->dir);
                    else if (t->gain) note("scout done, +%zu bytes of code\n", t->gain);
                    if (t->gain) { scout.dry = 0; scout.early = 0; }
                    else if (!bad && scout_films && !scout.late) { if (scout.state == 2) scout.state = 0; }   // once more when the coverage levels off
                    else if (++scout.dry == CAMP_SCOUT_DRY)
                        note("%u native passes without new code, back to instrumented random runs until the next build\n", scout.dry);
                }
                unlink(t->lfr);
                continue;
            }
            t->cut = stopping || g_stop;
            const double cpu = child_cpu(&ru);
            reaped_cpu += cpu;
            rss_learn(t->kind == K_FORK ? &seen_heavy : &seen_light, t->kind == K_FORK ? &rss_heavy : &rss_light, task_rss(t));
            char sc[1250]; snprintf(sc, sizeof sc, "%s/state/coverage.bin", t->dir);
            const size_t gross = local_gain(t, un.n, sc);
            size_t a = credit_task(UNION_OF(t), t, sc); a += credit_task(UNION_OF(t), t, t->live);
            free(t->seen); t->seen = NULL;
            if (!is_film(t)) { scout.cost.inst_bytes += a; scout.cost.inst_cpu += cpu; }
            prof_merge(t->dir, "profile");
            if (UNION_OF(t) != &un && a) other_new = 1;
            int ok = WIFEXITED(st) && !WEXITSTATUS(st);
            if (!t->targeting && ok && !t->cut && (t->kind == K_FORK || t->kind == K_RANDOM)) { targets.plain_runs++; targets.plain_gained += t->gain > 0; }
            release_target(&targets, &un, t, ok && !t->cut && !t->over_t);
            const char *why = t->stopped_why ? t->stopped_why : t->cut ? "campaign stop" : ok ? "done" : WIFSIGNALED(st) ? "signal" : "exit error";
            if (t->over_t) account.capped++;
            else if (t->cut) account.stopped++;
            else if (ok) account.done++;
            else account.failed++;
            if (!ok && !t->over_t && !stopping && !g_stop) { failed++; note("child failed (%s %d), see %s\n", WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st), t->log); }
            if (is_film(t) && t->gain && !SIBLING(t)) no_gain = 0;
            if (t->kind != K_MOVIE) log_line("end %s #%d +%zu bytes", kind_word(t->kind), t->slot, t->gain);
            trace_end(t, why, &ru, cpu, gross, 0);
            if (t->kind == K_MOVIE) {
                char rl[400] = ""; FILE *rf = fopen(t->rep, "r"); if (rf) { if (!fgets(rl, sizeof rl, rf)) rl[0] = 0; fclose(rf); }
                size_t L = strlen(rl); if (L && rl[L - 1] == '\n') rl[L - 1] = 0;
                int stalled = strstr(rl, "stalled=1") != NULL; t->stalled = stalled;
                const int cut = strstr(rl, "interrupted=1") || (t->cut && !*rl);   // stopped before its end: played again at the next start
                note("movie %s %s [%s] +%zu bytes\n", mv[t->movie].path, stalled ? "STAGNATION (desynced or incompatible)" : cut ? "interrupted (replayed at the next start)" : *rl ? "done" : "NOT REPLAYED (see its log)", rl, t->gain);
                if (t->shot[0]) {   // <out>/summaries/<movie>.png: the replay at a glance
                    char sd[1300], dst[1500]; snprintf(sd, sizeof sd, "%s/summaries", outdir); mkdirs(sd);
                    const char *b = strrchr(mv[t->movie].path, '/'); snprintf(dst, sizeof dst, "%s/%s.png", sd, b ? b + 1 : mv[t->movie].path);
                    copy_file(t->shot, dst);
                }
                if (repf) { fprintf(repf, "%s\t%s\t%u\t%s\t%s\n", mv[t->movie].path, mv[t->movie].emu, mv[t->movie].frames, stalled ? "stagnation" : cut ? "interrupted" : !ok ? "failed" : *rl ? "ok" : "not replayed", rl); fflush(repf); }
            } else {
                if (t->kind == K_FORK) { forks_done++; no_gain = t->gain ? 0 : no_gain + 1; }
                if (snapf && t->kind != K_BOOT) { fprintf(snapf, "%s\t%u\t%u\t%zu\t%zu\t%s\t%u\t%.1f\n", gname[t->movie], t->frame, t->pass + 1, t->score, t->gain, t->kind == K_FORK ? "fork" : t->kind == K_SPLICE ? "splice" : t->kind == K_IDLE ? "idle" : "random", t->depth, cpu); fflush(snapf); }
                if (!films_only && !t->cut && (ok || t->kind == K_FORK)) stack_result(&stk, t, cpu, CAMP_BOOT_RANDOM_TASKS);
                if (is_pads(t)) collect_deep(&stk, t, SPLICES((size_t)t->movie), !SIBLING(t), &deep);   // also of a run cut short: its bytes are known now
            }
            char st_[1160]; snprintf(st_, sizeof st_, "%s.st", t->lfr); unlink(st_); unlink(t->lfr); snprintf(st_, sizeof st_, "%s.state", t->lfr); unlink(st_);
            { char id_[1600]; if (state_id_path(st_, id_, sizeof id_)) unlink(id_); }
            if (ok && !is_film(t) && !(t->kind == K_FORK && getenv("DEEPEEL_AUTO_KEEP"))) gone[ngone++] = t;   // test control: the forks keep their coverage files
        }
        if (ngone) {   // the merged coverage is on disk before a child's copy of it goes
            const double release0 = dp_trace_ms();
            saver_wait(1);
            const int released = save_union(&un, cb);
            dp_trace_span("release_save", release0, 1.0);
            if (released) for (size_t i = 0; i < ngone; i++) {
                static const char *const f[] = { "state/coverage.bin", "state/disc.bin", "state/cells.bin", "live.bin" };
                for (unsigned k = 0; k < 4; k++) { char p[1300]; snprintf(p, sizeof p, "%s/%s", gone[i]->dir, f[k]); unlink(p); }
                unlink(gone[i]->live);
            }
        }
        STEP("reap");
        // A replay publishes complete snapshots while running, including during shutdown.
        for (size_t i = 0, n0 = stk.nt; i < n0; i++) {
            Task *t = &tk[i];
            if (!films_only && t->kind == K_MOVIE) collect_movie(&stk, t, SPLICES((size_t)t->movie), !SIBLING(t));
        }

        STEP("collect");
        // 3. resources, then start what fits
        uint64_t avail = meminfo("MemAvailable:"), tot = meminfo("MemTotal:");
        const char *low = getenv("DEEPEEL_LOW_MEM_FILE");   // test control: no memory left while this file exists
        if (low && !access(low, F_OK)) avail = 0;
        uint64_t reserve = tot / CAMP_RAM_RESERVE_DIV > CAMP_RAM_RESERVE_MIN ? tot / CAMP_RAM_RESERVE_DIV : CAMP_RAM_RESERVE_MIN;
        // swapping counts only while memory is short, and once per rise: pages left in swap are not ours to wait for
        uint64_t sw = swap_used(); if (sw < swap_ref) swap_ref = sw;
        int swap_grew = sw > swap_ref + (128ull << 20);
        if (swap_grew) { swap_ref = sw; if (avail >= reserve) swap_grew = 0; }
        const char *base = bulk_base(local, overflow);
        uint64_t dfree = free_bytes(base);
        double io = io_pressure();
        if (dfree < HARD_MIN_FREE && !stopping) { note("disk full (%llu MiB free): clean stop, nothing is lost\n", (unsigned long long)(dfree >> 20)); stopping = 1; }
        if (dfree < SHED_FREE && dfree >= HARD_MIN_FREE && !stopping && time(NULL) - last_shed >= 90) {   // disk pressure: finish the child with the biggest spool (coverage merged at reap)
            size_t bi = (size_t)-1; uint64_t bs = 0;
            for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i]) && tk[i].kind == K_FORK) { uint64_t sp = proc_spool(tk[i].pid); if (sp > bs) { bs = sp; bi = i; } }
            if (bi != (size_t)-1) {
                kill(-tk[bi].pid, SIGCONT); kill(-tk[bi].pid, SIGINT); last_shed = time(NULL); tk[bi].stopped_why = "disk";
                note("disk %llu GiB free: %s (spool %llu MiB) stopped\n", (unsigned long long)(dfree >> 30), tk[bi].snap, (unsigned long long)(bs >> 20));
            }
        }
        // IO pressure (a slow disk under the forks' spools freezes the machine): one fork is stopped or resumed per tick
        if (io > CAMP_IO_PAUSE && run_kind[K_FORK] - paused > 1) {
            for (size_t i = stk.nt; i-- > 0;) if (running_task(&tk[i]) && tk[i].kind == K_FORK && !tk[i].paused) { kill(-tk[i].pid, SIGSTOP); tk[i].paused = 1; paused++; break; }
        } else if (paused && (io < CAMP_IO_RESUME || run_kind[K_FORK] == paused)) {
            for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i]) && tk[i].paused) { kill(-tk[i].pid, SIGCONT); tk[i].paused = 0; paused--; break; }
        }
        // Too many for the free cores, lastingly (the machine got busy with something else): one random run goes back
        // to the queue, every 30 s, so that the others keep their speed.
        static time_t over_since;
        if (running - paused <= cap + 1) over_since = 0; else if (!over_since) over_since = time(NULL);
        const int pressed = (avail < reserve / 2 || swap_grew) && running > 1;
        const int crowded = !stopping && !g_stop && over_since && time(NULL) - over_since >= 30;
        if (pressed || crowded) {   // memory or CPU pressure: reclaim one slot, re-run later
            if (crowded) over_since = 0;
            size_t v = (size_t)-1;
            // Preserve movies and productive runs. Within a class prefer
            // reclaiming the largest resident set, then the most recent start.
            int victim_rank = -1;
            for (size_t i = 0; i < stk.nt; i++) {
                Task *candidate = &tk[i];
                if (!running_task(candidate) || (!pressed && candidate->kind != K_RANDOM)) continue;
                int rank = !is_film(candidate) * 8 + !candidate->gain * 4 +
                           candidate->paused * 2 + (candidate->kind == K_FORK);
                if (rank > victim_rank || (rank == victim_rank &&
                    (candidate->rss_peak > tk[v].rss_peak ||
                     (candidate->rss_peak == tk[v].rss_peak && candidate->t0 > tk[v].t0)))) {
                    v = i;
                    victim_rank = rank;
                }
            }
            if (v != (size_t)-1) {
                Task *t = &tk[v];
                if (!pressed) note("more workers than free cores (%ld): a random run goes back to the queue\n", cap);
                else note("RAM %llu MiB available%s: %s %s killed, re-queued\n", (unsigned long long)(avail >> 20), swap_grew ? ", swap growing" : "", t->kind == K_MOVIE ? mv[t->movie].path : "exploration", t->snap);
                kill(-t->pid, SIGKILL);
                struct rusage usage;
                pid_t killed;
                do { killed = wait4(t->pid, NULL, 0, &usage); } while (killed < 0 && errno == EINTR);
                close_screen(t);
                if (killed > 0) reaped_cpu += child_cpu(&usage);
                t->done = 1;
                if (t->kind == K_SCOUT) { scout.state = -1; t->gain += eat_partial_file(&un, t->rep); unlink(t->lfr); }
                else {
                    char sc[1250]; snprintf(sc, sizeof sc, "%s/state/coverage.bin", t->dir);
                    const size_t gross = local_gain(t, un.n, sc);
                    credit_task(UNION_OF(t), t, sc); credit_task(UNION_OF(t), t, t->live);
                    free(t->seen); t->seen = NULL;
                    rss_learn(t->kind == K_FORK ? &seen_heavy : &seen_light, t->kind == K_FORK ? &rss_heavy : &rss_light, task_rss(t));
                    release_target(&targets, &un, t, 0);
                    const unsigned long long next = stk.next_uid;
                    stack_requeue(&stk, t, t->shrink);
                    account.killed++;
                    trace_end(t, pressed ? "killed: memory pressure" : "killed: more workers than cores", &usage, killed > 0 ? child_cpu(&usage) : 0, gross, next);
                }
                if (is_pads(t)) collect_deep(&stk, t, SPLICES((size_t)t->movie), !SIBLING(t), &deep);
                running--;
                run_kind[t->kind]--;
                paused -= t->paused;
                t->paused = 0;
            }
        }

        time_t tnow = time(NULL); uint64_t headroom = 0;   // memory the running children are still expected to take
        for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i])) {
            size_t cur = proc_rss(tk[i].pid), est = tk[i].kind == K_FORK ? rss_heavy : rss_light; if (cur < est) headroom += est - cur;
        }
        const long cpu_cap = films_only ? 2 : cpu_capacity(&cpu_sample, &stk, reaped_cpu, ncpu, cores, wthreads, inference.pid);
        const uint64_t inference_need = CAMP_LIGHT_RSS + 16 * (uint64_t)un.n;
        if (inference.pid > 0) {
            size_t rss = proc_rss(inference.pid);
            if (rss < inference_need) headroom += inference_need - rss;
        } else if (dp_trace_on() && infer_every && !g_stop && !stopping && un.n && un.revision != last_observed &&
                   tnow >= last_infer && (unsigned long)(tnow - last_infer) >= infer_every) {
            // A due inference: what holds it, once per change of reason.  The launch below applies the same tests.
            const char *why = swap_grew ? "swap" : dfree <= LOCAL_MIN_FREE / 2 ? "disk" : io >= CAMP_IO_PAUSE ? "io" :
                              avail <= reserve + headroom + inference_need ? "memory" : running - paused >= cpu_cap ? "cpu" : NULL;
            static const char *held; static double held_t;
            if (why != held) {
                if (why) { if (!held) held_t = dp_trace_ms(); dp_trace("inference", "\"what\":\"wait\",\"why\":\"%s\"", why); }
                else dp_trace("inference", "\"what\":\"released\",\"waited_ms\":%.0f", dp_trace_ms() - held_t);
                held = why;
            }
        }
        if (inference.pid <= 0 && infer_every && !g_stop && !stopping && un.n && !swap_grew &&
                   dfree > LOCAL_MIN_FREE / 2 && io < CAMP_IO_PAUSE &&
                   avail > reserve + headroom + inference_need &&
                   running - paused < cpu_cap && un.revision != last_observed) {
            const int due = tnow >= last_infer && (unsigned long)(tnow - last_infer) >= infer_every;
            const int draining = !running && stk.targets_enabled &&
                !stack_next(&stk, 1, FORK_CAP, FILM_CAP, 0, 0, NULL);
            if (due || draining) {
                last_infer = tnow;
                const double start0 = dp_trace_ms();
                start_inference(&inference, exe, rom, live_inference, &un, NULL);
                dp_trace_span("inference_start", start0, 1.0);
                if (inference.pid > 0) {
                    headroom += inference_need;
                    last_observed = un.revision;
                }
            }
        }
        const uint64_t committed = reserve + headroom;
        long ram_cap = running + (avail > committed ? (long)((avail - committed) / rss_light) : 0);
        if (!ram_cap) ram_cap = 1;
        cap = cpu_cap < ram_cap ? cpu_cap : ram_cap;
        long room = cap - (films_only ? running : running - paused) - (inference.pid > 0);
        ram_wait = ram_cap < cpu_cap && room <= 0;
        if (inferred || (!g_stop && !stopping && room > 0 && tnow - last_target_scan >= CAMP_TARGET_EVERY)) {
            refresh_target_map(&targets, &un, &stk);
            refresh_target_tasks(&targets, &stk, index_dir, CAMP_TARGET_BATCH);
            validate_targets(&targets, &stk);
            last_target_scan = tnow;
        }
        if (scout.state == 2 && !g_stop && !stopping && !swap_grew && dfree > LOCAL_MIN_FREE / 2) {
            for (size_t m = 0; m < nm && scout.films && room > 0 && run_kind[K_SCOUT] < FILM_CAP; m++) {
                if (film_scouted[m] || !scout_start(&stk, tk, &scout, exe, rom, base, outdir, &mv[m], (int)m)) continue;
                film_scouted[m] = 1; scout.films--; running++; run_kind[K_SCOUT]++; room--;
            }
            // Measure the marginal gain before repeating a native pass.
            if (!scout.films && scout_films && scout.found >= CAMP_SCOUT_FILMS_REBUILD) {   // wait for the running ones, then rebuild
                if (!run_kind[K_SCOUT]) scout_build(&scout, exe, rom, outdir, outdir, "new code from the scouts");
            } else {
                // A slot of its own: the instrumented workers hold theirs for minutes, and a ready scout runs what they
                // would take hours to reach.
                // The first one has that slot; the others take every free one but CAMP_SCOUT_SPARE, which stay
                // interpreted: they see what the game reads.
                const int scouts_max = (long)cap - CAMP_SCOUT_SPARE > 1 ? (int)(cap - CAMP_SCOUT_SPARE) : 1;
                while (scout.dry < CAMP_SCOUT_DRY && (!run_kind[K_SCOUT] || (room > 0 && run_kind[K_SCOUT] < scouts_max)) && avail > reserve + headroom &&
                       scout_start(&stk, tk, &scout, exe, rom, base, outdir, NULL, 0)) {
                    running++; run_kind[K_SCOUT]++; if (room > 0) room--;
                    headroom += rss_light;
                }
            }
        }
        STEP("resources");
        static int disk_said;
        if (!disk_said && !running && dfree <= LOCAL_MIN_FREE / 2) {   // never a silent campaign that does nothing
            disk_said = 1;
            note("nothing is started: %llu MiB free on the output disk, %llu MiB are needed (--out elsewhere, or free some)\n",
                 (unsigned long long)(dfree >> 20), (unsigned long long)((LOCAL_MIN_FREE / 2) >> 20));
        }
        if (room > 0) trace_refusal(swap_grew ? "swap growing" : dfree <= LOCAL_MIN_FREE / 2 ? "disk space" : NULL);
        for (; room > 0 && !g_stop && !stopping && !swap_grew && dfree > LOCAL_MIN_FREE / 2; room--) {
            const int forks_fit = avail > reserve + headroom + rss_heavy;   // no room for a fork: a lighter item takes the core
            const unsigned every = targets.every;
            const long target_cap = every && cap / every > 0 ? cap / every : 1;
            int targeted;
            // One interpreted random run stays beside the scouts: it records what the game reads, they do not.
            stk.hold_random = scout.state == 2 && scout.dry < CAMP_SCOUT_DRY && run_kind[K_RANDOM] >= 1;
            char start_state[1300]; snprintf(start_state, sizeof start_state, "%s/start.state", outdir);
            // ARM snapshots carry their pages across worker-local stores.
            const int has_start = !access(start_state, R_OK);
            static time_t awaited_since;
            if (!awaited_since) awaited_since = time(NULL);
            const char *wait_env = getenv("DEEPEEL_START_WAIT");   // test control: seconds, instead of 120
            stk.await_start = !has_start && run_kind[K_BOOT] > 0 && time(NULL) - awaited_since < (wait_env ? atoi(wait_env) : 120);   // never for ever
            // Before the first native build: a few random runs from power-on beside the attract, to get into the game;
            // none is started while it builds.  A machine this slow runs no fork: it would show nothing and find little.
            stk.boot_only = scout.early && (scout.state == 0 || scout.state == 1);
            if (stk.boot_only && running > 0 && (scout.state == 1 || run_kind[K_RANDOM] >= CAMP_PRE_RANDOM) && run_kind[K_BOOT] + run_kind[K_MOVIE]) { trace_refusal("waiting for the first native build"); break; }
            Task *t = stack_next(&stk, forks_fit && io < CAMP_IO_PAUSE && !paused && wthreads == 1, FORK_CAP, FILM_CAP,
                                 every, target_cap, &targeted);
            if (!t) { trace_refusal("nothing eligible"); break; }
            size_t need = t->kind == K_FORK ? rss_heavy : rss_light;
            // the films are the campaign's first evidence and are light: they only respect half the reserve, never the whole of it
            const uint64_t floor_ram = is_film(t) ? reserve / 2 : reserve;
            if (avail <= floor_ram + headroom + need) {
                // the reserve protects the machine, but a campaign that starts nothing observes nothing: one child always runs
                if (running > 0 || inference.pid > 0) { ram_wait = 1; trace_refusal("memory reserve"); break; }
                if (!ram_wait_said) { note("RAM %llu MiB available under the %llu MiB reserve: one child runs anyway, more wait\n", (unsigned long long)(avail >> 20), (unsigned long long)((floor_ram + headroom + need) >> 20)); ram_wait_said = 1; }
            }
            char id[64];
            for (;;) {   // a directory is never used twice: it holds snapshots the stack may still name
                snprintf(id, sizeof id, "%c%llu", " mxbrsi"[t->kind], stk.next_id++);
                snprintf(t->dir, sizeof t->dir, "%s/%s", base, id);
                char other_base[1250]; snprintf(other_base, sizeof other_base, "%s/%s", base == local && overflow ? overflow : local, id);
                if (access(t->dir, F_OK) && access(other_base, F_OK)) break;
            }
            mkdirs(t->dir);
            if (base != local) {
                char mark[1200]; snprintf(mark, sizeof mark, "%s/campaign", t->dir);
                FILE *o = fopen(mark, "w"); if (o) { fprintf(o, "%s\n", g_owner); fclose(o); }
            }
            if (SIBLING(t)) {
                char mark[1200]; snprintf(mark, sizeof mark, "%s/other-rom", t->dir);
                FILE *o = fopen(mark, "w"); if (o) fclose(o);
            }
            snprintf(t->live, sizeof t->live, "%s/deepeel-%d-%s.flags", dp_shm_dir(), (int)getpid(), id);
            snprintf(t->log, sizeof t->log, "%s/log.txt", t->dir);
            snprintf(t->rep, sizeof t->rep, "%s/report.txt", t->dir);
            char sdir[1250], snaps[1250], index_prefix[1300], flight_dir[512], spool_arg[32], queue_arg[32], first_arg[16], min_arg[16];
            {   // queued states by RAM, not by count: a Colour machine state is five times a monochrome one
                struct stat sb; static size_t state_bytes;
                if (t->snap[0] && !stat(t->snap, &sb) && sb.st_size > 0) state_bytes = (size_t)sb.st_size;
                size_t q = state_bytes ? (size_t)(CAMP_QUEUE_BYTES / state_bytes) : 400;
                if (q > CAMP_QUEUE_EXPLORE) q = CAMP_QUEUE_EXPLORE;
                q >>= t->shrink; if (q < CAMP_QUEUE_MIN) q = CAMP_QUEUE_MIN;
                snprintf(queue_arg, sizeof queue_arg, "%zu", q);
            }
            {   // disk budget per child: what is free beyond the shed line, shared by the workers, 2 GiB at least
                uint64_t fb = free_bytes(base), per = fb > SHED_FREE ? (fb - SHED_FREE) / (cap ? cap : 1) : 0;
                snprintf(spool_arg, sizeof spool_arg, "%llu", (unsigned long long)(per > CAMP_SPOOL_MIN ? per : CAMP_SPOOL_MIN));
            }
            snprintf(sdir, sizeof sdir, "%s/state", t->dir); snprintf(snaps, sizeof snaps, "%s/snaps", t->dir);
            snprintf(t->lfr, sizeof t->lfr, "%s/deepeel-%d-%s.frame", dp_shm_dir(), (int)getpid(), id);
            char *av[128]; int n = 0; char aim[24], index_pad[24];
#define A(x) av[n++] = (char *)(x)
            const char *av_rom = SIBLING(t) ? mv[t->movie].rom : rom;
            A(exe); PLAT_CLI(av, n); A(av_rom);
            A("--jobs"); A("1"); A("--max-total"); A(HUGE_STEPS); A("--queue-max"); A(queue_arg);   // RAM share of one child: the rest spills to its disk spool
            A("--state-dir"); A(sdir); A("--lean-state"); A("--no-frontier");
            char prof_path[1250]; if (plat->profile_opt) { snprintf(prof_path, sizeof prof_path, "%s/profile.%s", t->dir, plat->profile_ext); A(plat->profile_opt); A(prof_path); } A("--spool-max"); A(spool_arg);
            A("--live-flags"); A(t->live);
            char token[64];
            if (win_on) {
                A("--live-frame"); A(t->lfr); A("--live-frame-ms"); A(CAMP_STR(CAMP_LIVE_FRAME_MS));
                t->screen = getenv("DEEPEEL_NO_SHM") ? NULL : live_map(token, 1, &t->screen_owner);   // NO_SHM: the image file, as where there is no shared memory
                if (t->screen) { A("--live-buffer"); A(token); }
            }

            if (t->kind != K_FORK) { A("--observe"); A("--no-closure"); A("--no-tas-ckpt"); A("--no-tas-jitter"); }   // observation: no fork, no spool; what runs is recorded
            A("--fabricated-forced");   // a bank or event fork runs a state the game never reached: not an observation
            A("--random"); A("0");   // the campaign hands out the random runs: a platform's own default count is for a lone `explore`
            A("--no-infer"); A("--no-spec");   // inference uses the merged coverage
            if (films_only) { A("--no-event-probes"); A("--no-sessions"); }
            if (!films_only && (t->kind == K_MOVIE || is_pads(t)) && !SIBLING(t)) {
                snprintf(index_prefix, sizeof index_prefix, "%s/%s", index_dir, id);
                A("--snap-index"); A(index_prefix);
                A("--snap-window"); A(CAMP_STR(CAMP_SNAP_EVERY));
            }
            if (t->snap[0]) { A("--from-state"); A(t->snap); }
            if (t->kind == K_MOVIE) {   // the movie, then no input from its end state (the ending, the credits)
                if (seed_state(UNION_OF(t), sdir, 1)) A("--resume");
                A("--tas"); A(mv[t->movie].path); A("--no-start-attract");
                if (movie_stop) {
                    A("--save-frames"); A(movie_stop); A("--save-dir"); A(t->dir);
                }
                if (boot_profile) { A("--boot-profile"); A(boot_profile); }
                const char *flight_root = getenv("DEEPEEL_FLIGHT_DIR");
                if (flight_root && *flight_root) {
                    snprintf(flight_dir, sizeof flight_dir, "%s/%s", flight_root, id);
                    A("--flight-dir"); A(flight_dir);
                } else if (!getenv("DEEPEEL_FLIGHT_MB")) {
                    // Movie checkpoints are sufficient for coverage. Keep the
                    // per-instruction diagnostic recorder opt-in here.
                    A("--flight-mb"); A("0");
                }
                if (!films_only) { mkdirs(snaps); A("--snap-live"); A("--snap-every"); A(CAMP_STR(CAMP_SNAP_EVERY)); A("--snap-dir"); A(snaps); }
                if (SIBLING(t)) { A("--snap-window"); A(CAMP_STR(CAMP_SNAP_EVERY)); }
                A("--snap-radius"); A("128");
                if (!nids && !g_forced_movie) { A("--tas-stall"); A(CAMP_STR(CAMP_MOVIE_STALL)); }
                A("--tas-report"); A(t->rep);
                snprintf(t->shot, sizeof t->shot, "%s/summary.png", t->dir); A("--tas-summary"); A(t->shot);
                // identity printed on the picture: the source emulator is the TASVideos API's (resolved when the movie was listed)
                { const char *b = strrchr(mv[t->movie].path, '/'); A("--tas-name"); A(b ? b + 1 : mv[t->movie].path);
                  A("--tas-emu"); A(mv[t->movie].emu); b = strrchr(av_rom, '/'); A("--tas-rom"); A(b ? b + 1 : av_rom); }
                A("--attract-frames"); A(CAMP_STR(CAMP_ATTRACT_MAX)); A("--attract-min"); A(CAMP_STR(CAMP_POST_ATTRACT_MIN)); A("--attract-stall"); A(CAMP_STR(CAMP_POST_ATTRACT_STALL));
            } else if (t->kind == K_IDLE) {
                A("--attract-frames"); A(CAMP_STR(CAMP_IDLE_MAX));
                A("--attract-min"); A(CAMP_STR(CAMP_IDLE_MIN));
                A("--attract-stall"); A(CAMP_STR(CAMP_IDLE_STALL));
            } else if (t->kind == K_BOOT) {
                // Frame and stall limits bound this observation. Per-loop state hashes outgrow the child RSS cap.
                if (films_only) A("--no-exact-state");
                else if (!has_start) { A("--snap-first"); A(start_state); }
                A("--attract-frames"); A(CAMP_STR(CAMP_ATTRACT_MAX)); A("--attract-min"); A(CAMP_STR(CAMP_ATTRACT_MIN)); A("--attract-stall"); A(CAMP_STR(CAMP_ATTRACT_STALL));
            } else {
                A("--no-start-attract");
                if (targeted && t->target) { snprintf(aim, sizeof aim, "%zu", task_target_offset(t) + 1); A("--aim"); A(aim); }   // the child knows its hole
                if (targeted && t->index_pad && t->kind == K_RANDOM) {
                    snprintf(index_pad, sizeof index_pad, "%u", t->index_pad);
                    A("--index-pad"); A(index_pad);
                }
                if (seed_state(UNION_OF(t), sdir, t->kind == K_FORK)) A("--resume");
                if (is_pads(t)) {
                    snprintf(first_arg, sizeof first_arg, "%u", t->first);
                    A("--ram-mutate"); A("0");
                    A("--random"); A("1"); A("--random-first"); A(first_arg);
                    if (t->kind == K_SPLICE) {   // every run plays segments of the group's movie
                        A("--tas"); A(mv[(size_t)t->movie < nm ? (size_t)t->movie : splice_from].path); A("--random-movie"); A("1");
                    } else {
                        unsigned seed_class = t->snap[0] ? t->first % 4 : (t->first + t->pass) % 4;
                        if (!nm && (seed_class == 2 || seed_class == 0)) { A("--random-walk"); }
                        /* from power-on every run keeps Start: without it none gets past an intro to the title */
                        if (t->snap[0] && (seed_class < CAMP_RANDOM_NO_START || (!nm && seed_class == 2))) { A("--random-no-start"); A("1"); }
                        if (seed_class < CAMP_RANDOM_NO_SELECT) { A("--random-no-select"); A("1"); }
                    }
                    mkdirs(snaps); A("--snap-live"); A("--snap-every"); A(CAMP_STR(CAMP_SNAP_EVERY)); A("--snap-dir"); A(snaps); A("--snap-min"); A(CAMP_STR(CAMP_DEEP_MIN));
                    // A frame interrupt revisiting the same code every frame is
                    // not evidence of a stuck game. Use the actual gain timer.
                    if (!nm) {
                        A("--hot-visits"); A("0");
                        A("--snap-diverse"); A("--snap-radius"); A("128");
                    }
                    snprintf(min_arg, sizeof min_arg, "%u", !nm ? (t->snap[0] ? 1800u : 3600u) : CAMP_RANDOM_MIN);
                    A("--random-min"); A(min_arg); A("--random-stall"); A(CAMP_STR(CAMP_RANDOM_STALL));
                    A("--random-hold"); A(CAMP_STR(CAMP_RANDOM_HOLD));
                    if (!t->snap[0] && t->kind == K_RANDOM && has_start) { A("--from-state"); A(start_state); A("--tap-frames"); A("600"); }
                    A("--random-frames"); A(CAMP_STR(CAMP_RANDOM_MAX));
                    A("--random-patience"); A(CAMP_STR(CAMP_RANDOM_PATIENCE));
                } else {
                    A("--stall-time"); A(CAMP_STR(CAMP_EXPLORE_STALL_SECS));
                    if (CAMP_EXPLORE_MAX_SECS) { A("--max-time"); A(CAMP_STR(CAMP_EXPLORE_MAX_SECS)); }
                }
            }
            // Only cold, non-movie workers skip the BIOS. A splice uses the movie as a pad pool.
            char boot_dir[1300];
            if (!strcmp(platform, "saturn") && t->kind != K_MOVIE && !t->snap[0] && !(t->kind == K_RANDOM && has_start)) {
                snprintf(boot_dir, sizeof boot_dir, "%s/boot", outdir);
                A("--campaign-boot-cache"); A(boot_dir);
            }
            for (int i = 0; i < g_nchild_args; i++) A(g_child_args[i]);
#undef A
            av[n] = NULL;
            // the child applies the recorder's compatibility settings itself (src/core/tasopen.c): none may leak into it from ours
            unsetenv("DP_MD_GPGX_BUS");
            unsetenv("DP_MD_GENS"); unsetenv("DP_TAS_PAD_SHIFT"); unsetenv("DP_TAS_PAD_SHIFT_FROM"); unsetenv("DEEPEEL_TAS_RTCOFF");
            const double spawn0 = dp_trace_ms();
            t->t0 = tnow; t->slot = is_film(t) ? -1 : free_slot(tk, stk.nt); 
            tail_reset(t->log, t->kind == K_SCOUT ? "scout" : kind_word(t->kind), t->kind == K_SCOUT);
            t->pid = spawn(exe, av, t->log); stack_launched(&stk, t);
#ifdef __linux__
            if (t->screen) { close((int)t->screen_owner); t->screen_owner = 0; }
#endif
            dp_trace_span("spawn", spawn0, 0.0);
            if (t->pid > 0) {
                account.launched++;
                t->shown = 0; t->launched_ms = spawn0; t->gain_code = t->gain_data = 0; t->stopped_why = NULL;
                trace_refusal(NULL);
                if (dp_trace_on()) {
                    free(t->seen);
                    t->seen = SIBLING(t) ? NULL : observed_bitmap(&un);
                    char snap_json[1200];
                    dp_trace("launch", "\"uid\":%llu,\"parent\":%llu,\"dir\":\"%s\",\"pid\":%d,\"kind\":\"%s\",\"slot\":%d,\"why\":\"%s\",\"first\":%u,\"pass\":%u,"
                             "\"seed_class\":%u,\"reserve\":%d,\"targeted\":%d,\"depth\":%u,\"score\":%zu,\"rate\":%.1f,\"region_gain\":%.3f,\"priority\":%.2f,\"region\":%u,\"frame\":%u,\"queue\":%s,\"spawn_ms\":%.3f,\"snap\":%s",
                             t->uid, t->parent, id, (int)t->pid, trace_kind[t->kind], t->slot, stk.why ? stk.why : "", t->first, t->pass,
                             (t->snap[0] ? t->first : t->first + t->pass) % 4, t->target_only, targeted, t->depth, t->score, stk.pick_rate, stk.pick_region, stk.pick_priority, t->key >> 16, t->frame, queue_arg,
                             dp_trace_ms() - spawn0, dp_trace_str(t->snap, snap_json, sizeof snap_json));
                }
            }
            if (t->pid > 0) log_line("start %s #%d from frame %u", kind_word(t->kind), t->slot, t->snap[0] ? t->frame : 0u);
            if (t->pid < 0) {   // not started: kept for the next run of the campaign
                note("cannot start %s: %s\n", kind_word(t->kind), strerror(errno));
                close_screen(t); t->pid = 0; t->done = 1; t->cut = 1; account.unstarted++;
            }
            else {
                running++; run_kind[t->kind]++; headroom += need;
                if (targeted) {
                    size_t index = target_sector(t->target);
                    t->targeting = 1;
                    t->target_remaining = target_sector_remaining(&un, index);
                    targets.sectors[index].active = 1;
                    if (!targets.sectors[index].tried || t->target_dist + 1 < targets.sectors[index].tried) targets.sectors[index].tried = t->target_dist + 1;
                    note("targeting 0x%zx from %s (%s seed %u%s)\n",
                            task_target_offset(t), t->snap,
                            t->kind == K_FORK ? "fork" : t->kind == K_SPLICE ? "splice" : t->kind == K_IDLE ? "idle" : "random", t->first,
                            t->target_only ? ", reserve" : "");
                }
            }
        }

        STEP("launch");
        // 4. monitor, periodic PNG
        if (dp_trace_on() && un.revision != traced_revision) {
            traced_revision = un.revision;
            dp_trace("coverage", "\"observed\":%zu,\"rom\":%zu,\"children_cpu_s\":%.3f", observed_bytes(&un), un.n, reaped_cpu);
        }
        time_t now = time(NULL);
        if (lm.other_new) { other_new = 1; lm.other_new = 0; }
        if (other_new && now - t_xpose >= CAMP_XPOSE_SECS) { transpose(&un, rom, other, mv, nm); other_new = 0; t_xpose = now; }
        pthread_mutex_lock(&g_map.mu); size_t total = g_map.classified; pthread_mutex_unlock(&g_map.mu);   // computed off-thread
        if (now - t_log >= CAMP_LOG_SECS) {
            t_log = now;
            size_t films = 0, films_n = 0, rq = 0, reserve_q = 0, idle_q = 0, sq = 0, fq = 0;
            for (size_t i = 0; i < stk.nt; i++) {
                Task *t = &tk[i];
                if (is_film(t)) { films_n++; films += t->done && !t->cut; }
                if (t->kind == K_RANDOM && !t->pid && !t->done) {
                    if (t->target_only) reserve_q++;
                    else rq++;
                }
                if (t->kind == K_IDLE) idle_q += !t->pid && !t->done;
                if (t->kind == K_SPLICE) sq += !t->pid && !t->done;
                if (t->kind == K_FORK) fq += !t->pid && !t->done;
            }
            char cl[300]; cov_line(&un, cl, sizeof cl);
            fprintf(stderr, "[%ldm%02lds]%s ROM %s | workers %d/%ld (%d paused, %d inference) | films %zu/%zu done, %d running | random %d running, %llu done, %zu queued, %zu target reserve | idle %d running, %llu done, %zu queued | scouts %d running | splices %d running, %llu done, %zu queued | forks %d running, %d done, %zu queued, streak %d | bytes per CPU s: random %.2f splice %.2f fork %.2f | failed %d | RAM avail %llu MiB | swap %+lld MiB | IO full %.0f%% | disk %s %llu GiB free\n",
                    (long)(now - t_start) / 60, (long)(now - t_start) % 60, ram_wait ? " [waiting for RAM]" : "", cl, running + (inference.pid > 0), cap, paused, inference.pid > 0, films, films_n, run_kind[K_MOVIE] + run_kind[K_BOOT], run_kind[K_RANDOM], stk.played[0], rq, reserve_q, run_kind[K_IDLE], stk.played[3], idle_q, run_kind[K_SCOUT], run_kind[K_SPLICE], stk.played[1], sq,
                    run_kind[K_FORK], forks_done, fq, no_gain, stack_rate(&stk, 0), stack_rate(&stk, 1), stack_rate(&stk, 2), failed, (unsigned long long)(avail >> 20),
                    (long long)((int64_t)swap_used() - (int64_t)swap0) >> 20, io, base == local ? "local" : "overflow", (unsigned long long)(dfree >> 30));
        }
        const int png_due = now - t_png >= CAMP_PNG_SECS && (map_dirty || total != last_total);
        saver_wait(0);
        if ((png_due || now - t_save >= CAMP_SAVE_SECS) && !g_saver) {
            const double save0 = dp_trace_ms();
            prof_merge_found(outdir);
            fflush(NULL);
#ifdef _WIN32
            pid_t sp = -1;   // no fork: the save runs here
#else
            pid_t sp = fork();
#endif
            if (sp > 0) g_saver = sp;
            else {
                // the stack never claims work whose bytes are not on disk: it is saved only after them
                const int saved_ok = save_all(&un, cb, other, mv, nm, outdir) && stack_save(&stk, stk_path);
                if (png_due) write_png(&un, png, "auto", name);
                if (!sp) _exit(!saved_ok);
            }
            if (png_due) { t_png = now; last_total = total; map_dirty = 0; }
            t_save = now;
            dp_trace_span("periodic_save", save0, 1.0);
        }   // coverage first: the stack never claims work whose bytes are not on disk
        // 5. end: told to stop, out of time, nothing new for too long, or nothing running and nothing left to start
        if (!stopping && !g_stop) {
            const time_t clock_now = time(NULL);
            // level: observed code gains less than 1/1024 of the ROM over the whole window (a trickle of bytes never ends)
            pthread_mutex_lock(&g_map.mu); const size_t code = g_map.cs.code; pthread_mutex_unlock(&g_map.mu);
            if (code > grown_code + un.n / 1024) { grown_code = code; grown_t = clock_now; }
            // the movies still playing go to their end, whatever the plateau says
            int films_left = 0;
            for (size_t i = 0; i < stk.nt && !films_left; i++) films_left = (is_film(&tk[i]) || (tk[i].kind == K_SCOUT && tk[i].film)) && !tk[i].done;
            const char *after = getenv("DEEPEEL_SCOUT_AFTER");
            const unsigned scout_after = after ? (unsigned)atoi(after) : CAMP_SCOUT_AFTER;
            // The first build takes whatever has been found by then; later ones follow what the coverage gained.
            const int first = !scout.state && un.n && code && clock_now - t_start >= (time_t)scout_after;
            const size_t regrow = scout.built_code / 4 > CAMP_SCOUT_REGROW ? scout.built_code / 4 : CAMP_SCOUT_REGROW;
            const int grown = scout.state == 2 && code >= scout.built_code + regrow && clock_now - scout.built_t >= CAMP_SCOUT_REGROW_SECS;
            if ((first || grown) && inference.pid <= 0 && !g_stop && !stopping) {
                saver_wait(1); save_all(&un, cb, other, mv, nm, outdir);
                if (scout_direct(plat)) {
                    scout_build(&scout, exe, rom, outdir, outdir, first ? "first code found" : "coverage grown");
                } else {
                    // Export a fresh private profile without blocking live workers.
                    char prefix[1500];
                    snprintf(prefix, sizeof prefix, "%s/%s", scout_films ? outdir : scout_profile, name);
                    scout.late = 1;
                    scout.found = scout.dry = 0;
                    scout.built_t = clock_now; scout.built_code = code;
                    start_inference(&inference, exe, rom, scout_profile, &un, prefix);
                    scout.state = inference.pid > 0 ? 3 : -1;
                }
            }
            if (scout.state == 2 && scout.found >= CAMP_SCOUT_REBUILD && scout_direct(plat)) {   // the next passes run what the last ones found
                saver_wait(1); save_all(&un, cb, other, mv, nm, outdir);
                scout.found = 0;
                scout_build(&scout, exe, rom, outdir, outdir, "new code from the scouts");
            }
            const int building = scout.state == 1 || scout.state == 3;
            scout_poll(&scout, outdir);
            if (films_left || building) grown_t = clock_now;
            if (g_time_limit && clock_now - t_start >= (time_t)g_time_limit) {
                note("--time %u reached, stopping the campaign\n", g_time_limit);
                stopping = 1; g_time_hit = 1;
            } else if (g_plateau && clock_now - grown_t >= (time_t)g_plateau) {
                note("code coverage level for %u s, stopping the campaign\n", g_plateau);
                stopping = 1;
            }
        }
        if (g_stop || stopping) {
            if (!stop_t) { stop_t = now; for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i])) { kill(-tk[i].pid, SIGCONT); kill(-tk[i].pid, SIGINT); tk[i].paused = 0; } }
            if (!running || now - stop_t > CAMP_STOP_SECS) break;
        } else if (!running && scout.state != 1 && scout.state != 3) {
            stack_compact(&stk);
            if (!stack_refill(&stk) && !stack_next(&stk, 1, FORK_CAP, FILM_CAP, targets.every, 1, NULL)) {
                if (inference.pid <= 0) {
                    refresh_target_map(&targets, &un, &stk);
                    refresh_target_tasks(&targets, &stk, index_dir, stk.nt);
                    validate_targets(&targets, &stk);
                    if (!stack_next(&stk, 1, FORK_CAP, FILM_CAP, targets.every, 1, NULL)) break;
                }
            }
        }
        if (getenv("DEEPEEL_TICKPROF")) note("supervision step %.0f ms\n", mono_ms() - tick_t0);
        STEP("monitor");
        dp_trace_span("supervision", tick_t0, 0.0);
#undef STEP
        pthread_mutex_unlock(&lm.tasks);
        for (int sl = 0, next_rss = 0, next_exit = 100; sl < 2000; ) {   // fast RSS watch and live window between two supervision ticks (~2 s)
            int delay = g_pl.on ? 16 : CAMP_WINDOW_MS;
            usleep(delay * 1000);
            sl += delay;
            if (win_on) {   // test control: scripted window commands
                CampCommand command;
                while (dp_script_due(&script, &command)) {
                    int done = 1;
                    if (command.kind == CAMP_CMD_RESIZE) dp_livewin_resize(command.a, command.b);
                    else if (command.kind == CAMP_CMD_KEY) dp_livewin_push_key(command.name);
                    else if (command.kind == CAMP_CMD_CLOSE) dp_livewin_push_close();
                    else if (command.kind == CAMP_CMD_CLICK) dp_livewin_push_click(command.a, command.b);
                    else if (command.kind == CAMP_CMD_BUTTON) {
                        done = g_play_btn_x >= 0 && !g_pl.on;
                        if (done) { dp_trace("button_click", NULL); dp_livewin_push_click(g_play_btn_x + 13, g_play_btn_y + 8); }
                    }
                    else if (command.kind == CAMP_CMD_TILE) {   // tried again, tile after tile, until one has a state to play from
                        static double clicked; static size_t tried;
                        done = g_pl.on;
                        if (!done && play_count && dp_trace_ms() - clicked >= 1000) {
                            const PlayHit *h = &play_hits[((size_t)command.a + tried++) % play_count];
                            clicked = dp_trace_ms();
                            dp_trace("tile_click", NULL);
                            dp_livewin_push_click(h->x + h->w / 2, h->y + h->h / 2);
                        }
                    }
                    if (!done) break;
                    dp_trace("command", "\"cmd\":\"%s\",\"arg\":\"%s\",\"a\":%d,\"b\":%d", dp_script_name(command.kind), command.name, command.a, command.b);
                    dp_script_done(&script);
                }
            }
            const char *native = scout.state == 3 ? "exporting profile" : scout.state == 2 ? "ready" :
                                 scout.state == 0 ? "waiting" : scout.failed ? "failed (scout.log)" :
                                 scout.dry >= CAMP_SCOUT_DRY ? "finished" : "off";
            char building[48];
            if (scout.state == 1) {
                snprintf(building, sizeof building, "COMPILING %lds", (long)(time(NULL) - scout.built_t));
                native = building;
            }
            phase_busy = scout.state == 1 || scout.state == 3 || inference.pid > 0;
            snprintf(campaign_phase, sizeof campaign_phase, "Native: %s | Inference: %s%s", native,
                     inference.pid > 0 ? "running" : "idle", stopping ? " | stopping" : ram_wait ? " | RAM wait" : "");
            if (win_on) tail_poll();
            const double draw0 = dp_trace_ms();
            const int was_play = g_pl.on;
            if (win_on && g_pl.on) play_tick(exe, rom, outdir, &un);
            if (g_pl.seed_save && !films_only) {   // reached by hand from natural states: pad runs and forks start there too
                char seed[1300]; snprintf(seed, sizeof seed, "%s/play/seed-%lld.state", outdir, play_save_stamp());
                copy_file(g_pl.quickp, seed);
                char from_id[1600], to_id[1600];
                if (state_id_path(g_pl.quickp, from_id, sizeof from_id) && state_id_path(seed, to_id, sizeof to_id)) copy_file(from_id, to_id);
                struct stat sb;
                if (!stat(seed, &sb) && sb.st_size > 0 && stack_add_snapshot(&stk, (int)nm, seed, 0, 0, 0, 0, 0, 1, 0, 0)) {
                    dp_trace("player_seed", "\"state\":\"quick save\"");
                    note("the quick save joins the work stack as a starting state\n");
                }
            }
            g_pl.seed_save = 0;
            if (win_on && !was_play) {
                const double dl0 = mono_ms();
                DpLiveWinStatus status = draw_live(&un, name, t_start, &stk, mv, nm, cap, &scr_w, &scr_h);
                if (getenv("DEEPEEL_TICKPROF") && mono_ms() - dl0 > atof(getenv("DEEPEEL_TICKPROF"))) note("draw_live %.0f ms\n", mono_ms() - dl0);
                if (status == DP_LIVEWIN_CLOSED) {
                    stopping = 1;
                    win_on = 0;
                    break;
                }
                win_on = status == DP_LIVEWIN_SHOWN || getenv("DEEPEEL_LIVE_DUMP");
                int x, y;
                const int page = dp_livewin_page();
                if (page) map_page(page);
                const int step = dp_livewin_step();
                if (step && play_count) {   // keyboard selection: the pointer goes to the middle of the next tile
                    static size_t sel; static int chosen;
                    sel = !chosen ? (step > 0 ? 0 : play_count - 1) : (sel + play_count + (size_t)(ptrdiff_t)step) % play_count;
                    chosen = 1; if (sel >= play_count) sel = 0;
                    dp_livewin_point(play_hits[sel].x + play_hits[sel].w / 2, play_hits[sel].y + play_hits[sel].h / 2);
                }
                if (!films_only && dp_livewin_click(&x, &y) && play_select(x, y, mv, nm)) g_pl.on = 1;
                if (!films_only && play_asked()) g_pl.on = 1;
            }
            if (win_on) {
                const double now_ms = dp_trace_ms();
                dp_trace_span(was_play ? "draw_play" : "draw_grid", draw0, 0.0);
                if (last_present) dp_trace("frame", "\"gap\":%.3f,\"play\":%d", now_ms - last_present, was_play);
                last_present = now_ms;
                if (was_play != g_pl.on) dp_trace("view", "\"to\":\"%s\"", g_pl.on ? "play" : "grid");
            }
            if (sl < next_rss && !g_stop) continue;
            next_rss += CAMP_WINDOW_MS;
            const double rss0 = dp_trace_ms();
            const int check_exit = sl >= next_exit;
            if (check_exit) next_exit += 100;
            int exited = 0;
            for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i]) && !tk[i].over_t) {
                // Leave status and CPU accounting for wait4. Batch near-simultaneous exits.
                if (check_exit && !exited) {
#ifdef _WIN32
                    exited = dp_kill(tk[i].pid, 0) < 0;
#else
                    siginfo_t info = {0};
                    exited = !waitid(P_PID, tk[i].pid, &info, WEXITED | WNOHANG | WNOWAIT) && info.si_pid;
#endif
                }
                size_t rss = proc_rss(tk[i].pid); if (rss > tk[i].rss_peak) tk[i].rss_peak = rss;
                if (rss) { tk[i].rss_sum += rss; tk[i].rss_samples++; }
                if (rss > CHILD_RSS_CAP) {
                    tk[i].over_t = time(NULL); kill(-tk[i].pid, SIGKILL); tk[i].stopped_why = "over the memory cap";
                    int again = tk[i].kind == K_FORK && tk[i].shrink < CAMP_RSS_RETRIES;
                    if (again) {
                        pthread_mutex_lock(&lm.tasks);
                        stack_requeue(&stk, &tk[i], tk[i].shrink + 1);
                        pthread_mutex_unlock(&lm.tasks);
                    }
                    note("child over %llu MiB (%zu MiB), killed, coverage so far kept, %s: %s\n", (unsigned long long)(CHILD_RSS_CAP >> 20), rss >> 20, again ? "re-queued with half the queue" : "not re-queued", tk[i].kind == K_MOVIE ? mv[tk[i].movie].path : tk[i].snap);
                }
            }
            dp_trace_span("rss_watch", rss0, 1.0);
            if (exited || (g_stop && !stopping)) break;
        }
        const double lock0 = dp_trace_ms();
        pthread_mutex_lock(&lm.tasks);
        dp_trace_span("wait_tasks", lock0, 0.0);
    }
    lm.stop = 1;
    pthread_mutex_unlock(&lm.tasks);
    if (lm_on) pthread_join(lm_th, NULL);
    pthread_mutex_destroy(&lm.tasks);
    for (size_t i = 0; i < stk.nt; i++) close_screen(&tk[i]);
    if (scout.state == 1) stop_child(scout.build, 1);
    if (mp_on) { __atomic_store_n(&g_map.stop, 1, __ATOMIC_RELAXED); pthread_join(mp_th, NULL); mp_on = 0; }
    prof_merge_found(outdir);
    for (size_t i = 0; i < stk.nt; i++) if (running_task(&tk[i])) {
        if (tk[i].kind == K_SCOUT) scout.cost.pass_cpu += dp_cpu_seconds(tk[i].pid);
        stop_child(tk[i].pid, 5);
    }
    for (size_t i = 0; i < stk.nt; i++) if (tk[i].pid && tk[i].kind == K_SCOUT && !tk[i].done)
        scout.cost.bytes += tk[i].gain + eat_partial_file(&un, tk[i].rep);
    for (size_t i = 0; i < stk.nt; i++) if (tk[i].pid && tk[i].kind != K_SCOUT) {
        Task *t = &tk[i];
        char sc[1250]; snprintf(sc, sizeof sc, "%s/state/coverage.bin", t->dir);
        const int still = !t->done;   // reaped tasks were credited when they ended
        const size_t gross = still ? local_gain(t, un.n, sc) : 0;
        credit_task(UNION_OF(t), t, sc); credit_task(UNION_OF(t), t, t->live); prof_merge(t->dir, "profile");
        if (still) {
            if (t->over_t) account.capped++;
            else account.stopped++;
            trace_end(t, t->over_t ? t->stopped_why : "campaign stop: killed", NULL, 0, gross, 0);
        }
        free(t->seen); t->seen = NULL;
    }
    for (size_t i = 0, n0 = stk.nt; i < n0; i++) if (tk[i].pid && !tk[i].done) { tk[i].cut = 1; if (is_pads(&tk[i])) collect_deep(&stk, &tk[i], SPLICES((size_t)tk[i].movie), !SIBLING(&tk[i]), &deep); }
    for (size_t i = 0, n0 = stk.nt; i < n0; i++) if (!films_only && tk[i].kind == K_MOVIE) {
        const size_t left = collect_movie(&stk, &tk[i], SPLICES((size_t)tk[i].movie), !SIBLING(&tk[i]));
        stk.dropped += left * (1u + !!SPLICES((size_t)tk[i].movie) + !SIBLING(&tk[i]));   // no later tick will take them
    }
    saver_wait(1);
    int saved_ok = save_all(&un, cb, other, mv, nm, outdir);
    if (saved_ok && !stack_save(&stk, stk_path)) { note("cannot write %s: %s\n", stk_path, strerror(errno)); saved_ok = 0; }
    transpose(&un, rom, other, mv, nm);
    take_partials(&un, rom, outdir, name, cb);   // a new campaign has no union to receive them before its first run
    saved_ok &= save_union(&un, cb);
    if (inference.pid > 0) stop_child(inference.pid, 2);
    inference.pid = 0;
    const int final_report = un.n && (!films_only || (!g_stop && !g_time_hit));
    const uint64_t reported_player = un.from_player;
    char outputs[1200]; snprintf(outputs, sizeof outputs, "%s/%s", outdir, name);
    if (final_report) {
        start_inference(&inference, exe, rom, final_inference, &un, outputs);
        finish_inference(&inference, &un, 1, &reaped_cpu);
    }
    int png_ok = write_png(&un, png, "auto", name);
    // the run's state: a campaign ends complete when it ran out of work (or reached its plateau), not when it was cut
    write_state(outdir, name, g_stop || g_time_hit || !saved_ok ? "interrupted" : "complete", rom_size ? rom_size : un.n, stk.dropped, stack_on_disk(&stk));
    if (!png_ok) note("could not write the final coverage PNG to %s\n", png);
    save_union(&un, cb);
    if (repf) fclose(repf);
    if (snapf) fclose(snapf);
    for (size_t i = 0; i < stk.nt; i++) if (tk[i].lfr[0]) { char st[1160]; snprintf(st, sizeof st, "%s.st", tk[i].lfr); unlink(st); snprintf(st, sizeof st, "%s.state", tk[i].lfr); unlink(st); { char id[1600]; if (state_id_path(st, id, sizeof id)) unlink(id); } unlink(tk[i].lfr); unlink(tk[i].live); }   // screens published in /dev/shm
    // Keep counting human discoveries until the player returns to the completed campaign.
    if (win_on && g_pl.on && !g_stop) {
        snprintf(campaign_phase, sizeof campaign_phase, "Campaign finished");
        note("everything is done; the play window stays open until it is closed\n");
        while (g_pl.on && !g_stop && win_on) {
            usleep(16000);
            if (g_pl.live[0] && time(NULL) != t_log) { t_log = time(NULL); credit_player(&un, g_pl.live); }
            play_tick(exe, rom, outdir, &un);
        }
    }
    g_pl.on = 0; play_stop(&un);   // the player's last discoveries join the union
    if (g_pl.gen) {
        save_union(&un, cb); write_png(&un, png, "auto", name);
        if (final_report && un.from_player > reported_player) {   // found after the report was written: write it again
            note("the player added %llu bytes after the report, writing it again\n", (unsigned long long)(un.from_player - reported_player));
            start_inference(&inference, exe, rom, final_inference, &un, outputs);
            finish_inference(&inference, &un, 1, &reaped_cpu);
            save_union(&un, cb); write_png(&un, png, "auto", name);   // the map shows the revision the report was written from
        }
    }
    if (g_pl.padfd >= 0) { close(g_pl.padfd); g_pl.padfd = -1; unlink(g_pl.padf); }
    if (g_pl.display.lfr[0]) {
        char path[1400];
        unlink(g_pl.display.lfr);
        snprintf(path, sizeof path, "%s.st", g_pl.display.lfr); unlink(path);
        snprintf(path, sizeof path, "%s.load", g_pl.padf); unlink(path);
        snprintf(path, sizeof path, "%s.ack", g_pl.padf); unlink(path);
        snprintf(path, sizeof path, "%s.pads", g_pl.padf); unlink(path);
        snprintf(path, sizeof path, "%s.rate", g_pl.padf); unlink(path);
    }
    free(g_pl.lf.px);
    for (size_t i = 0; i < g_pl.ns; i++) free(g_pl.snaps[i]);
    free(g_pl.snaps); free(g_pl.mt);
    g_pl = (Player){ .padfd = -1 };
    dp_livewin_close();
    {   // every task and every observed byte, accounted for
        size_t pending = 0;
        for (size_t i = 0; i < stk.nt; i++) pending += tk[i].kind != K_SCOUT && (!tk[i].done || tk[i].cut);
        const size_t observed = observed_bytes(&un);
        const long long unattributed = (long long)observed - (long long)(un.from_load + un.from_tasks + un.from_player + un.from_reports + un.from_infer);
        note("tasks: %zu resumed, %llu launched: %llu done, %llu stopped (kept), %llu failed, %llu killed and re-queued, %llu over the memory cap, %llu not started | "
             "%zu pending, %llu on disk (%llu deferred, %llu read back), %llu refused and lost\n",
             restored, account.launched, account.done, account.stopped, account.failed, account.killed, account.capped, account.unstarted,
             pending, stack_on_disk(&stk), stk.deferred, stk.refilled, stk.dropped);
        note("ROM bytes observed %zu = %llu carried over + %llu workers + %llu player + %llu generated binaries + %llu inference (%lld unattributed)\n",
             observed, (unsigned long long)un.from_load, (unsigned long long)un.from_tasks, (unsigned long long)un.from_player,
             (unsigned long long)un.from_reports, (unsigned long long)un.from_infer, unattributed);
        if (scout.cost.builds || scout_reused) {
            double so_far = 0, per_build = 0;
            const int known = dp_scout_net(&scout.cost, &so_far, &per_build);
            char net[160] = "not known (no instrumented gain to compare with)";
            if (known) snprintf(net, sizeof net, "%.1f CPU s saved so far, %.1f expected of one more build", so_far, per_build);
            note("native scout cost: %u builds%s, %.1f CPU s of builds, %.1f CPU s of passes, %llu bytes of code | amortization: %s\n",
                 scout.cost.builds, scout_reused ? " (first binary reused)" : "", scout.cost.build_cpu, scout.cost.pass_cpu,
                 scout.cost.bytes, net);
            dp_trace("amortization", "\"builds\":%u,\"reused\":%d,\"build_cpu_s\":%.3f,\"pass_cpu_s\":%.3f,\"scout_bytes\":%llu,"
                     "\"instrumented_bytes\":%llu,\"instrumented_cpu_s\":%.3f,\"net_cpu_s\":%.3f,\"known\":%d",
                     scout.cost.builds, scout_reused, scout.cost.build_cpu, scout.cost.pass_cpu, scout.cost.bytes,
                     scout.cost.inst_bytes, scout.cost.inst_cpu, so_far, known);
        }
        if (dp_trace_on()) {
            struct rusage self = { 0 };
            getrusage(RUSAGE_SELF, &self);
            dp_trace("bilan", "\"observed\":%zu,\"rom\":%zu,\"load\":%llu,\"tasks\":%llu,\"player\":%llu,\"reports\":%llu,\"inference\":%llu,\"unattributed\":%lld,"
                     "\"launched\":%llu,\"done\":%llu,\"stopped\":%llu,\"failed\":%llu,\"killed\":%llu,\"capped\":%llu,\"pending\":%zu,\"on_disk\":%llu,\"deferred\":%llu,\"refilled\":%llu,\"refused\":%llu,"
                     "\"saved\":%d,\"children_cpu_s\":%.3f,\"supervisor_cpu_s\":%.3f",
                     observed, un.n, (unsigned long long)un.from_load, (unsigned long long)un.from_tasks, (unsigned long long)un.from_player,
                     (unsigned long long)un.from_reports, (unsigned long long)un.from_infer, unattributed,
                     account.launched, account.done, account.stopped, account.failed, account.killed, account.capped, pending, stack_on_disk(&stk), stk.deferred, stk.refilled, stk.dropped,
                     saved_ok, reaped_cpu, child_cpu(&self));
        }
    }
    char cl[300]; cov_line(&un, cl, sizeof cl);
    note("finished, ROM %s, observations of the tool; map %s, movies report %s, merged coverage %s\n",
            cl, png, rep_all, cb);
    for (size_t m = 0; m < nm; m++) { free(other[m].u); free(other[m].inf); free(other[m].prov); }
    free(targets.weight);
    free(other); free(un.u); free(un.inf); free(un.prov); free(un.xpo); free(un.hit); free(un.dhit); free(un.one); free(un.fill); free(un.win); free(mv); stack_free(&stk); free(gname); free(gsib);
    return png_ok && saved_ok ? 0 : 1;
}
