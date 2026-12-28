// The generic watch of `deepeel desync run --watch`: reference producers publish into the shared framebuffer feed
// (src/explore/md_ref_feed.h) that the m0boy window shows next to its own screen.  No script, no Python.
#define _GNU_SOURCE
#ifdef _WIN32
#include "compat/proc.h"
#endif
#include "desync_watch.h"
#include "platforms.h"
#include "dppng.h"
#include "dpmasks.h"
#include "desync_src.h"
#include "dsy4/reader.h"
#include "desync/ref_feed.h"
#include "../gui/fbwatch.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define FAIL(...) do { snprintf(du_err, sizeof du_err, __VA_ARGS__); return -1; } while (0)

// lsnes: one screenshot per frame, speed driven by the lead of the candidate (read from the feed header at byte 28)
const char DP_LSNES_WATCH_LUA[] =
"local speed\n"
"function on_frame()\n"
"    local frame = movie.currentframe()\n"
"    if frame < 1 or frame > last_frame then return end\n"
"    assert(movie.readonly(), \"lsnes movie is not in playback mode\")\n"
"    gui.screenshot(\"frame.tmp.png\")\n"
"    assert(os.rename(\"frame.tmp.png\", \"frame-\" .. frame .. \".png\"))\n"
"    if frame == last_frame then exec(\"quit-emulator\") return end\n"
"    local feed = assert(io.open(\"reference.feed\", \"rb\"))\n"
"    assert(feed:seek(\"set\", 28))\n"
"    local a, b, c, d = assert(feed:read(4)):byte(1, 4)\n"
"    feed:close()\n"
"    local leader = a + b * 256 + c * 65536 + d * 16777216\n"
"    local next_speed = frame > leader + 4 and 0.25 or (frame < leader + 2 and 2 or 1)\n"
"    if next_speed ~= speed then settings.set_speed(next_speed) speed = next_speed end\n"
"end\n";

static volatile sig_atomic_t g_stop;
static void on_sig(int s) { (void)s; g_stop = 1; }
static void trap_signals(void) {
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = on_sig;
    sigaction(SIGINT, &sa, NULL); sigaction(SIGTERM, &sa, NULL);
}

void *dp_watch_feed_open(const char *path) { return dp_md_ref_feed_open(path, 1); }

int dp_watch_candidate_args(Strv *cmd, const WatchOpts *w) {
    sv_add(cmd, "--watch"); sv_addf(cmd, "%d", 60);   // the window cap; the pace comes from DP_WATCH_FPS
    if (w->mapwin) sv_add(cmd, "--mapwin");
    sv_add(cmd, "--max-total"); sv_add(cmd, "0");   // a watch lasts as long as the movie: no step wall
    char stamp[32]; time_t t = time(NULL); strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    char *dir = NULL;
    if (w->flight_dir) dir = strdup(w->flight_dir);
    else if (asprintf(&dir, "output/watch/flight-%s-%s", w->tag ? w->tag : "movie", stamp) < 0) dir = NULL;
    if (!dir) FAIL("out of memory");
    char *abs = du_resolve(dir); free(dir);
    if (!du_mkdir_p(abs)) { char *e = strdup(du_err); snprintf(du_err, sizeof du_err, "cannot create %s: %s", abs, e); free(e); free(abs); return -1; }
    sv_add(cmd, "--flight-dir"); sv_add(cmd, abs); free(abs);
    if (w->flight_mb >= 0) { sv_add(cmd, "--flight-mb"); sv_addf(cmd, "%ld", w->flight_mb); }
    if (w->flight_disk_every >= 0) { sv_add(cmd, "--flight-disk-every"); sv_addf(cmd, "%ld", w->flight_disk_every); }
    if (w->diverge_pct >= 0) { sv_add(cmd, "--diverge-pct"); sv_addf(cmd, "%g", w->diverge_pct); }
    { const char *df = getenv("DEEPEEL_WATCH_DIVERGE_FRAMES"); sv_add(cmd, "--diverge-frames"); sv_add(cmd, df && *df ? df : "60"); }   // a second of difference: emulators boot a few frames apart
    if (w->stop_on_diverge) sv_add(cmd, "--stop-on-diverge");
    return 0;
}

