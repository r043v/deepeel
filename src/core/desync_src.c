// desync_src.c: reference producers for md / nes / pce / sms / ngp (BizHawk) and any libretro core; see desync_src.h.
#define _GNU_SOURCE
#include "desync/screencmp.h"
#include "desync_src.h"
#include "core/dpmachine.h"
#include "dsy_capture.h"
#include "dsy4/refpipe.h"
#include "dsy4/reader.h"
#include "platforms.h"
#include "dpmasks.h"
#include "dpmovie.h"
#include "dputil.h"
#include "desync/ref_feed.h"
#include "desync/libretro.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int usage(const char *who, const char *msg) { fprintf(stderr, "%s: %s\n", who, msg); return 2; }
#define FAILF(...) do { snprintf(du_err, sizeof du_err, __VA_ARGS__); return 0; } while (0)

// ------------------------------------------------------------------------------------------------ BizHawk plumbing
int dp_movie_core_is_pcehawk(const char *movie) {
    size_t n; uint8_t *h = du_zip_member(movie, "Header.txt", &n);
    if (!h) return 0;
    int r = strstr((char *)h, "Core PCEHawk") != NULL; free(h); return r;
}
// The BizHawk Game Boy core that recorded a movie: GBHawk/SubGBHawk, Gambatte with the DMG BootROM (GB_Firmware_World in the header), plain Gambatte
const char *dp_gb_movie_core(const char *movie) {
    size_t n; uint8_t *h = du_zip_member(movie, "Header.txt", &n);
    const char *r = "gb";
    if (h) { if (strstr((char *)h, "Core GBHawk") || strstr((char *)h, "Core SubGBHawk")) r = "gbhawk"; else if (strstr((char *)h, "GB_Firmware_World")) r = "gbbios"; free(h); }
    return r;
}
int dp_bizhawk_core_of(const char *platform, const char **core, const char **wbx) {
    if (!strcmp(platform, "pcehawk")) { *core = "pcehawk"; *wbx = NULL; return 1; }   // the core that recorded old PCE movies, not a platform
    if (!strcmp(platform, "gen")) platform = "md";
    const DpPlatInfo *p = dp_platform_find(platform);
    if (!p || !p->bh_core) return 0;
    *core = p->bh_core; *wbx = p->bh_wbx; return 1;
}

int dp_bizhawk_prepare(const char *wbx, char **bh_out, char **hawk_out) {
    const char *home = getenv("HOME"), *hd = getenv("BIZHAWK_DIR");
    char *hawk = hd ? strdup(hd) : du_fmt("%s/dev/BizHawk", home ? home : ".");
    char *self = du_self_exe(), *sd = self ? du_dirname(self) : strdup(".");
    const char *be = getenv("BIZHAWK_DSY");
    char *bh = be ? strdup(be) : du_fmt("%s/../tools/bizhawk_dsy/bin/Release/net48/bizhawk_dsy.exe", sd);
    if (!du_is_file(bh)) { free(bh); bh = du_fmt("%s/../tools/bizhawk_dsy/bin/Debug/net48/bizhawk_dsy.exe", sd); }
    if (!du_is_file(bh)) FAILF("bizhawk_dsy.exe not found (build tools/bizhawk_dsy or set BIZHAWK_DSY)");
    if (!du_which("mono")) FAILF("mono is required to run the BizHawk reference");
    if (wbx) {   // the waterbox image the core loads, unpacked once next to the tool
        char *bdir = du_dirname(bh), *dst = du_fmt("%s/dll/%s.wbx", bdir, wbx);
        if (!du_is_file(dst)) {
            char *dd = du_fmt("%s/dll", bdir); du_mkdir_p(dd); free(dd);
            char *src = du_fmt("%s/Assets/dll/%s.wbx.zst", hawk, wbx);
            Proc p = {0}; sv_add(&p.argv, "zstd"); sv_add(&p.argv, "-d"); sv_add(&p.argv, "-q"); sv_add(&p.argv, "-f"); sv_add(&p.argv, src); sv_add(&p.argv, "-o"); sv_add(&p.argv, dst);
            int rc = du_run(&p, NULL); free(src);
            if (rc) FAILF("cannot unpack %s.wbx (zstd -d failed)", wbx);
        }
        free(dst); free(bdir);
    }
    *bh_out = bh; *hawk_out = hawk; free(self); free(sd);
    return 1;
}

