// core_dsy.c: the DSY capture drivers of the kernel -- a no-input boot run and a movie replay, each writing one DSY record per
// sampled frame (the stream `deepeel desync` compares with the oracles).  Split from core.c.
#include "core_internal.h"
#include "../core/dsy_capture.h"
#include <stdlib.h>
#include <string.h>

// DEEPEEL_BOOT_PAD="FIRST-LAST:MASK,..." (MASK hex DP_IN_* bits): a scripted pad for a boot capture, which has no movie (the BIOS first-boot screens)
static uint32_t boot_pad(uint64_t frame)
{
    const char *p = getenv("DEEPEEL_BOOT_PAD");
    uint32_t mask = 0;
    while (p && *p) {
        char *e;
        const uint64_t a = strtoull(p, &e, 10);
        uint64_t b = a;
        if (*e == '-') b = strtoull(e + 1, &e, 10);
        if (*e != ':') break;
        const uint32_t m = (uint32_t)strtoul(e + 1, &e, 16);
        if (frame >= a && frame <= b) mask |= m;
        if (*e != ',') break;
        p = e + 1;
    }
    return mask;
}

int core_dsy_boot(DpMachine *m, const DpCoreConfig *cfg, DpCoreResult *out) {
    if (!m || !m->frame || !m->run || (m->attach && !m->attach(m))) {
        fprintf(stderr, "deepeel: boot capture requires a machine with frame and execution hooks\n");
        return 0;
    }
    if (cfg->tas_frames || cfg->resume || cfg->campaign) {
        fprintf(stderr, "deepeel: boot capture excludes movie, checkpoint resume and campaign modes\n");
        return 0;
    }
    if (cfg->from_state && !core_load_state(m, cfg->from_state)) {
        fprintf(stderr, "deepeel: cannot load capture state %s\n", cfg->from_state);
        return 0;
    }
    const char *from = getenv("DEEPEEL_DSY_FROM");
    const char *sample = getenv("DEEPEEL_DSY_STRIDE");
    const char *cap_env = getenv("DEEPEEL_DSY_MAX_STEPS");
    const uint32_t first = from ? (uint32_t)strtoul(from, NULL, 10) : 1;
    const uint32_t stride = sample ? (uint32_t)strtoul(sample, NULL, 10) : 1;
    /* per-frame step ceiling: the BIOS boot has long RAM/VRAM clear loops, so
     * a capture can set DEEPEEL_DSY_MAX_STEPS=0 to lift the default 20M */
    const uint64_t step_cap = cap_env ? strtoull(cap_env, NULL, 0) : 20000000ull;
    uint64_t start = m->frame(m), completed = 0, frame_steps = 0;
    if (cfg->dsy_boot_absolute) {
        completed = start;
        start = 0;
        if (completed >= cfg->dsy_boot_frames) {
            fprintf(stderr, "deepeel: boot capture must end after synthetic boot frame %llu\n",
                    (unsigned long long)completed);
            return 0;
        }
    }
    if (!first || first > cfg->dsy_boot_frames || !stride) return 0;
    DpDsyWriter writer;
    if (!dp_dsy_open_capture(&writer, cfg->dsy_path, 1)) {
        fprintf(stderr, "deepeel: cannot open %s for capture\n", cfg->dsy_path);
        return 0;
    }
    dp_dsy_async_start(&writer);   // a boot capture is read after it ends: the writing runs beside the emulation
    static const DpObservers capture_observers = {0};
    if (m->observe) m->observe(m, &capture_observers, NULL);
    if (m->set_input) m->set_input(m, boot_pad(completed + 1));
    while (completed < cfg->dsy_boot_frames &&
           (!cfg->stop_requested || !*cfg->stop_requested) &&
           (!step_cap || frame_steps < step_cap) && m->run(m)) {
        /* a boot capture is bounded by its target frames, not by the
         * exploration step budget: the BIOS boot has long clear loops and
         * --dsy-boot must reach the hand-off whatever the default cap is */
        out->steps++;
        frame_steps++;
        uint64_t current = m->frame(m) - start;
        if (current == completed) continue;
        if (current != completed + 1) {
            fprintf(stderr, "deepeel: boot capture frame jump %llu -> %llu at step %llu (max_total %llu)\n",
                    (unsigned long long)completed, (unsigned long long)current,
                    (unsigned long long)out->steps, (unsigned long long)cfg->max_total);
            break;
        }
        if (current >= first && (current == cfg->dsy_boot_frames || (current - first) % stride == 0) &&
            !dp_dsy_capture(&writer, m, (uint32_t)current)) break;
        completed = current;
        if (cfg->save_frames) core_save_frame(cfg, m, current);
        if (m->set_input && current < cfg->dsy_boot_frames) m->set_input(m, boot_pad(current + 1));
        frame_steps = 0;
    }
    int ok = dp_dsy_flush(&writer) && completed == cfg->dsy_boot_frames;
    dp_dsy_close(&writer);
    if (!ok) fprintf(stderr, "deepeel: boot capture stopped after %llu of %u frames in %s"
                     " (machine frame %llu, pc %06x)\n",
                     (unsigned long long)completed, cfg->dsy_boot_frames, cfg->dsy_path,
                     (unsigned long long)(m->frame ? m->frame(m) : 0), m->pc ? m->pc(m) : 0);
    return ok;
}

