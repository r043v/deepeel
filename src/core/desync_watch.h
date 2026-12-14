// desync_watch.h: the live watch (m0boy window next to a reference emulator's screen) shared by every platform.
#ifndef DP_DESYNC_WATCH_H
#define DP_DESYNC_WATCH_H
#include "dputil.h"
#include <stdio.h>
#include <sys/types.h>

typedef struct {
    double fps;                 // < 0: DP_WATCH_FPS or 60; 0 = uncapped
    int mapwin, stop_on_diverge;
    const char *flight_dir;     // NULL: output/watch/flight-<tag>-<stamp>
    long flight_mb, flight_disk_every;   // < 0: explorer default
    double diverge_pct;         // < 0: explorer default
    const char *tag;            // names the default flight directory
} WatchOpts;

// appends the window / flight-recorder options of the explorer to its command line; creates the flight directory
int dp_watch_candidate_args(Strv *cmd, const WatchOpts *w);
// the reference-feed mapping every watch uses; creates it in `path` (zeroed, magic set)
void *dp_watch_feed_open(const char *path);
// SNES references that screenshot frame-N.png into `dir` (lsnes under wine+Xvfb, the Snes9x harness): decodes each PNG once
// the candidate (m0boy) has reached it and publishes it on the feed.  Returns the candidate's exit status, -1 on a failure (du_err set).
int dp_watch_pump_png(pid_t reference, pid_t candidate, const char *dir, void *feed, long total);
// the lsnes script that screenshots every frame and follows the feed's leader (prefixed with `local last_frame = N`)
extern const char DP_LSNES_WATCH_LUA[];
// summarises the FLIGHT-DUMP screen divergences found in a candidate's log (one line each, then a verdict); returns their count
int dp_watch_verdict(const char *log, FILE *out);
// stops a reference (its whole process group) and the candidate, and reaps both
void dp_watch_reap(pid_t reference, pid_t candidate);
// BizHawk reference tile(s) for the non-SNES systems (md pce nes sms ngp): the movie's input masks drive bizhawk_dsy under mono
// while m0boy replays the same movie; the tiles advance in lockstep.  `prefix` is the candidate command up to and including the ROM.
typedef struct { const char *system, *rom, *movie; const Strv *prefix; long frames; int third, reference_only; const char *lr_core, *reference_cmd, *bios; } WatchBizhawk;   // lr_core: a libretro core (.so) replaces BizHawk as the reference
int dp_watch_bizhawk(const WatchBizhawk *b, const WatchOpts *w);
#endif
