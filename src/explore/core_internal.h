// core_internal.h: types shared by the kernel's translation units (core.c, core_spool.c, core_dsy.c ...).  Private to src/explore/.
#ifndef DEEPEEL_CORE_INTERNAL_H
#define DEEPEEL_CORE_INTERNAL_H
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include "core.h"
#include "../core/dsy_capture.h"
#include "flightrec.h"
#include "core_forced.h"
#define DP_ENTRIES_MAX 64

#define DP_PACK_MIN (1u << 20)
#define DP_PACK_REFS 24

typedef struct {
    uint8_t *state;
    uint32_t pc;       // where the forced path resumes
    int forced;        // forced tests behind this path (see DP_FORCED_SUSPECT)
    uint32_t site;     // fork site rom index + 1 (0: none), for the per-site novelty score
    uint32_t input;    // held pad mask + 1 (0: none); inherited by every fork of the path
    uint8_t seed;      // a configured seed: dropped at pick time when its start is already covered
    uint8_t vector;    // a registry vector entry: real machine state, no forced inversion (the taint RET cut does not apply)
    uint32_t origin;   // A6: DP_SRC_* bit of a fabricated or session start, inherited by every fork (0: the game's own flow)
    uint16_t epoch;    // B3: checkpoint epoch (0: none) the path descends from; the per-site fork cap restarts in each epoch
    uint32_t tri;      // P2/A19: target rom index + 1, resolved under the pushing mapping (0: unknown — pick falls back to covered())
    uint32_t call_depth; // calls already made since this forced path began
    uint32_t packed;     // `state` is only the pages that differ from a reference state (state_pack): its size in bytes; 0: a whole state
    uint32_t scout;      // --scouts: number + 1 of the state file the worker loads itself (`state` is NULL); 0: none
} Pending;

typedef struct {
    uint32_t pc;
    uint32_t count;
} Site;

static inline unsigned org_enc(uint32_t o) { unsigned i = 0; while (o) { i++; o >>= 1; } return i; }   // bit index + 1, 0: none
static inline uint32_t org_dec(unsigned i) { return i && i <= 32 ? 1u << (i - 1) : 0; }

typedef struct { Site *s; size_t cap, n; } SiteTab;

