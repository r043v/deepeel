// The generic watch of `deepeel desync run --watch`: reference producers publish into the shared framebuffer feed
// (src/explore/md_ref_feed.h) that the m0boy window shows next to its own screen.  No script, no Python.
#define _GNU_SOURCE
#include "desync_watch.h"
#include "dppng.h"
#include "dpmasks.h"
#include "../explore/md_ref_feed.h"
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
    if (w->stop_on_diverge) sv_add(cmd, "--stop-on-diverge");
    return 0;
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
    if (reference > 0) { usleep(200000); killpg(reference, SIGKILL); waitpid(reference, NULL, 0); }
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
static const BhSys BH[] = {
    { "md", "gen", "gpgx", "BizHawk Genesis Plus GX", "--max-total 2000000000", 0 },
    { "pce", "pce", "turbo", NULL, "", 1 },
    { "nes", "nes", NULL, "BizHawk NesHawk", "", 1 },
    { "sms", "sms", NULL, "BizHawk SMSHawk", "", 1 },
    { "ngp", "ngp", "ngp", "BizHawk NeoPop", "--replay-only --no-sessions --no-event-probes --no-tas-ckpt --max-total 0", 0 },
};

static char *xfmt(const char *fmt, ...) { va_list ap; va_start(ap, fmt); char *t = NULL; if (vasprintf(&t, fmt, ap) < 0) t = NULL; va_end(ap); return t; }

static int movie_core_is_pcehawk(const char *movie) {
    size_t n; uint8_t *h = du_zip_member(movie, "Header.txt", &n);
    if (!h) return 0;
    int r = strstr((char *)h, "Core PCEHawk") != NULL; free(h); return r;
}

static char *bizhawk_version(const char *hawk) {
    char *p = xfmt("%s/src/BizHawk.Common/VersionInfo.cs", hawk); size_t n; uint8_t *d = du_read_file(p, &n); free(p);
    if (!d) return strdup("?");
    char *s = strstr((char *)d, "MainVersion = \""), *r = strdup("?");
    if (s) { s += 15; char *e = strchr(s, '"'); if (e) { free(r); r = strndup(s, (size_t)(e - s)); } }
    free(d); return r;
}

static pid_t spawn_bh(const char *bh, const char *hawk, const char *core, const char *rom, const char *masks, const char *dsy, long n, const char *feed, const char *log) {
    Proc p = {0};
    sv_add(&p.argv, "mono"); sv_add(&p.argv, bh); sv_add(&p.argv, core); sv_add(&p.argv, rom); sv_add(&p.argv, masks); sv_add(&p.argv, dsy); sv_addf(&p.argv, "%ld", n);
    const char *rng = getenv("BIZHAWK_DSY_RANGE");
    sv_addf(&p.env, "BIZHAWK_DSY_RANGE=%s", rng ? rng : "0-0");
    char *ld = xfmt("LD_LIBRARY_PATH=%s/Assets/dll", hawk); sv_add(&p.env, ld); free(ld);
    sv_addf(&p.env, "BIZHAWK_FEED=%s", feed); sv_add(&p.env, "BIZHAWK_FEED_SYNC=1");
    p.log = log;
    return du_spawn(&p, NULL);
}