pid_t dp_bizhawk_spawn(const char *bh, const char *hawk, const char *core, const char *rom, const char *masks, const char *out, long n, const Strv *extra_env, const char *log) {
    // `deepeel desync ingest` supervises the producer: the frames come back through the generic pipe (src/core/refpipe.h) and it
    // writes the DSY4, the .scr and the Watch tile; the pid returned is the supervisor's, it exits once `out` is complete.
    Proc p = {0}; char *self = du_self_exe(), *pipe = du_fmt("%s.pipe", out), *feed = NULL;
    for (int i = 0; extra_env && i < extra_env->n; i++) if (!strncmp(extra_env->v[i], "BIZHAWK_FEED=", 13)) feed = (char *)extra_env->v[i] + 13;
    sv_add(&p.argv, self ? self : "deepeel"); sv_add(&p.argv, "desync"); sv_add(&p.argv, "ingest"); sv_add(&p.argv, pipe); sv_add(&p.argv, out);
    sv_add(&p.argv, "--last"); sv_addf(&p.argv, "%ld", n);
    if (feed) { sv_add(&p.argv, "--feed"); sv_add(&p.argv, feed); }
    sv_add(&p.argv, "--");
    sv_add(&p.argv, "mono"); sv_add(&p.argv, bh); sv_add(&p.argv, core); sv_add(&p.argv, rom); sv_add(&p.argv, masks); sv_add(&p.argv, out); sv_addf(&p.argv, "%ld", n);
    char *ld = du_fmt("LD_LIBRARY_PATH=%s/Assets/dll", hawk); sv_add(&p.env, ld); free(ld);
    if (!strcmp(core, "ngp")) sv_add(&p.env, "DEEPEEL_DSY_SNAP=1");   // one block per record: the stream is a single 1 KiB domain
    char *p2 = du_fmt("%s.p2", masks);   // the second controller, when the movie has one (BIZHAWK_MASKS_P2)
    if (du_is_file(p2)) sv_addf(&p.env, "BIZHAWK_MASKS_P2=%s", p2);
    free(p2);
    for (int i = 0; extra_env && i < extra_env->n; i++) sv_add(&p.env, extra_env->v[i]);
    p.log = log;
    pid_t pid = du_spawn(&p, NULL);
    free(self); free(pipe);
    return pid;
}

// writes the first controller's masks to `path` (n frames) and, when the movie drives a second pad, `path`.p2
int dp_bizhawk_write_masks(const char *movie, const char *path, long n) {
    size_t nm; uint8_t *mk = dp_movie_masks(movie, &nm);
    if (!mk) return 0;
    if ((long)nm < n) n = (long)nm;
    int ok = du_write_file(path, mk, (size_t)n); free(mk);
    char *p2 = du_fmt("%s.p2", path); unlink(p2);
    uint8_t *m2 = ok ? dp_movie_masks_port(movie, 1, &nm) : NULL;
    if (m2) { ok = du_write_file(p2, m2, nm < (size_t)n ? nm : (size_t)n); free(m2); }
    free(p2);
    return ok;
}

// The keys of a GBA movie as its producers read them: u16le per frame, the bits of KEYINPUT, 1 = held.
long dp_write_gba_masks(const char *movie_path, const char *path, long limit) {
    static const uint32_t bit[10] = { DP_IN_B1, DP_IN_B2, DP_IN_SELECT, DP_IN_START, DP_IN_RIGHT, DP_IN_LEFT, DP_IN_UP, DP_IN_DOWN, DP_IN_X, DP_IN_C };
    DpMovie movie;
    if (!dp_movie_load("gba", movie_path, &movie, du_err, sizeof du_err)) return -1;
    const long n = limit > 0 && limit < (long)movie.frames ? limit : (long)movie.frames;
    uint8_t *out = calloc((size_t)n + 1, 2);
    for (long f = 0; out && f < n; f++)
        for (unsigned i = 0; i < 10; i++)
            if (movie.masks[f] & bit[i]) out[2 * f + i / 8] |= (uint8_t)(1u << i % 8);
    const int ok = out && du_write_file(path, out, (size_t)n * 2);
    free(out); dp_movie_free(&movie);
    return ok ? n : -1;
}

