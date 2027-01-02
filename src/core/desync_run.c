// deepeel desync run | inspect: isolated replays of a TAS movie (or a neutral boot) on m0boy and on a reference
// emulator, recorded as DSY4 captures in a session directory (manifest.json, report.json, report.txt), then
// compared.  The reference drivers are the internal subcommands `desync snes-reference` and
// `desync gambatte-reference` (desync_ref.c); an external adapter (--source-driver) is supported too.
#define _GNU_SOURCE
#include "dsy4/reader.h"
#include "../explore/tas.h"
#include "emuprofile.h"
#include "desync/json.h"
#include "dsy_capture.h"
#include "dputil.h"
#include "dpmovie.h"
#include "desync_watch.h"
#include "desync/ref_feed.h"
#include "desync/screencmp.h"
#include "desync_src.h"
#include "platforms.h"
#include "desync/ref_feed.h"
#include <signal.h>
#include <sys/wait.h>
#include "sha1.h"
#include "sha256.h"
#include <dirent.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FAIL(...) do { snprintf(du_err, sizeof du_err, __VA_ARGS__); return 0; } while (0)

// ------------------------------------------------------------------------------------------------ tables
typedef DpPlatInfo PlatCaps;
static const PlatCaps NOCAPS = {0};
static const PlatCaps *caps(const char *n) { const DpPlatInfo *p = dp_platform_find(n); return p ? p : &NOCAPS; }

// the command words that start an exploration of `name` after the program name ("z80 explore sms"); 0 when unknown
int dp_platform_explore_cmd(const char *name, const char *out[3]) {
    const DpPlatInfo *p = dp_platform_find(name); int n = 0;
    for (; p && n < 3 && p->cli[n]; n++) out[n] = p->cli[n];
    return n;
}
#define platform(n) dp_platform_find(n)
typedef DpPlatInfo PlatCmd;

typedef struct { const char *emulator, *driver, *suffix, *sha256; } RefBin;
static const char SNES9X_SHA[] = "f45e60adcd7f3637d911e5c8ec403a4c0884c4945b5419198b7e8b37fd22627a";
static const RefBin REFBINS[] = {
    { "lsnes rr2-β23 (with SGB Core)", "lsnes", ".lsmv", "d2324a06e11881592227440790be95b01136a94a89c07fb28299bd8985173323" },
    { "lsnes rr2-β21", "lsnes", ".lsmv", "" },
    { "lsnes rr1-Δ18", "lsnes", ".lsmv", "" },
    { "BizHawk 2.5.2", "bizhawk", ".bk2", "d568e2f5f19def6f27eaa33fea997c5ee87f842e28939c8a88bcddd387d3219a" },
    { "Snes9x 1.43", "snes9x", ".smv", SNES9X_SHA },
    { "Snes9x 1.43 v9", "snes9x", ".smv", SNES9X_SHA },
    { "Snes9x 1.43 improvement7", "snes9x", ".smv", SNES9X_SHA },
};
static const char BIZHAWK_LIBSNES_SHA256[] = "43c3058735d6721683aba627b3abce95f6979e30a393d94549d50acbbd62a3d9";
static const RefBin *refbin(const char *emu) { for (size_t i = 0; i < sizeof REFBINS / sizeof *REFBINS; i++) if (!strcmp(REFBINS[i].emulator, emu)) return &REFBINS[i]; return NULL; }
static const char *const DEFAULT_DOMAINS_ALL[] = { "wram", "vram", "aram", "oam", "cgram", "scpu_regs", NULL };
static const char *const DEFAULT_DOMAINS_BIZ[] = { "wram", "vram", "aram", "oam", "cgram", NULL };
static const char *const *default_domains(const char *driver) {
    if (!strcmp(driver, "lsnes") || !strcmp(driver, "snes9x")) return DEFAULT_DOMAINS_ALL;
    return DEFAULT_DOMAINS_BIZ;   // bizhawk and the unknown-driver default
}
static const char *abi_flag(const char *emu) { return !strcmp(emu, "BizHawk 2.3") ? "--bizhawk-23" : !strcmp(emu, "BizHawk 2.3.2") ? "--bizhawk-232" : NULL; }

// ------------------------------------------------------------------------------------------------ args
typedef struct { long *v; int n; } Longs;
static void lg_add(Longs *l, long x) { l->v = realloc(l->v, (size_t)(l->n + 1) * sizeof *l->v); l->v[l->n++] = x; }
static int lg_has(const Longs *l, long x) { for (int i = 0; i < l->n; i++) if (l->v[i] == x) return 1; return 0; }
static int lg_cmp(const void *a, const void *b) { long x = *(const long *)a, y = *(const long *)b; return x < y ? -1 : x > y; }
static void lg_sort_unique(Longs *l) {
    qsort(l->v, (size_t)l->n, sizeof *l->v, lg_cmp);
    int k = 0; for (int i = 0; i < l->n; i++) if (!i || l->v[i] != l->v[i - 1]) l->v[k++] = l->v[i];
    l->n = k;
}

typedef struct {
    char *deepeel;
    char *inspect_session;
    const char *platform;
    int boot;
    Longs images;
    char *movie_id, *rom, *movie, *bios, *out, *source_driver, *reference_cmd;
    Strv reference, source_movie;
    long frames, from_frame;
    Strv domain;
    const char *capture;   // --capture RULES: which m0boy blocks are written, per frame range (DEEPEEL_DSY_DOMAINS)
    int batch, coverage;
    long state_every, resume_from, flight_mb;   // flight_mb < 0: the explorer default (history recorder on)
    int no_auto_trace;
    long trace_tolerance, trace_drift, trace_drift_min;   // auto-trace comparison (bus clock slack; CPU-pass drift window)
    char *state_dir;
    long sample_every;
    int timing_trace, timing_watch_only, auto_trace, apu_trace, allow_unpinned;
    Longs timing_watch;          // -1 = "all"
    const char *compat;
    Longs checkpoint, save_states;
    Strv core;
    long screen_every;           // --screen-every N: screen stream every N frames (0 off, -1 auto: every frame up to 20000 frames, then every 10th)
    int ng_events;
    char *ng_boot_profile;
    int watch, third, watch_divergences, reference_only, live_pad;   // live watch instead of a capture session
    WatchOpts wo;
} Args;

static int lg_has_all(const Longs *l) { return lg_has(l, -1); }

// ------------------------------------------------------------------------------------------------ small helpers
static int streq(const char *a, const char *b) { return a && b && !strcmp(a, b); }

static JVal fingerprint(const char *path) {
    char hex[65]; JVal o = dpj_new(J_OBJ);
    dpj_set(&o, "path", dpj_s(path));
    if (!dp_sha256_file_hex(path, hex)) { snprintf(du_err, sizeof du_err, "cannot open %s", path); strcpy(hex, ""); }
    dpj_set(&o, "sha256", dpj_s(hex));
    return o;
}
static int file_sha256(const char *path, char hex[65]) { if (dp_sha256_file_hex(path, hex)) return 1; FAIL("cannot open %s", path); }

static int save_json(const char *path, const JVal *v) {
    JBuf b = {0}; dpj_dump(v, &b); jb_puts(&b, "\n");
    int ok = du_write_file(path, b.p, b.n); free(b.p); return ok;
}
static JVal strv_json(const Strv *s) { JVal a = dpj_new(J_ARR); for (int i = 0; i < s->n; i++) dpj_push(&a, dpj_s(s->v[i])); return a; }
static JVal env_json(const Strv *s) {
    JVal o = dpj_new(J_OBJ);
    for (int i = 0; i < s->n; i++) { const char *eq = strchr(s->v[i], '='); char *k = strndup(s->v[i], (size_t)(eq - s->v[i])); dpj_set(&o, k, dpj_s(eq + 1)); free(k); }
    return o;
}

// ------------------------------------------------------------------------------------------------ movies and TASVideos metadata
static char *movie_id_of(const char *movie) {
    char *dir = du_dirname(movie); const char *f = du_basename(dir); size_t n = strlen(f); char *r = NULL;
    if (n > 1 && (f[n - 1] == 'M' || f[n - 1] == 'S')) {
        int digits = 1; for (size_t i = 0; i + 1 < n; i++) digits &= f[i] >= '0' && f[i] <= '9';
        if (digits) r = strdup(f);
    }
    free(dir); return r;
}
static long count_lines_starting(const uint8_t *d, size_t n, int ch) {
    long c = 0; size_t i = 0;
    if (n >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) i = 3;
    for (int at_start = 1; i < n; i++) { if (at_start && d[i] == ch) c++; at_start = d[i] == '\n'; }
    return c;
}
static long timeline_frames(const char *plat, const char *movie) {
    if (streq(plat, "gb") || streq(plat, "gbc")) {
        DpTas tas;
        if (!dp_tas_load(movie, &tas, du_err, sizeof du_err)) return -1;
        long frames = tas.timeline_frames;
        dp_tas_free(&tas);
        return frames;
    }
    if (du_has_suffix(movie, ".vbm")) {   // the header's length: the recorder keeps extra input after it
        DpMovie m;
        if (!dp_movie_load(plat, movie, &m, du_err, sizeof du_err)) return -1;
        long frames = m.timeline_frames ? (long)m.timeline_frames : (long)m.frames;
        dp_movie_free(&m);
        return frames;
    }
    if (du_has_suffix(movie, ".bk2")) {
        size_t n; uint8_t *d = du_zip_member(movie, "Input Log.txt", &n); if (!d) return -1;
        long c = count_lines_starting(d, n, '|'); free(d); return c;
    }
    if (du_has_suffix(movie, ".lsmv")) {
        size_t n; uint8_t *d = du_zip_member(movie, "input", &n); if (!d) return -1;
        long c = count_lines_starting(d, n, 'F'); free(d); return c;
    }
    if (du_has_suffix(movie, ".smv")) {
        uint8_t h[20]; FILE *f = fopen(movie, "rb");
        if (f && fread(h, 1, 20, f) == 20 && !memcmp(h, "SMV\x1a", 4)) { fclose(f); return (long)(h[16] | h[17] << 8 | h[18] << 16 | (long)h[19] << 24); }
        if (f) fclose(f);
    }
    if (du_has_suffix(movie, ".fm2")) {   // FCEUX text movie: one '|' line per frame
        FILE *f = fopen(movie, "rb"); if (!f) return -1;
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)sz + 1); size_t r = d ? fread(d, 1, (size_t)sz, f) : 0; fclose(f);
        long c = d ? count_lines_starting(d, r, '|') : -1; free(d); return c;
    }
    if (du_has_suffix(movie, ".gmv")) {   // Gens movie: 64-byte header, 3 bytes per frame
        FILE *f = fopen(movie, "rb"); if (!f) return -1;
        fseek(f, 0, SEEK_END); long sz = ftell(f); fclose(f);
        return sz >= 64 ? (sz - 64) / 3 : -1;
    }
    snprintf(du_err, sizeof du_err, "unsupported movie timeline: %s", du_basename(movie));
    return -1;
}

typedef struct { char *emulator, *kind, *id; } Hit;
typedef struct { char *emulator; long frames; Hit *hits; int nhits; } Meta;

// bytes of a UTF-8 string that was double-encoded (UTF-8 read as latin-1): repair when the repair is valid UTF-8
static char *fix_latin1(const char *s) {
    size_t n = strlen(s); uint8_t *out = malloc(n + 1); size_t o = 0;
    for (size_t i = 0; i < n;) {
        uint8_t c = (uint8_t)s[i]; unsigned cp;
        if (c < 0x80) { cp = c; i++; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < n) { cp = (unsigned)(c & 0x1F) << 6 | ((uint8_t)s[i + 1] & 0x3F); i += 2; }
        else { free(out); return strdup(s); }   // longer sequences encode code points above latin-1: leave as is
        if (cp > 255) { free(out); return strdup(s); }
        out[o++] = (uint8_t)cp;
    }
    // validate the repaired bytes as UTF-8
    for (size_t i = 0; i < o;) {
        uint8_t c = out[i]; int len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!len || i + (size_t)len > o) { free(out); return strdup(s); }
        for (int k = 1; k < len; k++) if ((out[i + (size_t)k] & 0xC0) != 0x80) { free(out); return strdup(s); }
        i += (size_t)len;
    }
    out[o] = 0; return (char *)out;
}

