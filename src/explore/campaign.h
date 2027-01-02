/* campaign.h - every tunable of the autonomous campaign (src/explore/auto.c), in one place.
 * Frame counts are machine frames (the generic DpMachine.frame counter: 60 per second of game time on the
 * handhelds and consoles supported so far); times are wall-clock seconds; sizes are bytes.
 * Rule: nothing here is platform-specific - a platform that needs another value overrides it through
 * DpPlatform, never by a special case in the campaign code. */
#ifndef DEEPEEL_CAMPAIGN_H
#define DEEPEEL_CAMPAIGN_H

#define CAMP_STR_(x) #x
#define CAMP_STR(x) CAMP_STR_(x)

/* ---- movies (TAS replay) ---- */
#define CAMP_SNAP_EVERY        300      /* movie frames between two machine snapshots (5 s of game time) */
#ifndef CAMP_FILM_PCT
#define CAMP_FILM_PCT          50      /* movies hold at most this share of the workers while snapshot items wait */
#endif
#define CAMP_MOVIE_STALL       43200    /* movie frames without a new ROM byte = stagnation (12 min of game time: a game may walk known parts for long) */

/* ---- pad-driven play from each snapshot and from power-on: random pads, and splices of the movie ---- */
#define CAMP_PROBE_RUNS        4        /* independent seeds before requiring a measured gain */
#define CAMP_RANDOM_NO_START   2        /* random pads: of which this many (the first ones) never press Start */
#define CAMP_RANDOM_NO_SELECT  1        /* ... and among those, this many never press Select either */
#define CAMP_DEEP_MIN          32       /* a run that found this many new bytes saves a snapshot (one per CAMP_SNAP_EVERY frames at most), queued like any other */
#define CAMP_RANDOM_MIN        900     /* minimum trial: 15 s of game time */
#define CAMP_RANDOM_STALL      480      /* then ends after this many frames without a ROM byte new to the campaign (8 s) */
#define CAMP_RANDOM_PATIENCE   1320     /* productive runs get up to 30 s total without a discovery */
#define CAMP_RANDOM_MAX        10800    /* one pad trial lasts at most 3 min of game time */
#define CAMP_RANDOM_HOLD       32       /* random pads: one press in this many is held 0.5 to 4 s; the others last 8 frames */
#define CAMP_RANDOM_AGAIN      64       /* an item that found this many new bytes is queued again, other seeds ... */
#define CAMP_RANDOM_PASSES     12       /* ... up to this many plays */
#define CAMP_XPOSE_SECS        10       /* coverage of the other ROM versions moved onto ours this often (seconds) */
#define CAMP_BOOT_RANDOM_TASKS 4        /* power-on random items (each its own seeds) */
#define CAMP_QUADRANTS         1        /* live window: children shown per tile (1: one full screen each, no holes; 4: a quarter screen each) */

/* ---- the work stack (stack.c): priority = new bytes expected per CPU second ---- */
#define CAMP_PRIOR_BYTES       16       /* guess before any measure: this many bytes ... */
#define CAMP_PRIOR_SCORE_DIV   16       /* ... plus the snapshot's score (bytes found there) over this ... */
#define CAMP_PRIOR_SCORE_CAP   16000
#define CAMP_PRIOR_PADS_SECS   15       /* ... for an item of this many CPU seconds */
#define CAMP_PRIOR_FORK_SECS   600
#define CAMP_PRIOR_WEIGHT      4        /* the guess weighs as much as this many measured items */
#define CAMP_REGION_FRAMES     1800     /* neighbourhood of a snapshot (30 s of its film): what it gave corrects its other items */
#define CAMP_REGION_PRIOR      256      /* bytes of doubt before a neighbourhood's results count in full */
#define CAMP_SIBLING_DIV       4        /* items on another ROM version are worth this much less */
#define CAMP_FLOOR_EVERY       8        /* one start in this many goes to the technique served least, coarsest snapshot first */
#define CAMP_TARGET_BLOCK       64      /* snapshot index resolution */
#define CAMP_TARGET_SECTOR      1024    /* nearby holes share a retry budget */
#define CAMP_TARGET_RADIUS      512     /* maximum distance from a recorded access */
#define CAMP_TARGET_EVERY       10      /* refresh the frontier and a batch of candidates */
#define CAMP_TARGET_BATCH       1024    /* index reads per refresh */
#define CAMP_TARGET_MISSES      2       /* demote a sector after misses at the same coverage */
#define CAMP_TARGET_FINAL_EXTRA 2       /* final phase (a target every 2 launches, not backed off): each open sector gets this many more tries */
#define CAMP_TARGET_LIMIT(every) (CAMP_TARGET_MISSES + ((every) == 2 ? CAMP_TARGET_FINAL_EXTRA : 0))
#define CAMP_SAVE_SECS         30       /* coverage and stack written to disk this often */

/* ---- fork exploration (both sides of every conditional) ---- */
#define CAMP_FORK_SHARE        4        /* fork explorations hold at most 1/4 of the workers (memory and disk) */
#define CAMP_EXPLORE_STALL_SECS 120    /* wall-clock seconds without any new byte before a fork exploration ends */
#define CAMP_EXPLORE_MAX_SECS  0        /* wall-clock cap of one fork exploration (0: none, only stagnation stops it) */