// The Saturn watch masks carry the movie's start points next to the inputs: the reference core
// must boot from the same RTC and language as the film (SyncSettings InitialTime/UseRealTime/
// Language), and a 3D-pad movie needs its two analog axes, not only a button bitfield.  Header:
//   "SAT1", mode (0 = digital pad, 1 = 3D pad), language, flags, u32le RTC seconds
// Digital: 2 bytes per frame (the libretro-like bitfield below).  3D pad: 6 bytes per frame,
// button bitfield (0FFFh, the kernel's DpSaturnPad layout), X, Y, L shoulder, R shoulder.
long dp_bizhawk_write_saturn_masks(const char *movie_path, const char *masks, long limit)
{
    DpMovie movie;
    if (!dp_movie_load("saturn", movie_path, &movie, du_err, sizeof du_err)) return -1;
    const long n = limit > 0 && limit < movie.frames ? limit : movie.frames;
    const int analog = movie.saturn_pads != NULL;
    uint32_t rtc = 0;
    const int have_rtc = movie.saturn_initial_time[0] && dp_rtc_parse(movie.saturn_initial_time, &rtc);
    char *p2 = du_fmt("%s.p2", masks);
    FILE *f = fopen(masks, "wb");
    FILE *p2f = NULL;
    unlink(p2);
    int ok = f != NULL;
    if (ok) {
        unsigned char hdr[12] = { 'S', 'A', 'T', '1' };
        hdr[4] = (unsigned char)(analog ? 1 : 0);
        hdr[5] = (unsigned char)movie.saturn_language;
        hdr[6] = (unsigned char)(have_rtc ? 1 : 0);
        hdr[8] = (unsigned char)rtc; hdr[9] = (unsigned char)(rtc >> 8);
        hdr[10] = (unsigned char)(rtc >> 16); hdr[11] = (unsigned char)(rtc >> 24);
        ok = fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr;
    }
    if (ok && !analog && (movie.masks[0] >> 31)) p2f = fopen(p2, "wb");
    if (ok && !analog) {   // the second digital pad, when the movie drives it
        ok = !(movie.masks[0] >> 31) || p2f != NULL;
        for (int port = 0; ok && port < 2; ++port) {
            FILE *out = port ? p2f : f;
            if (!out) continue;
            for (long fr = 0; fr < n; ++fr) {
                static const unsigned retro_bits[] = {4, 5, 6, 7, 0, 8, 11, 3, 1, 9, 10, 12, 13};
                unsigned native = movie.masks[fr] >> (16 * port), pad = 0;
                for (unsigned bit = 0; bit < sizeof retro_bits / sizeof *retro_bits; ++bit)
                    pad |= ((native >> bit) & 1u) << retro_bits[bit];
                if (fputc(pad & 255, out) == EOF || fputc(pad >> 8, out) == EOF) { ok = 0; break; }
            }
        }
    } else if (ok) {   // 3D pad: the SIGMA movie's analog axes drive NiGHTS, a button-only mask desyncs it
        for (long fr = 0; fr < n && ok; ++fr) {
            const DpSaturnPad *pad = &movie.saturn_pads[fr];
            unsigned char rec[6] = { (unsigned char)(pad->buttons & 0xFF), (unsigned char)((pad->buttons >> 8) & 0x0F),
                                     pad->axes[0], pad->axes[1], pad->axes[2], pad->axes[3] };
            ok = fwrite(rec, 1, sizeof rec, f) == sizeof rec;
        }
    }
    if (f && fclose(f)) ok = 0;
    if (p2f && fclose(p2f)) ok = 0;
    free(p2);
    dp_movie_free(&movie);
    if (!ok) { snprintf(du_err, sizeof du_err, "cannot write %s", masks); return -1; }
    return n;
}

