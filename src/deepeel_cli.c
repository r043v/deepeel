#ifdef _WIN32
#include "compat/proc.h"
#endif
#include "deepeel.h"
#include "core/dputil.h"
#include "core/dpmasks.h"
#include "core/platforms.h"
#include "core/shquote.h"
#include "explore/auto.h"
#include "explore/origin.h"
#include "platform/saturn/saturn_platform.h"
#include "m0boy/build.h"
#include <errno.h>
#include <stdint.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int dp_desync_explain(int argc, char **argv);
int dp_desync_first(int argc, char **argv);
int dp_desync_timeline(int argc, char **argv);
int dp_desync_align(int argc, char **argv);
int dp_desync_cyclediff(int argc, char **argv);
int dp_desync_evdiff(int argc, char **argv);
int dp_desync_info(int argc, char **argv);
int dp_desync_hashdiff(int argc, char **argv);
int dp_desync_phase(int argc, char **argv);
int dp_desync_timing(int argc, char **argv);
int dp_desync_tracecmp(int argc, char **argv);
int dp_desync_run(int argc, char **argv);
int dp_desync_gbboot(int argc, char **argv);
int dp_desync_inspect_session(const char *deepeel, const char *dir);
int dp_desync_snes_reference(int argc, char **argv);
int dp_desync_gambatte_reference(int argc, char **argv);
int dp_desync_bizhawk_reference(int argc, char **argv);
int dp_desync_fceux_reference(int argc, char **argv);
int dp_desync_lr_reference(int argc, char **argv);
int dp_desync_lr_feed(int argc, char **argv);
int dp_desync_ingest(int argc, char **argv);

// deepeel desync masks MOVIE OUT [--port N]: one controller (1 = first) as one byte per frame (the bizhawk_dsy / lr_dsy input)
int dp_dasm_main(int argc, char **argv);
static int cmd_masks(int argc, char **argv) {
    int port = 0;
    if (argc == 4 && !strcmp(argv[2], "--port")) { port = atoi(argv[3]) - 1; argc = 2; }
    if (argc != 2) { fprintf(stderr, "usage: deepeel desync masks MOVIE OUT.masks [--port N]\n"); return 2; }
    size_t n; uint8_t *m = dp_movie_masks_port(argv[0], port, &n);
    if (!m || !du_write_file(argv[1], m, n)) { fprintf(stderr, "desync masks: %s\n", du_err); return 2; }
    fprintf(stderr, "%zu frames\n", n); free(m); return 0;
}

int dp_desync_log(int argc, char **argv);
int dp_desync_hw(int argc, char **argv);
int dp_desync_spins(int argc, char **argv);
int dp_desync_ng_events(int argc, char **argv);

static int read_all(int fd, void *data, size_t n) {
    for (uint8_t *p = data; n;) {
        const ssize_t got = read(fd, p, n);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) return 0;
        p += got; n -= (size_t)got;
    }
    return 1;
}

static int write_file_atomic(const char *path, const void *data, size_t n) {
    char tmp[1300]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    return du_write_file(tmp, data, n) && !rename(tmp, path);
}

// deepeel scout-run BINARY STATES SNAPDIR SCREEN REPORT SECONDS SEED PLATFORM ROM: the campaign's side of a native scout (a game
// m0boy built).  Its pipe carries records of u32 tag, u32 length, bytes (m0boy's m0_partial_cov.h): the code it had to
// interpret goes to REPORT, its screen to SCREEN for the live window, the states it reached to SNAPDIR.
// Code it can only show as RAM bytes ('N') is looked for in the image of the game.
static uint8_t *scout_image(const char *platform, const char *rom, size_t *size) {
    if (!strcmp(platform, "saturn")) return dp_saturn_rom_file(rom, size);
    return du_read_file(rom, size);
}

// An 'N' record: u32 pc, u32 bytes, u32 where the code is in the memory that follows.  Returns the bytes with a place in the image.
static size_t scout_place(const DpOrigin *o, const uint8_t *data, size_t n, FILE *out) {
    uint32_t head[3];
    if (!o || n < sizeof head) return 0;
    memcpy(head, data, sizeof head);
    const uint8_t *ram = data + sizeof head;
    const size_t room = n - sizeof head, first = head[2], last = first + head[1];
    size_t placed = 0;
    DpOriginRun run;
    for (size_t at = 0; dp_origin_next(o, ram, room, &at, &run) && run.start < last; ) {
        const size_t a = run.start > first ? run.start : first, b = run.end < last ? run.end : last;
        if (a >= b) continue;
        fprintf(out, "# rom %zx+%zx\n", run.from + (a - run.start), b - a);
        placed += b - a;
    }
    fflush(out);
    return placed;
}

