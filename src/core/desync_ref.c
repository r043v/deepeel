// deepeel desync snes-reference | gambatte-reference: the reference-side capture drivers of a desync session
// (replaces tools/snes_reference_dsy.py and tools/gambatte_dsy.py).  Both write a DSY4 stream the way the
// m0boy side does, so `desync inspect` can compare them.
#define _GNU_SOURCE
#include "dsy_capture.h"
#include "dsy4/refpipe.h"
#include "desync/json.h"
#include "dputil.h"
#include "sha1.h"
#include <ctype.h>
#include <stdarg.h>
#include <strings.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include <zstd.h>

static int fail(const char *who, const char *msg) { fprintf(stderr, "%s: %s\n", who, msg); return 2; }
static char *lua_quote(const char *s) {
    JBuf b = {0}; jb_str(&b, s); return b.p;
}
static char *slurp_tool(const char *name) {
    char *exe = du_self_exe();
    if (!exe) return NULL;
    char *dir = du_dirname(exe);
    char *p = du_fmt("%s/tools/%s", dir, name);
    free(dir); free(exe);
#ifdef DP_DESYNC_TOOLS
    if (access(p, R_OK)) {
        free(p);
        p = du_fmt("%s/%s", DP_DESYNC_TOOLS, name);
    }
#endif
    size_t n; uint8_t *d = du_read_file(p, &n);
    if (!d) fprintf(stderr, "%s\n", du_err);
    free(p); return (char *)d;
}
static int run_cmd(Proc *p) { int rc = du_run(p, NULL); sv_free(&p->argv); return rc; }

// ---------------------------------------------------------------------------------------------- snes-reference
#define MAXCK 256
// The native harnesses and the Lua hooks write a DRP1 stream (refpipe.h) into a plain file: the generic ingest makes the aligned DSY4 stream.
static int drp_to_stream(const char *drp, const char *stream) {
    char *ia[] = { (char *)drp, (char *)stream, "--aligned" };
    if (dp_desync_ingest(3, ia)) return 0;
    unlink(drp); return 1;
}

static int native_lsnes(const char *binary, const char *rom, const char *movie, const char *stream, long from, long frames, int nck) {
    char cwd[4096]; if (!getcwd(cwd, sizeof cwd)) return fail("lsnes native capture", "getcwd");
    if (nck) return fail("lsnes native capture", "the native harness has no savestate support; drop --checkpoint");
    size_t n; uint8_t *in = du_zip_member(movie, "input", &n);
    if (!in) return fail("lsnes native capture", du_err);
    char *input = du_fmt("%s/input.txt", cwd), *cap = du_fmt("%s/capture.dsy", cwd);
    int ok = du_write_file(input, in, n); free(in);
    if (!ok) return fail("lsnes native capture", du_err);
    Proc p = {0};
    sv_add(&p.argv, binary); sv_add(&p.argv, rom); sv_add(&p.argv, input); sv_add(&p.argv, cap);
    sv_addf(&p.argv, "%ld", from); sv_addf(&p.argv, "%ld", frames);
    /* lsnes stores the CPU polling mode in the film; pass it to the native
     * bsnes harness so the reference uses the same timing as the recording */
    size_t an = 0;
    uint8_t *alt = du_zip_member(movie, "setting.alttimings", &an);
    if (alt && an && alt[0] == '1') sv_add(&p.argv, "--altpoll");
    free(alt);
    const char *store = getenv("DEEPEEL_NATIVE_STATE_DIR"), *saves = getenv("DEEPEEL_NATIVE_SAVE_STATES");
    if (saves && *saves) {
        if (!store) return fail("lsnes native capture", "DEEPEEL_NATIVE_STATE_DIR is not set");
        du_mkdir_p(store);
        char *s = strdup(saves);
        for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) { sv_add(&p.argv, "--save-state"); sv_addf(&p.argv, "%s:%s/f%s.bin", t, store, t); }
        free(s);
    }
    const char *load = getenv("DEEPEEL_NATIVE_LOAD_STATE");
    if (load && *load) { sv_add(&p.argv, "--load-state"); sv_add(&p.argv, load); }
    const char *trace = getenv("DEEPEEL_DSY_TIMING_TRACE");
    if (trace && *trace) {
        sv_add(&p.argv, "--timing"); sv_add(&p.argv, trace);
        const char *w = getenv("DEEPEEL_DSY_TIMING_WATCH");
        if (w && !strcmp(w, "all")) sv_add(&p.argv, "--bus-all");
        else if (w && *w) { sv_add(&p.argv, "--watch"); sv_add(&p.argv, w); }
        const char *wo = getenv("DEEPEEL_DSY_TIMING_WATCH_ONLY");
        if (wo && !strcmp(wo, "1")) sv_add(&p.argv, "--bus-only");
    }
    int rc = run_cmd(&p);
    if (rc) { char m[64]; snprintf(m, sizeof m, "harness exited %d", rc); return fail("lsnes native capture", m); }
    if (!drp_to_stream(cap, stream)) return fail("lsnes native capture", "cannot import the capture");
    return 0;
}