static int require_movie(const char *deepeel, const char *rom, long frames, const char *identifier, Meta *m) {
    Proc p = {0}; sv_add(&p.argv, deepeel); sv_add(&p.argv, "tasdb"); sv_add(&p.argv, "emu"); sv_add(&p.argv, rom);
    sv_addf(&p.argv, "%ld", frames);
    if (identifier) { sv_add(&p.argv, "--id"); sv_add(&p.argv, identifier); }
    const char *db = getenv("DEEPEEL_TASDB");
    if (db) { sv_add(&p.argv, "--dir"); sv_add(&p.argv, db); }
    char *out = NULL; int rc = du_run(&p, &out); sv_free(&p.argv);
    Hit *hits = NULL; int nh = 0;
    for (char *line = strtok(out ? out : (char *)"", "\n"); line; line = strtok(NULL, "\n")) {
        if (strncmp(line, "emulator=", 9)) continue;
        char *k = strstr(line, " kind="), *i = k ? strstr(k, " id=") : NULL;
        if (!k || !i) continue;
        const char *ie = i + 4 + strcspn(i + 4, " \t");   // the id stops at the next field (zip=…)
        Hit h = { strndup(line + 9, (size_t)(k - line - 9)), strndup(k + 6, (size_t)(i - k - 6)), strndup(i + 4, (size_t)(ie - i - 4)) };
        hits = realloc(hits, (size_t)(nh + 1) * sizeof *hits); hits[nh++] = h;
    }
    free(out);
    if (identifier) {
        const char *kind = identifier[strlen(identifier) - 1] == 'M' ? "publication" : "submission";
        size_t idl = strlen(identifier) - 1; int k = 0;
        for (int i = 0; i < nh; i++) if (streq(hits[i].kind, kind) && strlen(hits[i].id) == idl && !strncmp(hits[i].id, identifier, idl)) hits[k++] = hits[i];
        nh = k;
    }
    if (rc || !nh) FAIL("tasmeta: TASVideos does not resolve this movie (%ld frames)\n  (run `deepeel tasdb sync --systems <SYS>` first)", frames);
    for (int i = 0; i < nh; i++) { char *f = fix_latin1(hits[i].emulator); free(hits[i].emulator); hits[i].emulator = f; }
    for (int i = 1; i < nh; i++) if (strcmp(hits[i].emulator, hits[0].emulator)) FAIL("tasmeta: ambiguous emulators for %ld frames", frames);
    fprintf(stderr, "tasmeta: %s (", hits[0].emulator);
    for (int i = 0; i < nh; i++) fprintf(stderr, "%s%s %s", i ? ", " : "", hits[i].kind, hits[i].id);
    fprintf(stderr, ") from the TASVideos API\n");
    m->emulator = strdup(hits[0].emulator); m->frames = frames; m->hits = hits; m->nhits = nh;
    return 1;
}
static JVal meta_json(const Meta *m) {
    JVal o = dpj_new(J_OBJ), a = dpj_new(J_ARR);
    dpj_set(&o, "emulator", dpj_s(m->emulator)); dpj_set(&o, "frames", dpj_n((double)m->frames));
    for (int i = 0; i < m->nhits; i++) {
        JVal h = dpj_new(J_OBJ);
        dpj_set(&h, "emulator", dpj_s(m->hits[i].emulator)); dpj_set(&h, "kind", dpj_s(m->hits[i].kind)); dpj_set(&h, "id", dpj_s(m->hits[i].id));
        dpj_push(&a, h);
    }
    dpj_set(&o, "matches", a);
    return o;
}
static int require_lib_for(const char *emu, const char *lib) {
    const char *v = strrchr(emu, ' '); v = v ? v + 1 : emu;
    char *r = du_resolve(lib); int ok = r && strstr(r, v) != NULL; free(r);
    if (!ok) FAIL("tasmeta: the movie needs %s but --lib is %s (its path must name %s)", emu, lib, v);
    return 1;
}

static int is_native(const char *ref) {
    if (!ref || !du_is_file(ref)) return 0;
    uint8_t m[4]; FILE *f = fopen(ref, "rb"); if (!f) return 0;
    int ok = fread(m, 1, 4, f) == 4 && !memcmp(m, "\x7f" "ELF", 4); fclose(f); return ok;
}

// ------------------------------------------------------------------------------------------------ drivers
typedef struct { Strv command, settings, caps, domains; JVal binary; int has_domains; } Src;
typedef struct {
    char *name, *stream, *log, *workdir; Src s;
    int has_adapter; JVal adapter; char *coverage; int has_ck; JVal ck;
} Driver;

// Screen stream (src/core/screencmp.h): both cores write their frames next to the capture; inspect compares them
static void screen_env(const Args *a, const char *stream, Strv *settings) {
    long every = a->screen_every >= 0 ? a->screen_every : (a->frames > 20000 ? 10 : 1);
    if (!stream || !every) return;
    char *t = du_fmt("%s.scr", stream); sv_set(settings, "DEEPEEL_SCREEN_OUT", t); free(t);
    sv_setf(settings, "DEEPEEL_SCREEN_EVERY", "%ld", every);
}
static void timing_watch_env(const Args *a, Strv *settings) {
    if (!a->timing_watch.n) return;
    if (lg_has_all(&a->timing_watch)) sv_set(settings, "DEEPEEL_DSY_TIMING_WATCH", "all");
    else {
        char buf[4096] = ""; Longs seen = {0};
        for (int i = 0; i < a->timing_watch.n; i++) {
            if (lg_has(&seen, a->timing_watch.v[i])) continue;
            lg_add(&seen, a->timing_watch.v[i]);
            char t[32]; snprintf(t, sizeof t, "%s0x%lx", *buf ? "," : "", a->timing_watch.v[i]); strncat(buf, t, sizeof buf - strlen(buf) - 1);
        }
        free(seen.v); sv_set(settings, "DEEPEEL_DSY_TIMING_WATCH", buf);
    }
    if (a->timing_watch_only) sv_set(settings, "DEEPEEL_DSY_TIMING_WATCH_ONLY", "1");
}
static void periodic_states(const Args *a, Longs *out) {
    if (!a->state_every) return;
    for (long f = a->state_every; f <= a->frames; f += a->state_every) if (f >= a->from_frame) lg_add(out, f);
}
static void join_longs(const Longs *l, char *buf, size_t cap) {
    buf[0] = 0;
    for (int i = 0; i < l->n; i++) { char t[24]; snprintf(t, sizeof t, "%s%ld", i ? "," : "", l->v[i]); strncat(buf, t, cap - strlen(buf) - 1); }
}

