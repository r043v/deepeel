// core_screen.c: the kernel's game-screen side: live watch publication, TAS screenshots, DSY frame rows, frame saves.
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "desync/screencmp.h"
#include "flightrec.h"
#include "dsy4/evlog.h"
#include "tasshot.h"
#include "../core/sha1.h"
#include "../report/report.h"
#include "core_internal.h"
#include "live_buffer.h"
#include "state_id.h"
extern void dp_watch_frame(const uint32_t *argb, int w, int h, uint64_t frame, uint32_t movie_frame, uint32_t total, int done) __attribute__((weak));
extern int  dp_fb_ref_configured(void) __attribute__((weak));
extern void dp_fb_sync_gate(uint64_t frame) __attribute__((weak));
extern void dp_tasshot_capture(uint64_t, const char *, const uint32_t *, int, int) __attribute__((weak));
extern int dp_tasshot_finish(const char *, const DpTasSummary *) __attribute__((weak));
extern void dp_watch_audio(const int16_t *stereo, unsigned frames) __attribute__((weak));   // the sound of the frame about to be published (44.1 kHz stereo)
extern uint32_t dp_pce_trace_clock(void) __attribute__((weak));   // the PCE machine's CPU cycle at the traced instruction (pcemach.c)


// the generic game-screen watch: every watch_every-th frame of the replayed movie / a session goes to the framebuffer window
// watch: the movie's main replay only plays (no fork snapshot, RAM scan, spool compression or table-target walk per conditional/dispatch:
// those were the freezes and a 3-7x slower replay).  DP_WATCH_LEAN=0 restores the exploring replay.
int watch_lean(const DpCoreConfig *cfg) {
    static int lean = -1;
    if (lean < 0) { const char *e = getenv("DP_WATCH_LEAN"); lean = e && *e == '0' ? 0 : 1; }
    return lean && (cfg->watch_every || cfg->replay_only);
}

void core_watch_publish(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, uint32_t movie_frame, uint32_t total) {
    uint32_t *px = dp_pic_buf(0);
    if (!cfg->watch_every || !m->render || !dp_watch_frame || f % cfg->watch_every) return;
    int w = 0, h = 0;
    if (m->render(m, px, DP_PICTURE_MAX, &w, &h) && w > 0 && h > 0) {
        if (m->audio_read && dp_watch_audio) { int16_t au[2 * 1024]; unsigned n = m->audio_read(m, au, 1024); if (n) dp_watch_audio(au, n); }
        dp_watch_frame(px, w, h, f, movie_frame, total, 0);
    }
}

void core_tas_shot(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, const char *tag) {
    uint32_t *px = dp_pic_buf(1); int w = 0, h = 0;
    if (cfg->tas_summary && dp_tasshot_capture && m->render && m->render(m, px, DP_PICTURE_MAX, &w, &h) && w > 0 && h > 0) dp_tasshot_capture(f, tag, px, w, h);
}