static int check_timing_file(const char *path, int need_row) {
    FILE *f = fopen(path, "r"); char line[8192]; int ok = f && fgets(line, sizeof line, f) && (!need_row || fgets(line, sizeof line, f));
    if (f) fclose(f);
    return ok;
}

// zip member name -> integer prefix check helpers for state validation
static int state_valid(const char *path, int lsnes, long frame, char *why, size_t cap) {
    size_t n; uint8_t *d;
    if (lsnes) {
        d = du_zip_member(path, "saveframe", &n); if (!d) { snprintf(why, cap, "%s", du_err); return 0; }
        long cursor = atol((char *)d) - 1; free(d);
        d = du_zip_member(path, "savestate", &n); int has = d && n; free(d);
        if (cursor != frame || !has) { snprintf(why, cap, "invalid native state at completed frame %ld", frame); return 0; }
        return 1;
    }
    d = du_zip_member(path, "BizVersion.txt", &n); if (!d) { snprintf(why, cap, "%s", du_err); return 0; }
    while (n && isspace(d[n - 1])) d[--n] = 0;
    int vok = !strcmp((char *)d, "Version 2.5.2"); free(d);
    if (!vok) { snprintf(why, cap, "unexpected BizHawk native state version"); return 0; }
    d = du_zip_member(path, "Input Log.txt", &n); if (!d) { snprintf(why, cap, "%s", du_err); return 0; }
    char *nl = strchr((char *)d, '\n'); if (nl) *nl = 0;
    char *t = (char *)d; while (*t && isspace((unsigned char)*t)) t++;
    int marker = !strncmp(t, "Frame ", 6); long cursor = marker ? atol(t + 6) : -1; free(d);
    if (!marker) { snprintf(why, cap, "missing BizHawk state movie cursor"); return 0; }
    d = du_zip_member(path, "Core.bin", &n); int has = d && n; free(d);
    if (cursor != frame || !has) { snprintf(why, cap, "invalid native state at completed frame %ld", frame); return 0; }
    return 1;
}

