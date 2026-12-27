// logpanel.h: the common rolling log of the live window.  One ring buffer and one
// renderer for every mode of the window: the campaign feeds it, the window keys
// toggle the panel and scroll it, and a canvas shows the last lines like a terminal.
#ifndef DP_LOGPANEL_H
#define DP_LOGPANEL_H
#include "canvas.h"
#include <stddef.h>

enum {
    DP_LOG_CAPACITY = 512,    // stored lines (oldest evicted first)
    DP_LOG_LINE_MAX = 240,    // bytes kept per line
};

void dp_log_clear(void);
void dp_log_add(const char *line);                  // strip at the first newline, truncate silently
void dp_log_addf(const char *fmt, ...)              // printf-style one line
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
unsigned long long dp_log_total(void);              // appended since clear, evicted lines included
unsigned dp_log_count(void);                        // lines still in the ring
int dp_log_get(unsigned index, char *out, size_t cap);   // index 0: oldest stored line; 1: found

// Common view state.  The panel follows the newest line while offset is 0.
void dp_log_set_visible(int visible);
int dp_log_visible(void);
void dp_log_toggle(void);
void dp_log_scroll(int delta);                      // positive: older lines (up), negative: newer
void dp_log_follow(void);                           // back to the newest line
unsigned dp_log_offset(void);                       // lines scrolled up from the newest

// Draw the terminal panel in the (x,y,w,h) rectangle of a canvas; returns lines drawn.
int dp_log_draw(DpCanvas *c, int x, int y, int w, int h);
// Draw the panel over the bottom of a canvas when visible and non-empty.
void dp_log_overlay(DpCanvas *c);
#endif