// state shared by every worker; the machines themselves are private
typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    Pending *q;
    size_t qn, qcap;
    uint64_t spool_dropped;   // forks refused by --spool-max, added to pending_dropped at the end
    uint8_t *spool_ref, *def_ref;   // spilled states are stored XORed with the first one of their file: siblings differ little, LZ4 then writes a fraction of the bytes
    int def_fd1; uint64_t def_end, def_spilled;   // deferred states beyond DEF_RAM_MAX live in an unlinked file (fd+1; 0 = none yet), read back only by the frontier export
    Pending *def; size_t defn, defcap;   // B6: states of paths stopped by a bounded cap, kept for the frontier (never re-run in this run)
    SiteTab sites;
    uint32_t *site_picks, *site_gain;   // per fork site (rom index + 1): paths run / new ROM bytes they found
    int active;                // workers currently running a path
    uint64_t steps;            // global instruction count (atomic)
    uint64_t session_steps;    // long-session instructions, outside the shared budget (atomic, progress display only)
    unsigned ckpts;            // A22/B3: movie checkpoints queued so far (atomic)
    unsigned sess_ckpts;       // B3: attract/play session checkpoints queued so far (atomic, own cap)
    uint8_t live_sig[4][256]; unsigned live_chosen;   // B3: sampled work-RAM signatures of the checkpoints the live vector seeds start from (guarded by mu)
    uint64_t paths_done;       // finished paths (atomic), for the progress line
    unsigned rnd_done;         // finished --random runs (atomic), for the phase file
    int stop_monitor;
    char **scouts; unsigned scout_n, scout_left, scout_turn, scout_loaded;   // --scouts: the files, how many still wait in the queue, how many were read (guarded by mu)
    int halt;                  // 0 running, 1 max-time reached, 2 stagnation (atomic): workers wind down
    pthread_mutex_t pack_mu; uint8_t *pack_ref[DP_PACK_REFS]; unsigned pack_refs;   // reference states: written once, then only read
    int hold;   // the queue of large states is full: no fork until it has room (atomic, queue_hold)
    size_t qbytes, qbudget;   // bytes of the states in the queue, and their limit (0: the count limit alone)
    int spool_fd, spool_write_failed, spool_read_failed, checkpoint_failed; uint64_t spool_n, spool_head, spool_total, picks; uint32_t spool_rs; uint64_t *spool_off; size_t spool_offcap; uint64_t spool_end;   // disk overflow: FIFO of zlib-compressed records, spool_off[i] = file offset of record i
    unsigned allowed;          // adaptive mode: workers with index < allowed may take work (atomic)
    unsigned wmin, wmax;
    DpCoreResult *out;
    const DpCoreConfig *cfg;
    uint8_t *fed;
    uint32_t *fedsrc;
    uint32_t *fedprod;
    uint8_t *ramread;
    uint32_t sbytes;
    uint64_t *cellset;         // technique 8: open-addressing set of (target, RAM cell) keys
    size_t cellcap, celln;
    uint64_t *probeset;        // technique 2: sites already probed
    size_t probecap, proben;
    uint8_t *probectx;         // B1: contexts a probe site has been re-armed under (by rom index)
    uint64_t ctx_epoch;        // A2: bumped whenever the semantic cell's read-set grows (new ramread bit); guards the per-worker cell-key memo
    uint64_t *exactset;        // B5: (pc, backend state hash) keys already reached
    size_t exactcap, exactn;
    uint8_t *tas_start; uint32_t tas_pc; int tas_shifts_left;   // power-on state kept to queue the shifted movie replays once the unshifted one ends
    DpDsyWriter dsy;
    uint64_t dsy_last;
    int dsy_failed;
    FILE *pcf; int pc_bus; int pc_state; uint64_t pc_first, pc_last;   // DEEPEEL_DSY_TIMING_TRACE instruction rows (pc_state 0 = not decided, 1 = on, 2 = off)
    const DpMachine *snap_m;   // geometry for the periodic coverage snapshot
    uint16_t *hot;             // random runs: frames sampled per 64-byte ROM block (saturating, relaxed atomics); a stalled run on a block seen dozens of times is stopped
} Shared;

typedef struct { uint32_t pc, forced, site, input; uint16_t epoch; } SpoolHead;   // the `forced` word is packed by spool_flags; B3 epoch (P5: was not serialized)
#define DEF_TOTAL_MAX 8192u   // deferred states kept in all (RAM + disk): a saturated site re-deferring forever must not fill the disk; the rest is counted in pending_dropped
#define DEF_RAM_MAX 1024u   // deferred states kept in RAM; the rest go to the deferred spool (never silent, never lost)
#define DEF_RAM_BYTES (192ull << 20)   // and never more than this: a Colour machine state is 664 KiB, 1024 of them overflow a 1 GiB child

enum { TAS_INPUT = 0x40000000, SESSION_ATTRACT = 0x20000000, SESSION_PLAY = 0x20001000 };
extern __thread int g_lean_drop;   // watch, single worker, movie main replay: nobody consumes the queue meanwhile

// the spill/defer queue and the frontier files (core_spool.c); all called with sh->mu held unless noted
void ram_push(Shared *sh, DpMachine *m, Pending p);
// state_pack: `m` is the machine `full` was just taken from (NULL: any other state); it may know which pages to compare.
// Large states (DP_PACK_MIN and more) wait in the queue as the pages that differ from one of a few reference states.
uint8_t *state_pack(Shared *sh, DpMachine *m, const uint8_t *full, uint32_t *packed);   // a new block for Pending.state (a plain copy with *packed 0 when packing does not pay), NULL without memory; takes no lock of the queue
void state_load(const Shared *sh, DpMachine *m, const Pending *p, uint8_t *scratch);   // puts m in the state of p, copying only what differs when the machine can tell
const uint8_t *state_full(const Shared *sh, const Pending *p, uint8_t *scratch);   // the whole state of p, rebuilt in scratch (sbytes long) when packed
int defer_keeps(const Shared *sh);   // whether defer_state records anything in this run
int queue_push(Shared *sh, DpMachine *m, Pending p);
void queue_hold(Shared *sh);
size_t def_ram_max(const Shared *sh);
void defer_state(Shared *sh, DpMachine *m, DpCoreResult *loc, Pending p);
int spool_refill(Shared *sh, size_t limit);
int frontier_load(Shared *sh, const char *path, DpCoreResult *out);
int frontier_save(Shared *sh, const char *path, DpCoreResult *out);

