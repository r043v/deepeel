// screencmp: stream round trip, tolerance, runs and verdicts
#include "../src/core/screencmp.h"
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void write_stream(const char *path, int frames, int (*bad)(int)) {
    setenv("DEEPEEL_SCREEN_OUT", path, 1);
    DpScrWriter *w = dp_scr_open_env(); assert(w);
    uint32_t px[16 * 16];
    for (int f = 1; f <= frames; f++) {
        for (int i = 0; i < 256; i++) px[i] = 0x204060;
        if (bad && bad(f)) for (int i = 0; i < 64; i++) px[i] = 0xF0F0F0;   // 25 % of the pixels
        dp_scr_put(w, (uint64_t)f, px, 16, 16);
    }
    dp_scr_close(w);
}
static int never(int f) { (void)f; return 0; }
static int blip(int f) { return f == 5 || f == 40; }
static int run10(int f) { return f >= 20 && f < 30; }
static int tail(int f) { return f >= 90; }
static int cmp(int (*bad)(int), DpScrStats *s) {
    write_stream("screencmp_a.scr", 100, never); write_stream("screencmp_b.scr", 100, bad);
    return dp_scr_compare("screencmp_a.scr", "screencmp_b.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, s);
}
int main(void) {
    DpScrStats s;
    assert(cmp(never, &s) && s.compared == 100 && s.off == 0 && !strcmp(dp_scr_verdict(&s), "match"));
    assert(cmp(blip, &s) && s.off == 2 && s.longest_run == 1 && !strcmp(dp_scr_verdict(&s), "match") && s.first_off == 5);
    assert(cmp(run10, &s) && s.longest_run == 10 && !strcmp(dp_scr_verdict(&s), "transient"));
    assert(cmp(tail, &s) && s.last_frame_off && !strcmp(dp_scr_verdict(&s), "diverged"));
    // palette-invariant: the same picture in other colours matches, a moved edge does not
    {
        uint32_t pa[256], pb[256]; DpScrWriter *w;
        for (int i = 0; i < 256; i++) { pa[i] = i % 16 < 8 ? 0x204060 : 0xE0A020; pb[i] = i % 16 < 8 ? 0x101010 : 0x80F0C0; }
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_a.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pa, 16, 16); dp_scr_close(w);
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_b.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pb, 16, 16); dp_scr_close(w);
        assert(dp_scr_compare("screencmp_a.scr", "screencmp_b.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, &s) && s.off == 0);
        for (int i = 0; i < 256; i++) pb[i] = i % 16 < 12 ? 0x101010 : 0x80F0C0;   // the edge moved four columns
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_b.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pb, 16, 16); dp_scr_close(w);
        assert(dp_scr_compare("screencmp_a.scr", "screencmp_b.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, &s) && s.off == 1);
    }
    // overscan: same width, the taller picture carries extra rows top and bottom (NES 240 against 224): cropped, compared exactly
    {
        uint32_t pa[16 * 16], pb[16 * 24]; DpScrWriter *w;
        for (int i = 0; i < 256; i++) pa[i] = (i / 16) % 4 < 2 ? 0x204060 : 0xE0A020;
        for (int i = 0; i < 16 * 24; i++) pb[i] = 0x000000;
        memcpy(pb + 16 * 4, pa, sizeof pa);                       // 4 extra rows above and below
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_a.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pa, 16, 16); dp_scr_close(w);
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_b.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pb, 16, 24); dp_scr_close(w);
        assert(dp_scr_compare("screencmp_a.scr", "screencmp_b.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, &s) && s.off == 0 && s.size_mismatch == 0);
        assert(dp_scr_compare("screencmp_b.scr", "screencmp_a.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, &s) && s.off == 0 && s.size_mismatch == 0);
        for (int i = 0; i < 256; i++) pb[16 * 4 + i] = i % 16 < 8 ? 0x204060 : 0xE0A020;   // the picture differs: must be seen
        setenv("DEEPEEL_SCREEN_OUT", "screencmp_b.scr", 1); w = dp_scr_open_env(); dp_scr_put(w, 1, pb, 16, 24); dp_scr_close(w);
        assert(dp_scr_compare("screencmp_a.scr", "screencmp_b.scr", DP_SCR_DEFAULT_PCT, DP_SCR_DEFAULT_TOL, &s) && s.off == 1);
    }
    remove("screencmp_a.scr"); remove("screencmp_b.scr");
    return 0;
}
