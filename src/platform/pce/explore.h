// explore.h: the PC Engine explorer options; the retired engine's records are gone, the generic kernel owns them.
#ifndef DP_PCE_EXPLORE_H
#define DP_PCE_EXPLORE_H
#include "../../explore/ramarch.h"
#include "../../core/coverage.h"
#include <stdint.h>
#include <stdio.h>

struct DpPceResults_;
typedef struct {
    uint64_t max_total;
    uint32_t max_steps, queue_cap, queue_max, loop_cap, fork_cap, pad_fork_cap, irq_fork_cap;
    int seed_vectors;      // also seed the IRQ2/IRQ1/TIMER/NMI vector targets as roots (G1)
    int seed_banks;        // also seed every 8 KiB ROM page in the $4000 window as a root (G3)
    int seed_irq;          // IRQ forks (VDC vblank, timer) at their enabling points
    int static_closure;    // static decode from observed code (default on)
    int infer;             // padding and gap inference (default on)
    uint32_t play_frames, play_sessions, play_seed, demo_frames;
    // novelty search (Go-Explore): restore archived checkpoints that found
    // new cells and play on with random held inputs
    uint64_t novelty_steps;  // step budget (0: off)
    uint32_t novelty_frames; // frames per trial
    uint32_t novelty_archive; // archive cap (the least productive leaves first)
    int novelty_cells;       // Go-Explore cells: screen fingerprints, learned lives, depth bias
    const char *export_state; // write the deepest novelty cell here (DPST file, needs --novelty)
    unsigned watch_every;    // publish a frame to the watch buffer every N frames (0: off)
    char tas_paths[8][512];
    int tas_count;
    uint16_t entries[16];   // explicit entry points (CPU addresses in the power-on mapping)
    unsigned entry_count;
    const void *music_seeds;   // DpMusicSeed[] from --music-index (ownership: the CLI), confirmed entry points seeded first
    unsigned music_seed_count;
    unsigned ctx_cap;       // max admitted states per coarse context (0 = off, C2)
    int lot_drain;         // with a lot backlog: run only the saved states (no root, no seeds)
    const char *tree_path; // write the choice tree (DpTree file) here, NULL: none
    const char *lot_path;  // disk lot of deferred states (NULL: memory only); an existing file is resumed
} DpPceOptions;

DpPceOptions dp_pce_options(void);
#endif
