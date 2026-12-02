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
    remove("screencmp_a.scr"); remove("screencmp_b.scr");
    return 0;
}
