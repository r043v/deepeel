// core.c: generic exploration kernel over DpMachine + DpIsa (see core.h).
#include "../core/screencmp.h"
#include <sys/stat.h>
#include <unistd.h>
#include "core_internal.h"
#include "flightrec.h"
#include "stop.h"
#include "tasshot.h"
#include <lz4.h>
#include "../core/sha1.h"
#include "../core/desync.h"
#include "../report/report.h"
// weak: the standalone kernel tests link without the framebuffer watch (src/gui/fbwatch.c)
extern void dp_watch_frame(const uint32_t *argb, int w, int h, uint64_t frame, uint32_t movie_frame, uint32_t total, int done) __attribute__((weak));
extern int  dp_fb_ref_configured(void) __attribute__((weak));
extern void dp_fb_sync_gate(uint64_t frame) __attribute__((weak));
extern void dp_tasshot_capture(uint64_t, const char *, const uint32_t *, int, int) __attribute__((weak));
extern int dp_tasshot_finish(const char *, const DpTasSummary *) __attribute__((weak));
extern void dp_watch_audio(const int16_t *stereo, unsigned frames) __attribute__((weak));   // the sound of the frame about to be published (44.1 kHz stereo)

extern uint32_t dp_pce_trace_clock(void) __attribute__((weak));   // the PCE machine's CPU cycle at the traced instruction (pcemach.c)
static void flight_sigusr1(int sig) { (void)sig; dp_flight_global_request_dump(); }

#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>


// C13: dense RAM index of an address (the machine's own, else the low 16 bits); -1 outside RAM
static inline int64_t ridx(DpMachine *m, uint32_t a) { return m->ram_index ? m->ram_index(m, a) : (int64_t)(a & 0xFFFF); }
static inline uint32_t rsize(DpMachine *m) { return m->ram_size ? m->ram_size : 0x10000u; }
static inline uint32_t raddr(DpMachine *m, uint32_t i) { return m->ram_addr ? m->ram_addr(m, i) : i; }
// the byte of RAM index i: straight from the platform's contiguous view when it has one, else through fetch
static inline uint8_t rbyte(DpMachine *m, const uint8_t *view, uint32_t i) { return view && i < m->ram_view_len ? view[i] : m->fetch(m, raddr(m, i)); }
// A3: per-site tables (visits, capped, rng) keyed on the ROM index (bank-aware), folded when the ROM exceeds the table
#define RAMREAD_BLOCK 12u
#define SITE_BITS 20u
static inline uint32_t site_slot(DpMachine *m, uint32_t pc, uint32_t n, uint32_t *key) {
    int64_t k = m->rom_index(m, pc);
    uint32_t kk = k >= 0 ? (uint32_t)k + 1u : (pc | 0x80000000u);
    if (key) *key = kk;
    if (k >= 0 && (uint64_t)k < n) return (uint32_t)k;
    return (uint32_t)((kk * 2654435761u) >> 8) & (n - 1);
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
    free(r->flags);
    free(r->prov);
    free(r->jtent); free(r->isa_mode); free(r->dest); free(r->spec); free(r->refs); free(r->page_win); free(r->inferred); free(r->live);
    free(r->src_flags); free(r->reg_slot); free(r->reg_reads); free(r->reg_writes); free(r->reg_vals);
    free(r->first_seen); free(r->first_actor); free(r->hits);
    memset(r, 0, sizeof *r);
}


typedef struct {
    DpMachine *m;
    DpCoreResult *r;
    int64_t last_rom;     // ROM index of the oldest unconsumed ROM read (FIFO head), -1 when empty
    uint8_t last_val;     // its value
    int64_t rq_idx[8]; uint8_t rq_val[8]; unsigned rq_n;   // A2: pending ROM reads, paired in order with the writes they feed (move.w/.l = 2/4 reads then 2/4 writes)
    uint8_t *fed;         // 64 KiB bitmap: CPU addresses written by a natural verbatim ROM copy
    uint16_t origin;
    int forced;           // the current path is a forced fork: speculative state
    int mapper_w;         // B7: the instruction just run wrote into the ROM address window (a mapper register)
    int age;              // instructions since that read; a stale read is not a copy
    // technique 6: a sequential ROM read stream and the RAM writes it feeds
    int64_t run_lo, run_hi;
    uint32_t run_writes;
    int run_sweep;         // the current read run is a whole-ROM style sweep (checksum, hash): its bytes are not "data read"
    int no_decompress;
    // technique 1 (solve): non-ROM addresses read inside the current window
    uint32_t ram[4]; unsigned nram; int track;
    uint8_t *ramread;     // technique 8: 64 KiB bitmap of non-ROM data addresses any path has read (the semantic cell)
    uint64_t *ctx_epoch;  // A2: shared cell-context epoch, to invalidate the per-worker memo
    uint32_t *fedsrc;     // parallel to fed: rom index + 1 of the source byte of that copy
    uint32_t *fedprod;    // rom index + 1 of the last ROM cell read before a non-copy store (approximate producer)
    uint64_t data_new;   // ROM bytes this worker was the first to mark as data
    DpFlightRec *flight; // generic flight recorder (NULL outside active replay)
} CopyObs;

#define RUN_MIN 16
#define SWEEP_MIN 4096                 // a sequential read run this long with (almost) no writes is a sweep, not a table read
#define SRC_SWEEP    (1u << 16)        // src_flags: byte read only by a sweep (never counted as known data)
#define SRC_RUNFRESH (1u << 17)        // src_flags: DATA freshly set by the current run (undone if the run turns out a sweep)
// the machine state as a file, restartable with --from-state; atomic: a supervisor never reads a half-written one.
// A machine with shots writes `path` as a ".png" (replacing a ".state" suffix)
void core_snapshot(DpMachine *m, const char *path) {
    if (m->shot_save) {
        size_t n = strlen(path);
        if (n > 6 && !strcmp(path + n - 6, ".state")) n -= 6;
        else if (n > 4 && !strcmp(path + n - 4, ".png")) n -= 4;
        char png[720];
        if (snprintf(png, sizeof png, "%.*s.png", (int)n, path) >= (int)sizeof png || !m->shot_save(m, png))
            fprintf(stderr, "deepeel: cannot write the snapshot %s\n", png);
        return;
    }
    if (!m->state_bytes || !m->save) return;
    uint32_t n = m->state_bytes(m); uint8_t *b = malloc(n ? n : 1);
    char tmp[720]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = b ? fopen(tmp, "wb") : NULL;
    if (f) { m->save(m, b); int ok = fwrite(b, 1, n, f) == n; if (fclose(f) || !ok || rename(tmp, path)) unlink(tmp); }
    free(b);
}
// closes the current stream: a long one whose RAM output is not 1:1 is a decompressor input
static void run_flush(CopyObs *o) {
    if (o->run_hi >= 0 && !o->no_decompress && !o->forced) {
        int64_t reads = o->run_hi - o->run_lo + 1;
        int64_t w = o->run_writes;
        int64_t diff = w > reads ? w - reads : reads - w;
        if (reads >= RUN_MIN && w >= RUN_MIN && diff * 4 > reads) {
            for (int64_t k = o->run_lo; k <= o->run_hi; k++) {
                uint8_t old = __atomic_fetch_or(&o->r->flags[k], DP_CORE_COMPRESSED, __ATOMIC_RELAXED);
                if (!(old & DP_CORE_COMPRESSED)) o->r->compressed_bytes++;
            }
            o->r->decompress_runs++;
        }
    }
    if (o->run_hi >= 0 && !o->forced && o->run_hi - o->run_lo < (int64_t)o->r->rom_size)
        for (int64_t k = o->run_lo; k <= o->run_hi; k++) __atomic_fetch_and(&o->r->src_flags[k], ~SRC_RUNFRESH, __ATOMIC_RELAXED);
    o->run_lo = o->run_hi = -1; o->run_writes = 0; o->run_sweep = 0;
}

typedef struct RegWalk RegWalk;   // C3: the regstate-aware closure state, defined below
typedef struct {
    Shared *sh;
    DpMachine *m;
    DpCoreResult loc;     // private counters; the coverage arrays are the shared ones
    CopyObs cobs;
    uint32_t site_n;       // size of the per-site tables below (power of two)
    uint32_t *visits, *stamp;
    uint32_t *rng_stamp;   // per ld a,(nn) site: path id of the last visit (technique 4)
    uint8_t *rng_last;
    uint32_t path_id;
    int ok;
    unsigned idx;
    uint32_t *capped;      // direct-mapped cache of conditional sites that reached fork_site_cap (pc + 1)
    unsigned step_batch;   // steps not yet added to the shared counter (flushed every 256)
    uint64_t *pcache; unsigned pcap;   // A5: memo of the projection-pruned forks (site, projection); the shared set only grows, so a spent key stays spent
    uint64_t *ckm_ep, *ckm_ck, *ckspent; int64_t *ckm_ri;   // A2: direct-mapped per-ri cell-key memo (4096) and known-spent composed keys
    uint32_t pcring[32]; unsigned pcring_n;   // A12: the last executed instruction starts of this path (never operand bytes)
    uint8_t *wsnap;        // technique 1: state at the start of the window before a conditional
    uint32_t *winmemo;     // direct-mapped: (rom index + 1) * 2 + (a conditional follows within 5 sequential instructions)
    RegWalk *regwalk;      // C3: the regstate-aware closure's per-worker caps and seed dedup
    uint8_t path_actor;   // P13/A9: DP_ACTOR_* of the running path, stamped into first_actor at first cover
    int win_on; uint32_t win_pc; unsigned win_n;
    uint8_t win_imm[24]; unsigned win_ni;
    uint8_t *irqscratch;       // IRQ hook output, kept per worker (the hook is asked before any lock)
    uint64_t keycache[1 << 17];   // direct-mapped: probeset keys known present (never removed), read without the shared mutex
    pthread_t th;
} Worker;

static inline int kc_known(const Worker *w, uint64_t key) { return w->keycache[(key * 0x9E3779B97F4A7C15ull) >> 47] == key; }
static inline void kc_add(Worker *w, uint64_t key) { w->keycache[(key * 0x9E3779B97F4A7C15ull) >> 47] = key; }

// 1 when a conditional follows `pc` within 5 sequential instructions (memoised per ROM site)
static int covered_natural(DpCoreResult *r, DpMachine *m, uint32_t pc);
static int cond_ahead(Worker *w, const DpIsa *isa, uint32_t pc) {
    DpMachine *m = w->m;
    int64_t k = m->rom_index(m, pc);
    if (k < 0 || !isa->flow) return 0;
    uint32_t *e = &w->winmemo[(uint64_t)k * 2654435761u >> 16 & 0xFFFF];
    if ((*e >> 1) == (uint32_t)k + 1) return *e & 1;
    int yes = 0;
    uint32_t p = pc, fall = 0, tgt = 0xFFFFFFFFu;
    for (int i = 0; i < 5; i++) {
        uint8_t b[10];
        for (unsigned j = 0; j < sizeof b; j++) b[j] = m->fetch(m, p + j);
        DpFlowInfo f;
        memset(&f, 0, sizeof f);
        if (!isa->flow(b, p, &f) || !f.length) break;
        if (f.kind == DP_FLOW_COND) { yes = i > 0; fall = p + f.length; tgt = f.target >= 0 ? (uint32_t)f.target : 0xFFFFFFFFu; break; }   // the conditional itself starts no window
        if (f.kind != DP_FLOW_SEQ) break;
        p += f.length;
    }
    e[0x10000] = fall; e[0x20000] = tgt;   // the two sides of the conditional the window leads to (a window is useless once both are natural)
    *e = ((uint32_t)k + 1) << 1 | (uint32_t)yes;
    return yes;
}

// the conditional a window leads to has both sides covered by natural paths: nothing left to solve, no snapshot
static int win_both_natural(Worker *w, DpCoreResult *loc, DpMachine *m, uint32_t pc) {
    int64_t k = m->rom_index(m, pc);
    const uint32_t *e = &w->winmemo[(uint64_t)k * 2654435761u >> 16 & 0xFFFF];
    uint32_t fall = e[0x10000], tgt = e[0x20000];
    return tgt != 0xFFFFFFFFu && covered_natural(loc, m, fall) && covered_natural(loc, m, tgt);
}

static int covered_natural(DpCoreResult *r, DpMachine *m, uint32_t pc) {
    int64_t k = m->rom_index(m, pc);
    return k >= 0 && (size_t)k < r->rom_size && (__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & DP_CORE_NATURAL);
}

static int covered(DpCoreResult *r, DpMachine *m, uint32_t pc) {
    int64_t k = m->rom_index(m, pc);
    return k >= 0 && (size_t)k < r->rom_size && (__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED));
}

// per-site fork counter, open addressing on the pc
static uint32_t *site_count(SiteTab *t, uint32_t pc) {
    if (t->n * 2 >= t->cap) {
        size_t nc = t->cap ? t->cap * 2 : 256;
        Site *ns = calloc(nc, sizeof *ns);
        for (size_t i = 0; i < t->cap; i++)
            if (t->s[i].count) {
                size_t h = (t->s[i].pc * 2654435761u) & (nc - 1);
                while (ns[h].count) h = (h + 1) & (nc - 1);
                ns[h] = t->s[i];
            }
        free(t->s); t->s = ns; t->cap = nc;
    }
    size_t h = (pc * 2654435761u) & (t->cap - 1);
    while (t->s[h].count && t->s[h].pc != pc) h = (h + 1) & (t->cap - 1);
    if (!t->s[h].count) { t->s[h].pc = pc; t->n++; }
    return &t->s[h].count;
}

// registry slot + 1 of a memory address (0 = not a register); port tables are reached through obs_io only
static inline unsigned reg_of(const DpCoreResult *r, uint32_t addr) {
    if (!r->reg_plat || r->reg_plat->port_io) return 0;
    if (r->reg_plat->find) { int i = r->reg_plat->find(addr); return i < 0 ? 0u : (unsigned)i + 1u; }
    return addr < 65536 ? r->reg_slot[addr] : 0u;
}

// DEEPEEL_DSY_TIMING_TRACE + DEEPEEL_DSY_TIMING_WATCH: the bus writes of the traced movie frames, as `write` rows (pc column = address, a column =
// value) next to the instruction rows; set by pc_trace_row for the single-worker unshifted movie replay
FILE *g_bus_f; uint64_t g_bus_frame;
static void bus_write_row(uint32_t addr, uint8_t v) {
    if (g_bus_f) fprintf(g_bus_f, "%llu\t0\twrite\t0\t0\t%06x\t0\t%02x\t0\t0\t0\t0\t0\t0\t0\t-\n", (unsigned long long)g_bus_frame, addr & 0xffffff, v);
}

static void obs_read(void *u, uint32_t addr, uint8_t v) {
    CopyObs *o = u;
    if (o->r->reg_plat && !o->forced) {
        unsigned rs = reg_of(o->r, addr);
        if (rs && (o->r->reg_plat->io_regs[rs - 1].rw & 1)) __atomic_fetch_add(&o->r->reg_reads[rs - 1], 1, __ATOMIC_RELAXED);
        if (rs && o->flight) dp_flight_io(o->flight, addr, v, 0, rs);
    }
    int64_t k = o->m->rom_index(o->m, addr);
    int64_t ri = k < 0 && o->ramread ? ridx(o->m, addr) : -1;
    if (ri >= 0 && !o->forced && !o->ramread[ri]) {   // P6: forced paths must not join the semantic cell (same rule as the live bitmap below)
        __atomic_store_n(&o->ramread[ri], 1, __ATOMIC_RELAXED);
        __atomic_store_n(&o->ramread[rsize(o->m) + ((uint32_t)ri >> RAMREAD_BLOCK)], 1, __ATOMIC_RELAXED);
        if (o->ctx_epoch) __atomic_fetch_add(o->ctx_epoch, 1, __ATOMIC_RELAXED);   // A2: the semantic cell changed
    }
    if (k < 0 && o->track && o->nram < 4) {
        unsigned i = 0;
        while (i < o->nram && o->ram[i] != addr) i++;
        if (i == o->nram) o->ram[o->nram++] = addr;
    }
    if (ri >= 0 && !o->forced && o->r->live && o->m->pc) {   // C11: the instruction that read this RAM page
        int64_t ci = o->m->rom_index(o->m, o->m->pc(o->m));
        uint32_t pg = (uint32_t)ri >> 8;
        if (ci >= 0 && (size_t)ci < o->r->rom_size && pg < o->r->live_w * 32u)
            __atomic_fetch_or(&o->r->live[((size_t)ci >> 8) * o->r->live_w + (pg >> 5)], 1u << (pg & 31u), __ATOMIC_RELAXED);
    }
    if (k >= 0 && (size_t)k < o->r->rom_size) {
        if (!o->forced && o->run_sweep) __atomic_fetch_or(&o->r->src_flags[k], SRC_SWEEP, __ATOMIC_RELAXED);   // inside a sweep: neither data nor a closure stopper
        else if (!o->forced && !(__atomic_load_n(&o->r->flags[k], __ATOMIC_RELAXED) & DP_CORE_DATA)) {
            __atomic_fetch_or(&o->r->flags[k], DP_CORE_DATA, __ATOMIC_RELAXED);
            __atomic_fetch_or(&o->r->src_flags[k], SRC_RUNFRESH, __ATOMIC_RELAXED);
            o->data_new++;
        }
        if (!o->forced && !o->run_sweep) {   // A13: a byte read as data by a natural path is not static code unless it was ever executed
            uint8_t fl = __atomic_load_n(&o->r->flags[k], __ATOMIC_RELAXED);
            if ((fl & DP_CORE_STATIC) && !(fl & (DP_CORE_NATURAL | DP_CORE_FORCED))) {
                __atomic_fetch_and(&o->r->flags[k], (uint8_t)~DP_CORE_STATIC, __ATOMIC_RELAXED);
                __atomic_fetch_add(&o->r->closure_stopped_data, 1, __ATOMIC_RELAXED);
            }
        }
        if (o->age > 4) o->rq_n = 0;   // stale reads are not copy sources
        if (o->rq_n == 8) { memmove(o->rq_idx, o->rq_idx + 1, 7 * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + 1, 7); o->rq_n--; }
        o->rq_idx[o->rq_n] = k; o->rq_val[o->rq_n] = v; o->rq_n++;
        o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0]; o->age = 0;
        if (o->run_hi >= 0 && k >= o->run_hi && k <= o->run_hi + 2) o->run_hi = k;
        else { run_flush(o); o->run_lo = o->run_hi = k; }
        if (!o->forced && !o->run_sweep && o->run_hi - o->run_lo + 1 >= SWEEP_MIN && (int64_t)o->run_writes * 16 < o->run_hi - o->run_lo + 1) {
            o->run_sweep = 1;   // the run is a sweep: take back the DATA this very run set (bytes read elsewhere keep theirs)
            for (int64_t j = o->run_lo; j <= o->run_hi; j++) {
                if (!(__atomic_load_n(&o->r->src_flags[j], __ATOMIC_RELAXED) & SRC_RUNFRESH)) continue;
                __atomic_fetch_and(&o->r->src_flags[j], ~SRC_RUNFRESH, __ATOMIC_RELAXED);
                __atomic_fetch_or(&o->r->src_flags[j], SRC_SWEEP, __ATOMIC_RELAXED);
                __atomic_fetch_and(&o->r->flags[j], (uint8_t)~DP_CORE_DATA, __ATOMIC_RELAXED);
            }
        }
    }
}