static int cmd_scout_run(char **a) {
    const char *snaps = a[2], *screen = a[3], *report = a[4];
    char *binary = realpath(a[0], NULL), *states = realpath(a[1], NULL), *rom = realpath(a[8], NULL);   // the game runs from inside SNAPDIR
    if (!binary || !states || !rom) { perror(!binary ? a[0] : !states ? a[1] : a[8]); free(binary); free(states); free(rom); return 1; }
    int fd[2];
#ifdef _WIN32
    // The Windows worker receives a binary stdout pipe; stderr remains a diagnostic stream.
    const char *n = "1";
#else
    if (pipe(fd)) { perror("pipe"); return 1; }
    const pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }
    if (!pid) {
        close(fd[0]);
        char n[16]; snprintf(n, sizeof n, "%d", fd[1]);
#endif
        setenv("M0_SCOUT_ROM", rom, 1);
        setenv("M0_SCOUT_FD", n, 1); setenv("M0_TRAIN_STATES", states, 1);
        // Give the game time to leave menus between snapshot restores.
        setenv("M0_TRAIN_FRAMES", "1800", 0);
        setenv("M0_SCOUT_SECS", a[5], 1); setenv("M0_TRAIN_SEED", a[6], 1);
        setenv("M0_TURBO", "1", 1); setenv("SDL_VIDEODRIVER", "dummy", 1); setenv("SDL_AUDIODRIVER", "dummy", 1);
#ifdef _WIN32
    char *av[] = { binary, NULL };
    const pid_t pid = dp_spawn_scout(av, snaps, fd);
    if (pid < 0 || fd[0] < 0) { fprintf(stderr, "scout: cannot start %s\n", binary); return 1; }
#else
        if (chdir(snaps)) _exit(126);   // whatever the game writes stays in the campaign
        execl(binary, binary, (char *)NULL);
        perror(binary);
        _exit(127);
    }
    close(fd[1]);
