// core.c: generic exploration kernel over DpMachine + DpIsa (see core.h).
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include "desync/screencmp.h"
#include <sys/stat.h>
#include <unistd.h>
#include "core_internal.h"
#include "play_record.h"
#include "state_id.h"
#include "../core/tas_pad.h"
#include "index_probe.h"
#include "flightrec.h"
#include "padding.h"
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
extern void dp_play_audio(const int16_t *stereo, unsigned frames, int mute) __attribute__((weak));   // the hands-on player's own sound
extern void dp_watch_audio(const int16_t *stereo, unsigned frames) __attribute__((weak));   // the sound of the frame about to be published (44.1 kHz stereo)

extern uint32_t dp_pce_trace_clock(void) __attribute__((weak));   // the PCE machine's CPU cycle at the traced instruction (pcemach.c)

#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>


// Coverage token journal: open-addressing set keyed by (rom, addr, context),
// so the v1 writer can name the CPU address and context of every instruction
// head without the recompiler having to guess them.
static uint64_t cov_token_hash(uint32_t rom, uint32_t addr, uint64_t ctx) {
    uint64_t h = (uint64_t)rom * 0x9E3779B97F4A7C15ull ^ (uint64_t)addr * 0xC2B2AE3D27D4EB4Full ^ ctx;
    h ^= h >> 30; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 27; return h;
}
static int cov_token_rehash(DpCoreResult *r, size_t cap) {
    uint32_t *idx = calloc(cap, sizeof *idx);
    if (!idx) return 0;
    for (size_t i = 0; i < r->cov_tokens_n; i++) {
        const DpCovToken *t = &r->cov_tokens[i];
        size_t at = (size_t)cov_token_hash(t->rom, t->addr, t->ctx) & (cap - 1);
        while (idx[at]) at = (at + 1) & (cap - 1);
        idx[at] = (uint32_t)(i + 1);
    }
    free(r->cov_token_index);
    r->cov_token_index = idx;
    r->cov_token_index_cap = cap;
    return 1;
}
void dp_cov_token_add(DpCoreResult *r, uint32_t rom, uint32_t addr, uint64_t ctx, int entered) {
    if (!r || r->cov_tokens_n >= 0xFFFFFFFEu) return;
    if (!r->cov_token_index_cap || (r->cov_tokens_n + 1) * 2 >= r->cov_token_index_cap) {
        size_t cap = r->cov_token_index_cap ? r->cov_token_index_cap * 2 : 1024;
        if (!cov_token_rehash(r, cap)) return;
    }
    size_t at = (size_t)cov_token_hash(rom, addr, ctx) & (r->cov_token_index_cap - 1);
    while (r->cov_token_index[at]) {
        DpCovToken *t = &r->cov_tokens[r->cov_token_index[at] - 1];
        if (t->rom == rom && t->addr == addr && t->ctx == ctx) { t->entered |= entered ? 1 : 0; return; }
        at = (at + 1) & (r->cov_token_index_cap - 1);
    }
    if (r->cov_tokens_n == r->cov_tokens_cap) {
        size_t cap = r->cov_tokens_cap ? r->cov_tokens_cap * 2 : 1024;
        DpCovToken *nt = realloc(r->cov_tokens, cap * sizeof *nt);
        if (!nt) return;
        r->cov_tokens = nt; r->cov_tokens_cap = cap;
    }
    r->cov_tokens[r->cov_tokens_n] = (DpCovToken){ rom, addr, ctx, (uint8_t)(entered ? 1 : 0) };
    r->cov_token_index[at] = (uint32_t)++r->cov_tokens_n;
}

size_t dp_core_sections(const DpCoreResult *r, DpCoreSection *out, size_t cap) {
    size_t n = 0;
    for (size_t i = 0; i < r->rom_size;) {
        if (!(r->flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED))) { i++; continue; }
        DpCoreSection sec = { i, i, 0, 0, 0, 0 };
        for (; i < r->rom_size && (r->flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)); i++) {
            if (r->flags[i] & DP_CORE_NATURAL) sec.natural++;
            else sec.forced++;
            sec.hi = i;
        }
        sec.required = sec.natural > 0;
        if (r->live && r->live_w) {   // union of the pages' RAM-read bitmaps
            for (size_t pg = sec.lo >> 8; pg <= (sec.hi >> 8); pg++)
                for (uint32_t w = 0; w < r->live_w; w++) {
                    uint32_t bits = r->live[pg * r->live_w + w];
                    if (!bits) continue;
                    // count a bit once per section: only the first ROM page that sets it counts it
                    uint32_t seen = 0;
                    for (size_t q = sec.lo >> 8; q < pg; q++) seen |= r->live[q * r->live_w + w];
                    sec.live_pages += (size_t)__builtin_popcount(bits & ~seen);
                }
        }
        if (n < cap) out[n] = sec;
        n++;
    }
    return n;
}

static void (*g_release_cb)(const DpCoreResult *);
void dp_core_live_release(void (*cb)(const DpCoreResult *)) { g_release_cb = cb; }

void dp_core_result_free(DpCoreResult *r) {
    if (g_release_cb) g_release_cb(r);
    dp_ramarch_free(&r->ra);
    dp_ramarch_free(&r->ra_static);
    free(r->flags);
    free(r->starts);
    free(r->prov);
    free(r->jtent); free(r->isa_mode); free(r->dest); free(r->spec); free(r->refs); free(r->page_win); free(r->win); free(r->inferred); free(r->live);
    free(r->cov_tokens); free(r->cov_token_index);
    free(r->src_flags); free(r->reg_slot); free(r->reg_reads); free(r->reg_writes); free(r->reg_vals);
    free(r->first_seen); free(r->first_actor); free(r->hits); free(r->data_hits); free(r->page_reads);
    memset(r, 0, sizeof *r);
}


// the machine state as a file, restartable with --from-state; atomic: a supervisor never reads a half-written one.
// A machine with shots writes `path` as a ".png" (replacing a ".state" suffix)
// A place worth starting runs from shows something: a screen of one single colour, or switched off, is a boot, a load
// or a transition.
static int worth_a_snapshot(DpMachine *m, const DpCoreConfig *cfg) {
    if (!cfg->snap_live) return 1;   // asked for by the campaign (--snap-live)
    if (!m->render) return 1;
    static __thread uint32_t *px;
    if (!px && !(px = malloc(DP_PICTURE_MAX * sizeof *px))) return 1;
    int w = 0, h = 0;
    if (!m->render(m, px, DP_PICTURE_MAX, &w, &h) || w < 1 || h < 1) return 0;
    for (size_t i = 1; i < (size_t)w * (size_t)h; i++) if ((px[i] ^ px[0]) & 0xffffffu) return 1;
    return 0;
}

static int write_snapshot(DpMachine *m, const DpCoreConfig *cfg, const char *path, int portable) {
    if (!worth_a_snapshot(m, cfg)) return 0;
    // the description goes first: a state is never seen before it
#define DESCRIBE(p) state_id_write(p, m->input_bits, m->input_bits_ext, m->port2, cfg->tas_emu)
    if (portable && m->shot_save) {
        size_t n = strlen(path);
        if (n > 6 && !strcmp(path + n - 6, ".state")) n -= 6;
        else if (n > 4 && !strcmp(path + n - 4, ".png")) n -= 4;
        char png[1500];
        if (snprintf(png, sizeof png, "%.*s.png", (int)n, path) < (int)sizeof png) {
            DESCRIBE(png);
            if (m->shot_save(m, png)) return 1;
        }
    } else if (m->state_write || (m->state_bytes && m->save)) {
        char tmp[1500];
        FILE *f = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp ? fopen(tmp, "wb") : NULL;
        if (f) {
            int ok;
            if (m->state_write) ok = m->state_write(m, f);
            else {
                uint32_t n = m->state_bytes(m);
                uint8_t *b = malloc(n ? n : 1);
                if (b) m->save(m, b);
                ok = b && fwrite(b, 1, n, f) == n;
                free(b);
            }
            DESCRIBE(path);
            if (fclose(f) == 0 && ok && rename(tmp, path) == 0) return 1;
            unlink(tmp);
        }
    }
    fprintf(stderr, "deepeel: cannot write the snapshot %s\n", path);
    return 0;
}

#undef DESCRIBE

// Play's machine only: a state made with another BIOS, profile or pads is refused, with the reason
const char *core_state_refusal(const DpMachine *m, const char *path) {
    char pads[64]; snprintf(pads, sizeof pads, "%x %x %d", (unsigned)m->input_bits, (unsigned)m->input_bits_ext, (int)m->port2);
    return state_id_refusal(path, pads, NULL);
}

void core_snapshot(DpMachine *m, const char *path) { static const DpCoreConfig anywhere; write_snapshot(m, &anywhere, path, 1); }

// A saved machine state (a state file or a shot) loaded into a running machine: --from-state, and the hands-on player that
// jumps between snapshots with no process to start. 1 on success.
int core_load_state(DpMachine *m, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char magic[4] = { 0 }; int ok = 0;
    if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, "\x89PNG", 4)) ok = m->shot_load && m->shot_load(m, path);
    else if (m->state_read) ok = !fseek(f, 0, SEEK_SET) && m->state_read(m, f);
    else if (m->state_bytes && m->load) {
        const uint32_t n = m->state_bytes(m); uint8_t *b = malloc(n ? n : 1);
        if (b && !fseek(f, 0, SEEK_SET) && fread(b, 1, n, f) == n && fgetc(f) == EOF) { m->load(m, b); ok = 1; }
        free(b);
    }
    fclose(f);
    if (!ok && m->scout_load) ok = m->scout_load(m, path);   // left by a native scout
    return ok;
}

static void snapshot_index(const DpCoreConfig *cfg, const SnapshotEvidence *e, const DpCoreResult *loc,
                           const char *state, uint64_t score) {
    size_t rom_size = loc->rom_size;
    if (!cfg->snap_index || !e->touch) return;
    char path[1500], tmp[1510];
    const char *name = strrchr(state, '/');
    if (snprintf(path, sizeof path, "%s-%s.access", cfg->snap_index, name ? name + 1 : state) >= (int)sizeof path)
        return;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        char *absolute = realpath(state, NULL);
        int ok = absolute != NULL;
        if (ok) fprintf(f, "deepeel-snapshot 1 %llu\n%s\n", (unsigned long long)score, absolute);
        free(absolute);
        uint64_t since = e->frame > cfg->snap_window ? e->frame - cfg->snap_window : 0;
        size_t blocks = (rom_size + SNAP_BLOCK_BYTES - 1) / SNAP_BLOCK_BYTES;
        for (size_t i = 0; i < blocks;) {
            if (e->touch[i] <= since) { i++; continue; }
            size_t j = i + 1;
            uint64_t last = e->touch[i];
            while (j < blocks && e->touch[j] > since) { if (e->touch[j] > last) last = e->touch[j]; j++; }
            size_t end = j * SNAP_BLOCK_BYTES;
            // third field: frames between the interval's latest access and the snapshot (small: the game was just there)
            fprintf(f, "%zx %zx %llx\n", i * SNAP_BLOCK_BYTES, (end < rom_size ? end : rom_size) - 1,
                    (unsigned long long)(e->frame > last ? e->frame - last : 0));
            i = j;
        }
        for (size_t i = 0; e->reads && i < blocks; i++) {
            const SnapshotRead *read = &e->reads[i];
            if (read->frame > since)
                fprintf(f, "R %zx %zx %x\n", read->index, read->reader, read->address);
        }
        // H records are replay hints only. Recheck DATA after sweep retraction.
        for (size_t i = 0; e->tables && i < TABLE_SLOTS; i++) {
            const TableReads *r = &e->tables[i];
            if (!r->bits || r->first < since) continue;
            for (unsigned d = 1; d <= 15; d++) {
                uint64_t gaps = table_gaps(r->bits, d);
                while (gaps) {
                    size_t k = r->base + __builtin_ctzll(gaps);
                    gaps &= gaps - 1;
                    if (__atomic_load_n(&loc->flags[k], __ATOMIC_RELAXED) & SNAP_OBSERVED) continue;
                    unsigned j = 1;
                    for (; j <= 2; j++)
                        if (!(__atomic_load_n(&loc->flags[k-j*d], __ATOMIC_RELAXED) &
                              __atomic_load_n(&loc->flags[k+j*d], __ATOMIC_RELAXED) & DP_CORE_DATA)) break;
                    if (j == 3) fprintf(f, "H %zx %zx %u suspect\n", k, r->reader, d);
                }
            }
        }
        if (e->lab) index_publish(f, e->lab, loc, since);
        ok = ok && !ferror(f);
        if (fclose(f) == 0 && ok && rename(tmp, path) == 0) return;
        unlink(tmp);
    }
    fprintf(stderr, "deepeel: cannot index snapshot %s\n", state);
}

typedef struct {
    uint64_t frame, total;
} DiscoverySample;

// Count nearby unresolved blocks once, irrespective of how often the movie
// polled the same address. Radius is rounded down to whole blocks.
// The unshifted movie is over, or the run stops before its end: the one-line report and the summary picture.
static void core_tas_finish(const DpCoreConfig *cfg, Shared *sh, DpMachine *m, uint64_t f, uint64_t stalled_at, uint64_t last_new, uint64_t cov, int interrupted) {
    if (interrupted)
        fprintf(stderr, "deepeel: TAS movie interrupted at frame %llu of %llu: last new ROM byte at frame %llu (%llu bytes)\n",
                (unsigned long long)f, (unsigned long long)cfg->tas_frames, (unsigned long long)last_new, (unsigned long long)cov);
    if (cfg->tas_report) {
        FILE *rf = fopen(cfg->tas_report, "w");
        if (rf) { fprintf(rf, "frames=%llu end=%llu stalled=%d stall_frame=%llu last_new=%llu new_bytes=%llu%s\n", (unsigned long long)cfg->tas_frames, (unsigned long long)f,
                          stalled_at ? 1 : 0, (unsigned long long)stalled_at, (unsigned long long)last_new, (unsigned long long)cov, interrupted ? " interrupted=1" : ""); fclose(rf); }
    }
    if (cfg->tas_summary && dp_tasshot_finish) {
        core_tas_shot(cfg, m, f, interrupted ? "stop" : "end");
        DpTasSummary ts = { cfg->tas_name, cfg->tas_emu, cfg->tas_profile, cfg->tas_rom, cfg->tas_frames, f, stalled_at ? 1 : 0, stalled_at, cov, sh->out->flags, sh->out->rom_size,
                            cfg->tas_lost_frames, cfg->tas_lost_names };
        dp_tasshot_finish(cfg->tas_summary, &ts);
    }
}

