// core_workers.c: worker threads, checkpoint identity and the dp_core_explore driver (split out of core.c).
#include "../core/zfile.h"
#include "../core/sysmem.h"
#include "desync/screencmp.h"
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "core_internal.h"
#include "static_walk.h"
#include "flightrec.h"
#include "stop.h"
#include "tasshot.h"
#include <lz4.h>
#include "../core/sha1.h"
#include "../core/dsy_capture.h"
#include "../report/report.h"
// weak: the standalone kernel tests link without the framebuffer watch (src/gui/fbwatch.c)
extern void dp_watch_frame(const uint32_t *argb, int w, int h, uint64_t frame, uint32_t movie_frame, uint32_t total, int done) __attribute__((weak));
extern int  dp_fb_ref_configured(void) __attribute__((weak));
extern void dp_fb_sync_gate(uint64_t frame) __attribute__((weak));
extern void dp_tasshot_capture(uint64_t, const char *, const uint32_t *, int, int) __attribute__((weak));
extern int dp_tasshot_finish(const char *, const DpTasSummary *) __attribute__((weak));
extern void dp_watch_audio(const int16_t *stereo, unsigned frames) __attribute__((weak));   // the sound of the frame about to be published (44.1 kHz stereo)

extern uint32_t dp_pce_trace_clock(void) __attribute__((weak));   // the PCE machine's CPU cycle at the traced instruction (pcemach.c)

#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>


static void *worker_main(void *arg) {
    Worker *w = arg;
    Shared *sh = w->sh;
    const DpCoreConfig *cfg = sh->cfg;
    if (w->m->attach && !w->m->attach(w->m)) {
        fprintf(stderr, "core: worker could not build its machine, retired\n");
        return NULL;
    }
    // each worker hooks its own machine from its own thread (platform state may be thread-local)
    DpObservers obsv = { NULL, obs_read, obs_write, obs_copy, obs_io, obs_mode, obs_rom, obs_coproc };
    w->cobs.ra = &w->loc.ra;
    if (!cfg->no_copies && w->m->observe) w->m->observe(w->m, &obsv, &w->cobs);
    pthread_mutex_lock(&sh->mu);
    for (;;) {
        for (;;) {
            if (__atomic_load_n(&sh->halt, __ATOMIC_RELAXED)) {   // drop the backlog (the disk spool stays reported as left)
                if (!cfg->state_dir) {   // with --state-dir the backlog is kept for the frontier file
                    w->loc.pending_dropped += sh->qn;
                    for (size_t i = 0; i < sh->qn; i++) free(sh->q[i].state);
                    sh->qn = 0; sh->qbytes = 0;
                }
                break;
            }
            if (!sh->qn && sh->spool_n && !spool_refill(sh, 0)) {
                sh->spool_read_failed = 1;
                __atomic_store_n(&sh->halt, 3, __ATOMIC_RELAXED);
                pthread_cond_broadcast(&sh->cv);
                continue;
            }
            if (sh->qn || sh->active == 0) break;
            pthread_cond_wait(&sh->cv, &sh->mu);
        }
        if (!sh->qn || (cfg->state_dir && __atomic_load_n(&sh->halt, __ATOMIC_RELAXED))) break;
        if (w->idx > 0 && w->idx >= __atomic_load_n(&sh->allowed, __ATOMIC_RELAXED)) {   // adaptive: this worker is parked
            struct timespec dl; clock_gettime(CLOCK_REALTIME, &dl); dl.tv_sec += 1;
            pthread_cond_timedwait(&sh->cv, &sh->mu, &dl);
            continue;
        }
        // An unlimited run must not starve disk states while its in-memory
        // queue keeps growing. Periodically run the oldest spilled state
        // directly, even when novelty/session priorities have work ready.
        size_t spool_pick = SIZE_MAX;
        if (cfg->unbounded && sh->spool_n && ++sh->picks % 32 == 0) {
            spool_pick = sh->qn;
            if (!spool_refill(sh, 1)) {
                sh->spool_read_failed = 1;
                __atomic_store_n(&sh->halt, 3, __ATOMIC_RELAXED);
                pthread_cond_broadcast(&sh->cv);
                continue;
            }
        }
        size_t pick = spool_pick != SIZE_MAX ? spool_pick : sh->qn - 1;
        w->loc.in_novelty_path = 0;
        int session_first = 0;
        if (spool_pick == SIZE_MAX && sh->scout_left && sh->scout_turn++ % 4 == 0) {   // one start in four from a state of the recompiled game, in their order
            size_t first = SIZE_MAX;
            for (size_t i = 0; i < sh->qn; i++)
                if (sh->q[i].scout && (first == SIZE_MAX || sh->q[i].tri < sh->q[first].tri)) first = i;
            if (first != SIZE_MAX) { pick = first; session_first = 1; }
        }
        if (!session_first)
        for (size_t i = spool_pick != SIZE_MAX ? 0 : sh->qn; i-- > 0;)   // the few long sessions (attract / play) start before the fork backlog
            if (sh->q[i].input >= SESSION_ATTRACT && !sh->q[i].scout) { pick = i; session_first = 1; break; }
        if (spool_pick == SIZE_MAX && !session_first && w->m->vector_seeds && !(cfg->tas_masks || cfg->tas_masks32))   // after the natural path/session has had its turn (a handler can run on into the game as a forced path and pollute it); vector-table handlers (exception/interrupt entries) are short: first, so they never starve behind a session
            for (size_t i = sh->qn; i-- > 0;)
                if (sh->q[i].vector && sh->q[i].seed && !covered(&w->loc, w->m, sh->q[i].pc)) { pick = i; session_first = 1; break; }
        if (spool_pick == SIZE_MAX && !session_first && !cfg->no_novelty_order) {
            double best = -1;
            int best_real = 0;
            for (size_t i = sh->qn; i-- > 0;) {
                if (sh->q[i].scout) continue;   // their own turn, or the last ones left
                if (sh->q[i].origin != DP_SRC_SESSION) {   // B3: a live checkpoint resumes from covered code by design; its cell's visit count orders it
                    uint32_t tri = sh->q[i].tri;   // P2/A19: the index stored at push, not the worker's current mapping
                    if (tri && tri - 1 < sh->out->rom_size
                        ? covered_index(sh->out, tri - 1, sh->q[i].forced)
                        : covered_at(&w->loc, w->m, sh->q[i].pc, sh->q[i].forced)) continue;
                }
                double sc = 0;   // AFL-like: rare, productive parent sites first; latest wins ties
                uint32_t st = sh->q[i].site;
                if (!cfg->no_site_score && st && st <= sh->out->rom_size)
                    sc = (1.0 + sh->site_gain[st - 1]) / (1.0 + sh->site_picks[st - 1]);
                if (cfg->aim && sh->q[i].tri) {   // the campaign sent this run to a hole: the closer a fork leads to it, the sooner it runs
                    const uint32_t a = cfg->aim - 1, t = sh->q[i].tri - 1;
                    const uint32_t d = a > t ? a - t : t - a;
                    sc = (sc > 0 ? sc : 1.0) * (1.0 + 256.0 / (1.0 + d / 64.0));
                }
                // Forks still counted as real code go first: newest first would leave them under their own
                // deeper descendants, and the budget would go to suspect code.
                const int real = forced_is_real(sh->q[i].forced);
                if (real > best_real || (real == best_real && sc > best)) { best_real = real; best = sc; pick = i; }
                if (cfg->no_site_score && best_real) break;
            }
            if (best > 0 && pick != sh->qn - 1) w->loc.site_scored_picks++;
            if (pick != sh->qn - 1) { w->loc.novelty_picks++; w->loc.in_novelty_path = 1; }
        }
        Pending p = sh->q[pick];
        sh->q[pick] = sh->q[sh->qn - 1];
        sh->qn--;
        if (p.state) sh->qbytes -= p.packed ? p.packed : sh->sbytes;
        if (p.scout) sh->scout_left--;
        queue_hold(sh);
        sh->active++;
        size_t left = sh->qn;
        pthread_mutex_unlock(&sh->mu);
        uint64_t before = w->loc.novelty_new_bytes + w->loc.plain_new_bytes;
        int is_rnd = p.input >= SESSION_PLAY + 32u && p.input < TAS_INPUT;
        core_phase(sh->cfg, p.input >= TAS_INPUT ? "tas" : p.input == SESSION_ATTRACT ? "attract" : is_rnd ? "random" : p.input >= SESSION_PLAY ? "play" : "fork",
                   __atomic_load_n(&sh->rnd_done, __ATOMIC_RELAXED), left);
        run_path(w, &p);
        if (is_rnd) __atomic_fetch_add(&sh->rnd_done, 1, __ATOMIC_RELAXED);
        run_flush(&w->cobs);
        __atomic_fetch_add(&sh->paths_done, 1, __ATOMIC_RELAXED);
        if (p.site && p.site <= sh->out->rom_size) {
            __atomic_fetch_add(&sh->site_picks[p.site - 1], 1, __ATOMIC_RELAXED);
            __atomic_fetch_add(&sh->site_gain[p.site - 1], (uint32_t)(w->loc.novelty_new_bytes + w->loc.plain_new_bytes - before), __ATOMIC_RELAXED);
        }
        pthread_mutex_lock(&sh->mu);
        sh->active--;
        pthread_cond_broadcast(&sh->cv);
    }
    pthread_cond_broadcast(&sh->cv);
    pthread_mutex_unlock(&sh->mu);
    __atomic_fetch_add(&sh->steps, w->step_batch, __ATOMIC_RELAXED); w->step_batch = 0;
    return NULL;
}

static void (*g_live_cb)(void *, const struct DpCoreResult *);
static void *g_live_user;
void dp_core_live_default(void (*cb)(void *, const struct DpCoreResult *), void *user) { g_live_cb = cb; g_live_user = user; }

