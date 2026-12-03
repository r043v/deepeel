// core_internal.h: types shared by the kernel's translation units (core.c, core_spool.c, core_dsy.c ...).  Private to src/explore/.
#ifndef DEEPEEL_CORE_INTERNAL_H
#define DEEPEEL_CORE_INTERNAL_H
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include "core.h"
#include "../core/desync.h"

typedef struct {
    uint8_t *state;
    uint32_t pc;       // where the forced path resumes
    int forced;
    uint32_t site;     // fork site rom index + 1 (0: none), for the per-site novelty score
    uint32_t input;    // held pad mask + 1 (0: none); inherited by every fork of the path
    uint8_t seed;      // a configured seed: dropped at pick time when its start is already covered
    uint8_t vector;    // a registry vector entry: real machine state, no forced inversion (the taint RET cut does not apply)
    uint16_t origin;   // A6: DP_SRC_* bit of a fabricated or session start, inherited by every fork (0: the game's own flow)
    uint16_t epoch;    // B3: checkpoint epoch (0: none) the path descends from; the per-site fork cap restarts in each epoch
    uint32_t tri;      // P2/A19: target rom index + 1, resolved under the pushing mapping (0: unknown — pick falls back to covered())
    uint32_t call_depth; // calls already made since this forced path began
} Pending;

typedef struct {
    uint32_t pc;
    uint32_t count;
} Site;

static inline unsigned org_enc(uint16_t o) { unsigned i = 0; while (o) { i++; o >>= 1; } return i; }   // bit index + 1, 0: none
static inline uint16_t org_dec(unsigned i) { return i ? (uint16_t)(1u << (i - 1)) : 0; }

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
    unsigned ckpts;            // A22/B3: movie checkpoints queued so far (atomic)
    unsigned sess_ckpts;       // B3: attract/play session checkpoints queued so far (atomic, own cap)
    uint8_t live_sig[4][256]; unsigned live_chosen;   // B3: sampled work-RAM signatures of the checkpoints the live vector seeds start from (guarded by mu)
    uint64_t paths_done;       // finished paths (atomic), for the progress line
    unsigned rnd_done;         // finished --random runs (atomic), for the phase file
    int stop_monitor;
    int halt;                  // 0 running, 1 max-time reached, 2 stagnation (atomic): workers wind down
    int spool_fd, spool_write_failed, spool_read_failed, checkpoint_failed; uint64_t spool_n, spool_head, spool_total, picks; uint32_t spool_rs; uint64_t *spool_off; size_t spool_offcap; uint64_t spool_end;   // disk overflow: FIFO of zlib-compressed records, spool_off[i] = file offset of record i
    int frontier_lz4;  // Preserve the saved format when resuming a compressed frontier.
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
} Shared;

typedef struct { uint32_t pc, forced, site, input; uint16_t epoch; } SpoolHead;   // forced bit 0, seed bit 1, vector bit 2; B3 epoch (P5: was not serialized)
#define DEF_TOTAL_MAX 8192u   // deferred states kept in all (RAM + disk): a saturated site re-deferring forever must not fill the disk; the rest is counted in pending_dropped
#define DEF_RAM_MAX 1024u   // deferred states kept in RAM; the rest go to the deferred spool (never silent, never lost)
#define DEF_RAM_BYTES (192ull << 20)   // and never more than this: a Colour machine state is 664 KiB, 1024 of them overflow a 1 GiB child

enum { TAS_INPUT = 0x40000000, SESSION_ATTRACT = 0x20000000, SESSION_PLAY = 0x20001000 };
extern __thread int g_lean_drop;   // watch, single worker, movie main replay: nobody consumes the queue meanwhile

// the spill/defer queue and the frontier files (core_spool.c); all called with sh->mu held unless noted
void ram_push(Shared *sh, DpMachine *m, Pending p);
int queue_push(Shared *sh, DpMachine *m, Pending p);
size_t def_ram_max(const Shared *sh);
void defer_state(Shared *sh, DpMachine *m, DpCoreResult *loc, Pending p);
int spool_refill(Shared *sh, size_t limit);
int frontier_load(Shared *sh, const char *path, DpCoreResult *out);
int frontier_save(Shared *sh, const char *path, DpCoreResult *out);

extern FILE *g_bus_f; extern uint64_t g_bus_frame;   // the optional bus-write trace (core.c)
void core_snapshot(DpMachine *m, const char *path);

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
void mark(Shared *sh, DpCoreResult *r, DpMachine *m, uint32_t pc, unsigned len, uint8_t how, uint16_t origin, uint8_t actor);
int rom_ramp(DpMachine *m, uint32_t pc, uint8_t v);

// service threads and the static inference pass (core_threads.c)
void *monitor_main(void *arg);
void *controller_main(void *arg);
void *limits_main(void *arg);
void infer_static(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg);

#endif