static uint64_t snapshot_frontier(const SnapshotEvidence *e, const DpCoreConfig *cfg,
                                 const DpCoreResult *r, uint64_t since) {
    if (!e->touch || !cfg->snap_radius) return 0;
    size_t blocks = (r->rom_size + SNAP_BLOCK_BYTES - 1) / SNAP_BLOCK_BYTES;
    size_t radius = cfg->snap_radius / SNAP_BLOCK_BYTES;
    size_t next = 0, last = SIZE_MAX;
    double nearby = 0;
    for (size_t b = 0; b < blocks; b++) {
        if (next < b) next = b;
        while (next < blocks && e->touch[next] <= since) next++;
        if (next == b) last = b;
        size_t distance = next == blocks ? SIZE_MAX : next - b;
        if (last != SIZE_MAX && b - last < distance) distance = b - last;
        if (distance > radius) continue;
        size_t start = b * SNAP_BLOCK_BYTES;
        size_t end = r->rom_size - start < SNAP_BLOCK_BYTES ? r->rom_size : start + SNAP_BLOCK_BYTES;
        if (cfg->rom_image && end <= cfg->rom_image_size && dp_likely_padding(cfg->rom_image + start, end - start)) continue;
        for (size_t k = start; k < end; k++) {
            uint8_t flags = __atomic_load_n(&r->flags[k], __ATOMIC_RELAXED);
            if (!(flags & SNAP_OBSERVED)) {
                nearby += 1.0 / (1.0 + (double)distance);
                break;
            }
        }
    }
    // A soft cap still separates snapshots when many nearby blocks are unresolved.
    return (uint64_t)(256.0 * nearby / (64.0 + nearby));
}

// Group recent accesses by 1 KiB pages so animation and small timing
// differences do not turn every frame into a different neighbourhood.
static unsigned snapshot_signature(const SnapshotEvidence *e, size_t bytes, uint64_t since) {
    if (!e->touch) return 0;
    const size_t blocks = (bytes + SNAP_BLOCK_BYTES - 1) / SNAP_BLOCK_BYTES;
    const size_t stride = 1024 / SNAP_BLOCK_BYTES;
    unsigned hash = 0;
    for (size_t i = 0; i < blocks; i += stride) {
        for (size_t j = i; j < blocks && j < i + stride; j++) {
            if (e->touch[j] <= since) continue;
            hash ^= (unsigned)keyhash(i + 1);
            break;
        }
    }
    return hash;
}

typedef struct {
    uint64_t frame, discoveries;
    unsigned signature, sampled_gap;
} PadSnapshot;

static void sample_pad_state(DpMachine *m, const DpCoreConfig *cfg, const DpCoreResult *loc,
                             const SnapshotEvidence *e, PadSnapshot *last, uint64_t progress, unsigned run) {
    uint64_t score = progress - last->discoveries;
    uint64_t since = e->frame > cfg->snap_window ? e->frame - cfg->snap_window : 0;
    int gap = score < cfg->snap_min;
    // One extra probe after a quiet stretch. A dry replay cannot recursively
    // generate more dry checkpoints, even when its input changes the scene.
    if (gap) {
        if (cfg->snap_live || !cfg->snap_diverse || last->sampled_gap ||   // the campaign keeps places a run gained from, no others
             (!progress && cfg->from_state) ||
            e->frame - last->frame < 2ull * cfg->snap_every) return;
        last->sampled_gap = 1;
    }
    unsigned signature = cfg->snap_diverse ? snapshot_signature(e, loc->rom_size, since) : 0;
    if (gap && (!signature || signature == last->signature || !snapshot_frontier(e, cfg, loc, since))) return;
    char path[1400], suffix[16] = "";
    if (signature) snprintf(suffix, sizeof suffix, "-%x", signature);
    int n = snprintf(path, sizeof path, "%s/d%llu-%u-%llu%s.state", cfg->snap_dir,
                     (unsigned long long)score, run, (unsigned long long)e->frame, suffix);
    if (n >= 0 && n < (int)sizeof path && write_snapshot(m, cfg, path, !cfg->random_patience)) {
        snapshot_index(cfg, e, loc, path, score);
        last->discoveries = progress;
        last->signature = signature;
    }
    last->frame = e->frame;
}

// An instruction outside the cartridge image: code a path met in RAM. 1: the path ends there (a
// forced path in RAM that no copy of the cartridge fed).
static int outside_rom(Shared *sh, const DpCoreConfig *cfg, DpCoreResult *loc, DpMachine *m, uint32_t pc,
                       const uint8_t *bytes, int len, int forced, uint32_t origin) {
    int64_t pri = ridx(m, pc);
    uint32_t local_src = pri >= 0 && m->ram_source ? m->ram_source(m, (uint32_t)pri) : 0;
    int fed = m->ram_source ? local_src != 0 : (sh->fed && pri >= 0 && __atomic_load_n(&sh->fed[pri], __ATOMIC_RELAXED));
    if (forced && !cfg->no_forced_ram_cut && !fed) {
        loc->forced_ram_cuts++;
        return 1;
    }
    loc->exec_outside++;
    if (sh->fedsrc && pri >= 0) {
        uint32_t s0 = m->ram_source ? local_src : __atomic_load_n(&sh->fedsrc[pri], __ATOMIC_RELAXED);
        uint32_t p0 = m->ram_source ? 0 : __atomic_load_n(&sh->fedprod[pri], __ATOMIC_RELAXED);
        if (s0 && cfg->rom_image && ((size_t)(s0 - 1) >= cfg->rom_image_size || cfg->rom_image[s0 - 1] != bytes[0])) s0 = 0;
        dp_ramarch_add_p(&loc->ra, pc, bytes, len > 10 ? 10 : len, s0 ? (int32_t)(s0 - 1) : -1, s0 ? -1 : (p0 ? (int32_t)(p0 - 1) : -1));
    }
    if (!forced && sh->fedsrc) {   // executed RAM bytes that a verbatim ROM copy produced: attribute them to their ROM source
        int any = 0;
        for (int i = 0; i < len; i++) {
            if (m->rom_index(m, pc + (uint32_t)i) >= 0) continue;   // untouched byte of a partly rewritten image instruction
            int64_t si = ridx(m, pc + (uint32_t)i);
            uint32_t src = si < 0 ? 0 : m->ram_source ? m->ram_source(m, (uint32_t)si) : __atomic_load_n(&sh->fedsrc[si], __ATOMIC_RELAXED);
            if (src && src - 1 < loc->rom_size &&
                (!cfg->rom_image || ((size_t)(src - 1) < cfg->rom_image_size && cfg->rom_image[src - 1] == bytes[i]))) {
                __atomic_fetch_or(&loc->flags[src - 1], cfg->fabricated_forced && (origin & DP_SRC_DYN_FABRICATED) ? DP_CORE_FORCED : DP_CORE_NATURAL, __ATOMIC_RELAXED);
                any = 1;
            }
        }
        if (any) loc->exec_wram_rom++;
    }
    return 0;
}

// The instructions a recompiled run executed behind its first one. The kernel marks them as it would
// have marked them step by step (the session, the coverage, the suspect watch, the padding slide, the
// bytes of the window before a conditional); it does not look at them: no probe, no fork. The machine
// runs a straight run as a whole only once the kernel has looked at each of its instructions (the
// machine keeps that account). 1: the path ends there.
static int ran_inside(Shared *sh, Worker *w, const DpCoreConfig *cfg, DpCoreResult *loc, DpMachine *m, uint32_t pc,
                      unsigned len, unsigned ran, int forced, uint32_t origin, uint8_t *sess_seen, uint64_t *sess_cov,
                      SnapshotEvidence *evidence, SuspectWatch *suspect, DpFlightRec *flight, int padding, unsigned *pad_slide) {
    uint8_t bytes[10];
    for (unsigned i = 1; i < ran; i++) {
        uint32_t at = pc + i * len;
        int64_t k = m->rom_index(m, at);
        if (sess_seen && k >= 0 && (size_t)k < loc->rom_size && !(sess_seen[k >> 3] & (1u << (k & 7)))) {
            sess_seen[k >> 3] |= (uint8_t)(1u << (k & 7));
            ++*sess_cov;
        }
        w->cobs.age++; w->cobs.clock++;
        w->pcring[w->pcring_n++ & 31] = at;
        if (m->fetch_n) m->fetch_n(m, at, bytes, sizeof bytes);
        else for (unsigned j = 0; j < sizeof bytes; j++) bytes[j] = m->fetch(m, at + j);
        if (flight) dp_flight_step(flight, at, bytes, len);
        if (k < 0 && outside_rom(sh, cfg, loc, m, at, bytes, (int)len, forced, origin)) return 1;
        if (!forced_is_real(forced) && !cfg->no_nonsense && suspect_ends(suspect, loc, m, at, bytes, (int)len)) return 1;
        if (!m->observed_fetch || cfg->no_copies) {
            if (w->cobs.snapshot && !forced)
                for (unsigned j = 0; j < len; j++) {
                    int64_t q = m->rom_index(m, at + j);
                    if (q >= 0 && (size_t)q < loc->rom_size)
                        snapshot_access(evidence, (size_t)q, __atomic_load_n(&loc->flags[q], __ATOMIC_RELAXED));
                }
            mark(sh, loc, m, at, len, forced, origin, w->path_actor);
        }
        if (w->win_on) {
            if (++w->win_n > 8) w->win_on = w->cobs.track = 0;
            for (unsigned j = 1; j < len && w->win_ni < sizeof w->win_imm; j++) w->win_imm[w->win_ni++] = bytes[j];
        }
        if (padding) {
            int inpad = bytes[0] == 0x00 || bytes[0] == 0xFF;
            for (unsigned j = 1; j < len && inpad; j++) inpad = m->fetch(m, at + j) == bytes[0];
            for (int d = -16; d <= 16 && inpad; d++) {
                if (!d) continue;
                uint8_t b = m->fetch(m, at + (uint32_t)d);
                inpad = b == 0x00 || b == 0xFF;
            }
            if (inpad) { if (++*pad_slide > (forced ? DP_FORCED_PAD_STEPS : 4096u)) { loc->pad_cuts++; return 1; } }
            else if (!forced) *pad_slide = 0;
        }
    }
    return 0;
}