/* ---- attract mode (no input) ---- */
#define CAMP_ATTRACT_MAX       216000   /* hard cap, frames (1 h of game time) */
#define CAMP_ATTRACT_MIN       36000    /* from power-on: at least this long before a stagnation stop (10 min) */
#define CAMP_ATTRACT_STALL     3600     /* frames without a new ROM byte ends it (1 min) */
#define CAMP_IDLE_EVERY        16       /* probe one film snapshot out of sixteen */
#define CAMP_IDLE_PARALLEL     1
#define CAMP_IDLE_MIN          28800    /* allow an eight-minute game timer to expire */
#define CAMP_IDLE_MAX          46800    /* timer allowance plus one stagnation window */
#define CAMP_IDLE_STALL        18000    /* five minutes of emulated time at 60 fps */
#define CAMP_POST_ATTRACT_MIN  14400    /* from the end state of each movie: at least 4 min */
#define CAMP_POST_ATTRACT_STALL 7200   /* 2 min without progress during the ending */

/* ---- machine load ---- */
#define CAMP_LAYOUT_HOLD_SECS  30       /* the live window keeps its column count this long before it shrinks */
#define CAMP_SPARE_CPUS        0        /* cores left without a worker: none, every child runs at the lowest priority */
#define CAMP_RAM_RESERVE_DIV   4        /* memory left to the machine: 1/4 of the RAM ... */
#define CAMP_RAM_RESERVE_MIN   (3072ull << 20)   /* ... and this much at least; under half of it the newest child is killed and re-queued */
#define CAMP_NICE              19       /* priority of every child: the rest of the machine comes first */
#define CAMP_IDLE_CPU          1        /* 1: children in the Linux idle CPU class (they run when nothing else wants the core) */
#define CAMP_IDLE_IO           1        /* 1: children in the Linux idle disk class */
#define CAMP_IO_PAUSE          35       /* /proc/pressure/io "full avg10" above this: one more fork is stopped (SIGSTOP) */
#define CAMP_IO_RESUME         15       /* below this: one stopped fork resumes */
#define CAMP_LIGHT_RSS         (256ull << 20)   /* first estimate of an observation child, then its measured peak */
#define CAMP_HEAVY_RSS         (600ull << 20)   /* same, fork exploration */
#define CAMP_STOP_SECS         30       /* a stop waits this long for the children, then kills them */

/* Native scout: the game recompiled during the campaign, playing from its snapshots. */
#define CAMP_INFER_GAP_SECS    10       /* threshold variant of the static inference (DEEPEEL_INFER_NEW): never closer than this */
#define CAMP_INFER_WITHIN_SECS 300      /* ...and never further when something new was observed */
#define CAMP_SCOUT_AFTER       15       /* seconds of campaign before the first native build, once there is code */
#define CAMP_SCOUT_REGROW    4096       /* bytes of code (and a quarter more than it was built from) that rebuild it... */
#define CAMP_SCOUT_REGROW_SECS 120      /* ...at most this often */
#define CAMP_SCOUT_SECS        60       /* one scout run */
#define CAMP_SCOUT_GRACE       30       /* more than that for its start and its end before it is killed: a loaded machine needs it */
#define CAMP_SCOUT_FILMS_REBUILD 1024   /* DP_SCOUT_FILMS: bytes of code new to the scouts' build before the next one */
#define CAMP_SCOUT_FORKS    "4096"      /* branches one scout run forces at most (M0_FORKS; Saturn) */
#define CAMP_SCOUT_STATES     600       /* snapshots it starts from */
#define CAMP_PRE_RANDOM          2      /* random runs from power-on before the first native build */
#define CAMP_SCOUT_SPARE        1       /* once built, scouts take every worker but N */
#define CAMP_SCOUT_DRY          8       /* passes in a row without new code before the native ones end */
#define CAMP_SCOUT_REBUILD  20000       /* new instructions from the scouts before the game is built again */

/* ---- queues and disk ---- */
#define CAMP_QUEUE_EXPLORE     1500
#define CAMP_QUEUE_BYTES       (384ull << 20)   /* RAM held by an exploration's queued states: the count follows the state size (GB CGB: 680 KiB) */
#define CAMP_QUEUE_MIN         64
#define CAMP_RSS_SAMPLES       4        /* ended children after which the measured peaks replace the first estimates */
#define CAMP_RSS_KEPT          8                /* the peaks a memory estimate is made of */
#define CAMP_RSS_RETRIES       2        /* a child killed over its RSS cap is re-queued this many times, its queue halved each time */
#define CAMP_SNAPSHOT_TASKS    131072   /* snapshot tasks the supervisor can hold (a random and a fork per snapshot) */
#define CAMP_CHILD_RSS_CAP     (1ull << 30)   /* a child above this is killed, its last live coverage is kept */
#define CAMP_LOCAL_MIN_FREE    (8ull << 30)   /* under this the bulk data goes to the overflow disk */
#define CAMP_SHED_FREE         (14ull << 30)  /* under this the child holding the biggest spool is stopped */
#define CAMP_HARD_MIN_FREE     (1ull << 30)   /* under this nothing more is written: clean stop */
#define CAMP_SPOOL_MIN         (2ull << 30)   /* smallest disk spool budget of a child */

/* ---- live window and reports ---- */
#define CAMP_LOG_SECS          15       /* progress line period on stderr */
#define CAMP_PNG_SECS          120      /* coverage PNG refresh */
#define CAMP_TEXT_MS          250       /* the captions under the tiles and the figures under the map change this often */
#define CAMP_WINDOW_MS         33       /* live window refresh period: movie tiles follow their screens at this rate */
#define CAMP_LIVE_FRAME_MS     33       /* a movie child publishes its screen this often (in /dev/shm: memory only, no disk traffic) */
#define CAMP_BLOCK_BYTES       256      /* ROM bytes shown by one square of the live map */

#endif
