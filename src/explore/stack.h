// stack.h: the campaign's single work stack.  Films come first (they make the snapshots); every other piece of work is
// a (snapshot, technique) item in one list, ranked by the new ROM bytes expected per CPU second - learned from the
// items already played - with a floor that keeps every technique and every part of the game moving.  The stack is
// written to disk: a campaign stopped and run again goes on where it was.
#ifndef DP_STACK_H
#define DP_STACK_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

typedef struct {
    unsigned long long uid, parent;   // persistent identity, and the task that produced this one (0: the campaign itself)
    int kind;                      // K_*
    int movie;                     // the group: index in the movies array, nm for the power-on group
    unsigned frame, first;         // snapshot frame; random and splice: seed rank of the first run
    int slot, paused, collected;   // display slot while running; K_FORK: stopped under IO pressure; films: snapshots all queued
    char snap[1100];               // the snapshot file (empty: power-on)
    unsigned key;                  // low 16: coarse rank, high 16: optional autonomous access region
    pid_t pid; time_t t0; size_t rss_peak;
    uint64_t rss_sum; uint32_t rss_samples;   // resident memory, sampled: its mean is what the next child is expected to take
    struct DpLiveBuffer *screen;
    uint64_t progress;   // the last screen->progress seen
    intptr_t screen_owner;
    char dir[1100], live[1150], log[1150], rep[1150], shot[1150], lfr[1150];
    int shrink;                    // times it was killed over the RSS cap and re-queued with half the queue
    uint64_t fps_frame; double fps_t; unsigned fps;   // live window: emulated frames per second of this child
    uint64_t moved_frame; double moved_ms;           // live window: last published frame and when it changed
    int done; time_t over_t;       // when the RSS ceiling was first hit (SIGINT, then SIGKILL after 15 s)
    int cut;                       // ended by the campaign's stop: saved as pending
    char ph[12]; unsigned rnd_done, rnd_total; size_t queued;   // from <lfr>.st: current phase, random runs, states queued in the child
    int stalled;                   // movies: the replay ended on stagnation
    long long live_stamp;    // mtime (ns) of the live flags last merged: an unchanged file is not read again
    size_t gain;             // bytes this child added to its coverage
    unsigned pass; size_t score;   // times this item was played before; what made the snapshot worth playing (bytes found there)
    unsigned depth;                // snapshots between this one and a movie or power-on (0: taken from a film)
    int target_only;                // one additional pad seed, eligible only for a ROM target
    size_t target;                  // ROM block + 1, zero means no candidate
    uint32_t index_pad;             // natural pad associated with a movement towards the index
    size_t table_aim;               // exact missing entry + 1, transient
    double target_value;
    uint64_t target_dist;           // distance from the snapshot's nearest recorded access to the target block
    int shown;                      // trace: its first picture reached the window
    size_t gain_code, gain_data;    // `gain` by class
    uint8_t *seen;                  // trace: what was known at its launch, one bit per ROM byte
    const char *stopped_why;        // the campaign ended it: why
    double launched_ms;             // trace: monotonic time of the launch
    int film;                       // K_SCOUT: plays its movie, not random buttons
    time_t eaten;                   // K_SCOUT: when its report was last read
    int targeting;                  // selected through the target quota rather than broad exploration
    unsigned target_remaining;     // unresolved bytes in the sector when this run started
} Task;
enum { K_MOVIE = 1, K_FORK = 2, K_BOOT = 3, K_RANDOM = 4, K_SPLICE = 5, K_IDLE = 6, K_SCOUT = 7, K_KINDS = 8 };
static inline int is_film(const Task *t) { return t->kind == K_MOVIE || t->kind == K_BOOT; }
static inline int is_pads(const Task *t) { return t->kind == K_RANDOM || t->kind == K_SPLICE; }   // pad-driven runs from a snapshot
static inline int running_task(const Task *t) { return t->pid && !t->done; }

typedef struct { double bytes, secs; unsigned n; } StackStat;
#define STACK_TECHS 4              /* random pads, movie splices, forks, no input */
#define STACK_BUCKETS 17           /* order of magnitude of the score */
#define STACK_REGIONS 512          /* neighbourhoods of a group: CAMP_REGION_FRAMES each */
typedef struct { unsigned remaining, misses, active; uint64_t tried; } TargetSector;   // tried: closest access distance (+1) a targeting run started from, 0 none
typedef struct { double got, expected; unsigned launches, active; } StackRegion;