int dp_desync_snes_reference(int argc, char **argv) {
    const char *pos[4] = {0}; int np = 0; const char *emu = NULL;
    long from = -1, frames = -1, every = 1; long ck[MAXCK]; int nck = 0;
    for (int i = 0; i < argc; i++) {
        const char *o = argv[i];
        if (o[0] == '-' && o[1] == '-') {
            if (i + 1 >= argc) return fail("snes-reference", "missing option value");
            const char *v = argv[++i];
            if (!strcmp(o, "--emulator")) emu = v;
            else if (!strcmp(o, "--from-frame")) from = atol(v);
            else if (!strcmp(o, "--frames")) frames = atol(v);
            else if (!strcmp(o, "--sample-every")) every = atol(v);
            else if (!strcmp(o, "--checkpoint")) { if (nck < MAXCK) ck[nck++] = atol(v); }
            else return fail("snes-reference", "unknown option");
        } else if (np < 5) { if (np < 4) pos[np] = o; np++; }
    }
    // positionals: binary rom movie stream
    if (np != 4 || !emu || from < 0 || frames < 0) return fail("snes-reference", "usage: snes-reference BINARY ROM MOVIE STREAM --emulator E --from-frame N --frames N");
    char *binary = du_resolve(pos[0]), *rom = du_resolve(pos[1]), *movie = du_resolve(pos[2]), *stream = du_resolve(pos[3]);
    char cwd[4096]; if (!getcwd(cwd, sizeof cwd)) return fail("snes-reference", "getcwd");
    int lsnes = !strcmp(emu, "lsnes"), snes9x = !strcmp(emu, "snes9x"), bizhawk = !strcmp(emu, "bizhawk");
    if (!lsnes && !snes9x && !bizhawk) return fail("snes-reference", "--emulator must be lsnes, bizhawk or snes9x");
    char *states = du_with_suffix(stream, ".states");
    if (nck && mkdir(states, 0777)) return fail("snes-reference", "cannot create the state directory");
    if (lsnes) { FILE *f = fopen(binary, "rb"); uint8_t m[4] = {0}; int elf = f && fread(m, 1, 4, f) == 4 && !memcmp(m, "\x7f" "ELF", 4); if (f) fclose(f); if (elf) return native_lsnes(binary, rom, movie, stream, from, frames, nck); }
    char *capture = du_fmt("%s/capture.dsy", cwd);
    char who[48]; snprintf(who, sizeof who, "%s capture", emu);
    double timeout = 90 + (double)frames * 0.12;

    if (snes9x) {
        Proc p = {0}; p.timeout = timeout; p.drop = "WAYLAND_DISPLAY";
        sv_add(&p.argv, binary); sv_add(&p.argv, rom); sv_add(&p.argv, movie); sv_add(&p.argv, capture);
        sv_addf(&p.argv, "%ld", from); sv_addf(&p.argv, "%ld", frames);
        for (int i = 0; i < nck; i++) sv_addf(&p.argv, "%ld=%s/f%ld.state", ck[i], cwd, ck[i]);
        int rc = run_cmd(&p);
        if (rc) { char m[64]; snprintf(m, sizeof m, "harness exited %d", rc); return fail(who, m); }
        for (int i = 0; i < nck; i++) {
            char *s = du_fmt("%s/f%ld.state", cwd, ck[i]), *d = du_fmt("%s/f%ld.state", states, ck[i]);
            if (du_size(s) <= 0) { char m[96]; snprintf(m, sizeof m, "invalid native state at completed frame %ld", ck[i]); return fail(who, m); }
            if (!du_move(s, d)) return fail(who, du_err);
        }
        if (!drp_to_stream(capture, stream)) return fail(who, "cannot import the capture");
        return 0;
    }

    // Wine drivers: capture.lua = settings header + dsy_capture.lua + adapter
    const char *trace = getenv("DEEPEEL_DSY_TIMING_TRACE"); if (trace && !*trace) trace = NULL;
    const char *watch = getenv("DEEPEEL_DSY_TIMING_WATCH"); if (!watch) watch = "";
    int watch_only = getenv("DEEPEEL_DSY_TIMING_WATCH_ONLY") && !strcmp(getenv("DEEPEEL_DSY_TIMING_WATCH_ONLY"), "1");
    #define LUAP(path) (lsnes ? lua_quote(du_basename(path)) : ({ char *w_ = du_wine_path(path); char *q_ = lua_quote(w_); free(w_); q_; }))
    char *tp = trace ? LUAP(trace) : strdup("nil"), *cp = LUAP(capture);
    char *errfile = du_fmt("%s/capture-error.txt", cwd); char *ep = LUAP(errfile);
    JBuf lua = {0};
    jb_printf(&lua, "local timing_watch_only = %s\nlocal timing_path = %s\nlocal timing_watch = {", watch_only ? "true" : "false", tp);
    { char *w = strdup(watch); int first = 1; for (char *t = strtok(w, ","); t; t = strtok(NULL, ",")) { jb_printf(&lua, "%s0x%lx", first ? "" : ",", strtoul(t, NULL, 0)); first = 0; } free(w); }
    jb_printf(&lua, "}\nlocal first_frame = %ld\nlocal last_frame = %ld\nlocal sample_every = %ld\nlocal capture_path = %s\nlocal error_path = %s\nlocal checkpoints = {\n", from, frames, every, cp, ep);
    for (int i = 0; i < nck; i++) { char *s = du_fmt("%s/f%ld.state", cwd, ck[i]); char *q = LUAP(s); jb_printf(&lua, "    [%ld] = %s,\n", ck[i], q); free(q); free(s); }
    jb_puts(&lua, "}\n");
    char *cap_lua = slurp_tool("dsy_capture.lua"), *adapter = slurp_tool(lsnes ? "lsnes_dsy.lua" : "bizhawk_snes_dsy.lua");
    if (!cap_lua || !adapter) return 2;
    jb_puts(&lua, cap_lua); jb_puts(&lua, "\n"); jb_puts(&lua, adapter);
    char *script = du_fmt("%s/capture.lua", cwd);
    if (!du_write_file(script, lua.p, lua.n)) return fail(who, du_err);

    Proc p = {0}; p.drop = "WAYLAND_DISPLAY"; p.timeout = timeout + (bizhawk ? (double)(frames - from + 1) * 6 : 0);
    Strv env = {0}; sv_add(&env, "WINEDEBUG=-all"); if (getenv("WINEDEBUG")) { free(env.v[0]); env.n = 0; }
    p.env = env;
    char *xv = du_which("xvfb-run"); if (xv) { sv_add(&p.argv, "xvfb-run"); sv_add(&p.argv, "-a"); free(xv); }
    char *ws = du_wine_path(script), *wm = du_wine_path(movie), *wr = du_wine_path(rom);
    sv_add(&p.argv, "wine"); sv_add(&p.argv, binary); sv_addf(&p.argv, "--lua=%s", ws);
    if (lsnes) { sv_add(&p.argv, "--unpause"); sv_add(&p.argv, "--set=savestate-default-binary=no"); sv_addf(&p.argv, "--rom-a=%s", wr); sv_add(&p.argv, wm); }
    else { char *cfg = du_fmt("%s/config.json", cwd), *wc = du_wine_path(cfg); sv_addf(&p.argv, "--config=%s", wc); sv_addf(&p.argv, "--movie=%s", wm); sv_add(&p.argv, wr); free(cfg); free(wc); }
    int rc = run_cmd(&p);
    size_t en; uint8_t *err = du_read_file(errfile, &en);
    if (err) return fail(who, (char *)err);
    if (rc) { char m[64]; snprintf(m, sizeof m, "emulator exited %d", rc); return fail(who, m); }
    for (int i = 0; i < nck; i++) {
        char *s = du_fmt("%s/f%ld.state", cwd, ck[i]), *d = du_fmt("%s/f%ld.state", states, ck[i]); char why[128];
        if (!state_valid(s, lsnes, ck[i], why, sizeof why)) return fail(who, why);
        if (!du_move(s, d)) return fail(who, du_err);
    }
    if (!drp_to_stream(capture, stream)) return fail(who, "cannot import the capture");
    if (trace) {
        char *t = lsnes ? du_fmt("%s/%s", cwd, du_basename(trace)) : strdup(trace);
        if (!check_timing_file(t, !watch_only)) return fail(who, "missing reference timing trace data");
        if (lsnes && !du_move(t, trace)) return fail(who, du_err);
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------- gambatte-reference
static unsigned g_mask; static long g_frame, g_initial_time;
static unsigned in_old(void) { return g_mask; }
static unsigned in_new(void *u) { (void)u; return g_mask; }
static unsigned clock_cb(void) { return (unsigned)(g_frame * 4389 / 262144 + g_initial_time); }
static FILE *g_trace; static long g_elapsed; static int g_old_abi;
static void trace_cb(unsigned *r) {
    long when = g_old_abi ? (long)r[0] : g_elapsed + (long)r[0];
    fprintf(g_trace, "%ld %04x %02x %02x %02x%02x %02x%02x %02x%02x %04x %u\n", when, r[1], r[3], r[8], r[4], r[5], r[6], r[7], r[9], r[10], r[2], r[11]);
}

// One frame's blocks, collected then handed to the shared DSY4 writer (the writer owns layout, diffs, index and hashes).
typedef struct { const char *n[48]; const uint8_t *d[48]; uint32_t l[48]; char nm[16][40]; uint32_t crc[16]; unsigned k, kc; } RefFrame;
static void fr_blk(RefFrame *f, const char *name, const void *d, size_t n) { if (f->k < 48) { f->n[f->k] = name; f->d[f->k] = d; f->l[f->k] = (uint32_t)n; f->k++; } }
static void fr_crc(RefFrame *f, const char *base, int i, const uint8_t *d, size_t n) {
    if (f->kc >= 16) return;
    if (i >= 0) snprintf(f->nm[f->kc], sizeof f->nm[0], "%s%d_crc", base, i); else snprintf(f->nm[f->kc], sizeof f->nm[0], "%s_crc", base);
    f->crc[f->kc] = (uint32_t)crc32(0, d, (uInt)n);   // little-endian host
    fr_blk(f, f->nm[f->kc], &f->crc[f->kc], 4); f->kc++;
}
#define NEED(sym, var) do { *(void **)&(var) = dlsym(lib, "gambatte_" sym); if (!(var)) { snprintf(msg, sizeof msg, "missing symbol gambatte_%s", sym); goto bad; } } while (0)

int dp_desync_gambatte_reference(int argc, char **argv) {
    const char *pos[5] = {0}; int np = 0, b23 = 0, b232 = 0, digest = 0; long frames_max = -1, from = 0, ts = 1, te = 0x7fffffff;
    long ck[MAXCK]; int nck = 0; const char *state_dir = NULL, *instr = NULL;
    for (int i = 0; i < argc; i++) {
        const char *o = argv[i];
        if (!strcmp(o, "--dsy")) ; else if (!strcmp(o, "--bizhawk-23")) b23 = 1; else if (!strcmp(o, "--bizhawk-232")) b232 = 1; else if (!strcmp(o, "--digest")) digest = 1;
        else if (o[0] == '-' && o[1] == '-') {
            if (i + 1 >= argc) return fail("gambatte-reference", "missing option value");
            const char *v = argv[++i];
            if (!strcmp(o, "--frames")) frames_max = atol(v); else if (!strcmp(o, "--from-frame")) from = atol(v);
            else if (!strcmp(o, "--checkpoint")) { if (nck < MAXCK) ck[nck++] = atol(v); }
            else if (!strcmp(o, "--state-dir")) state_dir = v; else if (!strcmp(o, "--instructions")) instr = v;
            else if (!strcmp(o, "--trace-start")) ts = atol(v); else if (!strcmp(o, "--trace-end")) te = atol(v);
            else return fail("gambatte-reference", "unknown option");
        } else if (np < 5) pos[np++] = o; else return fail("gambatte-reference", "too many arguments");
    }
    if (np != 5) return fail("gambatte-reference", "usage: gambatte-reference LIBRARY ROM BIOS MOVIE OUTPUT [options]");
    if (frames_max == 0 || frames_max < -1) return fail("gambatte-reference", "--frames must be positive");
    if (nck && !state_dir) return fail("gambatte-reference", "checkpoints require a state directory and valid movie frames");
    for (int i = 0; i < nck; i++) if (ck[i] < 1 || (frames_max > 0 && ck[i] > frames_max)) return fail("gambatte-reference", "checkpoints require a state directory and valid movie frames");
    if (ts < 1 || ts > te) return fail("gambatte-reference", "invalid instruction trace frame range");
    char msg[256] = ""; void *lib = NULL, *core = NULL; uint8_t *rom = NULL, *bios = NULL, *masks = NULL; size_t rn = 0, bn = 0, nmask = 0;
    DpDsyWriter out; int out_open = 0; int rc = 1; JVal *sync = NULL; uint8_t *hdr = NULL, *log = NULL; size_t cstn = 0;
    void *(*create)(void); void (*destroy)(void *);
    rom = du_read_file(pos[1], &rn); bios = du_read_file(pos[2], &bn);
    if (!rom || !bios) { snprintf(msg, sizeof msg, "%s", du_err); goto bad; }
    size_t hn, sn, ln;
    hdr = du_zip_member(pos[3], "Header.txt", &hn); uint8_t *sj = du_zip_member(pos[3], "SyncSettings.json", &sn); log = du_zip_member(pos[3], "Input Log.txt", &ln);
    if (!hdr || !sj || !log) { snprintf(msg, sizeof msg, "%s", du_err); goto bad; }
    sync = dpj_parse((char *)sj); free(sj);
    const JVal *so = sync ? dpj_get(sync, "o") : NULL;
    if (!so) { snprintf(msg, sizeof msg, "invalid SyncSettings.json"); goto bad; }
    // header: "Key value" lines
    char *hc = (char *)hdr; if (hn >= 3 && !memcmp(hc, "\xEF\xBB\xBF", 3)) hc += 3;
    char core_name[64] = "", cgb[16] = "", sha1[64] = "", fw[64] = "", starts[3][16] = {"", "", ""};
    for (char *line = strtok(hc, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char k[64], v[128]; if (sscanf(line, "%63s %127[^\n]", k, v) != 2) continue;
        for (char *e = v + strlen(v); e > v && isspace((unsigned char)e[-1]);) *--e = 0;
        if (!strcmp(k, "Core")) snprintf(core_name, sizeof core_name, "%s", v); else if (!strcmp(k, "IsCGBMode")) snprintf(cgb, sizeof cgb, "%s", v);
        else if (!strcmp(k, "SHA1")) snprintf(sha1, sizeof sha1, "%s", v); else if (!strcmp(k, "GBC_Firmware_World")) snprintf(fw, sizeof fw, "%s", v);
        else if (!strcmp(k, "StartsFromSavestate")) snprintf(starts[0], 16, "%s", v); else if (!strcmp(k, "StartsFromSaveRam")) snprintf(starts[1], 16, "%s", v); else if (!strcmp(k, "StartsFromSaveram")) snprintf(starts[2], 16, "%s", v);
    }
    const JVal *eq = dpj_get(so, "EqualLengthFrames"), *rt = dpj_get(so, "RealTimeRTC");
    int gba = dpj_get(so, "GBACGB") && dpj_get(so, "GBACGB")->boolean, mc = dpj_get(so, "MulticartCompat") && dpj_get(so, "MulticartCompat")->boolean;
    long idiv = (long)dpj_num(dpj_get(so, "InitialDiv"), 0), rtc0 = (long)dpj_num(dpj_get(so, "RTCInitialTime"), 0);
    /* A savestate-anchored movie (StartsFromSavestate true) carries its start
     * state in the Core.bin member: zstd(int32 len, gambatte newstate, the
     * wrapper's frame bookkeeping).  The replay begins there, not at the boot
     * ROM, so the power-on rules (IsCGBMode, no Power events) do not apply to
     * it; the BIOS still has to match, it stays part of the sync settings. */
    int anchored = !strcasecmp(starts[0], "true");
    uint8_t *cst = anchored ? du_zip_member(pos[3], "Core.bin", &cstn) : NULL;
    if (anchored && !cst) { snprintf(msg, sizeof msg, "savestate-anchored movie without a Core.bin state"); goto bad; }
    if (anchored && (b23 || b232)) { snprintf(msg, sizeof msg, "savestate-anchored movies need the newstate ABI (no --bizhawk-23*)"); goto bad; }
    int starts_bad = 0; for (int i = 1; i < 3; i++) starts_bad |= !strcasecmp(starts[i], "true");
    if (strcmp(core_name, "Gambatte") || (!anchored && (strcmp(cgb, "1") || !eq || eq->t != J_BOOL || eq->boolean)) ||
        (anchored && eq && (eq->t != J_BOOL || eq->boolean)) ||
        (!(b23 || b232) && (gba || mc || idiv || rtc0)) || (rt && rt->boolean) || starts_bad) { snprintf(msg, sizeof msg, "expected a power-on CGB Gambatte movie with VBlank-driven frames"); goto bad; }
    // input log
    masks = malloc(ln + 1); int found = 0;
    static const int bits[8] = { 64, 128, 32, 16, 8, 4, 2, 1 };
    char *lc = (char *)log; if (ln >= 3 && !memcmp(lc, "\xEF\xBB\xBF", 3)) lc += 3;
    for (char *line = strtok(lc, "\n"); line; line = strtok(NULL, "\n")) {
        size_t L = strlen(line); while (L && line[L - 1] == '\r') line[--L] = 0;
        if (!strcmp(line, "LogKey:#Up|Down|Left|Right|Start|Select|B|A|Power|")) found = 1;
        else if (line[0] == '|') {
            if (L < 2) { snprintf(msg, sizeof msg, "unsupported BK2 input row or Power event"); goto bad; }
            char *row = line + 1; size_t rl = L - 2;
            if (rl != 9 || row[8] != '.') { snprintf(msg, sizeof msg, "unsupported BK2 input row or Power event"); goto bad; }
            if (frames_max < 0 || (long)nmask < frames_max) { int m = 0; for (int k = 0; k < 8; k++) if (row[k] != '.') m += bits[k]; masks[nmask++] = (uint8_t)m; }
        }
    }
    if (!found) { snprintf(msg, sizeof msg, "unexpected BK2 input layout"); goto bad; }
    { uint8_t h[20]; char hx[41];
      dp_sha1(rom, rn, h); for (int i = 0; i < 20; i++) sprintf(hx + 2 * i, "%02X", h[i]);
      if (strcasecmp(hx, sha1)) { snprintf(msg, sizeof msg, "SHA1 does not match the BK2"); goto bad; }
      dp_sha1(bios, bn, h); for (int i = 0; i < 20; i++) sprintf(hx + 2 * i, "%02X", h[i]);
      if (strcasecmp(hx, fw)) { snprintf(msg, sizeof msg, "GBC_Firmware_World does not match the BK2"); goto bad; } }

    lib = dlopen(pos[0], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { snprintf(msg, sizeof msg, "%s", dlerror()); goto bad; }
    NEED("create", create); NEED("destroy", destroy);
    core = create(); if (!core) { snprintf(msg, sizeof msg, "could not allocate Gambatte core"); goto bad; }
    int (*runo)(void *, void *, unsigned *) = NULL, (*runn)(void *, uint32_t *, int, int16_t *, unsigned *) = NULL;
    void (*blit)(void *, uint32_t *, int) = NULL;
    { int (*load)(); int (*loadbios)(); void (*setin)(); void (*setrtc)(); void (*setoff)(void *, int); int (*loadgbc)(void *, const char *);
      if (b232) {
          int (*ld)(void *, const void *, unsigned, unsigned); int (*lb)(void *, const void *, unsigned);
          NEED("load", ld); NEED("loadbios", lb); NEED("setrtcdivisoroffset", setoff); NEED("setinputgetter", setin); NEED("runfor", runo); NEED("blitto", blit);
          if (ld(core, rom, (unsigned)rn, (gba ? 2u : 0u) | (mc ? 4u : 0u))) { snprintf(msg, sizeof msg, "Gambatte rejected the ROM"); goto bad; }
          if (lb(core, bios, (unsigned)bn)) { snprintf(msg, sizeof msg, "Gambatte rejected the BIOS"); goto bad; }
          setoff(core, (int)dpj_num(dpj_get(so, "RTCDivisorOffset"), 0));
          ((void (*)(void *, unsigned (*)(void)))setin)(core, in_old);
      } else if (b23) {
          int (*ld)(void *, const void *, unsigned, long long, unsigned, unsigned);
          NEED("load", ld); NEED("loadgbcbios", loadgbc); NEED("setinputgetter", setin); NEED("setrtccallback", setrtc); NEED("runfor", runo); NEED("blitto", blit);
          if (dpj_num(dpj_get(so, "ConsoleMode"), 0) == 1 || bn != 0x900) { snprintf(msg, sizeof msg, "expected a CGB movie and a 2304-byte BIOS"); goto bad; }
          g_initial_time = rtc0;
          if (ld(core, rom, (unsigned)rn, 0, (gba ? 2u : 0u) | (mc ? 4u : 0u), (unsigned)(idiv & 0xfffc))) { snprintf(msg, sizeof msg, "Gambatte rejected the ROM"); goto bad; }
          if (loadgbc(core, (const char *)bios)) { snprintf(msg, sizeof msg, "Gambatte rejected the BIOS"); goto bad; }
          ((void (*)(void *, unsigned (*)(void)))setin)(core, in_old); ((void (*)(void *, unsigned (*)(void)))setrtc)(core, clock_cb);
      } else {
          int (*lbb)(void *, const void *, unsigned), (*ldb)(void *, const void *, unsigned, unsigned);
          NEED("loadbiosbuf", lbb); NEED("loadbuf", ldb); NEED("setinputgetter", setin); NEED("runfor", runn);
          if (lbb(core, bios, (unsigned)bn)) { snprintf(msg, sizeof msg, "Gambatte rejected the BIOS"); goto bad; }
          /* BizHawk's ConsoleMode: 1=GB (no CGB_MODE), 2=GBC, 3=GBA; the ROM
           * load only shapes cart init, the savestate then sets the hardware */
          unsigned cmode = (unsigned)dpj_num(dpj_get(so, "ConsoleMode"), 0);
          unsigned flags = (anchored ? (cmode >= 2u ? 17u : 16u) : 17u) | (gba ? 2u : 0u) | (mc ? 4u : 0u);
          if (ldb(core, rom, (unsigned)rn, flags)) { snprintf(msg, sizeof msg, "Gambatte rejected the ROM"); goto bad; }
          ((void (*)(void *, unsigned (*)(void *), void *))setin)(core, in_new, NULL);
      }
      (void)load; (void)loadbios; }
    g_old_abi = b23 || b232;
    if (anchored) {
        /* the gambatte newstate, then: bool IsLagFrame, i32 LagCount, i32 Frame,
         * u32 frameOverflow, u64 cycleCount, bool IsCgb, bool IsSgb (LE) — the
         * bookkeeping stays in the wrapper, the core state is all we need */
        int (*nsl)(void *, const void *, int); int (*nl)(void *);
        NEED("newstateload", nsl); NEED("newstatelen", nl);
        size_t un = (size_t)ZSTD_getFrameContentSize(cst, cstn);
        if (un == ZSTD_CONTENTSIZE_ERROR) { snprintf(msg, sizeof msg, "invalid Core.bin zstd frame"); goto bad; }
        if (un == ZSTD_CONTENTSIZE_UNKNOWN || un > 1u << 26) un = 1u << 26;   // streaming frames do not announce their size
        uint8_t *unb = malloc(un);
        size_t got = ZSTD_decompress(unb, un, cst, cstn);
        if (ZSTD_isError(got)) { snprintf(msg, sizeof msg, "Core.bin failed to decompress (%s)", ZSTD_getErrorName(got)); free(unb); goto bad; }
        un = got;
        int32_t len; memcpy(&len, unb, 4);
        if (len <= 0 || (uint32_t)len + 4u > un || (uint32_t)len + 4u + 20u > un) { snprintf(msg, sizeof msg, "Core.bin state size out of bounds"); free(unb); goto bad; }
        if (nl(core) != len) { snprintf(msg, sizeof msg, "the Core.bin state does not fit this cart load (state %d bytes, core wants %d) — the load flags or the library revision differ from the recording BizHawk", len, nl(core)); free(unb); goto bad; }
        if (!nsl(core, unb + 4, len)) { snprintf(msg, sizeof msg, "Gambatte rejected the movie savestate"); free(unb); goto bad; }
        free(unb);
    }
    int (*area)(void *, int, void **, int *); uint8_t (*cpuread)(void *, uint16_t); void (*getregs)(void *, int *);
    NEED("getmemoryarea", area); NEED("cpuread", cpuread); NEED("getregs", getregs);
    int (*st_len)(void *) = NULL, (*st_save)(void *, void *, int) = NULL, (*st_load)(void *, const void *, int) = NULL;
    void (*set_trace)(void *, void (*)(unsigned *)) = NULL;
    if (nck) { NEED("newstatelen", st_len); NEED("newstatesave", st_save); NEED("newstateload", st_load); if (!du_mkdir_p(state_dir)) { snprintf(msg, sizeof msg, "%s", du_err); goto bad; } }
    if (instr) { NEED("settracecallback", set_trace); g_trace = fopen(instr, "w"); if (!g_trace) { snprintf(msg, sizeof msg, "cannot open %s", instr); goto bad; } }
    if (!dp_dsy_open_capture(&out, pos[4], 1)) { snprintf(msg, sizeof msg, "cannot open %s", pos[4]); goto bad; }
    out_open = 1;
    uint32_t *video = calloc(160 * 144, 4); int16_t *audio = calloc(2 * 40000, 2); int regs[10];
    for (size_t fi = 0; fi < nmask; fi++) {
        long frame = (long)fi + 1; g_frame = frame; g_mask = masks[fi];
        if (instr) { if (frame == ts) set_trace(core, trace_cb); else if (frame == te + 1) set_trace(core, NULL); }
        unsigned samples = 35112;
        if (g_old_abi) { if (runo(core, audio, &samples) > 0) blit(core, video, 160); }
        else runn(core, video, 160, audio, &samples);
        g_elapsed += samples;
        for (int k = 0; k < nck; k++) if (ck[k] == frame) {
            int size = st_len(core); uint8_t *a = malloc((size_t)(size > 0 ? size : 1)), *b = malloc((size_t)(size > 0 ? size : 1));
            if (size <= 0) { snprintf(msg, sizeof msg, "invalid native state size at frame %ld", frame); goto bad; }
            if (!st_save(core, a, size) || !st_load(core, a, size) || !st_save(core, b, size) || memcmp(a, b, (size_t)size)) { snprintf(msg, sizeof msg, "Gambatte native state did not round-trip at frame %ld", frame); goto bad; }
            char *sp = du_fmt("%s/f%ld.state", state_dir, frame); int w = du_write_file(sp, a, (size_t)size); free(sp); free(a); free(b);
            if (!w) { snprintf(msg, sizeof msg, "%s", du_err); goto bad; }
        }
        getregs(core, regs);
        int pc = regs[0], sp = regs[1], A = regs[2], B = regs[3], C = regs[4], D = regs[5], E = regs[6], F = regs[7], H = regs[8], Lr = regs[9];
        uint8_t ie = cpuread(core, 0xffff);
        static const struct { const char *name; int idx; } AR[] = { { "wram_banks", 2 }, { "vram", 0 }, { "sram", 3 }, { "oam", 4 }, { "hram", 5 } };
        void *ap[5]; size_t al[5];
        for (int q = 0; q < 5; q++) { void *a = NULL; int l = 0; if (area(core, AR[q].idx, &a, &l) && l) { ap[q] = a; al[q] = AR[q].idx == 5 ? (size_t)(l < 0x7f ? l : 0x7f) : (size_t)l; } else { ap[q] = NULL; al[q] = 0; } }
        if (frame < from) continue;
        if (!ap[0]) { snprintf(msg, sizeof msg, "no WRAM area"); goto bad; }
        uint8_t *wr = ap[0]; size_t wl = al[0];
        // regs block: pc,sp (u16) a,f (u8) bc,de,hl (u16) -> 12 bytes
        uint8_t regs12[12] = { (uint8_t)pc, (uint8_t)(pc >> 8), (uint8_t)sp, (uint8_t)(sp >> 8), (uint8_t)A, (uint8_t)(F & 0xf0), (uint8_t)C, (uint8_t)B, (uint8_t)E, (uint8_t)D, (uint8_t)Lr, (uint8_t)H };
        if (!digest) {
            int bank = cpuread(core, 0xff70) & 7; if (!bank) bank = 1;
            RefFrame f = {0};
            fr_blk(&f, "regs", regs12, 12); fr_blk(&f, "ie", &ie, 1);
            fr_blk(&f, "wram_banks", wr, wl);
            const char *nm[4] = { "vram", "sram", "oam", "hram" };
            for (int q = 1; q < 5; q++) if (ap[q]) fr_blk(&f, nm[q - 1], ap[q], al[q]);
            uint8_t w[0x2000]; memcpy(w, wr, 0x1000); if ((size_t)(bank + 1) * 0x1000 <= wl) memcpy(w + 0x1000, wr + (size_t)bank * 0x1000, 0x1000); else memset(w + 0x1000, 0, 0x1000);
            fr_blk(&f, "wram", w, 0x2000);
            dp_dsy_frame(&out, (uint32_t)frame, f.k, f.n, f.d, f.l);
        } else {
            int nw = (int)(wl / 0x1000), nv = ap[1] ? (int)(al[1] / 0x2000) : 0;
            RefFrame f = {0};
            fr_blk(&f, "regs", regs12, 12); fr_blk(&f, "hram", ap[4], al[4]); fr_blk(&f, "ie", &ie, 1);
            for (int i = 0; i < nw; i++) fr_crc(&f, "wram", i, wr + (size_t)i * 0x1000, 0x1000);
            for (int i = 0; i < nv; i++) fr_crc(&f, "vram", i, ap[1] ? (uint8_t *)ap[1] + (size_t)i * 0x2000 : NULL, 0x2000);
            fr_crc(&f, "oam", -1, ap[3], al[3]);
            if (ap[2]) fr_crc(&f, "sram", -1, ap[2], al[2]);
            dp_dsy_frame(&out, (uint32_t)frame, f.k, f.n, f.d, f.l);
        }
    }
    free(video); free(audio);
    rc = 0;
bad:
    if (rc && !*msg) snprintf(msg, sizeof msg, "failed");
    if (out_open) dp_dsy_close(&out);
    if (g_trace) fclose(g_trace);
    if (core && destroy) destroy(core);
    free(rom); free(bios); free(masks); free(hdr); free(log); dpj_free(sync);
    if (rc) return fail("gambatte-reference", msg);
    return 0;
}