// --live-frame: at most one screen write per 500 ms of wall clock; cheap when the interval has not elapsed
uint64_t g_session_progress;
void core_live_frame(const DpCoreConfig *cfg, DpMachine *m, uint64_t f) {
    static __thread double last; struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    if (now - last < (cfg->live_frame_ms ? cfg->live_frame_ms : 500u) * 1e-3) return;
    last = now;
    uint32_t *px = dp_pic_buf(2); int w = 0, h = 0;
    if (!m->render || !m->render(m, px, DP_PICTURE_MAX, &w, &h) || w < 1 || h < 1) return;
    if (cfg->live_token && (size_t)w * (size_t)h <= DP_PICTURE_MAX) {
        static DpLiveBuffer *screen;
        static int attempted;
        if (!attempted) {
            screen = live_map(cfg->live_token, 0, NULL);
            attempted = 1;
        }
        if (screen) {
            if (!live_claim(screen)) return;
            memcpy(screen->pixels, px, (size_t)w * h * sizeof *px);
            screen->w = w; screen->h = h; screen->frame = f;
            screen->progress = g_session_progress;
            screen->total = cfg->tas_frames;
            screen->ready = 1;
            screen->seq++;
            live_release(screen);
            const unsigned want = __atomic_load_n(&screen->want, __ATOMIC_ACQUIRE);
            if (want != screen->got && cfg->live_frame) {   // on a natural session path, at a frame boundary
                char state[1120], part[1130];
                snprintf(state, sizeof state, "%s.state", cfg->live_frame); snprintf(part, sizeof part, "%s.part", state);
                unlink(state);
                core_snapshot(m, part);
                if (!rename(part, state)) { state_id_rename(part, state); screen->state_frame = f; __atomic_store_n(&screen->got, want, __ATOMIC_RELEASE); }
            }
            return;
        }
    }
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", cfg->live_frame);
    FILE *o = fopen(tmp, "wb"); if (!o) return;
    uint32_t hd[2] = { (uint32_t)w, (uint32_t)h }, tot = cfg->tas_frames; uint64_t fr = f;
    int ok = fwrite(hd, 4, 2, o) == 2 && fwrite(&fr, 8, 1, o) == 1 && fwrite(&tot, 4, 1, o) == 1 && fwrite(px, 4, (size_t)w * h, o) == (size_t)w * h;
    if (fclose(o) || !ok || rename(tmp, cfg->live_frame)) unlink(tmp);
}

// <live-frame>.st: what this process is doing, for the supervisor: "phase random_done random_total queued".  Written
// when the phase changes, else twice a second at most.
void core_phase(const DpCoreConfig *cfg, const char *phase, unsigned rnd_done, size_t queued) {
    static __thread double last; static __thread const char *was;
    if (!cfg->live_frame) return;
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    if (was == phase && now - last < 0.5) return;
    was = phase; last = now;
    char path[1100], tmp[1110]; snprintf(path, sizeof path, "%s.st", cfg->live_frame); snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *o = fopen(tmp, "w"); if (!o) return;
    fprintf(o, "%s %u %u %zu\n", phase, rnd_done, cfg->random_runs, queued);
    if (fclose(o) || rename(tmp, path)) unlink(tmp);
}

