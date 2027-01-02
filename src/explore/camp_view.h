// camp_view.h: the view model of the campaign's window and what is drawn from it.  No SDL here: gui/livewin.c owns
// the window, its events, pads, fullscreen and filters.  Nothing of this runs in a campaign without a window.
#ifndef DP_CAMP_VIEW_H
#define DP_CAMP_VIEW_H
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "live_buffer.h"
#include "stack.h"
#include "../gui/livewin.h"

enum { LOG_LINES = 10 };   // log lines under the map
typedef struct { char path[1100]; unsigned frames; unsigned long size; char emu[48]; uint64_t input; char rom[1100]; } Movie;   // emu: the source emulator, from the TASVideos API; rom: the ROM of another version it was recorded on (empty: ours)
typedef struct { uint8_t *u; size_t n; uint8_t *inf, *prov, *xpo, *jt, *mode, *one, *fill, *win; uint32_t *hit, *dhit; uint64_t revision;
    // where the observed bytes came from, and how many of the new ones ran (code) or were only read (data)
    uint64_t from_load, from_tasks, from_player, from_reports, from_infer, code_new, data_new;
    int guessed;   // n is the file's size: a machine may index less (NES PRG, a copier header); revisable while the union is blank
} Union;   // observed flags, the two suspect classes, what other ROM versions showed (DP_XPOSE_*)
typedef struct { size_t code, data, proven, xcode, xdata, forced, scode, sdata, pad, known, classified; } CovStats;
CovStats camp_union_stats(const Union *un);
typedef struct { uint32_t w, h, total; uint64_t frame; DpLiveBuffer *source; uint32_t *px;
                 unsigned seq; long pid; } LiveFrame;   // the publication `px` holds, and whose it is
int camp_read_tile(Task *t, LiveFrame *lf);   // 1: lf holds a picture; a failed read leaves the last one
void camp_close_screen(Task *t);
void camp_read_phase(Task *t);
double camp_mono_ms(void);
// The state Play would start from for this task: its newest snapshot, else the one it was launched from.
// `why`: set when a newer state was passed over because it was made with another machine.
int camp_task_state(const Task *t, char *out, size_t cap, unsigned long long *frame_out, time_t *when, const char **why);

// The coverage map and its figures are computed in their own thread, from the union.
void camp_map_start(const Union *un);
void camp_map_stop(void);
size_t camp_map_classified(void);   // of the last rendered revision
size_t camp_map_code(void);

typedef struct { const Union *un; const char *name; time_t started; const Stack *stack; const Movie *movies; size_t nmovies;
                 long cap; const char *phase; int busy; } CampGridView;
DpLiveWinStatus camp_view_grid(const CampGridView *v, uint32_t *screen_w, uint32_t *screen_h);
// What the last grid put under the pointer.
typedef struct { int x, y, w, h; const Task *task; } CampTile;
size_t camp_view_tiles(void);
const CampTile *camp_view_tile(size_t i);
int camp_view_play_button(int *x, int *y);   // its top left corner (26 x 16)
int camp_view_map_click(int x, int y);       // pins or releases the square under the click; 0: not on the map
void camp_view_map_page(int step);           // the previous or next square

typedef struct { const LiveFrame *frame; uint64_t last_frame; const char *name, *msg, *phase; int alive, refused, mute; size_t snaps;
                 double emu, ui; unsigned frame_ns; } CampPlayView;
int camp_view_play(const CampPlayView *v);   // -1: no canvas, 0: the window failed, 1: shown
#endif