// ------------------------------------------------------------------------------------------------ DSY writing

// copies the records of a DSY4 capture whose frame lies in [from, to] into a fresh aligned DSY4 (to <= 0: no upper bound).
// The conversion goes through the shared reader (dsy_reader.h), which rebuilds every record.
// shift: oracle capture index = deepeel frame + shift (a deepeel frame before the first capture repeats the first, the power-on state)
static uint32_t g_wram_cap;   // Game Boy (DMG): GBHawk exposes the 32 KiB CGB bank set, deepeel compares the 8 KiB DMG WRAM
static int dsy_window(const char *in, const char *out, long from, long to, long shift) {
    DsyReader r; if (!dsy_open(&r, in, 1)) FAILF("cannot open %s", in);
    DpDsyWriter w; if (!dp_dsy_open_ex(&w, out, 1, 1)) { dsy_close(&r); FAILF("cannot create %s", out); }
    long written = 0; int first = 1, rc;
    DsyRec rec;
    while ((rc = dsy_next(&r, &rec)) > 0) {
        long df = (long)rec.frame - shift;   // deepeel's frame number of this capture
        int keep = df >= from && (to <= 0 || df <= to);
        unsigned k = 0; const char *nm[64]; const uint8_t *dt[64]; uint32_t ln[64];
        for (unsigned q = 0; q < rec.n && k < 64; q++) {
            uint32_t len = rec.b[q].len;
            if (g_wram_cap && len > g_wram_cap && !strcmp(rec.b[q].name, "wram")) len = g_wram_cap;
            nm[k] = rec.b[q].name; dt[k] = rec.b[q].d; ln[k] = len; k++;
        }
        if (first && shift < 0)
            for (long e = df + shift; e < df; e++)
                if (e >= from && (to <= 0 || e <= to)) { dp_dsy_frame(&w, (uint32_t)e, k, nm, dt, ln); written++; }
        if (keep) { dp_dsy_frame(&w, (uint32_t)df, k, nm, dt, ln); written++; }
        first = 0; dsy_rec_free(&rec);
    }
    dp_dsy_close(&w); dsy_close(&r);
    if (rc < 0) FAILF("%s is damaged", in);
    if (!written) FAILF("%s has no frame in the requested window", in);
    return 1;
}

typedef struct { const char *pos[4]; int np; long frames, from; const char *core, *platform; unsigned lead, at, ins; } RefArgs;
static int parse_ref(const char *who, int argc, char **argv, int need, RefArgs *r, int *rc) {
    r->frames = -1; r->from = 1;
    for (int i = 0; i < argc; i++) {
        const char *o = argv[i];
        if (!strncmp(o, "--", 2)) {
            if (i + 1 >= argc) { *rc = usage(who, "missing option value"); return 0; }
            const char *v = argv[++i];
            if (!strcmp(o, "--frames")) r->frames = atol(v); else if (!strcmp(o, "--from-frame")) r->from = atol(v);
            else if (!strcmp(o, "--core")) r->core = v;
            else if (!strcmp(o, "--platform")) r->platform = v;
            else if (!strcmp(o, "--shift")) { if (sscanf(v, "%u:%u:%u", &r->lead, &r->at, &r->ins) < 1) { *rc = usage(who, "--shift is LEAD[:AT:INS]"); return 0; } }
            else { *rc = usage(who, "unknown option"); return 0; }
        } else if (r->np < 4) r->pos[r->np++] = o; else { *rc = usage(who, "too many arguments"); return 0; }
    }
    if (r->np != need) { *rc = usage(who, "wrong number of arguments"); return 0; }
    if (r->frames == 0 || r->frames < -1 || r->from < 1) { *rc = usage(who, "--frames and --from-frame must be positive"); return 0; }
    return 1;
}