// FLIGHT-DUMP lines (src/explore/flightrec.c) are the explorer's screen-divergence verdicts; every watch records them in the
// candidate's log, so the summary is common to all platforms.
static char g_ref_dsy[1024];   // the reference's DSY4 of the running watch (set by dp_watch_bizhawk): the autopsy compares against it

static void shq(FILE *f, const char *s) { fputc('\'', f); for (; *s; s++) { if (*s == '\'') fputs("'\\''", f); else fputc(*s, f); } fputc('\'', f); }

// The automatic autopsy of a screen divergence: the flight bundle holds the candidate's last frames in full (every domain, DSY);
// they are compared domain by domain with the reference's DSY4 over the same frames, and the persistent differences (the ones that
// survive the next frames, not the capture-phase noise) are reported with their first bytes.  The text goes to <bundle>/autopsy.txt
// and `out`.  DEEPEEL_AUTOPSY_LAG shifts the reference's frame label (candidate N pairs with reference N - lag), DEEPEEL_AUTOPSY_ARGS adds
// comparator options (e.g. "--ignore wram:1c00-2900").  A cycle-level follow-up is printed: the replay from the bundle's snapshot with the
// write probe on the first differing address.
static void autopsy(const char *bundle, FILE *out) {
    if (!g_ref_dsy[0] || access(g_ref_dsy, R_OK)) return;
    char *st = du_fmt("%s/state.dsy", bundle), *rep = du_fmt("%s/autopsy.txt", bundle);
    if (access(st, R_OK)) { free(st); free(rep); return; }
    // the first candidate frame of the bundle gives the reference record to start from (the reference writes one record per frame, frame 1 first)
    DsyReader r = {0}; r.quiet = 1; DsyRec rec = {0}; long first = -1;
    if (dsy_open(&r, st, 0)) { if (dsy_next(&r, &rec) == 1) first = rec.frame; dsy_rec_free(&rec); dsy_close(&r); }
    if (first < 1) { free(st); free(rep); return; }
    const char *lg = getenv("DEEPEEL_AUTOPSY_LAG"), *ex = getenv("DEEPEEL_AUTOPSY_ARGS");
    long skip = first - 1 - (lg ? atol(lg) : 0); if (skip < 0) skip = 0;
    char *self = du_self_exe(); FILE *cmd = NULL; char *cl = NULL; size_t cn = 0;
    cmd = open_memstream(&cl, &cn);
    shq(cmd, self ? self : "deepeel"); fprintf(cmd, " desync "); shq(cmd, st); fputc(' ', cmd); shq(cmd, g_ref_dsy);
    fprintf(cmd, " --offset-b %ld --persist 3 --ranges --show 4 %s 2>&1", skip, ex ? ex : ""); fclose(cmd);
    FILE *o = fopen(rep, "w"), *p = popen(cl, "r");
    char line[512];
    fprintf(out, "watch: autopsy of %s (candidate frames from %ld, reference record offset %ld)\n", bundle, first, skip);
    if (o) fprintf(o, "autopsy: candidate %s vs reference %s, reference offset %ld\n", st, g_ref_dsy, skip);
    while (p && fgets(line, sizeof line, p)) {
        if (strstr(line, "only in A")) continue;   // the candidate captures every domain, the reference only its own: not a difference
        fputs("  | ", out); fputs(line, out); if (o) fputs(line, o); }
    if (p) pclose(p);
    const char *hint = "replay with the cycle-stamped write probe on the first differing address: DEEPEEL_SAT_WATCHW=<phys addr>:<len> (candidate) and REF_WATCHW=<same> (Saturnus) from the bundle's snapshots/";
    fprintf(out, "  | %s\n", hint); if (o) { fprintf(o, "%s\n", hint); fclose(o); }
    // the machine states the flight recorder kept for this divergence: a replay starts from the earliest one, not from frame 0
    char *sd = du_fmt("%s/snapshots", bundle); DIR *dd = opendir(sd); long lo = -1, hi = -1, n = 0, at = 0;
    const char *bn = strrchr(bundle, '/'); if (sscanf(bn ? bn + 1 : bundle, "diverge-f%ld", &at) != 1) at = 0;
    for (struct dirent *e; dd && (e = readdir(dd));) { long f; if (sscanf(e->d_name, "f%ld.state", &f) == 1) { n++; if (lo < 0 || f < lo) lo = f; if (f > hi) hi = f; } }
    if (dd) closedir(dd);
    if (n) fprintf(out, "  | reload: %ld machine state(s) f%ld..f%ld in %s (earliest %ld frame(s) before the divergence at f%ld): deepeel ... --from-state %s/f%ld.state\n", n, lo, hi, sd, at - lo, at, sd, lo);
    free(sd);
    free(cl); free(self); free(st); free(rep);
}

