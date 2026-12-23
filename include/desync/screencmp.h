// screencmp.h: screen-stream capture and tolerant screen comparison between two cores (desync run).
// A byte difference in RAM does not by itself mean a desync: what counts is whether the game screen
// differs.  Each side (the candidate via DEEPEEL_SCREEN_OUT, BizHawk's bizhawk_dsy via the same variable)
// appends its frames to a DSC1 stream; dp_scr_compare joins two streams by frame number and measures the
// share of pixels that differ by more than a per-channel tolerance, per frame and in aggregate.
//
// DSC1: "DSC1", then records { u32 frame, u16 w, u16 h, w*h RGB565 little-endian }.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "dsy4/writer.h"

#define DP_SCR_DEFAULT_PCT 5.0       // a frame is "off" when at least this share of its pixels differ
#define DP_SCR_DEFAULT_TOL 16        // per-channel RGB difference tolerated before a pixel counts
#define DP_SCR_TRANSIENT_RUN 3       // fewer consecutive off frames than this: noise (green)
// sides of different sizes (a scaled LCD panel against a native-size oracle) are compared on a coarse grid of block means:
// point sampling and averaging differ on every edge, so pixel-exact comparison would flag identical scenes
// (only a core that has no native picture falls back to this: the NES core renders the native 256x240 picture while watched)
// Equal-size pictures are compared up to a colour renaming (DEEPEEL_SCREEN_REMAP=0 turns that off): cores of one platform
// show the same colour index with different RGB (the NES palette), which is not a desync.
#define DP_SCR_COARSE_W 16
#define DP_SCR_COARSE_H 12
#define DP_SCR_COARSE_TOL 32
#define DP_SCR_SUSTAINED_RUN 30      // at least this many consecutive off frames: a real divergence (red)

typedef struct DpScrWriter DpScrWriter;
// DEEPEEL_SCREEN_OUT=<file> and DEEPEEL_SCREEN_EVERY=<n> (default 1) configure a producer; NULL when not requested
DpScrWriter *dp_scr_open_env(void);
int  dp_scr_wants(const DpScrWriter *w, uint64_t frame);   // true when this frame is to be written
void dp_scr_put(DpScrWriter *w, uint64_t frame, const uint32_t *px, int width, int height);   // px: 0x00RRGGBB
void dp_scr_close(DpScrWriter *w);

typedef struct DpScrStats {
    uint32_t compared;           // frames present in both streams
    uint32_t off;                // frames at or over the threshold
    uint32_t longest_run;        // longest run of consecutive compared frames that are off
    uint32_t first_off;          // first off frame (0: none)
    uint32_t max_frame;          // frame of the largest difference
    uint32_t last_frame_off;     // 1 when the last compared frame is off
    uint32_t size_mismatch;      // frames whose two sides differ in size (both reduced by box averaging to a coarse grid of at most DP_SCR_COARSE_W x DP_SCR_COARSE_H)
    double   mean_pct, max_pct, threshold_pct;
    uint8_t  tol;
} DpScrStats;

// 0 when a stream cannot be read, else 1; frames are joined by number
int dp_scr_compare(const char *path_a, const char *path_b, double threshold_pct, uint8_t tol, DpScrStats *out);
// "match" (green): no run of DP_SCR_TRANSIENT_RUN off frames and the screen ends equal; "transient" (orange): off frames
// that heal; "diverged" (red): a run of DP_SCR_SUSTAINED_RUN off frames, or still off at the end
const char *dp_scr_verdict(const DpScrStats *s);

// Share (percent) of pixels differing by more than `tol` on a channel.  Pictures that differ by a border are compared on their centred
// common region, other geometries are resampled.  The outputs may be NULL.
double dp_flight_compare_screens(const uint32_t *a, int aw, int ah, const uint32_t *b, int bw, int bh,
                                 uint8_t tol, uint32_t *diff_px, uint32_t *total_px, double *mae);