// Bind future resumes to the ROM and backend that produced the checkpoint.
// Legacy checkpoints without this file remain readable, with a warning.
static int state_identity(DpMachine *m, const DpCoreConfig *cfg) {
    if (!cfg->state_dir || !cfg->rom_image || !cfg->rom_image_size) return 1;
    if (mkdir(cfg->state_dir, 0777) != 0 && errno != EEXIST) return 0;
    char path[1024];
    if (snprintf(path, sizeof path, "%s/identity.bin", cfg->state_dir) >= (int)sizeof path) return 0;
    struct Identity { uint8_t magic[8], sha1[20]; uint64_t size; uint32_t state_size; char machine[32], isa[32]; } id = {0}, old;
    memcpy(id.magic, "DPID0001", 8);
    dp_sha1(cfg->rom_image, cfg->rom_image_size, id.sha1);
    id.size = cfg->rom_image_size;
    id.state_size = m->state_bytes(m);
    snprintf(id.machine, sizeof id.machine, "%s", m->name ? m->name : "");
    snprintf(id.isa, sizeof id.isa, "%s", m->isa->name ? m->isa->name : "");
    FILE *f = fopen(path, "rb");
    if (f) {
        int ok = fread(&old, 1, sizeof old, f) == sizeof old && fgetc(f) == EOF && !ferror(f);
        fclose(f);
        if (!ok || memcmp(&old, &id, sizeof id)) {
            fprintf(stderr, "deepeel: state directory identity does not match ROM or machine: %s\n", path);
            return 0;
        }
        return 1;
    }
    if (errno != ENOENT) { perror("deepeel: cannot read state identity"); return 0; }
    if (cfg->resume) fprintf(stderr, "deepeel: legacy checkpoint has no ROM identity; resume cannot be verified\n");
    char temp[1050];
    if (snprintf(temp, sizeof temp, "%s.tmp-XXXXXX", path) >= (int)sizeof temp) return 0;
    int fd = mkstemp(temp);
    if (fd < 0) return 0;
    f = fdopen(fd, "wb");
    if (!f) { close(fd); unlink(temp); return 0; }
    int ok = fwrite(&id, 1, sizeof id, f) == sizeof id;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(temp, path) != 0) ok = 0;
    if (!ok) { unlink(temp); fprintf(stderr, "deepeel: cannot save state identity\n"); }
    return ok;
}

// RAM the explorer may still take: MemAvailable, lowered to the room left under the cgroup limit
// (systemd scope MemoryMax, container).  Bytes; 0 when it cannot be read.
uint64_t dp_mem_budget(void) {
    DpSysMem sm; dp_sysmem(&sm);
    uint64_t avail = sm.avail;
    char ln[160];
    char cg[256] = "";
    FILE *f = fopen("/proc/self/cgroup", "r");
    while (f && fgets(ln, sizeof ln, f)) if (!strncmp(ln, "0::", 3)) { snprintf(cg, sizeof cg, "%s", ln + 3); cg[strcspn(cg, "\n")] = 0; break; }
    if (f) fclose(f);
    if (cg[0]) {
        char path[512]; unsigned long long lim = 0, cur = 0; int have = 0;
        snprintf(path, sizeof path, "/sys/fs/cgroup%s/memory.max", cg);
        f = fopen(path, "r"); if (f) { have = fscanf(f, "%llu", &lim) == 1; fclose(f); }
        snprintf(path, sizeof path, "/sys/fs/cgroup%s/memory.current", cg);
        f = fopen(path, "r"); if (f) { if (fscanf(f, "%llu", &cur) != 1) have = 0; fclose(f); }
        if (have && lim > cur && lim - cur < avail) avail = lim - cur;
        else if (have && lim <= cur) avail = 0;
    }
    return avail;
}


static int scout_name(const struct dirent *e)
{
    const size_t n = strlen(e->d_name);
    return n > 6 && !strcmp(e->d_name + n - 6, ".scout");
}

// --scouts DIR: the recompiled game went far quickly and left its machine every few frames.  Each state is a natural start
// that forks like a session checkpoint, and a short run with a pad of the catalog.  The queue holds the file names: the
// states are read one by one, spread over the whole game first.
static void scout_starts(Shared *sh, DpMachine *m, const char *dir)
{
    struct dirent **list = NULL;
    const int n = m->scout_load ? scandir(dir, &list, scout_name, alphasort) : 0;
    if (!m->scout_load) fprintf(stderr, "deepeel: --scouts: this machine reads none\n");
    if (n < 0) perror(dir);
    if (n <= 0) return;
    sh->scouts = calloc((size_t)n, sizeof *sh->scouts);
    for (int i = 0; i < n; i++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, list[i]->d_name);
        free(list[i]);
        if (sh->scouts) sh->scouts[i] = strdup(path);
    }
    free(list);
    if (!sh->scouts) return;
    sh->scout_n = (unsigned)n;
    unsigned top = 1;
    while (top < (unsigned)n) top <<= 1;
    const int burst = sh->cfg->ckpt_burst_frames && m->set_input && m->frame;
    uint32_t rank = 0;   // `tri` is free in these: their order
    for (int k = 0; k <= burst; k++)
        for (unsigned j = 0, turn = 0; j < top; j++) {
            unsigned i = 0;
            for (unsigned b = 1, t = top >> 1; t; b <<= 1, t >>= 1) if (j & b) i |= t;
            if (i >= (unsigned)n) continue;
            ram_push(sh, NULL, (Pending){ .input = burst && !k ? SESSION_PLAY + 16u + turn % PLAY_PADS(m) : 0, .origin = DP_SRC_SESSION,
                                          .epoch = (uint16_t)(i < 0x7FFEu ? i + 1 : 0x7FFFu), .scout = i + 1, .tri = ++rank });
            turn++; sh->scout_left++;
        }
}

// A head that no run executed, inside the bytes of an executed instruction (a static or
// speculative walk that lands in an operand), is not a head: a recompiler would cut the
// executed block there.  Only a natural run proves a second instruction at such a byte.
static void drop_inner_starts(DpCoreResult *r, const DpMachine *m, const DpCoreConfig *cfg) {
    const DpIsa *isa = m->isa;
    if (!isa || !isa->flow || !r->flags || !cfg->rom_image) return;
    const size_t n = cfg->rom_image_size < r->rom_size ? cfg->rom_image_size : r->rom_size;
    for (size_t i = 0; i < n; i++) {
        if (!(r->flags[i] & DP_CORE_START_NATURAL)) continue;
        uint8_t b[10] = {0};
        for (unsigned k = 0; k < sizeof b && i + k < n; k++) b[k] = cfg->rom_image[i + k];
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, (uint32_t)i, &f)) continue;
        for (size_t j = i + 1; j < i + f.length && j < n; j++) {
            if (!(r->flags[j] & DP_CORE_NATURAL) || (r->flags[j] & DP_CORE_START_NATURAL)) continue;
            r->flags[j] &= (uint8_t)~DP_CORE_START_FORCED;
            if (r->starts) r->starts[j] = 0;
        }
    }
}

// A resume file is written beside then renamed: a full disk keeps the previous one, and says so.
static FILE *state_open(const char *path) {
    char tmp[620]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    return fopen(tmp, "wb");
}
static int state_commit(FILE *f, const char *path) {
    char tmp[620]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    int ok = f && !ferror(f);
    if (f && fclose(f)) ok = 0;
    if (ok && rename(tmp, path)) ok = 0;
    if (!ok) { unlink(tmp); fprintf(stderr, "deepeel: cannot write %s\n", path); }
    return ok;
}