#endif
    FILE *out = fopen(report, "a");
    uint8_t *data = NULL;
    size_t room = 0;
    unsigned found = 0, saved = 0, records = 0, blocks = 0;
    size_t ran = 0, placed = 0;
    DpOrigin *origin = NULL;   // built when first needed
    uint32_t head[2];
    while (out && read_all(fd[0], head, sizeof head) && head[1] < (64u << 20)) {
        if (head[1] > room) {
            uint8_t *grown = realloc(data, head[1]);
            if (!grown) break;
            data = grown; room = head[1];
        }
        if (!read_all(fd[0], data, head[1])) break;
        records++;
        if (head[0] == 'H' || head[0] == 'C') {
            fwrite(data, 1, head[1], out); fflush(out);
            found += head[0] == 'C';
        } else if (head[0] == 'N' && head[1] >= 12) {
            if (!blocks++) {
                size_t size = 0;
                uint8_t *image = scout_image(a[7], rom, &size);
                if (image) origin = dp_origin_new(image, size);
            }
            uint32_t bytes;
            memcpy(&bytes, data + 4, sizeof bytes);
            ran += bytes;
            placed += scout_place(origin, data, head[1], out);
        } else if (head[0] == 'F') write_file_atomic(screen, data, head[1]);
        else if (head[0] == 'S' && saved < 64) {
            char path[1200]; snprintf(path, sizeof path, "%s/d%u-%u-%u.state", snaps, found + blocks, saved, saved);
            saved += write_file_atomic(path, data, head[1]);
        }
    }
    if (out) fclose(out);
    free(data);
    close(fd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    fprintf(stderr, "scout: %u instructions, %u states\n", found, saved);
    if (blocks) fprintf(stderr, "scout: %u blocks, %zu bytes, %zu of them found in the image\n", blocks, ran, placed);
    dp_origin_free(origin);
    free(binary); free(states); free(rom);
    return !records ? 1 : WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

// DOS has no x86 recompiler yet: its native chain is a host that embeds the same DOS machine the explorer runs.
// The host and the program are packed together, so the release directory is a runnable native application.
static const char *dos_host_path(void) {
    const char *env = getenv("DEEPEEL_DOS_HOST");
    if (env && *env) return env;
#ifdef DP_DOS_HOST_PATH
    if (access(DP_DOS_HOST_PATH, R_OK) == 0) return DP_DOS_HOST_PATH;
#endif
    static char beside[1200];
    char *self = du_self_exe();
    if (!self) return NULL;
    char *slash = strrchr(self, '/');
    if (slash) *slash = 0;
#ifdef _WIN32
    snprintf(beside, sizeof beside, "%s/dos_native_host.exe", self);
#else
    snprintf(beside, sizeof beside, "%s/dos_native_host", self);
#endif
    free(self);
    return access(beside, R_OK) == 0 ? beside : NULL;
}

static int build_dos_host(const char *rom, const char *name, const char *outdir) {
    const char *host = dos_host_path();
    if (!host) { fprintf(stderr, "deepeel: the DOS native host is missing (set DEEPEEL_DOS_HOST)\n"); return 1; }
    size_t hn = 0, rn = 0;
    uint8_t *hb = du_read_file(host, &hn), *rb = du_read_file(rom, &rn);
    if (!hb || !rb) { fprintf(stderr, "deepeel: cannot read %s\n", hb ? rom : host); free(hb); free(rb); return 1; }
    char out[1100], rel[1200], file[1400], script[1600], q[1300];
    snprintf(out, sizeof out, "%s/build", outdir);
    snprintf(rel, sizeof rel, "%s/%s-pc-release", out, name);
    if (!du_mkdir_p(rel)) { fprintf(stderr, "deepeel: %s\n", du_err); free(hb); free(rb); return 1; }
#ifdef _WIN32
    const char *launcher = "run.cmd";
    snprintf(file, sizeof file, "%s/dos_native_host.exe", rel);
#else
    const char *launcher = "./run.sh";
    snprintf(file, sizeof file, "%s/dos_native_host", rel);
#endif
    if (!du_write_file(file, hb, hn) || chmod(file, 0755)) { fprintf(stderr, "deepeel: %s\n", du_err); free(hb); free(rb); return 1; }
    const char *base = strrchr(rom, '/'); base = base ? base + 1 : rom;
    snprintf(file, sizeof file, "%s/%s", rel, base);
    if (!du_write_file(file, rb, rn)) { fprintf(stderr, "deepeel: %s\n", du_err); free(hb); free(rb); return 1; }
#ifdef _WIN32
    size_t j = 0;
    for (const char *c = base; *c; ++c) {
        if (j + 2 >= sizeof q) { free(hb); free(rb); return 1; }
        if (*c == '%') q[j++] = '%';
        q[j++] = *c;
    }
    q[j] = 0;
    snprintf(script, sizeof script, "@echo off\r\nsetlocal DisableDelayedExpansion\r\ncd /d \"%%~dp0\" || exit /b 1\r\ndos_native_host.exe \"%s\" %%*\r\n", q);
    snprintf(file, sizeof file, "%s/run.cmd", rel);
#else
    snprintf(script, sizeof script,
             "#!/bin/sh\ncd \"$(dirname \"$0\")\" && exec ./dos_native_host %s \"$@\"\n",
             dp_shquote(base, q, sizeof q));
    snprintf(file, sizeof file, "%s/run.sh", rel);
#endif
    if (!du_write_file(file, script, strlen(script)) || chmod(file, 0755)) { fprintf(stderr, "deepeel: %s\n", du_err); free(hb); free(rb); return 1; }
    snprintf(file, sizeof file, "%s/README.txt", rel);
    snprintf(script, sizeof script,
             "%s - DOS native host built by deepeel\n\nRun: %s [--steps N | --frames N]\n"
             "The host embeds deepeel's DOS machine (MZ/COM real mode, flat LE/DPMI); the program runs interpreted\n"
             "because m0boy has no x86 recompiler yet. Counts are observations of this tool.\n", name, launcher);
    if (!du_write_file(file, script, strlen(script))) { fprintf(stderr, "deepeel: %s\n", du_err); free(hb); free(rb); return 1; }
    fprintf(stderr, "deepeel: DOS native host and program packed into %s/\n", rel);
    free(hb); free(rb);
    return 0;
}

// The end of `deepeel ROM`: the game is recompiled from this coverage, the build trained on the snapshots and packed.
// Which consoles have a native chain, and the m0boy system name each one is built as, is one field of the platform
// registry (src/profiles): this function knows no platform but the DOS host exception.
static int build_recompiled(const char *rom, const char *platform, const char *outdir, const char *name) {
    if (!strcmp(platform, "dos")) return build_dos_host(rom, name, outdir);
    const DpPlatInfo *info = dp_platform_find(platform);
    if (!info || !info->native_system) {
        fprintf(stderr, "deepeel: no native recompiler for %s; coverage is in %s/\n", platform, outdir);
        return 0;
    }
    char out[1100]; snprintf(out, sizeof out, "%s/build", outdir);   // everything the run produces stays in <game>.deepeel/
    fprintf(stderr, "deepeel: building the game for this machine into %s/\n", out);
    fflush(NULL);
    unsetenv("M0_COVERAGE");   // the campaign is over: the training runs of the build report nothing
    const M0BuildRequest request = { .rom = rom, .system = info->native_system, .coverage_dir = outdir, .out = out,
                                     .pgo = 1, .coverage_only = 1 };
    (void)name;
    return m0recomp_build(&request, NULL);
}

// deepeel scout-build ROM COVERAGE_DIR OUT: the quick build of a native scout; OUT/program names the binary.
static int cmd_scout_build(char **a) {
    unsetenv("M0_COVERAGE");
    setenv("SATURN_PORT_AGAIN", "1", 1);   // a scout only explores: leave no reported instruction to the interpreter
    const M0BuildRequest request = { .coverage_only = 1, .scout = 1, .rom = a[0], .coverage_dir = a[1], .out = a[2] };
    static M0BuildResult result;
    if (m0recomp_build(&request, &result) || !result.program[0]) return 1;
    char path[1200]; snprintf(path, sizeof path, "%s/program", a[2]);
    return !write_file_atomic(path, result.program, strlen(result.program));
}

/* m0boy's build driver re-runs this executable as its own worker (Windows has no fork): -1 when this is not one */
extern int m0recomp_child(int argc, char **argv);

int main(int argc, char **argv) {
    {
        const int child = m0recomp_child(argc, argv);
        if (child >= 0) return child;
    }
#ifdef _WIN32
    // The parsers share POSIX path splitting. Leave the recompiler worker's argv untouched.
    for (int i = 0; i < argc; ++i) {
        if (!strcmp(argv[i], "--")) break;
        if (!strncmp(argv[i], "\\\\.\\", 4) || !strncmp(argv[i], "\\\\?\\", 4)) continue;
        for (char *p = argv[i]; *p; ++p) if (*p == '\\') *p = '/';
    }
#endif
    if (argc == 11 && !strcmp(argv[1], "scout-run")) return cmd_scout_run(argv + 2);
    if (argc == 5 && !strcmp(argv[1], "scout-build")) return cmd_scout_build(argv + 2);
    deepeel_after_campaign(build_recompiled);
    dp_auto_set_scout(1);
    if (argc >= 3 && !strcmp(argv[1], "dasm")) return dp_dasm_main(argc - 2, argv + 2);
    if (argc < 3 || strcmp(argv[1], "desync")) return deepeel_main(argc, argv);
    if (!strcmp(argv[2], "explain")) return dp_desync_explain(argc - 3, argv + 3);
    if (!strcmp(argv[2], "log")) return dp_desync_log(argc - 3, argv + 3);
    if (!strcmp(argv[2], "hw")) return dp_desync_hw(argc - 3, argv + 3);
    if (!strcmp(argv[2], "spins")) return dp_desync_spins(argc - 3, argv + 3);
    if (!strcmp(argv[2], "first")) return dp_desync_first(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timeline")) return dp_desync_timeline(argc - 3, argv + 3);
    if (!strcmp(argv[2], "evdiff")) return dp_desync_evdiff(argc - 3, argv + 3);
    if (!strcmp(argv[2], "info")) return dp_desync_info(argc - 3, argv + 3);
    if (!strcmp(argv[2], "hashdiff")) return dp_desync_hashdiff(argc - 3, argv + 3);
    if (!strcmp(argv[2], "cyclediff")) return dp_desync_cyclediff(argc - 3, argv + 3);
    if (!strcmp(argv[2], "align")) return dp_desync_align(argc - 3, argv + 3);
    if (!strcmp(argv[2], "phase")) return dp_desync_phase(argc - 3, argv + 3);
    if (!strcmp(argv[2], "trace-cmp")) return dp_desync_tracecmp(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timing")) return dp_desync_timing(argc - 3, argv + 3);
    if (!strcmp(argv[2], "events")) return dp_desync_ng_events(argc - 3, argv + 3);
    if (argc >= 3 && !strcmp(argv[2], "gb-boot")) return dp_desync_gbboot(argc, argv);
    if (!strcmp(argv[2], "snes-reference")) return dp_desync_snes_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "gambatte-reference")) return dp_desync_gambatte_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "fceux-reference")) return dp_desync_fceux_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "bizhawk-reference")) return dp_desync_bizhawk_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "lr-reference")) return dp_desync_lr_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "ingest")) return dp_desync_ingest(argc - 3, argv + 3);
    if (!strcmp(argv[2], "lr-feed")) return dp_desync_lr_feed(argc - 3, argv + 3);
    if (!strcmp(argv[2], "masks")) return cmd_masks(argc - 3, argv + 3);
    if (!strcmp(argv[2], "watch")) {   // alias of `desync run --watch`
        char **v = malloc((size_t)(argc + 1) * sizeof *v); int n = 0; v[n++] = "--watch";
        for (int i = 3; i < argc; i++) v[n++] = argv[i];
        return dp_desync_run(n, v);
    }
    if (!strcmp(argv[2], "run")) return dp_desync_run(argc - 3, argv + 3);
    struct stat path;
    if (argc == 4 && !strcmp(argv[2], "inspect") && !stat(argv[3], &path) && S_ISDIR(path.st_mode))
        { char *self = du_self_exe(); return dp_desync_inspect_session(self ? self : argv[0], argv[3]); }
    return deepeel_main(argc, argv);
}