// One `cpu` row per executed instruction of the unshifted movie replay: the TSV `deepeel desync first --unit cpu` reads, frame = the
// DSY boundary being reached.  The SNES machine writes its own richer trace, so it is left alone.
void pc_trace_row(Shared *sh, DpMachine *m, uint32_t pc) {
    if (sh->pc_state == 2) return;
    if (!sh->pc_state) {
        const char *tp = getenv("DEEPEEL_DSY_TIMING_TRACE"), *a = getenv("DEEPEEL_DSY_FROM"), *b = getenv("DEEPEEL_DSY_FRAMES");
        sh->pc_state = 2;
        if (!tp || !*tp || !sh->cfg->dsy_aligned || !m->name || !strcmp(m->name, "snes")) return;
        sh->pcf = fopen(tp, "w");
        if (!sh->pcf) { perror(tp); return; }
        sh->pc_first = a ? strtoull(a, NULL, 10) : 1; sh->pc_last = b ? strtoull(b, NULL, 10) : ~0ull;
        { const char *wt = getenv("DEEPEEL_DSY_TIMING_WATCH"); sh->pc_bus = wt && *wt; }
        fprintf(sh->pcf, "frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
        sh->pc_state = 1;
    }
    uint64_t f = m->frame(m) + 1;
    g_bus_frame = f; g_bus_f = sh->pc_bus && f >= sh->pc_first && f <= sh->pc_last ? sh->pcf : NULL;
    if (f >= sh->pc_first && f <= sh->pc_last) fprintf(sh->pcf, "%llu\t0\tcpu\t%u\t0\t%06x\t0\t0\t0\t0\t0\t0\t0\t0\t0\t-\n", (unsigned long long)f, m->trace_clock ? m->trace_clock(m) : m->name && !strcmp(m->name, "pce") && dp_pce_trace_clock ? dp_pce_trace_clock() : 0u, pc & 0xffffff);
    else if (f > sh->pc_last) { g_bus_f = NULL; fclose(sh->pcf); sh->pcf = NULL; sh->pc_state = 2; }
}

// The LCD-off virtual frame clock can cross two frame boundaries inside one step; no instruction runs between them, so the
// skipped boundaries carry the same state.  The DSY stream stays gapless (the comparison needs consecutive frames).
static int core_dsy_fill(Shared *sh, DpMachine *m, uint64_t frame) {
    for (uint64_t k = sh->dsy_last + 1; sh->dsy_last && k < frame; k++)
        if (!dp_dsy_capture(&sh->dsy, m, (uint32_t)k)) return 0;
    return dp_dsy_capture(&sh->dsy, m, (uint32_t)frame);
}

void core_dsy_frame(Shared *sh, DpMachine *m, uint64_t frame) {
    pthread_mutex_lock(&sh->mu);
    if (!sh->dsy_failed && frame > sh->dsy_last) {
        if (frame > UINT32_MAX ||
            (!sh->dsy.f && !dp_dsy_open_capture(&sh->dsy, sh->cfg->dsy_path, sh->cfg->dsy_aligned)) ||
            !core_dsy_fill(sh, m, frame) || fflush(sh->dsy.f)) {
            fprintf(stderr, "deepeel: failed to capture frame %llu in %s\n",
                    (unsigned long long)frame, sh->cfg->dsy_path);
            sh->dsy_failed = 1;
        } else {
            sh->dsy_last = frame;
        }
    }
    pthread_mutex_unlock(&sh->mu);
}

// --save-frames SPEC: parse "N", "A-B" or a comma list; returns whether f is selected and, through *last, the highest selected frame
static int frame_spec(const char *p, uint64_t f, uint64_t *last) {
    int hit = 0; if (last) *last = 0;
    while (p && *p) {
        char *e; uint64_t a = strtoull(p, &e, 10), b = a;
        if (e == p) break;
        if (*e == '-') { p = e + 1; b = strtoull(p, &e, 10); }
        if (f >= a && f <= b) hit = 1;
        if (last && b > *last) *last = b;
        if (*e != ',') break;
        p = e + 1;
    }
    return hit;
}

// one selected movie frame: <dir>/f<N>.state (raw machine state, DpMachine.save), .ppm (screen) and .ram (work RAM)
int core_save_frame(const DpCoreConfig *cfg, DpMachine *m, uint64_t f) {
    uint64_t last; if (!frame_spec(cfg->save_frames, f, &last)) return f >= last && last > 0;
    const char *dir = cfg->save_dir ? cfg->save_dir : ".";
    char fn[600];
    mkdir(dir, 0777);   /* an existing directory is fine */
    if (m->shot_save || m->state_write || (m->state_bytes && m->save)) {
        snprintf(fn, sizeof fn, "%s/f%llu.state", dir, (unsigned long long)f);
        core_snapshot(m, fn);
    }
    if (m->history_dump) {   // the hardware history that led to this state
        snprintf(fn, sizeof fn, "%s/f%llu.history.tsv", dir, (unsigned long long)f);
        m->history_dump(m, fn);
    }
    if (m->work_ram_len) {
        snprintf(fn, sizeof fn, "%s/f%llu.ram", dir, (unsigned long long)f);
        FILE *o = fopen(fn, "wb");
        if (o) { for (uint32_t i = 0; i < m->work_ram_len; i++) fputc(m->fetch(m, m->work_ram_base + i), o); fclose(o); }
    }
    if (m->render) {
        uint32_t *px = dp_pic_buf(3); int w = 0, h = 0;
        if (m->render(m, px, DP_PICTURE_MAX, &w, &h) && w > 0 && h > 0) {
            snprintf(fn, sizeof fn, "%s/f%llu.ppm", dir, (unsigned long long)f);
            FILE *o = fopen(fn, "wb");
            if (o) { fprintf(o, "P6\n%d %d\n255\n", w, h);
                for (int i = 0; i < w * h; i++) { uint8_t c[3] = { (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i] }; fwrite(c, 1, 3, o); }
                fclose(o); }
        }
    }
    fprintf(stderr, "deepeel: saved movie frame %llu in %s\n", (unsigned long long)f, dir);
    return f >= last;
}

// Generic processing-stall report: the core's `processing` callback flags a unit that crossed a frame
// boundary or was restarted/invalidated; report it without inspecting any platform-specific hardware.
static void proc_event_report(void *user, const DpProcEvent *ev)
{
    (void)user;
    if (!ev->stall) return;
    if (ev->phase == DP_PROC_BUSY && ev->frame != ev->start_frame + 1) return;
    static const char *const phases[] = { "?", "start", "busy", "done", "invalid", "restart" };
    const char *ph = ev->phase < sizeof phases / sizeof phases[0] ? phases[ev->phase] : "?";
    fprintf(stderr, "deepeel: processing stall [%s] phase=%s frame=%llu start=%llu cmd=%03x commands=%llu cost=%llu pixels=%llu host_us=%.1f span_us=%.1f\n",
            ev->unit ? ev->unit : "?", ph, (unsigned long long)ev->frame,
            (unsigned long long)ev->start_frame, ev->command,
            (unsigned long long)ev->commands, (unsigned long long)ev->cost,
            (unsigned long long)ev->pixels, ev->host_us, ev->span_us);
}

// the TAS main replay's flight recorder: configuration from the kernel config, then DEEPEEL_FLIGHT_* / DEEPEEL_DIVERGE_* variables
static void flight_sigusr1(int sig) { (void)sig; dp_flight_global_request_dump(); }
int core_ref_configured(void) { return dp_fb_ref_configured ? dp_fb_ref_configured() : 0; }

DpFlightRec *core_flight_create(const DpCoreConfig *cfg, DpMachine *m, int ref_cfg) {
    DpFlightRec *flight = NULL;
    const char *ef_dir  = cfg->flight_dir ? cfg->flight_dir : getenv("DEEPEEL_FLIGHT_DIR");
    const char *ef_mb   = getenv("DEEPEEL_FLIGHT_MB");
    const char *ef_ram  = getenv("DEEPEEL_FLIGHT_RAM_EVERY");
    const char *ef_disk = getenv("DEEPEEL_FLIGHT_DISK_EVERY");
    const char *ef_pct  = getenv("DEEPEEL_DIVERGE_PCT");
    const char *ef_inp  = getenv("DEEPEEL_DUMP_ON_INPUT");
    const char *ef_tol  = getenv("DEEPEEL_DIVERGE_TOL");
    const char *ef_fr   = getenv("DEEPEEL_DIVERGE_FRAMES");
    const char *ef_stop = getenv("DEEPEEL_STOP_ON_DIVERGE");
    int interactive = cfg->watch_every || ref_cfg || (ef_dir && *ef_dir) || cfg->flight_mb_set || cfg->flight_disk_set;
    uint32_t mb = cfg->flight_mb_set ? cfg->flight_mb
                : (ef_mb && *ef_mb) ? (uint32_t)strtoul(ef_mb, NULL, 0)
                : (interactive ? 128u : 32u);
    if (mb > 0) {
        DpFlightConfig fc = {
            .dir             = ef_dir && *ef_dir ? ef_dir : NULL,
            .platform        = m->name,
            .rom_path        = cfg->dsy_rom ? cfg->dsy_rom : cfg->tas_rom,
            .movie_path      = cfg->dsy_movie ? cfg->dsy_movie : cfg->tas_name,
            .ram_mb          = mb,
            .ram_snap_every  = cfg->flight_ram_every ? cfg->flight_ram_every
                             : (ef_ram && *ef_ram ? (uint32_t)strtoul(ef_ram, NULL, 0) : 8u),
            .disk_snap_every = cfg->flight_disk_set ? cfg->flight_disk_every
                             : (ef_disk && *ef_disk ? (uint32_t)strtoul(ef_disk, NULL, 0) : 1000u),
            .diverge_pct     = cfg->diverge_pct_set ? cfg->diverge_pct
                             : (ef_pct && *ef_pct ? atof(ef_pct) : 5.0),
            .diverge_tol     = cfg->diverge_tol ? cfg->diverge_tol
                             : (ef_tol && *ef_tol ? (uint8_t)strtoul(ef_tol, NULL, 0) : 16u),
            .diverge_frames  = cfg->diverge_frames ? cfg->diverge_frames
                             : (ef_fr && *ef_fr ? (uint32_t)strtoul(ef_fr, NULL, 0) : 1u),
            .stop_on_diverge = cfg->stop_on_diverge || (ef_stop && *ef_stop && *ef_stop != '0'),
            .dump_on_input   = cfg->dump_on_input ? cfg->dump_on_input : (ef_inp && *ef_inp ? (uint32_t)strtoul(ef_inp, NULL, 0) : 0u),
            .disk_auto       = interactive
        };
        flight = dp_flight_create(&fc, m);
        if (flight) { signal(SIGUSR1, flight_sigusr1); dp_evlog_set_trigger(dp_flight_global_request_dump_why); }
    }
    if (m->processing) m->processing(m, proc_event_report, flight);
    return flight;
}

// The direct frame loop records flight data only when something consumes it (a reference feed, the watch window, an explicit
// bundle directory): a per-frame machine save and domain dump is otherwise the largest cost of a plain capture.
int core_flight_wanted(const DpCoreConfig *cfg, int ref_cfg) {
    const char *d = getenv("DEEPEEL_FLIGHT_DIR");
    return ref_cfg || cfg->watch_every || cfg->flight_dir || (d && *d);
}

DpFlightRec *core_flight_open(Worker *w, int ref_cfg) {
    DpFlightRec *flight = core_flight_create(w->sh->cfg, w->m, ref_cfg);
    if (flight) w->cobs.flight = flight;
    return flight;
}

// What every replay does at a movie-frame boundary, whichever loop drives the machine (the explorer's path runner or the direct
// capture loop): the screen stream, the live watch, the reference gate and the flight recorder.  Returns 1 when the flight
// recorder asks the replay to stop.
int core_frame_services(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, uint32_t pad, DpFlightRec *flight, int ref_cfg, uint64_t cov) {
    uint32_t *fpx = dp_pic_buf(4);
    int fw = 0, fh = 0, have_px = 0;
    int want_watch = cfg->watch_every && m->render && dp_watch_frame && (f % cfg->watch_every == 0);
    int want_flight_scr = flight && m->render && (ref_cfg || want_watch || cfg->flight_dir);
    static DpScrWriter *scr_out; static int scr_init;   // DEEPEEL_SCREEN_OUT: the screen stream desync run compares with the oracle's
    if (!scr_init) { scr_init = 1; scr_out = dp_scr_open_env(); }
    int want_scr = scr_out && m->render && dp_scr_wants(scr_out, f);
    if ((want_watch || want_flight_scr || want_scr) && m->render(m, fpx, DP_PICTURE_MAX, &fw, &fh) && fw > 0 && fh > 0)
        have_px = 1;
    if (want_scr && have_px) dp_scr_put(scr_out, f, fpx, fw, fh);
    if (want_watch && have_px) {
        if (m->audio_read && dp_watch_audio) { int16_t au[2 * 1024]; unsigned n = m->audio_read(m, au, 1024); if (n) dp_watch_audio(au, n); }
        dp_watch_frame(fpx, fw, fh, f, (uint32_t)f, (uint32_t)cfg->tas_frames, 0);
    } else if (!cfg->watch_every && ref_cfg && dp_fb_sync_gate) {
        dp_fb_sync_gate(f);
    }
    return flight && dp_flight_on_frame(flight, m, f, pad, have_px ? fpx : NULL, fw, fh, cov);
}