// The pointer table behind a computed jump (`ld a,(hl+) / ld h,(hl) / ... / jp hl`): the two ROM bytes among the recent
// data reads that hold the address just jumped to.  Little-endian 16-bit pointers: the 8-bit CPUs.
static void jt_note(CopyObs *o, DpMachine *m) {
    if (m->linear && !m->page_shift) return;
    if (o->age > 8) return;
    uint32_t t = m->pc(m);
    if (t > 0xFFFFu) return;
    for (unsigned i = o->rq_n; i-- > 0; )
        for (unsigned j = o->rq_n; j-- > 0; )
            if (o->rq_idx[j] == o->rq_idx[i] + 1 && o->rq_val[i] == (t & 255u) && o->rq_val[j] == (t >> 8)) {
                __atomic_store_n(&o->r->jtent[o->rq_idx[i]], 1, __ATOMIC_RELAXED);
                return;
            }
}
// B11: a hardware copy (DMA) moves ROM bytes the CPU never read: the source is data that was copied
// B3: a checkpoint's cell is the code location it was taken at: the per-site pick count (least visited first) orders it
static inline uint32_t ckpt_site(DpMachine *m, const DpCoreResult *loc) {
    int64_t k = m->rom_index(m, m->pc(m));
    return k >= 0 && (size_t)k < loc->rom_size ? (uint32_t)k + 1u : 0;
}

__thread int g_lean_drop;   // watch, single worker, movie main replay: nobody consumes the queue meanwhile
static void obs_copy(void *u, uint32_t src, uint32_t len, unsigned channel) {
    CopyObs *o = u;
    if (o->flight && !o->forced) dp_flight_dma(o->flight, src, len, channel);
    if (g_lean_drop) return;
    if (o->forced) { o->r->copy_forced += len; return; }
    for (uint32_t i = 0; i < len; i++) {
        int64_t k = o->m->rom_index(o->m, src + i);
        if (k < 0 && o->m->ram_source) {
            int64_t ri = ridx(o->m, src + i);
            uint32_t origin = ri >= 0 ? o->m->ram_source(o->m, (uint32_t)ri) : 0;
            if (origin) k = (int64_t)origin - 1;
        }
        if (k < 0 || (size_t)k >= o->r->rom_size) continue;
        uint8_t was = __atomic_fetch_or(&o->r->flags[k], DP_CORE_DATA | DP_CORE_COPIED, __ATOMIC_RELAXED);
        if (!(was & DP_CORE_DATA)) o->data_new++;
        __atomic_fetch_or(&o->r->src_flags[k], DP_SRC_COPY, __ATOMIC_RELAXED);
        if (channel == DP_COPY_GB_VRAM)
            __atomic_store_n(&o->r->dest[k], DP_DEST_VRAM, __ATOMIC_RELAXED);
        else if (channel == DP_COPY_GB_OAM)
            __atomic_store_n(&o->r->dest[k], DP_DEST_OAM, __ATOMIC_RELAXED);
        if (!(was & DP_CORE_COPIED)) o->r->copy_bytes++;
    }
}

// Physical ROM events can come from a second mapper or another CPU.
static void obs_rom(void *u, uint32_t index, unsigned access) {
    CopyObs *o = u;
    if (index >= o->r->rom_size) return;
    unsigned bits, source;
    if (access == DP_ROM_FETCH || access == DP_ROM_OPCODE) {
        bits = o->forced ? DP_CORE_FORCED : DP_CORE_NATURAL;
        source = o->forced ? DP_SRC_FORK_FORCED : o->origin ? o->origin : DP_SRC_FORK_NATURAL;
        if (access == DP_ROM_OPCODE) {
            bits |= o->forced ? DP_CORE_START_FORCED : DP_CORE_START_NATURAL;
            if (o->r->hits) __atomic_fetch_add(&o->r->hits[index], 1, __ATOMIC_RELAXED);
        }
    } else {
        if (o->forced) {
            if (access == DP_ROM_VRAM) o->r->copy_forced++;
            return;
        }
        bits = DP_CORE_DATA;
        source = o->origin ? o->origin : DP_SRC_FORK_NATURAL;
        if (access == DP_ROM_VRAM) {
            bits |= DP_CORE_COPIED;
            source |= DP_SRC_COPY;
            __atomic_store_n(&o->r->dest[index], DP_DEST_VRAM, __ATOMIC_RELAXED);
        }
    }
    uint8_t previous = __atomic_load_n(&o->r->flags[index], __ATOMIC_RELAXED);
    if ((previous & bits) != bits) {
        previous = __atomic_fetch_or(&o->r->flags[index], bits, __ATOMIC_RELAXED);
        if ((bits & DP_CORE_DATA) && !(previous & DP_CORE_DATA)) o->data_new++;
        if ((bits & DP_CORE_COPIED) && !(previous & DP_CORE_COPIED)) o->r->copy_bytes++;
    }
    if ((__atomic_load_n(&o->r->src_flags[index], __ATOMIC_RELAXED) & source) != source)
        __atomic_fetch_or(&o->r->src_flags[index], source, __ATOMIC_RELAXED);
}

// CPU port I/O: typed against the registry when the platform's registry is a port table
static void obs_io(void *u, uint16_t port, uint8_t v, int write) {
    CopyObs *o = u;
    if (o->flight && !o->forced && (!o->r->reg_plat || o->r->reg_plat->port_io)) {
        unsigned slot = (o->r->reg_slot && o->r->reg_plat && o->r->reg_plat->port_io) ? o->r->reg_slot[port] : 0;
        dp_flight_io(o->flight, port, v, write, slot);
    }
    if (!o->r->reg_slot || !o->r->reg_plat->port_io || o->forced || !o->r->reg_slot[port]) return;
    unsigned rs = o->r->reg_slot[port] - 1u;
    if (write) {
        __atomic_fetch_add(&o->r->reg_writes[rs], 1, __ATOMIC_RELAXED);
        __atomic_fetch_or(&o->r->reg_vals[rs * 8u + (v >> 5)], 1u << (v & 31u), __ATOMIC_RELAXED);
    } else __atomic_fetch_add(&o->r->reg_reads[rs], 1, __ATOMIC_RELAXED);
}

static uint32_t obs_mode(void *u) { return ((CopyObs *)u)->forced ? 1u : 0u; }

static void obs_write(void *u, uint32_t addr, uint8_t v) {
    CopyObs *o = u;
    if (g_bus_f) bus_write_row(addr, v);
    unsigned rs1 = o->r->reg_plat && !o->forced ? reg_of(o->r, addr) : 0;
    if (rs1 && o->flight) dp_flight_io(o->flight, addr, v, 1, rs1);
    if (rs1 && (o->r->reg_plat->io_regs[rs1 - 1].rw & 2)) {
        unsigned rs = rs1 - 1u;
        __atomic_fetch_add(&o->r->reg_writes[rs], 1, __ATOMIC_RELAXED);
        __atomic_fetch_or(&o->r->reg_vals[rs * 8u + (v >> 5)], 1u << (v & 31u), __ATOMIC_RELAXED);
    }
    const int64_t rik = o->m->rom_index(o->m, addr);   // one lookup: it is the hot call of block-transfer observation
    if (rik >= 0 ||
        (o->m->mapper_reg && o->m->mapper_reg(o->m, addr))) o->mapper_w = 1;
    if (o->run_hi >= 0 && rik < 0) o->run_writes++;
    int64_t wi = rik < 0 ? ridx(o->m, addr) : -1;
    if (wi >= 0 && o->m->ram_source_set) o->m->ram_source_set(o->m, (uint32_t)wi, 0);
    // A later write replaces the previous provenance even if there has been
    // no recent ROM read. Do this before the stale-read early return.
    if (!o->forced && wi >= 0) {
        if (o->fed) __atomic_store_n(&o->fed[wi], 0, __ATOMIC_RELAXED);
        if (o->fedsrc) __atomic_store_n(&o->fedsrc[wi], 0, __ATOMIC_RELAXED);
        if (o->fedprod) __atomic_store_n(&o->fedprod[wi], 0, __ATOMIC_RELAXED);
    }
    if (o->last_rom < 0 || o->age > 4) return;
    if (v != o->last_val && o->rq_n > 1) {   // stale reads ahead of the run being copied (a literal-pool load before a loop): resync to the newest contiguous run when it starts with this byte
        unsigned j = o->rq_n - 1;
        while (j > 0 && o->rq_idx[j] == o->rq_idx[j - 1] + 1) j--;
        if (j > 0 && o->rq_val[j] == v) {
            o->rq_n -= j; memmove(o->rq_idx, o->rq_idx + j, o->rq_n * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + j, o->rq_n);
            o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0];
        }
    }
    if (wi >= 0 && v != o->last_val && o->fedprod && !o->forced) __atomic_store_n(&o->fedprod[wi], (uint32_t)o->last_rom + 1, __ATOMIC_RELAXED);
    if (o->m->data_dest) {   // the write's hardware destination types the data the last ROM read fed
        uint8_t dest = o->m->data_dest(o->m, addr);
        if (dest && o->last_rom >= 0 && (size_t)o->last_rom < o->r->rom_size)
            __atomic_store_n(&o->r->dest[o->last_rom], dest, __ATOMIC_RELAXED);
    }
    if (rik < 0 && v == o->last_val) {
        // Provenance describes the current machine state, including forced
        // paths. Keep it even when speculative copies are excluded from the
        // global coverage counters below.
        if (o->m->ram_source_set && wi >= 0)
            o->m->ram_source_set(o->m, (uint32_t)wi, (uint32_t)o->last_rom + 1);
        if (o->forced) o->r->copy_forced++;
        else {
            __atomic_fetch_or(&o->r->flags[o->last_rom], DP_CORE_COPIED, __ATOMIC_RELAXED);
            __atomic_fetch_or(&o->r->src_flags[o->last_rom], DP_SRC_COPY, __ATOMIC_RELAXED);
            o->r->copy_bytes++;
            if (o->fed && wi >= 0) __atomic_store_n(&o->fed[wi], 1, __ATOMIC_RELAXED);
            if (o->fedsrc && wi >= 0) __atomic_store_n(&o->fedsrc[wi], (uint32_t)o->last_rom + 1, __ATOMIC_RELAXED);
        }
    }
    if (o->rq_n) {   // consume the head, the next pending read becomes the head
        o->rq_n--; memmove(o->rq_idx, o->rq_idx + 1, o->rq_n * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + 1, o->rq_n);
    }
    if (o->rq_n) { o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0]; } else o->last_rom = -1;
}

// FNV-1a over the configured RAM range, mixed with the fork target
static uint64_t cell_key(const DpCoreConfig *cfg, const uint8_t *ramread, DpMachine *m, uint32_t other) {
    uint64_t h = 1469598103934665603ull ^ other;
    const uint8_t *view = m->ram_view ? m->ram_view(m) : NULL;
    if (!(cfg->cell_hi > cfg->cell_lo)) {   // semantic cell: the RAM bytes the code has been seen to read (at most 4096), no game knowledge
        unsigned n = 0;
        // the read-set is sparse: skip 8 bytes at a time while they are all zero (this scan runs under the shared lock at every fork)
        for (uint32_t a = 0, rn = rsize(m); a < rn && n < 4096; ) {
            uint64_t w;
            if (!(a & ((1u << RAMREAD_BLOCK) - 1)) && !ramread[(size_t)rn + (a >> RAMREAD_BLOCK)]) { a += rn - a > (1u << RAMREAD_BLOCK) ? 1u << RAMREAD_BLOCK : rn - a; continue; }
            if (rn - a >= 32) { uint64_t q[4]; memcpy(q, ramread + a, 32); if (!(q[0] | q[1] | q[2] | q[3])) { a += 32; continue; } }
            if (rn - a >= 8) { memcpy(&w, ramread + a, 8); if (!w) { a += 8; continue; } }
            uint32_t e = rn - a >= 8 ? a + 8 : rn;
            for (; a < e && n < 4096; a++)
                if (ramread[a]) { h ^= rbyte(m, view, a) | ((uint64_t)n << 8); h *= 1099511628211ull; n++; }
        }
        return h | 1;
    }
    for (uint32_t a = cfg->cell_lo; a <= cfg->cell_hi; a++) { h ^= m->fetch(m, a); h *= 1099511628211ull; }
    return h | 1;   // never 0: 0 marks an empty slot
}


// C11: the context projection of a fork: the machine's registers and mapper (ctx_reg_hash) plus the RAM pages the code of this ROM
// page and of the target's page has been seen to read (the liveness bitmap `live`), mixed with the target.  Dead registers cannot be
// told apart without operand decoding, so every register stays in the key: the projection only drops the RAM the code never reads.
static uint64_t proj_key(const DpCoreResult *r, DpMachine *m, uint32_t pc, uint32_t other) {
    uint64_t h = 1469598103934665603ull ^ m->ctx_reg_hash(m) ^ ((uint64_t)other << 24);
    int64_t ks[2] = { m->rom_index(m, pc), m->rom_index(m, other) };
    const uint8_t *view = m->ram_view ? m->ram_view(m) : NULL;
    const uint32_t rn = rsize(m);
    for (int s = 0; s < 2; s++) {
        int64_t k = ks[s];
        if (k < 0 || (size_t)k >= r->rom_size || !r->live) continue;
        const uint32_t *row = r->live + ((size_t)k >> 8) * r->live_w;
        for (uint32_t w = 0; w < r->live_w; w++)
            for (uint32_t bits = row[w]; bits; bits &= bits - 1) {
                uint32_t pg = w * 32u + (uint32_t)__builtin_ctz(bits);
                uint32_t a = pg << 8, e = a + 256;
                if (view && e <= m->ram_view_len && e <= rn) {   // contiguous page: 8 bytes per multiply instead of one
                    for (; a < e; a += 8) { uint64_t w; memcpy(&w, view + a, 8); h = (h ^ w ^ ((uint64_t)s << 61)) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; }
                } else
                for (; a < e && a < rn; a++) { h ^= rbyte(m, view, a) | ((uint64_t)s << 8); h *= 1099511628211ull; }
            }
        h ^= 0x9E3779B97F4A7C15ull;
    }
    return h | 1;
}

// 1 when the key is new (inserted), 0 when already present; caller holds sh->mu
static inline size_t keyhash(uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; return (size_t)k; }
static int keyset_insert(uint64_t **set, size_t *cap, size_t *n, uint64_t key) {
    if (*n * 2 >= *cap) {
        size_t nc = *cap ? *cap * 2 : 1024;
        uint64_t *ns = calloc(nc, sizeof *ns);
        if (!ns) return 1;
        for (size_t i = 0; i < *cap; i++)
            if ((*set)[i]) { size_t h = keyhash((*set)[i]) & (nc - 1); while (ns[h]) h = (h + 1) & (nc - 1); ns[h] = (*set)[i]; }
        free(*set); *set = ns; *cap = nc;
    }
    size_t h = keyhash(key) & (*cap - 1);
    while ((*set)[h]) { if ((*set)[h] == key) return 0; h = (h + 1) & (*cap - 1); }
    (*set)[h] = key; (*n)++;
    return 1;
}
static int cell_insert(Shared *sh, uint64_t key) { return keyset_insert(&sh->cellset, &sh->cellcap, &sh->celln, key); }

// A2: the context re-arm of B1 generalized to every fork technique (index replays, RNG,
// signatures, IRQ): one more fire of a technique already spent at this site, when the
// semantic cell (the RAM the code has been seen to read) differs from every one seen
// before.  The visit heuristic (1, 2, 4, 8) bounds the attempts; probe_ctx_cap bounds
// the productive contexts per site across every technique (saturation counted, never
// silent).  `tag` is the 4-bit channel in the key's top bits (8 index, 10 rng, 12 sig,
// 13 irq, 11 the B1 event probes); `sub` distinguishes sibling keys of one site (the
// IRQ delay).  1 when the (site, cell) pair was fresh and is now spent.
static int ctx_rearm(Worker *w, const DpCoreConfig *cfg, DpCoreResult *loc, DpMachine *m,
                     int64_t ri, uint64_t tag, uint64_t sub, unsigned visit) {
    Shared *sh = w->sh;
    if (!sh->probectx || ri < 0) return 0;
    if (!cfg->unbounded && (!cfg->probe_ctx_cap || cfg->probe_ctx_cap <= 1)) return 0;
    if (!cfg->unbounded && (!visit || visit > 8 || (visit & (visit - 1)))) return 0;
    unsigned pcx = __atomic_load_n(&sh->probectx[ri], __ATOMIC_RELAXED);
    if (!pcx) return 0;                                           // a site that produced nothing stays spent
    if (!cfg->unbounded && pcx >= cfg->probe_ctx_cap) { loc->probe_ctx_sat++; return 0; }
    // Recompute the semantic cell at each attempt; a memo of already spent
    // composed keys still skips the shared lock.
    // The read set can remain unchanged while its RAM values change, and
    // loading a snapshot can change them without an observed write.
    uint64_t ck = cell_key(cfg, sh->ramread, m, (uint32_t)ri) ^ 0x5bd1e995u;
    if (cfg->unbounded && m->ctx_reg_hash) ck ^= keyhash(m->ctx_reg_hash(m));
    uint64_t pk = (keyhash(ck ^ ((uint64_t)ri << 32) ^ (tag << 24) ^ sub) & ((1ull << 60) - 1)) | (tag << 60);
    if (w->ckspent[keyhash(pk) & 4095] == pk + 1) return 0;   // known spent, the shared set only grows
    pthread_mutex_lock(&sh->mu);
    int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, pk);
    pthread_mutex_unlock(&sh->mu);
    w->ckspent[keyhash(pk) & 4095] = pk + 1;
    return fresh;
}

// one more productive context at the site (shared counter, capped at 255)
static void ctx_note(Shared *sh, int64_t ri) {
    if (!sh->probectx || ri < 0) return;
    unsigned pcx = __atomic_load_n(&sh->probectx[ri], __ATOMIC_RELAXED);
    if (pcx < 255) __atomic_store_n(&sh->probectx[ri], (uint8_t)(pcx + 1), __ATOMIC_RELAXED);
}


