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
DpCanvas *dp_livewin_canvas(int w, int h, uint32_t bg, int play);
DpLiveWinStatus dp_livewin_show(const DpCanvas *c, const char *title);
// the space to compose for: returns 1 when the window has a size imposed by the user or the window manager (resized,
// maximized: compose exactly *w x *h), 0 when the canvas chooses its own size within *w x *h (what the screen offers)
int dp_livewin_area(int *w, int *h);
void dp_livewin_close(void);
size_t dp_livewin_uploads(void);                      // tile pictures sent to the renderer since the start
int dp_livewin_read(uint32_t *argb, int w, int h);    // the canvas as the renderer drew it, before it is shown; 0: none
// Scripted commands (tests and measures), delivered through the same event queue as the user's. Canvas coordinates.
void dp_livewin_resize(int w, int h);
void dp_livewin_push_click(int x, int y);
void dp_livewin_push_key(const char *name);   // an SDL key name: "F5", "Escape"
void dp_livewin_push_close(void);
// The hands-on player: a view of the same window showing one machine's screen at its native size, an arrow strip on each side, and
// the user's keyboard and USB controller as a pad mask (DP_IN_* bits of port 1). Same event pump as the live window.
enum { DP_PLAYWIN_ARROW_W = 24, DP_PLAYWIN_FOOT = 34 };   // width of each arrow strip, in canvas pixels
int dp_playwin_show(const DpCanvas *c, const char *title);   // 0: no window to be had (no display, or SDL missing)
uint32_t dp_playwin_pad(void);        // the buttons held right now
enum { DP_PLAYWIN_BTN_W = 18, DP_PLAYWIN_BTN_H = 12 };   // the three buttons on the right of the footer's first line, left to right: load, save, mute
int dp_playwin_button(void);          // 1 load, 2 save, 3 mute: the one clicked (consumed), 0: none
void dp_play_audio(const int16_t *stereo, unsigned frames, int mute);   // the machine's sound of one frame, in the child (44.1 kHz stereo)
int dp_livewin_click(int *x, int *y);   // the last left click in the main window, in canvas pixels (consumed); 0: none
int dp_livewin_hover(int *x, int *y);   // the pointer over the main window, in canvas pixels; 0: elsewhere
int dp_livewin_step(void);            // -1/+1: the grid selection was moved with the keyboard (consumed); 0: none
int dp_livewin_page(void);   // Page Up/Down in the grid since the last call: -1, 1 or 0
void dp_livewin_point(int x, int y);  // puts the pointer there, as the mouse would: the hover line follows, Return clicks
int dp_playwin_open(void);            // 1: the player window is shown right now (0 once the user closed it)
int dp_playwin_arrow(void);           // -1: the left arrow was clicked, +1: the right one, 0: none (consumed)
void dp_playwin_close(void);
#endif