extern FILE *g_bus_f; extern uint64_t g_bus_frame;   // the optional bus-write trace (core.c)
void core_snapshot(DpMachine *m, const char *path);
int core_load_state(DpMachine *m, const char *path);
const char *core_state_refusal(const DpMachine *m, const char *path);   // state_id.h; NULL: may be loaded

// the DSY capture drivers (core_dsy.c)
int core_dsy_boot(DpMachine *m, const DpCoreConfig *cfg, DpCoreResult *out);
int core_dsy_movie(DpMachine *m, const DpCoreConfig *cfg);

// the game-screen side (core_screen.c)
int watch_lean(const DpCoreConfig *cfg);
void core_watch_publish(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, uint32_t movie_frame, uint32_t total);
void core_tas_shot(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, const char *tag);
void core_live_frame(const DpCoreConfig *cfg, DpMachine *m, uint64_t f);
void core_phase(const DpCoreConfig *cfg, const char *phase, unsigned rnd_done, size_t queued);
void pc_trace_row(Shared *sh, DpMachine *m, uint32_t pc);
void core_dsy_frame(Shared *sh, DpMachine *m, uint64_t frame);
int core_save_frame(const DpCoreConfig *cfg, DpMachine *m, uint64_t f);

typedef struct RegWalk RegWalk;
#define REG_IND_CAP 8            // distinct resolutions followed at one indirect site
#define REG_SET_CAP (1u << 16)   // initial per-worker seed dedup; grows by rehashing up to REG_SET_CEIL (the Sega closure's node cap is 262144)
#define REG_SET_CEIL (1u << 20)  // hard ceiling of the dedup set: beyond it seeds are refused and counted (memory bound)
struct RegWalk {
    DpCoreResult *r;
    const DpCoreConfig *cfg;
    size_t rom_size;
    uint64_t *set;          // (rom index, regstate hash) already seeded
    unsigned set_cap, set_n;
    uint8_t *site_seeds;    // direct-mapped per site: seed walks accepted
    uint8_t *ind_vals;      // direct-mapped per site: resolutions followed at an indirect site
    uint32_t mask;          // direct-mapped mask of the two tables above
    uint8_t *provd;         // per rom index bit: the constant read was already recorded
};
#define DP_CODE_TABLE_MAX 256   // entries followed per code table (byte-indexed dispatch: object ids reach 0xFF)
// the static passes (core_closure.c)
uint64_t reg_hash(const DpRegState *s);
int regwalk_seen(RegWalk *rw, uint64_t key);
int regwalk_insert(RegWalk *rw, uint64_t key);
int code_table_resolve(DpMachine *m, const DpIsa *isa, DpCodeTable *t, const DpRegState *rs);
unsigned code_table_targets(DpMachine *m, const DpIsa *isa, const DpCodeTable *t, uint32_t *out, unsigned max);
// A window of bytes in one call where the machine offers it, and a big-endian word or long made of it.
static inline void dp_window(DpMachine *m, uint32_t a, uint8_t *o, unsigned n) {
    if (m->fetch_n) m->fetch_n(m, a, o, n);
    else for (unsigned i = 0; i < n; i++) o[i] = m->fetch(m, a + i);
}
static inline uint32_t dp_be(DpMachine *m, uint32_t a, unsigned n) {
    uint8_t b[4];
    dp_window(m, a, b, n);
    uint32_t v = 0;
    for (unsigned i = 0; i < n; i++) v = v << 8 | b[i];
    return v;
}
int chain_short(DpMachine *m, const DpIsa *isa, uint32_t pc);
int chain_plausible(DpMachine *m, const DpIsa *isa, uint32_t pc);
int chain_legal(DpMachine *m, const DpIsa *isa, uint32_t pc);
int chain_stub(DpMachine *m, const DpIsa *isa, uint32_t pc);
void closure_walk(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, RegWalk *rw);
void closure_walk_untrusted(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, RegWalk *rw);
void closure_walk_regs(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, const DpRegState *regs, RegWalk *rw);
void static_proof(DpCoreResult *r, const DpMachine *m, const DpCoreConfig *cfg);
void speculative_gaps(DpCoreResult *r, const DpIsa *isa, const DpCoreConfig *cfg, const DpMachine *mach, unsigned win);
void speculative_gaps_pages(DpCoreResult *r, const DpIsa *isa, const DpCoreConfig *cfg, const DpMachine *mach);
void closure_abs_table(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t ta, RegWalk *rw);
void closure_jp_table(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg, const DpIsa *isa, uint32_t pc, unsigned pair, const uint32_t *ring, unsigned nring, RegWalk *rw);
void closure_code_table(DpCoreResult *r, DpMachine *m, const DpIsa *isa, const DpCodeTable *t, RegWalk *rw);
void mark(Shared *sh, DpCoreResult *r, DpMachine *m, uint32_t pc, unsigned len, int forced, uint32_t origin, uint8_t actor);
void dp_cov_token_add(DpCoreResult *r, uint32_t rom, uint32_t addr, uint64_t ctx, int entered);
int rom_ramp(DpMachine *m, uint32_t pc, uint8_t v);