int dp_watch_bizhawk(const WatchBizhawk *b, const WatchOpts *w) {
    const BhSys *sy = NULL; for (size_t i = 0; i < sizeof BH / sizeof *BH; i++) if (!strcmp(BH[i].sys, b->system)) sy = &BH[i];
    if (!sy) FAIL("no BizHawk reference core for %s (md pce nes sms ngp)", b->system);
    const char *home = getenv("HOME"), *hd = getenv("BIZHAWK_DIR");
    char *hawk = hd ? strdup(hd) : xfmt("%s/dev/BizHawk", home ? home : ".");
    char *self = du_self_exe(), *sd = self ? du_dirname(self) : strdup(".");
    const char *be = getenv("BIZHAWK_DSY");
    char *bh = be ? strdup(be) : xfmt("%s/../tools/bizhawk_dsy/bin/Release/net48/bizhawk_dsy.exe", sd);
    if (!du_is_file(bh)) { free(bh); bh = xfmt("%s/../tools/bizhawk_dsy/bin/Debug/net48/bizhawk_dsy.exe", sd); }
    if (!du_is_file(bh)) FAIL("bizhawk_dsy.exe not found (build tools/bizhawk_dsy or set BIZHAWK_DSY)");
    if (!du_which("mono")) FAIL("mono is required to run the BizHawk reference");
    char *bdir = du_dirname(bh);
    if (sy->wbx) {   // the waterbox image the core loads, unpacked once next to the tool
        char *dst = xfmt("%s/dll/%s.wbx", bdir, sy->wbx);
        if (!du_is_file(dst)) {
            char *dd = xfmt("%s/dll", bdir); du_mkdir_p(dd); free(dd);
            char *src = xfmt("%s/Assets/dll/%s.wbx.zst", hawk, sy->wbx);
            Proc p = {0}; sv_add(&p.argv, "zstd"); sv_add(&p.argv, "-d"); sv_add(&p.argv, "-q"); sv_add(&p.argv, "-f"); sv_add(&p.argv, src); sv_add(&p.argv, "-o"); sv_add(&p.argv, dst);
            int rc = du_run(&p, NULL); free(src);
            if (rc) FAIL("cannot unpack %s.wbx (zstd -d failed)", sy->wbx);
        }
        free(dst);
    }
    const char *td = getenv("TMPDIR"); if (!td) td = "output/watch"; char *tmp = du_resolve(td); du_mkdir_p(tmp);
    char *masks = xfmt("%s/watch_%s.masks", tmp, b->system), *feed = xfmt("%s/watch_%s.feed", tmp, b->system), *feed2 = xfmt("%s/watch_%s.feed2", tmp, b->system);
    size_t nm; uint8_t *mk = dp_movie_masks(b->movie, &nm);
    if (!mk) return -1;
    if (!du_write_file(masks, mk, nm)) { free(mk); FAIL("cannot write %s", masks); }
    free(mk);
    long n = b->frames > 0 && b->frames < (long)nm ? b->frames : (long)nm;
    const char *core = sy->core; char *refname = sy->name ? strdup(sy->name) : NULL, *refname2 = NULL; const char *other = NULL;
    if (!strcmp(b->system, "pce")) {   // the core that recorded the movie: PCEHawk (BizHawk <= 2.4) or TurboNyma (Mednafen)
        const char *pc = getenv("PCE_REF_CORE");
        core = pc ? pc : movie_core_is_pcehawk(b->movie) ? "pcehawk" : "pce";
        char *v = bizhawk_version(hawk);
        refname = xfmt(!strcmp(core, "pcehawk") ? "BizHawk %s PCEHawk" : "BizHawk %s TurboNyma (Mednafen 1.32.1)", v);
        other = !strcmp(core, "pcehawk") ? "pce" : "pcehawk";
        refname2 = xfmt(!strcmp(other, "pcehawk") ? "BizHawk %s PCEHawk" : "BizHawk %s TurboNyma (Mednafen 1.32.1)", v);
        free(v); fprintf(stderr, "watch: reference core %s\n", core);
    }
    DpMdRefFeed *f1 = dp_md_ref_feed_open(feed, 1); if (!f1) FAIL("cannot create %s", feed);
    char *log1 = xfmt("%s/watch_%s.log", tmp, b->system), *dsy1 = xfmt("%s/watch_%s.%s.dsy", tmp, b->system, core);
    pid_t bh1 = spawn_bh(bh, hawk, core, b->rom, masks, dsy1, n, feed, log1), bh2 = -1;
    if (bh1 < 0) return -1;
    if (b->third && other) {
        if (!dp_md_ref_feed_open(feed2, 1)) FAIL("cannot create %s", feed2);
        char *log2 = xfmt("%s/watch_%s.log2", tmp, b->system), *dsy2 = xfmt("%s/watch_%s.%s.dsy", tmp, b->system, other);
        bh2 = spawn_bh(bh, hawk, other, b->rom, masks, dsy2, n, feed2, log2);
    }
    Proc c = {0};
    for (int i = 0; i < b->prefix->n; i++) sv_add(&c.argv, b->prefix->v[i]);
    sv_add(&c.argv, "--tas"); sv_add(&c.argv, b->movie);
    if (sy->has_play) { sv_add(&c.argv, "--play"); sv_addf(&c.argv, "%ld", n); }
    if (dp_watch_candidate_args(&c.argv, w) < 0) return -1;
    { char *e = xfmt("%s", sy->extra); for (char *t = strtok(e, " "); t; t = strtok(NULL, " ")) sv_add(&c.argv, t); free(e); }
    sv_addf(&c.env, "DEEPEEL_REF_FEED=%s", feed);
    if (refname) sv_addf(&c.env, "DEEPEEL_REF_NAME=%s", refname);
    if (bh2 > 0) { sv_addf(&c.env, "DEEPEEL_REF2_FEED=%s", feed2); sv_addf(&c.env, "DEEPEEL_REF2_NAME=%s", refname2); }
    sv_addf(&c.env, "DEEPEEL_PCE_REF_CORE=%s", core);
    sv_addf(&c.env, "DEEPEEL_WATCH_FRAMES=%ld", n);
    double fps = w->fps >= 0 ? w->fps : getenv("DP_WATCH_FPS") ? atof(getenv("DP_WATCH_FPS")) : 60;
    sv_addf(&c.env, "DP_WATCH_FPS=%g", fps);
    pid_t cand = du_spawn(&c, NULL);
    if (cand < 0) { dp_watch_reap(bh1, -1); return -1; }
    trap_signals();
    int rc = 0;
    while (!poll_child(cand, &rc)) { if (g_stop) { rc = 130; break; } usleep(100000); }
    dp_watch_reap(bh1, g_stop ? cand : -1);
    if (bh2 > 0) dp_watch_reap(bh2, -1);
    return rc;
}
