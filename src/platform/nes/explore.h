// explore.h: the bounded NES explorer contract, mirroring the GB/Z80
// explorer options.  The machine is m0boy's NES runtime (src/mach/nesmach.h);
// the records of the retired engine are gone, the generic kernel owns them.
#ifndef DP_NES_EXPLORE_H
#define DP_NES_EXPLORE_H
#include "../../core/hashset.h"
#include "../../core/coverage.h"
#include "../../mach/nesmach.h"
#include "../../explore/ramarch.h"
#include <stdint.h>
#include <stdio.h>

struct DpNesResults_;
typedef struct {
    uint64_t max_total;
    uint32_t max_steps, queue_cap, queue_max, loop_cap, fork_cap;   // queue_max: adaptive growth ceiling (0: fixed queue_cap)
    int seed_irq;          // fork the NMI/IRQ entries when enabled (default on)
    // play sessions: random-input frames before the fork exploration.  The
    // visited bytes land in the same physical map as the exploration.
    uint32_t play_frames;  // frames per session (0: no play pass)
    uint32_t demo_frames;  // idle-pad run from power-on before the TAS and play passes (0: none)
    uint32_t play_sessions; // restart count
    uint32_t play_seed;    // RNG seed
    // TAS movies (fm2/bk2), played from power-on before the fork drain;
    // each movie is one session, its end state seeds the fork queue
    char tas_paths[8][512];
    int tas_count;
    uint8_t entry_bank[32]; uint16_t entry_addr[32]; int entry_count; // --entry bank:addr seeds
    const void *music_seeds;   // DpMusicSeed[] from --music-index (ownership: the CLI), confirmed entry points seeded first
    unsigned music_seed_count;
    int no_pad_probe;      // disable the strobe-site pad probes
    int event_probes;      // §3.7: fork on plausible $2002 status values at the poll sites
    int pad_full;          // D10: also probe every one of the 256 port-1 button masks at each strobe site
    unsigned ctx_cap;      // legacy C2: max admitted states per coarse context (0 = off; keeps the old opt-in admission-cap mode)
    int seed_vectors;      // also seed the NMI and IRQ/BRK vector targets as roots (G1)
    int seed_banks;        // also seed every switchable bank at $8000 (UxROM)
    int lot_drain;         // with a lot backlog: run only the saved states (no root, no seeds)
    const char *tree_path; // write the choice tree here (binary DPTZ records), NULL: none
    const char *lot_path;  // disk lot of deferred states (NULL: memory only); an existing file is resumed
    // --jobs 2 partition (set by dp_nes_explore_jobs): the secondary instance skips the
    // power-on root, the entries and the finalization; the primary calls
    // pre_finalize(results, user) once its drain is done, before the sections, to fold
    // the secondary's findings in
    // novelty search (Go-Explore): archive of screen cells, random trials from the least
    // played ones; the freshest cells seed the fork queue
    uint64_t novelty_steps;     // instruction budget of the search (0: off)
    uint32_t novelty_frames;    // frames per trial
    uint32_t novelty_archive;   // archive capacity
    int novelty_cells;          // key the archive on the screen fingerprint and lives
    const char *export_state;   // write the deepest novelty cell here (DPST file, needs --novelty)
    unsigned watch_every;       // publish a frame to the watch buffer every N frames (0: off)
} DpNesOptions;

DpNesOptions dp_nes_options(void);

// the hardware registry (src/platform/nes/registry.c)
struct DpPlatform;
const struct DpPlatform *dp_nes_platform(void);
void dp_nes_regs(FILE *out);
#endif