// the watches whose candidate logs to the terminal: the first divergence bundle of the flight directory (diverge-f<N>, smallest N)
static void autopsy_first_bundle(const char *flight_dir, FILE *out) {
    if (!flight_dir || !*flight_dir) return;
    DIR *d = opendir(flight_dir); if (!d) return;
    long best = -1; struct dirent *e;
    while ((e = readdir(d))) { long n; if (sscanf(e->d_name, "diverge-f%ld", &n) == 1 && (best < 0 || n < best)) best = n; }
    closedir(d);
    if (best < 0) { fprintf(out, "watch: no divergence bundle in %s\n", flight_dir); return; }
    char *b = du_fmt("%s/diverge-f%ld", flight_dir, best); autopsy(b, out); free(b);
}

int dp_watch_verdict(const char *log, FILE *out) {
    FILE *f = fopen(log, "r"); if (!f) return 0;
    char line[1024]; int n = 0; unsigned long long first = 0, worst = 0; double worst_pct = -1;
    while (fgets(line, sizeof line, f)) {
        char *k = strstr(line, "FLIGHT-DUMP ["); if (!k) continue;
        unsigned long long fr; double pct;
        char *fp = strstr(k, "frame="), *dp = strstr(k, "diff=");
        if (!fp || !dp || sscanf(fp, "frame=%llu", &fr) != 1 || sscanf(dp, "diff=%lf", &pct) != 1) continue;
        if (!n++) first = fr;
        if (pct > worst_pct) { worst_pct = pct; worst = fr; }
        char *end = strstr(k, "-> "); char *sp = end ? strchr(end + 3, ' ') : NULL;
        fprintf(out, "watch: divergence frame %llu: %.2f%% of the screen differs%s%.*s\n", fr, pct, end ? " (bundle " : "", end ? (int)((sp ? sp : strchr(end, '\n')) - (end + 3)) : 0, end ? end + 3 : "");
        if (n == 1 && end) { char bd[1024]; const char *e2 = end + 3; size_t l = strcspn(e2, " \n"); if (l < sizeof bd) { memcpy(bd, e2, l); bd[l] = 0; autopsy(bd, out); } }
    }
    fclose(f);
    if (n) fprintf(out, "watch: verdict DESYNC: %d screen divergence(s), first at frame %llu, worst %.2f%% at frame %llu (log %s)\n", n, first, worst_pct, worst, log);
    else fprintf(out, "watch: verdict: no screen divergence recorded (log %s)\n", log);
    return n;
}

static int poll_child(pid_t p, int *rc) {
    int st; pid_t r = waitpid(p, &st, WNOHANG);
    if (r != p) return 0;
    *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
    return 1;
}

