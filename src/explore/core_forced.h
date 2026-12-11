// core_forced.h: every rule about forced paths, for every console.  A machine only supplies what depends on its
// hardware (cut_pc, cut_sp, DpIsa.trap); no platform decides how far a fork goes or what its code is worth.
//
// A path's level counts the inversions behind it:
//   0   the game's own flow
//   1   the code behind one forced test: taken as real code
//   2+  suspect: it may be running data.  A start that is itself a guess begins here.
#ifndef DP_CORE_FORCED_H
#define DP_CORE_FORCED_H
#include "core.h"
#include <stdint.h>

#define DP_FORCED_SUSPECT 2
#define DP_FORCED_LEVELS 3        // no further test is forced past this level (except under --unbounded)
#define DP_FORCED_PAD_STEPS 16u   // instructions of 00/FF filler a forced path may run
#define DP_SUSPECT_STRAIGHT 128u  // instructions a suspect path may run without a transfer
#define DP_SUSPECT_REPEAT 8u      // the same instruction this many times in a row is a table or a picture

// Bits of src_flags above the sources (DP_SRC_*, which end at bit DP_SRC_COUNT - 1).
#define SRC_ONE_TEST (1u << 29)   // run at level 1
#define SRC_SWEEP    (1u << 30)   // byte read only by a sweep (never counted as known data)
#define SRC_RUNFRESH (1u << 31)   // DATA freshly set by the current run (undone if the run turns out a sweep)
_Static_assert((1u << DP_SRC_COUNT) <= SRC_ONE_TEST, "a source bit collides with a state bit");

static inline int forced_is_real(int level) { return level < DP_FORCED_SUSPECT; }
static inline int forced_deeper(int level) { return level < 255 ? level + 1 : 255; }
// What a byte run at this level gets in src_flags.
static inline uint32_t forced_source(int level) { return DP_SRC_FORK_FORCED | (forced_is_real(level) ? SRC_ONE_TEST : 0); }
// The level a queued path starts at: a state the explorer made up (--fabricated-forced) is a guess.
int forced_start_level(const DpCoreConfig *cfg, uint16_t origin, int level);

// What a suspect path has just run, to see it sliding through data.  Zero it (next = UINT32_MAX) at the path start.
typedef struct { uint32_t next, word; unsigned straight, repeat; } SuspectWatch;
// Before the instruction at pc is recorded: true when a suspect path is running data and must end (counted in r).
int suspect_ends(SuspectWatch *s, DpCoreResult *r, DpMachine *m, uint32_t pc, const uint8_t *bytes, int len);

// Whether ROM index k holds nothing left to learn for a path at this level.
int covered_index(const DpCoreResult *r, size_t k, int level);
int covered_at(DpCoreResult *r, DpMachine *m, uint32_t pc, int level);
int covered(DpCoreResult *r, DpMachine *m, uint32_t pc);   // run by any path

// The execution flags of a rom.cov line: 1 the game ran it, 5 speculative but sound, 21 suspect, 0 never run.
unsigned forced_cov_flags(const DpCoreResult *r, size_t k);
#endif