// service threads and the static inference pass (core_threads.c)
void *monitor_main(void *arg);
void *controller_main(void *arg);
void *limits_main(void *arg);
void infer_static(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg);


#include "table_gap.h"
#include "index_domain.h"
#define SNAP_BLOCK_BYTES 64u
#define SNAP_OBSERVED (DP_CORE_NATURAL | DP_CORE_DATA | DP_CORE_COPIED | DP_CORE_COMPRESSED)

typedef struct {
    uint64_t frame;
    size_t index, reader;
    uint32_t address;
} SnapshotRead;

typedef struct {
    uint8_t *seen;
    IndexLab *lab;
    TableReads *tables;
    uint64_t window;
    SnapshotRead *reads;        // most recent CPU data read per compact ROM block
    uint64_t *touch;             // last frame plus one per compact ROM block
    uint64_t frame, discoveries;
    int campaign_novelty;       // exclude evidence loaded at the start of a pad run
} SnapshotEvidence;

static inline void snapshot_access(SnapshotEvidence *e, size_t index, uint8_t flags) {
    if (!e || !e->seen) return;
    if (e->touch) e->touch[index / SNAP_BLOCK_BYTES] = e->frame + 1;
    uint8_t bit = (uint8_t)(1u << (index & 7));
    if (!(e->seen[index >> 3] & bit)) {
        e->seen[index >> 3] |= bit;
        if (!e->campaign_novelty || !(flags & SNAP_OBSERVED)) e->discoveries++;
    }
}

// Where the bytes in RAM come from, for the data types only: a graphic decompressed to a buffer, then sent to the VRAM,
// types its ROM bytes.  One per worker, valid for the path being run (a new path starts a new epoch).
#define ORG_DERIVED 0x80000000u   // computed from that ROM byte, not a copy of it
#define ORG_READS 64u             // a 68000 movem.l reads 60 bytes before it writes them
typedef struct { uint32_t src, epoch; } RamOrigin;   // src: ROM index + 1 | ORG_DERIVED, 0 unknown
typedef struct { uint32_t src, clock; uint8_t val, rom, used; } RecentRead;
typedef struct {
    RamOrigin *cell;          // per RAM index
    uint32_t cells, epoch;
    const uint8_t *image; size_t image_size;   // the ROM, to refuse an origin the RAM no longer matches
    RecentRead read[ORG_READS];
    unsigned head, n;         // ring of the reads not older than ORG_FRESH instructions
    uint32_t rom_clock;       // last ROM read
} OriginTrack;