void dp_watch_reap(pid_t reference, pid_t candidate) {
    if (reference > 0) { killpg(reference, SIGTERM); kill(reference, SIGTERM); }
    if (candidate > 0) kill(candidate, SIGTERM);
    if (reference > 0) {   // up to 5 s to leave (a capture writer flushes its table), then the hard kill
        int gone = 0;
        for (int i = 0; i < 100 && !(gone = waitpid(reference, NULL, WNOHANG) != 0); i++) usleep(50000);
        killpg(reference, SIGKILL);
        if (!gone) waitpid(reference, NULL, 0);
    }
    if (candidate > 0) waitpid(candidate, NULL, 0);
}

int dp_watch_pump_png(pid_t reference, pid_t candidate, const char *dir, void *feedp, long total) {
    DpMdRefFeed *feed = feedp; int rc = 0; long frame = 1; int ref_rc = 0, ref_gone = 0;
    trap_signals();
    while (frame <= total && !g_stop) {
        if (poll_child(candidate, &rc)) return rc;
        char *png = NULL; if (asprintf(&png, "%s/frame-%ld.png", dir, frame) < 0) FAIL("out of memory");
        int have = access(png, R_OK) == 0;
        if ((long)feed->leader < frame || !have) {
            if (!ref_gone && poll_child(reference, &ref_rc)) ref_gone = 1;
            if (ref_gone && !have) { free(png); FAIL("the reference exited (status %d) before rendering frame %ld", ref_rc, frame); }
            static time_t last_note;
            if (time(NULL) - last_note >= 5) { last_note = time(NULL); fprintf(stderr, "watch: waiting for frame %ld (candidate leader %u, reference image %s)\n", frame, (unsigned)feed->leader, have ? "ready" : "not yet"); }
            free(png); usleep(1000); continue;
        }
        int w, h; uint32_t *px = dp_img_load(png, &w, &h);
        if (!px) { if (rc % 100 == 0) fprintf(stderr, "watch: frame %ld not decodable yet (%d)\n", frame, rc); free(png); usleep(2000); if (access(png, R_OK) == 0 && ++rc > 500) FAIL("frame %ld: not a decodable PNG", frame); continue; }
        rc = 0;
        if (w < 1 || h < 1 || w > 512 || h > 478) { free(px); free(png); FAIL("unexpected reference image size %dx%d", w, h); }
        int sx = w > DP_MDRF_MAX_W ? 2 : 1, sy = h > DP_MDRF_MAX_H ? 2 : 1, ow = w / sx, oh = h / sy;   // nearest-neighbour halving of the hi-res modes
        uint32_t *out = malloc((size_t)ow * oh * sizeof *out);
        for (int y = 0; y < oh; y++) for (int x = 0; x < ow; x++) out[y * ow + x] = px[(y * sy) * w + x * sx];
        dp_md_ref_publish(feed, out, ow, oh, (uint32_t)frame, (uint32_t)total, frame == total);
        free(out); free(px); unlink(png); free(png);
        frame++;
    }
    if (g_stop) { dp_watch_reap(reference, candidate); return 130; }
    fprintf(stderr, "watch: %ld reference frame(s) published\n", total);
    for (;;) { if (poll_child(candidate, &rc)) return rc; if (g_stop) { dp_watch_reap(reference, candidate); return 130; } usleep(50000); }
}

// ------------------------------------------------------------------------------------------------ BizHawk tiles
typedef struct { const char *sys, *core, *wbx, *name, *extra; int has_play; } BhSys;




static char *bizhawk_version(const char *hawk) {
    char *p = du_fmt("%s/src/BizHawk.Common/VersionInfo.cs", hawk); size_t n; uint8_t *d = du_read_file(p, &n); free(p);
    if (!d) return strdup("?");
    char *s = strstr((char *)d, "MainVersion = \""), *r = strdup("?");
    if (s) { s += 15; char *e = strchr(s, '"'); if (e) { free(r); r = strndup(s, (size_t)(e - s)); } }
    free(d); return r;
}