int dp_core_explore(DpMachine *m, size_t rom_size, const DpCoreConfig *cfg_in, DpCoreResult *out) {
    DpCoreConfig cfg_unb = *cfg_in;
    if (cfg_unb.unbounded) {
        cfg_unb.max_total = 0; cfg_unb.fork_site_cap = 0; cfg_unb.bank_fork_cap = 0;   // A8: max_path_steps (the platform path shape) is kept, not lifted
        cfg_unb.visits_per_pc = 0; cfg_unb.stall_secs = 0; cfg_unb.max_secs = 0;   // A8: the platform path shape (max_path_steps) is kept; the only stops stay exhaustion or SIGINT (the owner's contract)
        cfg_unb.no_cells = 1; cfg_unb.cell_lo = cfg_unb.cell_hi = 0;
        cfg_unb.no_proj = 1;  // learned liveness is not proof of future non-dependence
        cfg_unb.no_taint_cut = cfg_unb.no_forced_ram_cut = 1;
    }
    const DpCoreConfig *cfg = &cfg_unb;
    memset(out, 0, sizeof *out);
    if (cfg->dsy_boot_frames) return core_dsy_boot(m, cfg, out);
    // the classification products a previous run earned (execution hits, the
    // inferred classes, the probable-code walks, the typed destinations),
    // reloaded by --resume and merged after the fresh inference: a resumed
    // report never knows less
    uint32_t *sv_hits = NULL; uint8_t *sv_inf = NULL, *sv_prov = NULL, *sv_dest = NULL;
    out->rom_size = rom_size;
    if (!m || !m->isa || !m->run || !m->save || !m->load || !m->fetch || !m->rom_index) return 0;
    if (!m->state_bytes || !state_identity(m, cfg)) return 0;
    if (cfg->dsy_aligned) {
        const char *shift = getenv("DP_TAS_PAD_SHIFT");
        if (!m->frame || !m->set_input || !(cfg->tas_masks || cfg->tas_masks32) ||
            !cfg->tas_frames || (shift && atoi(shift))) {
            fprintf(stderr, "deepeel: --dsy requires an unshifted TAS replay with frame and input hooks\n");
            return 0;
        }
        char source[128];
        if (!cfg->dsy_rom || !cfg->dsy_movie) {
            fprintf(stderr, "deepeel: missing TASVideos lookup inputs for capture\n");
            return 0;
        }
        uint32_t timeline = cfg->tas_timeline_frames ? cfg->tas_timeline_frames : cfg->tas_frames;
        // --tas-emu names the recording emulator when TASVideos has no record of the movie (a draft, a private
        // recording).  The opener already accepted it; the capture path must not ask the API again.
        if (cfg->tas_emu && *cfg->tas_emu) snprintf(source, sizeof source, "%s", cfg->tas_emu);
        else dp_tasshot_emu(cfg->dsy_rom, timeline, cfg->dsy_movie, source, sizeof source);
        if (!*source) {
            fprintf(stderr, "deepeel: TASVideos could not resolve %s (%u frames)\n",
                    cfg->dsy_movie, timeline);
            return 0;
        }
        fprintf(stderr, "deepeel: capture source %s\n", source);
        // A plain movie replay has nothing to explore: one frame loop, no fork machinery (DEEPEEL_DSY_DIRECT=0 restores the explorer's)
        const char *direct = getenv("DEEPEEL_DSY_DIRECT");
        if ((!direct || *direct != '0') && m->advance_frame && cfg->replay_only &&
            !cfg->from_state && !cfg->resume && !cfg->observe)
            return core_dsy_movie(m, cfg);
    }
    if (!m->pc || !m->set_pc) { out->no_pc = 1; return 1; }
    out->flags = calloc(rom_size ? rom_size : 1, 1);
    out->starts = calloc(rom_size ? rom_size : 1, 1);
    out->prov = calloc(rom_size ? rom_size : 1, 1);
    out->dest = calloc(rom_size ? rom_size : 1, 1);
    out->jtent = calloc(rom_size ? rom_size : 1, 1);
    if (m->isa && m->isa->mode_mask) out->isa_mode = calloc(rom_size ? rom_size : 1, 1);
    if (m->cov_windows) out->win = calloc(rom_size ? rom_size : 1, 1);
    out->spec = calloc(rom_size ? rom_size : 1, 1);
    out->refs = calloc(rom_size ? rom_size : 1, 1);
    out->live_w = ((rsize(m) >> 8) + 31) / 32;
    out->live = calloc(((rom_size >> 8) + 1) * out->live_w, sizeof *out->live);
    if (m->plat && m->plat->io_reg_count > 0) {   // typed register accesses: one slot per registry entry
        out->reg_n = m->plat->io_reg_count; out->reg_plat = m->plat; out->closure_banks = !cfg->no_closure_banks; out->closure_ret = !cfg->no_closure_ret;
        out->closure_regs = !cfg->no_closure_regs;
        out->reg_slot = m->plat->find ? NULL : calloc(65536, sizeof *out->reg_slot);
        out->reg_reads = calloc((size_t)out->reg_n, sizeof *out->reg_reads);
        out->reg_writes = calloc((size_t)out->reg_n, sizeof *out->reg_writes);
        out->reg_vals = calloc((size_t)out->reg_n * 8, sizeof *out->reg_vals);
        if ((!out->reg_slot && !m->plat->find) || !out->reg_reads || !out->reg_writes || !out->reg_vals) { dp_core_result_free(out); return 0; }
        for (int ri = 0; out->reg_slot && ri < out->reg_n; ri++) {
            const DpIoReg *g = &m->plat->io_regs[ri];
            for (uint32_t a = g->lo; a <= g->hi && a < 65536; a++) if (!out->reg_slot[a]) out->reg_slot[a] = (uint16_t)(ri + 1);
        }
    }
    out->page_win = calloc((rom_size >> 8) + 2, 1);   // one byte per 256 bytes: enough for any page_shift >= 8
    out->src_flags = calloc(rom_size ? rom_size : 1, sizeof *out->src_flags);
    out->first_seen = calloc(rom_size ? rom_size : 1, sizeof *out->first_seen);
    out->first_actor = calloc(rom_size ? rom_size : 1, 1);
    out->hits = calloc(rom_size ? rom_size : 1, sizeof *out->hits);
    out->data_hits = calloc(rom_size ? rom_size : 1, sizeof *out->data_hits);
    out->page_reads = calloc((rom_size >> 8) + 2, sizeof *out->page_reads);
    if (!out->flags || !out->starts || !out->prov || !out->dest || !out->src_flags || !out->first_seen || !out->first_actor || !out->hits || !out->data_hits || !out->page_reads) { dp_core_result_free(out); return 0; }
    if (cfg->on_live) cfg->on_live(cfg->on_live_user, out);
    else if (g_live_cb) g_live_cb(g_live_user, out);

    Shared sh;
    memset(&sh, 0, sizeof sh);
    pthread_mutex_init(&sh.mu, NULL);
    pthread_mutex_init(&sh.pack_mu, NULL);
    pthread_cond_init(&sh.cv, NULL);
    sh.out = out; sh.cfg = cfg; sh.snap_m = m;
    sh.sbytes = m->state_bytes(m);
    if (cfg_unb.queue_auto) {   // the queue holds whole machine snapshots: bound it by what the RAM can carry, the rest spills to the disk spool
        uint64_t budget = dp_mem_budget();
        if (budget && sh.sbytes >= DP_PACK_MIN) {   // these states wait as differences: bounded by their real bytes
            sh.qbudget = (size_t)(budget / 4u < (3ull << 30) ? budget / 4u : (3ull << 30));
        } else if (budget) {
            uint64_t per = (uint64_t)sh.sbytes + 128u, cap = (budget / 4u < (3ull << 30) ? budget / 4u : (3ull << 30)) / per;   // 25 % of the available RAM, at most 3 GiB
            if (cap < 256) cap = 256;
            if (!cfg_unb.queue_max || cap < cfg_unb.queue_max) {
                fprintf(stderr, "deepeel: queue bounded to %llu states in RAM (%u KiB each, %llu MiB available); the rest goes to the spool\n",
                        (unsigned long long)cap, (unsigned)(sh.sbytes / 1024u), (unsigned long long)(budget >> 20));
                cfg_unb.queue_max = (size_t)cap;
            }
        }
    }
    sh.spool_fd = -2;   // not opened yet (-1 means the open failed)
    uint32_t ramn = rsize(m);
    uint32_t site_n = 0x10000u; while (site_n < rom_size && site_n < (1u << SITE_BITS)) site_n <<= 1;   // A3
    sh.fed = calloc(ramn, 1);
    sh.fedsrc = calloc(ramn, sizeof(uint32_t));
    sh.fedprod = calloc(ramn, sizeof(uint32_t));
    sh.ramread = calloc((size_t)ramn + (ramn >> RAMREAD_BLOCK) + 1, 1);   // the bitmap, then one mark per block: a sparse 8 MiB scan skips unread blocks
    sh.hot = cfg->hot_visits ? calloc((size_t)1 << SITE_BITS, sizeof *sh.hot) : NULL;
    sh.probectx = calloc(rom_size ? rom_size : 1, 1);
    sh.site_picks = calloc(rom_size + 1, sizeof *sh.site_picks);
    sh.site_gain = calloc(rom_size + 1, sizeof *sh.site_gain);

    unsigned nw = cfg->jobs > 1 ? cfg->jobs : 1;
    Worker *ws = calloc(nw, sizeof *ws);
    int ok = sh.fed && sh.ramread && ws;
    unsigned started = 0;
    for (unsigned i = 0; ok && i < nw; i++) {
        Worker *w = &ws[i];
        DpMachine *wm = i == 0 ? m : (m->clone ? m->clone(m, i) : NULL);
        if (!wm) break;                       // fewer workers than asked: reported
        w->sh = &sh; w->m = wm; w->idx = i;
        w->loc.refs = out->refs; w->loc.page_win = out->page_win; w->loc.win = out->win; w->loc.live = out->live; w->loc.reg_slot = out->reg_slot; w->loc.reg_reads = out->reg_reads; w->loc.reg_writes = out->reg_writes; w->loc.reg_vals = out->reg_vals; w->loc.reg_n = out->reg_n; w->loc.reg_plat = out->reg_plat; w->loc.closure_banks = out->closure_banks; w->loc.closure_ret = out->closure_ret; w->loc.live_w = out->live_w; w->loc.flags = out->flags; w->loc.starts = out->starts; w->loc.src_flags = out->src_flags; w->loc.hits = out->hits; w->loc.page_reads = out->page_reads;
        w->loc.dest = out->dest; w->loc.jtent = out->jtent; w->loc.isa_mode = out->isa_mode;
        w->loc.prov = out->prov;
        w->loc.first_seen = out->first_seen; w->loc.first_actor = out->first_actor; w->loc.rom_size = rom_size;
        w->site_n = site_n;
        w->visits = calloc(site_n, sizeof *w->visits);
        w->capped = calloc(site_n, sizeof *w->capped);
        w->stamp = calloc(site_n, sizeof *w->stamp);
        w->wsnap = dp_state_alloc(sh.sbytes); w->winmemo = calloc(0x30000, sizeof *w->winmemo);
        w->pcache = calloc(4096, sizeof *w->pcache); w->pcap = 4096;   // A5: 32 KiB of spent (site, projection) keys per worker
        w->ckm_ri = calloc(4096, sizeof *w->ckm_ri); w->ckm_ep = calloc(4096, sizeof *w->ckm_ep);   // A2: per-ri cell-key memo
        w->ckm_ck = calloc(4096, sizeof *w->ckm_ck); w->ckspent = calloc(4096, sizeof *w->ckspent);
        w->rng_stamp = calloc(site_n, sizeof *w->rng_stamp); w->rng_last = calloc(site_n, 1);
        // C3: the regstate-aware closure state (the seed set grows by rehashing to REG_SET_CEIL; --unbounded lifts the per-site caps)
        uint32_t rwm = 1; while (rwm < rom_size && rwm < (1u << 23)) rwm <<= 1;   // direct-mapped by rom index, masked
        w->regwalk = calloc(1, sizeof *w->regwalk);
        if (w->regwalk) *w->regwalk = (RegWalk){ .r = &w->loc, .cfg = cfg, .rom_size = rom_size, .mask = rwm - 1,
            .set = calloc(REG_SET_CAP, sizeof *w->regwalk->set), .set_cap = REG_SET_CAP,
            .site_seeds = calloc(rwm, 1), .ind_vals = calloc(rwm, 1), .provd = calloc((rom_size >> 3) + 1, 1) };
        if (!w->visits || !w->stamp || !w->capped || !w->regwalk || !w->regwalk->set ||
            !w->regwalk->site_seeds || !w->regwalk->ind_vals || !w->regwalk->provd ||
            !w->ckm_ri || !w->ckm_ep || !w->ckm_ck || !w->ckspent) { ok = 0; break; }
        w->cobs = (CopyObs){ .m = wm, .r = &w->loc, .last_rom = -1, .fed = sh.fed, .age = 99, .run_lo = -1, .run_hi = -1, .no_decompress = cfg->no_decompress, .solo = nw <= 1 };
        w->cobs.fedsrc = sh.fedsrc; w->cobs.fedprod = sh.fedprod;
        w->cobs.ramread = sh.ramread;
        if ((w->cobs.org = calloc(1, sizeof *w->cobs.org))) {   // the pages of the table are touched only where the game writes
            OriginTrack *t = w->cobs.org;
            t->cells = rsize(wm); t->image = cfg->rom_image; t->image_size = cfg->rom_image_size;
            if (!(t->cell = calloc(t->cells, sizeof *t->cell))) t->cells = 0;
        }
        w->cobs.ctx_epoch = &sh.ctx_epoch;   // A2: the shared cell-context epoch
        started++;
    }
    out->workers = started;
    sh.wmin = 1; sh.wmax = started; sh.allowed = started;
    if (cfg->adaptive && started > 1) {
        long nc = sysconf(_SC_NPROCESSORS_ONLN);
        sh.allowed = nc > 0 && (unsigned)nc < started ? (unsigned)nc : started;
    }
    out->workers_min = 1; out->workers_max = started;
    if (started < nw && ok) out->workers_short = nw - started;
    ok = ok && started > 0;

    // The table passes ask the same question about the same target again and again: two bits an answer, by address.
    const uint32_t memo_lim = rom_size < 0x400000u ? (uint32_t)rom_size : 0x400000u;
    uint8_t *chain_memo = ok && !cfg->no_closure && m->isa->code_ptr_store && memo_lim ? calloc(memo_lim, 1) : NULL;
#define MEMO(kind, bit) (!chain_memo ? chain_##kind(wm0, m->isa, v) : \
    (chain_memo[v] >> (bit) & 1 ? chain_memo[v] >> ((bit) + 1) & 1 : \
     (chain_memo[v] |= (uint8_t)(1u << (bit) | (unsigned)!!chain_##kind(wm0, m->isa, v) << ((bit) + 1)), chain_memo[v] >> ((bit) + 1) & 1)))
    // B11: ROM tables of routine addresses recognised by shape (68000 family): a run of >= 6 aligned 16- or 32-bit entries
    // that all land on a ROM address right after a terminator (rts/rte/rtr/bra/jmp) is a table of code pointers, even when
    // the game's reader is never run.  Each entry is walked as an untrusted entry (provisional code, never "executed").
    if (ok && !cfg->no_closure && m->isa->code_ptr_store && ws[0].regwalk) {
        Worker *w0 = &ws[0]; DpMachine *wm0 = w0->m; uint32_t lim = rom_size < 0x400000u ? (uint32_t)rom_size : 0x400000u;
        for (unsigned pass = 0; pass < 2 + (lim >> 16 > 15 ? 15 : (lim >> 16)); pass++) {   // passes 0: 16-bit, 1: 32-bit, k+2: 16-bit entries completed by bank k (the dispatcher's `moveq #k,Dn ; swap Dn`)
            unsigned wide = pass == 1, hik = pass >= 2 ? pass - 1 : 0;
            if (pass >= 2 && hik == 0) continue;
            unsigned stp = wide ? 4 : 2; uint32_t run_start = 0, good = 0, bad = 0, prev_v = 0xFFFFFFFFu;
            for (uint32_t a = 0x200; a + stp <= lim + stp; a += 2) {
                uint32_t v = 0; int valid = 0, zero = 0;
                if (a + stp <= lim) {
                    v = wide ? (dp_be(wm0, a, 4))
                             : (dp_be(wm0, a, 2));
                    zero = v == 0; if (!wide && !zero) v |= hik << 16;
                    if (!zero && !(v & 1u) && v >= 0x200 && v < lim && wm0->rom_index(wm0, v) >= 0) {
                        unsigned pw = (unsigned)dp_be(wm0, v - 2, 2);
                        valid = MEMO(plausible, 0) || pw == 0x4E75 || pw == 0x4E73 || pw == 0x4E77 || (pw & 0xFF00u) == 0x6000u || pw == 0x4EF9 || pw == 0x4EFA || pw == 0x4EF8 || (pw & 0xFFF8u) == 0x4ED0u;
                        if (!valid) {   // a terminator with an extension word right before the entry: jmp d16(pc) / jmp abs.w / bra.w (opcode 4 bytes before), jmp abs.l (6 bytes before)
                            unsigned w4 = v >= 4 ? (unsigned)dp_be(wm0, v - 4, 2) : 0, w6 = v >= 6 ? (unsigned)dp_be(wm0, v - 6, 2) : 0;
                            valid = w4 == 0x4EFA || w4 == 0x4EF8 || w4 == 0x6000 || w6 == 0x4EF9;
                        }
                        if (!valid && MEMO(short, 2)) valid = 2;   // inside a running table a stub (`lea table(pc),An ; jmp dispatcher`) is an entry too
                        if (!valid && run_start && ((wide && good >= 4) || (!wide && good >= 8) || (!wide && m->isa->big_endian && good >= 4 && chain_legal(wm0, m->isa, v)))) valid = 2;   // inside a running 32-bit table (>= 4 shape-proven entries) any even in-ROM pointer is an entry: handlers preceded by data headers (Ristar $41F4: $519AC)
                    }
                }
                if (!valid && !zero && run_start && v == prev_v && a + stp <= lim) valid = 2;   // a repeated entry (state tables repeat their idle routine) keeps the run going
                if (valid || (zero && run_start)) { prev_v = v; if (!run_start) run_start = a; if (valid == 1) good++; bad = 0; a += stp - 2; continue; }
                if (run_start && bad < 1 && a + stp <= lim && !zero && wide == 0) { bad++; continue; }   // one stray word tolerated in a 16-bit run
                if (run_start && good >= 12) {
                    for (uint32_t t = run_start; t < a; t += stp) {
                        uint32_t tv = stp == 4 ? (dp_be(wm0, t, 4))
                                                : (dp_be(wm0, t, 2));
                        if (!wide && tv) tv |= hik << 16;
                        if (tv >= 0x200 && !(tv & 1u) && tv < lim && wm0->rom_index(wm0, tv) >= 0) { closure_walk_untrusted(&w0->loc, wm0, m->isa, tv, w0->regwalk); w0->loc.closure_ptr_stores++; }
                    }
                }
                run_start = 0; good = 0; bad = 0;
            }
        }
    }

    // B11 (records): tables of 6/8/10-byte records whose first field is a 32-bit routine address (state/script tables:
    // pointer, duration, padding).  Four consecutive records whose pointers land right after a terminator are enough
    // (these tables are short); every pointer is walked as an untrusted entry, provisional and never "executed".
    if (ok && !cfg->no_closure && m->isa->code_ptr_store && ws[0].regwalk) {
        Worker *w0 = &ws[0]; DpMachine *wm0 = w0->m; uint32_t lim = rom_size < 0x400000u ? (uint32_t)rom_size : 0x400000u;
        uint8_t *okp = lim > 0x204 ? calloc(lim / 2 + 2, 1) : NULL;
        if (okp) {
            for (uint32_t a = 0x200; a + 4 <= lim; a += 2) {
                uint32_t v = dp_be(wm0, a, 4);
                if (v >= 0x200 && v < lim && !(v & 1u) && wm0->rom_index(wm0, v) >= 0) {
                    unsigned pw = (unsigned)dp_be(wm0, v - 2, 2);
                    okp[a / 2] = MEMO(plausible, 0) || pw == 0x4E75 || pw == 0x4E73 || pw == 0x4E77 || (pw & 0xFF00u) == 0x6000u || pw == 0x4EF9 || pw == 0x4EFA || pw == 0x4EF8 || (pw & 0xFFF8u) == 0x4ED0u;
                }
            }
            for (unsigned stride = 6; stride <= 10; stride += 2)
                for (uint32_t a = 0x200; a + 4 <= lim; a += 2) {
                    if (!okp[a / 2] || (a >= 0x200 + stride && okp[(a - stride) / 2])) continue;   // only at the start of a run
                    unsigned n = 0;
                    for (uint32_t t = a; t + 4 <= lim && okp[t / 2]; t += stride) n++;
                    if (n < 4) continue;
                    for (unsigned i = 0; i < n; i++) {
                        uint32_t t = a + i * stride;
                        uint32_t tv = dp_be(wm0, t, 4);
                        closure_walk_untrusted(&w0->loc, wm0, m->isa, tv, w0->regwalk); w0->loc.closure_ptr_stores++;
                    }
                }
            free(okp);
        }
    }
#undef MEMO
    free(chain_memo);

    // B11 (relative tables): `lea table(pc),An ... adda.l Dn,An ; jmp/jsr (An)` — the table holds signed 16-bit offsets from its
    // own start (the `move.w -2(a1,d0.w),d0 ; adda.l d0,a1 ; jmp (a1)` dispatcher).  A `lea d16(pc),An` followed within 24
    // bytes by `jmp (An)` / `jsr (An)` gives the table base; consecutive words whose base+offset lands right after a terminator
    // (at least 3 of them) are walked as untrusted entries.  Provisional, never "executed".
    if (ok && !cfg->no_closure && m->isa->code_ptr_store && ws[0].regwalk) {
        Worker *w0 = &ws[0]; DpMachine *wm0 = w0->m; uint32_t lim = rom_size < 0x400000u ? (uint32_t)rom_size : 0x400000u;
        for (uint32_t a = 0x200; a + 4 <= lim; a += 2) {
            unsigned op = (unsigned)(wm0->fetch(wm0, a) << 8 | wm0->fetch(wm0, a + 1));
            if ((op & 0xF1FFu) != 0x41FAu) continue;   // lea d16(pc),An
            unsigned an = (op >> 9) & 7u; int jmp = 0;
            uint32_t from = a + 4;
            for (unsigned hop = 0; hop < 2 && !jmp; hop++) {   // the lea may hand over to a shared dispatcher by `jmp d16(pc)` / `bra.w` (SoR $25B8 -> $25A4: move.w (a1,d0.w),d0 ; jmp (a1,d0.w))
                for (uint32_t k = from; k < from + 24 && k + 2 <= lim; k += 2) {
                    unsigned w = (unsigned)(wm0->fetch(wm0, k) << 8 | wm0->fetch(wm0, k + 1));
                    if (w == (0x4ED0u | an) || w == (0x4E90u | an) || w == (0x4EF0u | an) || w == (0x4EB0u | an)) { jmp = 1; break; }
                }
                if (jmp) break;
                unsigned h = (unsigned)(wm0->fetch(wm0, from) << 8 | wm0->fetch(wm0, from + 1));
                if (h != 0x4EFAu && h != 0x6000u) break;
                int16_t hd = (int16_t)(wm0->fetch(wm0, from + 2) << 8 | wm0->fetch(wm0, from + 3));
                uint32_t nt = (uint32_t)((int32_t)from + 2 + hd);
                if (nt < 0x200 || nt + 24 > lim || (nt & 1u)) break;
                from = nt;
            }
            if (!jmp) continue;
            int16_t d = (int16_t)(wm0->fetch(wm0, a + 2) << 8 | wm0->fetch(wm0, a + 3));
            uint32_t base = (uint32_t)((int32_t)a + 2 + d);
            if (base < 0x200 || base + 6 > lim || (base & 1u)) continue;
            uint32_t tg[64]; unsigned n = 0, minv = 0xFFFFFFFFu;   // the table ends where its lowest target starts
            for (uint32_t t = base; t + 2 <= lim && n < 64 && t < minv; t += 2) {
                int16_t o = (int16_t)(wm0->fetch(wm0, t) << 8 | wm0->fetch(wm0, t + 1));
                uint32_t v = (uint32_t)((int32_t)base + o);
                if (o <= 0 || v < 0x200 || v >= lim || (v & 1u) || wm0->rom_index(wm0, v) < 0 || !(chain_short(wm0, m->isa, v) || chain_stub(wm0, m->isa, v) || chain_legal(wm0, m->isa, v))) break;
                if (v < minv) minv = v;
                tg[n++] = v;
            }
            if (n < 2 || (n < 3 && minv != base + 2u * n)) continue;   // a clean table (ends exactly at its lowest target) may be short
            for (unsigned i = 0; i < n; i++) { closure_walk_untrusted(&w0->loc, wm0, m->isa, tg[i], w0->regwalk); w0->loc.closure_ptr_stores++; }
        }
    }

    // static analysis of a linear image (DpIsa.static_roots): prologues and pointer words as untrusted entries
    if (ok && !cfg->no_closure && !cfg->observe && m->isa->static_roots && m->linear && cfg->rom_image && ws[0].regwalk) {
        size_t n = rom_size < cfg->rom_image_size ? rom_size : cfg->rom_image_size;
        if (cfg->rom_loaded && n > cfg->rom_loaded) n = cfg->rom_loaded;
        size_t max = n / 4 + 1;
        uint32_t *roots = malloc(max * sizeof *roots);
        if (roots) {
            size_t c = m->isa->static_roots(cfg->rom_image, n, m->code_base, roots, max);
            Worker *w0 = &ws[0];
            for (size_t i = 0; i < c; i++)
                if (w0->m->rom_index(w0->m, roots[i]) >= 0) { closure_walk_untrusted(&w0->loc, w0->m, m->isa, roots[i], w0->regwalk); w0->loc.static_roots++; }
            free(roots);
        }
    }

    if (ok) {
        // every worker observes its own machine; the start state is the main one's
        if (cfg->from_state && *cfg->from_state) {   // --from-state: the exploration starts from a saved machine state (a movie snapshot)
            const char *why = cfg->pad_file ? core_state_refusal(m, cfg->from_state) : NULL;
            if (why) { fprintf(stderr, "deepeel: --from-state %s: not a state of this machine: %s\n", cfg->from_state, why); ok = 0; goto cleanup; }
            if (!core_load_state(m, cfg->from_state)) { fprintf(stderr, "deepeel: --from-state %s: not a state%s of this machine\n", cfg->from_state, m->shot_load ? " nor a shot" : ""); ok = 0; goto cleanup; }
            if (cfg->resave) {   // a conversion only: no exploration, and the state directory is left as it was
                core_snapshot(m, cfg->resave);
                exit(0);
            } else fprintf(stderr, "deepeel: exploring from state %s\n", cfg->from_state);
        }
        uint8_t *start = dp_state_alloc(sh.sbytes);
        m->save(m, start);
        uint32_t start_pc = m->pc(m);
        sh.q = NULL;
    if (cfg->state_dir && cfg->resume) {   // the coverage proved by previous runs is OR-ed back: a resumed report never knows less
        char cp[600]; snprintf(cp, sizeof cp, "%s/coverage.bin", cfg->state_dir);
        FILE *cf = dp_zopen(cp, "rb");
        if (cf) {
            uint32_t hd[2];
            if (fread(hd, 4, 2, cf) == 2 && hd[0] == 0x31564F43u && hd[1] == rom_size) {
                uint8_t *buf = malloc(rom_size ? rom_size : 1);
                if (buf && fread(buf, 1, rom_size, cf) == rom_size) {
                    size_t n = 0;
                    for (size_t i = 0; i < rom_size; i++) { if (buf[i] & ~out->flags[i]) n++; out->flags[i] |= buf[i]; }
                    fprintf(stderr, "deepeel: resumed coverage map (%zu bytes added)\n", n);
                    // Full checkpoints and compact campaign seeds share the same
                    // tagged sections. Read each once, even on compressed streams.
                    size_t got;
                    while ((got = fread(hd, 1, sizeof hd, cf)) != 0) {
                        if (got != sizeof hd || hd[1] != rom_size) {
                            fprintf(stderr, "deepeel: invalid coverage section header\n");
                            break;
                        }
                        const uint32_t tag = hd[0];
                        const int words = tag == 0x31524353u || tag == 0x31544948u || tag == 0x31544448u;
                        size_t width = words ? sizeof(uint32_t) : 1;
                        int retain = tag == 0x31544948u || tag == 0x31464E49u ||
                                     tag == 0x31565250u || tag == 0x31545344u;
                        void *data = words || retain ? calloc(rom_size, width) : buf;
                        if (!data || fread(data, width, rom_size, cf) != rom_size) {
                            if (data != buf) free(data);
                            fprintf(stderr, "deepeel: incomplete coverage section %08x\n", tag);
                            break;
                        }
                        switch (tag) {
                        case 0x31524353u: // SCR1
                            for (size_t i = 0; i < rom_size; i++) out->src_flags[i] |= ((uint32_t *)data)[i];
                            free(data);
                            fprintf(stderr, "deepeel: resumed coverage sources\n");
                            break;
                        case 0x31524F41u:
                            memcpy(out->first_actor, buf, rom_size);
                            fprintf(stderr, "deepeel: resumed first-cover actors\n");
                            break;
                        case 0x31544948u: free(sv_hits); sv_hits = data; break;
                        case 0x31464E49u: free(sv_inf); sv_inf = data; break;
                        case 0x31565250u: free(sv_prov); sv_prov = data; break;
                        case 0x31545344u: free(sv_dest); sv_dest = data; break;
                        case COV_ONE_TEST:
                            for (size_t i = 0; i < rom_size; i++) if (buf[i]) out->src_flags[i] |= SRC_ONE_TEST;
                            break;
                        case 0x314E4957u: // WIN1
                            if (out->win) for (size_t i = 0; i < rom_size; i++) out->win[i] |= buf[i];
                            break;
                        case 0x3154504Au: // JPT1
                        case 0x31444F4Du: { // MOD1
                            uint8_t *to = tag == 0x3154504Au ? out->jtent : out->isa_mode;
                            if (to) for (size_t i = 0; i < rom_size; i++) if (!to[i]) to[i] = buf[i];
                            break;
                        }
                        }
                    }
                    if (sv_hits) fprintf(stderr, "deepeel: resumed execution hits (the heat)\n");
                    if (sv_inf) fprintf(stderr, "deepeel: resumed inferred classes\n");
                    if (sv_prov) fprintf(stderr, "deepeel: resumed probable-code marks\n");
                    if (sv_dest) fprintf(stderr, "deepeel: resumed typed destinations\n");
                }
                free(buf);
            }
            fclose(cf);
        }
    }
    if (cfg->state_dir && cfg->resume) {   // cells already archived by previous runs are not archived again
        char kp[600]; snprintf(kp, sizeof kp, "%s/cells.bin", cfg->state_dir);
        FILE *kf = fopen(kp, "rb");
        if (kf) { uint64_t k; while (fread(&k, sizeof k, 1, kf) == 1) cell_insert(&sh, k); fclose(kf); }
        if (sh.celln && cfg->unbounded)
            fprintf(stderr, "deepeel: resumed %zu archived cells; heuristic pruning remains disabled under --unbounded\n", sh.celln);
    }
    if (cfg->state_dir && cfg->resume) {   // discovery order: the earliest step at which each ROM byte was ever covered
        char dp[600]; snprintf(dp, sizeof dp, "%s/disc.bin", cfg->state_dir);
        FILE *df = fopen(dp, "rb");
        if (df) {
            uint32_t hd[2];
            if (fread(hd, 4, 2, df) == 2 && hd[0] == 0x31435344u && hd[1] == rom_size) {
                uint64_t *buf = malloc((rom_size ? rom_size : 1) * sizeof *buf);
                if (buf && fread(buf, sizeof *buf, rom_size, df) == rom_size) {
                    size_t n = 0;
                    for (size_t i = 0; i < rom_size; i++) if (buf[i] && (!out->first_seen[i] || buf[i] < out->first_seen[i])) { out->first_seen[i] = buf[i]; n++; }
                    fprintf(stderr, "deepeel: resumed discovery log (%zu entries)\n", n);
                }
                free(buf);
            }
            fclose(df);
        }
    }
    if (cfg->cov_hits_path && *cfg->cov_hits_path) {   // --cov-hits: the heat of another campaign (or this one's own export), never lowered
        FILE *hf = fopen(cfg->cov_hits_path, "r");
        if (!hf) perror("deepeel: --cov-hits");
        else {
            char hl[128];
            size_t n = 0;
            while (fgets(hl, sizeof hl, hf)) {
                if (hl[0] == '#' || hl[0] == '\n' || dp_cov_line_is_ram(hl)) continue;
                unsigned bank = 0, off = 0, flags = 0, hits = 0;
                if (sscanf(hl, "%x %x %x %u", &bank, &off, &flags, &hits) < 4 || !hits) continue;
                if ((off >= 0x4000u) != (bank != 0)) continue;   // the v1 geometry
                size_t idx = ((size_t)bank << 14) | (off & 0x3fffu);
                if (idx >= rom_size) continue;
                if (hits > out->hits[idx]) { out->hits[idx] = hits; n++; }
            }
            fclose(hf);
            fprintf(stderr, "deepeel: --cov-hits: %zu execution-hit maxima loaded\n", n);
        }
    }
    if (cfg->state_dir && cfg->resume) {   // states left pending by a previous run (same machine state size)
        char fp[600]; snprintf(fp, sizeof fp, "%s/frontier.bin", cfg->state_dir);
        if (!frontier_load(&sh, fp, out)) { free(start); ok = 0; goto cleanup; }
        char ep[600]; snprintf(ep, sizeof ep, "%s/exact.bin", cfg->state_dir);
        FILE *ef = fopen(ep, "rb");
        if (ef) {   // B5: the exact states of the previous run
            uint64_t hd[2];
            if (fread(hd, sizeof *hd, 2, ef) == 2 && hd[0] == 0x3143455845504445ull)
                for (uint64_t i = 0, k; i < hd[1] && fread(&k, sizeof k, 1, ef) == 1; i++) keyset_insert(&sh.exactset, &sh.exactcap, &sh.exactn, k);
            if (sh.exactn) fprintf(stderr, "deepeel: resumed %zu exact states for the dedup set\n", sh.exactn);   // the acceleration must be visible, never implicit
            fclose(ef);
        }
    }
        for (size_t i = 0; i < cfg->n_seeds; i++) {
            uint8_t *cp = dp_state_alloc(sh.sbytes);
            if (!cp) break;
            memcpy(cp, start, sh.sbytes);
            const DpSeedRegs *sr = cfg->seed_regs ? &cfg->seed_regs[i] : NULL;
            int prep = 0;
            if (cfg->seed_banks && cfg->seed_banks[i] != 0xFFFF) {   // bank 0 included: the reset view is not assumed; 0xFFFF: the current mapping
                if (m->bank_view) {
                    if (!prep) m->load(m, start);
                    if (m->bank_view(m, cfg->seed_banks[i])) prep = 1;
                    else out->seed_banks_absent++;     // this board cannot show the block
                } else out->seed_banks_absent++;       // no mapper control on this machine
            }
            if (sr && (sr->a != 0xFF || sr->sp != 0xFFFF)) {
                if (m->seed_regs) {
                    if (!prep) m->load(m, start);
                    m->seed_regs(m, sr->a, sr->sp);
                    prep = 1;
                } else out->seed_regs_absent++;   // requested but unsupported: never silent
            }
            if (prep) { m->save(m, cp); m->load(m, start); }
            queue_push(&sh, m, (Pending){ cp, cfg->seeds[i], DP_FORCED_SUSPECT, 0, 0, 1, 0, prep ? DP_SRC_SEEDRAM : 0 });
            out->seeded++;
        }
        if (cfg->cov_transfer_rom && *cfg->cov_transfer_rom && cfg->cov_transfer_cov && *cfg->cov_transfer_cov) {
            // --cov-transfer (generic): the other revision's coverage replayed as
            // forced-path seeds at the same compact index where the four-byte
            // instruction windows match byte for byte.  Nothing is marked known by
            // the transfer itself: this ROM proves its own bytes by running them.
            uint32_t *tpcs = NULL; uint16_t *tbks = NULL;
            uint64_t tlines = 0, tmatched = 0;
            size_t tn = dp_core_transfer_seeds(cfg->rom_image ? cfg->rom_image : NULL, rom_size,
                                               cfg->cov_transfer_rom, cfg->cov_transfer_cov, &tpcs, &tbks, &tlines, &tmatched);
            if (tn && cfg->rom_image) {
                for (size_t i = 0; i < tn; i++) {
                    uint8_t *cp = dp_state_alloc(sh.sbytes);
                    if (!cp) break;
                    memcpy(cp, start, sh.sbytes);
                    int prep = 0;
                    if (m->bank_view) {
                        if (m->bank_view(m, tbks[i])) prep = 1;
                        else out->seed_banks_absent++;
                    } else if (tbks[i] != 0 && tbks[i] != 0xFFFF) out->seed_banks_absent++;
                    if (prep) { m->save(m, cp); m->load(m, start); }
                    queue_push(&sh, m, (Pending){ cp, tpcs[i], DP_FORCED_SUSPECT, 0, 0, 1, 0, prep ? DP_SRC_SEEDRAM : 0 });
                    out->seeded++;
                }
                fprintf(stderr, "deepeel: --cov-transfer: %llu of %llu coverage lines byte-identical — %zu seeds queued\n",
                        (unsigned long long)tmatched, (unsigned long long)tlines, tn);
            }
            free(tpcs); free(tbks);
        }
        // the platform registry's RST/IRQ vector entries as forced starts (the
        // legacy engines' vector seeding, G1, mutualized): a vector cell's
        // handler address is read through the machine; an entry whose bytes are
        // pure padding is skipped, every seed is counted
        if (!cfg->no_vectors) {
            uint32_t vp[DP_ENTRIES_MAX]; unsigned nv = platform_entries(m, 0, vp);
            for (unsigned i = 0; i < nv; i++) {
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, vp[i], 1, 0, 0, 1, 1 });
                out->vector_seeds++;
            }
        }
        // the natural path goes last: it is the first one taken
        {   // a copy: the queue may repack and free what it is given, and the sessions below still start from `start`
            uint8_t *cp = dp_state_alloc(sh.sbytes);
            if (cp) { memcpy(cp, start, sh.sbytes); ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, 0 }); }
        }
        if (m->vector_seeds && !cfg->no_vectors && !getenv("DP_NO_VSEED")) {   // wide-address vector tables (68000): every handler is a forced start, queued after the natural path so they run first (cheap, and starved otherwise)
            uint32_t vp[64]; unsigned nv = m->vector_seeds(m, vp, 64);
            for (unsigned i = 0; i < nv; i++) {
                if (vp[i] == start_pc) continue;   // the entry point is the natural path itself
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, vp[i], 1, 0, 0, 1, 1 });
                out->vector_seeds++;
            }
        }
        // technique 3: start states whose RAM range already holds a plausible valid save
        uint32_t sd_lo = cfg->seed_lo, sd_hi = cfg->seed_hi; unsigned sd_n = cfg->seed_n; uint8_t sd_v[8];
        memcpy(sd_v, cfg->seed_vals, sizeof sd_v);
        if (!sd_n && !cfg->no_auto_seed && m->save_ram_len) {   // B10: the cart-RAM window with the default patterns
            static const uint8_t d[4] = {0x00, 0xFF, 0x55, 0xAA};
            sd_lo = m->save_ram_base; sd_hi = m->save_ram_base + m->save_ram_len - 1; sd_n = 4; memcpy(sd_v, d, 4);
        }
        if (m->poke && sd_n && sd_hi >= sd_lo) {
            for (unsigned v = 0; v < sd_n; v++) {
                m->load(m, start);
                if (!cfg->seed_n && m->save_ram_en) m->poke(m, m->save_ram_en_addr, m->save_ram_en_val);   // the machine's cart-RAM enable
                for (uint32_t a = sd_lo; a <= sd_hi; a++) m->poke(m, a, sd_v[v]);
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                m->save(m, cp);
                ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, 0 });
                out->seeded_ram++;
            }
            m->load(m, start);
        }
        // held-pad sessions: copies of the power-on state, one per pad mask; they run
        // after the natural path (queue is LIFO-picked from the back) and fork like any path
        if (m->set_input && !cfg->no_sessions) {
            static const uint32_t masks[16] = {0x10, 0x20, 0x01, 0x02, 0x04, 0x08, 0x30, 0x11, 0x21, 0x14,
                                               0x18, 0x24, 0x28, 0x3F, 0x40, 0x15};   // 0x40: Start
            unsigned n = cfg->sessions ? cfg->sessions : 16;
            if (n > 16) n = 16;
            for (unsigned i = 0; i < n; i++) {
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, masks[i] + 1 });
                out->sessions++;
            }
        }
        if (cfg->scouts) {
            scout_starts(&sh, m, cfg->scouts);
        }
        // generic long sessions from power-on (need a frame counter): attract (no input) and play (pad epochs)
        if (m->frame) {
            unsigned na = cfg->attract_frames && !cfg->no_start_attract ? 1 : 0, np = (m->set_input && cfg->play_frames) ? (cfg->play_sessions ? cfg->play_sessions : 1) : 0;
            if (np > 8) np = 8;
            for (unsigned i = 0; i < na + np; i++) {
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, i < na ? SESSION_ATTRACT : SESSION_PLAY + (i - na), 0, 0, DP_SRC_SESSION });
            }
        }
        if (m->frame && m->set_input) {   // --random N: seeded random-pad runs from the start state (each ends on stagnation or its frame cap)
            for (unsigned i = 0; i < cfg->random_runs; i++) {
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, SESSION_PLAY + 32u + ((cfg->random_first + i) & 0x3Fu), 0, 0, DP_SRC_SESSION });
            }
        }
        // technique 9 (TAS form): the movie from power-on, unshifted and shifted by 1..3 frames
        if (m->frame && m->set_input && (cfg->tas_masks || cfg->tas_masks32) && cfg->tas_frames && !cfg->random_movie) {
            static const int order[6] = {-3, -2, -1, 1, 2, 3};
            for (int i = 6; i < 7; i++) {
                int sh_ = i < 6 ? order[i] : 0;
                uint8_t *cp = dp_state_alloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                ram_push(&sh, NULL, (Pending){ cp, start_pc, 0, 0, TAS_INPUT + 3 + sh_ });
            }
        }
        if (m->frame && m->set_input && (cfg->tas_masks || cfg->tas_masks32) && cfg->tas_frames && !cfg->no_tas_jitter) {
            sh.tas_start = dp_state_alloc(sh.sbytes);
            if (sh.tas_start) { const uint8_t *whole = state_full(&sh, &sh.q[sh.qn - 1], sh.tas_start); if (whole != sh.tas_start) memcpy(sh.tas_start, whole, sh.sbytes); sh.tas_pc = start_pc; sh.tas_shifts_left = 1; }
        }
        free(start);
        if (cfg->observe) {   // --observe: only the sessions (movie, attract, random) run
            size_t k = 0;
            for (size_t i = 0; i < sh.qn; i++) if (sh.q[i].input >= SESSION_ATTRACT) sh.q[k++] = sh.q[i]; else free(sh.q[i].state);
            sh.qn = k; sh.qbytes = 0;
            for (size_t i = 0; i < k; i++) if (sh.q[i].state) sh.qbytes += sh.q[i].packed ? sh.q[i].packed : sh.sbytes;
        }
        // clones start from power-on, the same state the main machine saved
        for (unsigned i = 1; i < started; i++) pthread_create(&ws[i].th, NULL, worker_main, &ws[i]);
        pthread_t mon, ctl, lim; int has_mon = 0, has_ctl = 0, has_lim = 0;
        if ((cfg->max_secs || cfg->stall_secs) && pthread_create(&lim, NULL, limits_main, &sh) == 0) has_lim = 1;
        if (cfg->adaptive && started > 1 && pthread_create(&ctl, NULL, controller_main, &sh) == 0) has_ctl = 1;
        if (cfg->progress_secs && pthread_create(&mon, NULL, monitor_main, &sh) == 0) has_mon = 1;
        worker_main(&ws[0]);
        for (unsigned i = 1; i < started; i++) pthread_join(ws[i].th, NULL);
        __atomic_store_n(&sh.stop_monitor, 1, __ATOMIC_RELAXED);
        if (has_mon) pthread_join(mon, NULL);
        if (has_ctl) pthread_join(ctl, NULL);
        if (has_lim) pthread_join(lim, NULL);
        out->halted = (unsigned)sh.halt;
    }