typedef struct {
    Task *tk; size_t nt, max;
    size_t ng;                     // groups: the movies, then power-on
    const char *const *name;       // group -> stable name (movie path, "power-on")
    const uint8_t *sibling;        // group -> recorded on another ROM version
    unsigned *gsnap;               // group -> last film snapshot frame queued
    StackStat stat[STACK_TECHS][2][STACK_BUCKETS];   // [technique][replayed][bucket]
    StackRegion *region;           // ng x STACK_REGIONS
    unsigned long long next_id, launches, picked[STACK_TECHS];
    TargetSector *target_sectors;
    size_t target_sector_count;
    int targets_enabled;
    int admission_deferred;        // log each period with a full queue once
    unsigned long long played[STACK_TECHS], dropped;   // items finished (since the first run) and items lost: refused, or unreadable
    unsigned long long next_uid;
    // Overflow of a full stack (--unbounded): pending items are appended to `spill` and read back when room appears.
    // The read offset is saved with the stack, so a resumed campaign reads again what it had not saved: an item may
    // run twice after a crash, none is forgotten.
    char spill[1200];                              // empty: no overflow file
    int spill_new;                                 // a full stack may append to it
    long long spill_off;
    unsigned long long deferred, refilled;         // items appended and read back, over all runs
    const char *why;                               // what made stack_next pick its last item
    double pick_rate, pick_region, pick_priority;  // that item's score factors (0 for a film or a target), for the trace
    // Experiment (DEEPEEL_SCORE=aging,bonus), both off at 0: each result first scales what its kind had measured by
    // `aging`, and a kind measured little gets its rate raised by up to `bonus` times an uncertainty term.
    double aging, bonus, pick_bonus;
    void (*event)(void *ctx, const Task *t, const char *what);   // "new", "deferred", "refilled", "restored", "refused"
    void *event_ctx;
    int boot_only;     // before the first native build: the movies and the random runs from power-on alone
    int await_start;   // the random runs from power-on wait for the state the attract takes past the boot screens
    int hold_random;   // the native scouts play the random part: no further interpreted random run for now
} Stack;

int stack_init(Stack *s, size_t max, size_t ng, const char *const *name, const uint8_t *sibling);
void stack_free(Stack *s);
Task *stack_add(Stack *s, int kind, int group);
// Adds a copy of `proto` under a new identity; a full stack defers it to the overflow file when it may.  NULL: not in
// memory (deferred or lost).  Returns through *kept (may be NULL) whether it was kept at all.
Task *stack_push(Stack *s, const Task *proto, int *kept);
// after a load: counts what the overflow file really holds
void stack_rescan(Stack *s);
// reads deferred items back while there is room
size_t stack_refill(Stack *s);
unsigned long long stack_on_disk(const Stack *s);
// forget the finished items (films stay, as done): call when no Task pointer is held
void stack_compact(Stack *s);
// the three techniques on one snapshot (film_group: a movie exists to splice from); `first` is the items' first seed
// rank.  0: nothing was admitted (the caller may try again later); deferring to disk counts as admitted.
int stack_add_snapshot(Stack *s, int group, const char *snap, unsigned frame, unsigned key, size_t score, unsigned depth, int splice, int forks,
                       unsigned long long parent, unsigned first);
// the next item to start, NULL if nothing may start now
Task *stack_next(Stack *s, int forks_ok, long fork_cap, long film_cap, unsigned target_every, long target_cap, int *targeted);
void stack_launched(Stack *s, const Task *t);
// a child ended on its own: teach the model and, if it found enough, queue it again with other seeds
void stack_result(Stack *s, Task *t, double cpu_secs, size_t boot_tasks);
void stack_requeue(Stack *s, const Task *o, int shrink);   // lost items are counted in `dropped`
// expected new bytes per CPU second of a technique over what was measured so far (for the log)
double stack_rate(const Stack *s, int tech);
int stack_save(const Stack *s, const char *path);        // atomic
size_t stack_load(Stack *s, const char *path);           // items restored, 0 if there is no usable file
#endif