// the machine observers (core_observe.c)
typedef struct {
    DpMachine *m;
    OriginTrack *org;     // NULL: data types from direct copies only
    uint32_t clock;       // instructions run by this worker
    DpCoreResult *r;
    int64_t last_rom;     // ROM index of the oldest unconsumed ROM read (FIFO head), -1 when empty
    uint8_t last_val;     // its value
    int64_t rq_idx[8]; uint8_t rq_val[8]; unsigned rq_n;   // A2: pending ROM reads, paired in order with the writes they feed (move.w/.l = 2/4 reads then 2/4 writes)
    uint8_t *fed;         // 64 KiB bitmap: CPU addresses written by a natural verbatim ROM copy
    uint32_t origin;
    int forced;           // inversions behind the current path (0: none): speculative state otherwise
    int solo;             // the only worker of the process: the heat counters need no locked add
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
    SnapshotEvidence *snapshot;
    int64_t snapshot_reader;
    DpFlightRec *flight; // generic flight recorder (NULL outside active replay)
    DpRamArch *ra;       // the worker's runtime code archive
} CopyObs;
// Whether the path being run is forced.  Such a path may be running data: the recompiler's coverage lines found there
// are marked suspect (m0boy's m0_partial_cov.h holds the same weak flag).
#ifdef _WIN32   // PE: a weak thread-local object does not survive LTO; selectany is its COMDAT equivalent
__declspec(selectany) __thread int m0_cov_suspect;
#else
__attribute__((weak)) __thread int m0_cov_suspect;
#endif
// The code addresses of the platform registry's entry points (RST/IRQ vectors, a vector cell read through the
// machine), without those that hold only padding.  The reset entry only when asked: at boot it is the natural path.
unsigned platform_entries(DpMachine *m, int with_reset, uint32_t pcs[DP_ENTRIES_MAX]);
static inline void obs_forced(CopyObs *o, int forced) { o->forced = forced; m0_cov_suspect = !forced_is_real(forced); }

#define RUN_MIN 16
#define SWEEP_MIN 4096                 // a sequential read run this long with (almost) no writes is a sweep, not a table read
// B3: a checkpoint's cell is the code location it was taken at: the per-site pick count (least visited first) orders it
static inline uint32_t ckpt_site(DpMachine *m, const DpCoreResult *loc) {
    int64_t k = m->rom_index(m, m->pc(m));
    return k >= 0 && (size_t)k < loc->rom_size ? (uint32_t)k + 1u : 0;
}
void run_flush(CopyObs *o);
void type_streams(DpCoreResult *r);
void jt_note(CopyObs *o, DpMachine *m);
void obs_read(void *u, uint32_t addr, uint8_t v);
void obs_copy(void *u, uint32_t src, uint32_t len, unsigned channel);
void obs_rom(void *u, uint32_t index, unsigned access);
void obs_coproc(void *u, uint32_t pc, const uint8_t *bytes, unsigned len);
extern uint64_t g_session_progress;   // core_screen.c: published with the live picture
void obs_io(void *u, uint16_t port, uint8_t v, int write);
void obs_write(void *u, uint32_t addr, uint8_t v);
uint32_t obs_mode(void *u);
extern FILE *g_bus_f; extern uint64_t g_bus_frame;


// C13: dense RAM index of an address (the machine's own, else the low 16 bits); -1 outside RAM
static inline int64_t ridx(DpMachine *m, uint32_t a) { return m->ram_index ? m->ram_index(m, a) : (int64_t)(a & 0xFFFF); }
static inline uint32_t rsize(DpMachine *m) { return m->ram_size ? m->ram_size : 0x10000u; }
static inline uint32_t raddr(DpMachine *m, uint32_t i) { return m->ram_addr ? m->ram_addr(m, i) : i; }
// the byte of RAM index i: straight from the platform's contiguous view when it has one, else through fetch
static inline uint8_t rbyte(DpMachine *m, const uint8_t *view, uint32_t i) { return view && i < m->ram_view_len ? view[i] : m->fetch(m, raddr(m, i)); }
#define RAMREAD_BLOCK 8u   // one mark per 256 bytes; the scan tests eight marks at once