static pid_t spawn_bh(const char *bh, const char *hawk, const char *core, const char *rom, const char *masks, const char *dsy, long n, const char *feed, const char *log) {
    Strv env = {0};
    const char *rng = getenv("BIZHAWK_DSY_RANGE");
    sv_addf(&env, "BIZHAWK_DSY_RANGE=%s", rng ? rng : "0-0");
    sv_addf(&env, "BIZHAWK_FEED=%s", feed); sv_add(&env, "BIZHAWK_FEED_SYNC=1");
    if (!strcmp(core, "sat")) sv_add(&env, "BIZHAWK_SAT_MASK16=1");
    pid_t p = dp_bizhawk_spawn(bh, hawk, core, rom, masks, dsy, n, &env, log);
    sv_free(&env); return p;
}

int dp_watch_bizhawk(const WatchBizhawk *b, const WatchOpts *w) {
    if (!b->lr_core && !b->reference_cmd && b->movie && (du_has_suffix(b->movie, ".vbm") || du_has_suffix(b->movie, ".vmv")))
        FAIL("VBM watch requires an explicit --reference CORE.so or --reference-producer CMD; BizHawk is not the VBM recorder");
    const DpPlatInfo *pf = dp_platform_find(b->system);
    BhSys own = { "", "", NULL, "", "", 0 }; const BhSys *sy = NULL;
    if (pf && pf->bh_core) { own = (BhSys){ pf->id, pf->bh_core, pf->bh_wbx, pf->bh_label, pf->bh_extra, pf->bh_play }; sy = &own; }
    static const BhSys LR = { "", "", NULL, "libretro core", "", 0 };
    if (!sy && (b->lr_core || b->reference_cmd)) sy = &LR;
    if (!sy) FAIL("no BizHawk reference core for %s (md pce nes sms ngp; --reference CORE.so for a libretro core)", b->system);
    char *bh = NULL, *hawk = NULL;
    if (!b->lr_core && !b->reference_cmd && !dp_bizhawk_prepare(sy->wbx, &bh, &hawk)) return -1;
    const char *td = getenv("TMPDIR"); if (!td) td = "output/watch"; char *tmp = du_resolve(td); du_mkdir_p(tmp);
    char *masks = du_fmt("%s/watch_%s.masks", tmp, b->system), *feed = du_fmt("%s/watch_%s.feed", tmp, b->system), *feed2 = du_fmt("%s/watch_%s.feed2", tmp, b->system);
    const int saturn = !strcmp(b->system, "saturn");
    long n;
    if (saturn && !b->movie) {   // attract: no movie, the masks file (RTC header, neutral input) comes from the caller
        const char *mk = getenv("DEEPEEL_SAT_MASKS");
        if (!mk || b->frames <= 0) FAIL("a movie-less Saturn watch needs DEEPEEL_SAT_MASKS and --frames");
        free(masks); masks = strdup(mk); n = b->frames;
    } else if (saturn) {
        n = dp_bizhawk_write_saturn_masks(b->movie, masks, b->frames);
        if (n < 0) return -1;
    } else if (!strcmp(b->system, "gba")) {
        n = dp_write_gba_masks(b->movie, masks, b->frames);
        if (n < 0) return -1;
    } else {
        size_t nm;
        uint8_t *mk = dp_movie_masks(b->movie, &nm);
        if (!mk) return -1;
        free(mk);
        if (!dp_bizhawk_write_masks(b->movie, masks, (long)nm)) FAIL("cannot write %s", masks);
        n = b->frames > 0 && b->frames < (long)nm ? b->frames : (long)nm;
    }
    const char *core = sy->core; char *refname = sy->name ? strdup(sy->name) : NULL, *refname2 = NULL; const char *other = NULL;
    if (b->reference_cmd) { const char *nm = getenv("DEEPEEL_REF_NAME"); if (!nm || !*nm) nm = getenv("DEEPEEL_SAT_REF_NAME"); free(refname); refname = strdup(nm && *nm ? nm : saturn ? "Saturnus 2.2.1" : "reference"); core = saturn ? "satref" : "ref"; }
    if (!strcmp(b->system, "pce")) {   // the core that recorded the movie: PCEHawk (BizHawk <= 2.4) or TurboNyma (Mednafen)
        const char *pc = getenv("PCE_REF_CORE");
        core = pc ? pc : dp_movie_core_is_pcehawk(b->movie) ? "pcehawk" : "pce";
        char *v = bizhawk_version(hawk);
        refname = du_fmt(!strcmp(core, "pcehawk") ? "BizHawk %s PCEHawk" : "BizHawk %s TurboNyma (Mednafen 1.32.1)", v);
        other = !strcmp(core, "pcehawk") ? "pce" : "pcehawk";
        refname2 = du_fmt(!strcmp(other, "pcehawk") ? "BizHawk %s PCEHawk" : "BizHawk %s TurboNyma (Mednafen 1.32.1)", v);
        free(v); fprintf(stderr, "watch: reference core %s\n", core);
    }
    DpMdRefFeed *f1 = dp_md_ref_feed_open(feed, 1); if (!f1) FAIL("cannot create %s", feed);
    char *log1 = du_fmt("%s/watch_%s.log", tmp, b->system), *dsy1 = du_fmt("%s/watch_%s.%s.dsy", tmp, b->system, core);
    snprintf(g_ref_dsy, sizeof g_ref_dsy, "%s", dsy1);
    pid_t bh1, bh2 = -1;
    if (b->reference_cmd) {   // a native producer: it publishes the feed; `desync ingest` writes its DSY4 (refpipe.h)
        Proc r = {0}; char *self2 = du_self_exe();
        const char *run = getenv("XDG_RUNTIME_DIR");   // the pipe needs a POSIX file system, TMPDIR may not be one
        char *pipe = du_fmt("%s/deepeel-ref-%ld.pipe", run && *run ? run : "/tmp", (long)getpid());
        sv_add(&r.argv, self2 ? self2 : "deepeel"); sv_add(&r.argv, "desync"); sv_add(&r.argv, "ingest");
        sv_add(&r.argv, pipe); sv_add(&r.argv, getenv("DEEPEEL_SAT_NO_DSY") ? "-" : dsy1);
        sv_add(&r.argv, "--aligned"); sv_add(&r.argv, "--platform"); sv_add(&r.argv, b->system); sv_add(&r.argv, "--timeout"); sv_add(&r.argv, "86400");   // a paused window stalls the producer
        if (!saturn) { sv_add(&r.argv, "--feed"); sv_add(&r.argv, feed); }   // the Saturn producers publish the feed themselves
        sv_add(&r.argv, "--"); sv_add(&r.argv, "/bin/sh"); sv_add(&r.argv, "-c"); sv_add(&r.argv, b->reference_cmd);
        sv_addf(&r.env, "DEEPEEL_REF_FEED=%s", feed);
        sv_addf(&r.env, "DEEPEEL_SAT_MASKS=%s", masks);
        sv_addf(&r.env, "DEEPEEL_SAT_ROM=%s", b->rom);
        sv_addf(&r.env, "DEEPEEL_SAT_FRAMES=%ld", n);
        sv_addf(&r.env, "DEEPEEL_REF_MASKS=%s", masks);   // the same three for any platform
        sv_addf(&r.env, "DEEPEEL_REF_ROM=%s", b->rom);
        sv_addf(&r.env, "DEEPEEL_REF_FRAMES=%ld", n);
        if (b->bios) sv_addf(&r.env, "BIZHAWK_SAT_BIOS=%s", b->bios);
        r.log = log1;
        bh1 = du_spawn(&r, NULL);
    } else if (b->lr_core) {   // any libretro core: the executable's own lr-feed producer
        Proc r = {0}; char *self2 = du_self_exe();
        sv_add(&r.argv, self2 ? self2 : "deepeel"); sv_add(&r.argv, "desync"); sv_add(&r.argv, "lr-feed");
        sv_add(&r.argv, b->lr_core); sv_add(&r.argv, b->rom); sv_add(&r.argv, b->movie); sv_add(&r.argv, feed);
        sv_add(&r.argv, "--frames"); sv_addf(&r.argv, "%ld", n); r.log = log1;
        bh1 = du_spawn(&r, NULL);
    } else bh1 = spawn_bh(bh, hawk, core, b->rom, masks, dsy1, n, feed, log1);
    if (bh1 < 0) return -1;
    if (b->reference_only) {   // no candidate: the reference tile alone, paced by the feed leader
        setenv("DEEPEEL_REF_FEED", feed, 1);
        if (refname) setenv("DEEPEEL_REF_NAME", refname, 1);
        if (!getenv("DP_WATCH_FPS")) setenv("DP_WATCH_FPS", "60", 0);
        if (dp_fbwatch_start("deepeel saturn watch") != 0) { dp_watch_reap(bh1, -1); FAIL("no SDL2 viewer for the reference"); }
        dp_fbwatch_caption(du_basename(b->movie));
        trap_signals();
        for (uint64_t fr = 1; fr <= (uint64_t)n && !g_stop; fr++) {
            dp_fbwatch_progress((uint32_t)fr, (uint32_t)n, 0);
            dp_fb_sync_gate(fr);
        }
        dp_fbwatch_progress((uint32_t)n, (uint32_t)n, 1);
        int rr = 0;
        while (!g_stop && !poll_child(bh1, &rr)) usleep(50000);
        dp_fbwatch_stop();   // bounded watch: close the window when the range ends
        dp_watch_reap(bh1, -1);
        return g_stop ? 130 : 0;
    }
    if (b->third && other) {
        if (!dp_md_ref_feed_open(feed2, 1)) FAIL("cannot create %s", feed2);
        char *log2 = du_fmt("%s/watch_%s.log2", tmp, b->system), *dsy2 = du_fmt("%s/watch_%s.%s.dsy", tmp, b->system, other);
        bh2 = spawn_bh(bh, hawk, other, b->rom, masks, dsy2, n, feed2, log2);
    }
    Proc c = {0};
    for (int i = 0; i < b->prefix->n; i++) sv_add(&c.argv, b->prefix->v[i]);
    if (b->movie) { sv_add(&c.argv, "--tas"); sv_add(&c.argv, b->movie); }
    if (!strcmp(b->system, "gb") || !strcmp(b->system, "gbc") || !strcmp(b->system, "gba")) {
        sv_add(&c.argv, "--replay-only");
        sv_add(&c.argv, "--jobs");
        sv_add(&c.argv, "1");
    } else if (sy->has_play) { sv_add(&c.argv, "--play"); sv_addf(&c.argv, "%ld", n); }
    if (saturn) {
        sv_add(&c.argv, "--dsy-window");
        sv_add(&c.argv, "--dsy-frames");
        sv_addf(&c.argv, "%ld", n);
        if (w->diverge_pct >= 0) { sv_add(&c.argv, "--diverge-pct"); sv_addf(&c.argv, "%g", w->diverge_pct); }   // honoured on Saturn too
    } else if (dp_watch_candidate_args(&c.argv, w) < 0) return -1;
    { char *e = du_fmt("%s", sy->extra); for (char *t = strtok(e, " "); t; t = strtok(NULL, " ")) sv_add(&c.argv, t); free(e); }
    sv_addf(&c.env, "DEEPEEL_REF_FEED=%s", feed);
    if (refname) sv_addf(&c.env, "DEEPEEL_REF_NAME=%s", refname);
    if (bh2 > 0) { sv_addf(&c.env, "DEEPEEL_REF2_FEED=%s", feed2); sv_addf(&c.env, "DEEPEEL_REF2_NAME=%s", refname2); }
    sv_addf(&c.env, "DEEPEEL_PCE_REF_CORE=%s", core);
    sv_addf(&c.env, "DEEPEEL_WATCH_FRAMES=%ld", n);
    if (b->reference_cmd && !saturn) sv_add(&c.env, "DP_WATCH_SMOOTH=0");   // ours shown when made: the reference tile has no buffer either
    {   // replay alignment passes through to the candidate (e.g. a core whose input
        // publication lands one frame after the reference on a given screen)
        const char *shift = getenv("DP_TAS_PAD_SHIFT");
        const char *from = getenv("DP_TAS_PAD_SHIFT_FROM");
        if (shift && *shift) sv_addf(&c.env, "DP_TAS_PAD_SHIFT=%s", shift);
        if (from && *from) sv_addf(&c.env, "DP_TAS_PAD_SHIFT_FROM=%s", from);
    }
    double fps = w->fps >= 0 ? w->fps : getenv("DP_WATCH_FPS") ? atof(getenv("DP_WATCH_FPS")) : 60;
    sv_addf(&c.env, "DP_WATCH_FPS=%g", fps);
    pid_t cand = du_spawn(&c, NULL);
    if (cand < 0) { dp_watch_reap(bh1, -1); return -1; }
    trap_signals();
    int rc = 0;
    uint32_t last_leader = f1->leader; time_t last_move = time(NULL);
    // a loaded host can stall either side for a while: DEEPEEL_WATCH_STALL_S raises the limit
    const char *stall_env = getenv("DEEPEEL_WATCH_STALL_S");
    long stall_s = stall_env && atol(stall_env) > 0 ? atol(stall_env) : 10;
    int reaped = 0;
    while (!(reaped = poll_child(cand, &rc))) {
        if (g_stop) { rc = 130; break; }
        if (b->frames > 0 && (long)f1->leader >= n) break;   // bounded range done: do not wait for the core's own window
        if (f1->leader != last_leader) { last_leader = f1->leader; last_move = time(NULL); }
        else if ((long)f1->leader < n && time(NULL) - last_move > stall_s) {
            fprintf(stderr, "watch: no progress at frame %u after %ld s\n", last_leader, stall_s);
            rc = 124;
            break;
        }
        usleep(100000);
    }
    if (reaped) cand = -1;
    // satref waits for leader+2. An early exit leaves no writer to advance it.
    if (!g_stop && saturn && (long)f1->leader < n) {
        fprintf(stderr, "watch: stopped at frame %u of %ld (status %d)\n", f1->leader, n, rc);
        dp_watch_reap(bh1, cand);
        if (bh2 > 0) dp_watch_reap(bh2, -1);
        autopsy_first_bundle(w->flight_dir ? w->flight_dir : getenv("DEEPEEL_FLIGHT_DIR"), stdout);
        return rc;
    }
    if (!g_stop && bh1 > 0) {   // the candidate finished or stopped: the watch window already shows the reference tiles, let its film run out
        if (cand > 0) { kill(cand, SIGTERM); waitpid(cand, NULL, 0); cand = -1; }
        if (b->frames > 0) fprintf(stderr, "watch: range of %ld frame(s) done; closing the window\n", n);
        else fprintf(stderr, "watch: candidate stopped at frame %u (status %d); the reference keeps playing — Esc in the watch window stops\n", last_leader, rc);
        int rr = 0;
        while (!poll_child(bh1, &rr)) { if (g_stop) break; usleep(100000); }
        if (!g_stop && bh2 > 0) { while (!poll_child(bh2, &rr)) { if (g_stop) break; usleep(100000); } }
        if (!g_stop) { dp_watch_reap(-1, -1); autopsy_first_bundle(w->flight_dir ? w->flight_dir : getenv("DEEPEEL_FLIGHT_DIR"), stdout); return rc; }
    }
    dp_watch_reap(bh1, g_stop ? cand : -1);
    if (bh2 > 0) dp_watch_reap(bh2, -1);
    if (!g_stop) autopsy_first_bundle(w->flight_dir ? w->flight_dir : getenv("DEEPEEL_FLIGHT_DIR"), stdout);
    return rc;
}