// pad masks cycled by play sessions (kernel mask bits: up down left right button1 button2 start)
static const uint32_t play_catalog[10] = {0, 0x10, 0x40, 0x20, 0x01, 0x02, 0x04, 0x08, 0x80, 0x100};   // C12: + Select, C
#define PLAY_PADS(m) ((m)->play_pads ? (m)->n_play_pads : 10u)
// technique 1 (concolic form): the window start state `wsnap` is replayed with each RAM byte the window read set
// to a few candidate values (immediates of the window, +-1, 0, 1, 0xFF); a value that makes the conditional at
// `condpc` land on `other` is queued as a *natural* state (source: solved), no forced inversion.  Returns the
// number of states queued; the caller falls back to the forced fork when 0.
static unsigned solve_cond(Worker *w, const DpCoreConfig *cfg, uint32_t condpc, uint32_t other, uint32_t input) {
    Shared *sh = w->sh; DpMachine *m = w->m; DpCoreResult *loc = &w->loc;
    uint8_t cand[64]; unsigned nc = 0;
    #define ADDC(v) do { uint8_t v_ = (uint8_t)(v); unsigned q_ = 0; while (q_ < nc && cand[q_] != v_) q_++; if (q_ == nc && nc < sizeof cand) cand[nc++] = v_; } while (0)
    for (unsigned i = 0; i < w->win_ni; i++) { ADDC(w->win_imm[i]); ADDC(w->win_imm[i] + 1); ADDC(w->win_imm[i] - 1); }
    ADDC(0); ADDC(1); ADDC(0xFF);
    for (unsigned b = 1; b < 8; b++) ADDC(1u << b);   // B2: powers of two (bit tests)
    unsigned queued = 0;
    uint8_t *cur = malloc(sh->sbytes), *snap = malloc(sh->sbytes);
    if (!cur || !snap) { free(cur); free(snap); return 0; }
    m->save(m, cur);
    int saved_forced = w->cobs.forced, saved_track = w->cobs.track;
    w->cobs.forced = 1; w->cobs.track = 0;
    for (unsigned a = 0; a < w->cobs.nram; a++) {
        uint32_t addr = w->cobs.ram[a];
        pthread_mutex_lock(&sh->mu);
        int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, (keyhash(((uint64_t)m->rom_index(m, condpc) + 1) * 0x9E3779B97F4A7C15ull ^ ((uint64_t)addr << 8) ^ ((uint64_t)other << 40)) & ((1ull << 60) - 1)) | (9ull << 60));   // A23: hashed (site, address, side)
        pthread_mutex_unlock(&sh->mu);
        if (!fresh) continue;
        loc->solve_tries++;
        // B2: the likely candidates first, then (full enumeration) every other byte value
        int hit = 0;
        for (unsigned c = 0; c < nc + 256 && !hit; c++) {
            uint8_t val;
            if (c < nc) val = cand[c];
            else {
                unsigned v = c - nc, q = 0;
                while (q < nc && cand[q] != (uint8_t)v) q++;
                if (q < nc) continue;   // already tried
                val = (uint8_t)v;
            }
            m->load(m, w->wsnap);
            m->poke(m, addr, val);
            int reached = 0;
            for (int st = 0; st < 16 && m->pc(m) != condpc; st++) if (!m->run(m)) break;
            if (m->pc(m) == condpc) { m->run(m); reached = 1; }
            if (reached && m->pc(m) == other) {
                m->load(m, w->wsnap);   // only a value that works is saved: a machine may keep what a save names
                m->poke(m, addr, val);
                m->save(m, snap);
                pthread_mutex_lock(&sh->mu);
                queue_push(sh, w->m, (Pending){ snap, w->win_pc, 0, 0, input, 0, 0, DP_SRC_SOLVED });
                pthread_cond_signal(&sh->cv);
                pthread_mutex_unlock(&sh->mu);
                snap = malloc(sh->sbytes);
                if (!snap) goto out;
                queued++; loc->solved_forks++;
                hit = 1;
            }
        }
    }
out:
    w->cobs.forced = saved_forced; w->cobs.track = saved_track;
    m->load(m, cur);
    free(cur); free(snap);
    (void)cfg;
    return queued;
    #undef ADDC
}


// Direct RAM loads into the accumulator/index register (techniques 3, 4, 7 on every ISA):
// the per-ISA decode lives in DpIsa.ram_load (M1); this wrapper adds the shared ROM check.
// Returns the load length and fills the address, the width in bytes (big-endian ISAs: the low-order byte is the last)
// and the destination data register (68000) when `bytes` is such a load of a non-ROM byte, else 0.
static int direct_ram_load(DpMachine *m, const DpIsa *isa, const uint8_t *b, uint32_t *addr, int *idx_reg, int *width, int *dreg) {
    *idx_reg = 0; *width = 1; *dreg = -1;
    if (!isa->ram_load) return 0;
    int len = isa->ram_load(b, addr, idx_reg, width, dreg);
    if (!len || m->rom_index(m, *addr) >= 0) return 0;
    return len;
}

// technique 3: a RAM value compared with a constant, as one site.  Fills the address, value and width.
static int ram_signature(DpMachine *m, const DpIsa *isa, uint32_t pc, const uint8_t *b, int dl_len, int idx_reg, uint32_t dl_addr,
                         int dl_width, int dl_dreg, uint32_t *addr, uint32_t *val, int *width) {
    uint8_t f[10];
    for (unsigned i = 0; i < sizeof f; i++) f[i] = m->fetch(m, pc + (dl_len ? (unsigned)dl_len : 0) + i);
    if (isa->ram_signature_wide &&
        isa->ram_signature_wide(m, pc, b, f, dl_len, dl_width, dl_dreg, dl_addr, addr, val, width))
        return 1;
    if (!dl_len || !isa->cmp_imm || idx_reg || f[0] != isa->cmp_imm) return 0;
    *addr = dl_addr; *val = f[1]; *width = 1;
    return 1;
}

// 1 when a ROM table access indexed by the loaded value follows within 16 bytes (technique 7):
// the per-ISA decode lives in DpIsa.rom_table_follows / DpIsa.table_proven (M1).
// B4: proven length (in entries) of the word table whose base load follows the RAM load; 0 when unproven.
// An entry is proven while its word designates the ROM at or above the ISA's legal-code floor (a legal code target).

// writes `v` over `width` bytes at `addr`, most significant byte first
static void poke_wide(DpMachine *m, uint32_t addr, int width, uint32_t v) {
    for (int i = 0; i < width; i++) m->poke(m, addr + (uint32_t)i, (uint8_t)(v >> (8 * (width - 1 - i))));
}

static void run_path(Worker *w, Pending *p) {
    Shared *sh = w->sh;
    const DpCoreConfig *cfg = sh->cfg;
    DpMachine *m = w->m;
    DpCoreResult *loc = &w->loc;
    const DpIsa *isa = m->isa;
    m->load(m, p->state);
    free(p->state);
    if (!cfg->unbounded && p->seed && covered(loc, m, p->pc)) return;   // bounded pointer seed policy
    if (p->forced) m->set_pc(m, p->pc);
    uint32_t cur_input = p->input;
    // TAS replay: input >= TAS_INPUT encodes the frame shift (value - TAS_INPUT - 3, -3..+3)
    int tas = cur_input >= TAS_INPUT && (cfg->tas_masks || cfg->tas_masks32) && m->frame && m->set_input;
    int tas_shift = tas ? (int)(cur_input - TAS_INPUT) - 3 : 0;
    uint64_t tas_last = ~0ull; int tas_ended = 0;
    uint32_t tas_cur_pad = 0;
    DpFlightRec *flight = NULL;
    int ref_cfg = dp_fb_ref_configured ? dp_fb_ref_configured() : 0;
    if (tas && tas_shift == 0) {
        const char *ef_dir  = cfg->flight_dir ? cfg->flight_dir : getenv("DEEPEEL_FLIGHT_DIR");
        const char *ef_mb   = getenv("DEEPEEL_FLIGHT_MB");
        const char *ef_ram  = getenv("DEEPEEL_FLIGHT_RAM_EVERY");
        const char *ef_disk = getenv("DEEPEEL_FLIGHT_DISK_EVERY");
        const char *ef_pct  = getenv("DEEPEEL_DIVERGE_PCT");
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
                                 : (ef_ram && *ef_ram ? (uint32_t)strtoul(ef_ram, NULL, 0) : 1u),
                .disk_snap_every = cfg->flight_disk_set ? cfg->flight_disk_every
                                 : (ef_disk && *ef_disk ? (uint32_t)strtoul(ef_disk, NULL, 0) : 1000u),
                .diverge_pct     = cfg->diverge_pct_set ? cfg->diverge_pct
                                 : (ef_pct && *ef_pct ? atof(ef_pct) : 5.0),
                .diverge_tol     = cfg->diverge_tol ? cfg->diverge_tol
                                 : (ef_tol && *ef_tol ? (uint8_t)strtoul(ef_tol, NULL, 0) : 16u),
                .diverge_frames  = cfg->diverge_frames ? cfg->diverge_frames
                                 : (ef_fr && *ef_fr ? (uint32_t)strtoul(ef_fr, NULL, 0) : 1u),
                .stop_on_diverge = cfg->stop_on_diverge || (ef_stop && *ef_stop && *ef_stop != '0'),
                .disk_auto       = interactive
            };
            flight = dp_flight_create(&fc, m);
            if (flight) {
                signal(SIGUSR1, flight_sigusr1);
                w->cobs.flight = flight;
            }
        }
    }
    if (cur_input >= TAS_INPUT) cur_input = 0;
    // generic long sessions (every platform with a frame counter): attract = no input for attract_frames frames;
    // play = a pad epoch schedule (nine epochs over play_frames frames, each session starting at another catalog entry)
    int attract = cur_input == SESSION_ATTRACT && m->frame;
    int play = cur_input >= SESSION_PLAY && cur_input < TAS_INPUT && m->frame && m->set_input;
    // lean path: nothing is forked or scanned (the watched / replay-only movie, and every session of an --observe run)
    #define LEAN_PATH ((watch_lean(cfg) && ((tas && tas_shift == 0) || (cfg->observe && (attract || play)))) || (cfg->lean_sessions && (attract || play)))
    int held = cur_input > 0 && cur_input < SESSION_ATTRACT && m->set_input && !cfg->no_sessions && !cfg->no_held_budget;
    uint64_t held_n = 0;
    unsigned play_k = play ? cur_input - SESSION_PLAY : 0;
    int burst = play && play_k >= 16;   // B3: a pad burst from a session checkpoint: bounded by ckpt_burst_frames, spawns no checkpoints
    int rnd = play && play_k >= 32;     // --random: a seeded random-pad run from the start state: its own frame cap, ends on stagnation
    unsigned rnd_k = play_k;
    if (burst) play_k &= 15u;
    if (cur_input == SESSION_ATTRACT || cur_input >= SESSION_PLAY) cur_input = 0;
    uint64_t sess_limit = attract ? cfg->attract_frames : rnd ? cfg->random_frames : burst ? cfg->ckpt_burst_frames : play ? cfg->play_frames : 0;
    uint64_t sess_f0 = (attract || play) ? m->frame(m) : 0, sess_last = ~0ull;
    if ((cfg->watch_every || cfg->tas_summary || cfg->live_frame || (getenv("DEEPEEL_SCREEN_OUT") && tas && tas_shift == 0)) && m->watch && ((tas && tas_shift == 0) || ((attract || play) && (!burst || rnd)))) m->watch(m, 1);
    unsigned shot_next = 1; uint64_t seg_frame = ~0ull; unsigned sess_epoch = ~0u, sess_hold = 0; uint64_t sess_last_cov = 0; uint64_t tas_stalled_at = 0, tas_last_new = 0;
    uint64_t sess_cov = 0, sess_prog_f = sess_f0;
    // --random statistics of this run: new code and data bytes, and the frame of the last of each
    uint64_t run_c0 = loc->plain_new_bytes + loc->novelty_new_bytes, run_d0 = w->cobs.data_new, run_c = run_c0, run_d = run_d0, run_cf = sess_f0, run_df = sess_f0;
    uint64_t snap_found = run_c0 + run_d0, snap_f = sess_f0;   // --snap-min: what was found up to the last snapshot of this run