// ------------------------------------------------------------------------------------------------ bizhawk-reference
int dp_desync_bizhawk_reference(int argc, char **argv) {
    RefArgs a = {0}; int rc = 2;
    if (!parse_ref("bizhawk-reference", argc, argv, 4, &a, &rc)) return rc;
    const char *sys = a.pos[0], *rom = a.pos[1], *movie = a.pos[2], *out = a.pos[3], *core, *wbx;
    if (!dp_bizhawk_core_of(sys, &core, &wbx)) return usage("bizhawk-reference", "SYSTEM must be md, nes, pce, sms or ngp");
    if (!strcmp(sys, "pce") && !a.core) { const char *pc = getenv("PCE_REF_CORE"); a.core = pc ? pc : dp_movie_core_is_pcehawk(movie) ? "pcehawk" : NULL; }
    long shift = 0;
    if (!strcmp(sys, "gb")) {   // BizHawk's three Game Boy cores; the movie header says which recorded it. Shifts measured on SML/SML2 (docs/DESYNC.fr.md)
        const char *c = a.core ? a.core : dp_gb_movie_core(movie);
        if (!strcmp(c, "gbhawk")) shift = 333; else if (!strcmp(c, "gbbios")) shift = 334; else if (!strcmp(c, "gb")) shift = -1; else return usage("bizhawk-reference", "unknown --core");
        fprintf(stderr, "bizhawk-reference: Game Boy oracle core %s, capture shift %+ld\n", c, shift);
        core = c; a.core = NULL; g_wram_cap = 0x2000;
    }
    if (a.core) { if (!dp_bizhawk_core_of(a.core, &core, &wbx) && strcmp(a.core, core)) return usage("bizhawk-reference", "unknown --core"); }
    char *bh, *hawk;
    if (!dp_bizhawk_prepare(wbx, &bh, &hawk)) return usage("bizhawk-reference", du_err);
    size_t nm; uint8_t *mk = dp_movie_masks(movie, &nm);
    if (!mk) return usage("bizhawk-reference", du_err);
    long n = a.frames > 0 && a.frames < (long)nm ? a.frames : (long)nm;
    if (a.from > n) { free(mk); return usage("bizhawk-reference", "--from-frame is beyond the movie"); }
    char *masks = du_fmt("%s.masks", out), *raw = du_fmt("%s.raw", out);
    free(mk);
    if (!dp_bizhawk_write_masks(movie, masks, n + (shift > 0 ? shift : 0) + 2)) return usage("bizhawk-reference", du_err);
    Strv env = {0}; sv_add(&env, "BIZHAWK_DSY_RANGE_UNSET=1");   // full domains: the comparison needs every byte
    const char *tt = getenv("DEEPEEL_DSY_TIMING_TRACE");   // set by `desync run --timing-trace`: the core's instruction trace
    if (tt && *tt) {
        sv_addf(&env, "BIZHAWK_TRACE=%s", tt);
        const char *tw = getenv("DEEPEEL_DSY_TIMING_WATCH");   // --timing-watch: the bus writes as well
        if (tw && *tw) sv_add(&env, "BIZHAWK_TRACE_WRITES=1");
        if (a.from > 0) sv_addf(&env, "DEEPEEL_DSY_FROM=%ld", a.from);
    }
    pid_t pid = dp_bizhawk_spawn(bh, hawk, core, rom, masks, raw, n + (shift > 0 ? shift : 0) + 2, &env, NULL);
    if (pid < 0) return usage("bizhawk-reference", "cannot start mono");
    rc = du_wait(pid, 0);
    if (rc) { fprintf(stderr, "bizhawk-reference: bizhawk_dsy exited %d\n", rc); return 1; }
    if (!dsy_window(raw, out, a.from, n, shift)) return usage("bizhawk-reference", du_err);
    { char *p2 = du_fmt("%s.p2", masks); unlink(p2); free(p2); }
    unlink(raw); unlink(masks);
    return 0;
}

