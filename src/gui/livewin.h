// livewin.h: the one live window of the campaign: it shows a DpCanvas (tiles composed by the caller). Same sink for every
// machine; without SDL2 or a display the calls are harmless no-ops.
#ifndef DP_LIVEWIN_H
#define DP_LIVEWIN_H
#include "canvas.h"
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
#endif