#define RUN_STATS() do { if (rnd) fprintf(stderr, "random run %u: frames %llu code %llu last %llu data %llu last %llu\n", play_k, (unsigned long long)(m->frame(m) - sess_f0), \
        (unsigned long long)(run_c - run_c0), (unsigned long long)(run_cf - sess_f0), (unsigned long long)(run_d - run_d0), (unsigned long long)(run_df - sess_f0)); } while (0)
    const int count_session = (attract && cfg->attract_stall) ||
        (tas && tas_shift == 0 && (cfg->tas_stall_frames || cfg->tas_report || cfg->tas_summary || flight));
    uint8_t *sess_seen = count_session ? calloc(loc->rom_size / 8 + 1, 1) : NULL;   // ROM bytes this very session executed
    int framed = m->frame && (attract || play || cur_input);   // visit counts restart every frame: a game loop is not a runaway loop
    if (attract) loc->attract_paths++;
    if (play) loc->play_paths++;
    if (tas) loc->tas_paths++;
    uint8_t path_actor = tas ? DP_ACTOR_TAS : play ? DP_ACTOR_SCRIPT : attract ? DP_ACTOR_ATTRACT : 0;   // P13/A9: a session replay discovery carries its play mode
    w->path_actor = path_actor;
    // a session shares half the total budget with its siblings: it must not starve the natural path
    uint64_t session_cap = cfg->max_total / (2 * (cfg->sessions ? (cfg->sessions > 16 ? 16 : cfg->sessions) : 16));
    if (m->set_input && cur_input) m->set_input(m, cur_input - 1);   // input 0: keep the loaded state's held pad (probe forks hold theirs)
    loc->paths++;
    run_flush(&w->cobs);
    // a path born from a fabricated state (--fabricated-forced) is a forced path: its code, data reads and closures are hypotheses
    int forced0 = p->forced || (cfg->fabricated_forced && (p->origin & DP_SRC_DYN_FABRICATED));
    w->cobs.forced = forced0; w->cobs.last_rom = -1; w->cobs.rq_n = 0; w->pcring_n = 0;
    w->win_on = w->cobs.track = 0;
    uint32_t path_id = ++w->path_id, vid = path_id, steps = 0, slice_steps = 0;
    uint32_t ramp_last = UINT32_MAX;   // pc of the last ramp byte this path executed (rom_ramp)
    int cur_forced = forced0;
    uint16_t cur_origin = p->origin, cur_epoch = p->epoch;
    w->cobs.origin = cur_origin ? cur_origin : (tas || play || attract) ? DP_SRC_SESSION : 0;
    unsigned fdepth = p->call_depth;   // calls made since the forced fork
    uint8_t last_imm = 0; unsigned imm_age = 99;   // B9: the previous 8-bit immediate load and its distance in instructions
    unsigned pad_slide = 0;   // consecutive executed steps inside a pure 00/FF run (padding is not code)
    for (;;) {
        if (cfg->stop_requested && *cfg->stop_requested) {
            __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
        }
        int halt = __atomic_load_n(&sh->halt, __ATOMIC_RELAXED);
        if (halt) {
            if ((halt == 1 || halt == 2 || halt == 4) && cfg->state_dir) {
                uint8_t *snapshot = malloc(sh->sbytes ? sh->sbytes : 1);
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
                uint8_t *snapshot = malloc(sh->sbytes ? sh->sbytes : 1);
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
                sh->qn = 0;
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
                if (tas_shift == 0 && cfg->dsy_path && f > 0) {   // DEEPEEL_DSY_FROM=N: only frames >= N are written (window around a divergence)
                    static uint64_t dsy_from; static int dsy_from_init;
                    if (!dsy_from_init) { dsy_from_init = 1; const char *e = getenv("DEEPEEL_DSY_FROM"); if (e && *e) dsy_from = strtoull(e, NULL, 10); }
                    if (f >= dsy_from) core_dsy_frame(sh, m, f);
                }
                if (tas_shift == 0 && cfg->dsy_path && f > 0) {   // DEEPEEL_DSY_FRAMES=N: the DSY1 reference stops after frame N
                    static uint64_t dsy_stop = ~0ull; static int dsy_stop_init;
                    if (!dsy_stop_init) { dsy_stop_init = 1; const char *e = getenv("DEEPEEL_DSY_FRAMES"); if (e && *e) dsy_stop = strtoull(e, NULL, 10); }
                    if (f >= dsy_stop) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); }
                }
                if (tas_shift == 0 && cfg->save_frames && core_save_frame(cfg, m, f) && !cfg->dsy_aligned) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); }
                if (tas_shift == 0) {
                    static __thread uint32_t fpx[512 * 512];
                    int fw = 0, fh = 0, have_px = 0;
                    int want_watch = cfg->watch_every && m->render && dp_watch_frame && (f % cfg->watch_every == 0);
                    int want_flight_scr = flight && m->render && (ref_cfg || want_watch || cfg->flight_dir);
                    static DpScrWriter *scr_out; static int scr_init;   // DEEPEEL_SCREEN_OUT: the screen stream desync run compares with the oracle's
                    if (!scr_init) { scr_init = 1; scr_out = dp_scr_open_env(); }
                    int want_scr = scr_out && m->render && dp_scr_wants(scr_out, f);
                    if ((want_watch || want_flight_scr || want_scr) && m->render(m, fpx, 512u * 512u, &fw, &fh) && fw > 0 && fh > 0)
                        have_px = 1;
                    if (want_scr && have_px) dp_scr_put(scr_out, f, fpx, fw, fh);
                    if (want_watch && have_px) {
                        if (m->audio_read && dp_watch_audio) { int16_t au[2 * 1024]; unsigned n = m->audio_read(m, au, 1024); if (n) dp_watch_audio(au, n); }
                        dp_watch_frame(fpx, fw, fh, f, (uint32_t)f, (uint32_t)cfg->tas_frames, 0);
                    } else if (!cfg->watch_every && ref_cfg && dp_fb_sync_gate) {
                        dp_fb_sync_gate(f);
                    }
                    if (flight && dp_flight_on_frame(flight, m, f, tas_cur_pad, have_px ? fpx : NULL, fw, fh, sess_cov)) {
                        __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED);
                        pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
                    }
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
                static int env_shift = -99;   // DP_TAS_PAD_SHIFT=k: the unshifted replay sees the movie's input k frames later (Gens-rr films: 1)
                if (env_shift == -99) { const char *e = getenv("DP_TAS_PAD_SHIFT"); env_shift = e && *e ? atoi(e) : 0; }
                int64_t k = (int64_t)f - tas_shift - (tas_shift == 0 ? env_shift : 0);
                if (tas_shift == 0 && cfg->snap_every && cfg->snap_dir && f > 0 && f % cfg->snap_every == 0 && k >= 0 && k < (int64_t)cfg->tas_frames && m->state_bytes && m->save) {
                    // autonomous campaign: the machine state every snap_every movie frames, restartable with --from-state
                    char sfn[700]; snprintf(sfn, sizeof sfn, "%s/s%llu.state", cfg->snap_dir, (unsigned long long)f);
                    core_snapshot(m, sfn);
                }
                if (tas_shift == 0 && cfg->live_frame) core_live_frame(cfg, m, f);
                if (tas_shift == 0 && cfg->tas_summary && cfg->tas_frames && shot_next < 8 && k >= (int64_t)((uint64_t)shot_next * cfg->tas_frames / 8)) { core_tas_shot(cfg, m, f, "key"); shot_next++; }
                if (tas_shift == 0 && cfg->tas_stall_frames && sess_seen && k >= 0 && k < (int64_t)cfg->tas_frames) {
                    // stagnation: no ROM byte new to this replay for tas_stall_frames frames = a desynced (or idle) movie
                    uint64_t cov = sess_cov + (w->cobs.data_new - run_d0);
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
                    uint8_t *cp = malloc(sh->sbytes);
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
                                uint8_t *bp = malloc(sh->sbytes ? sh->sbytes : 1);
                                if (!bp) break;
                                m->save(m, bp);
                                pthread_mutex_lock(&sh->mu);
                                queue_push(sh, m, (Pending){ bp, m->pc(m), 0, 0, SESSION_PLAY + 16u + (unsigned)((loc->tas_ckpts * 3u + bi * 5u + 1u) % PLAY_PADS(m)), 0, 0, DP_SRC_SESSION });
                                pthread_cond_signal(&sh->cv);
                                pthread_mutex_unlock(&sh->mu);
                                loc->ckpt_bursts++;
                            }
                        }
                        // A1: B3 generalized beyond the platform registry: the live checkpoints (a game state, not the
                        // power-on one) seed every entry point the platform queued at boot (cfg->seeds: reset, vectors,
                        // user entries, music rips).  The reset seed replays boot validation (SRAM checks, mapper init)
                        // from a live state.  >= 16 of 256 sampled work-RAM bytes must differ from every chosen state, at most 4.
                        int diverse = 0;
                        if (!cfg->no_vectors && !cfg->no_live_seeds && cfg->seeds && cfg->n_seeds) {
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
                            for (size_t ei = 0; ei < cfg->n_seeds; ei++) {
                                uint32_t vpc = cfg->seeds[ei];
                                int pad = 1;
                                for (unsigned q = 0; q < 8 && pad; q++) { uint8_t bb = m->fetch(m, vpc + q); pad = bb == 0x00 || bb == 0xFF; }
                                uint8_t *lp = pad ? NULL : malloc(sh->sbytes);
                                if (!lp) continue;
                                memcpy(lp, cp, sh->sbytes);
                                pthread_mutex_lock(&sh->mu);
                                queue_push(sh, m, (Pending){ lp, vpc, 1, 0, 0, 1, 1, DP_SRC_SESSION });
                                pthread_mutex_unlock(&sh->mu);
                                loc->live_seeds++;
                            }
                        }
                    }
                }
                if (k >= (int64_t)cfg->tas_frames) {
                    m->set_input(m, 0); tas = 0;
                    tas_ended = 1;
                    if (tas_shift == 0 && cfg->tas_report) {
                        FILE *rf = fopen(cfg->tas_report, "w");
                        if (rf) { fprintf(rf, "frames=%llu end=%llu stalled=%d stall_frame=%llu last_new=%llu new_bytes=%llu\n", (unsigned long long)cfg->tas_frames, (unsigned long long)f,
                                          tas_stalled_at ? 1 : 0, (unsigned long long)tas_stalled_at, (unsigned long long)tas_last_new, (unsigned long long)sess_cov); fclose(rf); }
                    }
                    if (tas_shift == 0 && cfg->tas_summary && dp_tasshot_finish) {
                        core_tas_shot(cfg, m, f, "end");
                        DpTasSummary ts = { cfg->tas_name, cfg->tas_emu, cfg->tas_profile, cfg->tas_rom, cfg->tas_frames, f, tas_stalled_at ? 1 : 0, tas_stalled_at, sess_cov, sh->out->flags, sh->out->rom_size };
                        dp_tasshot_finish(cfg->tas_summary, &ts);
                    }
                    if (tas_shift == 0 && cfg->replay_only && !cfg->observe) { __atomic_store_n(&sh->halt, 4, __ATOMIC_RELAXED); pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu); } if (tas_shift == 0) fprintf(stderr, "deepeel: TAS movie played to its end (%llu frames)\n", (unsigned long long)cfg->tas_frames);
                    // the end state of the unshifted movie keeps running as an attract session (no input; it stops on stagnation: --attract-stall)
                    if (tas_shift == 0 && !cfg->no_sessions && m->frame) {
                        uint8_t *ep = malloc(sh->sbytes);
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
                                uint8_t *cp = malloc(sh->sbytes);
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
                if ((attract || play) && m->poke)   // frozen memory: the sessions then observe a modified game
                    for (unsigned z = 0; z < cfg->freeze_n; z++)
                        for (unsigned k = 0; k < cfg->freeze[z].len; k++) m->poke(m, cfg->freeze[z].addr + k, cfg->freeze[z].data[k]);
                if (!burst) core_watch_publish(cfg, m, f, (uint32_t)(f - sess_f0), (uint32_t)sess_limit);   // the live screen also follows the attract/play sessions
                if ((attract || rnd) && cfg->live_frame) core_live_frame(cfg, m, f);
                vid = ++w->path_id;
                // B3: play sessions drop live states into the same pool as the movie: a checkpoint every tas_ckpt_every
                // session frames (bounded by tas_ckpt_cap) continues as a free natural path
                if (play && !burst && !cfg->no_tas_ckpt && !cfg->observe && cfg->tas_ckpt_every && f > sess_f0 && (f - sess_f0) % cfg->tas_ckpt_every == 0 &&
                    (cfg->unbounded || __atomic_load_n(&sh->sess_ckpts, __ATOMIC_RELAXED) < cfg->tas_ckpt_cap)) {
                    uint8_t *cp = malloc(sh->sbytes ? sh->sbytes : 1);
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
                                uint8_t *bp = malloc(sh->sbytes ? sh->sbytes : 1);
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
                    uint64_t cov = sess_cov + (w->cobs.data_new - run_d0);
                    if (cov != sess_last_cov) { sess_last_cov = cov; sess_prog_f = f; }
                    else if (f - sess_f0 >= cfg->attract_min && f - sess_prog_f >= cfg->attract_stall) { loc->session_frames += f - sess_f0; loc->session_stalls++; break; }
                }
                if (rnd) {
                    uint64_t c = loc->plain_new_bytes + loc->novelty_new_bytes;
                    if (c != run_c) { run_c = c; run_cf = f; }
                    if (w->cobs.data_new != run_d) { run_d = w->cobs.data_new; run_df = f; }
                    // a run that goes somewhere new is a new starting point: runs started there go deeper
                    if (cfg->snap_min && cfg->snap_dir && cfg->snap_every && run_c + run_d - snap_found >= cfg->snap_min && f - snap_f >= cfg->snap_every) {
                        char sfn[700]; snprintf(sfn, sizeof sfn, "%s/d%llu-%u-%llu.state", cfg->snap_dir, (unsigned long long)(run_c + run_d - snap_found), play_k, (unsigned long long)f);
                        core_snapshot(m, sfn);
                        snap_found = run_c + run_d; snap_f = f;
                    }
                }
                if (rnd && cfg->random_stall) {   // a random run ends after random_stall frames without a ROM byte (code or data) new to the process
                    uint64_t cov = loc->plain_new_bytes + loc->novelty_new_bytes + w->cobs.data_new;
                    if (cov != sess_last_cov) { sess_last_cov = cov; sess_prog_f = f; }
                    else if (f - sess_f0 >= cfg->random_min && f - sess_prog_f >= cfg->random_stall) { RUN_STATS(); loc->session_frames += f - sess_f0; loc->session_stalls++; break; }
                }
                if ((attract || play) && sess_limit && f - sess_f0 >= sess_limit) {
                    RUN_STATS();
                    loc->session_frames += f - sess_f0;
                    break;
                }
                if (play && (sess_limit || rnd)) {   // a random run needs no frame cap to change pads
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
                        if (rnd && cfg->random_hold) {   // now and then a long press (4 to 32 epochs): walking, charging, a held button
                            uint64_t h = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ ep ^ 0x9e3779b9u);
                            sess_hold = h % cfg->random_hold ? 0 : ep + 4u + (unsigned)((h >> 32) % 29u);
                        }
                        unsigned pick = burst ? (unsigned)(keyhash(sess_f0 ^ ((uint64_t)(rnd ? rnd_k : play_k) << 32) ^ ep) % PLAY_PADS(m))
                                              : (ep + play_k) % PLAY_PADS(m);
                        const uint32_t *const pads = m->play_pads ? m->play_pads : play_catalog;
                        uint32_t pm = pads[pick];
                        if (rnd) { uint64_t h = keyhash(sess_f0 ^ ((uint64_t)rnd_k << 32) ^ ep ^ 0x5bd1e995u); if (h & 1) pm |= pads[(h >> 8) % PLAY_PADS(m)]; if (!(h & 6)) pm = 0;   // chords and idle frames
                            const uint32_t ri = (rnd_k - 32u - cfg->random_first) & 0x3Fu;
                            if (ri < cfg->random_no_start) pm &= ~0x40u;               // 0x40: Start
                            if (ri < cfg->random_no_select) pm &= ~0x80u; }            // 0x80: Select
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
        if (sess_seen) {
            int64_t sk = m->rom_index(m, pc);
            if (sk >= 0 && (size_t)sk < loc->rom_size && !(sess_seen[sk >> 3] & (1u << (sk & 7)))) { sess_seen[sk >> 3] |= (uint8_t)(1u << (sk & 7)); sess_cov++; }
        }
        uint32_t skey, vi = site_slot(m, pc, w->site_n, &skey);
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
                           (cur_forced ? 0xd1b54a32d192ed03ull : 0)) | 1ull;
            pthread_mutex_lock(&sh->mu);
            int fresh = keyset_insert(&sh->exactset, &sh->exactcap, &sh->exactn, ek);
            pthread_mutex_unlock(&sh->mu);
            if (!fresh) { loc->state_repeats++; break; }
        }
        uint8_t bytes[10] = {0};
        if (m->fetch_n) m->fetch_n(m, pc, bytes, sizeof bytes); else for (unsigned i = 0; i < sizeof bytes; i++) bytes[i] = m->fetch(m, pc + i);
        w->cobs.age++;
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
        if (m->rom_index(m, pc) < 0) {
            int64_t pri = ridx(m, pc);
            uint32_t local_src = pri >= 0 && m->ram_source ? m->ram_source(m, (uint32_t)pri) : 0;
            int fed = m->ram_source ? local_src != 0 : (sh->fed && pri >= 0 && __atomic_load_n(&sh->fed[pri], __ATOMIC_RELAXED));
            if (cur_forced && !cfg->no_forced_ram_cut && !fed) {
                loc->forced_ram_cuts++;
                break;
            }
            loc->exec_outside++;
            if (sh->fedsrc && pri >= 0) {
                uint32_t s0 = m->ram_source ? local_src : __atomic_load_n(&sh->fedsrc[pri], __ATOMIC_RELAXED);
                uint32_t p0 = m->ram_source ? 0 : __atomic_load_n(&sh->fedprod[pri], __ATOMIC_RELAXED);
                if (s0 && cfg->rom_image && ((size_t)(s0 - 1) >= cfg->rom_image_size || cfg->rom_image[s0 - 1] != bytes[0])) s0 = 0;
                dp_ramarch_add_p(&loc->ra, (uint16_t)pc, bytes, len > 10 ? 10 : len, s0 ? (int32_t)(s0 - 1) : -1, s0 ? -1 : (p0 ? (int32_t)(p0 - 1) : -1));
            }
            if (!cur_forced && sh->fedsrc) {   // executed RAM bytes that a verbatim ROM copy produced: attribute them to their ROM source
                int any = 0;
                for (int i = 0; i < len; i++) {
                    int64_t si = ridx(m, pc + (uint32_t)i);
                    uint32_t src = si < 0 ? 0 : m->ram_source ? m->ram_source(m, (uint32_t)si) : __atomic_load_n(&sh->fedsrc[si], __ATOMIC_RELAXED);
                    if (src && src - 1 < loc->rom_size &&
                        (!cfg->rom_image || ((size_t)(src - 1) < cfg->rom_image_size && cfg->rom_image[src - 1] == bytes[i]))) {
                        __atomic_fetch_or(&loc->flags[src - 1], cfg->fabricated_forced && (cur_origin & DP_SRC_DYN_FABRICATED) ? DP_CORE_FORCED : DP_CORE_NATURAL, __ATOMIC_RELAXED);
                        any = 1;
                    }
                }
                if (any) loc->exec_wram_rom++;
            }
        }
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

                uint8_t *tmp = fresh ? malloc(sh->sbytes) : NULL;
                if (tmp) m->save(m, tmp);
                unsigned proven = isa->table_proven ? isa->table_proven(isa, m, pc, dl_len) : 0, kmax = cfg->index_max ? cfg->index_max : cfg->unbounded ? 255 : 15;
                unsigned tew = isa->table_entry_width ? isa->table_entry_width : 2u;   // B4: bytes of one table entry (the 68000 lea tables are longs)
                if (!cfg->index_max && !cfg->unbounded && proven * tew > kmax) kmax = proven * tew > 255 ? 255 : proven * tew;   // B4: the whole proven table, index scaled by the entry size
                for (unsigned k = 0; tmp && k <= kmax; k++) {   // B4: --unbounded enumerates the whole byte
                    uint8_t *snap = malloc(sh->sbytes);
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
                uint8_t *tmp = malloc(sh->sbytes);
                if (tmp) m->save(m, tmp);
                for (unsigned k = 0; tmp && k < 4; k++) {
                    uint8_t *snap = malloc(sh->sbytes);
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
                uint8_t *tmp = malloc(sh->sbytes), *snap = malloc(sh->sbytes);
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
        if (slid) loc->pad_unmarked++;
        else if (!m->observed_fetch || cfg->no_copies) mark(sh, loc, m, pc, (unsigned)len, cur_forced ? DP_CORE_FORCED : DP_CORE_NATURAL, cur_origin, w->path_actor);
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
                        if (!cur) { cur = malloc(sh->sbytes); if (!cur) break; m->save(m, cur); }
                        uint8_t *alt = malloc(sh->sbytes);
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
                m->save(m, w->wsnap);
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
                uint8_t *snap = malloc(sh->sbytes);
                int any = 0;
                while (snap && cfg->hooks->event_probe(cfg->hooks->user, m, pc, bytes, k++, snap)) {
                    any = 1;
                    pthread_mutex_lock(&sh->mu);
                    {
                        queue_push(sh, m, (Pending){ snap, pc, 0, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, DP_SRC_PROBE });
                        loc->event_probes++;
                        pthread_cond_signal(&sh->cv);
                        snap = malloc(sh->sbytes);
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
        if (cfg->hooks && (cfg->hooks->irq_alt || cfg->hooks->irq_source_alt) && m->rom_index(m, pc) >= 0 &&
            !LEAN_PATH) {   // lean replay: no IRQ-jitter snapshots on the live movie path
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
                    if (!w->irqscratch) w->irqscratch = malloc(sh->sbytes);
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
                uint8_t *snap = malloc(sh->sbytes);
                if (!snap) break;
                if (hooked) memcpy(snap, w->irqscratch, sh->sbytes);
                else {
                    int available = cfg->hooks->irq_source_alt ?
                        cfg->hooks->irq_source_alt(cfg->hooks->user, m, source, d, snap) :
                        cfg->hooks->irq_alt(cfg->hooks->user, m, d, snap);
                    if (!available) { free(snap); break; }
                }
                pthread_mutex_lock(&sh->mu);
                int fresh = rearmed || keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, ikey);
                if (fresh) kc_add(w, ikey);
                if (!fresh) free(snap);
                else {
                    queue_push(sh, m, (Pending){ snap, pc, 0, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, DP_SRC_IRQ });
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
        uint8_t *pre = NULL;
        // a conditional revisited many times in one path (a delay loop of 10^5..10^6 iterations) forks on its first turns, then
        // on powers of two only: the exit side it would queue later is the same code, and a full-state snapshot per iteration
        // (12 MiB on the Saturn) made such a boot crawl at 3k steps/s.  Counted with pruned-covered, never silent.
        if (cond && !stack_cond && w->visits[vi] > 8 && (w->visits[vi] & (w->visits[vi] - 1))) { loc->pruned_covered++; cond = 0; }
        // both sides already covered by natural paths: the fork is pruned below whatever side is taken, so the
        // full-state snapshot is not made (pruned_covered is counted all the same)
        int pre_skip = cond && !stack_cond && covered(loc, m, pc + (uint32_t)len) && covered(loc, m, (uint32_t)fi.target);   // covered by any path (natural or forced): the post-step test below prunes exactly the same forks, so the 12 MiB snapshot of a delay-loop iteration is never taken
        if ((cond || stack_cond) && !pre_skip) {
            pre = malloc(sh->sbytes);
            if (pre) m->save(m, pre);
            else { cond = 0; stack_cond = 0; }
        }
        if (tas && !tas_shift && sh->pc_state != 2) pc_trace_row(sh, m, pc);
        if (!m->run(m)) { free(pre); break; }
        if (!cur_forced && have_flow && fi.kind == DP_FLOW_INDIRECT && loc->jtent) jt_note(&w->cobs, m);
        if (stack_cond) {
            uint8_t *post = malloc(sh->sbytes);
            if (post) {
                uint32_t actual = m->pc(m);
                m->save(m, post);
                m->load(m, pre);
                CopyObs saved = w->cobs;
                w->cobs.forced = 1;
                if (m->invert_condition(m, fi.cond) && m->run(m)) {
                    uint32_t other = m->pc(m);
                    if (other != actual && !(covered(loc, m, other) && covered(loc, m, actual)) &&
                        (!cfg->hooks || !cfg->hooks->veto_fork || cfg->hooks->veto_fork(cfg->hooks->user, m, pc, other))) {
                        uint8_t *alt = malloc(sh->sbytes);
                        if (alt) {
                            m->save(m, alt);
                            Pending q = { alt, other, 1, skey, cur_input, 0, 0, cur_origin, cur_epoch };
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
                m->load(m, post);
                free(post);
            }
            free(pre); pre = NULL;
        }
        if (w->cobs.mapper_w) {
            w->cobs.mapper_w = 0;
            if (!cfg->no_bank_forks && m->bank_view && !tas && !w->cobs.forced && !LEAN_PATH) {   // a lean path drops its forks: no state is saved for them
                // B7: a write into the ROM window is a mapper register: fork once per (site, bank) on every ROM block this
                // site has not shown yet, in the state the game really reached (bounded per site, saturation counted)
                unsigned nb = (unsigned)(loc->rom_size / 0x4000), made = 0;
                int64_t site = m->rom_index(m, pc);
                uint8_t *cur = nb > 1 ? malloc(sh->sbytes) : NULL;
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
                    uint8_t *snap = malloc(sh->sbytes);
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
        if (!cfg->no_nonsense && !tas && !attract && !play) {
            // padding slide: an executed instruction inside a pure 00/FF run — the
            // code after the run is often the point of a forced entry, so keep going,
            // but garbage loops stay bounded (the 32-byte window keeps short real
            // NOP loops alive)
            if ((bytes[0] == 0x00 || bytes[0] == 0xFF) && len == 1) {
                int inpad = 1;
                for (int i = -16; i <= 16 && inpad; i++) {
                    if (!i) continue;
                    uint8_t b = m->fetch(m, pc + (uint32_t)i);
                    inpad = b == 0x00 || b == 0xFF;
                }
                if (inpad) { if (++pad_slide > 4096) { loc->pad_cuts++; break; } }
                else pad_slide = 0;
            } else pad_slide = 0;
        }
        steps++; slice_steps++;
        if (held) {   // A26: a held-pad session path (and its forks) spends its own budget, never the shared one
            loc->session_steps++;
            if (cfg->held_steps && ++held_n > cfg->held_steps) { loc->held_stops++; break; }
        } else if (attract || play) loc->session_steps++;   // a long session has its own budget: it neither spends nor waits for the shared one
        else if (++w->step_batch == 256) { __atomic_fetch_add(&sh->steps, 256, __ATOMIC_RELAXED); w->step_batch = 0; }
        if (cfg->hooks && cfg->hooks->after_step) cfg->hooks->after_step(cfg->hooks->user, m, pc);
        if (cond) {
            uint32_t after = m->pc(m);
            uint32_t fall = pc + (uint32_t)len, tgt = (uint32_t)fi.target;
            uint32_t other = after == tgt ? fall : tgt;
            if (after != tgt && after != fall) { free(pre); continue; }   // an IRQ intervened
            // pre_skip: no snapshot exists, so nothing can be queued — even if the step moved the mapping since (a CALL
            // pushing onto a mapper register) and the same addresses now look uncovered
            if (pre_skip || (covered(loc, m, other) && covered(loc, m, after))) {
                // A9: an other side covered only by forced paths is still unproven as natural: try to solve it
                if (w->win_on && w->cobs.nram && !covered_natural(loc, m, other) && solve_cond(w, cfg, pc, other, cur_input)) { loc->promoted_forced++; free(pre); }
                else { loc->pruned_covered++; free(pre); }
            } else if (cfg->hooks && cfg->hooks->veto_fork &&
                       !cfg->hooks->veto_fork(cfg->hooks->user, m, pc, other)) {
                loc->hook_vetoed++; free(pre);
            } else if (w->win_on && w->cobs.nram && !covered(loc, m, other) && solve_cond(w, cfg, pc, other, cur_input)) {
                free(pre);   // proved a legal way to the other side: no forced inversion
            } else {
                // A delayed conditional must execute its slot against the alternate
                // destination. Restore the natural path after capturing those effects.
                if (fi.replay_condition) {
                    uint8_t *live = malloc(sh->sbytes);
                    if (!live) { free(pre); loc->pending_dropped++; continue; }
                    m->save(m, live);
                    m->load(m, pre);
                    CopyObs saved = w->cobs;
                    w->cobs.forced = 1;
                    int replayed = m->invert_condition(m, fi.cond) && m->run(m) && m->pc(m) == other;
                    if (replayed) m->save(m, pre);
                    w->cobs = saved;
                    m->load(m, live);
                    free(live);
                    if (!replayed) { free(pre); continue; }
                }
                uint64_t pk = 0;
                if (!cfg->no_proj && m->ctx_reg_hash && loc->live && w->pcache) {   // A5: the memo before the locks: a (site, projection) key once spent stays spent (the shared set only grows)
                    pk = proj_key(loc, m, pc, other) ^ 0xC11C11C11ull;
                    if (w->pcache[keyhash(pk) & (w->pcap - 1)] == pk + 1) { loc->proj_pruned++; free(pre); continue; }
                }
                pthread_mutex_lock(&sh->mu);
                int64_t sk_ = m->rom_index(m, pc);
                uint32_t *cnt = site_count(&sh->sites, (sk_ >= 0 ? (uint32_t)sk_ + 1u : (pc | 0x80000000u)) ^ ((uint32_t)cur_epoch * 0x9E3779B1u));   // B3: the cap restarts in each checkpoint epoch   // A5: per ROM site (bank-aware), not per pc
                int pushed = 0;
                if (!cfg->no_proj && m->ctx_reg_hash && loc->live && w->pcache) {   // A5: the memo before the locks: a (site, projection) key once spent stays spent (the shared set only grows)
                    uint64_t pk = proj_key(loc, m, pc, other) ^ 0xC11C11C11ull;
                    if (w->pcache[keyhash(pk) & (w->pcap - 1)] == pk + 1) { loc->proj_pruned++; pthread_mutex_unlock(&sh->mu); free(pre); continue; }
                }
                if (cfg->cell_hi > cfg->cell_lo || !cfg->no_cells) {
                    if (cell_insert(sh, cell_key(cfg, sh->ramread, m, other))) loc->cells++;
                    else { loc->cell_pruned++; pthread_mutex_unlock(&sh->mu); free(pre); continue; }
                }
                if (!cfg->no_proj && m->ctx_reg_hash && loc->live) {   // C11: the same target under the same projected context was queued already
                    if (!cell_insert(sh, proj_key(loc, m, pc, other) ^ 0xC11C11C11ull)) { loc->proj_pruned++; pthread_mutex_unlock(&sh->mu); free(pre); continue; }
                    else if (w->pcache && pk) w->pcache[keyhash(pk) & (w->pcap - 1)] = pk + 1;   // A5: remember the freshly spent key
                }
                if (cfg->fork_site_cap && *cnt >= cfg->fork_site_cap) {
                    loc->sat_site++;
                    if (!cur_epoch) {
                        w->capped[site_slot(m, pc, w->site_n, NULL)] = skey;   // the fast path above skips the site from now on
                        pthread_mutex_unlock(&sh->mu);   // defer_state takes the lock itself
                        defer_state(sh, m, loc, (Pending){ pre, other, 1, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, cur_origin, cur_epoch });
                        pre = NULL;   // P7: the capped fork joins the deferred frontier (the defer owns the snapshot; it is kept for --resume, never re-run here)
                        pthread_mutex_lock(&sh->mu);
                    }
                }
                else {
                    queue_push(sh, m, (Pending){ pre, other, 1, (uint32_t)(m->rom_index(m, pc) + 1), cur_input, 0, 0, cur_origin, cur_epoch });
                    (*cnt)++;
                    if (cur_epoch && cfg->fork_site_cap && *site_count(&sh->sites, sk_ >= 0 ? (uint32_t)sk_ + 1u : (pc | 0x80000000u)) >= cfg->fork_site_cap) loc->epoch_forks++;   // B3: a fork the cap would have refused outside any epoch
                    loc->forks++;
                    pushed = 1;
                    pthread_cond_signal(&sh->cv);
                }
                pthread_mutex_unlock(&sh->mu);
                if (!pushed) free(pre);
            }
        }
        if (fi.kind == DP_FLOW_COND) w->win_on = w->cobs.track = 0;
    }
    w->win_on = w->cobs.track = 0;
    if (flight) {
        w->cobs.flight = NULL;
        dp_flight_destroy(flight);
        flight = NULL;
    }
    free(sess_seen);
}

// progress line: steps, paths, queue, workers busy, ROM bytes seen so far
static void *monitor_main(void *arg) {
    Shared *sh = arg;
    unsigned secs = sh->cfg->progress_secs, t = 0;
    time_t t0 = time(NULL); long last_snap = 0;
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {0, 100000000};
        nanosleep(&ts, NULL);
        if (++t < secs * 10) continue;
        t = 0;
        size_t nat = 0, forced = 0;
        for (size_t i = 0; i < sh->out->rom_size; i++) {
            uint8_t f = sh->out->flags[i];
            if (f & DP_CORE_NATURAL) nat++;
            if (f & DP_CORE_FORCED) forced++;
        }
        pthread_mutex_lock(&sh->mu);
        size_t qn = sh->qn; int act = sh->active;
        pthread_mutex_unlock(&sh->mu);
        unsigned long long st = __atomic_load_n(&sh->steps, __ATOMIC_RELAXED);
        long el = (long)(time(NULL) - t0);
        fprintf(stderr, "[%ldm%02lds] steps %llu (%.1f M/s) paths %llu queue %zu busy %d ROM bytes natural %zu forced %zu%s\n",
                el / 60, el % 60, st, el ? st / 1e6 / el : 0.0,
                (unsigned long long)__atomic_load_n(&sh->paths_done, __ATOMIC_RELAXED), qn, act, nat, forced,
                sh->cfg->max_total ? "" : " (no step limit)");
        if (sh->cfg->live_flags) {   // supervisor feed: header "COV1"+size, then one flag byte per ROM index (read-while-written is harmless: flags only grow)
            char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", sh->cfg->live_flags);
            FILE *lf = fopen(tmp, "wb");
            if (lf) {
                uint32_t hd[2] = { 0x31564F43u, (uint32_t)sh->out->rom_size };
                int lok = fwrite(hd, 4, 2, lf) == 2 && fwrite(sh->out->flags, 1, sh->out->rom_size, lf) == sh->out->rom_size;
                if (fclose(lf) || !lok || rename(tmp, sh->cfg->live_flags)) unlink(tmp);
            }
        }
        if (sh->cfg->snap_cov && sh->cfg->snap_secs && sh->snap_m && el - last_snap >= (long)sh->cfg->snap_secs) {   // periodic coverage snapshot: a crash or a kill no longer loses the run
            char tmp[1024];
            snprintf(tmp, sizeof tmp, "%s.tmp", sh->cfg->snap_cov);
            dp_core_write_cov(tmp, "snapshot", sh->snap_m, sh->out);
            int ok = rename(tmp, sh->cfg->snap_cov) == 0;
            last_snap = el;
            fprintf(stderr, "[%ldm%02lds] snapshot %s: %s (natural %zu, forced %zu)\n", el / 60, el % 60, sh->cfg->snap_cov, ok ? "written" : "FAILED", nat, forced);
        }
    }
    return NULL;
}


// adaptive mode: every second, allowed = cores not used by other processes, lowered when
// MemAvailable is under 10% of the total or 1 GiB.  Worker 0 always runs.
static int read_cpu(unsigned long long *idle, unsigned long long *total) {
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return 0;
    unsigned long long v[8] = {0};
    int n = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
    fclose(f);
    if (n < 4) return 0;
    unsigned long long t = 0;
    for (int i = 0; i < 8; i++) t += v[i];
    *idle = v[3] + v[4]; *total = t;
    return 1;
}
static int read_mem(unsigned long long *avail_kb, unsigned long long *total_kb) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char line[128]; int got = 0;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "MemTotal: %llu", total_kb) == 1) got |= 1;
        else if (sscanf(line, "MemAvailable: %llu", avail_kb) == 1) got |= 2;
    }
    fclose(f);
    return got == 3;
}
static void *controller_main(void *arg) {
    Shared *sh = arg;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN); if (ncpu < 1) ncpu = 1;
    unsigned long long i0 = 0, t0 = 0, i1, t1;
    int have = read_cpu(&i0, &t0);
    unsigned ram_cap = sh->wmax;
    struct timespec pc0, pc1, w0, w1;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &pc0); clock_gettime(CLOCK_MONOTONIC, &w0);
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {1, 0};
        nanosleep(&ts, NULL);
        if (!have || !read_cpu(&i1, &t1) || t1 <= t0) { have = read_cpu(&i0, &t0); continue; }
        double busy = ncpu * (1.0 - (double)(i1 - i0) / (double)(t1 - t0));   // cores in use, ours included
        i0 = i1; t0 = t1;
        unsigned cur = __atomic_load_n(&sh->allowed, __ATOMIC_RELAXED);
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &pc1); clock_gettime(CLOCK_MONOTONIC, &w1);
        double dw = (w1.tv_sec - w0.tv_sec) + (w1.tv_nsec - w0.tv_nsec) / 1e9;
        double ours_cpu = dw > 0 ? ((pc1.tv_sec - pc0.tv_sec) + (pc1.tv_nsec - pc0.tv_nsec) / 1e9) / dw : 0;   // cores we really got
        pc0 = pc1; w0 = w1;
        double others = busy - ours_cpu; if (others < 0) others = 0;   // cores taken by other processes
        unsigned ours = (unsigned)(ours_cpu + 0.5);
        long want = (long)(ncpu - others + 0.5);
        unsigned long long av, tot;
        if (read_mem(&av, &tot)) {   // RAM cap: persistent, lowered under 10% / 1 GiB free, lifted only above 20% / 2 GiB
            if (av < tot / 10 || av < 1048576ull) { if (ram_cap > 1) ram_cap--; }
            else if (av > tot / 5 && av > 2097152ull && ram_cap < sh->wmax) ram_cap++;
        }
        if (want > (long)ram_cap) want = ram_cap;
        if (want < (long)sh->wmin) want = sh->wmin;
        if (want > (long)sh->wmax) want = sh->wmax;
        if (want != (long)cur && (labs(want - (long)cur) > 1 || want == (long)sh->wmin || want == (long)sh->wmax)) {
            fprintf(stderr, "core: auto workers %u -> %ld (cores busy %.1f, ours %u)\n", cur, want, busy, ours);
            __atomic_store_n(&sh->allowed, (unsigned)want, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
        }
    }
    return NULL;
}