static int m0boy(const Args *a, const char *stream, const char *emulator, const char *movie, Src *s) {
    memset(s, 0, sizeof *s);
    const PlatCmd *pc = platform(a->platform);
    sv_add(&s->command, a->deepeel);
    for (int i = 0; i < 3 && pc->cli[i]; i++) sv_add(&s->command, pc->cli[i]);
    sv_add(&s->command, a->rom); sv_add(&s->command, "--tas"); sv_add(&s->command, movie);
    if (emulator && *emulator) { sv_add(&s->command, "--tas-emu"); sv_add(&s->command, emulator); }
    if ((streq(a->platform, "neogeo") || streq(a->platform, "saturn") || streq(a->platform, "gba")) && a->bios) {
        sv_add(&s->command, "--bios"); sv_add(&s->command, a->bios);
    }
    if (a->ng_boot_profile) {
        sv_add(&s->command, "--boot-profile"); sv_add(&s->command, a->ng_boot_profile);
    }
    { const char *L_[] = { "--replay-only", "--jobs", "1", "--no-event-probes", "--no-closure", "--max-total", "2000000000" }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
    if (stream && a->ng_events) sv_add(&s->command, "--dsy-events");
    if (stream && streq(a->platform, "saturn")) { sv_add(&s->command, "--dsy-frames"); sv_addf(&s->command, "%ld", a->frames); }   // the Saturn machine capture runs a fixed frame count
    if (stream) { sv_add(&s->command, "--dsy"); sv_add(&s->command, stream); if (a->flight_mb >= 0) { sv_add(&s->command, "--flight-mb"); sv_addf(&s->command, "%ld", a->flight_mb); } }
    if (caps(a->platform)->no_pointer_scan) sv_add(&s->command, "--no-pointer-scan");
    Longs saved = {0}; for (int i = 0; i < a->checkpoint.n; i++) lg_add(&saved, a->checkpoint.v[i]);
    for (int i = 0; i < a->save_states.n; i++) lg_add(&saved, a->save_states.v[i]);
    periodic_states(a, &saved); lg_sort_unique(&saved);
    if (saved.n) {
        char *dir = a->checkpoint.n ? du_with_suffix(stream, ".states") : du_join(a->state_dir, "m0boy");
        char list[4096]; join_longs(&saved, list, sizeof list);
        sv_add(&s->command, "--save-frames"); sv_add(&s->command, list); sv_add(&s->command, "--save-dir"); sv_add(&s->command, dir); free(dir);
    }
    free(saved.v);
    if (a->resume_from) { sv_add(&s->command, "--from-state"); sv_addf(&s->command, "%s/m0boy/f%ld.state", a->state_dir, a->resume_from); }
    sv_setf(&s->settings, "DEEPEEL_DSY_FRAMES", "%ld", a->frames);
    sv_setf(&s->settings, "DEEPEEL_DSY_FROM", "%ld", a->from_frame);
    sv_set(&s->settings, "DEEPEEL_DSY_DIGEST", "0");
    if (a->capture) sv_set(&s->settings, "DEEPEEL_DSY_DOMAINS", a->capture);
    // The default capture of a Saturn session is the general tier (#notice: the memories); the registers, CPUs, logs and the picture are
    // the debug tier a divergence dumps in full (the flight bundle's state.dsy holds every domain) or a --capture rule asks for.
    const int sat = streq(a->platform, "saturn");
    if (sat && !a->capture && !a->watch) sv_set(&s->settings, "DEEPEEL_DSY_DOMAINS", "#notice");
    // The picture block ("image", 215 KB a frame, 60 % of a NiGHTS capture) duplicates the .scr screen record: only a rule naming it (or *) captures it.
    if (sat && !(a->capture && (strstr(a->capture, "image") || strchr(a->capture, '*')))) sv_add(&s->command, "--dsy-no-image");
    screen_env(a, stream, &s->settings);
    if (a->state_every && !a->save_states.n) sv_set(&s->settings, "DEEPEEL_HISTORY_DUMP_MAX", "50000");
    if (caps(a->platform)->apu && stream && a->apu_trace) { char *t = du_with_suffix(stream, ".apu"); sv_set(&s->settings, "DEEPEEL_SNES_APU_TRACE", t); free(t); }
    if (a->coverage) { char *t = du_with_suffix(stream, ".coverage"); sv_add(&s->command, "--state-dir"); sv_add(&s->command, t); sv_add(&s->command, "--no-frontier"); free(t); }
    if (a->batch) sv_set(&s->settings, "DEEPEEL_DSY_DIRECT", "1");
    if (a->sample_every != 1) sv_setf(&s->settings, "DEEPEEL_DSY_STRIDE", "%ld", a->sample_every);
    if (a->timing_trace) { char *t = du_with_suffix(stream, ".timing.tsv"); sv_set(&s->settings, "DEEPEEL_DSY_TIMING_TRACE", t); free(t); timing_watch_env(a, &s->settings); }
    if (streq(a->platform, "gbc") && a->bios) sv_set(&s->settings, "DEEPEEL_TAS_CGB_BIOS", a->bios);
    { const DpEmuProfile *ep = dp_emu_profile_find(a->platform, emulator);
      for (size_t k = 0; ep && k < ep->n; k++) if (!(stream && ep->knobs[k].replay_only)) sv_set(&s->settings, ep->knobs[k].key, ep->knobs[k].value); }
    const RefBin *rb = refbin(emulator); const char *driver = rb ? rb->driver : "";
    if (streq(a->platform, "snes") && !a->source_driver) {
        if (streq(driver, "lsnes")) sv_set(&s->settings, "DEEPEEL_DSY_SNES_BOUNDARY", "lsnes-v085-compatibility");
        else if (streq(driver, "snes9x")) { const char *f = getenv("DEEPEEL_DSY_BOUNDARY_FORCE"); sv_set(&s->settings, "DEEPEEL_DSY_SNES_BOUNDARY", f ? f : "snes9x-compatibility"); }
    }
    if (streq(driver, "lsnes")) {
        if (a->compat) sv_set(&s->settings, "DEEPEEL_TAS_SNES_COMPAT", a->compat);
        size_t an = 0; uint8_t *alt = du_zip_member(movie, "setting.alttimings", &an);
        if (alt && an && alt[0] == '1') sv_set(&s->settings, "DEEPEEL_SNES_ALTPOLL", "1");
        free(alt);
    }
    else if (streq(driver, "snes9x")) sv_set(&s->settings, "DEEPEEL_TAS_SNES_COMPAT", "snes9x");
    else if (streq(a->compat, "bsnes-v087-randomized")) {
        size_t n; uint8_t *d = du_zip_member(movie, "SyncSettings.json", &n); if (!d) return 0;
        JVal *j = dpj_parse((char *)d); free(d);
        const JVal *o = dpj_get(j, "o"); const char *t = dpj_str(dpj_get(o, "$type"), "");
        int ok = !strncmp(t, "BizHawk.Emulation.Cores.Nintendo.SNES.LibsnesCore+", 50) && dpj_get(o, "RandomizedInitialState") && dpj_get(o, "RandomizedInitialState")->t == J_BOOL && dpj_get(o, "RandomizedInitialState")->boolean;
        dpj_free(j);
        if (!ok) FAIL("bsnes-v087-randomized requires a Libsnes movie with randomized initial state");
        sv_set(&s->settings, "DEEPEEL_TAS_SNES_COMPAT", a->compat);
    }
    s->binary = fingerprint(a->deepeel);
    sv_add(&s->caps, "frame"); sv_add(&s->caps, "native-save");
    return 1;
}

static int gambatte(const Args *a, const char *stream, const char *emulator, const char *movie, const char *reference, Src *s) {
    memset(s, 0, sizeof *s);
    const char *abi = abi_flag(emulator);
    if (!streq(a->platform, "gbc") || !abi) FAIL("no bundled %s reference driver for %s", a->platform, emulator);
    if (!a->bios || !reference) FAIL("the Gambatte source driver requires --bios and --reference");
    if (!require_lib_for(emulator, reference)) return 0;
    { const char *L_[] = { a->deepeel, "desync", "gambatte-reference", reference, a->rom, a->bios, movie, stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
    sv_add(&s->command, "--frames"); sv_addf(&s->command, "%ld", a->frames);
    sv_add(&s->command, "--from-frame"); sv_addf(&s->command, "%ld", a->from_frame);
    sv_add(&s->command, "--dsy"); sv_add(&s->command, abi);
    if (a->checkpoint.n) {
        char *d = du_with_suffix(stream, ".states"); sv_add(&s->command, "--state-dir"); sv_add(&s->command, d); free(d);
        for (int i = 0; i < a->checkpoint.n; i++) { sv_add(&s->command, "--checkpoint"); sv_addf(&s->command, "%ld", a->checkpoint.v[i]); }
    }
    s->binary = fingerprint(reference);
    sv_add(&s->caps, "frame"); sv_add(&s->caps, "native-save"); sv_add(&s->caps, "native-load");
    return 1;
}

// returns the driver family name ("lsnes"...) and the binary fingerprint
static int validate_snes_reference(const Args *a, const char *emulator, const char *reference, const char *movie, const char **name, JVal *binary) {
    const RefBin *rb = refbin(emulator);
    if (!reference) FAIL("the %s source driver requires --reference /path/to/executable", emulator);
    *binary = fingerprint(reference); *name = rb->driver;
    char rom_sha[65]; if (!file_sha256(a->rom, rom_sha)) return 0;
    if (is_native(reference) && !strcmp(rb->driver, "lsnes")) {
        dpj_set(binary, "native", dpj_s("bsnes v085 compatibility, lsnes rr2-beta23 patchset"));
        size_t n; uint8_t *d = du_zip_member(movie, "rom.sha256", &n); if (!d) return 0;
        char *t = (char *)d; while (n && (t[n - 1] == '\n' || t[n - 1] == ' ' || t[n - 1] == '\r')) t[--n] = 0;
        int ok = !strcmp(t, rom_sha); free(d);
        if (!ok) FAIL("ROM SHA-256 does not match the LSMV");
        return 1;
    }
    const char *got = dpj_str(dpj_get(binary, "sha256"), "");
    if (strcmp(got, rb->sha256) && !a->allow_unpinned) FAIL("expected the published %s executable", emulator);
    if (!du_has_suffix(movie, rb->suffix)) FAIL("the %s source driver requires a %s film", emulator, rb->suffix);
    if (!strcmp(rb->driver, "snes9x")) {
        uint8_t m[4]; FILE *f = fopen(movie, "rb"); int ok = f && fread(m, 1, 4, f) == 4 && !memcmp(m, "SMV\x1a", 4); if (f) fclose(f);
        if (!ok) FAIL("the Snes9x source driver requires a plain SMV film");
        return 1;
    }
    if (!strcmp(rb->driver, "lsnes")) {
        size_t n; uint8_t *d = du_zip_member(movie, "rom.sha256", &n); if (!d) return 0;
        char *t = (char *)d; while (n && (t[n - 1] == '\n' || t[n - 1] == ' ' || t[n - 1] == '\r')) t[--n] = 0;
        int ok = !strcmp(t, rom_sha); free(d);
        if (!ok) FAIL("ROM SHA-256 does not match the LSMV");
    } else {
        size_t n; uint8_t *d = du_zip_member(movie, "SyncSettings.json", &n); if (!d) return 0;
        JVal *j = dpj_parse((char *)d); free(d);
        const char *t = dpj_str(dpj_get(dpj_get(j, "o"), "$type"), "");
        int ok = !strncmp(t, "BizHawk.Emulation.Cores.Nintendo.SNES.LibsnesCore+", 50); dpj_free(j);
        if (!ok) FAIL("the BizHawk SNES source driver requires Libsnes");
        char *dir = du_dirname(reference); char *core = du_fmt("%s/dll/libsnes.wbx.gz", dir); free(dir);
        JVal cf = fingerprint(core);
        int same = streq(dpj_str(dpj_get(&cf, "sha256"), ""), BIZHAWK_LIBSNES_SHA256);
        free(core);
        if (!same) FAIL("expected the published BizHawk 2.5.2 Libsnes core");
        dpj_set(binary, "core", cf);
    }
    return 1;
}

// md / nes / pce / sms / ngp against BizHawk (mono) and any platform against a libretro core given as --reference CORE.so
static int generic_source(const Args *a, const char *stream, const char *emulator, const char *movie, const char *reference, Src *s) {
    memset(s, 0, sizeof *s);
    int lr = reference && du_has_suffix(reference, ".so");
    const char *core, *wbx;
    if (!lr && streq(a->platform, "nes") && strcasestr(emulator, "fceux")) {   // FCEUX itself, headless (desync fceux-reference)
        { const char *L_[] = { a->deepeel, "desync", "fceux-reference", a->platform, a->rom, movie, stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
        const char *fx = getenv("DEEPEEL_FCEUX"); char *hb = du_fmt("%s/dev/fceux/build2/src/fceux", getenv("HOME") ? getenv("HOME") : ".");
        s->binary = fingerprint(fx && *fx ? fx : hb); free(hb);
        sv_add(&s->command, "--frames"); sv_addf(&s->command, "%ld", a->frames);
        sv_add(&s->command, "--from-frame"); sv_addf(&s->command, "%ld", a->from_frame);
        screen_env(a, stream, &s->settings);
        sv_add(&s->caps, "frame");
        {   // a profile that gives m0boy FCEUX's power-on RAM pattern means the oracle must keep its own (the script zeroes it otherwise)
            const DpEmuProfile *ep = dp_emu_profile_find(a->platform, emulator);
            for (size_t k = 0; ep && k < ep->n; k++) if (streq(ep->knobs[k].key, "DP_NES_RAM_FILL")) sv_set(&s->settings, "DSY_KEEP_POWER_RAM", "1");
        }
        return 1;
    }
    if (!lr && streq(a->platform, "ws") && strcasestr(emulator, "bizhawk")) {   // Cygne of that very release (desync cygne-reference)
        char *bin = dp_cygne_prepare(emulator); if (!bin) return 0;
        { const char *L_[] = { a->deepeel, "desync", "cygne-reference", emulator, a->rom, movie, stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
        s->binary = fingerprint(bin); free(bin);
        sv_add(&s->command, "--frames"); sv_addf(&s->command, "%ld", a->frames);
        sv_add(&s->command, "--from-frame"); sv_addf(&s->command, "%ld", a->from_frame);
        if (a->timing_trace && stream) { char *t = du_with_suffix(stream, ".timing.tsv"); sv_set(&s->settings, "DEEPEEL_DSY_TIMING_TRACE", t); free(t); timing_watch_env(a, &s->settings);
            sv_setf(&s->settings, "DEEPEEL_DSY_FROM", "%ld", a->from_frame); }
        screen_env(a, stream, &s->settings);
        sv_add(&s->caps, "frame");
        return 1;
    }
    if (!lr && !(strcasestr(emulator, "bizhawk") && dp_bizhawk_core_of(a->platform, &core, &wbx)))
        FAIL("no bundled %s reference driver for %s (give --reference CORE.so for a libretro core)", a->platform, emulator);
    if (lr) {
        { const char *L_[] = { a->deepeel, "desync", "lr-reference", reference, a->rom, movie, stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
        s->binary = fingerprint(reference);
    } else {
        char *bh, *hawk; if (!dp_bizhawk_prepare(wbx, &bh, &hawk)) return 0;
        { const char *L_[] = { a->deepeel, "desync", "bizhawk-reference", a->platform, a->rom, movie, stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
        s->binary = fingerprint(bh); free(bh); free(hawk);
    }
    sv_add(&s->command, "--frames"); sv_addf(&s->command, "%ld", a->frames);
    sv_add(&s->command, "--from-frame"); sv_addf(&s->command, "%ld", a->from_frame);
    if (a->timing_trace && stream) { char *t = du_with_suffix(stream, ".timing.tsv"); sv_set(&s->settings, "DEEPEEL_DSY_TIMING_TRACE", t); free(t); timing_watch_env(a, &s->settings); }
    screen_env(a, stream, &s->settings);   // bizhawk_dsy and lr-reference write the stream
    sv_add(&s->caps, "frame");
    return 1;
}

static int bundled_source(const Args *a, const char *stream, const char *emulator, const char *movie, const char *reference, Src *s) {
    if ((!streq(a->platform, "snes") && !streq(a->platform, "gbc") && !streq(a->platform, "gb")) || (reference && du_has_suffix(reference, ".so")) || (streq(a->platform, "gb") && !reference && strcasestr(emulator, "bizhawk"))) return generic_source(a, stream, emulator, movie, reference, s);
    if (strcasestr(emulator, "VBA"))
        FAIL("no bundled reference driver for %s; pass --source-driver for the recorder, or --core m0boy for candidate capture", emulator);
    if (!streq(a->platform, "snes") || !refbin(emulator)) return gambatte(a, stream, emulator, movie, reference, s);
    memset(s, 0, sizeof *s);
    const char *name; JVal binary;
    if (!validate_snes_reference(a, emulator, reference, movie, &name, &binary)) return 0;
    { const char *L_[] = { a->deepeel, "desync", "snes-reference", reference, a->rom, movie, stream, "--emulator", name }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
    sv_add(&s->command, "--frames"); sv_addf(&s->command, "%ld", a->frames);
    sv_add(&s->command, "--from-frame"); sv_addf(&s->command, "%ld", a->from_frame);
    sv_add(&s->command, "--sample-every"); sv_addf(&s->command, "%ld", a->sample_every);
    for (int i = 0; i < a->checkpoint.n; i++) { sv_add(&s->command, "--checkpoint"); sv_addf(&s->command, "%ld", a->checkpoint.v[i]); }
    Longs native = {0}; periodic_states(a, &native);
    for (int i = 0; i < a->save_states.n; i++) lg_add(&native, a->save_states.v[i]);
    lg_sort_unique(&native);
    int nat = is_native(reference) && !strcmp(name, "lsnes");
    if (nat && !strcmp(name, "lsnes")) {
        char *d = du_join(a->state_dir, "source"); sv_set(&s->settings, "DEEPEEL_NATIVE_STATE_DIR", d);
        if (native.n) { char l[4096]; join_longs(&native, l, sizeof l); sv_set(&s->settings, "DEEPEEL_NATIVE_SAVE_STATES", l); }
        char *saved = du_fmt("%s/f%ld.bin", d, a->resume_from);
        if (a->resume_from && du_is_file(saved)) { char *v = du_fmt("%ld:%s", a->resume_from, saved); sv_set(&s->settings, "DEEPEEL_NATIVE_LOAD_STATE", v); free(v); }
        free(saved); free(d);
        screen_env(a, stream, &s->settings);   // the native harness writes its picture
    }
    free(native.v);
    if (!strcmp(name, "snes9x") && a->apu_trace) { char *t = du_with_suffix(stream, ".ref.apu"); sv_set(&s->settings, "DEEPEEL_SNES_APU_TRACE", t); free(t); }
    if (a->timing_trace) {
        if ((strcmp(name, "lsnes") || !nat) && lg_has_all(&a->timing_watch)) FAIL("--timing-watch all needs the native harness (tools/bsnes_native) as --reference");
        if (!strcmp(name, "snes9x") && a->timing_watch.n) FAIL("the Snes9x harness exposes MMIO only; use --timing-trace without --timing-watch");
        timing_watch_env(a, &s->settings);
        char *t = du_with_suffix(stream, ".timing.tsv"); sv_set(&s->settings, "DEEPEEL_DSY_TIMING_TRACE", t); free(t);
        sv_setf(&s->settings, "DEEPEEL_DSY_FROM", "%ld", a->from_frame); sv_setf(&s->settings, "DEEPEEL_DSY_FRAMES", "%ld", a->frames);
    }
    if (!strcmp(name, "snes9x") && a->sample_every != 1) sv_setf(&s->settings, "DEEPEEL_DSY_STRIDE", "%ld", a->sample_every);
    s->binary = binary;
    sv_add(&s->caps, "frame"); sv_add(&s->caps, "native-save");
    for (const char *const *d = default_domains(name); *d; d++) sv_add(&s->domains, *d);
    s->has_domains = 1;
    return 1;
}

static int external_source(const Args *a, const char *stream, const char *emulator, const char *movie, const char *reference, Src *s) {
    (void)movie; (void)reference; memset(s, 0, sizeof *s);
    Proc p = {0}; sv_add(&p.argv, a->source_driver); sv_add(&p.argv, "--identify"); p.strip_dp = 1; p.timeout = 15;
    char *out = NULL; int rc = du_run(&p, &out); sv_free(&p.argv);
    JVal *d = rc ? NULL : dpj_parse(out ? out : ""); free(out);
    if (rc || !d) FAIL("source driver --identify failed");
    if (!dpj_is(d, J_OBJ) || dpj_num(dpj_get(d, "protocol"), 0) != 1 || !streq(dpj_str(dpj_get(d, "emulator"), NULL), emulator))
        FAIL("source driver must implement protocol 1 for %s", emulator);
    int plat = 0; const JVal *pl = dpj_get(d, "platforms");
    for (size_t i = 0; pl && i < pl->n; i++) plat |= streq(dpj_str(&pl->kids[i], ""), a->platform);
    if (!plat) FAIL("source driver does not support %s", a->platform);
    const JVal *cp = dpj_get(d, "capabilities"); int frame = 0, save = 0, sampled = 0;
    for (size_t i = 0; cp && i < cp->n; i++) { const char *c = dpj_str(&cp->kids[i], ""); sv_add(&s->caps, c); frame |= !strcmp(c, "frame"); save |= !strcmp(c, "native-save"); sampled |= !strcmp(c, "sample-every"); }
    if (!frame || (a->sample_every != 1 && !sampled) || (a->checkpoint.n && !save)) FAIL("source driver lacks the requested capture capabilities");
    sv_add(&s->command, a->source_driver); sv_add(&s->command, "--manifest"); sv_addf(&s->command, "%s/manifest.json", a->out);
    sv_add(&s->command, "--stream"); sv_add(&s->command, du_basename(stream));
    const char *bin = dpj_str(dpj_get(d, "binary"), NULL);
    if (!bin || bin[0] != '/') FAIL("source driver must identify its emulator binary by absolute path");
    s->binary = fingerprint(bin);
    dpj_free(d);
    return 1;
}

// ------------------------------------------------------------------------------------------------ running drivers
static int run_all(Driver *dr, int n, const char *out) {
    pid_t *pid = calloc((size_t)n, sizeof *pid); int *rc = calloc((size_t)n, sizeof *rc);
    for (int i = 0; i < n; i++) {
        Proc p = {0}; p.argv = dr[i].s.command; p.env = dr[i].s.settings; p.strip_dp = 1;
        const char *db = getenv("DEEPEEL_TASDB");
        if (db && !du_env_get(&p.env, "DEEPEEL_TASDB")) { char *ab = du_resolve(db); sv_set(&p.env, "DEEPEEL_TASDB", ab); free(ab); }
        const char *snap = getenv("DEEPEEL_DSY_SNAP");   // the snapshot interval of the streams the drivers write
        if (snap && !du_env_get(&p.env, "DEEPEEL_DSY_SNAP")) sv_set(&p.env, "DEEPEEL_DSY_SNAP", snap);
        static const char *const wfmt[] = { "DEEPEEL_DSY_COMPRESS", "DEEPEEL_DSY_ZSTD" };   // the codec switch and its level follow too
        for (unsigned k = 0; k < 2; k++) { const char *v = getenv(wfmt[k]); if (v && !du_env_get(&p.env, wfmt[k])) sv_set(&p.env, wfmt[k], v); }
        p.cwd = du_fmt("%s/%s", out, dr[i].workdir); p.log = du_fmt("%s/%s", out, dr[i].log);
        pid[i] = du_spawn(&p, NULL); rc[i] = pid[i] < 0 ? -1 : 0;
    }
    for (int i = 0; i < n; i++) if (pid[i] > 0) rc[i] = du_wait(pid[i], 0);
    int ok = 1;
    for (int i = 0; i < n && ok; i++) {
        if (rc[i]) { snprintf(du_err, sizeof du_err, "%s exited %d, see %s", dr[i].name, rc[i], dr[i].log); ok = 0; break; }
        const char *tr = du_env_get(&dr[i].s.settings, "DEEPEEL_DSY_TIMING_TRACE");
        if (tr && du_size(tr) <= 0) { snprintf(du_err, sizeof du_err, "%s produced no timing trace; check its instrumentation", dr[i].name); ok = 0; }
    }
    free(pid); free(rc); return ok;
}

static int validate_stream(const char *path, long first, long last, long stride) {
    const char *name = du_basename(path);
    DsyReader r;
    if (!dsy_open(&r, path, 1)) FAIL("%s: expected an aligned DSY capture", name);   // DSY4 written aligned
    r.quiet = 1; r.check_order = 0;
    for (long expected = first;; expected += stride) {
        if (expected >= last) expected = last;
        DsyRec rec;
        int rc = dsy_next(&r, &rec);
        if (rc < 0) { dsy_close(&r); FAIL("%s: invalid capture at frame %ld", name, expected); }
        if (rc == 0) { dsy_close(&r); FAIL("%s: truncated capture", name); }
        int bad = (long)rec.frame != expected || !rec.n;
        for (unsigned k = 0; !bad && k < rec.n; k++) bad = !rec.b[k].len;
        dsy_rec_free(&rec);
        if (bad) { dsy_close(&r); FAIL("%s: invalid capture at frame %ld", name, expected); }
        if (expected == last) break;
    }
    DsyRec extra; int more = dsy_next(&r, &extra) != 0; dsy_rec_free(&extra); dsy_close(&r);
    if (more) FAIL("%s: captures past requested frame %ld", name, last);
    return 1;
}

// ------------------------------------------------------------------------------------------------ inspect
static void describe_pair(const char *ref_stream, const char *cand_stream, const JVal *pair, JBuf *lines) {
    const char *status = dpj_str(dpj_get(pair, "status"), "");
    jb_printf(lines, "%s / %s: %s", ref_stream, cand_stream, status);
    if (!strcmp(status, "match")) jb_printf(lines, " (%ld frames)", (long)dpj_num(dpj_get(pair, "matched"), 0));
    else {
        const char *dom = dpj_str(dpj_get(pair, "domain"), ""); if (!*dom) dom = "-";
        jb_printf(lines, " (frame %ld, domain %s", (long)dpj_num(dpj_get(pair, "frame_a"), 0), dom);
        if (!strcmp(status, "diverged"))
            jb_printf(lines, ", byte 0x%lx, 0x%02lx / 0x%02lx", (long)dpj_num(dpj_get(pair, "offset"), 0), (long)dpj_num(dpj_get(pair, "value_a"), 0), (long)dpj_num(dpj_get(pair, "value_b"), 0));
        if (!strcmp(status, "diverged")) {
            const char *per = dpj_str(dpj_get(pair, "persistence"), "");
            jb_printf(lines, ", %ld byte(s) differ", (long)dpj_num(dpj_get(pair, "diff_bytes"), 0));
            if (*per) jb_printf(lines, ", %s", per);
            long sf = (long)dpj_num(dpj_get(pair, "sustained_frame"), 0);
            if (sf) jb_printf(lines, "; first sustained difference at frame %ld, %s byte 0x%lx, 0x%02lx / 0x%02lx", sf, dpj_str(dpj_get(pair, "sustained_domain"), "-"), (long)dpj_num(dpj_get(pair, "sustained_offset"), 0), (long)dpj_num(dpj_get(pair, "sustained_value_a"), 0), (long)dpj_num(dpj_get(pair, "sustained_value_b"), 0));
            const char *note = dpj_str(dpj_get(pair, "note"), "");
            if (*note) jb_printf(lines, "\n  %s", note);
        }
        jb_puts(lines, ")");
    }
    jb_puts(lines, "\n");
}

// In-process inspect (same code as `desync inspect`): stream paths are relative to the session directory.
// Differences count as sustained after INSPECT_SUSTAIN consecutive frames; a shorter run is reported as transient.
#define INSPECT_SUSTAIN 3
// `--ignore DOMAIN:LO-HI` (repeatable): byte ranges left out of the comparison, e.g. uninitialised stack or a hardware-shadow flag bit
static DpDsyIgnore g_ign[32]; static unsigned g_nign;
static int add_ignore(const char *spec) {
    const char *c = strchr(spec, ':'); char *e;
    if (!c || c == spec || (size_t)(c - spec) >= sizeof g_ign[0].block || g_nign >= 32) return 0;
    DpDsyIgnore *g = &g_ign[g_nign]; memset(g, 0, sizeof *g); memcpy(g->block, spec, (size_t)(c - spec));
    g->lo = (uint32_t)strtoul(c + 1, &e, 0); g->hi = *e == '-' ? (uint32_t)strtoul(e + 1, &e, 0) : g->lo;
    if (*e || g->hi < g->lo) return 0;
    g_nign++; return 1;
}
static JVal *run_inspect(const char *deepeel, const char *out, const Strv *opts, const Strv *domains, const char *s1, const char *s2, int *rc, const char *platform) {
    (void)deepeel;
    char *p1 = s1[0] == '/' ? du_fmt("%s", s1) : du_join(out, s1), *p2 = s2[0] == '/' ? du_fmt("%s", s2) : du_join(out, s2);
    char *paths[2] = { p1, p2 }, *doms[64]; int nd = 0, sampled = 0;
    for (int i = 0; i < domains->n && nd < 64; i++) doms[nd++] = domains->v[i];
    for (int i = 0; i < opts->n; i++) if (streq(opts->v[i], "--sampled")) sampled = 1;
    char *txt = NULL; size_t len = 0; FILE *mem = open_memstream(&txt, &len);
    *rc = mem ? dp_dsy_inspect_ex(2, paths, mem, 1, nd, doms, sampled, g_ign, g_nign, INSPECT_SUSTAIN, platform) : 2;
    if (mem) fclose(mem);
    free(p1); free(p2);
    JVal *j = dpj_parse(txt ? txt : ""); free(txt);
    return j;
}

static int write_report_txt(const char *out, const char *text) {
    char *p = du_join(out, "report.txt"); int ok = du_write_file(p, text, strlen(text)); free(p);
    fputs(text, stdout); return ok;
}

// Screen verdict of a pair: share of pixels off per frame, aggregated.  A RAM difference with a healed screen is not a desync.
static void attach_screen(const char *out, const char *s1, const char *s2, JVal *pr, JBuf *lines) {
    char *a = du_fmt("%s/%s.scr", out, s1), *b = du_fmt("%s/%s.scr", out, s2);
    const char *ep = getenv("DEEPEEL_SCREEN_PCT"), *et = getenv("DEEPEEL_SCREEN_TOL");
    double pct = ep && *ep ? atof(ep) : DP_SCR_DEFAULT_PCT; int tol = et && *et ? atoi(et) : DP_SCR_DEFAULT_TOL;
    DpScrStats st;
    if (du_is_file(a) && du_is_file(b) && dp_scr_compare(a, b, pct, (uint8_t)tol, &st) && st.compared) {
        const char *v = dp_scr_verdict(&st);
        JVal o = dpj_new(J_OBJ);
        dpj_set(&o, "verdict", dpj_s(v)); dpj_set(&o, "compared", dpj_n(st.compared)); dpj_set(&o, "off", dpj_n(st.off));
        dpj_set(&o, "off_share_pct", dpj_n(100.0 * st.off / st.compared)); dpj_set(&o, "mean_pct", dpj_n(st.mean_pct));
        dpj_set(&o, "max_pct", dpj_n(st.max_pct)); dpj_set(&o, "max_frame", dpj_n(st.max_frame));
        dpj_set(&o, "longest_run", dpj_n(st.longest_run)); dpj_set(&o, "first_off", dpj_n(st.first_off));
        dpj_set(&o, "threshold_pct", dpj_n(pct)); dpj_set(&o, "tolerance", dpj_n(tol)); dpj_set(&o, "size_mismatch", dpj_n(st.size_mismatch));
        dpj_set(pr, "screen", o);
        jb_printf(lines, "  screen: %s (%u frame(s) compared, %u off at >= %g%% of pixels (tol %d), mean %.3f%%, max %.2f%% at frame %u, longest run %u%s)\n",
                  v, st.compared, st.off, pct, tol, st.mean_pct, st.max_pct, st.max_frame, st.longest_run, st.size_mismatch ? "; resampled (sizes differ)" : "");
    }
    free(a); free(b);
}

static int inspect_session(const char *deepeel, const char *out, int *status) {
    char *mp = du_join(out, "manifest.json"); size_t n; uint8_t *txt = du_read_file(mp, &n); free(mp);
    if (!txt) return 0;
    JVal *man = dpj_parse((char *)txt); free(txt);
    if (!man) FAIL("invalid manifest.json");
    int version = (int)dpj_num(dpj_get(man, "version"), 0);
    if (version != 1 && version != 2) FAIL("unsupported session manifest");
    long first = (long)dpj_num(dpj_get(man, "first_frame"), 0), last = (long)dpj_num(dpj_get(man, "last_frame"), 0);
    long mframes = (long)dpj_num(dpj_get(dpj_get(man, "metadata"), "frames"), 0);
    if (version == 1) {
        const char *anchor = dpj_str(dpj_get(man, "anchor"), "");
        if (strcmp(anchor, "movie-frame-end") && strcmp(anchor, "snes-scanline-241")) FAIL("unsupported session manifest");
    }
    if (!(1 <= first && first <= last && last <= mframes)) FAIL("invalid capture window in session manifest");
    const JVal *drivers = dpj_get(man, "drivers");
    long stride = (long)dpj_num(dpj_get(man, "sample_every"), 1);
    if (stride < 1) FAIL("invalid sampling stride in session manifest");
    if (version == 1) { stride = 1; if (!drivers || drivers->n < 2) FAIL("session requires at least two streams"); }
    for (size_t i = 0; drivers && i < drivers->n; i++) {
        const char *s = dpj_str(dpj_get(&drivers->kids[i], "stream"), "");
        for (size_t k = 0; k < i; k++) if (streq(dpj_str(dpj_get(&drivers->kids[k], "stream"), ""), s)) FAIL("session stream names must be distinct");
        if (strchr(s, '/') || !du_has_suffix(s, ".dsy")) FAIL("session stream names must be local .dsy files");
        char *p = du_join(out, s); int ok = validate_stream(p, first, last, stride); free(p);
        if (!ok) return 0;
    }
    const char *platform_name = dpj_str(dpj_get(man, "platform"), "");
    JVal report = dpj_new(J_ARR); JBuf lines = {0}; int rc = 0, all_match = 1;
    if (version == 1) {
        const JVal *dom = dpj_get(man, "comparison_domains"); Strv doms = {0};
        for (size_t i = 0; dom && i < dom->n; i++) sv_add(&doms, dpj_str(&dom->kids[i], ""));
        Strv none = {0};
        JVal *pairs = run_inspect(deepeel, out, &none, &doms, dpj_str(dpj_get(&drivers->kids[0], "stream"), ""), dpj_str(dpj_get(&drivers->kids[1], "stream"), ""), &rc, platform_name);
        // version 1 manifests list every stream: inspect compares the first against all the others
        (void)pairs;
        FAIL("version 1 session manifests are no longer supported; re-run the session");
    }
    int boot = streq(dpj_str(dpj_get(man, "initial_state"), ""), "boot");
    const char *unit = boot && streq(platform_name, "dos") ? "instructions" : "frames";
    jb_printf(&lines, "Platform %s | %s %s %ld–%ld\n",
              platform_name, boot ? "neutral boot" : "movie", unit, first, last);
    Strv opts = {0}; if (stride != 1) sv_add(&opts, "--sampled");
    const JVal *tracks = dpj_get(man, "tracks");
    for (size_t t = 0; tracks && t < tracks->n; t++) {
        const JVal *tr = &tracks->kids[t];
        const char *s1 = dpj_str(dpj_get(tr, "m0boy"), ""), *s2 = dpj_str(dpj_get(tr, "source"), "");
        if (boot) { const char *x = s1; s1 = s2; s2 = x; }
        int h1 = 0, h2 = 0;
        for (size_t i = 0; i < drivers->n; i++) { const char *s = dpj_str(dpj_get(&drivers->kids[i], "stream"), ""); h1 |= streq(s, s1); h2 |= streq(s, s2); }
        if (!h1 || !h2) continue;   // a single-core capture has a validated stream, but no pair
        Strv doms = {0}; const JVal *dj = dpj_get(tr, "domains");
        for (size_t i = 0; dj && i < dj->n; i++) sv_add(&doms, dpj_str(&dj->kids[i], ""));
        JVal *pairs = run_inspect(deepeel, out, &opts, &doms, s1, s2, &rc, platform_name);
        if (!pairs || !dpj_is(pairs, J_ARR)) FAIL("desync inspect produced no report for %s / %s", s1, s2);
        const JVal *mv = dpj_get(tr, "movie");
        const char *mpath = dpj_is(mv, J_OBJ) ? dpj_str(dpj_get(mv, "path"), "") : NULL;
        jb_printf(&lines, "Track %ld: %s | %s | %s\n", (long)dpj_num(dpj_get(tr, "index"), 0), dpj_str(dpj_get(tr, "emulator"), ""), mpath ? du_basename(mpath) : "neutral input", dpj_str(dpj_get(tr, "anchor"), ""));
        if (doms.n) { jb_puts(&lines, "Compared domains: "); for (int i = 0; i < doms.n; i++) jb_printf(&lines, "%s%s", i ? ", " : "", doms.v[i]); jb_puts(&lines, "\n"); }
        for (size_t i = 0; i < pairs->n; i++) {
            JVal pr = pairs->kids[i]; memset(&pairs->kids[i], 0, sizeof pairs->kids[i]);
            describe_pair(s1, s2, &pr, &lines);
            if (mpath && streq(dpj_str(dpj_get(man, "initial_state"), ""), "movie") &&
                streq(dpj_str(dpj_get(&pr, "status"), ""), "diverged")) {
                // Both streams passed validate_stream. Count actual samples because the
                // final frame can be present even when it falls between stride boundaries.
                long frame = (long)dpj_num(dpj_get(&pr, "frame_a"), 0);
                long matched = (long)dpj_num(dpj_get(&pr, "matched"), -1);
                int exact = first == 1 && matched == frame - 1;
                dpj_set(&pr, "first_movie_divergence", exact ? dpj_n(frame) : dpj_new(J_NULL));
                if (exact) jb_printf(&lines, "First movie divergence in compared domains at frame %ld.\n", frame);
                else jb_printf(&lines, "First observed difference at frame %ld. Earlier movie frames were omitted.\n", frame);
            }
            attach_screen(out, s1, s2, &pr, &lines);
            all_match &= streq(dpj_str(dpj_get(&pr, "status"), ""), "match");
            dpj_set(&pr, "track", dpj_n(dpj_num(dpj_get(tr, "index"), 0)));
            dpj_set(&pr, "emulator", dpj_s(dpj_str(dpj_get(tr, "emulator"), "")));
            dpj_set(&pr, "movie", mpath ? dpj_s(mpath) : dpj_new(J_NULL));
            dpj_push(&report, pr);
        }
        free(pairs);
    }
    char *rp = du_join(out, "report.json"); int ok = save_json(rp, &report); free(rp);
    if (!ok) return 0;
    if (!write_report_txt(out, lines.p ? lines.p : "")) return 0;
    *status = all_match ? 0 : (rc ? rc : 1);
    return 1;
}

// ------------------------------------------------------------------------------------------------ manifest
typedef struct { int index; JVal movie; int has_movie; char *emulator; long frames; char *m0boy, *source; Strv domains; char *anchor; } Track;

static JVal driver_json(const Driver *d) {
    JVal o = dpj_new(J_OBJ);
    dpj_set(&o, "name", dpj_s(d->name)); dpj_set(&o, "binary", d->s.binary);
    dpj_set(&o, "stream", dpj_s(d->stream)); dpj_set(&o, "log", dpj_s(d->log));
    dpj_set(&o, "command", strv_json(&d->s.command)); dpj_set(&o, "settings", env_json(&d->s.settings));
    dpj_set(&o, "capabilities", strv_json(&d->s.caps));
    if (d->has_adapter) dpj_set(&o, "adapter", d->adapter);
    if (d->workdir) dpj_set(&o, "workdir", dpj_s(d->workdir));
    if (d->coverage) dpj_set(&o, "coverage", dpj_s(d->coverage));
    if (d->has_ck) dpj_set(&o, "checkpoints", d->ck);
    return o;
}
static int save_manifest(const Args *a, const char *initial, JVal metadata, const JVal *inputs, const Longs *checkpoint, int sample_every, Track *tr, int ntr, Driver *dr, int ndr) {
    // every json value is copied shallowly into the tree: build a fresh tree per call from owned data
    JVal m = dpj_new(J_OBJ);
    dpj_set(&m, "version", dpj_n(2)); dpj_set(&m, "platform", dpj_s(a->platform)); dpj_set(&m, "initial_state", dpj_s(initial));
    dpj_set(&m, "metadata", metadata);
    dpj_set(&m, "first_frame", dpj_n((double)a->from_frame)); dpj_set(&m, "last_frame", dpj_n((double)a->frames));
    if (checkpoint) { JVal c = dpj_new(J_ARR); for (int i = 0; i < checkpoint->n; i++) dpj_push(&c, dpj_n((double)checkpoint->v[i])); dpj_set(&m, "checkpoint_frames", c); }
    dpj_set(&m, "sample_every", dpj_n(sample_every)); dpj_set(&m, "inputs", *inputs);
    JVal ta = dpj_new(J_ARR);
    for (int i = 0; i < ntr; i++) {
        JVal t = dpj_new(J_OBJ);
        dpj_set(&t, "index", dpj_n(tr[i].index)); dpj_set(&t, "movie", tr[i].has_movie ? tr[i].movie : dpj_new(J_NULL));
        dpj_set(&t, "emulator", dpj_s(tr[i].emulator)); dpj_set(&t, "frames", dpj_n((double)tr[i].frames));
        dpj_set(&t, "m0boy", dpj_s(tr[i].m0boy)); dpj_set(&t, "source", dpj_s(tr[i].source));
        dpj_set(&t, "domains", strv_json(&tr[i].domains)); dpj_set(&t, "anchor", dpj_s(tr[i].anchor));
        dpj_push(&ta, t);
    }
    dpj_set(&m, "tracks", ta);
    JVal da = dpj_new(J_ARR); for (int i = 0; i < ndr; i++) dpj_push(&da, driver_json(&dr[i]));
    dpj_set(&m, "drivers", da);
    char *p = du_join(a->out, "manifest.json"); int ok = save_json(p, &m); free(p);
    return ok;   // the tree shares leaf buffers with the live structs: it is intentionally not freed
}

// ------------------------------------------------------------------------------------------------ boot
static int run_boot(Args *a, int *status) {
    int dos = streq(a->platform, "dos");
    const char *emulator = dos ? "DOS external DSY4 driver" : "Snes9x 1.43 rr";
    Strv domains = {0};
    if (a->domain.n) for (int i = 0; i < a->domain.n; i++) sv_add(&domains, a->domain.v[i]);
    else if (dos) sv_add(&domains, "cpu");
    else { static const char *const D_[] = { "wram", "vram", "oam", "cgram" }; for (int q_ = 0; q_ < 4; q_++) sv_add(&domains, D_[q_]); }
    Track tr = { 0 }; tr.emulator = (char *)emulator; tr.frames = a->frames; tr.m0boy = "m0boy.dsy"; tr.source = "source.dsy"; tr.domains = domains; tr.anchor = dos ? "dos-instruction-end" : "snes-scanline-224";
    Driver dr[2]; int nd = 0;
    for (int w = 0; w < 2; w++) {
        const char *name = a->core.n ? NULL : (w ? "source" : "m0boy");
        if (a->core.n) { if (w >= a->core.n) break; name = a->core.v[w]; }
        Driver *d = &dr[nd++]; memset(d, 0, sizeof *d);
        d->name = strdup(name); d->stream = strdup(!strcmp(name, "m0boy") ? tr.m0boy : tr.source);
        char *stream = du_join(a->out, d->stream);
        d->log = du_fmt("%s.log", name); d->workdir = strdup(name);
        Src *s = &d->s;
        sv_setf(&s->settings, "DEEPEEL_DSY_FROM", "%ld", a->from_frame); sv_setf(&s->settings, "DEEPEEL_DSY_FRAMES", "%ld", a->frames);
        sv_setf(&s->settings, "DEEPEEL_DSY_STRIDE", "%ld", a->sample_every); sv_set(&s->settings, "DEEPEEL_DSY_DIGEST", "0");
        if (a->timing_trace) { char *t = du_with_suffix(stream, ".timing.tsv"); sv_set(&s->settings, "DEEPEEL_DSY_TIMING_TRACE", t); free(t); }
        sv_add(&s->caps, dos ? "instruction" : "frame");
        if (dos && !strcmp(name, "m0boy")) {
            s->binary = fingerprint(a->deepeel);
            sv_add(&s->command, a->deepeel);
            sv_add(&s->command, "dos");
            sv_add(&s->command, "capture");
            sv_add(&s->command, a->rom);
            sv_add(&s->command, stream);
            sv_addf(&s->command, "%ld", a->from_frame);
            sv_addf(&s->command, "%ld", a->frames);
        } else if (!strcmp(name, "m0boy")) {
            s->binary = fingerprint(a->deepeel);
            { const char *L_[] = { a->deepeel, "snes", "explore", a->rom, "--dsy-boot" }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
            sv_addf(&s->command, "%ld", a->frames); sv_add(&s->command, stream); sv_add(&s->command, "--max-total"); sv_add(&s->command, "0");
            sv_set(&s->settings, "DEEPEEL_DSY_SNES_BOUNDARY", "snes9x-compatibility");
            if (!streq(a->compat, "native")) sv_set(&s->settings, "DEEPEEL_TAS_SNES_COMPAT", "snes9x");
            if (a->images.n) {
                char l[4096]; join_longs(&a->images, l, sizeof l); char *dd = du_join(a->out, "m0boy-images");
                sv_add(&s->command, "--save-frames"); sv_add(&s->command, l); sv_add(&s->command, "--save-dir"); sv_add(&s->command, dd); free(dd);
            }
        } else {
            const char *bin = a->reference.v[0]; s->binary = fingerprint(bin);
            { const char *L_[] = { bin, a->rom, "--boot", stream }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&s->command, L_[q_]); }
            sv_addf(&s->command, "%ld", a->from_frame); sv_addf(&s->command, "%ld", a->frames);
            if (a->images.n) {
                char l[4096]; join_longs(&a->images, l, sizeof l); sv_set(&s->settings, "DEEPEEL_DSY_IMAGE_FRAMES", l);
                sv_addf(&s->command, "--frames-dir=%s/source-images", a->out);
            }
        }
        free(stream);
    }
    JVal md = dpj_new(J_OBJ); dpj_set(&md, "emulator", dpj_s(emulator)); dpj_set(&md, "frames", dpj_n((double)a->frames));
    JVal inputs = dpj_new(J_OBJ); dpj_set(&inputs, "rom", fingerprint(a->rom));
    if (!du_mkdir_p(a->out)) FAIL("cannot create %s", a->out);
    for (int i = 0; i < nd; i++) {
        char *w = du_join(a->out, dr[i].workdir); mkdir(w, 0777); free(w);
        if (a->images.n) { char *w2 = du_fmt("%s/%s-images", a->out, dr[i].name); mkdir(w2, 0777); free(w2); }
    }
    if (!save_manifest(a, "boot", md, &inputs, NULL, (int)a->sample_every, &tr, 1, dr, nd)) return 0;
    if (!run_all(dr, nd, a->out)) return 0;
    return inspect_session(a->deepeel, a->out, status);
}

// ------------------------------------------------------------------------------------------------ replay
static int replay(Args *a, int *status) {
    Strv films = {0}, refs = {0}; const char *no_ref = NULL; (void)no_ref;
    if (a->source_movie.n) {
        if (a->reference.n != 1 + a->source_movie.n) FAIL("--source-movie tracks need one more --reference than films: the first --reference pairs with --movie, each further one with a --source-movie");
        if (a->core.n && !(a->core.n == 2 && streq(a->core.v[0], "m0boy") && streq(a->core.v[1], "source"))) FAIL("multi-reference sessions compare one m0boy stream per track");
        sv_add(&films, a->movie); for (int i = 0; i < a->source_movie.n; i++) sv_add(&films, a->source_movie.v[i]);
        for (int i = 0; i < a->reference.n; i++) sv_add(&refs, a->reference.v[i]);
    } else {
        sv_add(&films, a->movie);
        if (a->reference.n > 1) FAIL("one --reference without --source-movie: repeat --reference only together with --source-movie tracks");
        if (a->source_driver && a->reference.n) FAIL("choose either --source-driver or --reference");
        if (a->reference.n) sv_add(&refs, a->reference.v[0]);
    }
    int nf = films.n;
    char **ids = calloc((size_t)nf, sizeof *ids);
    for (int i = 0; i < nf; i++) ids[i] = movie_id_of(films.v[i]);
    if (a->movie_id && ids[0] && strcmp(a->movie_id, ids[0])) FAIL("--movie-id contradicts the TAS database directory");
    Meta *metas = calloc((size_t)nf, sizeof *metas);
    for (int i = 0; i < nf; i++) {
        long fr = timeline_frames(a->platform, films.v[i]); if (fr < 0) return 0;
        if (!require_movie(a->deepeel, a->rom, fr, i == 0 && a->movie_id ? a->movie_id : ids[i], &metas[i])) return 0;
    }
    if (a->frames < 0) { a->frames = metas[0].frames; for (int i = 1; i < nf; i++) if (metas[i].frames < a->frames) a->frames = metas[i].frames; }   // default: the whole film
    if (a->compat && !caps(a->platform)->compat) FAIL("%s requires an SNES movie", a->compat);
    for (int i = 0; i < nf; i++) {
        if (streq(a->compat, "bsnes-v087-randomized") && strcasecmp(metas[i].emulator, "bizhawk 2.5.2")) FAIL("bsnes-v087-randomized requires a BizHawk 2.5.2 movie");
        if (!(1 <= a->from_frame && a->from_frame <= a->frames && a->frames <= metas[i].frames)) FAIL("capture window must be within the film timeline");
    }
    { char *sd = a->state_dir ? du_resolve(a->state_dir) : du_fmt("%s/states", a->out); char *r = du_resolve(sd); free(sd); a->state_dir = r; }
    if (a->resume_from) {
        if (!caps(a->platform)->resume) FAIL("--resume-from is not wired for the %s reference", a->platform);
        char *missing = du_fmt("%s/m0boy/f%ld.state", a->state_dir, a->resume_from);
        if (!du_is_file(missing)) FAIL("--resume-from %ld: %s is missing (save it with --state-every or an earlier --auto-trace)", a->resume_from, missing);
        free(missing);
        if (a->resume_from + 1 > a->from_frame) a->from_frame = a->resume_from + 1;
    }
    for (int i = 0; i < a->checkpoint.n; i++) if (!(a->from_frame <= a->checkpoint.v[i] && a->checkpoint.v[i] <= a->frames)) FAIL("checkpoints must lie within the capture window");
    lg_sort_unique(&a->checkpoint);

    Driver *dr = calloc((size_t)(nf * 2 + 2), sizeof *dr); int nd = 0;
    Track *tracks = calloc((size_t)nf, sizeof *tracks);
    int multi = nf > 1 || a->source_driver != NULL;
    for (int idx = 0; idx < nf; idx++) {
        const char *movie = films.v[idx]; const Meta *meta = &metas[idx];
        const char *emulator = meta->emulator; const RefBin *rb = refbin(emulator); const char *slug = rb ? rb->driver : "source";
        const char *reference = idx < refs.n ? refs.v[idx] : NULL;
        const char *pair[2]; int np = 0;
        if (multi) { pair[0] = "m0boy"; pair[1] = "source"; np = 2; }
        else if (a->core.n) { for (int i = 0; i < a->core.n && np < 2; i++) pair[np++] = a->core.v[i]; }
        else { pair[0] = "m0boy"; pair[1] = "source"; np = 2; }
        char prefix[16] = ""; if (multi) snprintf(prefix, sizeof prefix, "t%d-", idx);
        Track *t = &tracks[idx]; t->index = idx; t->movie = fingerprint(movie); t->has_movie = 1; t->emulator = strdup(emulator); t->frames = meta->frames;
        t->m0boy = du_fmt("%sm0boy.dsy", prefix); t->source = du_fmt("%ssource.dsy", prefix);
        int first_of_track = nd;
        for (int k = 0; k < np; k++) {
            const char *name = pair[k]; int is_m = !strcmp(name, "m0boy");
            Driver *d = &dr[nd++]; memset(d, 0, sizeof *d);
            d->name = strdup(name); d->stream = strdup(is_m ? t->m0boy : t->source);
            char *stream = du_join(a->out, d->stream);
            int ok = is_m ? m0boy(a, stream, emulator, movie, &d->s)
                          : a->source_driver ? external_source(a, stream, emulator, movie, reference, &d->s)
                                             : bundled_source(a, stream, emulator, movie, reference, &d->s);
            free(stream);
            if (!ok) return 0;
            char *stem = du_with_suffix(d->stream, ""); d->log = du_fmt("%s.log", stem); d->workdir = stem;
            if (!is_m && a->source_driver) { d->adapter = fingerprint(a->source_driver); d->has_adapter = 1; }
            if (!is_m && d->s.has_domains && !a->domain.n) { /* default domains of the bundled driver */ }
        }
        const char *boundary = "";
        for (int i = first_of_track; i < nd; i++) if (!strcmp(dr[i].name, "m0boy")) { const char *b = du_env_get(&dr[i].s.settings, "DEEPEEL_DSY_SNES_BOUNDARY"); if (b) { boundary = b; break; } }
        int scanline = !strcmp(boundary, "snes9x-compatibility") ? 224 : !strcmp(boundary, "lsnes-v085-compatibility") ? 241 : 0;
        if (*boundary && strspn(boundary, "0123456789") == strlen(boundary)) scanline = atoi(boundary);
        if (streq(a->compat, "bsnes-v087-randomized")) scanline = 225;
        else if (!scanline && !strcmp(slug, "snes9x")) scanline = 224;
        if (a->ng_events && !strcmp(a->platform, "neogeo"))
            for (int i = first_of_track; i < nd; ++i)
                if (strcmp(dr[i].name, "m0boy")) sv_set(&dr[i].s.settings, "DP_NG_MMIO", "1");
        t->anchor = scanline ? du_fmt("snes-scanline-%d", scanline) : strdup("movie-frame-end");
        if (a->domain.n) for (int i = 0; i < a->domain.n; i++) sv_add(&t->domains, a->domain.v[i]);
        else if (streq(a->platform, "neogeo")) {
            sv_add(&t->domains, "wram"); sv_add(&t->domains, "sram");
            sv_add(&t->domains, "palette_live"); sv_add(&t->domains, "image");
        }
        else if (!caps(a->platform)->own_domains) sv_add(&t->domains, "wram");   // the block every producer shares
        else for (const char *const *d = default_domains(slug); *d; d++) sv_add(&t->domains, *d);
    }
    JVal inputs = dpj_new(J_OBJ); dpj_set(&inputs, "rom", fingerprint(a->rom));
    for (int i = 0; i < nf; i++) {
        char *k = du_fmt("movie-%s", ids[i] ? ids[i] : (const char *)(du_basename(films.v[i]))); // stem below
        if (!ids[i]) { char *st = du_with_suffix(du_basename(films.v[i]), ""); free(k); k = du_fmt("movie-%s", st); free(st); }
        dpj_set(&inputs, k, fingerprint(films.v[i])); free(k);
    }
    if (a->bios) dpj_set(&inputs, "bios", fingerprint(a->bios));
    if (a->ng_boot_profile) dpj_set(&inputs, "boot_profile", fingerprint(a->ng_boot_profile));
    if (!du_mkdir_p(a->out)) FAIL("cannot create %s", a->out);
    for (int i = 0; i < nd; i++) { char *w = du_join(a->out, dr[i].workdir); if (mkdir(w, 0777)) { snprintf(du_err, sizeof du_err, "cannot create %s", w); return 0; } free(w); }
    JVal md = meta_json(&metas[0]);
    if (a->watch) {
        char *feed = du_join(a->out, "reference.feed");
        void *mapping = dp_watch_feed_open(feed);
        if (!mapping) FAIL("cannot create watch feed %s", feed);
        munmap(mapping, sizeof(DpMdRefFeed));
        a->wo.tag = a->movie_id ? a->movie_id : du_basename(a->movie);
        for (int i = 0; i < nd; i++) {
            sv_set(&dr[i].s.settings, "DP_NG_WATCH_FEED", feed);
            if (strcmp(dr[i].name, "m0boy")) continue;
            if (dp_watch_candidate_args(&dr[i].s.command, &a->wo) < 0) return 0;
            sv_set(&dr[i].s.settings, "DEEPEEL_REF_FEED", feed);
            sv_set(&dr[i].s.settings, "DEEPEEL_REF_NAME", metas[0].emulator);
            sv_set(&dr[i].s.settings, "DEEPEEL_REF_WAIT_S", "90");
            sv_set(&dr[i].s.settings, "DP_WATCH_SMOOTH", "0");
            sv_setf(&dr[i].s.settings, "DP_WATCH_FPS", "%g", a->wo.fps < 0 ? 59.19 : a->wo.fps);
        }
        free(feed);
    }
    if (!save_manifest(a, "movie", md, &inputs, &a->checkpoint, (int)a->sample_every, tracks, nf, dr, nd)) return 0;
    int ran = run_all(dr, nd, a->out);
    if (a->watch) for (int i = 0; i < nd; i++) if (!strcmp(dr[i].name, "m0boy")) { char *lp = du_fmt("%s/%s", a->out, dr[i].log); a->watch_divergences = dp_watch_verdict(lp, stdout); free(lp); }
    if (!ran) return 0;
    if (a->coverage) {
        for (int i = 0; i < nd; i++) {
            if (strcmp(dr[i].name, "m0boy")) continue;
            char *base = du_with_suffix(dr[i].stream, ".coverage"); char *cov = du_fmt("%s/%s/coverage.bin", a->out, base);
            if (du_size(cov) <= 8) FAIL("%s: no coverage produced", dr[i].stream);
            dr[i].coverage = du_fmt("%s/coverage.bin", base); free(cov); free(base);
        }
        if (!save_manifest(a, "movie", meta_json(&metas[0]), &inputs, &a->checkpoint, (int)a->sample_every, tracks, nf, dr, nd)) return 0;
    }
    if (a->checkpoint.n) {
        for (int i = 0; i < nd; i++) {
            char *sdir = du_with_suffix(dr[i].stream, ".states"); JVal arr = dpj_new(J_ARR);
            for (int k = 0; k < a->checkpoint.n; k++) {
                char *f = du_fmt("%s/%s/f%ld.state", a->out, sdir, a->checkpoint.v[k]);
                JVal o = dpj_new(J_OBJ); dpj_set(&o, "frame", dpj_n((double)a->checkpoint.v[k])); dpj_set(&o, "input_cursor", dpj_n((double)a->checkpoint.v[k]));
                JVal fp = fingerprint(f); for (size_t q = 0; q < fp.n; q++) { JVal *kid = &fp.kids[q]; dpj_set(&o, fp.keys[q], *kid); }
                dpj_push(&arr, o); free(f);
            }
            free(sdir); dr[i].ck = arr; dr[i].has_ck = 1;
        }
        if (!save_manifest(a, "movie", meta_json(&metas[0]), &inputs, &a->checkpoint, (int)a->sample_every, tracks, nf, dr, nd)) return 0;
    }
    return inspect_session(a->deepeel, a->out, status);
}

// ------------------------------------------------------------------------------------------------ auto-trace
static void auto_trace(const Args *a) {
    char *rp = du_fmt("%s/report.json", a->out); size_t n; uint8_t *txt = du_read_file(rp, &n); free(rp);
    JVal *rep = txt ? dpj_parse((char *)txt) : NULL; free(txt);
    const JVal *div = NULL;
    for (size_t i = 0; rep && i < rep->n; i++) if (streq(dpj_str(dpj_get(&rep->kids[i], "status"), ""), "diverged")) { div = &rep->kids[i]; break; }
    if (!div) { printf("auto-trace: no divergence to trace\n"); return; }
    long frame = (long)dpj_num(dpj_get(div, "frame_a"), 0);
    int snes = streq(a->platform, "snes");
    if (snes && (!a->reference.n || !is_native(a->reference.v[0]))) {   // bus-level traces need the native bsnes harness (tools/bsnes_native)
        printf("auto-trace: skipped, the reference is not the native bsnes harness (no bus-level trace available); the first divergence is frame %ld\n", frame);
        return;
    }
    Args s = *a;
    s.from_frame = a->from_frame > frame - 1 ? a->from_frame : frame - 1; s.frames = frame;
    s.out = du_fmt("%s/trace-f%ld", a->out, frame);
    s.timing_trace = 1; s.timing_watch = (Longs){0}; lg_add(&s.timing_watch, -1); s.timing_watch_only = 0;
    s.checkpoint = (Longs){0}; s.auto_trace = 0;
    s.save_states = (Longs){0}; if (snes) { lg_add(&s.save_states, frame - 1); lg_add(&s.save_states, frame); }
    s.state_every = 0; s.no_auto_trace = 1;
    long best = 0; char *md = du_fmt("%s/m0boy", a->state_dir); DIR *d = opendir(md);
    for (struct dirent *e; d && (e = readdir(d));) {
        long f; char tail[16];
        if (sscanf(e->d_name, "f%ld.%15s", &f, tail) == 2 && !strcmp(tail, "state") && f <= s.from_frame - 1 && f > best) best = f;
    }
    if (d) closedir(d);
    free(md); s.resume_from = best;
    if (best) printf("auto-trace: resuming both cores from the stored state of frame %ld\n", best);
    if (du_is_dir(s.out)) du_rm_rf(s.out);
    printf("auto-trace: frames %ld-%ld -> %s\n", s.from_frame, frame, s.out); fflush(stdout);
    int st = 0;
    if (!replay(&s, &st)) { fprintf(stderr, "desync run: auto-trace skipped (%s); the comparison report above stands\n", du_err); return; }
    char *ref = du_fmt("%s/source.timing.tsv", s.out), *cand = du_fmt("%s/m0boy.timing.tsv", s.out);
    static const struct { const char *title, *unit; } passes[] = { { "bus writes", "write" }, { "bus reads", "read" }, { "CPU instructions", "cpu" } };
    for (int i = 0; i < 3; i++) {
        if (!snes && i == 1) continue;   // the other platforms trace bus writes and instructions (no bus reads)
        printf("\n== first divergence, %s ==\n", passes[i].title); fflush(stdout);
        Proc p = {0}; sv_add(&p.argv, a->deepeel); sv_add(&p.argv, "desync"); sv_add(&p.argv, "first"); sv_add(&p.argv, ref); sv_add(&p.argv, cand);
        { const char *L_[] = { "--common-only", "--time-tolerance" }; for (size_t q_ = 0; q_ < sizeof L_ / sizeof *L_; q_++) sv_add(&p.argv, L_[q_]); sv_addf(&p.argv, "%ld", a->trace_tolerance); sv_add(&p.argv, "--first-frame"); }
        sv_addf(&p.argv, "%ld", s.from_frame);
        if (i == 2) { sv_add(&p.argv, "--drift"); sv_addf(&p.argv, "%ld", a->trace_drift); sv_add(&p.argv, "--drift-min"); sv_addf(&p.argv, "%ld", a->trace_drift_min); }
        sv_add(&p.argv, "--unit"); sv_add(&p.argv, passes[i].unit);
        du_run(&p, NULL); sv_free(&p.argv);
    }
    printf("\n== explanation ==\n"); fflush(stdout);
    Proc p = {0}; sv_add(&p.argv, a->deepeel); sv_add(&p.argv, "desync"); sv_add(&p.argv, "explain"); sv_add(&p.argv, a->out);
    sv_add(&p.argv, "--state-dir"); sv_add(&p.argv, a->state_dir); du_run(&p, NULL);
}

// ------------------------------------------------------------------------------------------------ CLI
// Platform of a ROM from its extension (and the CGB flag of a Game Boy header); NULL when it cannot be told.
static const char *infer_platform(const char *rom) {
    const char *e = strrchr(rom, '.'); if (!e) return NULL;
    const DpPlatInfo *p = dp_platform_by_ext(rom);
    if (p) return p->id;
    if (!strcasecmp(e, ".gbc")) return "gbc";
    if (!strcasecmp(e, ".gb")) { FILE *f = fopen(rom, "rb"); int c = 0; if (f) { if (!fseek(f, 0x143, SEEK_SET)) c = fgetc(f); fclose(f); } return c == 0x80 || c == 0xC0 ? "gbc" : "gb"; }
    return NULL;
}
static int usage_error(const char *msg) { fprintf(stderr, "desync run: %s\n", msg); return 2; }

int dp_desync_inspect_session(const char *deepeel, const char *dir) {
    int st = 0;
    char *d = du_resolve(dir);
    if (!inspect_session(deepeel, d, &st)) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
    return st;
}

// ------------------------------------------------------------------------------------------------ watch
// `desync run --watch`: m0boy's window next to the reference's screen, live.  SNES: the movie's emulator (TASVideos) picks the
// producer (lsnes under wine+Xvfb, or the Snes9x harness) and its screenshots are published on the shared feed; the other
// platforms use a BizHawk core driven by the movie's input masks.
static int run_watch(Args *a) {
    if (a->live_pad) {   // a played watch: the candidate appends its pad to a shared SAT1 masks file, the reference producer tails it
        if (!a->movie && streq(a->platform, "saturn")) {
            const char *td = getenv("TMPDIR"); if (!td) td = "output/watch";
            char *tmp = du_resolve(td); du_mkdir_p(tmp);
            char *mk = du_fmt("%s/watch_saturn.live.masks", tmp);
            FILE *f = fopen(mk, "wb");
            if (!f) return usage_error("--live-pad: cannot create the live masks file");
            const unsigned char hdr[12] = { 'S', 'A', 'T', '1', 1, 0, 0, 0, 0, 0, 0, 0 };   // 3D pad, English, no RTC override
            fwrite(hdr, 1, sizeof hdr, f); fclose(f);
            setenv("DEEPEEL_SAT_MASKS", mk, 1); setenv("DEEPEEL_SAT_LIVE_MASKS", mk, 1); setenv("SATREF_LIVE", "1", 1);
            if (a->frames <= 0) a->frames = 216000;   // one hour; close the window to stop
        } else return usage_error("--live-pad is for a Saturn watch without --movie");
    }
    const int attract = !a->movie && streq(a->platform, "saturn") && a->frames > 0 && getenv("DEEPEEL_SAT_MASKS");   // movie-less Saturn attract watch
    if (!a->movie && !attract) return usage_error("--watch needs --movie (Saturn without a movie: --frames N and DEEPEEL_SAT_MASKS=the masks file)");
    char *id = a->movie ? movie_id_of(a->movie) : NULL; WatchOpts w = a->wo; w.tag = a->movie_id ? a->movie_id : id ? id : a->movie ? du_basename(a->movie) : "attract";
    if (!streq(a->platform, "snes")) {
        if (a->movie && (du_has_suffix(a->movie, ".vbm") || du_has_suffix(a->movie, ".vmv"))) {
            if (a->movie_id && id && strcmp(a->movie_id, id))
                return usage_error("--movie-id contradicts the TAS database directory");
            long frames = timeline_frames(a->platform, a->movie);
            Meta meta;
            if (frames < 0 || !require_movie(a->deepeel, a->rom, frames, a->movie_id ? a->movie_id : id, &meta))
                return usage_error(du_err);
            if (a->frames <= 0 || a->frames > meta.frames) a->frames = meta.frames;
        }
        const PlatCmd *pc = platform(a->platform); Strv prefix = {0};
        sv_add(&prefix, a->deepeel);
        for (int i = 0; i < 3 && pc->cli[i]; i++) sv_add(&prefix, a->live_pad && i == 1 ? "play" : pc->cli[i]);   // --live-pad: the candidate's played mode
        sv_add(&prefix, a->rom);
        if (a->bios && (streq(a->platform, "saturn") || streq(a->platform, "neogeo") || streq(a->platform, "gba"))) { sv_add(&prefix, "--bios"); sv_add(&prefix, a->bios); }
        WatchBizhawk b = { a->platform, a->rom, a->movie, &prefix, a->frames > 0 ? a->frames : 0, a->third, a->reference_only, a->reference.n && du_has_suffix(a->reference.v[0], ".so") ? a->reference.v[0] : NULL, a->reference_cmd, a->bios };
        int rc = dp_watch_bizhawk(&b, &w);
        if (rc < 0) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
        return rc;
    }
    if (a->movie_id && id && strcmp(a->movie_id, id)) { fprintf(stderr, "desync run: --movie-id contradicts the TAS database directory\n"); return 2; }
    long fr = timeline_frames(a->platform, a->movie); Meta meta;
    if (fr < 0 || !require_movie(a->deepeel, a->rom, fr, a->movie_id ? a->movie_id : id, &meta)) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
    const RefBin *rb = refbin(meta.emulator);
    if (!rb || (strcmp(rb->driver, "lsnes") && strcmp(rb->driver, "snes9x"))) { fprintf(stderr, "desync run: the SNES watch needs an lsnes rr2-beta23 or Snes9x 1.43 v9 movie (this one: %s)\n", meta.emulator); return 2; }
    const char *reference = a->reference.n ? a->reference.v[0] : NULL, *name; JVal binary;
    if (reference && !strcmp(rb->driver, "lsnes") && is_native(reference)) { fprintf(stderr, "desync run: the lsnes watch drives the Windows lsnes under wine (the native harness has no screen); pass that executable as --reference\n"); return 2; }
    long total = a->frames > 0 && a->frames < meta.frames ? a->frames : meta.frames;
    a->frames = total; a->from_frame = 1; a->state_every = 0; a->flight_mb = -1;
    if (!validate_snes_reference(a, meta.emulator, reference, a->movie, &name, &binary)) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
    Src src;
    if (!m0boy(a, NULL, meta.emulator, a->movie, &src)) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
    if (dp_watch_candidate_args(&src.command, &w) < 0) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
    const char *fps_env = getenv("DP_WATCH_FPS");
    sv_setf(&src.settings, "DP_WATCH_FPS", "%g", w.fps >= 0 ? w.fps : fps_env ? atof(fps_env) : 60.0);
    sv_set(&src.settings, "DP_WATCH_SMOOTH", "0"); sv_set(&src.settings, "DEEPEEL_REF_NAME", meta.emulator); sv_set(&src.settings, "DEEPEEL_REF_WAIT_S", "20");
    const char *base = getenv("TMPDIR"); if (!base) base = "output/watch";
    char *tb = du_resolve(base); du_mkdir_p(tb);
    char *dir = du_fmt("%s/deepeel-snes-watch-%d", tb, (int)getpid()); free(tb);
    if (!du_mkdir_p(dir)) { fprintf(stderr, "desync run: cannot create %s\n", dir); return 2; }
    char *feedp = du_fmt("%s/reference.feed", dir); sv_set(&src.settings, "DEEPEEL_REF_FEED", feedp);
    void *feed = dp_watch_feed_open(feedp);
    if (!feed) { fprintf(stderr, "desync run: cannot create %s\n", feedp); return 2; }
    Proc rp = {0}; rp.cwd = dir; sv_add(&rp.env, "WINEDEBUG=-all"); rp.drop = "WAYLAND_DISPLAY";
    char *rlog = du_fmt("%s/reference.log", dir); rp.log = rlog;
    if (!strcmp(rb->driver, "snes9x")) {   // native harness: replays the SMV itself, paced to the viewer
        char *cap = du_fmt("%s/capture.dsy", dir), *fd = du_fmt("--frames-dir=%s", dir);
        { const char *L_[] = { reference, a->rom, a->movie, cap, "1", "1", fd, "--pace" }; for (size_t q = 0; q < sizeof L_ / sizeof *L_; q++) sv_add(&rp.argv, L_[q]); }
        free(cap); free(fd);
    } else {
        char *lua = du_fmt("%s/watch.lua", dir), *src_lua = du_fmt("local last_frame = %ld\n%s", total, DP_LSNES_WATCH_LUA);
        if (!du_write_file(lua, src_lua, strlen(src_lua))) { fprintf(stderr, "desync run: %s\n", du_err); return 2; }
        char *wl = du_wine_path(lua), *wr = du_wine_path(a->rom), *wm = du_wine_path(a->movie);
        if (du_which("xvfb-run")) { sv_add(&rp.argv, "xvfb-run"); sv_add(&rp.argv, "-a"); }
        sv_add(&rp.argv, "wine"); sv_add(&rp.argv, reference); sv_addf(&rp.argv, "--lua=%s", wl); sv_add(&rp.argv, "--unpause"); sv_addf(&rp.argv, "--rom-a=%s", wr); sv_add(&rp.argv, wm);
        free(lua); free(src_lua); free(wl); free(wr); free(wm);
    }
    pid_t ref = du_spawn(&rp, NULL);
    Proc cp = {0}; cp.argv = src.command; cp.env = src.settings; cp.strip_dp = 0;
    pid_t cand = ref < 0 ? -1 : du_spawn(&cp, NULL);
    int rc = -1;
    if (cand > 0) rc = dp_watch_pump_png(ref, cand, dir, feed, total);
    if (rc < 0) fprintf(stderr, "desync run: %s\n", du_err);
    dp_watch_reap(ref, rc < 0 ? cand : -1);
    du_rm_rf(dir);
    return rc < 0 ? 2 : rc;
}

int dp_desync_run(int argc, char **argv) {
    Args a; memset(&a, 0, sizeof a);
    a.deepeel = du_self_exe(); a.platform = NULL; a.frames = -1; a.from_frame = 1; a.sample_every = 1; a.screen_every = -1; a.flight_mb = -1; a.state_every = -1; a.trace_tolerance = 8; a.trace_drift = 12; a.trace_drift_min = 4;
    a.wo.fps = -1; a.wo.flight_mb = -1; a.wo.flight_disk_every = -1; a.wo.diverge_pct = -1;
    for (int i = 0; i < argc; i++) {
        const char *o = argv[i];
        #define VAL (i + 1 < argc ? argv[++i] : (fprintf(stderr, "desync run: %s needs a value\n", o), exit(2), (char *)0))
        if (!strcmp(o, "--platform")) { a.platform = VAL; if (!platform(a.platform)) return usage_error("unknown --platform"); }
        else if (!strcmp(o, "--boot")) a.boot = 1;
        else if (!strcmp(o, "--image")) lg_add(&a.images, atol(VAL));
        else if (!strcmp(o, "--movie-id")) a.movie_id = VAL;
        else if (!strcmp(o, "--rom")) a.rom = du_resolve(VAL);
        else if (!strcmp(o, "--movie")) a.movie = du_resolve(VAL);
        else if (!strcmp(o, "--boot-profile")) a.ng_boot_profile = du_resolve(VAL);
        else if (!strcmp(o, "--bios")) a.bios = du_resolve(VAL);
        else if (!strcmp(o, "--out")) a.out = du_resolve(VAL);
        else if (!strcmp(o, "--source-driver")) a.source_driver = du_resolve(VAL);
        else if (!strcmp(o, "--reference")) { char *r = du_resolve(VAL); sv_add(&a.reference, r); free(r); }
        else if (!strcmp(o, "--reference-producer")) a.reference_cmd = strdup(VAL);
        else if (!strcmp(o, "--source-movie")) { char *r = du_resolve(VAL); sv_add(&a.source_movie, r); free(r); }
        else if (!strcmp(o, "--frames")) a.frames = atol(VAL);
        else if (!strcmp(o, "--from-frame")) a.from_frame = atol(VAL);
        else if (!strcmp(o, "--domain")) sv_add(&a.domain, VAL);
        else if (!strcmp(o, "--capture")) a.capture = VAL;
        else if (!strcmp(o, "--ignore")) { if (!add_ignore(VAL)) return usage_error("--ignore expects DOMAIN:LO-HI"); }
        else if (!strcmp(o, "--batch")) a.batch = 1;
        else if (!strcmp(o, "--coverage")) a.coverage = 1;
        else if (!strcmp(o, "--state-every")) a.state_every = atol(VAL);
        else if (!strcmp(o, "--resume-from")) a.resume_from = atol(VAL);
        else if (!strcmp(o, "--state-dir")) a.state_dir = VAL;
        else if (!strcmp(o, "--sample-every")) a.sample_every = atol(VAL);
        else if (!strcmp(o, "--screen-every")) a.screen_every = atol(VAL);
        else if (!strcmp(o, "--screen-pct")) setenv("DEEPEEL_SCREEN_PCT", VAL, 1);
        else if (!strcmp(o, "--screen-tol")) setenv("DEEPEEL_SCREEN_TOL", VAL, 1);
        else if (!strcmp(o, "--timing-trace")) a.timing_trace = 1;
        else if (!strcmp(o, "--timing-watch")) { const char *v = VAL; lg_add(&a.timing_watch, !strcmp(v, "all") ? -1 : strtol(v, NULL, 0)); }
        else if (!strcmp(o, "--auto-trace")) a.auto_trace = 1;
        else if (!strcmp(o, "--no-auto-trace")) a.no_auto_trace = 1;
        else if (!strcmp(o, "--trace-tolerance") && i + 1 < argc) a.trace_tolerance = atol(argv[++i]);
        else if (!strcmp(o, "--trace-drift") && i + 1 < argc) a.trace_drift = atol(argv[++i]);
        else if (!strcmp(o, "--trace-drift-min") && i + 1 < argc) a.trace_drift_min = atol(argv[++i]);
        else if (!strcmp(o, "--flight-mb")) { a.flight_mb = atol(VAL); a.wo.flight_mb = a.flight_mb; }
        else if (!strcmp(o, "--watch")) a.watch = 1;
        else if (!strcmp(o, "--reference-only")) { a.watch = 1; a.reference_only = 1; }
        else if (!strcmp(o, "--live-pad")) { a.watch = 1; a.live_pad = 1; }   // Saturn: you play on the candidate window, the reference gets the same pad
        else if (!strcmp(o, "--dsy-events")) a.ng_events = 1;
        else if (!strcmp(o, "--third")) a.third = 1;
        else if (!strcmp(o, "--fps")) a.wo.fps = atof(VAL);
        else if (!strcmp(o, "--mapwin")) a.wo.mapwin = 1;
        else if (!strcmp(o, "--flight-dir")) a.wo.flight_dir = VAL;
        else if (!strcmp(o, "--flight-disk-every")) a.wo.flight_disk_every = atol(VAL);
        else if (!strcmp(o, "--diverge-pct")) a.wo.diverge_pct = atof(VAL);
        else if (!strcmp(o, "--dump-on-event")) setenv("DEEPEEL_EVLOG_DUMP", VAL, 1);
        else if (!strcmp(o, "--dump-on-input")) setenv("DEEPEEL_DUMP_ON_INPUT", VAL, 1);
        else if (!strcmp(o, "--stop-on-diverge")) a.wo.stop_on_diverge = 1;
        else if (!strcmp(o, "--timing-watch-only")) a.timing_watch_only = 1;
        else if (!strcmp(o, "--apu-trace")) a.apu_trace = 1;
        else if (!strcmp(o, "--allow-unpinned-reference")) a.allow_unpinned = 1;
        else if (!strcmp(o, "--compat")) {
            a.compat = VAL;
            if (strcmp(a.compat, "lsnes-v085-wram") && strcmp(a.compat, "lsnes-v085") && strcmp(a.compat, "bsnes-v087-randomized") && strcmp(a.compat, "snes9x") && strcmp(a.compat, "native")) return usage_error("invalid --compat");
        }
        else if (!strcmp(o, "--checkpoint")) lg_add(&a.checkpoint, atol(VAL));
        else if (!strcmp(o, "--core")) { const char *v = VAL; if (strcmp(v, "m0boy") && strcmp(v, "source")) return usage_error("--core m0boy|source"); sv_add(&a.core, v); }
        else if (!strcmp(o, "--deepeel")) { free(a.deepeel); a.deepeel = du_resolve(VAL); }
        else return usage_error("unknown option (see docs/DESYNC.fr.md)");
    }
    if (!a.rom) return usage_error("--rom is required");
    if (!a.platform) { a.platform = infer_platform(a.rom); if (!a.platform) return usage_error("cannot infer the platform from the ROM: pass --platform"); }
    if (!a.out) { char *st = du_with_suffix(du_basename(a.movie ? a.movie : a.rom), ""); a.out = du_fmt("output/desync-%s", st); a.out = du_resolve(a.out); free(st); }
    if (a.ng_boot_profile && (!streq(a.platform, "neogeo") || !a.movie || a.resume_from))
        return usage_error("--boot-profile requires a Neo Geo movie capture");
    if (a.watch && !streq(a.platform, "neogeo")) return run_watch(&a);
    if (a.watch && (!a.movie || !a.source_driver || a.core.n || a.third))
        return usage_error("Neo Geo --watch requires --movie and the BizHawk --source-driver with both captures");
    if (a.ng_events && !streq(a.platform, "neogeo")) return usage_error("--dsy-events requires Neo Geo");
    if (a.boot && a.frames < 0) return usage_error("--boot requires --frames");
    if (a.boot) {
        if (!caps(a.platform)->boot || a.movie || a.movie_id || a.source_movie.n || a.source_driver || a.bios || a.checkpoint.n || a.apu_trace) return usage_error("--boot requires SNES or DOS with neutral input");
        int want_source = !a.core.n; for (int i = 0; i < a.core.n; i++) want_source |= !strcmp(a.core.v[i], "source");
        int dos = streq(a.platform, "dos");
        if (a.reference.n != want_source)
            return usage_error(dos ? "--boot needs a DOS DSY4 driver as --reference when capturing the source"
                                   : "--boot needs one instrumented Snes9x --reference when capturing the source");
        if (dos && (a.compat || a.images.n)) return usage_error("DOS boot capture supports CPU instruction checkpoints");
        if (a.compat && strcmp(a.compat, "snes9x") && strcmp(a.compat, "native")) return usage_error("--boot supports --compat snes9x (default) or native");
        if (!(1 <= a.from_frame && a.from_frame <= a.frames && a.frames <= 0xffffffffL)) return usage_error("invalid boot capture window");
        for (int i = 0; i < a.images.n; i++) if (!(a.from_frame <= a.images.v[i] && a.images.v[i] <= a.frames)) return usage_error("--image frames must lie within the capture window");
    } else {
        if (!a.movie) return usage_error("--movie or --boot is required");
        if (a.images.n || streq(a.compat, "native") || streq(a.compat, "snes9x")) return usage_error("--image and native/snes9x compatibility selection require --boot");
    }
    if (a.domain.n > 32) return usage_error("--domain accepts up to 32 names of at most 23 ASCII letters, digits or underscores");
    for (int i = 0; i < a.domain.n; i++) {
        size_t l = strlen(a.domain.v[i]); int ok = l >= 1 && l <= 23;
        for (size_t k = 0; k < l; k++) ok &= (a.domain.v[i][k] >= '0' && a.domain.v[i][k] <= '9') || (a.domain.v[i][k] >= 'a' && a.domain.v[i][k] <= 'z') || (a.domain.v[i][k] >= 'A' && a.domain.v[i][k] <= 'Z') || a.domain.v[i][k] == '_';
        if (!ok) return usage_error("--domain accepts up to 32 names of at most 23 ASCII letters, digits or underscores");
    }
    // defaults that make a failure explain itself: trace the first divergence and keep resume points for it
    int can_trace = caps(a.platform)->timing && !a.source_driver && !a.boot && !a.timing_trace;
    if (can_trace && !a.no_auto_trace) a.auto_trace = 1;
    if (a.state_every < 0) a.state_every = a.auto_trace && !a.batch ? 600 : 0;
    if (a.core.n == 2 && !strcmp(a.core.v[0], a.core.v[1])) return usage_error("--core cannot be repeated for the same core");
    if (a.sample_every < 1 || a.sample_every > 0xffffffffL) return usage_error("--sample-every must be a positive 32-bit integer");
    int has_m0 = !a.core.n; for (int i = 0; i < a.core.n; i++) has_m0 |= !strcmp(a.core.v[i], "m0boy");
    if (a.coverage && (a.batch || a.boot || !has_m0)) return usage_error("--coverage requires an instrumented m0boy movie replay");
    if (a.batch && !caps(a.platform)->batch) return usage_error("--batch currently requires SNES");
    if (a.sample_every != 1 && !(a.batch || a.boot || a.source_driver)) return usage_error("--sample-every requires --boot, --batch or a sampling source driver");
    if (a.timing_watch_only && !a.timing_watch.n) return usage_error("--timing-watch-only needs at least one --timing-watch address");
    int bad_addr = 0; for (int i = 0; i < a.timing_watch.n; i++) bad_addr |= a.timing_watch.v[i] != -1 && !(0 <= a.timing_watch.v[i] && a.timing_watch.v[i] <= 0xffffff);
    if (a.timing_watch.n && (!a.timing_trace || a.boot || bad_addr)) return usage_error("--timing-watch needs --timing-trace on a movie and 24-bit addresses");
    if (a.timing_trace && (!caps(a.platform)->timing || a.source_driver)) return usage_error("--timing-trace requires a platform with a timing trace and the bundled drivers");
    if (a.source_driver && a.reference.n) return usage_error("choose either --source-driver or --reference");
    if (a.movie_id) { size_t l = strlen(a.movie_id); int ok = l > 1 && (a.movie_id[l - 1] == 'M' || a.movie_id[l - 1] == 'S') && strspn(a.movie_id, "0123456789") == l - 1; if (!ok) return usage_error("--movie-id must be a number followed by M or S"); }
    int status = 0, ok;
    if (a.boot) ok = run_boot(&a, &status);
    else {
        ok = replay(&a, &status);
        if (ok && a.auto_trace && status && !a.timing_trace) auto_trace(&a);
    }
    if (!ok) { fprintf(stderr, "desync run: %s\n", du_err); return a.watch_divergences ? 1 : 2; }
    return status || a.watch_divergences ? 1 : 0;
}