cleanup:
    dp_dsy_close(&sh.dsy);
    if (sh.pcf) { g_bus_f = NULL; fclose(sh.pcf); sh.pcf = NULL; }
    if (ok && cfg->dsy_aligned && !sh.dsy_last && !sh.dsy_failed)
        fprintf(stderr, "deepeel: no TAS frames captured in %s\n", cfg->dsy_path);
    if (sh.dsy_failed || (cfg->dsy_aligned && !sh.dsy_last)) ok = 0;
    free(sh.tas_start);
    if (cfg->hooks && cfg->hooks->finish && out->flags) cfg->hooks->finish(cfg->hooks->user, out);
    if (!cfg->no_infer || !cfg->no_spec) core_phase(cfg, "static", sh.rnd_done, sh.qn);
    if (!cfg->no_closure && out->flags && cfg->rom_image && m->isa) static_proof(out, m, cfg);
    if (!cfg->no_infer && out->flags && cfg->rom_image && m->isa) infer_static(out, m, cfg);
    type_streams(out);
    if (cfg->rom_known && out->flags) {   // the format of the file a byte belongs to beats a guess, never an observation
        if (!out->inferred) out->inferred = calloc(rom_size ? rom_size : 1, 1);
        const uint8_t any = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_COPIED | DP_CORE_COMPRESSED | DP_CORE_DATA | DP_CORE_STATIC;
        for (size_t i = 0; i < rom_size && i < cfg->rom_image_size; i++) {
            if (!cfg->rom_known[i]) continue;
            if (out->inferred && !(out->flags[i] & any)) out->inferred[i] = cfg->rom_known[i];
            else if (!out->dest[i]) out->dest[i] = dp_map_class_dest(cfg->rom_known[i]);
        }
    }
    if (!cfg->no_spec && m->bank_shift == 14 && m->isa && out->flags) speculative_gaps(out, m->isa, cfg, m, 0x4000u);
    else if (!cfg->no_spec && m->page_shift && m->isa && out->flags) speculative_gaps_pages(out, m->isa, cfg, m);
    else if (!cfg->no_spec && m->linear && m->isa && out->flags && cfg->rom_image && cfg->rom_image_size) {   // B8 on a linear ROM: one window covering the image
        unsigned lw = 1; while (lw < cfg->rom_image_size && lw < (1u << 30)) lw <<= 1;
        speculative_gaps(out, m->isa, cfg, m, lw);
    }
    if (sv_inf && !out->inferred) out->inferred = calloc(rom_size ? rom_size : 1, 1);
    if (sv_inf || sv_prov || sv_dest || sv_hits) {   // the reloaded products fill what this pass left unknown: never less
        for (size_t i = 0; i < rom_size; i++) {
            if (sv_inf && out->inferred && !out->inferred[i]) out->inferred[i] = sv_inf[i];
            if (sv_prov && !out->prov[i]) out->prov[i] = sv_prov[i];
            if (sv_dest && !out->dest[i]) out->dest[i] = sv_dest[i];
            if (sv_hits && sv_hits[i] > out->hits[i]) out->hits[i] = sv_hits[i];
        }
        free(sv_hits); free(sv_inf); free(sv_prov); free(sv_dest);
        sv_hits = NULL; sv_inf = sv_prov = sv_dest = NULL;
    }
    drop_inner_starts(out, m, cfg);   // after every static and speculative pass, and the reloaded products
    for (unsigned i = 0; i < started; i++) {
        DpCoreResult *l = &ws[i].loc;
        out->paths += l->paths; out->forks += l->forks;
        out->cooperative_yields += l->cooperative_yields;
        out->sat_total += l->sat_total; out->sat_path += l->sat_path; out->sat_loop += l->sat_loop;
        out->dispatch_forks += l->dispatch_forks; out->attract_paths += l->attract_paths; out->play_paths += l->play_paths; out->play_epochs += l->play_epochs; out->session_frames += l->session_frames; out->session_steps += l->session_steps; out->session_stalls += l->session_stalls; out->hot_stops += l->hot_stops; out->ram_mutated += l->ram_mutated;
        out->sat_site += l->sat_site; out->fork_postponed += l->fork_postponed;
        out->pruned_covered += l->pruned_covered; out->copy_bytes += l->copy_bytes;
        out->copy_forced += l->copy_forced; out->forced_ram_cuts += l->forced_ram_cuts;
        out->nonsense_pc += l->nonsense_pc; out->nonsense_sp += l->nonsense_sp; out->pad_cuts += l->pad_cuts; out->trap_cuts += l->trap_cuts; out->slide_cuts += l->slide_cuts; out->data_cuts += l->data_cuts; out->depth_cut += l->depth_cut; out->pad_unmarked += l->pad_unmarked;
        out->taint_cut_indirect += l->taint_cut_indirect; out->taint_cut_ret += l->taint_cut_ret;
        out->novelty_picks += l->novelty_picks; out->closure_stopped_data += l->closure_stopped_data; out->closure_ptr_stores += l->closure_ptr_stores; out->static_roots += l->static_roots; out->closure_entry_refused += l->closure_entry_refused; out->closure_stack_invalidations += l->closure_stack_invalidations; out->closure_unresolved += l->closure_unresolved; out->closure_stack_dropped += l->closure_stack_dropped; out->site_scored_picks += l->site_scored_picks; out->learned_sigs += l->learned_sigs; out->solved_forks += l->solved_forks; out->promoted_forced += l->promoted_forced; out->solve_tries += l->solve_tries; out->rng_forks += l->rng_forks; out->option_forks += l->option_forks; out->index_replays += l->index_replays; out->compressed_bytes += l->compressed_bytes; out->decompress_runs += l->decompress_runs; out->cells += l->cells; out->closure_roots += l->closure_roots; out->closure_bank_sims += l->closure_bank_sims; out->closure_bytes += l->closure_bytes; out->closure_capped += l->closure_capped; out->closure_stack_dropped += l->closure_stack_dropped; out->pending_dropped += l->pending_dropped; out->deferred += l->deferred; out->state_repeats += l->state_repeats; out->probe_ctx_sat += l->probe_ctx_sat; out->probe_rearms += l->probe_rearms; out->bank_forks += l->bank_forks; out->tas_ckpts += l->tas_ckpts; out->sess_ckpts += l->sess_ckpts; out->ckpt_bursts += l->ckpt_bursts; out->epoch_forks += l->epoch_forks; out->live_seeds += l->live_seeds; out->imm_refs += l->imm_refs; out->held_stops += l->held_stops; out->bank_fork_sat += l->bank_fork_sat; out->closure_jp_tables += l->closure_jp_tables; out->closure_jp_entries += l->closure_jp_entries; out->prov_data_bytes += l->prov_data_bytes; out->event_probes += l->event_probes; out->event_probe_sites += l->event_probe_sites; out->event_probe_arms += l->event_probe_arms; out->irq_forks += l->irq_forks; out->jitter_forks += l->jitter_forks; out->cell_pruned += l->cell_pruned; out->closure_rets += l->closure_rets; out->proj_pruned += l->proj_pruned; out->novelty_new_bytes += l->novelty_new_bytes; out->plain_new_bytes += l->plain_new_bytes; out->hook_vetoed += l->hook_vetoed; out->tas_paths += l->tas_paths;
        out->exec_outside += l->exec_outside; out->exec_wram_rom += l->exec_wram_rom; dp_ramarch_merge(&out->ra, &l->ra);
        for (size_t ti = 0; ti < l->cov_tokens_n; ti++) { const DpCovToken *t = &l->cov_tokens[ti]; dp_cov_token_add(out, t->rom, t->addr, t->ctx, t->entered); }
        out->closure_reg_roots += l->closure_reg_roots; out->closure_reg_seed_sat += l->closure_reg_seed_sat; out->closure_reg_set_sat += l->closure_reg_set_sat;
        out->closure_reg_indirect += l->closure_reg_indirect; out->closure_reg_indirect_sat += l->closure_reg_indirect_sat; out->closure_reg_miss += l->closure_reg_miss;
        out->closure_reg_stackrets += l->closure_reg_stackrets;
        free(l->cov_tokens); l->cov_tokens = NULL; free(l->cov_token_index); l->cov_token_index = NULL;
        free(l->jp_seen); l->jp_seen = NULL; free(ws[i].visits); free(ws[i].wsnap); free(ws[i].loadscratch); free(ws[i].winmemo); free(ws[i].capped); free(ws[i].stamp); free(ws[i].pcache); free(ws[i].ckm_ri); free(ws[i].ckm_ep); free(ws[i].ckm_ck); free(ws[i].ckspent);
        if (ws[i].cobs.org) { free(ws[i].cobs.org->cell); free(ws[i].cobs.org); }
        if (ws[i].regwalk) { free(ws[i].regwalk->set); free(ws[i].regwalk->site_seeds); free(ws[i].regwalk->ind_vals); free(ws[i].regwalk->provd); free(ws[i].regwalk); }
        if (i && ws[i].m && ws[i].m->close) ws[i].m->close(ws[i].m);
    }
    out->steps = sh.steps;   // session steps are reported separately
    out->spool_left = sh.spool_n; out->spooled = sh.spool_total;
    // Do not publish any new state after detecting an unreadable spool: even
    // later reads could return holes after a subsequent append extended it.
    if (sh.spool_read_failed || sh.checkpoint_failed) ok = 0;
    int lost = 0;   // a resume file that could not be written: the previous one stays, and the run fails
    if (ok && cfg->state_dir && sh.celln && !cfg->lean_state) {   // archived (target, RAM) cells for --resume
        char kp[600]; snprintf(kp, sizeof kp, "%s/cells.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *kf = state_open(kp);
        if (kf) for (size_t i = 0; i < sh.cellcap; i++) if (sh.cellset[i]) fwrite(&sh.cellset[i], sizeof sh.cellset[i], 1, kf);
        lost |= !state_commit(kf, kp);
    }
    if (ok && cfg->state_dir && !cfg->lean_state) {   // discovery log for --resume
        char dp[600]; snprintf(dp, sizeof dp, "%s/disc.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *df = state_open(dp);
        if (df) { uint32_t hd[2] = { 0x31435344u, (uint32_t)rom_size }; fwrite(hd, 4, 2, df); fwrite(out->first_seen, sizeof *out->first_seen, rom_size, df); }
        lost |= !state_commit(df, dp);
    }
    if (ok && cfg->state_dir) {   // coverage map for --resume
        char cp[600]; snprintf(cp, sizeof cp, "%s/coverage.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *cf = dp_zopen(cp, "wb");
        if (cf) {
            uint32_t hd[2] = { 0x31564F43u, (uint32_t)rom_size };
            uint32_t ext[2] = { 0x31524353u, (uint32_t)rom_size };
            fwrite(hd, 4, 2, cf); fwrite(out->flags, 1, rom_size, cf);
            if (!cfg->lean_state) {
                fwrite(ext, sizeof *ext, 2, cf); fwrite(out->src_flags, sizeof *out->src_flags, rom_size, cf);
                uint32_t act[2] = { 0x31524F41u, (uint32_t)rom_size };   // P13/A9: "AOR1", the first-cover actor per byte
                fwrite(act, sizeof *act, 2, cf); fwrite(out->first_actor, 1, rom_size, cf);   // appended: an older resume still reads the first three sections
                // the classification products of THIS run, appended the same way: the execution hits (the heat), the inferred classes,
                // the probable-code walks, the typed data destinations: a later resume re-exports the same map without re-exploring
                if (!out->inferred) out->inferred = calloc(rom_size ? rom_size : 1, 1);
            } else if (!out->inferred) out->inferred = calloc(rom_size ? rom_size : 1, 1);
            // a campaign child (--lean-state) is merged then deleted: its supervisor reads only these sections
            uint32_t hs[2] = { 0x31544948u, (uint32_t)rom_size };   // "HIT1": the heat, also for a lean child (the campaign map is drawn from them)
            fwrite(hs, sizeof *hs, 2, cf); fwrite(out->hits, sizeof *out->hits, rom_size, cf);
            uint32_t ds[2] = { 0x31544448u, (uint32_t)rom_size };   // "HDT1": the data heat, natural reads per ROM byte
            fwrite(ds, sizeof *ds, 2, cf); fwrite(out->data_hits, sizeof *out->data_hits, rom_size, cf);
            uint32_t isec[2] = { 0x31464E49u, (uint32_t)rom_size };   // "INF1"
            fwrite(isec, sizeof *isec, 2, cf); fwrite(out->inferred, 1, rom_size, cf);
            uint32_t psec[2] = { 0x31565250u, (uint32_t)rom_size };   // "PRV1"
            fwrite(psec, sizeof *psec, 2, cf); fwrite(out->prov, 1, rom_size, cf);
            uint32_t dsec[2] = { 0x31545344u, (uint32_t)rom_size };   // "DST1"
            if (!cfg->lean_state) { fwrite(dsec, sizeof *dsec, 2, cf); fwrite(out->dest, 1, rom_size, cf); }
            uint32_t jsec[2] = { 0x3154504Au, (uint32_t)rom_size };   // "JPT1"
            if (out->jtent) { fwrite(jsec, sizeof *jsec, 2, cf); fwrite(out->jtent, 1, rom_size, cf); }
            uint32_t msec[2] = { 0x31444F4Du, (uint32_t)rom_size };   // "MOD1": the instruction set of each instruction head
            if (out->isa_mode) { fwrite(msec, sizeof *msec, 2, cf); fwrite(out->isa_mode, 1, rom_size, cf); }
            uint32_t wsec[2] = { 0x314E4957u, (uint32_t)rom_size };   // "WIN1": the CPU windows each byte was reached at
            if (out->win) { fwrite(wsec, sizeof *wsec, 2, cf); fwrite(out->win, 1, rom_size, cf); }
            uint32_t osec[2] = { COV_ONE_TEST, (uint32_t)rom_size };
            fwrite(osec, sizeof *osec, 2, cf);
            for (size_t i = 0; i < rom_size; i++) fputc((out->src_flags[i] & SRC_ONE_TEST) != 0, cf);
        }
        int bad = !cf || ferror(cf);
        if (cf && fclose(cf)) bad = 1;   // dp_zopen publishes at fclose
        if (bad) {
            fprintf(stderr, "deepeel: cannot write %s\n", cp);
            lost = 1;
        }
    }
    out->exact_states = sh.exactn;
    if (ok && cfg->state_dir && sh.exactn && !cfg->lean_state) {   // B5: exact.bin, the states reached, reloaded by --resume
        char ep[600]; snprintf(ep, sizeof ep, "%s/exact.bin", cfg->state_dir);
        FILE *ef = state_open(ep);
        if (ef) {
            uint64_t hd[2] = { 0x3143455845504445ull, sh.exactn };
            fwrite(hd, sizeof *hd, 2, ef);
            for (size_t i = 0; i < sh.exactcap; i++) if (sh.exactset[i]) fwrite(&sh.exactset[i], sizeof *sh.exactset, 1, ef);
        }
        lost |= !state_commit(ef, ep);
    }
    if (lost) ok = 0;   // the frontier on disk still matches the coverage on disk: not replaced
    out->pending_dropped += sh.spool_dropped;
    if (ok && cfg->state_dir && !cfg->no_frontier) {   // the pending frontier (RAM queue, then the disk spool) for --resume
        char fp[600]; snprintf(fp, sizeof fp, "%s/frontier.bin", cfg->state_dir);
        if (!frontier_save(&sh, fp, out))   // the map and the coverage are complete without it: only an exact resume of the pending states is lost
            fprintf(stderr, "deepeel: the pending frontier was not saved (disk space?); outputs are kept, a resume restarts from the coverage alone\n");
    }
    if (sh.spool_fd >= 0) close(sh.spool_fd);
    if (sh.def_fd1) close(sh.def_fd1 - 1);
    if (m->load_over) m->load_over(m, NULL, NULL, 0, NULL);   // the references go away; the other workers' machines are closed
    for (unsigned r = 0; r < sh.pack_refs; r++) free(sh.pack_ref[r]);
    if (sh.scout_n) fprintf(stderr, "deepeel: --scouts: %u state(s) of the recompiled game, %u start(s) made, %u left\n", sh.scout_n, sh.scout_loaded, sh.scout_left);
    for (unsigned i = 0; i < sh.scout_n; i++) free(sh.scouts[i]);
    free(sh.scouts);
    free(sh.spool_ref); free(sh.def_ref);
    for (size_t i = 0; i < sh.qn; i++) free(sh.q[i].state);
    for (size_t i = 0; i < sh.defn; i++) free(sh.def[i].state);
    free(sh.def);
    free(sh.hot); free(sh.probectx); free(sh.exactset); free(sh.probeset); free(sh.cellset); free(sh.q); free(sh.sites.s); free(sh.fed); free(sh.fedsrc); free(sh.fedprod); free(sh.ramread); free(sh.site_picks); free(sh.site_gain); free(ws);
    return ok;
}

static void core_cli_sigint(int sig) { (void)sig; dp_stop = 1; }

int dp_core_explore_cli(DpMachine *m, size_t rom_size, const DpCoreConfig *cfg,
                        DpCoreResult *out, const char *output_hint) {
    DpCoreConfig local = *cfg;
    char state_path[1024];
    memset(out, 0, sizeof *out);
    if (!local.state_dir && (local.unbounded || local.resume || local.campaign)) {
        const char *base = output_hint && *output_hint ? output_hint : "deepeel-unbounded";
        if (snprintf(state_path, sizeof state_path, "%s.state", base) >= (int)sizeof state_path) {
            fprintf(stderr, "deepeel: kernel state directory path is too long\n"); return 0;
        }
        local.state_dir = state_path;
    }
    if (local.state_dir && local.unbounded) {
        if (mkdir(local.state_dir, 0777) != 0 && errno != EEXIST) {
            perror("deepeel: cannot create kernel state directory"); return 0;
        }
        struct stat st;
        if (stat(local.state_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            fprintf(stderr, "deepeel: kernel state path is not a directory: %s\n", local.state_dir); return 0;
        }
    }
    struct sigaction act = {0}, old;
    act.sa_handler = core_cli_sigint;
    sigemptyset(&act.sa_mask);
    if (sigaction(SIGINT, &act, &old) != 0) { perror("deepeel: cannot install SIGINT handler"); return 0; }
    local.stop_requested = &dp_stop;
    if (local.campaign && !local.max_secs && !local.max_total) local.max_secs = 120;   // the phase-1 bound defaults to two minutes, halt 1
    int ok = dp_core_explore(m, rom_size, &local, out);
    if (ok && local.campaign && out->saved && !dp_stop) {
        // Phase 2 of the validated recipe (Zelda: -31% unknown, +3 024 naturals, +14 348 copy bytes): the
        // same state dir, --resume --unbounded, to SIGINT or exhaustion.  The coverage arrays come back
        // OR-ed from the state dir, so phase 2's report already reads the whole campaign.
        dp_core_report(stderr, "campaign phase 1 (bounded)", out);   // one report per phase, never silent
        DpCoreConfig p2 = local;
        p2.resume = 1; p2.unbounded = 1; p2.campaign = 0;
        p2.max_secs = 0; p2.stall_secs = 0;   // phase 2 is unbounded: the only stops stay exhaustion or SIGINT (the owner's contract)
        DpCoreResult second;
        int ok2 = dp_core_explore(m, rom_size, &p2, &second);
        dp_core_result_free(out);   // the arrays are reloaded from the state dir by phase 2; phase 1's counters stay in its own report
        *out = second;
        if (!ok2) ok = 0;
    }
    if (sigaction(SIGINT, &old, NULL) != 0) { perror("deepeel: cannot restore SIGINT handler"); ok = 0; }
    return ok;
}


