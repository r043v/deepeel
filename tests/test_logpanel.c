// test_logpanel.c: the common rolling log buffer and its canvas renderer, headless.
#include "test_util.h"
#include "../src/gui/logpanel.h"
#include <string.h>

static size_t differing_pixels(const DpCanvas *a, const DpCanvas *b) {
    size_t n = (size_t)a->w * a->h, different = 0;
    for (size_t i = 0; i < n; i++) different += a->px[i] != b->px[i];
    return different;
}

static int all_pixels(const DpCanvas *c, uint32_t argb) {
    for (size_t i = 0; i < (size_t)c->w * c->h; i++) if (c->px[i] != argb) return 0;
    return 1;
}

int main(void) {
    char buf[DP_LOG_LINE_MAX];
    dp_log_set_visible(1);
    dp_log_clear();
    CHECK(dp_log_total() == 0);
    CHECK(dp_log_count() == 0);

    // Ring: oldest lines are evicted, total keeps counting, no off-by-one.
    for (int i = 0; i < DP_LOG_CAPACITY + 20; i++) dp_log_addf("line %d", i);
    CHECK(dp_log_total() == DP_LOG_CAPACITY + 20);
    CHECK(dp_log_count() == DP_LOG_CAPACITY);
    CHECK(dp_log_get(0, buf, sizeof buf) && !strcmp(buf, "line 20"));
    CHECK(dp_log_get(DP_LOG_CAPACITY - 1, buf, sizeof buf) && !strcmp(buf, "line 531"));
    CHECK(!dp_log_get(DP_LOG_CAPACITY, buf, sizeof buf));

    // One line keeps only its first line; empty input adds nothing.
    dp_log_clear();
    dp_log_add("hello world\nnext line");
    dp_log_add("");
    CHECK(dp_log_count() == 1);
    CHECK(dp_log_get(0, buf, sizeof buf) && !strcmp(buf, "hello world"));

    // Scrolling stays on historical lines while new ones arrive; follow returns to the tail.
    for (int i = 0; i < 30; i++) dp_log_addf("event %d", i);
    dp_log_follow();
    CHECK(dp_log_offset() == 0);
    dp_log_scroll(5);
    CHECK(dp_log_offset() == 5);
    dp_log_addf("one more");
    CHECK(dp_log_offset() == 6);
    dp_log_scroll(-100);
    CHECK(dp_log_offset() == 0);
    dp_log_scroll(1000);
    CHECK(dp_log_offset() == dp_log_count() - 1);
    dp_log_follow();
    CHECK(dp_log_offset() == 0);

    // Visibility toggle is common state.
    dp_log_set_visible(1);
    dp_log_toggle();
    CHECK(!dp_log_visible());
    dp_log_toggle();
    CHECK(dp_log_visible());

    // Terminal panel rendering on a canvas, and scrolling changes what is drawn.
    dp_log_clear();
    dp_log_set_visible(1);
    for (int i = 0; i < 24; i++) dp_log_addf("start task #%d +%d bytes", i, i);
    DpCanvas *plain = dp_canvas_new(320, 120, 0xff15151au);
    DpCanvas *panel = dp_canvas_new(320, 120, 0xff15151au);
    CHECK(plain && panel);
    int drawn = dp_log_draw(panel, 0, 0, 320, 120);
    CHECK(drawn > 0 && drawn <= 24);
    CHECK(differing_pixels(plain, panel) > 200);
    dp_log_scroll(8);
    DpCanvas *scrolled = dp_canvas_new(320, 120, 0xff15151au);
    CHECK(scrolled);
    CHECK(dp_log_draw(scrolled, 0, 0, 320, 120) > 0);
    CHECK(memcmp(panel->px, scrolled->px, (size_t)panel->w * panel->h * sizeof *panel->px) != 0);

    // Home goes past the first page; once drawn, one step back down must move the view at once.
    dp_log_scroll(DP_LOG_CAPACITY);
    const int rows = dp_log_draw(scrolled, 0, 0, 320, 120);
    CHECK(dp_log_offset() == dp_log_count() - (unsigned)rows);
    dp_log_scroll(-1);
    CHECK(dp_log_offset() == dp_log_count() - (unsigned)rows - 1);
    dp_log_follow();

    // Overlay: hidden or empty leaves the canvas untouched; visible draws at the bottom.
    dp_log_clear();
    dp_log_add("visible line");
    dp_log_set_visible(0);
    dp_canvas_rect(plain, 0, 0, plain->w, plain->h, 0xff15151au);
    dp_log_overlay(plain);
    CHECK(all_pixels(plain, 0xff15151au));
    dp_log_set_visible(1);
    dp_log_overlay(plain);
    CHECK(!all_pixels(plain, 0xff15151au));
    CHECK(plain->px[0] == 0xff15151au);   // the panel overlays the bottom, not the top

    // Tiny rectangles are refused without crashing.
    DpCanvas *tiny = dp_canvas_new(20, 10, 0);
    CHECK(tiny);
    CHECK(dp_log_draw(tiny, 0, 0, 20, 10) == 0);
    dp_log_overlay(tiny);

    dp_canvas_free(tiny);
    dp_canvas_free(scrolled);
    dp_canvas_free(panel);
    dp_canvas_free(plain);
    TEST_DONE("test_logpanel");
}