// generic time limits: --min-time S (no stagnation stop before), --max-time S (hard stop),
// --stall-time S (stop after S seconds without a newly covered ROM byte).  All optional, all platforms.
static void *limits_main(void *arg) {
    Shared *sh = arg;
    const DpCoreConfig *cfg = sh->cfg;
    time_t t0 = time(NULL), last_gain = t0;
    size_t seen = 0;
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {0, 200000000};
        nanosleep(&ts, NULL);
        time_t now = time(NULL);
        size_t n = 0;
        for (size_t i = 0; i < sh->out->rom_size; i++) if (sh->out->flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)) n++;
        if (n != seen) { seen = n; last_gain = now; }
        int why = 0;
        if (cfg->max_secs && (uint32_t)(now - t0) >= cfg->max_secs) why = 1;
        else if (cfg->stall_secs && (uint32_t)(now - t0) >= cfg->min_secs && (uint32_t)(now - last_gain) >= cfg->stall_secs) why = 2;
        if (why) {
            __atomic_store_n(&sh->halt, why, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
            break;
        }
    }
    return NULL;
}


// C4: static inference over the classified map, one implementation for every ISA.  Padding runs, small gaps between
// classified cells and the siblings of copied tables are tagged in r->inferred (DP_MAP_*): inferences, never
// observations, and a classified byte is never overwritten.
static void infer_static(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg) {
    const uint8_t *img = cfg->rom_image;
    size_t n = r->rom_size;
    if (!img || cfg->rom_image_size < n || !n) return;
    r->inferred = calloc(n, 1);
    if (!r->inferred) return;
    const uint8_t any = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_COPIED | DP_CORE_COMPRESSED | DP_CORE_DATA | DP_CORE_STATIC;
    const uint8_t code = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC;
    // padding: a run of one value over bytes nothing classified ($00/$FF from 8 bytes, the others from 32)
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j < n && img[j] == img[i] && !(r->flags[j] & any)) j++;
        size_t len = j - i;
        if (len >= ((img[i] == 0 || img[i] == 0xFF) ? 8u : 32u)) {
            for (size_t k = i; k < j; k++) r->inferred[k] = DP_MAP_PAD;
            r->padding_bytes += len;
        }
        i = j > i ? j : i + 1;
    }
    // copy-table siblings: a verbatim-copied run whose source address appears as a word of a data table; the other
    // entries of that table point at same-length siblings.  The word resolves through the machine's final mapping.
    const unsigned pw = m->isa && m->isa->ptr_width ? m->isa->ptr_width : 0;
    if (pw == 2 || pw == 4) {
        unsigned be = m->isa->big_endian;
        for (size_t s = 0; s < n;) {
            if (!(r->flags[s] & DP_CORE_COPIED)) { s++; continue; }
            size_t e = s; while (e < n && (r->flags[e] & DP_CORE_COPIED)) e++;
            size_t len = e - s;
            if (len >= 8 && len <= 4096) {
                for (size_t k = 0; k + pw <= n; k++) {
                    if (!(r->flags[k] & DP_CORE_DATA) && !(k && (r->flags[k - 1] & DP_CORE_DATA))) continue;
                    uint32_t w = 0;
                    for (unsigned b = 0; b < pw; b++) w |= (uint32_t)img[k + (be ? pw - 1 - b : b)] << (8 * b);
                    int64_t head = m->rom_index(m, w);   // the copy's first byte can be missed by the read/write pairing: accept a table word a few bytes before the run
                    if (head < 0 || (size_t)head > s || s - (size_t)head > 3) continue;
                    size_t blen = len + (s - (size_t)head);
                    if (blen < 16) continue;
                    size_t t0 = k, t1 = k + pw; unsigned entries = 1;
                    for (;;) {   // walk the table both ways while the words resolve into the ROM
                        if (entries >= 256 || t0 < pw) break;
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[t0 - pw + (be ? pw - 1 - b : b)] << (8 * b);
                        if (m->rom_index(m, v) < 0) break;
                        t0 -= pw; entries++;
                    }
                    for (;;) {
                        if (entries >= 256 || t1 + pw > n) break;
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[t1 + (be ? pw - 1 - b : b)] << (8 * b);
                        if (m->rom_index(m, v) < 0) break;
                        t1 += pw; entries++;
                    }
                    if (entries < 2) continue;
                    r->sib_tables++;
                    for (size_t q = t0; q < t1; q += pw) {
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[q + (be ? pw - 1 - b : b)] << (8 * b);
                        int64_t tb = m->rom_index(m, v);
                        if (tb < 0 || tb == head) continue;
                        size_t end = (size_t)tb + blen > n ? n : (size_t)tb + blen;
                        int hit = 0;
                        for (size_t i = (size_t)tb; i < end && !hit; i++) if (r->flags[i] & code) hit = 1;
                        if (hit) { r->sib_refused++; continue; }
                        for (size_t i = (size_t)tb; i < end; i++)
                            if (!(r->flags[i] & any) && !r->inferred[i]) { r->inferred[i] = DP_MAP_INF_DATA; r->sib_bytes++; }
                    }
                    for (size_t q = t0; q < t1; q++) if (!(r->flags[q] & any) && !r->inferred[q]) r->inferred[q] = DP_MAP_TABLE;
                }
            }
            s = e;
        }
    }
    // jump tables: around a data cell the run read, contiguous words that resolve to executed code form a dispatch table
    if (pw == 2 || pw == 4) {
        unsigned be = m->isa->big_endian;
        #define JT_WORD(p, out) do { uint32_t v_ = 0; for (unsigned b_ = 0; b_ < pw; b_++) v_ |= (uint32_t)img[(p) + (be ? pw - 1 - b_ : b_)] << (8 * b_); \
            int64_t t_ = m->rom_index(m, v_); (out) = (t_ >= 0 && (size_t)t_ < n && (r->flags[t_] & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))); } while (0)
        for (size_t k = 0; k + pw <= n; k++) {
            if (!(r->flags[k] & DP_CORE_DATA) || (r->flags[k] & (DP_CORE_NATURAL | DP_CORE_FORCED))) continue;
            for (unsigned al = 0; al < pw; al++) {
                if (k < al) continue;
                size_t a = k - al; int ok;
                if (a + pw > n) continue;
                JT_WORD(a, ok);
                if (!ok || r->inferred[a] == DP_MAP_TABLE) continue;
                size_t lo = a, hi = a; unsigned entries = 1;
                for (;;) { if (lo < pw || entries >= 256) break; JT_WORD(lo - pw, ok); if (!ok) break; lo -= pw; entries++; }
                for (;;) { if (hi + 2 * pw > n || entries >= 256) break; JT_WORD(hi + pw, ok); if (!ok) break; hi += pw; entries++; }
                if (entries < 2) continue;
                r->jt_tables++;
                for (size_t q = lo; q < hi + pw; q++)
                    if (!(r->flags[q] & (DP_CORE_NATURAL | DP_CORE_FORCED)) && r->inferred[q] != DP_MAP_TABLE) { r->inferred[q] = DP_MAP_TABLE; r->jt_bytes++; }
                break;
            }
        }
        #undef JT_WORD
    }
    // small gaps between classified cells
    for (size_t i = 0; i < n;) {
        if ((r->flags[i] & any) || r->inferred[i]) { i++; continue; }
        size_t j = i;
        while (j < n && !(r->flags[j] & any) && !r->inferred[j]) j++;
        size_t len = j - i;
        uint8_t lf = i ? r->flags[i - 1] : 0, rf = j < n ? r->flags[j] : 0, c = 0;
        int lpad = i && r->inferred[i - 1] == DP_MAP_PAD, rpad = j < n && r->inferred[j] == DP_MAP_PAD;
        int ltab = i && r->inferred[i - 1] == DP_MAP_TABLE, rtab = j < n && r->inferred[j] == DP_MAP_TABLE;
        if (len <= 3 && (lf & code) && (rf & code)) c = DP_MAP_INF_CODE;
        else if (len <= 1024 && lpad && (j >= n || rpad || !(rf & any))) c = DP_MAP_INF_PAD;
        else if (len <= 1024 && ((lf & any) || (rf & any))) c = DP_MAP_INF_DATA;
        /* The residual shapes of a long campaign (Zelda US: the last unknown
         * bytes): a small gap inside a run of table entries — the period
         * detection missed an entry — stays table; and a data gap bounded by
         * another inference (inferred-data blob tail, table|padding or
         * table|table boundary) with no kernel-classified code on either side
         * stays inferred data — the same data-continuity shape the report
         * level has always inferred (data neighbours, up to 1024).  All are
         * inferences, never observations. */
        else if (len <= 16 && ltab && rtab) c = DP_MAP_TABLE;
        else if (len <= 1024 && !((lf | rf) & code) &&
                 ((i && (r->inferred[i - 1] == DP_MAP_INF_DATA || r->inferred[i - 1] == DP_MAP_TABLE)) ||
                  (j < n && (r->inferred[j] == DP_MAP_INF_DATA || r->inferred[j] == DP_MAP_TABLE))))
            c = DP_MAP_INF_DATA;
        if (c) {
            for (size_t k = i; k < j; k++) r->inferred[k] = c;
            if (c == DP_MAP_INF_CODE) r->inferred_code += len; else if (c == DP_MAP_INF_PAD) r->inferred_pad += len; else if (c == DP_MAP_TABLE) r->jt_bytes += len; else r->inferred_data += len;
        }
        i = j;
    }
}