// Per-site tables and the worker state, shared by core.c, core_sites.c and core_workers.c
// A3: per-site tables (visits, capped, rng) keyed on the ROM index (bank-aware), folded when the ROM exceeds the table
#define SITE_BITS 20u
// site_slot with the ROM index of pc already known
static inline uint32_t site_slot_at(int64_t k, uint32_t pc, uint32_t n, uint32_t *key) {
    uint32_t kk = k >= 0 ? (uint32_t)k + 1u : (pc | 0x80000000u);
    if (key) *key = kk;
    if (k >= 0 && (uint64_t)k < n) return (uint32_t)k;
    return (uint32_t)((kk * 2654435761u) >> 8) & (n - 1);
}
static inline uint32_t site_slot(DpMachine *m, uint32_t pc, uint32_t n, uint32_t *key) { return site_slot_at(m->rom_index(m, pc), pc, n, key); }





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
    int win_kept;          // that state is the machine's own snapshot (DP_KEEP_WINDOW), not wsnap
    uint8_t *wsnap;        // technique 1: state at the start of the window before a conditional
    uint32_t *winmemo;     // direct-mapped: (rom index + 1) * 2 + (a conditional follows within 5 sequential instructions)
    RegWalk *regwalk;      // C3: the regstate-aware closure's per-worker caps and seed dedup
    uint8_t path_actor;   // P13/A9: DP_ACTOR_* of the running path, stamped into first_actor at first cover
    int win_on; uint32_t win_pc; unsigned win_n;
    uint8_t win_imm[24]; unsigned win_ni;
    uint8_t *loadscratch;      // a packed state is rebuilt here before the machine loads it
    uint8_t *irqscratch;       // IRQ hook output, kept per worker (the hook is asked before any lock)
    uint64_t keycache[1 << 17];   // direct-mapped: probeset keys known present (never removed), read without the shared mutex
    pthread_t th;
} Worker;
DpFlightRec *core_flight_open(Worker *w, int ref_cfg);   // core_screen.c
int core_flight_wanted(const DpCoreConfig *cfg, int ref_cfg);
int core_ref_configured(void);   // a reference framebuffer feed is attached
DpFlightRec *core_flight_create(const DpCoreConfig *cfg, DpMachine *m, int ref_cfg);
int core_frame_services(const DpCoreConfig *cfg, DpMachine *m, uint64_t f, uint32_t pad, DpFlightRec *flight, int ref_cfg, uint64_t cov);

static inline int kc_known(const Worker *w, uint64_t key) { return w->keycache[(key * 0x9E3779B97F4A7C15ull) >> 47] == key; }
static inline void kc_add(Worker *w, uint64_t key) { w->keycache[(key * 0x9E3779B97F4A7C15ull) >> 47] = key; }

// core_sites.c (non-static so core.c / core_workers.c share them)
static inline size_t keyhash(uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; return (size_t)k; }
static const uint32_t play_catalog[10] = {0, 0x10, 0x40, 0x20, 0x01, 0x02, 0x04, 0x08, 0x80, 0x100};   // C12: + Select, C
#define PLAY_PADS(m) ((m)->play_pads ? (m)->n_play_pads : 10u)
int cond_ahead(Worker *w, const DpIsa *isa, uint32_t pc);
int win_both_natural(Worker *w, DpCoreResult *loc, DpMachine *m, uint32_t pc);
int covered_natural(DpCoreResult *r, DpMachine *m, uint32_t pc);
uint32_t *site_count(SiteTab *t, uint32_t pc);
uint64_t cell_key(const DpCoreConfig *cfg, const uint8_t *ramread, DpMachine *m, uint32_t other);
uint64_t proj_key(const DpCoreResult *r, DpMachine *m, uint32_t pc, uint32_t other);
int keyset_insert(uint64_t **set, size_t *cap, size_t *n, uint64_t key);
void ctx_note(Shared *sh, int64_t ri);
unsigned solve_cond(Worker *w, const DpCoreConfig *cfg, uint32_t condpc, uint32_t other, uint32_t input);
int direct_ram_load(DpMachine *m, const DpIsa *isa, const uint8_t *b, uint32_t *addr, int *idx_reg, int *width, int *dreg);
void poke_wide(DpMachine *m, uint32_t addr, int width, uint32_t v);
int ctx_rearm(Worker *w, const DpCoreConfig *cfg, DpCoreResult *loc, DpMachine *m, int64_t ri, uint64_t tag, uint64_t sub, unsigned visit);
int ram_signature(DpMachine *m, const DpIsa *isa, uint32_t pc, const uint8_t *b, int dl_len, int idx_reg, uint32_t dl_addr,
                  int dl_width, int dl_dreg, uint32_t *addr, uint32_t *val, int *width);
int cell_insert(Shared *sh, uint64_t key);
void run_path(Worker *w, Pending *p);   // core.c: one exploration path (the fork/TAS/checkpoint engine)

// Per-thread render buffers on the heap: 704x512 pixels each would overflow the 8 MB thread stack as static TLS.
uint32_t *dp_pic_buf(unsigned slot);

#endif
