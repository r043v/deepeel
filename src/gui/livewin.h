// livewin.h: the one live window of the campaign: it shows a DpCanvas (tiles composed by the caller). Same sink for every
// machine; without SDL2 or a display the calls are harmless no-ops.
#ifndef DP_LIVEWIN_H
#define DP_LIVEWIN_H
#include "canvas.h"
#include <stdint.h>
typedef enum {
    DP_LIVEWIN_SHOWN,
    DP_LIVEWIN_UNAVAILABLE,
    DP_LIVEWIN_CLOSED,
} DpLiveWinStatus;
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title);
// the space to compose for: returns 1 when the window has a size imposed by the user or the window manager (resized,
// maximized: compose exactly *w x *h), 0 when the canvas chooses its own size within *w x *h (what the screen offers)
int dp_livewin_area(int *w, int *h);
void dp_livewin_close(void);
// The hands-on player: a second window showing one machine's screen at its native size, an arrow strip on each side, and
// the user's keyboard and USB controller as a pad mask (DP_IN_* bits of port 1). Same event pump as the live window.
enum { DP_PLAYWIN_ARROW_W = 24 };   // width of each arrow strip, in canvas pixels
int dp_playwin_show(const DpCanvas *c, const char *title);   // 0: no window to be had (no display, or SDL missing)
uint32_t dp_playwin_pad(void);        // the buttons held right now
int dp_playwin_arrow(void);           // -1: the left arrow was clicked, +1: the right one, 0: none (consumed)
void dp_playwin_close(void);
#endif