// ------------------------------------------------------------------------------------------------ fceux-reference
// FCEUX itself, headless (Qt offscreen), driven by tools/fceux_dsy.lua: it plays the FM2 and writes the 2 KiB work RAM each frame.
// DEEPEEL_FCEUX = the binary (default ~/dev/fceux/build2/src/fceux), DEEPEEL_FCEUX_LUA = the script, DEEPEEL_FCEUX_NEWPPU = 0 for the old PPU.
int dp_desync_fceux_reference(int argc, char **argv) {
    RefArgs a = {0}; int rc = 2;
    if (!parse_ref("fceux-reference", argc, argv, 4, &a, &rc)) return rc;
    const char *sys = a.pos[0], *rom = a.pos[1], *movie = a.pos[2], *out = a.pos[3];
    if (strcmp(sys, "nes")) return usage("fceux-reference", "SYSTEM must be nes");
    if (!du_has_suffix(movie, ".fm2")) return usage("fceux-reference", "FCEUX plays an FM2 film");
    size_t nm; uint8_t *mk = dp_movie_masks(movie, &nm);
    if (!mk) return usage("fceux-reference", du_err);
    free(mk);
    long n = a.frames > 0 && a.frames < (long)nm ? a.frames : (long)nm;
    if (a.from > n) return usage("fceux-reference", "--from-frame is beyond the movie");
    const char *home = getenv("HOME"), *bin = getenv("DEEPEEL_FCEUX"), *lua = getenv("DEEPEEL_FCEUX_LUA"), *np = getenv("DEEPEEL_FCEUX_NEWPPU");
    char *def = du_fmt("%s/dev/fceux/build2/src/fceux", home ? home : "."); if (!bin || !*bin) bin = def;
    if (!lua || !*lua) lua = "tools/fceux_dsy.lua";
    char exe[4096]; ssize_t el = readlink("/proc/self/exe", exe, sizeof exe - 1); exe[el > 0 ? el : 0] = 0;
    char *ed = du_dirname(exe), *luaabs = lua[0] == '/' ? NULL : du_fmt("%s/../%s", ed, lua); free(ed);   // tools/ next to build/
    if (luaabs) lua = luaabs;
    if (access(bin, X_OK)) return usage("fceux-reference", "no FCEUX binary (set DEEPEEL_FCEUX)");
    char cwd[4096]; if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
    char *raw = du_fmt("%s%s.raw", out[0] == '/' ? "" : cwd, out[0] == '/' ? out : du_fmt("/%s", out));   // FCEUX changes directory: absolute paths only
    Proc p = {0};
    sv_add(&p.argv, bin); sv_add(&p.argv, "--newppu"); sv_add(&p.argv, np && *np ? np : "1");
    sv_add(&p.argv, "--loadlua"); sv_add(&p.argv, lua); sv_add(&p.argv, "--playmov"); sv_add(&p.argv, movie); sv_add(&p.argv, rom);
    sv_add(&p.env, "QT_QPA_PLATFORM=offscreen"); sv_addf(&p.env, "DSY_OUT=%s", raw); sv_addf(&p.env, "DSY_FRAMES=%ld", n + 2);
    char *flog = du_fmt("%s.fceux.log", out); p.log = flog; p.timeout = 3600;
    rc = du_run(&p, NULL); (void)rc; free(flog);
    if (!du_is_file(raw)) return usage("fceux-reference", "FCEUX produced no capture (is the Lua script reachable?)");
    {   // the Lua hook wrote a DRP1 stream into a plain file: the generic ingest turns it into the aligned DSY4 window
        char f1[32], f2[32]; snprintf(f1, sizeof f1, "%ld", a.from); snprintf(f2, sizeof f2, "%ld", n);
        char *ia[] = { raw, (char *)out, "--first", f1, "--last", f2, "--aligned" };
        if (dp_desync_ingest(7, ia)) return usage("fceux-reference", "cannot import the FCEUX stream");
    }
    unlink(raw); free(raw); free(def);
    return 0;
}