void run_path(Worker *w, Pending *p) {
    Shared *sh = w->sh;
    const DpCoreConfig *cfg = sh->cfg;
    DpMachine *m = w->m;
    DpCoreResult *loc = &w->loc;
    const DpIsa *isa = m->isa;
    if (p->packed && !w->loadscratch) w->loadscratch = dp_state_alloc(sh->sbytes);
    if (p->packed && !w->loadscratch) { free(p->state); loc->pending_dropped++; return; }
    if (p->scout) {
        const char *file = sh->scouts[p->scout - 1];
        if (!file || !m->scout_load(m, file)) { fprintf(stderr, "deepeel: --scouts: %s is not a state of this game and machine\n", file ? file : "?"); return; }
        p->pc = m->pc(m);
        __atomic_fetch_add(&sh->scout_loaded, 1, __ATOMIC_RELAXED);
    } else state_load(sh, m, p, w->loadscratch);
    free(p->state);
    if (!cfg->unbounded && p->seed && covered(loc, m, p->pc)) return;   // bounded pointer seed policy
    if (p->forced) m->set_pc(m, p->pc);
    uint32_t cur_input = p->input;
    // TAS replay: input >= TAS_INPUT encodes the frame shift (value - TAS_INPUT - 3, -3..+3)
    int tas = cur_input >= TAS_INPUT && (cfg->tas_masks || cfg->tas_masks32) && m->frame && m->set_input;
    int tas_shift = tas ? (int)(cur_input - TAS_INPUT) - 3 : 0;
    const DpTasPadTiming timing = tas && !tas_shift ? dp_tas_pad_timing() : (DpTasPadTiming){0};
    uint64_t tas_last = ~0ull; int tas_ended = 0;
    uint32_t tas_cur_pad = 0;
    DpFlightRec *flight = NULL;
    int ref_cfg = dp_fb_ref_configured ? dp_fb_ref_configured() : 0;
    if (tas && tas_shift == 0) flight = core_flight_open(w, ref_cfg);
    if (cur_input >= TAS_INPUT) cur_input = 0;
    // generic long sessions (every platform with a frame counter): attract = no input for attract_frames frames;
    // play = a pad epoch schedule (nine epochs over play_frames frames, each session starting at another catalog entry)
    int attract = cur_input == SESSION_ATTRACT && m->frame;
    int play = cur_input >= SESSION_PLAY && cur_input < TAS_INPUT && m->frame && m->set_input;
    // lean path: nothing is forked or scanned (the watched / replay-only movie, and every session of an --observe run)
    const int lean_watch = watch_lean(cfg);
    #define LEAN_PATH ((lean_watch && ((tas && tas_shift == 0) || (cfg->observe && (attract || play)))) || (cfg->lean_sessions && (attract || play)))
    int held = cur_input > 0 && cur_input < SESSION_ATTRACT && m->set_input && !cfg->no_sessions && !cfg->no_held_budget;
    uint64_t held_n = 0;
    unsigned play_k = play ? cur_input - SESSION_PLAY : 0;
    int burst = play && play_k >= 16;   // B3: a pad burst from a session checkpoint: bounded by ckpt_burst_frames, spawns no checkpoints
    int rnd = play && play_k >= 32;     // --random: a seeded random-pad run from the start state: its own frame cap, ends on stagnation
    unsigned rnd_k = play_k;
    // never the run a human plays (pad_file): their game would start on a corrupted machine
    if (rnd && !cfg->pad_file && cfg->ram_mutate && m->poke && sh->ramread && keyhash(rnd_k ^ (m->frame ? m->frame(m) << 8 : 0) ^ m->pc(m) ^ 0x51ed2701u) % cfg->ram_mutate == 0) {   // a child plays one run: the snapshot's frame and pc tell the runs apart
        // a few RAM cells the program has read (flags, counters, modes) take an extreme value: the branches that test them go the other way
        const uint32_t rn = rsize(m);
        static const uint8_t vals[5] = { 0x00, 0xFF, 0x01, 0x80, 0x7F };
        uint64_t h = keyhash(rnd_k ^ 0x9e3779b97f4a7c15ull ^ m->pc(m));
        uint32_t a = (uint32_t)(h % rn);
        for (unsigned n = 0, scanned = 0; n < 4 && scanned < rn; scanned++, a = a + 1 < rn ? a + 1 : 0)
            if (__atomic_load_n(&sh->ramread[a], __ATOMIC_RELAXED)) { m->poke(m, raddr(m, a), vals[(h >> (8 * n)) % 5]); n++; h = keyhash(h); a += (uint32_t)(h % 97); if (a >= rn) a -= rn; }
        loc->ram_mutated++;
        // what this run reaches is a hypothesis: a mutated pointer or jump-table cell can send it into data, so its code is counted forced (suspect), never plain
        p->forced = DP_FORCED_SUSPECT; p->origin |= DP_SRC_SEEDRAM;
    }
    if (burst) play_k &= 15u;
    if (cur_input == SESSION_ATTRACT || cur_input >= SESSION_PLAY) cur_input = 0;
    uint64_t sess_limit = attract ? cfg->attract_frames : rnd ? cfg->random_frames : burst ? cfg->ckpt_burst_frames : play ? cfg->play_frames : 0;
    uint64_t sess_f0 = (attract || play) ? m->frame(m) : 0, sess_last = ~0ull;
    // --snap-first judges the picture: without it drawn, a campaign with no window never finds a place to start from
    if ((cfg->watch_every || cfg->tas_summary || cfg->live_frame || (cfg->snap_first && attract) || (getenv("DEEPEEL_SCREEN_OUT") && tas && tas_shift == 0)) && m->watch && ((tas && tas_shift == 0) || ((attract || play) && (!burst || rnd)))) m->watch(m, 1);
    unsigned shot_next = 1; uint64_t seg_frame = ~0ull; unsigned sess_epoch = ~0u, sess_hold = 0; uint64_t sess_last_cov = 0; uint64_t tas_stalled_at = 0, tas_last_new = 0;
    uint64_t sess_cov = 0, sess_prog_f = sess_f0;
    // --random statistics of this run: new code and data bytes, and the frame of the last of each
    uint64_t run_c0 = loc->plain_new_bytes + loc->novelty_new_bytes, run_d0 = w->cobs.data_new, run_c = run_c0, run_d = run_d0, run_cf = sess_f0, run_df = sess_f0;
    PadSnapshot pad_snap = { .frame = sess_f0 };
#define RUN_STATS() do { if (rnd) fprintf(stderr, "random run %u: frames %llu code %llu last %llu data %llu last %llu\n", play_k, (unsigned long long)(m->frame(m) - sess_f0), \
        (unsigned long long)(run_c - run_c0), (unsigned long long)(run_cf - sess_f0), (unsigned long long)(run_d - run_d0), (unsigned long long)(run_df - sess_f0)); } while (0)
    const int count_session = (attract && cfg->attract_stall) ||
        (tas && tas_shift == 0 && (cfg->tas_stall_frames || cfg->tas_report || cfg->tas_summary || flight));
    uint8_t *sess_seen = count_session ? calloc(loc->rom_size / 8 + 1, 1) : NULL;   // ROM bytes this very session executed
    SnapshotEvidence evidence = { .campaign_novelty = rnd || cfg->resume };
    const int scored_movie = tas && tas_shift == 0 && cfg->snap_window && cfg->snap_every && cfg->snap_dir;
    DiscoverySample *recent = scored_movie ? calloc(cfg->snap_window, sizeof *recent) : NULL;
    if (recent || (rnd && cfg->random_patience))
        evidence.seen = calloc(loc->rom_size / 8 + 1, 1);
    if (evidence.seen && (recent || (rnd && cfg->snap_index)))
        evidence.touch = calloc((loc->rom_size + SNAP_BLOCK_BYTES - 1) / SNAP_BLOCK_BYTES, sizeof *evidence.touch);
    if (evidence.touch && cfg->snap_index)
        evidence.reads = calloc((loc->rom_size + SNAP_BLOCK_BYTES - 1) / SNAP_BLOCK_BYTES, sizeof *evidence.reads);
    if (evidence.reads && cfg->snap_window) {
        evidence.window = cfg->snap_window;
        evidence.tables = calloc(TABLE_SLOTS, sizeof *evidence.tables);
    }
    if (rnd && cfg->snap_diverse && cfg->observe && evidence.reads && !cfg->no_index_replay &&
        !cfg->pad_file && !cfg->freeze_n && !p->forced && cfg->jobs <= 1 && m->clone && m->close &&
        !(p->origin & DP_SRC_DYN_FABRICATED) && !cfg->no_copies && m->work_ram_len &&
        m->observe && m->poke && m->save && m->load && m->fetch && sh->sbytes) {
        evidence.lab = calloc(1, sizeof *evidence.lab);
        if (!evidence.lab) fprintf(stderr, "deepeel: index domains disabled (out of memory)\n");
    }
    w->cobs.snapshot_reader = -1;
    if ((scored_movie && (!recent || !evidence.seen || !evidence.touch)) ||
        (rnd && cfg->random_patience && !evidence.seen))
        fprintf(stderr, "deepeel: incomplete snapshot evidence (out of memory)\n");
    w->cobs.snapshot = evidence.seen ? &evidence : NULL;
    uint64_t recent_base = 0, recent_next = 0, recent_first = 0, random_progress = 0;
    int framed = m->frame && (attract || play || cur_input);   // visit counts restart every frame: a game loop is not a runaway loop
    if (attract) loc->attract_paths++;
    if (play) loc->play_paths++;
    if (tas) loc->tas_paths++;
    uint8_t path_actor = tas ? DP_ACTOR_TAS : play ? DP_ACTOR_SCRIPT : attract ? DP_ACTOR_ATTRACT : 0;   // P13/A9: a session replay discovery carries its play mode
    w->path_actor = path_actor;
    // a session shares half the total budget with its siblings: it must not starve the natural path
    uint64_t session_cap = cfg->max_total / (2 * (cfg->sessions ? (cfg->sessions > 16 ? 16 : cfg->sessions) : 16));
    if (m->set_input && (cur_input || attract)) m->set_input(m, attract ? 0 : cur_input - 1);   // input 0: keep the loaded state's held pad (probe forks hold theirs)
    loc->paths++;
    loc->cov_last_valid = 0;
    run_flush(&w->cobs);
    // a path born from a fabricated state (--fabricated-forced) is a forced path: its code, data reads and closures are hypotheses
    int forced0 = forced_start_level(cfg, p->origin, p->forced);
    obs_forced(&w->cobs, forced0); w->cobs.last_rom = -1; w->cobs.rq_n = 0; w->pcring_n = 0;
    if (w->cobs.org) { w->cobs.org->epoch++; w->cobs.org->n = 0; }   // another machine state: its RAM has other origins
    w->win_on = w->cobs.track = 0;
    uint32_t path_id = ++w->path_id, vid = path_id, steps = 0, slice_steps = 0;
    uint32_t ramp_last = UINT32_MAX;   // pc of the last ramp byte this path executed (rom_ramp)
    int cur_forced = forced0;
    uint32_t cur_origin = p->origin;
    uint16_t cur_epoch = p->epoch;
    w->cobs.origin = cur_origin ? cur_origin : (tas || play || attract) ? DP_SRC_SESSION : 0;
    unsigned fdepth = p->call_depth;   // calls made since the forced fork
    uint8_t last_imm = 0; unsigned imm_age = 99;   // B9: the previous 8-bit immediate load and its distance in instructions
    unsigned pad_slide = 0;   // consecutive executed steps inside a pure 00/FF run (padding is not code)
    SuspectWatch suspect = { UINT32_MAX, 0, 0, 0 };
    for (;;) {
        if (cfg->stop_requested && *cfg->stop_requested) {
            __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
        }
        int halt = __atomic_load_n(&sh->halt, __ATOMIC_RELAXED);
        if (halt) {
            if (attract || play) loc->session_frames += m->frame(m) - sess_f0;
            if ((halt == 1 || halt == 2 || halt == 4) && cfg->state_dir) {
                uint8_t *snapshot = dp_state_alloc(sh->sbytes);
                if (snapshot) {
                    m->save(m, snapshot);
                    pthread_mutex_lock(&sh->mu);
                    Pending q = { snapshot, m->pc(m), cur_forced, 0, p->input, 0, m->vector_seeds ? 0 : p->vector, cur_origin, cur_epoch };
                    q.call_depth = fdepth;
                    queue_push(sh, m, q);
                    pthread_mutex_unlock(&sh->mu);
                } else {
                    fprintf(stderr, "deepeel: cannot preserve stopped kernel path\n");
                    __atomic_store_n(&sh->checkpoint_failed, 1, __ATOMIC_RELAXED);
                }
            }
            break;
        }
        if (cfg->unbounded && slice_steps >= (cfg->max_path_steps && cfg->max_path_steps < 65536 ? cfg->max_path_steps : 65536)) {
            // An unlimited path may loop forever. Requeue its machine state
            // behind pending work instead of starving other forks.
            slice_steps = 0;
            pthread_mutex_lock(&sh->mu);
            if (!sh->qn && sh->spool_n && !spool_refill(sh, 0)) {
                sh->spool_read_failed = 1;
                __atomic_store_n(&sh->halt, 3, __ATOMIC_RELAXED);
                pthread_cond_broadcast(&sh->cv);
            }
            if (sh->qn && !__atomic_load_n(&sh->halt, __ATOMIC_RELAXED)) {
                uint8_t *snapshot = dp_state_alloc(sh->sbytes);
                if (snapshot) {
                    m->save(m, snapshot);
                    Pending q = { snapshot, m->pc(m), cur_forced, 0, p->input, 0, m->vector_seeds ? 0 : p->vector, cur_origin, cur_epoch };
                    q.call_depth = fdepth;
                    ram_push(sh, m, q);
                    Pending yielded = sh->q[sh->qn - 1];
                    memmove(sh->q + 1, sh->q, (sh->qn - 1) * sizeof *sh->q);
                    sh->q[0] = yielded;
                    loc->cooperative_yields++;
                    pthread_cond_broadcast(&sh->cv);
                    pthread_mutex_unlock(&sh->mu);
                    break;
                }
                fprintf(stderr, "deepeel: cannot yield kernel path; continuing it in place\n");
            }
            pthread_mutex_unlock(&sh->mu);
        }
        g_lean_drop = tas && tas_shift == 0 && cfg->jobs <= 1 && watch_lean(cfg) && !cfg->observe;
        if (!(attract || play || held) && cfg->max_total && __atomic_load_n(&sh->steps, __ATOMIC_RELAXED) + w->step_batch >= cfg->max_total) {
            loc->sat_total++;
            pthread_mutex_lock(&sh->mu);
            if (!cfg->state_dir) {
                loc->pending_dropped += sh->qn + sh->spool_n;
                for (size_t i = 0; i < sh->qn; i++) free(sh->q[i].state);
                sh->qn = 0; sh->qbytes = 0;
            } else {   // with --state-dir the backlog stays for the frontier file and the run winds down
                __atomic_store_n(&sh->halt, 1, __ATOMIC_RELAXED);
                pthread_cond_broadcast(&sh->cv);
            }
            pthread_mutex_unlock(&sh->mu);
            if (cfg->state_dir) continue;  // checkpoint this active path at the next boundary
            break;
        }
        if (tas) {
            uint64_t f = m->frame(m);
            if (f != tas_last) {
                tas_last = f;
                evidence.frame = f;
                uint64_t since = f > cfg->snap_window ? f - cfg->snap_window : 0;
                if (recent) {
                    while (recent_first < recent_next &&
                           recent[recent_first % cfg->snap_window].frame <= since) {
                        recent_base = recent[recent_first++ % cfg->snap_window].total;
                    }
                    recent[recent_next++ % cfg->snap_window] = (DiscoverySample){ f, evidence.discoveries };
                }
                if (tas_shift == 0 && cfg->dsy_path && f > 0) {   // DEEPEEL_DSY_FROM=N: only frames >= N are written (window around a divergence)
                    static uint64_t dsy_from; static int dsy_from_init;
                    if (!dsy_from_init) { dsy_from_init = 1; const char *e = getenv("DEEPEEL_DSY_FROM"); if (e && *e) dsy_from = strtoull(e, NULL, 10); }
                    if (f >= dsy_from) core_dsy_frame(sh, m, f);
                }
                if (tas_shift == 0 && cfg->dsy_path && f > 0) {   // DEEPEEL_DSY_FRAMES=N: the reference capture stops after frame N
                    static uint64_t dsy_stop = ~0ull; static int dsy_stop_init;
                    if (!dsy_stop_init) { dsy_stop_init = 1; const char *e = getenv("DEEPEEL_DSY_FRAMES"); if (e && *e) dsy_stop = strtoull(e, NULL, 10); }
                    if (f >= dsy_stop) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); }
                }
                if (tas_shift == 0 && cfg->save_frames && core_save_frame(cfg, m, f) && !cfg->dsy_aligned) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); }
                if (tas_shift == 0 && core_frame_services(cfg, m, f, tas_cur_pad, flight, ref_cfg, sess_cov)) {
                    __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED);
                    pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
                }
                if (tas_shift == 0) {   // DEEPEEL_TAS_HRAM=<file>: HRAM per movie frame, comparable with the old engine's dump
                    static FILE *hf; static int hinit;
                    if (!hinit) { hinit = 1; const char *hn = getenv("DEEPEEL_TAS_HRAM"); if (hn) hf = fopen(hn, "wb"); }
                    if (hf) { uint8_t hb[0x80]; for (unsigned i = 0; i < 0x7F; i++) hb[i] = m->fetch(m, 0xFF80 + i); hb[0x7F] = 0; fwrite(hb, 1, 0x80, hf); }
                }
                if (tas_shift == 0) {   // DEEPEEL_TAS_WRAM=<file>: 8 KiB at $C000 (DEEPEEL_TAS_WRAM_BASE overrides) per movie frame, comparable with DP_SEGA_TAS_RAM_DUMP
                    static FILE *wf; static int winit;
                    if (!winit) { winit = 1; const char *wn = getenv("DEEPEEL_TAS_WRAM"); if (wn) wf = fopen(wn, "wb"); }
                    if (wf) { uint8_t wb[0x2000]; static long wbase = -1; if (wbase < 0) { const char *e = getenv("DEEPEEL_TAS_WRAM_BASE"); wbase = e && *e ? strtol(e, NULL, 0) : 0xC000; } for (unsigned i = 0; i < 0x2000; i++) wb[i] = m->fetch(m, (unsigned)wbase + i); fwrite(wb, 1, sizeof wb, wf); fflush(wf); }
                }
                const uint64_t entry = timing.automatic && cfg->tas_game_entry ? cfg->tas_game_entry(m) : 0;
                int64_t k = dp_tas_pad_index(timing, f, entry) - tas_shift;
                if (entry && f == entry && timing.shift)
                    fprintf(stderr, "deepeel: BIOS handoff frame %llu, input frame %lld for frame %llu\n",
                            (unsigned long long)entry, (long long)k + 1, (unsigned long long)f + 1);
                if (tas_shift == 0 && cfg->snap_every && cfg->snap_dir && f > 0 && f % cfg->snap_every == 0 && k >= 0 && k < (int64_t)cfg->tas_frames && m->state_bytes && m->save) {
                    // autonomous campaign: the machine state every snap_every movie frames, restartable with --from-state
                    char sfn[1400]; int n;
                    uint64_t score = 0;
                    if (scored_movie) {
                        score = evidence.discoveries - recent_base + snapshot_frontier(&evidence, cfg, loc, since);
                        n = snprintf(sfn, sizeof sfn, "%s/s%llu-%llu.state", cfg->snap_dir,
                                     (unsigned long long)f, (unsigned long long)score);
                    } else n = snprintf(sfn, sizeof sfn, "%s/s%llu.state", cfg->snap_dir, (unsigned long long)f);
                    if (n >= 0 && n < (int)sizeof sfn && write_snapshot(m, cfg, sfn, !scored_movie))
                        snapshot_index(cfg, &evidence, loc, sfn, score);
                }
                if (tas_shift == 0 && cfg->live_frame) core_live_frame(cfg, m, f);
                if (tas_shift == 0 && cfg->tas_summary && cfg->tas_frames && shot_next < 8 && k >= (int64_t)((uint64_t)shot_next * cfg->tas_frames / 8)) { core_tas_shot(cfg, m, f, "key"); shot_next++; }
                if (tas_shift == 0 && cfg->tas_stall_frames && sess_seen && k >= 0 && k < (int64_t)cfg->tas_frames) {
                    // stagnation: no ROM byte new to this replay for tas_stall_frames frames = a desynced (or idle) movie
                    uint64_t cov = sess_cov + (w->cobs.data_new - run_d0) + (m->stream_progress ? m->stream_progress(m) : 0);   // a film being read is progress
                    if (cov != sess_last_cov) { sess_last_cov = cov; sess_prog_f = f; }
                    else if (f - sess_prog_f >= cfg->tas_stall_frames) {
                        tas_stalled_at = f; tas_last_new = sess_prog_f; core_tas_shot(cfg, m, f, "stall");
                        fprintf(stderr, "deepeel: TAS-STAGNATION movie frame %llu of %llu: no new ROM byte since frame %llu (%llu bytes): desynced or idle movie, replay stopped\n",
                                (unsigned long long)f, (unsigned long long)cfg->tas_frames, (unsigned long long)sess_prog_f, (unsigned long long)sess_cov);
                        k = (int64_t)cfg->tas_frames;
                    }
                }
                // A22/B3: live movie states feed the exploration. A checkpoint every tas_ckpt_every frames (bounded) and the
                // end state each continue as a free natural path, so branches reachable only from a late state are forked
                if (tas_shift == 0 && !cfg->no_tas_ckpt && cfg->tas_ckpt_every && f > 0 && !(cfg->jobs <= 1 && watch_lean(cfg)) &&
                    (k >= (int64_t)cfg->tas_frames || (f % cfg->tas_ckpt_every == 0 && (cfg->unbounded || __atomic_load_n(&sh->ckpts, __ATOMIC_RELAXED) < cfg->tas_ckpt_cap)))) {
                    uint8_t *cp = dp_state_alloc(sh->sbytes);
                    if (cp) {
                        m->save(m, cp);
                        unsigned ep_ = __atomic_add_fetch(&sh->ckpts, 1, __ATOMIC_RELAXED);
                        pthread_mutex_lock(&sh->mu);
                        queue_push(sh, m, (Pending){ cp, m->pc(m), 0, ckpt_site(m, loc), 0, 0, 0, DP_SRC_SESSION, (uint16_t)(ep_ < 0x7FFFu ? ep_ : 0x7FFFu) });
                        pthread_cond_signal(&sh->cv);
                        pthread_mutex_unlock(&sh->mu);
                        loc->tas_ckpts++;
                        if (cfg->ckpt_burst_frames && m->set_input && m->frame) {   // B3: movie segment mutation: two bursts of pad input from the live state
                            for (unsigned bi = 0; bi < 2; bi++) {
                                uint8_t *bp = dp_state_alloc(sh->sbytes);
                                if (!bp) break;
                                m->save(m, bp);
                                pthread_mutex_lock(&sh->mu);
                                queue_push(sh, m, (Pending){ bp, m->pc(m), 0, 0, SESSION_PLAY + 16u + (unsigned)((loc->tas_ckpts * 3u + bi * 5u + 1u) % PLAY_PADS(m)), 0, 0, DP_SRC_SESSION });
                                pthread_cond_signal(&sh->cv);
                                pthread_mutex_unlock(&sh->mu);
                                loc->ckpt_bursts++;
                            }
                        }
                        // A1: the live checkpoints (a game state, not the power-on one) seed the entry points again: the
                        // platform's vectors, reset included (it replays boot validation from a live state), and those the
                        // run queued at boot (cfg->seeds: user entries, music rips).  >= 16 of 256 sampled work-RAM bytes
                        // must differ from every chosen state, at most 4.
                        uint32_t vec[DP_ENTRIES_MAX]; unsigned nvec = 0;
                        int diverse = 0;
                        if (!cfg->no_vectors && !cfg->no_live_seeds) nvec = platform_entries(m, 1, vec);
                        if (!cfg->no_vectors && !cfg->no_live_seeds && (nvec || (cfg->seeds && cfg->n_seeds))) {
                            uint8_t sig[256]; uint32_t rb = m->work_ram_len ? m->work_ram_base : 0xC000u, rl = m->work_ram_len ? m->work_ram_len : 0x2000u;
                            for (unsigned q = 0; q < 256; q++) sig[q] = m->fetch(m, rb + (uint32_t)((uint64_t)q * rl / 256));
                            pthread_mutex_lock(&sh->mu);
                            if (sh->live_chosen < 4) {
                                diverse = 1;
                                for (unsigned c = 0; c < sh->live_chosen && diverse; c++) {
                                    unsigned d = 0; for (unsigned q = 0; q < 256; q++) d += sig[q] != sh->live_sig[c][q];
                                    if (d < 16) diverse = 0;
                                }
                                if (diverse) memcpy(sh->live_sig[sh->live_chosen++], sig, sizeof sig);
                            }
                            pthread_mutex_unlock(&sh->mu);
                        }
                        if (diverse) {
                            size_t nown = cfg->seeds ? cfg->n_seeds : 0;
                            for (size_t ei = 0; ei < nvec + nown; ei++) {
                                uint32_t vpc = ei < nvec ? vec[ei] : cfg->seeds[ei - nvec];
                                int pad = 1;
                                for (unsigned q = 0; q < 8 && pad; q++) { uint8_t bb = m->fetch(m, vpc + q); pad = bb == 0x00 || bb == 0xFF; }
                                uint8_t *lp = pad ? NULL : dp_state_alloc(sh->sbytes);
                                if (!lp) continue;
                                memcpy(lp, cp, sh->sbytes);
                                pthread_mutex_lock(&sh->mu);
                                // a vector is a real entry; a start queued at boot may be a guess
                                queue_push(sh, m, (Pending){ lp, vpc, ei < nvec ? 1 : DP_FORCED_SUSPECT, 0, 0, 1, 1, DP_SRC_SESSION });
                                pthread_mutex_unlock(&sh->mu);
                                loc->live_seeds++;
                            }
                        }
                    }
                }
                if (k >= (int64_t)cfg->tas_frames) {
                    m->set_input(m, 0); tas = 0; w->cobs.snapshot = NULL;
                    tas_ended = 1;
                    if (tas_shift == 0) core_tas_finish(cfg, sh, m, f, tas_stalled_at, tas_last_new, sess_cov, 0);
                    if (tas_shift == 0 && cfg->replay_only && !cfg->observe) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); } if (tas_shift == 0) fprintf(stderr, "deepeel: TAS movie played to its end (%llu frames)\n", (unsigned long long)cfg->tas_frames);
                    // the end state of the unshifted movie keeps running as an attract session (no input; it stops on stagnation: --attract-stall)
                    if (tas_shift == 0 && !cfg->no_sessions && m->frame) {
                        uint8_t *ep = dp_state_alloc(sh->sbytes);
                        if (ep) {
                            m->save(m, ep);
                            pthread_mutex_lock(&sh->mu);
                            queue_push(sh, m, (Pending){ ep, m->pc(m), 0, 0, SESSION_ATTRACT, 0, 0, DP_SRC_SESSION });
                            pthread_mutex_unlock(&sh->mu);
                            fprintf(stderr, "deepeel: the movie's end state continues as an attract session (stops on stagnation)\n");
                        }
                    }
                    // the unshifted movie is over: queue the shifted replays on top, so they run next
                    if (tas_shift == 0 && sh->tas_start) {
                        pthread_mutex_lock(&sh->mu);
                        if (sh->tas_shifts_left) {
                            sh->tas_shifts_left = 0;
                            static const int order[6] = {3, 2, 1, -1, -2, -3};
                            for (int i = 0; i < 6; i++) {
                                uint8_t *cp = dp_state_alloc(sh->sbytes);
                                if (!cp) break;
                                memcpy(cp, sh->tas_start, sh->sbytes);
                                queue_push(sh, m, (Pending){ cp, sh->tas_pc, 0, 0, TAS_INPUT + 3 + order[i], 0, 0, DP_SRC_SESSION });
                            }
                        }
                        pthread_mutex_unlock(&sh->mu);
                    }
                }
                else {
                    uint32_t pad = k < 0 ? 0 : cfg->tas_masks32 ? cfg->tas_masks32[k] : cfg->tas_masks[k];
                    tas_cur_pad = pad;
                    m->set_input(m, pad);
                }
            }
        }
        if (tas_ended) break;   // the movie is over: its forks (queued along the way) carry the exploration on, the path does not eat the budget
        if (framed) {
            uint64_t f = m->frame(m);
            if (f != sess_last) {
                sess_last = f;
                evidence.frame = f;
                if ((attract || play) && m->poke)   // frozen memory: the sessions then observe a modified game
                    for (unsigned z = 0; z < cfg->freeze_n; z++)
                        for (unsigned k = 0; k < cfg->freeze[z].len; k++) m->poke(m, cfg->freeze[z].addr + k, cfg->freeze[z].data[k]);
                if (!burst) core_watch_publish(cfg, m, f, (uint32_t)(f - sess_f0), (uint32_t)sess_limit);   // the live screen also follows the attract/play sessions
                if ((attract || rnd) && cfg->live_frame) core_live_frame(cfg, m, f);
                if (attract && cfg->snap_first && f % 30 == 0 && access(cfg->snap_first, F_OK)) {   // past the plain boot screens: where the runs start
                    DpCoreConfig live = *cfg; live.snap_live = 1;
                    write_snapshot(m, &live, cfg->snap_first, 0);
                }
                if (cfg->pad_file && rnd && m->set_input) {   // a human plays: the player window's pad, at the speed of the real machine
                    static __thread int pfd = -2; static __thread struct timespec due;
                    if (pfd == -2) {
                        pfd = open(cfg->pad_file, O_RDONLY); clock_gettime(CLOCK_MONOTONIC, &due);
                        char rp[1400]; snprintf(rp, sizeof rp, "%s.rate", cfg->pad_file);   // the window's speed ratio is against this
                        FILE *rf = fopen(rp, "w");
                        if (rf) { fprintf(rf, "%u\n", m->frame_ns ? m->frame_ns : 16666667u); fclose(rf); }
                    }
                    uint32_t w3[4] = { 0, 0, 0, 0 }; static __thread uint32_t last_seq, last_load; static __thread int seq_init;   // pad mask, flags (bit 0: mute, bit 1: pause, above bit 8: frame steps), save counter, load counter
                    static __thread uint32_t last_step, last_replay;
                    static __thread DpPlayRecord rec;
                    for (;;) {
                    if (pfd >= 0 && pread(pfd, w3, sizeof w3, 0) != (ssize_t)sizeof w3) memset(w3, 0, sizeof w3);
                    if (m->audio_read) {   // always drained (the buffer must not fill); heard unless muted
                        int16_t au[2 * 1024]; unsigned n = m->audio_read(m, au, 1024);
                        if (n && dp_play_audio) dp_play_audio(au, n, (int)(w3[1] & 1));
                    }
                    int loaded = 0;
                    if (!seq_init) {
                        seq_init = 1; last_seq = w3[2]; last_load = w3[3]; last_step = (w3[1] >> 8) & 0xFFFFu; last_replay = w3[1] >> 24;
                        play_record_start(&rec, m, dp_state_alloc, sh->sbytes);
                        char pp[1400]; snprintf(pp, sizeof pp, "%s.pads", cfg->pad_file);   // the window filters its list with this
                        FILE *pf = fopen(pp, "w");
                        if (pf) { fprintf(pf, "%x %x %d\n", (unsigned)m->input_bits, (unsigned)m->input_bits_ext, (int)m->port2); fclose(pf); }
                        const char *again = getenv("DEEPEEL_PLAY_REPLAY"), *out = getenv("DEEPEEL_PLAY_RECORD");
                        if (again && !(loaded = play_record_load(&rec, m, again, dp_state_alloc, sh->sbytes)))
                            fprintf(stderr, "deepeel: cannot replay %s\n", again);
                        if (out) {   // the previous session's recording is kept aside (it may be the one being replayed)
                            char prev[1500]; snprintf(prev, sizeof prev, "%s.prev", out);
                            rename(out, prev);
                            if (!play_record_open(&rec, out, sh->sbytes)) fprintf(stderr, "deepeel: cannot write %s\n", out);
                        }
                    }
                    else if (w3[2] != last_seq) {   // the player asked for a quick save
                        last_seq = w3[2];
                        const char *qs = getenv("DEEPEEL_PLAY_SAVE");
                        if (qs) write_snapshot(m, cfg, qs, 0);
                    }
                    if (seq_init && w3[3] != last_load) {   // the player asked for another snapshot: its path is in <pad file>.load
                        last_load = w3[3];
                        char lp[1400], path[1300] = { 0 }; snprintf(lp, sizeof lp, "%s.load", cfg->pad_file);
                        FILE *lf = fopen(lp, "r");
                        if (lf) { if (!fgets(path, sizeof path, lf)) path[0] = 0; fclose(lf); }
                        path[strcspn(path, "\r\n")] = 0;
                        const char *why = path[0] ? core_state_refusal(m, path) : NULL;
                        if (why) fprintf(stderr, "deepeel: %s: state refused: %s\n", path, why);
                        const int ok = path[0] && !why && core_load_state(m, path);
                        loaded = ok;
                        if (ok) {
                            play_record_start(&rec, m, dp_state_alloc, sh->sbytes);
                            const char *out = getenv("DEEPEEL_PLAY_RECORD");
                            if (out) play_record_open(&rec, out, sh->sbytes);
                        }
                        if (!ok) fprintf(stderr, "deepeel: cannot load %s\n", path);
                        snprintf(lp, sizeof lp, "%s.ack", cfg->pad_file);   // the window says what became of the request
                        lf = fopen(lp, "w");
                        if (lf) { fprintf(lf, "%u %d\n", last_load, ok); fclose(lf); }
                    }
                    if (seq_init && w3[1] >> 24 != last_replay) {   // the player asked to watch the session again
                        last_replay = w3[1] >> 24;
                        loaded |= play_record_replay(&rec, m);
                    }
                    // paused: wait here, saves and loads still served; a step, a load or a replay lets one frame run, so it is shown
                    if (!(w3[1] & 2) || ((w3[1] >> 8) & 0xFFFFu) != last_step || loaded || (cfg->stop_requested && *cfg->stop_requested)) break;
                    usleep(10000);
                    }
                    last_step = (w3[1] >> 8) & 0xFFFFu;
                    { const uint32_t pad = play_record_pad(&rec, m, w3[0]); m->set_input(m, m->human_pad ? m->human_pad(pad) : pad); }
                    if (rec.n >= rec.written + 60) play_record_flush(&rec);
                    due.tv_nsec += m->frame_ns ? (long)m->frame_ns : 16666667L; if (due.tv_nsec >= 1000000000L) { due.tv_nsec -= 1000000000L; due.tv_sec++; }
                    struct timespec nowt; clock_gettime(CLOCK_MONOTONIC, &nowt);
                    if (nowt.tv_sec > due.tv_sec + 1) due = nowt;   // far behind (a pause): do not run to catch up
                    else clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &due, NULL);
                }
                vid = ++w->path_id;
                // B3: play sessions drop live states into the same pool as the movie: a checkpoint every tas_ckpt_every
                // session frames (bounded by tas_ckpt_cap) continues as a free natural path
                if (play && !burst && !cfg->no_tas_ckpt && !cfg->observe && cfg->tas_ckpt_every && f > sess_f0 && (f - sess_f0) % cfg->tas_ckpt_every == 0 &&
                    (cfg->unbounded || __atomic_load_n(&sh->sess_ckpts, __ATOMIC_RELAXED) < cfg->tas_ckpt_cap)) {
                    uint8_t *cp = dp_state_alloc(sh->sbytes);
                    if (cp) {
                        m->save(m, cp);
                        unsigned ep_ = __atomic_add_fetch(&sh->sess_ckpts, 1, __ATOMIC_RELAXED);
                        pthread_mutex_lock(&sh->mu);
                        queue_push(sh, m, (Pending){ cp, m->pc(m), 0, ckpt_site(m, loc), 0, 0, 0, DP_SRC_SESSION, (uint16_t)(0x8000u | (ep_ < 0x7FFFu ? ep_ : 0x7FFFu)) });
                        pthread_cond_signal(&sh->cv);
                        pthread_mutex_unlock(&sh->mu);
                        loc->sess_ckpts++;
                        if (cfg->ckpt_burst_frames && m->set_input && m->frame) {   // B3: two bursts of pad input from the live state
                            for (unsigned b = 0; b < 2; b++) {
                                uint8_t *bp = dp_state_alloc(sh->sbytes);
                                if (!bp) break;
                                m->save(m, bp);
                                pthread_mutex_lock(&sh->mu);
                                queue_push(sh, m, (Pending){ bp, m->pc(m), 0, 0, SESSION_PLAY + 16u + (unsigned)((loc->sess_ckpts * 3u + b * 5u) % PLAY_PADS(m)), 0, 0, DP_SRC_SESSION });
                                pthread_cond_signal(&sh->cv);
                                pthread_mutex_unlock(&sh->mu);
                                loc->ckpt_bursts++;
                            }
                        }
                    }
                }
                if (attract && cfg->attract_stall && sess_seen) {   // stop after attract_stall frames without new code or data
                    uint64_t cov = sess_cov + (w->cobs.data_new - run_d0) + (m->stream_progress ? m->stream_progress(m) : 0);   // a film being read is progress
                    g_session_progress = cov;
                    if (cov != sess_last_cov) { sess_last_cov = cov; sess_prog_f = f; }
                    else if (f - sess_f0 >= cfg->attract_min && f - sess_prog_f >= cfg->attract_stall) { loc->session_frames += f - sess_f0; loc->session_stalls++; break; }
                }
                if (rnd) {
                    uint64_t c = loc->plain_new_bytes + loc->novelty_new_bytes;
                    if (c != run_c) { run_c = c; run_cf = f; }
                    if (w->cobs.data_new != run_d) { run_d = w->cobs.data_new; run_df = f; }
                    // a run that goes somewhere new is a new starting point: runs started there go deeper
                    random_progress = evidence.seen ? evidence.discoveries : run_c - run_c0 + run_d - run_d0;
                    if (!cur_forced && !(cur_origin & DP_SRC_DYN_FABRICATED) && cfg->snap_min && cfg->snap_dir && cfg->snap_every && f - pad_snap.frame >= cfg->snap_every)
                        sample_pad_state(m, cfg, loc, &evidence, &pad_snap, random_progress, play_k);
                }
                if (rnd && cfg->hot_visits && sh->hot && !cfg->pad_file) {   // a stalled run on a place the runs already passed dozens of times is stopped
                    int64_t hk = m->rom_index(m, m->pc(m));
                    if (hk >= 0) {
                        uint16_t *hc = &sh->hot[((uint32_t)hk >> 6) & ((1u << SITE_BITS) - 1)];
                        unsigned n = __atomic_load_n(hc, __ATOMIC_RELAXED);
                        if (n < 65535) __atomic_store_n(hc, (uint16_t)(n + 1), __ATOMIC_RELAXED);
                        if (n >= cfg->hot_visits && f - sess_f0 >= cfg->random_min && f - sess_prog_f >= 30 && random_progress == sess_last_cov) {
                            RUN_STATS(); loc->session_frames += f - sess_f0; loc->hot_stops++; break;
                        }
                    }
                }
                if (rnd && cfg->random_stall && !cfg->pad_file) {   // a random run ends after random_stall frames without a ROM byte (code or data) new to the process
                    uint64_t cov = random_progress + (m->stream_progress ? m->stream_progress(m) : 0);
                    uint64_t patience = cfg->random_stall;
                    g_session_progress = cov;
                    if (cfg->random_patience && cov)
                        patience += cov >= 64 ? cfg->random_patience : cfg->random_patience * cov / 64;
                    if (cov != sess_last_cov) { sess_last_cov = cov; sess_prog_f = f; }
                    else if (f - sess_f0 >= cfg->random_min && f - sess_prog_f >= patience) { RUN_STATS(); loc->session_frames += f - sess_f0; loc->session_stalls++; break; }
                }
                if ((attract || play) && sess_limit && !cfg->pad_file && f - sess_f0 >= sess_limit) {
                    RUN_STATS();
                    loc->session_frames += f - sess_f0;
                    break;
                }
                if (play && (sess_limit || rnd) && !cfg->pad_file) {   // a random run needs no frame cap to change pads
                    // Checkpoint bursts use a reproducible pseudo-random pad
                    // sequence, changing every four frames. Ordinary sessions
                    // retain their deterministic nine-epoch schedule.
                    unsigned ep = rnd ? (unsigned)((f - sess_f0) / 8u) : burst ? (unsigned)((f - sess_f0) / 4u) :
                        (unsigned)((f - sess_f0) / (sess_limit / 9 ? sess_limit / 9 : 1));
                    if (rnd && (cfg->tas_masks || cfg->tas_masks32) && cfg->tas_frames && ((rnd_k - 32u - cfg->random_first) & 0x3Fu) < cfg->random_movie) {
                        if (f != seg_frame) {   // movie splicing: real play (menus, combos, long walks) applied to a state it was not recorded on
                            const uint64_t g = (f - sess_f0) / 300u, h = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ g ^ 0xc2b2ae35u);
                            const uint64_t at = h % cfg->tas_frames + (f - sess_f0) % 300u;
                            m->set_input(m, at >= cfg->tas_frames ? 0 : cfg->tas_masks32 ? cfg->tas_masks32[at] : cfg->tas_masks[at]);
                            seg_frame = f; loc->play_epochs += (f - sess_f0) % 300u == 0;
                        }
                    }
                    else if (ep != sess_epoch && !(rnd && ep < sess_hold)) {
                        sess_epoch = ep;
                        if (rnd && cfg->random_hold && !cfg->random_walk) {   // now and then a long press (4 to 32 epochs): walking, charging, a held button
                            uint64_t h = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ ep ^ 0x9e3779b9u);
                            sess_hold = h % cfg->random_hold ? 0 : ep + 4u + (unsigned)((h >> 32) % 29u);
                        }
                        unsigned pick = burst ? (unsigned)(keyhash(sess_f0 ^ ((uint64_t)(rnd ? rnd_k : play_k) << 32) ^ ep) % PLAY_PADS(m))
                                              : (ep + play_k) % PLAY_PADS(m);
                        const uint32_t *const pads = m->play_pads ? m->play_pads : play_catalog;
                        uint32_t pm = pads[pick];
                        if (rnd) { uint64_t h = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ ep ^ 0x5bd1e995u); if (h & 1) pm |= pads[(h >> 8) % PLAY_PADS(m)]; if (!(h & 6)) pm = 0;   // chords and idle frames
                            const uint32_t ri = (rnd_k - 32u - cfg->random_first) & 0x3Fu;
                            const uint32_t start = m->input_start ? m->input_start : DP_IN_START;
                            const uint32_t select = m->input_start ? m->input_select : DP_IN_SELECT;
                            if (cfg->random_walk) {
                                // Keep moving for 192 frames, varying jump timing independently.
                                const unsigned phase = ep % 24u;
                                const unsigned leg = ep / 24u;
                                const uint64_t route = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ leg);
                                static const unsigned dirs[] = { DP_IN_RIGHT, DP_IN_RIGHT, DP_IN_LEFT, DP_IN_UP, DP_IN_DOWN };
                                pm = leg == 0 ? DP_IN_RIGHT : dirs[route % 5];
                                if ((phase + (route >> 8)) % 6 < 3) pm |= DP_IN_B1;
                                if (route & 32) pm |= DP_IN_B2;
                                if (phase == 0 && leg % 4u == 0) pm = start;   // again and again: an intro may take a while to accept it
                                if (phase == 1) pm = 0;
                                if (phase == 2) pm = DP_IN_B1;
                            }
                            if (ri < cfg->random_no_start) pm &= ~start;
                            if (ri < cfg->random_no_select) pm &= ~select;
                            if (m->port2 && (ri & 3u) == 3u) pm = (pm & m->input_bits_ext) | ((pm & ~m->input_bits_ext) << DP_IN_PORT2); }   // every fourth run of a snapshot plays as player 2
                        if (rnd && cfg->index_pad && ep < 1u + rnd_k % 4u) pm = cfg->index_pad;
                        if (rnd && f - sess_f0 < cfg->tap_frames) pm = ep & 1u ? 0 : ep & 2u ? DP_IN_B1 : m->input_start ? m->input_start : DP_IN_START;
                        if (evidence.lab) evidence.lab->pad = pm;
                        m->set_input(m, pm);
                        loc->play_epochs++;
                    }
                }
            }
        }
        if (!cfg->unbounded && (attract || play) && steps >= (cfg->max_total ? cfg->max_total / 2 : 400000000u)) { loc->sat_path++; defer_state(sh, m, loc, (Pending){ NULL, 0, cur_forced, 0, p->input, 0, 0, cur_origin, cur_epoch }); loc->session_frames += m->frame(m) - sess_f0; break; }   // a long session shares the budget
        if (p->vector && m->vector_seeds && steps >= 4096) { loc->sat_path++; break; }   // an exception/interrupt handler is short: a longer run is the game itself (forced), which would only pollute the natural coverage
        if (!cfg->unbounded && !tas && !attract && !play && cfg->max_path_steps && steps >= cfg->max_path_steps) { loc->sat_path++; defer_state(sh, m, loc, (Pending){ NULL, 0, cur_forced, 0, p->input, 0, 0, cur_origin, cur_epoch }); break; }
        if (!attract && !play && cur_input && cfg->max_total && steps >= session_cap) { loc->sat_path++; defer_state(sh, m, loc, (Pending){ NULL, 0, cur_forced, 0, p->input, 0, 0, cur_origin, cur_epoch }); break; }
        uint32_t pc = m->pc(m);
        if (cfg->hooks && cfg->hooks->before_step &&
            !cfg->hooks->before_step(cfg->hooks->user, m, pc)) break;
        // the ROM index of pc: nothing writes the machine between here and its run (probes restore it)
        const int64_t pc_rom = m->rom_index(m, pc);
        if (sess_seen) {
            int64_t sk = pc_rom;
            if (sk >= 0 && (size_t)sk < loc->rom_size && !(sess_seen[sk >> 3] & (1u << (sk & 7)))) { sess_seen[sk >> 3] |= (uint8_t)(1u << (sk & 7)); sess_cov++; }
        }
        uint32_t skey, vi = site_slot_at(pc_rom, pc, w->site_n, &skey);
        if (w->stamp[vi] != vid) { w->stamp[vi] = vid; w->visits[vi] = 0; }
        if (!tas && (cfg->visits_per_pc || ((cfg->unbounded || cfg->exact_bounded) && m->state_hash && !cfg->no_exact))) ++w->visits[vi];   // B5 counts visits without a cap
        if (!tas && cfg->visits_per_pc && w->visits[vi] > cfg->visits_per_pc) { loc->sat_loop++; defer_state(sh, m, loc, (Pending){ NULL, 0, cur_forced, 0, p->input, 0, 0, cur_origin, cur_epoch }); break; }
        if ((cfg->unbounded || cfg->exact_bounded) && !tas && m->state_hash && !cfg->no_exact && w->visits[vi] >= 4 && (!(w->visits[vi] & (w->visits[vi] - 1)) || !(w->visits[vi] & 63))) {
            // B5: the pc was revisited 4, 8, 16... and every 64 times on this path (a loop whose period is a frame needs the dense samples); the same machine state at the same pc means
            // the continuation was (or is being) explored already: a spin loop ends here instead of running forever
            // A fabricated branch cannot prove that the same machine state
            // has already been explored by a natural path: the two paths
            // carry different provenance and forced-path cut policies.
            uint64_t ek = (m->state_hash(m) ^ ((uint64_t)pc + 1) * 0x9E3779B97F4A7C15ull ^
                           (cur_forced ? 0xd1b54a32d192ed03ull : 0) ^
                           (attract || play ? keyhash(p->input) : 0)) | 1ull;   // a session goes on past what forks covered: only its own repeat ends it
            pthread_mutex_lock(&sh->mu);
            // An observed session prunes nothing but its own endless repeat, which comes back soon: a long attract of a
            // big machine would otherwise add a key every 64 visits for ever (1 GiB of them in seven minutes on Saturn).
            if (cfg->observe && (attract || play) && sh->exactn >= (1u << 22)) { memset(sh->exactset, 0, sh->exactcap * sizeof *sh->exactset); sh->exactn = 0; }
            int fresh = keyset_insert(&sh->exactset, &sh->exactcap, &sh->exactn, ek);
            pthread_mutex_unlock(&sh->mu);
            if (!fresh) { loc->state_repeats++; break; }
        }
        uint8_t bytes[10] = {0};
        if (m->fetch_n) m->fetch_n(m, pc, bytes, sizeof bytes); else for (unsigned i = 0; i < sizeof bytes; i++) bytes[i] = m->fetch(m, pc + i);
        w->cobs.age++; w->cobs.clock++;
        w->pcring[w->pcring_n++ & 31] = pc;
        DpFlowInfo fi;
        memset(&fi, 0, sizeof fi);
        int have_flow = isa->flow && isa->flow(bytes, pc, &fi);
        int len = have_flow && fi.length ? fi.length : isa->length(bytes[0]);   // flow first: length() is a second full decode
        if (len <= 0) len = 1;
        if (flight) dp_flight_step(flight, pc, bytes, (unsigned)len);
        // nonsense cuts (E2, the GB legacy eviction mutualized): an executed
        // instruction in echo/OAM/I-O space, a RET whose stack left the RAM
        // space, or a slide through pure 00/FF padding ends the path — the
        // executed byte itself stays covered (the legacy rule: cut after the
        // instruction ran), the reason is counted, never silent
        int ns_pc = !cfg->no_nonsense && !tas && !attract && !play && m->cut_pc && m->cut_pc(m, pc);
        int ns_ret = !cfg->no_nonsense && !tas && !attract && !play && m->cut_sp &&
                     have_flow && fi.kind == DP_FLOW_RET;
        if (pc_rom < 0 && outside_rom(sh, cfg, loc, m, pc, bytes, len, cur_forced, cur_origin)) break;
        // technique 7 (restricted form): z80 `ld a,(RAM)` whose value then indexes a ROM table
        // (`ld hl,ROM` + `add hl,de` within 12 bytes): replay the site with each index 0..index_max (default 15, --index-max up to 255)
        uint32_t dl_addr = 0; int dl_idx = 0, dl_width = 1, dl_dreg = -1;
        int dl_len = (m->poke && !cur_forced && !cfg->observe) ? direct_ram_load(m, isa, bytes, &dl_addr, &dl_idx, &dl_width, &dl_dreg) : 0;
        if (dl_len) dl_addr += (uint32_t)dl_width - 1;   // big-endian: the low-order byte is the last; 1 byte elsewhere
        if (!cfg->no_index_replay && dl_len) {
            if (isa->rom_table_follows && isa->rom_table_follows(isa, m, pc, dl_len)) {
                uint32_t addr = dl_addr;
                pthread_mutex_lock(&sh->mu);
                int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, ((uint64_t)addr | ((uint64_t)(m->rom_index(m, pc) + 1) << 24)) | (7ull << 60));   // A7: (site, address)
                pthread_mutex_unlock(&sh->mu);
                if (!fresh) fresh = ctx_rearm(w, cfg, loc, m, (int64_t)m->rom_index(m, pc), 8, 0, w->visits[vi]);   // A2: one more enumeration under a new semantic cell

                uint8_t *tmp = fresh ? dp_state_alloc(sh->sbytes) : NULL;
                if (tmp) m->save(m, tmp);
                unsigned proven = isa->table_proven ? isa->table_proven(isa, m, pc, dl_len) : 0, kmax = cfg->index_max ? cfg->index_max : cfg->unbounded ? 255 : 15;
                unsigned tew = isa->table_entry_width ? isa->table_entry_width : 2u;   // B4: bytes of one table entry (the 68000 lea tables are longs)
                if (!cfg->index_max && !cfg->unbounded && proven * tew > kmax) kmax = proven * tew > 255 ? 255 : proven * tew;   // B4: the whole proven table, index scaled by the entry size
                for (unsigned k = 0; tmp && k <= kmax; k++) {   // B4: --unbounded enumerates the whole byte
                    uint8_t *snap = dp_state_alloc(sh->sbytes);
                    if (!snap) break;
                    m->poke(m, addr, (uint8_t)k);
                    m->save(m, snap);
                    pthread_mutex_lock(&sh->mu);
                    queue_push(sh, m, (Pending){ snap, pc, 0, 0, cur_input, 0, 0, DP_SRC_INDEX });
                    pthread_mutex_unlock(&sh->mu);
                    loc->index_replays++;
                    ctx_note(sh, (int64_t)m->rom_index(m, pc));   // A2: the context counts as productive
                }
                if (tmp) { m->load(m, tmp); free(tmp); }
            }
        }
        // technique 4 (restricted form): a z80 `ld a,(nn)` of RAM that returns a different value on a later
        // visit within one path reads a byte the game updates (RNG, timer); fork it on a few values
        if (!cfg->no_rng_learn && dl_len) {
            uint32_t addr = dl_addr;
            uint8_t v = m->fetch(m, addr);
            int volatile_byte = w->rng_stamp[vi] == path_id && w->rng_last[vi] != v;
            w->rng_stamp[vi] = path_id; w->rng_last[vi] = v;
            int fresh = 0;
            if (volatile_byte) {
                pthread_mutex_lock(&sh->mu);
                fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, ((uint64_t)addr | ((uint64_t)(m->rom_index(m, pc) + 1) << 24)) | (5ull << 60));   // A7: (site, address)
                pthread_mutex_unlock(&sh->mu);
                if (!fresh) fresh = ctx_rearm(w, cfg, loc, m, (int64_t)m->rom_index(m, pc), 10, 0, w->visits[vi]);   // A2: the byte went volatile again under a new semantic cell
            }
            if (fresh) {
                static const uint8_t rv[4] = {0x00, 0x01, 0x80, 0xFF};
                uint8_t *tmp = dp_state_alloc(sh->sbytes);
                if (tmp) m->save(m, tmp);
                for (unsigned k = 0; tmp && k < 4; k++) {
                    uint8_t *snap = dp_state_alloc(sh->sbytes);
                    if (!snap) break;
                    m->poke(m, addr, rv[k]);
                    m->save(m, snap);
                    pthread_mutex_lock(&sh->mu);
                    queue_push(sh, m, (Pending){ snap, pc, 0, 0, cur_input, 0, 0, DP_SRC_RNG });
                    pthread_mutex_unlock(&sh->mu);
                    loc->rng_forks++;
                    ctx_note(sh, (int64_t)m->rom_index(m, pc));   // A2: the context counts as productive
                }
                if (tmp) { m->load(m, tmp); free(tmp); }
            }
        }
        // option bytes: a read of an address the platform gives a finite domain (BIOS soft-DIP settings) is replayed
        // once per value, so the code behind each setting is reached as observed code of that setting
        if (dl_len && m->option_domain && m->poke) {
            uint8_t dom[16];
            unsigned nd = m->option_domain(m, dl_addr, dom, 16);
            if (nd) {
                pthread_mutex_lock(&sh->mu);
                int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben,
                                          ((uint64_t)dl_addr | ((uint64_t)(m->rom_index(m, pc) + 1) << 24)) | (9ull << 60));   // (site, address)
                pthread_mutex_unlock(&sh->mu);
                uint8_t *tmp = fresh ? dp_state_alloc(sh->sbytes) : NULL;
                if (tmp) m->save(m, tmp);
                uint8_t cur = m->fetch(m, dl_addr);
                for (unsigned k = 0; tmp && k < nd; k++) {
                    if (dom[k] == cur) continue;
                    uint8_t *snap = dp_state_alloc(sh->sbytes);
                    if (!snap) break;
                    m->poke(m, dl_addr, dom[k]);
                    m->save(m, snap);
                    m->load(m, tmp);
                    pthread_mutex_lock(&sh->mu);
                    queue_push(sh, m, (Pending){ snap, pc, 0, 0, cur_input, 0, 0, DP_SRC_OPTION });
                    pthread_mutex_unlock(&sh->mu);
                    loc->option_forks++;
                }
                if (tmp) { m->load(m, tmp); free(tmp); }
                if (nd && fresh) ctx_note(sh, (int64_t)m->rom_index(m, pc));
            }
        }
        // technique 3 (learned form): z80 `ld a,(nn)` of RAM straight followed by `cp n` is a signature test;
        // queue a state whose byte already holds n so the matching side runs as natural
        uint32_t sg_addr = 0, sg_val = 0; int sg_w = 1;
        if (!cfg->no_learn_sig && m->poke && !cur_forced && !cfg->observe &&
            ram_signature(m, isa, pc, bytes, dl_len, dl_idx, dl_len ? dl_addr - (uint32_t)dl_width + 1 : 0, dl_width, dl_dreg, &sg_addr, &sg_val, &sg_w)) {
            uint32_t addr = sg_addr; uint32_t sigv = sg_val;
            pthread_mutex_lock(&sh->mu);
            int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben,
                                      ((uint64_t)addr << 32 | sigv) | (3ull << 60));
            pthread_mutex_unlock(&sh->mu);
            if (!fresh) fresh = ctx_rearm(w, cfg, loc, m, (int64_t)m->rom_index(m, pc), 12, 0, w->visits[vi]);   // A2: the same signature test met under a new semantic cell

            if (fresh) {
                uint8_t *tmp = dp_state_alloc(sh->sbytes), *snap = dp_state_alloc(sh->sbytes);
                if (tmp && snap) {
                    m->save(m, tmp);
                    poke_wide(m, addr, sg_w, sigv);
                    m->save(m, snap);
                    m->load(m, tmp);
                    pthread_mutex_lock(&sh->mu);
                    queue_push(sh, m, (Pending){ snap, pc, 0, 0, cur_input, 0, 0, DP_SRC_SIG });
                    pthread_mutex_unlock(&sh->mu);
                    loc->learned_sigs++;
                    ctx_note(sh, (int64_t)m->rom_index(m, pc));   // A2: the context counts as productive
                    snap = NULL;
                }
                free(tmp); free(snap);
            }
        }
        if (cur_forced && !p->vector && !cfg->no_taint_cut && have_flow) {
            // technique 1.b: the inverted flag may have corrupted registers/stack; a transfer whose target comes from them is untrusted
            if (fi.kind == DP_FLOW_INDIRECT) { loc->taint_cut_indirect++; break; }
            if (fi.kind == DP_FLOW_RET) { if (!fdepth) { loc->taint_cut_ret++; break; } fdepth--; }
            else if (fi.call) fdepth++;
        }
        // ramp: a 1-byte $FF (rst $38 on z80/sm83) or $00 inside a long run of the same ROM byte is
        // padding a path slid through (an rst $38 returns into the next $FF, a forked state jumps
        // into the filler): the path keeps going (the code after the run may be a real entry) but
        // the run is not marked as code; counted (pad_unmarked).  TAS playback stays an observation.
        int ramp = !tas && len == 1 && !cfg->no_nonsense && rom_ramp(m, pc, bytes[0]);
        int slid = ramp && ramp_last != UINT32_MAX && pc == ramp_last + 1;
        if (ramp) ramp_last = pc;   // kept across the rst $38 handler, whose ret lands on the next byte
        if (!forced_is_real(cur_forced) && !cfg->no_nonsense && suspect_ends(&suspect, loc, m, pc, bytes, len)) break;
        if (slid) loc->pad_unmarked++;
        else if (!m->observed_fetch || cfg->no_copies) {
            if (w->cobs.snapshot && !cur_forced) {
                for (int i = 0; i < len; i++) {
                    int64_t k = m->rom_index(m, pc + (unsigned)i);
                    if (k >= 0 && (size_t)k < loc->rom_size)
                        snapshot_access(&evidence, (size_t)k, __atomic_load_n(&loc->flags[k], __ATOMIC_RELAXED));
                }
            }
            mark(sh, loc, m, pc, (unsigned)len, cur_forced, cur_origin, w->path_actor);
        }
        if (!cur_forced && isa->imm_ptr && loc->refs) {   // B9: an executed immediate that designates the ROM is a typed reference
            uint32_t imm;
            if (isa->imm_ptr(bytes, &imm)) {
                int64_t ri = m->rom_index(m, imm);
                if (ri >= 0 && (size_t)ri < loc->rom_size && !__atomic_exchange_n(&loc->refs[ri], 1, __ATOMIC_RELAXED)) loc->imm_refs++;
            }
        }
        if (!cur_forced && isa->imm_byte && loc->refs) {   // B9: two nearby 8-bit immediates (either order) forming a ROM address
            uint8_t iv;
            if (isa->imm_byte(bytes, &iv)) {
                if (imm_age <= 3) {
                    uint32_t cand[2] = { (uint32_t)last_imm | (uint32_t)iv << 8, (uint32_t)iv | (uint32_t)last_imm << 8 };
                    for (int ci = 0; ci < 2; ci++) {
                        int64_t ri = cand[ci] >= 0x100 ? m->rom_index(m, cand[ci]) : -1;
                        if (ri >= 0 && (size_t)ri < loc->rom_size && !__atomic_exchange_n(&loc->refs[ri], 1, __ATOMIC_RELAXED)) loc->imm_refs++;
                    }
                }
                last_imm = iv; imm_age = 0;
            } else if (imm_age < 99) imm_age++;
        }
        if (!cfg->no_closure && have_flow && isa->code_table && (fi.kind == DP_FLOW_INDIRECT || fi.kind == DP_FLOW_SEQ)) {   // forced paths too: their registers are concrete (the dispatch helper reached by a forced handler)
            DpCodeTable ct = {0}; uint32_t lp = 0;
            if (isa->code_table(m, pc, bytes, &ct, &lp) && code_table_resolve(m, isa, &ct, NULL)) {
                // a table is closed once per thread: direct-mapped cache of the bases already walked (objects run the same table every frame)
                static __thread uint32_t seen_ct[256];
                uint32_t *slot = &seen_ct[((ct.base * 0x9e3779b1u) >> 24) & 255u], tag = ct.base | 0x80000000u | (uint32_t)ct.stride << 28;
                if (*slot != tag) { *slot = tag; closure_code_table(loc, m, isa, &ct, w->regwalk); }
                // Dispatch forks: every target of the table this path has not executed yet becomes a forced path started in the
                // current state (the handler of an object/mode the film never spawns).  Once per (table, target) globally,
                // never from a forced path (bounded), counted as forks; the RET taint cut ends them.
                if (!cur_forced && !cfg->no_dispatch_forks && m->set_pc && ct.stride && !LEAN_PATH) {
                    uint32_t tg[DP_CODE_TABLE_MAX]; unsigned nt = code_table_targets(m, isa, &ct, tg, DP_CODE_TABLE_MAX);
                    uint8_t *cur = NULL;
                    for (unsigned ti = 0; ti < nt; ti++) {
                        if (covered(loc, m, tg[ti])) continue;
                        uint32_t key = (ct.base * 0x9E3779B1u) ^ (tg[ti] * 0x85EBCA6Bu) ^ 0xD15Fu;
                        pthread_mutex_lock(&sh->mu);
                        uint32_t *cnt = site_count(&sh->sites, key);
                        int first = *cnt == 0; if (first) (*cnt)++;
                        pthread_mutex_unlock(&sh->mu);
                        if (!first) continue;
                        if (!cur) { cur = dp_state_alloc(sh->sbytes); if (!cur) break; m->save(m, cur); }
                        uint8_t *alt = dp_state_alloc(sh->sbytes);
                        if (!alt) break;
                        m->load(m, cur); m->set_pc(m, tg[ti]); m->save(m, alt);
                        Pending q = { alt, tg[ti], 1, skey, cur_input, 0, 0, cur_origin, cur_epoch };
                        pthread_mutex_lock(&sh->mu);
                        queue_push(sh, m, q); loc->forks++; loc->dispatch_forks++;
                        pthread_cond_signal(&sh->cv);
                        pthread_mutex_unlock(&sh->mu);
                    }
                    if (cur) { m->load(m, cur); free(cur); }
                }
            }
        }
        if (!cfg->no_closure && !cur_forced && isa->code_ptr_store) {   // B10: an executed `move.l #routine,<RAM slot>` parks a code address: walk it as an untrusted entry
            uint32_t cp;
            if (isa->code_ptr_store(bytes, &cp) && !(cp & 1u) && m->rom_index(m, cp) >= 0) { closure_walk_untrusted(loc, m, isa, cp, w->regwalk); loc->closure_ptr_stores++; }
            // secure set_pc: the parked address is a plausible entry (an executed instruction stored it as code, aligned, inside the ROM), so
            // the state right here is started there once per address as a forced path (counted forced/suspect, never natural; RET taint cut ends it)
            if (isa->code_ptr_store(bytes, &cp) && !(cp & 1u) && m->rom_index(m, cp) >= 0 && !cfg->no_dispatch_forks && m->set_pc && !LEAN_PATH && !covered(loc, m, cp)) {
                uint32_t key = (cp * 0x85EBCA6Bu) ^ 0xE47121u;
                pthread_mutex_lock(&sh->mu);
                uint32_t *cnt = site_count(&sh->sites, key);
                int first = *cnt == 0; if (first) (*cnt)++;
                pthread_mutex_unlock(&sh->mu);
                uint8_t *cur = first ? dp_state_alloc(sh->sbytes) : NULL, *alt = cur ? dp_state_alloc(sh->sbytes) : NULL;
                if (alt) {
                    m->save(m, cur); m->set_pc(m, cp); m->save(m, alt); m->load(m, cur);
                    Pending q = { alt, cp, 1, skey, cur_input, 0, 0, cur_origin, cur_epoch };
                    pthread_mutex_lock(&sh->mu);
                    queue_push(sh, m, q); loc->forks++; loc->dispatch_forks++;
                    pthread_cond_signal(&sh->cv);
                    pthread_mutex_unlock(&sh->mu);
                }
                free(cur);
            }
        }
        if (!cfg->no_closure && cur_forced && have_flow && (fi.kind == DP_FLOW_COND || fi.kind == DP_FLOW_JUMP || fi.kind == DP_FLOW_CALL)) {   // a forced step ran a real instruction: both sides of its transfer are walked as untrusted entries (the forced state is hypothetical, the A13 data guards apply)
            if (fi.target >= 0) closure_walk_untrusted(loc, m, isa, (uint32_t)fi.target, w->regwalk);
            if (fi.kind != DP_FLOW_JUMP) closure_walk_untrusted(loc, m, isa, pc + fi.length, w->regwalk);
        }
        if (!cfg->no_closure && !cur_forced && have_flow && fi.kind != DP_FLOW_SEQ && fi.kind != DP_FLOW_ILLEGAL) {
            if (fi.target >= 0 && (fi.kind == DP_FLOW_JUMP || fi.kind == DP_FLOW_COND || fi.kind == DP_FLOW_CALL)) closure_walk(loc, m, isa, (uint32_t)fi.target, w->regwalk);
            if (fi.kind == DP_FLOW_COND || (fi.kind == DP_FLOW_INDIRECT && fi.fall && fi.cond >= 0)) closure_walk(loc, m, isa, pc + fi.length, w->regwalk);   // a conditional computed transfer (ARM switch): the other side is plain code
            else if (fi.kind == DP_FLOW_CALL || (fi.kind == DP_FLOW_INDIRECT && fi.call && fi.fall)) closure_walk_untrusted(loc, m, isa, pc + fi.length, w->regwalk);
            uint32_t dispatch_arg = 0;
            int dispatch = fi.kind == DP_FLOW_INDIRECT && isa->table_dispatch ? isa->table_dispatch(bytes, &dispatch_arg) : 0;
            if (dispatch == 1)
                closure_jp_table(loc, m, cfg, isa, pc, dispatch_arg,
                                 w->pcring_n >= 8 ? w->pcring : NULL, w->pcring_n < 32 ? w->pcring_n : 32, w->regwalk);   // a path too young to hold the load is not filtered
            if (dispatch == 2)
                closure_abs_table(loc, m, isa, dispatch_arg, w->regwalk);
            // C3: this executed step seeds a walk carrying the concrete CPU
            // registers (the Sega closure's per-step bootstrapping, generic:
            // DpMachine.get_regs + DpIsa.reg_effect).  Per-site cap on
            // distinct states, global dedup, both counted, never silent.
            if (!cfg->no_closure_regs && m->get_regs && isa->reg_effect) {
                DpRegState cr2;
                if (m->get_regs(m, &cr2)) {
                    RegWalk *rw = w->regwalk;
                    int64_t ri = m->rom_index(m, pc);
                    uint64_t key = ri >= 0 ? (reg_hash(&cr2) ^ ((uint64_t)(uint32_t)ri * 0x9e3779b97f4a7c15ull)) | 1ull : 0;
                    if (ri < 0) { /* RAM-executed code: no site key */ }
                    else if (regwalk_seen(rw, key)) { /* already seeded under this state */ }
                    else if (cfg->closure_seed_cap && !cfg->unbounded && rw->site_seeds[(uint32_t)ri & rw->mask] >= cfg->closure_seed_cap) loc->closure_reg_seed_sat++;
                    else if (!regwalk_insert(rw, key)) loc->closure_reg_set_sat++;
                    else {
                        rw->site_seeds[(uint32_t)ri & rw->mask]++;
                        loc->closure_reg_roots++;
                        closure_walk_regs(loc, m, isa, pc, &cr2, rw);
                    }
                }
            }
        }
        if (!cfg->no_solve && !cur_forced && m->poke && have_flow && !LEAN_PATH) {   // lean replay: no solver window snapshots
            // window: the sequential instructions before a conditional; their start state and RAM reads feed solve_cond
            if (fi.kind == DP_FLOW_COND) { /* closes the window below */ }
            else if (fi.kind != DP_FLOW_SEQ) w->win_on = w->cobs.track = 0;
            else if (!w->win_on && w->visits[vi] <= 16 && cond_ahead(w, isa, pc) && !win_both_natural(w, loc, m, pc)) {   // a pc revisited past 16 times in one path (a delay loop) was solved or failed on its first turns: no more full-state window snapshots
                w->win_kept = dp_mach_keep(m, DP_KEEP_WINDOW) != NULL;
                if (!w->win_kept) m->save(m, w->wsnap);
                w->win_on = 1; w->win_pc = pc; w->win_n = 0; w->win_ni = 0; w->cobs.nram = 0; w->cobs.track = 1;
            }
            if (w->win_on) {
                if (++w->win_n > 8) w->win_on = w->cobs.track = 0;
                for (int i = 1; i < len && w->win_ni < sizeof w->win_imm; i++) w->win_imm[w->win_ni++] = bytes[i];
            }
        }
        if (!cfg->no_event_probes && !cfg->observe && cfg->hooks && cfg->hooks->event_probe && m->rom_index(m, pc) >= 0) {   // observation: queue_push drops these states, so neither they nor their context keys are built
            uint64_t pkey = (uint64_t)m->rom_index(m, pc) + 1;
            int fresh = 0;
            if (!kc_known(w, pkey)) {
                pthread_mutex_lock(&sh->mu);
                fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, pkey);
                pthread_mutex_unlock(&sh->mu);
                kc_add(w, pkey);
            }
            int rearm = 0;
            int64_t pri = m->rom_index(m, pc);
            if (!fresh && ctx_rearm(w, cfg, loc, m, pri, 11, 0, w->visits[vi])) fresh = rearm = 1;
            // B1: a site that produced probes is re-armed when it is reached under another semantic cell (the RAM the
            // code has been seen to read), up to probe_ctx_cap contexts per site (saturation counted, never silent)
            if (fresh) {
                unsigned k = 0;
                m->pad_full = cfg->pad_full;
                uint8_t *snap = dp_state_alloc(sh->sbytes);
                int any = 0;
                while (snap && cfg->hooks->event_probe(cfg->hooks->user, m, pc, bytes, k++, snap)) {
                    any = 1;
                    pthread_mutex_lock(&sh->mu);
                    {
                        queue_push(sh, m, (Pending){ snap, pc, 0, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, DP_SRC_PROBE });
                        loc->event_probes++;
                        pthread_cond_signal(&sh->cv);
                        snap = dp_state_alloc(sh->sbytes);
                    }
                    pthread_mutex_unlock(&sh->mu);
                }
                free(snap);
                loc->event_probe_arms++;   // P9: an arm, not a variant — variants are counted per queued state below
                if (any) ctx_note(sh, pri);
                if (any && rearm) loc->probe_rearms++;
                if (any && !rearm) loc->event_probe_sites++;
            }
        }
        if (cfg->hooks && (cfg->hooks->irq_alt || cfg->hooks->irq_source_alt) && !LEAN_PATH &&
            m->rom_index(m, pc) >= 0 && !__atomic_load_n(&sh->hold, __ATOMIC_RELAXED)) {   // lean replay: no IRQ-jitter snapshots on the live movie path; none either while the queue is full (the key is not spent)
            // delay d = 1 is the plain IRQ fork; d = 2..3 is technique 9 (temporal
            // perturbation: the interrupt lands a few instructions later).  The hook
            // answers 0 unless an interrupt is pending, so the per-(site, delay) key is
            // spent only when a fork is really produced.
            unsigned nsources = cfg->hooks->irq_source_alt ? cfg->hooks->irq_source_count : 1u;
            uint64_t ready = cfg->hooks->irq_source_alt && cfg->hooks->irq_source_ready ?
                cfg->hooks->irq_source_ready(cfg->hooks->user, m) : ~0ull;
            for (unsigned source = 0; ready && source < nsources; source++) {
              if (source < 64 && !(ready >> source & 1u)) continue;
              for (unsigned d = 1; d <= (cfg->no_irq_jitter ? 1u : 3u); d++) {
                int64_t iri = (int64_t)m->rom_index(m, pc);
                uint64_t sub = ((uint64_t)d << 40) |
                    (cfg->hooks->irq_source_alt ? ((uint64_t)(source + 1u) << 48) : 0);
                uint64_t ikey = ((uint64_t)iri + 1) | sub;
                int known = 0, rearmed = 0;   // (site, delay) already forked: skip the costly hook and the 17 KiB snapshot
                int hooked = 0;   // the hook already ran into w->irqscratch (nothing pending => no shared state is touched)
                if (kc_known(w, ikey)) known = 1;
                else {
                    if (!w->irqscratch) w->irqscratch = dp_state_alloc(sh->sbytes);
                    if (!w->irqscratch) break;
                    int available = cfg->hooks->irq_source_alt ?
                        cfg->hooks->irq_source_alt(cfg->hooks->user, m, source, d, w->irqscratch) :
                        cfg->hooks->irq_alt(cfg->hooks->user, m, d, w->irqscratch);
                    if (!available) break;
                    hooked = 1;
                    pthread_mutex_lock(&sh->mu);
                    if (sh->probecap) { size_t h = keyhash(ikey) & (sh->probecap - 1); while (sh->probeset[h]) { if (sh->probeset[h] == ikey) { known = 1; break; } h = (h + 1) & (sh->probecap - 1); } }
                    pthread_mutex_unlock(&sh->mu);
                    if (known) kc_add(w, ikey);
                }
                if (known) { if (ctx_rearm(w, cfg, loc, m, iri, 13, sub, w->visits[vi])) rearmed = 1; else continue; }   // A2: one more interrupt landing under a new semantic cell
                uint8_t *snap = dp_state_alloc(sh->sbytes);
                if (!snap) break;
                if (hooked) memcpy(snap, w->irqscratch, sh->sbytes);
                else {
                    int available = cfg->hooks->irq_source_alt ?
                        cfg->hooks->irq_source_alt(cfg->hooks->user, m, source, d, snap) :
                        cfg->hooks->irq_alt(cfg->hooks->user, m, d, snap);
                    if (!available) { free(snap); break; }
                }
                uint32_t packed = 0;
                if (sh->sbytes >= DP_PACK_MIN) {   // outside the lock: comparing megabytes there stops every worker
                    uint8_t *small = state_pack(sh, m, snap, &packed);
                    if (small && packed) { free(snap); snap = small; } else { free(small); packed = 0; }
                }
                pthread_mutex_lock(&sh->mu);
                int fresh = rearmed || keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, ikey);
                if (fresh) kc_add(w, ikey);
                if (!fresh) free(snap);
                else {
                    queue_push(sh, m, (Pending){ snap, pc, 0, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, DP_SRC_IRQ, .packed = packed });
                    if (d == 1) loc->irq_forks++; else loc->jitter_forks++;
                    ctx_note(sh, iri);   // A2: the context counts as productive
                    pthread_cond_signal(&sh->cv);
                }
                pthread_mutex_unlock(&sh->mu);
              }
            }
        }
        int stack_cond = have_flow && fi.cond >= 0 && m->invert_condition &&
                         ((fi.kind == DP_FLOW_CALL && fi.call) ||
                          (fi.kind == DP_FLOW_COND && fi.target < 0));
        int cond = have_flow && fi.kind == DP_FLOW_COND && fi.target >= 0 &&
                   (!fi.replay_condition || m->invert_condition);
        if (LEAN_PATH) { cond = 0; stack_cond = 0; }
        if (cond && cfg->fork_site_cap && !cur_epoch && w->capped[site_slot(m, pc, w->site_n, NULL)] == skey) { loc->sat_site++; cond = 0; }   // site already saturated: no snapshot, no lock
        #define PRE_DROP() do { if (!pre_kept) free(pre); } while (0)
        uint8_t *pre = NULL;
        uint32_t pre_packed = 0;
        int pre_kept = 0;   // `pre` is the machine's own snapshot: copied only when the fork is queued
        // a conditional revisited many times in one path (a delay loop of 10^5..10^6 iterations) forks on its first turns, then
        // on powers of two only: the exit side it would queue later is the same code, and a full-state snapshot per iteration
        // (12 MiB on the Saturn) made such a boot crawl at 3k steps/s.  Counted with pruned-covered, never silent.
        if (cond && !stack_cond && w->visits[vi] > 8 && (w->visits[vi] & (w->visits[vi] - 1))) { loc->pruned_covered++; cond = 0; }
        // both sides already covered by natural paths: the fork is pruned below whatever side is taken, so the
        // full-state snapshot is not made (pruned_covered is counted all the same)
        int pre_skip = cond && !stack_cond && covered_at(loc, m, pc + (uint32_t)len, forced_deeper(cur_forced)) && covered_at(loc, m, (uint32_t)fi.target, forced_deeper(cur_forced));   // covered by any path (natural or forced): the post-step test below prunes exactly the same forks, so the 12 MiB snapshot of a delay-loop iteration is never taken
        if ((cond || stack_cond) && !pre_skip && cur_forced >= DP_FORCED_LEVELS && !cfg->unbounded) { loc->depth_cut++; cond = 0; stack_cond = 0; }
        if ((cond || stack_cond) && !pre_skip && __atomic_load_n(&sh->hold, __ATOMIC_RELAXED)) { loc->fork_postponed++; cond = 0; stack_cond = 0; }
        if ((cond || stack_cond) && !pre_skip) {
            pre = (uint8_t *)dp_mach_keep(m, DP_KEEP_FORK);
            pre_kept = pre != NULL;
            if (!pre && (pre = dp_state_alloc(sh->sbytes))) m->save(m, pre);
            if (!pre) { cond = 0; stack_cond = 0; }
        }
        if (tas && !tas_shift && sh->pc_state != 2 && (!m->executes || m->executes(m))) pc_trace_row(sh, m, pc);
        if (w->cobs.snapshot && w->cobs.snapshot->reads)
            w->cobs.snapshot_reader = pc_rom;
        if (evidence.lab) {
            IndexLab *lab = evidence.lab;
            if (lab->active && ++lab->age > INDEX_WINDOW) lab->active = 0;
            if (!cur_forced && w->cobs.snapshot_reader >= 0)
                index_probe(w, lab, (size_t)w->cobs.snapshot_reader, evidence.frame, cfg->unbounded);
        }
        if (!m->run(m)) { PRE_DROP(); break; }
        // A machine that recompiles straight runs executed `ran` instructions: the kernel marks the ones
        // behind the first as it would have marked them step by step.
        const unsigned ran = m->ran && have_flow && fi.kind == DP_FLOW_SEQ ? m->ran : 1;
        if (ran > 1 && ran_inside(sh, w, cfg, loc, m, pc, (unsigned)len, ran, cur_forced, cur_origin, sess_seen, &sess_cov,
                                  &evidence, &suspect, flight, !cfg->no_nonsense && !tas && !attract && !play, &pad_slide)) {
            PRE_DROP(); break;
        }
        if (!cur_forced && have_flow && fi.kind == DP_FLOW_INDIRECT && loc->jtent) jt_note(&w->cobs, m);
        if (stack_cond) {
            const int post_kept = pre_kept && dp_mach_keep(m, DP_KEEP_CURRENT) != NULL;
            uint8_t *post = post_kept ? NULL : dp_state_alloc(sh->sbytes);
            if (post || post_kept) {
                uint32_t actual = m->pc(m);
                if (post_kept) m->rewind(m, DP_KEEP_FORK);
                else { m->save(m, post); m->load(m, pre); }
                CopyObs saved = w->cobs;
                obs_forced(&w->cobs, forced_deeper(cur_forced));
                if (m->invert_condition(m, fi.cond) && m->run(m)) {
                    uint32_t other = m->pc(m);
                    if (other != actual && !(covered(loc, m, other) && covered(loc, m, actual)) &&
                        (!cfg->hooks || !cfg->hooks->veto_fork || cfg->hooks->veto_fork(cfg->hooks->user, m, pc, other))) {
                        uint8_t *alt = dp_state_alloc(sh->sbytes);
                        if (alt) {
                            m->save(m, alt);
                            Pending q = { alt, other, forced_deeper(cur_forced), skey, cur_input, 0, 0, cur_origin, cur_epoch };
                            q.call_depth = cur_forced ? fdepth : 0;
                            if (other != pc + (uint32_t)len) {
                                if (fi.call) q.call_depth++;
                                else if (q.call_depth) q.call_depth--;
                            }
                            int defer = 0;
                            pthread_mutex_lock(&sh->mu);
                            uint32_t *cnt = site_count(&sh->sites, skey ^ ((uint32_t)cur_epoch * 0x9E3779B1u));
                            if (!cfg->fork_site_cap || *cnt < cfg->fork_site_cap) {
                                queue_push(sh, m, q);
                                (*cnt)++; loc->forks++;
                                pthread_cond_signal(&sh->cv);
                            } else { loc->sat_site++; defer = 1; }
                            pthread_mutex_unlock(&sh->mu);
                            if (defer) defer_state(sh, m, loc, q);
                        }
                    }
                }
                w->cobs = saved;
                if (post_kept) m->rewind(m, DP_KEEP_CURRENT); else m->load(m, post);
                free(post);
            }
            PRE_DROP(); pre = NULL;
        }
        if (w->cobs.mapper_w) {
            w->cobs.mapper_w = 0;
            if (!cfg->no_bank_forks && m->bank_view && !tas && !w->cobs.forced && !LEAN_PATH) {   // a lean path drops its forks: no state is saved for them
                // B7: a write into the ROM window is a mapper register: fork once per (site, bank) on every ROM block this
                // site has not shown yet, in the state the game really reached (bounded per site, saturation counted)
                unsigned nb = (unsigned)(loc->rom_size / 0x4000), made = 0;
                int64_t site = m->rom_index(m, pc);
                uint8_t *cur = nb > 1 ? dp_state_alloc(sh->sbytes) : NULL;
                if (cur) m->save(m, cur);
                for (unsigned b = 0; cur && b < nb; b++) {
                    uint64_t bk = ((uint64_t)(site + 1) << 20 ^ (uint64_t)b * 0x9E3779B97F4A7C15ull) & ((1ull << 60) - 1);
                    uint64_t key = (keyhash(bk) & ((1ull << 60) - 1)) | (13ull << 60);
                    pthread_mutex_lock(&sh->mu);
                    int known = 0;
                    if (sh->probecap) {
                        size_t h = keyhash(key) & (sh->probecap - 1);
                        while (sh->probeset[h]) {
                            if (sh->probeset[h] == key) { known = 1; break; }
                            h = (h + 1) & (sh->probecap - 1);
                        }
                    }
                    pthread_mutex_unlock(&sh->mu);
                    if (known) continue;
                    int over_cap = cfg->bank_fork_cap && made >= cfg->bank_fork_cap;
                    if (over_cap) {
                        loc->bank_fork_sat++;
                        if (!cfg->state_dir) break;
                    }
                    uint8_t *snap = dp_state_alloc(sh->sbytes);
                    if (!snap) break;
                    int ok = m->bank_view(m, b);
                    if (ok) m->save(m, snap);
                    if (!ok) { m->load(m, cur); free(snap); continue; }
                    if (over_cap) {
                        Pending q = { snap, m->pc(m), 0, (uint32_t)(site + 1), cur_input, 0, 0, DP_SRC_BANK };
                        defer_state(sh, m, loc, q);
                        m->load(m, cur);
                        continue;
                    }
                    pthread_mutex_lock(&sh->mu);
                    int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, key);
                    if (fresh) {
                        queue_push(sh, m, (Pending){ snap, m->pc(m), 0, (uint32_t)(site + 1), cur_input, 0, 0, DP_SRC_BANK });
                        pthread_cond_signal(&sh->cv);
                    } else free(snap);
                    pthread_mutex_unlock(&sh->mu);
                    m->load(m, cur);
                    if (fresh) { loc->bank_forks++; made++; }
                }
                free(cur);
            }
        }
        if (ns_pc) { loc->nonsense_pc++; break; }
        if (ns_ret && m->cut_sp(m)) { loc->nonsense_sp++; break; }
        // A forced path ends where no game goes: an instruction the CPU cannot continue from, or a software break.
        if (cur_forced && !cfg->no_nonsense &&
            ((have_flow && fi.kind == DP_FLOW_ILLEGAL && !fi.fall) || (isa->trap && isa->trap(bytes)))) { loc->trap_cuts++; break; }
        if (!cfg->no_nonsense && !tas && !attract && !play) {
            // padding slide: an executed instruction inside a pure 00/FF run — the
            // code after the run is often the point of a forced entry, so keep going,
            // but garbage loops stay bounded (the 32-byte window keeps short real
            // NOP loops alive).  Whatever the instruction's length: 00 and FF are
            // one byte on a Z80, two or four on a 65816.  A forced path gets a
            // short allowance that handler instructions in between do not refill.
            int inpad = bytes[0] == 0x00 || bytes[0] == 0xFF;
            for (int i = 1; i < len && inpad; i++) inpad = m->fetch(m, pc + (uint32_t)i) == bytes[0];
            for (int i = -16; i <= 16 && inpad; i++) {
                if (!i) continue;
                uint8_t b = m->fetch(m, pc + (uint32_t)i);
                inpad = b == 0x00 || b == 0xFF;
            }
            if (inpad) { if (++pad_slide > (cur_forced ? DP_FORCED_PAD_STEPS : 4096u)) { loc->pad_cuts++; break; } }
            else if (!cur_forced) pad_slide = 0;
        }
        steps++; slice_steps++;
        if (held) {   // A26: a held-pad session path (and its forks) spends its own budget, never the shared one
            if (!(++loc->session_steps & 4095)) __atomic_fetch_add(&sh->session_steps, 4096, __ATOMIC_RELAXED);
            if (cfg->held_steps && ++held_n > cfg->held_steps) { loc->held_stops++; break; }
        } else if (attract || play) { if (!(++loc->session_steps & 4095)) __atomic_fetch_add(&sh->session_steps, 4096, __ATOMIC_RELAXED); }   // a long session has its own budget: it neither spends nor waits for the shared one
        else if (++w->step_batch == 256) { __atomic_fetch_add(&sh->steps, 256, __ATOMIC_RELAXED); w->step_batch = 0; }
        if (cfg->hooks && cfg->hooks->after_step) cfg->hooks->after_step(cfg->hooks->user, m, pc);
        if (ran > 1) {   // the instructions inside the run spend the budgets like steps
            const unsigned extra = ran - 1;
            steps += extra; slice_steps += extra;
            if (held) {
                loc->session_steps += extra;
                if ((loc->session_steps & 4095) < extra) __atomic_fetch_add(&sh->session_steps, 4096, __ATOMIC_RELAXED);
                if (cfg->held_steps && (held_n += extra) > cfg->held_steps) { loc->held_stops++; PRE_DROP(); break; }
            } else if (attract || play) {
                loc->session_steps += extra;
                if ((loc->session_steps & 4095) < extra) __atomic_fetch_add(&sh->session_steps, 4096, __ATOMIC_RELAXED);
            } else if ((w->step_batch += extra) >= 256) { __atomic_fetch_add(&sh->steps, 256, __ATOMIC_RELAXED); w->step_batch -= 256; }
        }
        if (cond) {
            uint32_t after = m->pc(m);
            uint32_t fall = pc + (uint32_t)len, tgt = (uint32_t)fi.target;
            uint32_t other = after == tgt ? fall : tgt;
            if (after != tgt && after != fall) { PRE_DROP(); continue; }   // an IRQ intervened
            // pre_skip: no snapshot exists, so nothing can be queued — even if the step moved the mapping since (a CALL
            // pushing onto a mapper register) and the same addresses now look uncovered
            if (pre_skip || (covered_at(loc, m, other, forced_deeper(cur_forced)) && covered_at(loc, m, after, forced_deeper(cur_forced)))) {
                // A9: an other side covered only by forced paths is still unproven as natural: try to solve it
                if (w->win_on && w->cobs.nram && !covered_natural(loc, m, other) && solve_cond(w, cfg, pc, other, cur_input)) { loc->promoted_forced++; PRE_DROP(); }
                else { loc->pruned_covered++; PRE_DROP(); }
            } else if (cfg->hooks && cfg->hooks->veto_fork &&
                       !cfg->hooks->veto_fork(cfg->hooks->user, m, pc, other)) {
                loc->hook_vetoed++; PRE_DROP();
            } else if (w->win_on && w->cobs.nram && !covered(loc, m, other) && solve_cond(w, cfg, pc, other, cur_input)) {
                PRE_DROP();   // proved a legal way to the other side: no forced inversion
            } else {
                // A delayed conditional must execute its slot against the alternate
                // destination. Restore the natural path after capturing those effects.
                if (fi.replay_condition) {
                    const int live_kept = pre_kept && dp_mach_keep(m, DP_KEEP_CURRENT) != NULL;
                    if (pre_kept && !live_kept) { loc->pending_dropped++; continue; }
                    uint8_t *live = live_kept ? NULL : dp_state_alloc(sh->sbytes);
                    if (!live && !live_kept) { PRE_DROP(); loc->pending_dropped++; continue; }
                    if (live_kept) m->rewind(m, DP_KEEP_FORK);
                    else { m->save(m, live); m->load(m, pre); }
                    CopyObs saved = w->cobs;
                    obs_forced(&w->cobs, forced_deeper(cur_forced));
                    int replayed = m->invert_condition(m, fi.cond) && m->run(m) && m->pc(m) == other;
                    if (replayed) { if (live_kept) pre = (uint8_t *)dp_mach_keep(m, DP_KEEP_FORK); else m->save(m, pre); }
                    w->cobs = saved;
                    if (live_kept) m->rewind(m, DP_KEEP_CURRENT); else m->load(m, live);
                    free(live);
                    if (!replayed) { PRE_DROP(); continue; }
                }
                uint64_t pk = 0;
                if (!cfg->no_proj && m->ctx_reg_hash && loc->live && w->pcache) {   // A5: the memo before the locks: a (site, projection) key once spent stays spent (the shared set only grows)
                    pk = proj_key(loc, m, pc, other) ^ 0xC11C11C11ull;
                    if (w->pcache[keyhash(pk) & (w->pcap - 1)] == pk + 1) { loc->proj_pruned++; PRE_DROP(); continue; }
                }
                // the cell scan reads this worker's machine only: computed before the shared lock
                const int cells = cfg->cell_hi > cfg->cell_lo || !cfg->no_cells;
                const uint64_t cell = cells ? cell_key(cfg, sh->ramread, m, other) : 0;
                pthread_mutex_lock(&sh->mu);
                int64_t sk_ = m->rom_index(m, pc);
                uint32_t *cnt = site_count(&sh->sites, (sk_ >= 0 ? (uint32_t)sk_ + 1u : (pc | 0x80000000u)) ^ ((uint32_t)cur_epoch * 0x9E3779B1u));   // B3: the cap restarts in each checkpoint epoch   // A5: per ROM site (bank-aware), not per pc
                int pushed = 0;
                if (cells) {
                    if (cell_insert(sh, cell)) loc->cells++;
                    else { loc->cell_pruned++; pthread_mutex_unlock(&sh->mu); PRE_DROP(); continue; }
                }
                if (!cfg->no_proj && m->ctx_reg_hash && loc->live) {   // C11: the same target under the same projected context was queued already
                    if (!cell_insert(sh, pk ? pk : proj_key(loc, m, pc, other) ^ 0xC11C11C11ull)) { loc->proj_pruned++; pthread_mutex_unlock(&sh->mu); PRE_DROP(); continue; }
                    else if (w->pcache && pk) w->pcache[keyhash(pk) & (w->pcap - 1)] = pk + 1;   // A5: remember the freshly spent key
                }
                if (pre_kept && cfg->fork_site_cap && *cnt >= cfg->fork_site_cap && !defer_keeps(sh)) pre = NULL;   // saturated and recorded nowhere: no copy
                else if (pre_kept) {   // the fork is retained: only now is its state copied, outside the lock
                    pthread_mutex_unlock(&sh->mu);
                    pre = state_pack(sh, m, pre, &pre_packed); pre_kept = 0;
                    if (!pre) { loc->pending_dropped++; continue; }
                    pthread_mutex_lock(&sh->mu);
                    cnt = site_count(&sh->sites, (sk_ >= 0 ? (uint32_t)sk_ + 1u : (pc | 0x80000000u)) ^ ((uint32_t)cur_epoch * 0x9E3779B1u));   // the table may have moved
                }
                if (cfg->fork_site_cap && *cnt >= cfg->fork_site_cap) {
                    loc->sat_site++;
                    if (!cur_epoch) {
                        w->capped[site_slot(m, pc, w->site_n, NULL)] = skey;   // the fast path above skips the site from now on
                        pthread_mutex_unlock(&sh->mu);   // defer_state takes the lock itself
                        defer_state(sh, m, loc, (Pending){ pre, other, forced_deeper(cur_forced), (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, cur_origin, cur_epoch, .packed = pre_packed });
                        pre = NULL;   // P7: the capped fork joins the deferred frontier (the defer owns the snapshot; it is kept for --resume, never re-run here)
                        pthread_mutex_lock(&sh->mu);
                    }
                }
                else {
                    queue_push(sh, m, (Pending){ pre, other, forced_deeper(cur_forced), (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, cur_origin, cur_epoch, .packed = pre_packed });
                    (*cnt)++;
                    if (cur_epoch && cfg->fork_site_cap && *site_count(&sh->sites, sk_ >= 0 ? (uint32_t)sk_ + 1u : (pc | 0x80000000u)) >= cfg->fork_site_cap) loc->epoch_forks++;   // B3: a fork the cap would have refused outside any epoch
                    loc->forks++;
                    pushed = 1;
                    pthread_cond_signal(&sh->cv);
                }
                pthread_mutex_unlock(&sh->mu);
                if (!pushed) PRE_DROP();
                #undef PRE_DROP
            }
        }
        if (fi.kind == DP_FLOW_COND) w->win_on = w->cobs.track = 0;
    }
    w->win_on = w->cobs.track = 0;
    // A movie stopped before its last frame still reports how far it got: a desync seen on screen is judged there.
    if (tas && tas_shift == 0 && !tas_ended && __atomic_load_n(&sh->halt, __ATOMIC_RELAXED))
        core_tas_finish(cfg, sh, m, m->frame(m), tas_stalled_at, tas_stalled_at ? tas_last_new : cfg->tas_stall_frames ? sess_prog_f : 0, sess_cov, 1);
    if (flight) {
        w->cobs.flight = NULL;
        dp_flight_destroy(flight);
        flight = NULL;
    }
    w->cobs.snapshot = NULL;
    free(evidence.seen);
    free(evidence.touch);
    if (evidence.lab) {
        IndexLab *lab = evidence.lab;
        fprintf(stderr, "index domains: sites %u trials %u rejected %u hints %u collisions %u saturated %u\n",
                lab->used, lab->trials, lab->rejected, lab->count, lab->collisions, lab->saturated);
        index_stop(lab->runner);
        free(lab->state);
        if (lab->unavailable) fprintf(stderr, "deepeel: independent index machine unavailable\n");
        free(lab);
    }
    free(evidence.tables);
    free(evidence.reads);
    free(recent);
    free(sess_seen);
}


uint32_t *dp_pic_buf(unsigned slot) {
    static __thread uint32_t *bufs[8];
    if (slot >= 8) abort();
    if (!bufs[slot]) { bufs[slot] = malloc(DP_PICTURE_MAX * sizeof *bufs[slot]); if (!bufs[slot]) abort(); }
    return bufs[slot];
}
