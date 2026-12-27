#include "logpanel.h"
#include <ctype.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static struct {
    pthread_mutex_t mu;
    char line[DP_LOG_CAPACITY][DP_LOG_LINE_MAX];
    unsigned long long total;   // lines appended since clear
    unsigned offset;            // lines scrolled up from the newest (0: follow)
    int visible;
} g_log = { .mu = PTHREAD_MUTEX_INITIALIZER, .visible = 0 };

static void lock(void) { pthread_mutex_lock(&g_log.mu); }
static void unlock(void) { pthread_mutex_unlock(&g_log.mu); }

void dp_log_clear(void) {
    lock();
    memset(g_log.line, 0, sizeof g_log.line);
    g_log.total = 0;
    g_log.offset = 0;
    unlock();
}

void dp_log_add(const char *raw) {
    if (!raw) return;
    char line[DP_LOG_LINE_MAX];
    size_t n = strcspn(raw, "\r\n");
    if (n >= sizeof line) n = sizeof line - 1;
    memcpy(line, raw, n);
    line[n] = 0;
    if (!line[0]) return;
    lock();
    memcpy(g_log.line[g_log.total % DP_LOG_CAPACITY], line, n + 1);
    g_log.total++;
    if (g_log.offset > 0) {   // a scrolled view stays on its historical lines
        g_log.offset++;
        unsigned max = g_log.total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY - 1u : (unsigned)g_log.total - 1u;
        if (g_log.offset > max) g_log.offset = max;
    }
    unlock();
}

void dp_log_addf(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    dp_log_add(line);
}

unsigned long long dp_log_total(void) {
    lock();
    unsigned long long total = g_log.total;
    unlock();
    return total;
}

unsigned dp_log_count(void) {
    lock();
    unsigned count = g_log.total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY : (unsigned)g_log.total;
    unlock();
    return count;
}

int dp_log_get(unsigned index, char *out, size_t cap) {
    if (!out || !cap) return 0;
    lock();
    unsigned count = g_log.total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY : (unsigned)g_log.total;
    int found = index < count;
    if (found) {
        unsigned long long first = g_log.total - count;
        snprintf(out, cap, "%s", g_log.line[(first + index) % DP_LOG_CAPACITY]);
    }
    unlock();
    return found;
}

void dp_log_set_visible(int visible) {
    lock();
    g_log.visible = visible != 0;
    unlock();
}

int dp_log_visible(void) {
    lock();
    int visible = g_log.visible;
    unlock();
    return visible;
}

void dp_log_toggle(void) { dp_log_set_visible(!dp_log_visible()); }

void dp_log_scroll(int delta) {
    lock();
    unsigned count = g_log.total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY : (unsigned)g_log.total;
    unsigned max = count > 1 ? count - 1 : 0;
    if (delta >= 0) {
        unsigned step = (unsigned)delta;
        g_log.offset = g_log.offset + step > max ? max : g_log.offset + step;
    } else {
        unsigned step = (unsigned)(-(long)delta);
        g_log.offset = step >= g_log.offset ? 0 : g_log.offset - step;
    }
    unlock();
}

void dp_log_follow(void) {
    lock();
    g_log.offset = 0;
    unlock();
}

unsigned dp_log_offset(void) {
    lock();
    unsigned offset = g_log.offset;
    unlock();
    return offset;
}

static int contains_ci(const char *s, const char *needle) {
    size_t n = strlen(needle);
    for (; *s; s++) {
        size_t i = 0;
        while (i < n && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

static uint32_t line_color(const char *s) {
    static const char *const bad[] = { "fail", "error", "cannot", "invalid", "incomplete", "interrupted",
                                       "stagnation", "killed", "refused", "out of memory", "deadline" };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) if (contains_ci(s, bad[i])) return 0xffff8080u;
    if (contains_ci(s, "native scout ready") || contains_ci(s, "published static")) return 0xff80e090u;
    if (contains_ci(s, "building") || contains_ci(s, "scout")) return 0xffc8d0ffu;
    return 0xffc8c8d0u;
}

int dp_log_draw(DpCanvas *c, int x, int y, int w, int h) {
    if (!c || w < 40 || h < 24) return 0;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > c->w) w = c->w - x;
    if (y + h > c->h) h = c->h - y;
    const int pad = 4, line_h = 10, head_h = 12;
    if (w < 40 || h < pad * 2 + head_h + line_h) return 0;
    int rows = (h - pad * 2 - head_h) / line_h;
    if (rows > 64) rows = 64;
    if (rows < 1) return 0;
    int maxc = (w - 2 * pad) / 6;
    if (maxc < 1) return 0;

    char shown[64][DP_LOG_LINE_MAX];
    unsigned long long total, first = 0, end = 0;
    unsigned count, offset;
    int n = 0;
    lock();
    total = g_log.total;
    count = total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY : (unsigned)total;
    offset = g_log.offset;
    unsigned max_off = count > (unsigned)rows ? count - (unsigned)rows : 0;
    if (offset > max_off) g_log.offset = offset = max_off;   // only this side knows the rows: no dead scroll past the top
    unsigned long long oldest = total - count;
    if (count) {
        end = total - offset;
        if (end <= oldest) end = oldest + 1;
        first = end > (unsigned long long)rows ? end - rows : 0;
        if (first < oldest) first = oldest;
        n = (int)(end - first);
        for (int i = 0; i < n; i++) {
            unsigned slot = (unsigned)((first + (unsigned long long)i) % DP_LOG_CAPACITY);
            snprintf(shown[i], sizeof shown[i], "%s", g_log.line[slot]);
        }
    }
    unlock();

    dp_canvas_rect(c, x, y, w, h, 0xff08080cu);
    dp_canvas_frame(c, x, y, w, h, 1, 0xff566070u);
    char head[192];
    if (n)
        snprintf(head, sizeof head, "LOG %llu lines  [%llu-%llu]  %s  F8 hide  PgUp/PgDn/End",
                 total, first + 1, end, offset ? "SCROLL" : "FOLLOW");
    else
        snprintf(head, sizeof head, "LOG %llu lines  F8 hide", total);
    if ((int)strlen(head) > maxc) head[maxc] = 0;
    dp_canvas_text(c, x + pad, y + pad, head, 1, 0xff96c8ffu);
    dp_canvas_rect(c, x + pad, y + pad + 9, w - 2 * pad, 1, 0xff303840u);
    const int top = y + pad + head_h;
    for (int i = 0; i < n; i++) {
        char line[DP_LOG_LINE_MAX];
        memcpy(line, shown[i], sizeof line);
        line[DP_LOG_LINE_MAX - 1] = 0;
        if ((int)strlen(line) > maxc) line[maxc] = 0;
        int ty = top + (rows - n + i) * line_h;
        dp_canvas_text(c, x + pad, ty, line, 1, line_color(line));
    }
    return n;
}

void dp_log_overlay(DpCanvas *c) {
    if (!c) return;
    lock();
    int visible = g_log.visible;
    unsigned count = g_log.total > DP_LOG_CAPACITY ? DP_LOG_CAPACITY : (unsigned)g_log.total;
    unlock();
    if (!visible || !count) return;
    int margin = c->w >= 200 ? 8 : 2;
    int rows = c->h / 24;
    if (rows < 8) rows = 8;
    if (rows > 18) rows = 18;
    int h = 4 + 12 + rows * 10 + 4;
    if (h > c->h - 2 * margin) h = c->h - 2 * margin;
    int w = c->w - 2 * margin;
    if (w < 40 || h < 24) return;
    dp_log_draw(c, margin, c->h - margin - h, w, h);
}