// ------------------------------------------------------------------------------------------------ libretro
// Movie mask bits (U D L R B A C/Select Start) to libretro joypad ids.  The Genesis Plus GX pad is B=B, A=Y, C=A.
static int g_md;
static uint16_t to_retro(uint8_t m) {
    static const int id[8] = { 4, 5, 6, 7, 0, 8, 2, 3 }, idmd[8] = { 4, 5, 6, 7, 0, 1, 8, 3 };
    const int *t = g_md ? idmd : id;
    uint16_t r = 0;
    for (int i = 0; i < 8; i++) if (m & (1u << i)) r |= (uint16_t)(1u << t[i]);
    return r;
}
static int is_md(const RefArgs *a) {
    if (a->platform) return !strcmp(a->platform, "md");
    const char *e = strrchr(a->pos[1], '.');
    return e && (!strcasecmp(e, ".md") || !strcasecmp(e, ".gen") || !strcasecmp(e, ".smd"));
}
// --shift LEAD:AT:INS: LEAD neutral frames first, INS more after movie frame AT (a core that boots later than the movie's)
static uint8_t *shifted(const uint8_t *m, size_t n, const RefArgs *a, size_t *out) {
    unsigned at = a->at > n ? (unsigned)n : a->at;
    uint8_t *v = calloc(n + a->lead + a->ins + 1, 1);
    memcpy(v + a->lead, m, at); memcpy(v + a->lead + at + a->ins, m + at, n - at);
    *out = n + a->lead + a->ins;
    return v;
}
// every controller the movie drives: pm[port] (NULL for an absent pad)
static void lr_ports(const RefArgs *a, uint8_t *first, size_t nfirst, uint8_t *pm[4], size_t pn[4]) {
    g_md = is_md(a);
    pm[0] = first; pn[0] = nfirst;
    for (int p = 1; p < 4; p++) pm[p] = dp_movie_masks_port(a->pos[2], p, &pn[p]);
    du_err[0] = 0;
    if (a->lead || a->ins) for (int p = 0; p < 4; p++) if (pm[p]) { uint8_t *v = shifted(pm[p], pn[p], a, &pn[p]); if (p) free(pm[p]); pm[p] = v; }   // pm[0] stays the caller's
}
static void lr_input(DpLibretro *lr, uint8_t *const pm[4], const size_t pn[4], long fr) {
    for (int p = 0; p < 4; p++) if (pm[p]) dp_lr_set_input(lr, (unsigned)p, to_retro(fr < (long)pn[p] ? pm[p][fr] : 0));
}
static DpLibretro *lr_start(const char *who, const char *lib, const char *rom, int *rc) {
    char err[256] = "";
    DpLibretro *lr = dp_lr_open(lib, err, sizeof err);
    if (!lr) { fprintf(stderr, "%s: open: %s\n", who, err); *rc = 1; return NULL; }
    if (!dp_lr_load_rom(lr, rom, err, sizeof err)) { fprintf(stderr, "%s: rom: %s\n", who, err); dp_lr_close(lr); *rc = 1; return NULL; }
    return lr;
}