#undef LEAN_PATH
static void *worker_main(void *arg) {
    Worker *w = arg;
    Shared *sh = w->sh;
    const DpCoreConfig *cfg = sh->cfg;
    if (w->m->attach && !w->m->attach(w->m)) {
        fprintf(stderr, "core: worker could not build its machine, retired\n");
        return NULL;
    }
    // each worker hooks its own machine from its own thread (platform state may be thread-local)
    DpObservers obsv = { NULL, obs_read, obs_write, obs_copy, obs_io, obs_mode, obs_rom };
    if (!cfg->no_copies && w->m->observe) w->m->observe(w->m, &obsv, &w->cobs);
    pthread_mutex_lock(&sh->mu);
    for (;;) {
        for (;;) {
            if (__atomic_load_n(&sh->halt, __ATOMIC_RELAXED)) {   // drop the backlog (the disk spool stays reported as left)
                if (!cfg->state_dir) {   // with --state-dir the backlog is kept for the frontier file
                    w->loc.pending_dropped += sh->qn;
                    for (size_t i = 0; i < sh->qn; i++) free(sh->q[i].state);
                    sh->qn = 0;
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
        if (!session_first)
        for (size_t i = spool_pick != SIZE_MAX ? 0 : sh->qn; i-- > 0;)   // the few long sessions (attract / play) start before the fork backlog
            if (sh->q[i].input >= SESSION_ATTRACT) { pick = i; session_first = 1; break; }
        if (spool_pick == SIZE_MAX && !session_first && w->m->vector_seeds && !(cfg->tas_masks || cfg->tas_masks32))   // after the natural path/session has had its turn (a handler can run on into the game as a forced path and pollute it); vector-table handlers (exception/interrupt entries) are short: first, so they never starve behind a session
            for (size_t i = sh->qn; i-- > 0;)
                if (sh->q[i].vector && sh->q[i].seed && !covered(&w->loc, w->m, sh->q[i].pc)) { pick = i; session_first = 1; break; }
        if (spool_pick == SIZE_MAX && !session_first && !cfg->no_novelty_order) {
            double best = -1;
            for (size_t i = sh->qn; i-- > 0;) {
                if (sh->q[i].origin != DP_SRC_SESSION) {   // B3: a live checkpoint resumes from covered code by design; its cell's visit count orders it
                    uint32_t tri = sh->q[i].tri;   // P2/A19: the index stored at push, not the worker's current mapping
                    if (tri && tri - 1 < sh->out->rom_size
                        ? (__atomic_load_n(&sh->out->flags[tri - 1], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED))
                        : covered(&w->loc, w->m, sh->q[i].pc)) continue;
                }
                double sc = 0;   // AFL-like: rare, productive parent sites first; latest wins ties
                uint32_t st = sh->q[i].site;
                if (!cfg->no_site_score && st && st <= sh->out->rom_size)
                    sc = (1.0 + sh->site_gain[st - 1]) / (1.0 + sh->site_picks[st - 1]);
                if (sc > best) { best = sc; pick = i; }
                if (cfg->no_site_score) break;
            }
            if (best > 0 && pick != sh->qn - 1) w->loc.site_scored_picks++;
            if (pick != sh->qn - 1) { w->loc.novelty_picks++; w->loc.in_novelty_path = 1; }
        }
        Pending p = sh->q[pick];
        sh->q[pick] = sh->q[sh->qn - 1];
        sh->qn--;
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

// One appended "magic size entries" section of the coverage file: NULL when
// absent or short.  The tail reads strictly in write order — one miss ends it,
// later sections cannot align anymore.
static void *cov_tail_section(FILE *cf, uint32_t magic, size_t n, size_t esz, int *aligned) {
    if (!*aligned) return NULL;
    uint32_t hd[2];
    if (fread(hd, 1, sizeof hd, cf) != sizeof hd || hd[0] != magic || hd[1] != n) { *aligned = 0; return NULL; }
    void *p = malloc(n ? n * esz : 1);
    if (!p || fread(p, esz, n, cf) != n) { free(p); *aligned = 0; return NULL; }
    return p;
}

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
    uint64_t avail = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    char ln[160];
    while (f && fgets(ln, sizeof ln, f)) { unsigned long kb; if (sscanf(ln, "MemAvailable: %lu kB", &kb) == 1) { avail = (uint64_t)kb * 1024u; break; } }
    if (f) fclose(f);
    char cg[256] = "";
    f = fopen("/proc/self/cgroup", "r");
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

static int core_dsy_boot(DpMachine *m, const DpCoreConfig *cfg, DpCoreResult *out) {
    if (!m || !m->frame || !m->run || (m->attach && !m->attach(m))) {
        fprintf(stderr, "deepeel: boot capture requires a machine with frame and execution hooks\n");
        return 0;
    }
    if (cfg->tas_frames || cfg->from_state || cfg->resume || cfg->campaign) {
        fprintf(stderr, "deepeel: boot capture requires a fresh machine and neutral input\n");
        return 0;
    }
    const char *from = getenv("DEEPEEL_DSY_FROM");
    const char *sample = getenv("DEEPEEL_DSY_STRIDE");
    const uint32_t first = from ? (uint32_t)strtoul(from, NULL, 10) : 1;
    const uint32_t stride = sample ? (uint32_t)strtoul(sample, NULL, 10) : 1;
    if (!first || first > cfg->dsy_boot_frames || !stride) return 0;
    DpDsyWriter writer;
    if (!dp_dsy_open_capture(&writer, cfg->dsy_path, 1)) {
        fprintf(stderr, "deepeel: cannot open %s for capture\n", cfg->dsy_path);
        return 0;
    }
    static const DpObservers capture_observers = {0};
    if (m->observe) m->observe(m, &capture_observers, NULL);
    if (m->set_input) m->set_input(m, 0);
    uint64_t start = m->frame(m), completed = 0, frame_steps = 0;
    while (completed < cfg->dsy_boot_frames &&
           (!cfg->stop_requested || !*cfg->stop_requested) &&
           (!cfg->max_total || out->steps < cfg->max_total) &&
           frame_steps < 20000000 && m->run(m)) {
        out->steps++;
        frame_steps++;
        uint64_t current = m->frame(m) - start;
        if (current == completed) continue;
        if (current != completed + 1) break;
        if (current >= first && (current == cfg->dsy_boot_frames || (current - first) % stride == 0) &&
            !dp_dsy_capture(&writer, m, (uint32_t)current)) break;
        completed = current;
        if (cfg->save_frames) core_save_frame(cfg, m, current);
        frame_steps = 0;
    }
    int ok = !fflush(writer.f) && completed == cfg->dsy_boot_frames;
    dp_dsy_close(&writer);
    if (!ok) fprintf(stderr, "deepeel: boot capture stopped after %llu of %u frames in %s\n",
                     (unsigned long long)completed, cfg->dsy_boot_frames, cfg->dsy_path);
    return ok;
}

// DEEPEEL_DSY_TIMING_TRACE on a platform without its own timing trace: one `cpu` row per executed instruction (the TSV
// `deepeel desync first --unit cpu` reads, the same layout as BizHawk's BIZHAWK_TRACE), frame = the boundary being reached
typedef struct { FILE *f; uint32_t frame, first, last; } PcTrace;
static void pc_trace_step(void *user, uint32_t pc, uint8_t op, int entry) {
    PcTrace *t = user; (void)op; (void)entry;
    if (t->frame >= t->first && t->frame <= t->last) fprintf(t->f, "%u\t0\tcpu\t0\t0\t%06x\t0\t0\t0\t0\t0\t0\t0\t0\t0\t-\n", t->frame, pc & 0xffffff);
}

static int core_dsy_movie(DpMachine *m, const DpCoreConfig *cfg) {
    const char *from = getenv("DEEPEEL_DSY_FROM");
    const char *stop = getenv("DEEPEEL_DSY_FRAMES");
    const char *sample = getenv("DEEPEEL_DSY_STRIDE");
    const uint32_t first = from ? (uint32_t)strtoul(from, NULL, 10) : 1;
    const uint32_t last = stop ? (uint32_t)strtoul(stop, NULL, 10) : cfg->tas_frames;
    const uint32_t stride = sample ? (uint32_t)strtoul(sample, NULL, 10) : 1;
    if (!first || first > last || last > cfg->tas_frames || !stride ||
        (m->attach && !m->attach(m)) || m->frame(m) != 0) return 0;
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
    uint32_t frame = 0;
    while (frame < last && (!cfg->stop_requested || !*cfg->stop_requested)) {
        const uint32_t input = cfg->tas_masks32 ? cfg->tas_masks32[frame] : cfg->tas_masks[frame];
        m->set_input(m, input);
        ++frame; pt.frame = frame;
        if (!m->advance_frame(m, cfg->save_frames != NULL) || m->frame(m) != frame) break;
        if (frame >= first && (frame == last || (frame - first) % stride == 0) &&
            !dp_dsy_capture(&writer, m, frame)) break;
        if (cfg->save_frames) core_save_frame(cfg, m, frame);
        if (frame == last && fflush(writer.f) == 0) {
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
            fprintf(stderr, "deepeel: --dsy2 requires an unshifted TAS replay with frame and input hooks\n");
            return 0;
        }
        char source[128];
        if (!cfg->dsy_rom || !cfg->dsy_movie) {
            fprintf(stderr, "deepeel: missing TASVideos lookup inputs for capture\n");
            return 0;
        }
        dp_tasshot_emu(cfg->dsy_rom, cfg->tas_frames, cfg->dsy_movie, source, sizeof source);
        if (!*source) {
            fprintf(stderr, "deepeel: TASVideos could not resolve %s (%u frames)\n",
                    cfg->dsy_movie, cfg->tas_frames);
            return 0;
        }
        fprintf(stderr, "deepeel: capture source %s\n", source);
        if (getenv("DEEPEEL_DSY_DIRECT") && m->advance_frame && cfg->replay_only &&
            !cfg->from_state && !cfg->resume && !cfg->watch_every && !cfg->observe)
            return core_dsy_movie(m, cfg);
    }
    if (!m->pc || !m->set_pc) { out->no_pc = 1; return 1; }
    out->flags = calloc(rom_size ? rom_size : 1, 1);
    out->prov = calloc(rom_size ? rom_size : 1, 1);
    out->dest = calloc(rom_size ? rom_size : 1, 1);
    out->jtent = calloc(rom_size ? rom_size : 1, 1);
    if (m->isa && m->isa->mode_mask) out->isa_mode = calloc(rom_size ? rom_size : 1, 1);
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
    if (!out->flags || !out->prov || !out->dest || !out->src_flags || !out->first_seen || !out->first_actor || !out->hits) { dp_core_result_free(out); return 0; }
    if (cfg->on_live) cfg->on_live(cfg->on_live_user, out);
    else if (g_live_cb) g_live_cb(g_live_user, out);

    Shared sh;
    memset(&sh, 0, sizeof sh);
    pthread_mutex_init(&sh.mu, NULL);
    pthread_cond_init(&sh.cv, NULL);
    sh.out = out; sh.cfg = cfg; sh.snap_m = m;
    sh.sbytes = m->state_bytes(m);
    if (cfg_unb.queue_auto) {   // the queue holds whole machine snapshots: bound it by what the RAM can carry, the rest spills to the disk spool
        uint64_t budget = dp_mem_budget();
        if (budget) {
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
        w->loc.refs = out->refs; w->loc.page_win = out->page_win; w->loc.live = out->live; w->loc.reg_slot = out->reg_slot; w->loc.reg_reads = out->reg_reads; w->loc.reg_writes = out->reg_writes; w->loc.reg_vals = out->reg_vals; w->loc.reg_n = out->reg_n; w->loc.reg_plat = out->reg_plat; w->loc.closure_banks = out->closure_banks; w->loc.closure_ret = out->closure_ret; w->loc.live_w = out->live_w; w->loc.flags = out->flags; w->loc.src_flags = out->src_flags; w->loc.hits = out->hits;
        w->loc.dest = out->dest; w->loc.jtent = out->jtent; w->loc.isa_mode = out->isa_mode;
        w->loc.prov = out->prov;
        w->loc.first_seen = out->first_seen; w->loc.first_actor = out->first_actor; w->loc.rom_size = rom_size;
        w->site_n = site_n;
        w->visits = calloc(site_n, sizeof *w->visits);
        w->capped = calloc(site_n, sizeof *w->capped);
        w->stamp = calloc(site_n, sizeof *w->stamp);
        w->wsnap = malloc(sh.sbytes ? sh.sbytes : 1); w->winmemo = calloc(0x30000, sizeof *w->winmemo);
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
        w->cobs = (CopyObs){ .m = wm, .r = &w->loc, .last_rom = -1, .fed = sh.fed, .age = 99, .run_lo = -1, .run_hi = -1, .no_decompress = cfg->no_decompress };
        w->cobs.fedsrc = sh.fedsrc; w->cobs.fedprod = sh.fedprod;
        w->cobs.ramread = sh.ramread;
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
                    v = wide ? ((uint32_t)wm0->fetch(wm0, a) << 24 | (uint32_t)wm0->fetch(wm0, a + 1) << 16 | (uint32_t)wm0->fetch(wm0, a + 2) << 8 | wm0->fetch(wm0, a + 3))
                             : ((uint32_t)wm0->fetch(wm0, a) << 8 | wm0->fetch(wm0, a + 1));
                    zero = v == 0; if (!wide && !zero) v |= hik << 16;
                    if (!zero && !(v & 1u) && v >= 0x200 && v < lim && wm0->rom_index(wm0, v) >= 0) {
                        unsigned pw = (unsigned)(wm0->fetch(wm0, v - 2) << 8 | wm0->fetch(wm0, v - 1));
                        valid = chain_plausible(wm0, m->isa, v) || pw == 0x4E75 || pw == 0x4E73 || pw == 0x4E77 || (pw & 0xFF00u) == 0x6000u || pw == 0x4EF9 || pw == 0x4EFA || pw == 0x4EF8 || (pw & 0xFFF8u) == 0x4ED0u;
                        if (!valid) {   // a terminator with an extension word right before the entry: jmp d16(pc) / jmp abs.w / bra.w (opcode 4 bytes before), jmp abs.l (6 bytes before)
                            unsigned w4 = v >= 4 ? (unsigned)(wm0->fetch(wm0, v - 4) << 8 | wm0->fetch(wm0, v - 3)) : 0, w6 = v >= 6 ? (unsigned)(wm0->fetch(wm0, v - 6) << 8 | wm0->fetch(wm0, v - 5)) : 0;
                            valid = w4 == 0x4EFA || w4 == 0x4EF8 || w4 == 0x6000 || w6 == 0x4EF9;
                        }
                        if (!valid && chain_short(wm0, m->isa, v)) valid = 2;   // inside a running table a stub (`lea table(pc),An ; jmp dispatcher`) is an entry too
                        if (!valid && run_start && ((wide && good >= 4) || (!wide && good >= 8) || (!wide && m->isa->big_endian && good >= 4 && chain_legal(wm0, m->isa, v)))) valid = 2;   // inside a running 32-bit table (>= 4 shape-proven entries) any even in-ROM pointer is an entry: handlers preceded by data headers (Ristar $41F4: $519AC)
                    }
                }
                if (!valid && !zero && run_start && v == prev_v && a + stp <= lim) valid = 2;   // a repeated entry (state tables repeat their idle routine) keeps the run going
                if (valid || (zero && run_start)) { prev_v = v; if (!run_start) run_start = a; if (valid == 1) good++; bad = 0; a += stp - 2; continue; }
                if (run_start && bad < 1 && a + stp <= lim && !zero && wide == 0) { bad++; continue; }   // one stray word tolerated in a 16-bit run
                if (run_start && good >= 12) {
                    for (uint32_t t = run_start; t < a; t += stp) {
                        uint32_t tv = stp == 4 ? ((uint32_t)wm0->fetch(wm0, t) << 24 | (uint32_t)wm0->fetch(wm0, t + 1) << 16 | (uint32_t)wm0->fetch(wm0, t + 2) << 8 | wm0->fetch(wm0, t + 3))
                                                : ((uint32_t)wm0->fetch(wm0, t) << 8 | wm0->fetch(wm0, t + 1));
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
                uint32_t v = (uint32_t)wm0->fetch(wm0, a) << 24 | (uint32_t)wm0->fetch(wm0, a + 1) << 16 | (uint32_t)wm0->fetch(wm0, a + 2) << 8 | wm0->fetch(wm0, a + 3);
                if (v >= 0x200 && v < lim && !(v & 1u) && wm0->rom_index(wm0, v) >= 0) {
                    unsigned pw = (unsigned)(wm0->fetch(wm0, v - 2) << 8 | wm0->fetch(wm0, v - 1));
                    okp[a / 2] = chain_plausible(wm0, m->isa, v) || pw == 0x4E75 || pw == 0x4E73 || pw == 0x4E77 || (pw & 0xFF00u) == 0x6000u || pw == 0x4EF9 || pw == 0x4EFA || pw == 0x4EF8 || (pw & 0xFFF8u) == 0x4ED0u;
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
                        uint32_t tv = (uint32_t)wm0->fetch(wm0, t) << 24 | (uint32_t)wm0->fetch(wm0, t + 1) << 16 | (uint32_t)wm0->fetch(wm0, t + 2) << 8 | wm0->fetch(wm0, t + 3);
                        closure_walk_untrusted(&w0->loc, wm0, m->isa, tv, w0->regwalk); w0->loc.closure_ptr_stores++;
                    }
                }
            free(okp);
        }
    }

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
        size_t n = rom_size < cfg->rom_image_size ? rom_size : cfg->rom_image_size, max = n / 4 + 1;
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
            FILE *sf = fopen(cfg->from_state, "rb"); uint8_t *sb = malloc(sh.sbytes ? sh.sbytes : 1); int sok = 0;
            unsigned char magic[4] = { 0 };
            if (m->shot_load && sf && fread(magic, 1, 4, sf) == 4 && !memcmp(magic, "\x89PNG", 4)) sok = m->shot_load(m, cfg->from_state);
            else if (sf && sb && !fseek(sf, 0, SEEK_SET) && fread(sb, 1, sh.sbytes, sf) == sh.sbytes && fgetc(sf) == EOF) { m->load(m, sb); sok = 1; }
            if (sf) fclose(sf); free(sb);
            if (!sok) { fprintf(stderr, "deepeel: --from-state %s: not a %u-byte state%s of this machine\n", cfg->from_state, (unsigned)sh.sbytes, m->shot_load ? " nor a shot" : ""); out->halted = 3; }
            else if (cfg->resave) {   // a conversion only: no exploration, and the state directory is left as it was
                core_snapshot(m, cfg->resave);
                exit(0);
            } else fprintf(stderr, "deepeel: exploring from state %s\n", cfg->from_state);
        }
        uint8_t *start = malloc(sh.sbytes);
        m->save(m, start);
        uint32_t start_pc = m->pc(m);
        sh.q = NULL;
    if (cfg->state_dir && cfg->resume) {   // the coverage proved by previous runs is OR-ed back: a resumed report never knows less
        char cp[600]; snprintf(cp, sizeof cp, "%s/coverage.bin", cfg->state_dir);
        FILE *cf = fopen(cp, "rb");
        if (cf) {
            uint32_t hd[2];
            if (fread(hd, 4, 2, cf) == 2 && hd[0] == 0x31564F43u && hd[1] == rom_size) {
                uint8_t *buf = malloc(rom_size ? rom_size : 1);
                if (buf && fread(buf, 1, rom_size, cf) == rom_size) {
                    size_t n = 0;
                    for (size_t i = 0; i < rom_size; i++) { if (buf[i] & ~out->flags[i]) n++; out->flags[i] |= buf[i]; }
                    fprintf(stderr, "deepeel: resumed coverage map (%zu bytes added)\n", n);
                    // Older coverage files end after the byte map.  A tagged,
                    // complete extension preserves method attribution on resume.
                    uint32_t ext[2];
                    size_t ext_bytes = fread(ext, 1, sizeof ext, cf);
                    if (ext_bytes == sizeof ext && ext[0] == 0x31524353u && ext[1] == rom_size) {
                        uint32_t *src = malloc((rom_size ? rom_size : 1) * sizeof *src);
                        if (src && fread(src, sizeof *src, rom_size, cf) == rom_size) {
                            for (size_t i = 0; i < rom_size; i++) out->src_flags[i] |= src[i];
                            fprintf(stderr, "deepeel: resumed coverage sources\n");
                        } else fprintf(stderr, "deepeel: incomplete coverage sources; attribution not restored\n");
                        free(src);
                    } else if (ext_bytes || ferror(cf)) fprintf(stderr, "deepeel: invalid coverage source extension; attribution not restored\n");
                    // P13/A9: the first-cover actors, an appended section (absent in older files)
                    uint32_t act[2] = {0, 0};
                    if (fread(act, 1, sizeof act, cf) == sizeof act && act[0] == 0x31524F41u && act[1] == rom_size
                        && fread(out->first_actor, 1, rom_size, cf) == rom_size)
                        fprintf(stderr, "deepeel: resumed first-cover actors\n");
                    // the classification products, appended the same way: the
                    // execution hits (the heat), the inferred classes, the
                    // probable-code walks, the typed data destinations
                    int aligned = act[0] == 0x31524F41u;   // the tail follows the actor section
                    sv_hits = cov_tail_section(cf, 0x31544948u, rom_size, sizeof *out->hits, &aligned);
                    sv_inf = cov_tail_section(cf, 0x31464E49u, rom_size, 1, &aligned);
                    sv_prov = cov_tail_section(cf, 0x31565250u, rom_size, 1, &aligned);
                    sv_dest = cov_tail_section(cf, 0x31545344u, rom_size, 1, &aligned);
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
    if (cfg->state_dir && cfg->resume && out->jtent) {   // "JPT1" wherever it sits: a supervisor's seed file holds no other section
        char cp[600]; snprintf(cp, sizeof cp, "%s/coverage.bin", cfg->state_dir);
        FILE *cf = fopen(cp, "rb"); uint32_t hd[2];
        uint8_t *buf = malloc(rom_size ? rom_size : 1);
        if (cf && buf && fread(hd, 4, 2, cf) == 2 && hd[0] == 0x31564F43u && hd[1] == rom_size && !fseek(cf, (long)rom_size, SEEK_CUR))
            while (fread(hd, 4, 2, cf) == 2 && hd[1] == rom_size) {
                if (hd[0] == 0x3154504Au || (hd[0] == 0x31444F4Du && out->isa_mode)) {
                    if (fread(buf, 1, rom_size, cf) != rom_size) break;
                    uint8_t *to = hd[0] == 0x3154504Au ? out->jtent : out->isa_mode;
                    for (size_t i = 0; i < rom_size; i++) if (!to[i]) to[i] = buf[i];
                    continue;
                }
                if (fseek(cf, (long)((hd[0] == 0x31524353u || hd[0] == 0x31544948u ? 4u : 1u) * rom_size), SEEK_CUR)) break;
            }
        free(buf); if (cf) fclose(cf);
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
                if (hl[0] == '#' || hl[0] == '\n') continue;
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
            uint8_t *cp = malloc(sh.sbytes);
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
            queue_push(&sh, m, (Pending){ cp, cfg->seeds[i], 1, 0, 0, 1, 0, prep ? DP_SRC_SEEDRAM : 0 });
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
                    uint8_t *cp = malloc(sh.sbytes);
                    if (!cp) break;
                    memcpy(cp, start, sh.sbytes);
                    int prep = 0;
                    if (m->bank_view) {
                        if (m->bank_view(m, tbks[i])) prep = 1;
                        else out->seed_banks_absent++;
                    } else if (tbks[i] != 0 && tbks[i] != 0xFFFF) out->seed_banks_absent++;
                    if (prep) { m->save(m, cp); m->load(m, start); }
                    queue_push(&sh, m, (Pending){ cp, tpcs[i], 1, 0, 0, 1, 0, prep ? DP_SRC_SEEDRAM : 0 });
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
        if (m->plat && !cfg->no_vectors) {
            for (int i = 0; i < m->plat->entry_count; i++) {
                const DpEntry *e = &m->plat->entries[i];
                if (e->kind == DP_SEED_RESET) continue;   // the reset flow is the natural path
                uint32_t vpc = e->addr;
                if (e->cell) vpc = (uint32_t)(m->fetch(m, e->addr) | (m->fetch(m, (uint32_t)e->addr + 1) << 8));
                int pad = 1;
                for (unsigned k = 0; k < 8 && pad; k++) { uint8_t b = m->fetch(m, vpc + k); pad = b == 0x00 || b == 0xFF; }
                if (pad) continue;   // the legacy rule: a padding vector holds no handler
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, vpc, 1, 0, 0, 1, 1 };
                out->vector_seeds++;
            }
        }
        // the natural path goes last: it is the first one taken
        if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
        sh.q[sh.qn++] = (Pending){ start, start_pc, 0, 0, 0 };
        if (m->vector_seeds && !cfg->no_vectors && !getenv("DP_NO_VSEED")) {   // wide-address vector tables (68000): every handler is a forced start, queued after the natural path so they run first (cheap, and starved otherwise)
            uint32_t vp[64]; unsigned nv = m->vector_seeds(m, vp, 64);
            for (unsigned i = 0; i < nv; i++) {
                if (vp[i] == start_pc) continue;   // the entry point is the natural path itself
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, vp[i], 1, 0, 0, 1, 1 };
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
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                m->save(m, cp);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, start_pc, 0, 0, 0 };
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
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, start_pc, 0, 0, masks[i] + 1 };
                out->sessions++;
            }
        }
        // generic long sessions from power-on (need a frame counter): attract (no input) and play (pad epochs)
        if (m->frame) {
            unsigned na = cfg->attract_frames && !cfg->no_start_attract ? 1 : 0, np = (m->set_input && cfg->play_frames) ? (cfg->play_sessions ? cfg->play_sessions : 1) : 0;
            if (np > 8) np = 8;
            for (unsigned i = 0; i < na + np; i++) {
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, start_pc, 0, 0, i < na ? SESSION_ATTRACT : SESSION_PLAY + (i - na), 0, 0, DP_SRC_SESSION };
            }
        }
        if (m->frame && m->set_input) {   // --random N: seeded random-pad runs from the start state (each ends on stagnation or its frame cap)
            for (unsigned i = 0; i < cfg->random_runs; i++) {
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, start_pc, 0, 0, SESSION_PLAY + 32u + ((cfg->random_first + i) & 0x3Fu), 0, 0, DP_SRC_SESSION };
            }
        }
        // technique 9 (TAS form): the movie from power-on, unshifted and shifted by 1..3 frames
        if (m->frame && m->set_input && (cfg->tas_masks || cfg->tas_masks32) && cfg->tas_frames && !cfg->random_movie) {
            static const int order[6] = {-3, -2, -1, 1, 2, 3};
            for (int i = 6; i < 7; i++) {
                int sh_ = i < 6 ? order[i] : 0;
                uint8_t *cp = malloc(sh.sbytes);
                if (!cp) break;
                memcpy(cp, start, sh.sbytes);
                if (sh.qn == sh.qcap) { sh.qcap = sh.qcap ? sh.qcap * 2 : 64; sh.q = realloc(sh.q, sh.qcap * sizeof *sh.q); }
                sh.q[sh.qn++] = (Pending){ cp, start_pc, 0, 0, TAS_INPUT + 3 + sh_ };
            }
        }
        if (m->frame && m->set_input && (cfg->tas_masks || cfg->tas_masks32) && cfg->tas_frames && !cfg->no_tas_jitter) {
            sh.tas_start = malloc(sh.sbytes);
            if (sh.tas_start) { memcpy(sh.tas_start, sh.q[sh.qn - 1].state, sh.sbytes); sh.tas_pc = start_pc; sh.tas_shifts_left = 1; }
        }
        if (cfg->observe) {   // --observe: only the sessions (movie, attract, random) run
            size_t k = 0;
            for (size_t i = 0; i < sh.qn; i++) if (sh.q[i].input >= SESSION_ATTRACT) sh.q[k++] = sh.q[i]; else free(sh.q[i].state);
            sh.qn = k;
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
    for (unsigned i = 0; i < started; i++) {
        DpCoreResult *l = &ws[i].loc;
        out->paths += l->paths; out->forks += l->forks;
        out->cooperative_yields += l->cooperative_yields;
        out->sat_total += l->sat_total; out->sat_path += l->sat_path; out->sat_loop += l->sat_loop;
        out->dispatch_forks += l->dispatch_forks; out->attract_paths += l->attract_paths; out->play_paths += l->play_paths; out->play_epochs += l->play_epochs; out->session_frames += l->session_frames; out->session_steps += l->session_steps; out->session_stalls += l->session_stalls;
        out->sat_site += l->sat_site;
        out->pruned_covered += l->pruned_covered; out->copy_bytes += l->copy_bytes;
        out->copy_forced += l->copy_forced; out->forced_ram_cuts += l->forced_ram_cuts;
        out->nonsense_pc += l->nonsense_pc; out->nonsense_sp += l->nonsense_sp; out->pad_cuts += l->pad_cuts; out->pad_unmarked += l->pad_unmarked;
        out->taint_cut_indirect += l->taint_cut_indirect; out->taint_cut_ret += l->taint_cut_ret;
        out->novelty_picks += l->novelty_picks; out->closure_stopped_data += l->closure_stopped_data; out->closure_ptr_stores += l->closure_ptr_stores; out->static_roots += l->static_roots; out->closure_entry_refused += l->closure_entry_refused; out->closure_stack_invalidations += l->closure_stack_invalidations; out->closure_unresolved += l->closure_unresolved; out->closure_stack_dropped += l->closure_stack_dropped; out->site_scored_picks += l->site_scored_picks; out->learned_sigs += l->learned_sigs; out->solved_forks += l->solved_forks; out->promoted_forced += l->promoted_forced; out->solve_tries += l->solve_tries; out->rng_forks += l->rng_forks; out->index_replays += l->index_replays; out->compressed_bytes += l->compressed_bytes; out->decompress_runs += l->decompress_runs; out->cells += l->cells; out->closure_roots += l->closure_roots; out->closure_bank_sims += l->closure_bank_sims; out->closure_bytes += l->closure_bytes; out->closure_capped += l->closure_capped; out->closure_stack_dropped += l->closure_stack_dropped; out->pending_dropped += l->pending_dropped; out->deferred += l->deferred; out->state_repeats += l->state_repeats; out->probe_ctx_sat += l->probe_ctx_sat; out->probe_rearms += l->probe_rearms; out->bank_forks += l->bank_forks; out->tas_ckpts += l->tas_ckpts; out->sess_ckpts += l->sess_ckpts; out->ckpt_bursts += l->ckpt_bursts; out->epoch_forks += l->epoch_forks; out->live_seeds += l->live_seeds; out->imm_refs += l->imm_refs; out->held_stops += l->held_stops; out->bank_fork_sat += l->bank_fork_sat; out->closure_jp_tables += l->closure_jp_tables; out->closure_jp_entries += l->closure_jp_entries; out->prov_data_bytes += l->prov_data_bytes; out->event_probes += l->event_probes; out->event_probe_sites += l->event_probe_sites; out->event_probe_arms += l->event_probe_arms; out->irq_forks += l->irq_forks; out->jitter_forks += l->jitter_forks; out->cell_pruned += l->cell_pruned; out->closure_rets += l->closure_rets; out->proj_pruned += l->proj_pruned; out->novelty_new_bytes += l->novelty_new_bytes; out->plain_new_bytes += l->plain_new_bytes; out->hook_vetoed += l->hook_vetoed; out->tas_paths += l->tas_paths;
        out->exec_outside += l->exec_outside; out->exec_wram_rom += l->exec_wram_rom; dp_ramarch_merge(&out->ra, &l->ra);
        out->closure_reg_roots += l->closure_reg_roots; out->closure_reg_seed_sat += l->closure_reg_seed_sat; out->closure_reg_set_sat += l->closure_reg_set_sat;
        out->closure_reg_indirect += l->closure_reg_indirect; out->closure_reg_indirect_sat += l->closure_reg_indirect_sat; out->closure_reg_miss += l->closure_reg_miss;
        out->closure_reg_stackrets += l->closure_reg_stackrets;
        free(l->jp_seen); l->jp_seen = NULL; free(ws[i].visits); free(ws[i].wsnap); free(ws[i].winmemo); free(ws[i].capped); free(ws[i].stamp); free(ws[i].pcache); free(ws[i].ckm_ri); free(ws[i].ckm_ep); free(ws[i].ckm_ck); free(ws[i].ckspent);
        if (ws[i].regwalk) { free(ws[i].regwalk->set); free(ws[i].regwalk->site_seeds); free(ws[i].regwalk->ind_vals); free(ws[i].regwalk->provd); free(ws[i].regwalk); }
        if (i && ws[i].m && ws[i].m->close) ws[i].m->close(ws[i].m);
    }
    out->steps = sh.steps;   // session steps are reported separately
    out->spool_left = sh.spool_n; out->spooled = sh.spool_total;
    // Do not publish any new state after detecting an unreadable spool: even
    // later reads could return holes after a subsequent append extended it.
    if (sh.spool_read_failed || sh.checkpoint_failed) ok = 0;
    if (ok && cfg->state_dir && sh.celln) {   // archived (target, RAM) cells for --resume
        char kp[600]; snprintf(kp, sizeof kp, "%s/cells.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *kf = fopen(kp, "wb");
        if (kf) { for (size_t i = 0; i < sh.cellcap; i++) if (sh.cellset[i]) fwrite(&sh.cellset[i], sizeof sh.cellset[i], 1, kf); fclose(kf); }
    }
    if (ok && cfg->state_dir) {   // discovery log for --resume
        char dp[600]; snprintf(dp, sizeof dp, "%s/disc.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *df = fopen(dp, "wb");
        if (df) { uint32_t hd[2] = { 0x31435344u, (uint32_t)rom_size }; fwrite(hd, 4, 2, df); fwrite(out->first_seen, sizeof *out->first_seen, rom_size, df); fclose(df); }
    }
    if (ok && cfg->state_dir) {   // coverage map for --resume
        char cp[600]; snprintf(cp, sizeof cp, "%s/coverage.bin", cfg->state_dir);
        mkdir(cfg->state_dir, 0777);
        FILE *cf = fopen(cp, "wb");
        if (cf) {
            uint32_t hd[2] = { 0x31564F43u, (uint32_t)rom_size };
            uint32_t ext[2] = { 0x31524353u, (uint32_t)rom_size };
            fwrite(hd, 4, 2, cf); fwrite(out->flags, 1, rom_size, cf);
            fwrite(ext, sizeof *ext, 2, cf); fwrite(out->src_flags, sizeof *out->src_flags, rom_size, cf);
            uint32_t act[2] = { 0x31524F41u, (uint32_t)rom_size };   // P13/A9: "AOR1", the first-cover actor per byte
            fwrite(act, sizeof *act, 2, cf); fwrite(out->first_actor, 1, rom_size, cf);   // appended: an older resume still reads the first three sections
            // the classification products of THIS run, appended the same way:
            // the execution hits (the heat), the inferred classes, the
            // probable-code walks, the typed data destinations — a later
            // resume re-exports the same map without re-exploring
            if (!out->inferred) out->inferred = calloc(rom_size ? rom_size : 1, 1);
            uint32_t hs[2] = { 0x31544948u, (uint32_t)rom_size };   // "HIT1"
            fwrite(hs, sizeof *hs, 2, cf); fwrite(out->hits, sizeof *out->hits, rom_size, cf);
            uint32_t isec[2] = { 0x31464E49u, (uint32_t)rom_size };   // "INF1"
            fwrite(isec, sizeof *isec, 2, cf); fwrite(out->inferred, 1, rom_size, cf);
            uint32_t psec[2] = { 0x31565250u, (uint32_t)rom_size };   // "PRV1"
            fwrite(psec, sizeof *psec, 2, cf); fwrite(out->prov, 1, rom_size, cf);
            uint32_t dsec[2] = { 0x31545344u, (uint32_t)rom_size };   // "DST1"
            fwrite(dsec, sizeof *dsec, 2, cf); fwrite(out->dest, 1, rom_size, cf);
            uint32_t jsec[2] = { 0x3154504Au, (uint32_t)rom_size };   // "JPT1"
            if (out->jtent) { fwrite(jsec, sizeof *jsec, 2, cf); fwrite(out->jtent, 1, rom_size, cf); }
            uint32_t msec[2] = { 0x31444F4Du, (uint32_t)rom_size };   // "MOD1": the instruction set of each instruction head
            if (out->isa_mode) { fwrite(msec, sizeof *msec, 2, cf); fwrite(out->isa_mode, 1, rom_size, cf); }
            fclose(cf);
        }
    }
    out->exact_states = sh.exactn;
    if (ok && cfg->state_dir && sh.exactn) {   // B5: exact.bin, the states reached, reloaded by --resume
        char ep[600]; snprintf(ep, sizeof ep, "%s/exact.bin", cfg->state_dir);
        FILE *ef = fopen(ep, "wb");
        if (ef) {
            uint64_t hd[2] = { 0x3143455845504445ull, sh.exactn };
            fwrite(hd, sizeof *hd, 2, ef);
            for (size_t i = 0; i < sh.exactcap; i++) if (sh.exactset[i]) fwrite(&sh.exactset[i], sizeof *sh.exactset, 1, ef);
            fclose(ef);
        }
    }
    out->pending_dropped += sh.spool_dropped;
    if (ok && cfg->state_dir && !cfg->no_frontier) {   // the pending frontier (RAM queue, then the disk spool) for --resume
        char fp[600]; snprintf(fp, sizeof fp, "%s/frontier.bin", cfg->state_dir);
        if (!frontier_save(&sh, fp, out))   // the map and the coverage are complete without it: only an exact resume of the pending states is lost
            fprintf(stderr, "deepeel: the pending frontier was not saved (disk space?); outputs are kept, a resume restarts from the coverage alone\n");
    }
    if (sh.spool_fd >= 0) close(sh.spool_fd);
    if (sh.def_fd1) close(sh.def_fd1 - 1);
    free(sh.spool_ref); free(sh.def_ref);
    for (size_t i = 0; i < sh.qn; i++) free(sh.q[i].state);
    for (size_t i = 0; i < sh.defn; i++) free(sh.def[i].state);
    free(sh.def);
    free(sh.probectx); free(sh.exactset); free(sh.probeset); free(sh.cellset); free(sh.q); free(sh.sites.s); free(sh.fed); free(sh.fedsrc); free(sh.fedprod); free(sh.ramread); free(sh.site_picks); free(sh.site_gain); free(ws);
    return ok;
}

static volatile sig_atomic_t core_cli_interrupted;
static void core_cli_sigint(int sig) { (void)sig; core_cli_interrupted = 1; }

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
    core_cli_interrupted = 0;
    if (sigaction(SIGINT, &act, &old) != 0) { perror("deepeel: cannot install SIGINT handler"); return 0; }
    local.stop_requested = &core_cli_interrupted;
    if (local.campaign && !local.max_secs && !local.max_total) local.max_secs = 120;   // the phase-1 bound defaults to two minutes, halt 1
    int ok = dp_core_explore(m, rom_size, &local, out);
    if (ok && local.campaign && out->saved && !core_cli_interrupted) {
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

void dp_core_report(FILE *out, const char *label, const DpCoreResult *r) {
    size_t nat = 0, forced = 0, copied = 0;
    for (size_t i = 0; i < r->rom_size; i++) {
        if (r->flags[i] & DP_CORE_NATURAL) nat++;
        if (r->flags[i] & DP_CORE_FORCED) forced++;
        if (r->flags[i] & DP_CORE_COPIED) copied++;
    }
    #define U(x) ((unsigned long long)(x))
    fprintf(out, "deepeel %s (generic kernel)\n", label);
    fprintf(out, "steps %llu paths %llu forks %llu pruned-covered %llu\n", U(r->steps), U(r->paths), U(r->forks), U(r->pruned_covered));
    if (r->halted) fprintf(out, "halted: %s\n", r->halted == 1 ? "--max-time reached" : r->halted == 2 ? "--stall-time: no new ROM byte" : r->halted == 4 ? "interrupted" : "spool error");
    if (r->dispatch_forks) fprintf(out, "dispatch forks: %llu (targets of executed code tables not yet run)\n", U(r->dispatch_forks));
    if (r->attract_paths || r->play_paths) fprintf(out, "sessions: %llu attract, %llu play (%llu pad epochs), %llu frames played, %llu steps, %llu stopped by stagnation\n", U(r->attract_paths), U(r->play_paths), U(r->play_epochs), U(r->session_frames), U(r->session_steps), U(r->session_stalls));
    if (r->resumed || r->saved) fprintf(out, "frontier: %llu states resumed, %llu saved\n", U(r->resumed), U(r->saved));
    fprintf(out, "spool: %llu states spilled to disk, %llu left unexplored\n", U(r->spooled), U(r->spool_left));
    if (r->cooperative_yields) fprintf(out, "cooperative yields: %llu\n", U(r->cooperative_yields));
    fprintf(out, "saturation: total %llu path %llu loop %llu site %llu\n", U(r->sat_total), U(r->sat_path), U(r->sat_loop), U(r->sat_site));
    fprintf(out, "losses: closure_stack_dropped %llu pending_dropped %llu deferred %llu\nexact state: repeats cut %llu, states %llu\n", U(r->closure_stack_dropped), U(r->pending_dropped), U(r->deferred), U(r->state_repeats), U(r->exact_states));
    fprintf(out, "static walks stopped or retracted on data %llu (A13)\n", U(r->closure_stopped_data));
    fprintf(out, "static edges to targets outside the mapped ROM view %llu (C3)\n", U(r->closure_unresolved));
    fprintf(out, "index replays %llu\n", U(r->index_replays));
    fprintf(out, "rng-byte forks %llu\n", U(r->rng_forks));
    fprintf(out, "learned signatures %llu\n", U(r->learned_sigs));
    fprintf(out, "solved forks %llu (tries %llu, promoted from forced %llu)\n", U(r->solved_forks), U(r->solve_tries), U(r->promoted_forced));
    fprintf(out, "tas replay paths %llu\n", U(r->tas_paths));
    fprintf(out, "site-scored picks %llu\n", U(r->site_scored_picks));
    fprintf(out, "novelty picks %llu (new ROM bytes: novelty %llu, plain %llu)\n", U(r->novelty_picks), U(r->novelty_new_bytes), U(r->plain_new_bytes));
    fprintf(out, "workers %llu (short %llu)%s\n", U(r->workers), U(r->workers_short), r->workers_max ? "" : "");
    fprintf(out, "cells %llu, cell-pruned forks %llu, projection-pruned forks %llu\n", U(r->cells), U(r->cell_pruned), U(r->proj_pruned));
    fprintf(out, "deepeel: %llu (target, RAM) cells archived into the checkpoint pool\n", U(r->cells));
    fprintf(out, "decompress runs %llu, compressed ROM bytes %llu\n", U(r->decompress_runs), U(r->compressed_bytes));
    fprintf(out, "seeded RAM states %llu\n", U(r->seeded_ram));
    fprintf(out, "held-pad sessions %llu\n", U(r->sessions));
    fprintf(out, "IRQ forks %llu (timing jitter %llu)\n", U(r->irq_forks), U(r->jitter_forks));
    fprintf(out, "movie checkpoints continued as free paths: %llu (vector seeds from live states: %llu); session checkpoints continued as free paths: %llu, pad bursts from them: %llu\nforks past the per-site cap thanks to a checkpoint epoch %llu (B3)\n", U(r->tas_ckpts), U(r->live_seeds), U(r->sess_ckpts), U(r->ckpt_bursts), U(r->epoch_forks));
    fprintf(out, "held-pad session paths stopped by their own budget: %llu\n", U(r->held_stops));
    fprintf(out, "closure bank writes simulated during walks: %llu\n", U(r->closure_bank_sims));
    fprintf(out, "bank forks: %llu (site cap hit %llu); probe re-arms: %llu (context cap hit %llu)\n", U(r->bank_forks), U(r->bank_fork_sat), U(r->probe_rearms), U(r->probe_ctx_sat));
    fprintf(out, "event probes %llu at %llu sites: %llu forced variants\n", U(r->event_probe_arms), U(r->event_probe_sites), U(r->event_probes));
    fprintf(out, "seeded entry points %llu\n", U(r->seeded));
    if (r->reg_plat && r->reg_n) {   // typed register accesses (natural paths), by registry entry, then by category
        unsigned touched = 0;
        for (int i = 0; i < r->reg_n; i++) touched += r->reg_reads[i] || r->reg_writes[i];
        fprintf(out, "register accesses: %u of %d registry entries touched by natural paths\n", touched, r->reg_n);
        for (int i = 0; i < r->reg_n; i++) {
            if (!r->reg_reads[i] && !r->reg_writes[i]) continue;
            unsigned vals = 0;
            for (int k = 0; k < 8; k++) vals += (unsigned)__builtin_popcount(r->reg_vals[i * 8 + k]);
            const DpIoReg *g = &r->reg_plat->io_regs[i];
            fprintf(out, "  reg $%04X-$%04X %s [%s] reads %llu writes %llu distinct-values %u\n", g->lo, g->hi, g->name, g->category, U(r->reg_reads[i]), U(r->reg_writes[i]), vals);
        }
    }
    if (r->vector_seeds) fprintf(out, "vector seeds (RST/IRQ registry entries) %llu\n", U(r->vector_seeds));
    fprintf(out, "pointer seeds refused by cap %llu\n", U(r->seed_refused_cap));
    if (r->seed_regs_absent) fprintf(out, "register seeds unsupported by the machine: %llu (not seeded)\n", U(r->seed_regs_absent));
    if (r->seed_banks_absent) fprintf(out, "bank seeds the machine cannot show: %llu (not seeded)\n", U(r->seed_banks_absent));
    fprintf(out, "forced RAM cuts %llu\n", U(r->forced_ram_cuts));
    if (r->nonsense_pc || r->nonsense_sp || r->pad_cuts)
        fprintf(out, "nonsense cuts: echo/I-O pc %llu, stack outside RAM %llu, padding slides %llu\n",
                U(r->nonsense_pc), U(r->nonsense_sp), U(r->pad_cuts));
    if (r->pad_unmarked) fprintf(out, "padding ramps executed but not marked as code: %llu instructions (rst $38 / nop runs)\n", U(r->pad_unmarked));
    fprintf(out, "forced taint cuts: indirect %llu, ret %llu\n", U(r->taint_cut_indirect), U(r->taint_cut_ret));
    if (r->exec_wram_rom) fprintf(out, "RAM-executed instructions traced to ROM copy sources: %llu\n", U(r->exec_wram_rom));
    if (r->ra.n) fprintf(out, "runtime code archive: %u distinct instructions executed from RAM/VRAM/HRAM, %u attached to a ROM copy source, %u generated (no ROM source; %u with an approximate ROM producer), %u rewrote an earlier instruction at the same address (self-modifying)\n", r->ra.n, r->ra.attached, r->ra.n - r->ra.attached, r->ra.derived, r->ra.poly);
    fprintf(out, "exec_outside %llu, rom->ram copy bytes %llu (%zu distinct ROM sources), forced %llu\n", U(r->exec_outside), U(r->copy_bytes), copied, U(r->copy_forced));
    DpCoreSection secs[64];
    size_t ns = dp_core_sections(r, secs, 64);
    fprintf(out, "sections %zu\n", ns);
    for (size_t i = 0; i < ns && i < 64; i++)
        fprintf(out, "  section %zu rom-index %zu-%zu natural %zu forced %zu verdict %s live-ram-pages %zu\n", i + 1, secs[i].lo, secs[i].hi, secs[i].natural, secs[i].forced, secs[i].required ? "required" : "speculative", secs[i].live_pages);
    size_t stat_only = 0, prov_only = 0;
    for (size_t i = 0; i < r->rom_size; i++) {
        if ((r->flags[i] & (DP_CORE_STATIC | DP_CORE_NATURAL | DP_CORE_FORCED)) == DP_CORE_STATIC) stat_only++;
        if (r->prov && r->prov[i] && !(r->flags[i] & (DP_CORE_STATIC | DP_CORE_NATURAL | DP_CORE_FORCED))) prov_only++;
    }
    fprintf(out, "speculative gaps: %llu runs, %llu bytes (never counted as known); %llu runs reinforced by an immediate reference (%llu references seen)\n", U(r->spec_runs), U(r->spec_bytes), U(r->spec_ref_runs), U(r->imm_refs));
    fprintf(out, "static closure: roots %llu, bytes %llu, static-only %zu, provisional %zu (untrusted walks, code once confirmed), capped walks %llu, returns followed %llu, RAM-parked code pointers %llu\n", U(r->closure_roots), U(r->closure_bytes), stat_only, prov_only, U(r->closure_capped), U(r->closure_rets), U(r->closure_ptr_stores));
    if (r->static_roots) fprintf(out, "static roots: %llu candidate routine heads from the image analysis (prologues, code pointers)\n", U(r->static_roots));
    if (r->proof_roots) fprintf(out, "static proof from executed transfers: roots %llu, bytes %llu (%llu seen only on forced paths before), of which computed-jump tables %llu\n", U(r->proof_roots), U(r->proof_bytes), U(r->proof_forced), U(r->proof_jt_bytes));
    if (r->closure_entry_refused) fprintf(out, "untrusted walk entries refused (data plausibility, point 3): %llu\n", U(r->closure_entry_refused));
    if (r->closure_stack_invalidations) fprintf(out, "ghost returns discarded on memory-control OUT (port_effect): %llu\n", U(r->closure_stack_invalidations));
    if (r->closure_regs) fprintf(out, "closure registers (C3): seed walks %llu, indirect resolved %llu, indirect unresolved %llu, stack returns %llu, indirect site cap %llu, seeds refused (site cap %llu, set full %llu)\n",
        U(r->closure_reg_roots), U(r->closure_reg_indirect), U(r->closure_reg_miss), U(r->closure_reg_stackrets), U(r->closure_reg_indirect_sat), U(r->closure_reg_seed_sat), U(r->closure_reg_set_sat));
    if (r->inferred) fprintf(out, "static inference: padding %llu, gap code %llu, gap pad %llu, gap data %llu, copy tables %llu (%llu sibling bytes, %llu refused as code), jump tables %llu (%llu bytes)\n", U(r->padding_bytes), U(r->inferred_code), U(r->inferred_pad), U(r->inferred_data), U(r->sib_tables), U(r->sib_bytes), U(r->sib_refused), U(r->jt_tables), U(r->jt_bytes));
    if (r->closure_jp_entries) fprintf(out, "provenance: %llu jp-hl targets, %llu data bytes static\n", U(r->closure_jp_entries), U(r->prov_data_bytes));
    if (r->closure_jp_tables) fprintf(out, "S4 operand tables of executed JP HL: %llu tables, %llu entries\n", U(r->closure_jp_tables), U(r->closure_jp_entries));
    fprintf(out, "rom bytes: natural %zu, forced %zu (speculative), static-only %zu\n", nat, forced, stat_only);
    #undef U
}

// --cov FILE: coverage in the old engine's line format (bank offset flags hits; flags 1 = natural, 5 = forced)
// The ROM index is the compact bank * $4000 + (addr & $3FFF) on every platform (dp_rom_index), so
// bank = index >> 14 and the offset is the in-bank address — except GB, whose banks 1+ map at
// $4000 and whose old format wrote the mapped address.  The one platform exception lives here,
// named, instead of an inline ternary (P10).
// P10: the cov offset of image byte `index` (16 KiB chunks), from the machine geometry:
// a linear space walks the image at its own addresses (MD, and the MPR-journaled PCE),
// a windowed machine maps bank 0 at code_base and every switchable bank at bank_window
// (GB/Sega/PCE $4000, NES $8000); the bank column already identifies the bank, so a
// wrapped window keeps the byte unambiguous.  0: unknown — image-relative everywhere.
static unsigned cov_bank_offset(const DpMachine *m, size_t index) {
    unsigned bank = (unsigned)(index >> 14), off = (unsigned)(index & 0x3fffu);
    if (m->linear) return off + (bank << 14);
    if (!bank || !m->bank_window) return off;
    return m->bank_window + off;
}

// Replay another revision's coverage as speculative seeds: every executed or
// speculative line of the other campaign whose four-byte instruction window is
// byte-identical between the two images becomes a forced-path seed at the same
// compact index.  Nothing is marked known here — the new ROM proves its own
// bytes by running them; a differing window is never transferred.
size_t dp_core_transfer_seeds(const uint8_t *rom, size_t rom_size,
                              const char *other_rom_path, const char *cov_path,
                              uint32_t **pcs, uint16_t **banks,
                              uint64_t *lines_out, uint64_t *matched_out) {
    *pcs = NULL; *banks = NULL;
    if (lines_out) *lines_out = 0;
    if (matched_out) *matched_out = 0;
    FILE *rf = fopen(other_rom_path, "rb");
    if (!rf) { fprintf(stderr, "deepeel: --cov-transfer: cannot read %s\n", other_rom_path); return 0; }
    if (fseek(rf, 0, SEEK_END) != 0) { fclose(rf); return 0; }
    long rs = ftell(rf);
    if (rs <= 0) { fclose(rf); return 0; }
    if (fseek(rf, 0, SEEK_SET) != 0) { fclose(rf); return 0; }
    size_t on = (size_t)rs, cn = on < rom_size ? on : rom_size;
    if (on != rom_size)
        fprintf(stderr, "deepeel: --cov-transfer: %s is %ld bytes against this ROM's %zu — comparing the common prefix only\n",
                other_rom_path, rs, rom_size);
    uint8_t *other = malloc(cn ? cn : 1);
    if (!other || fread(other, 1, cn, rf) != cn) {
        fclose(rf); free(other);
        fprintf(stderr, "deepeel: --cov-transfer: short read of %s\n", other_rom_path);
        return 0;
    }
    fclose(rf);
    FILE *cf = fopen(cov_path, "r");
    if (!cf) {
        free(other);
        fprintf(stderr, "deepeel: --cov-transfer: cannot read %s\n", cov_path);
        return 0;
    }
    uint8_t *seen = calloc(cn, 1);
    uint32_t *tp = NULL; uint16_t *tb = NULL;
    size_t tn = 0, cap = 0;
    uint64_t lines = 0;
    char line[128];
    while (fgets(line, sizeof line, cf)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        unsigned bank = 0, off = 0, flags = 0;
        if (sscanf(line, "%x %x %x", &bank, &off, &flags) < 3) continue;
        if (!(flags & 5)) continue;                                  // executed or speculative code only
        if ((off >= 0x4000u) != (bank != 0)) continue;               // the v1 geometry: bank 0 is 0000-3FFF, others 4000-7FFF
        size_t idx = ((size_t)bank << 14) | (off & 0x3fffu);
        if (idx >= cn) continue;
        lines++;
        if (seen[idx]) continue;
        size_t w = cn - idx < 4 ? cn - idx : 4;
        if (memcmp(rom + idx, other + idx, w) != 0) continue;        // exactly similar, byte for byte
        seen[idx] = 1;
        if (tn == cap) {
            cap = cap ? cap * 2 : 1024;
            uint32_t *np = realloc(tp, cap * sizeof *np);
            uint16_t *nb = realloc(tb, cap * sizeof *nb);
            if (!np || !nb) {
                free(np); free(nb); free(tp); free(tb); free(seen); free(other); fclose(cf);
                fprintf(stderr, "deepeel: --cov-transfer: out of memory\n");
                return 0;
            }
            tp = np; tb = nb;
        }
        tb[tn] = (uint16_t)bank;
        tp[tn++] = off;
    }
    fclose(cf);
    free(seen);
    free(other);
    *pcs = tp; *banks = tb;
    if (lines_out) *lines_out = lines;
    if (matched_out) *matched_out = tn;
    return tn;
}

void dp_core_write_cov(const char *path, const char *id, const DpMachine *m, const DpCoreResult *r) {
    if (!path || !path[0]) return;
    FILE *cf = fopen(path, "w");
    if (!cf) return;
    fprintf(cf, "# deepeel %s coverage v1 (generic kernel): bank offset flags(1=exec,4=speculative,8=data read by a natural path) hits\n", id);
    for (size_t i = 0; i < r->rom_size; i++) {
        uint8_t f = r->flags[i];
        unsigned out = (f & DP_CORE_NATURAL) ? 1 : (f & DP_CORE_FORCED) ? 5 : 0;
        if ((f & DP_CORE_DATA) && !((f & DP_CORE_COPIED) && (f & DP_CORE_NATURAL))) out |= 8;   // a copied byte later executed is code, not plain data
        if (!out) {
            // The suspected code classes go out as flag 4 (speculative, never heat): the
            // static closure's marks, the untrusted probable-code walks, the inferred-code
            // bytes.  A consumer that compiles them acquires the suspect as code — the
            // speculative-gap disassembly stays out, it is never known at all.
            if ((f & DP_CORE_STATIC) || (r->prov && r->prov[i]) ||
                (r->inferred && r->inferred[i] == DP_MAP_INF_CODE)) out = 4;
            else continue;
        }
        // Hits are recorded on instruction heads; retain one for covered operands
        // and data, for which the kernel does not maintain a visit counter.
        uint32_t hits = r->hits && r->hits[i] ? r->hits[i] : 1;
        fprintf(cf, "%02x %04x %x %u\n", (unsigned)(i >> 14), cov_bank_offset(m, i), out, hits);
    }
    fclose(cf);
}