// DEEPEEL_DSY_TIMING_TRACE on a platform without its own timing trace: one `cpu` row per executed instruction (the TSV
// `deepeel desync first --unit cpu` reads, the same layout as BizHawk's BIZHAWK_TRACE), frame = the boundary being reached
typedef struct { FILE *f; uint32_t frame, first, last; } PcTrace;
static void pc_trace_step(void *user, uint32_t pc, uint8_t op, int entry) {
    PcTrace *t = user; (void)op; (void)entry;
    if (t->frame >= t->first && t->frame <= t->last) fprintf(t->f, "%u\t0\tcpu\t0\t0\t%06x\t0\t0\t0\t0\t0\t0\t0\t0\t0\t-\n", t->frame, pc & 0xffffff);
}

int core_dsy_movie(DpMachine *m, const DpCoreConfig *cfg) {
    const char *from = getenv("DEEPEEL_DSY_FROM");
    const char *stop = getenv("DEEPEEL_DSY_FRAMES");
    const char *sample = getenv("DEEPEEL_DSY_STRIDE");
    const uint32_t first = from ? (uint32_t)strtoul(from, NULL, 10) : 1;
    const uint32_t last = stop ? (uint32_t)strtoul(stop, NULL, 10) : cfg->tas_frames;
    const uint32_t stride = sample ? (uint32_t)strtoul(sample, NULL, 10) : 1;
    if (!first || first > last || last > cfg->tas_frames || !stride ||
        (m->attach && !m->attach(m)) || m->frame(m) >= last) {
        fprintf(stderr, "deepeel: movie capture: bad frame range %u..%u (movie %u, machine at %llu)\n", first, last,
                cfg->tas_frames, (unsigned long long)(m->frame ? m->frame(m) : 0));
        return 0;
    }
    DpDsyWriter writer;
    if (!dp_dsy_open_capture(&writer, cfg->dsy_path, 1)) return 0;
    PcTrace pt = { NULL, 0, first, last };
    static const DpObservers pc_obs = { .on_step = pc_trace_step };
    const char *tp = getenv("DEEPEEL_DSY_TIMING_TRACE");
    if (tp && *tp && m->name && strcmp(m->name, "snes") && m->observe) {   // the SNES machine writes its own, richer, trace
        pt.f = fopen(tp, "w");
        if (!pt.f) { perror(tp); dp_dsy_close(&writer); return 0; }
        fprintf(pt.f, "frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
        m->observe(m, &pc_obs, &pt);
    } else if (m->observe) m->observe(m, NULL, NULL);
    const int ref_cfg = core_ref_configured();
    DpFlightRec *flight = core_flight_wanted(cfg, ref_cfg) ? core_flight_create(cfg, m, ref_cfg) : NULL;
    /* the screen is only rendered when something will read it */
    const int draw = cfg->save_frames != NULL || cfg->watch_every || cfg->tas_summary ||
                     ref_cfg || flight || getenv("DEEPEEL_SCREEN_OUT") || getenv("DEEPEEL_FLIGHT_DIR");
    if (!flight) dp_dsy_async_start(&writer);   // no live reader (watch, reference feed): the writing runs beside the emulation
    // an HLE boot leaves the machine at the frame the real BIOS would have reached: the movie continues from there
    uint32_t frame = (uint32_t)m->frame(m);
    while (frame < last && (!cfg->stop_requested || !*cfg->stop_requested)) {
        const uint32_t input = cfg->tas_masks32 ? cfg->tas_masks32[frame] : cfg->tas_masks[frame];
        m->set_input(m, input);
        ++frame; pt.frame = frame;
        if (!m->advance_frame(m, draw) || m->frame(m) != frame) break;
        if (frame >= first && (frame == last || (frame - first) % stride == 0) &&
            !dp_dsy_capture(&writer, m, frame)) break;
        if (cfg->save_frames) core_save_frame(cfg, m, frame);
        if (core_frame_services(cfg, m, frame, input, flight, ref_cfg, 0)) break;   // the flight recorder asked to stop
        if (frame == last && dp_dsy_flush(&writer)) {
            dp_dsy_close(&writer);
            if (pt.f) fclose(pt.f);
            return 1;
        }
    }
    dp_dsy_close(&writer);
    if (pt.f) fclose(pt.f);
    fprintf(stderr, "deepeel: movie capture stopped at frame %u of %u\n", frame, last);
    return 0;
}