int dp_desync_lr_reference(int argc, char **argv) {
    RefArgs a = {0}; int rc = 2;
    if (!parse_ref("lr-reference", argc, argv, 4, &a, &rc)) return rc;
    size_t nm; uint8_t *mk = dp_movie_masks(a.pos[2], &nm);
    if (!mk) return usage("lr-reference", du_err);
    long n = a.frames > 0 && a.frames < (long)nm ? a.frames : (long)nm;
    uint8_t *pm[4]; size_t pn[4]; lr_ports(&a, mk, nm, pm, pn);
    if (pn[0] > (size_t)n) n = a.frames > 0 && a.frames < (long)pn[0] ? a.frames : (long)pn[0];
    // the frames go through the generic pipe: the shared reader writes the DSY4 and the .scr
    if ((rc = dp_refout_supervise("lr-reference", argc, argv, a.pos[3], a.from, n, NULL, 1)) >= 0) { free(mk); return rc; }
    DpLibretro *lr = lr_start("lr-reference", a.pos[0], a.pos[1], &rc);
    if (!lr) { free(mk); return rc; }
    DpRefOut *o = dp_refout_open();
    if (!o) { free(mk); dp_lr_close(lr); return usage("lr-reference", "cannot open the reference pipe"); }
    const int want_scr = dp_refout_wants_screen();
    static const struct { int id; const char *name; } blk[3] = { { 2, "wram" }, { 3, "vram" }, { 0, "sram" } };
    int ok = 1;
    for (long fr = 0; ok && fr < n; fr++) {
        lr_input(lr, pm, pn, fr);
        dp_lr_advance(lr, 1);
        uint32_t *px = NULL; int w = 0, h = 0;
        if (want_scr) {
            int pitch, fmt; const uint8_t *fb = dp_lr_framebuffer(lr, &w, &h, &pitch, &fmt);
            if (fb && w > 0 && h > 0) { px = malloc((size_t)w * h * 4); dp_lr_to_xrgb(fb, w, h, pitch, fmt, px); }
        }
        const char *bn[3]; const uint8_t *bd[3]; uint32_t bl[3]; unsigned k = 0;
        if (fr + 1 >= a.from) {
            const uint8_t *d[3]; size_t sz[3];
            for (int i = 0; i < 3; i++) { d[i] = dp_lr_memory(lr, blk[i].id, &sz[i]); if (!(d[i] && sz[i])) d[i] = NULL; }
            static uint8_t sw[0x10000];   // the Genesis Plus GX RAM is 16-bit-word swapped: back to the 68000's byte order
            if (g_md && d[0] && sz[0] == sizeof sw) { for (unsigned i = 0; i < sizeof sw; i++) sw[i] = d[0][i ^ 1]; d[0] = sw; }
            for (int i = 0; i < 3; i++) if (d[i]) { bn[k] = blk[i].name; bd[k] = d[i]; bl[k] = (uint32_t)sz[i]; k++; }
        }
        ok = dp_refout_frame(o, (uint32_t)(fr + 1), k, bn, bd, bl, px, w, h);
        free(px);
    }
    dp_refout_close(o); dp_lr_close(lr); free(mk);
    return ok ? 0 : 1;
}


// publishes the core's frames on a reference feed: the shared reader (desync ingest, no DSY) keeps it within two frames of the candidate
int dp_desync_lr_feed(int argc, char **argv) {
    RefArgs a = {0}; int rc = 2;
    if (!parse_ref("lr-feed", argc, argv, 4, &a, &rc)) return rc;
    size_t nm; uint8_t *mk = dp_movie_masks(a.pos[2], &nm);
    if (!mk) return usage("lr-feed", du_err);
    uint8_t *pm[4]; size_t pn[4]; lr_ports(&a, mk, nm, pm, pn);
    long n = a.frames > 0 && a.frames < (long)pn[0] ? a.frames : (long)pn[0];
    if ((rc = dp_refout_supervise("lr-feed", argc, argv, "-", 1, n, a.pos[3], 0)) >= 0) { free(mk); return rc; }
    DpLibretro *lr = lr_start("lr-feed", a.pos[0], a.pos[1], &rc);
    if (!lr) { free(mk); return rc; }
    DpRefOut *o = dp_refout_open();
    if (!o) { free(mk); dp_lr_close(lr); return usage("lr-feed", "cannot open the reference pipe"); }
    int ok = 1;
    for (long fr = 0; ok && fr < n; fr++) {
        lr_input(lr, pm, pn, fr);
        dp_lr_advance(lr, 1);
        int w, h, pitch, fmt; const uint8_t *fb = dp_lr_framebuffer(lr, &w, &h, &pitch, &fmt);
        if (!fb || w <= 0 || h <= 0) continue;
        uint32_t *px = malloc((size_t)w * h * 4); dp_lr_to_xrgb(fb, w, h, pitch, fmt, px);
        ok = dp_refout_frame(o, (uint32_t)(fr + 1), 0, NULL, NULL, NULL, px, w, h);
        free(px);
    }
    dp_refout_close(o); dp_lr_close(lr); free(mk);
    return ok ? 0 : 1;
}
