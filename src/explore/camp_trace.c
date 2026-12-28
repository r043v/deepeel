#include "camp_trace.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int fd = -1;

static void open_trace(void) {
    const char *path = getenv("DEEPEEL_CAMPAIGN_TRACE");
    if (path && *path) fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
}
int dp_trace_on(void) { pthread_once(&once, open_trace); return fd >= 0; }
double dp_trace_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6;
}
// One write per line: O_APPEND keeps lines of several threads and processes whole.
void dp_trace(const char *event, const char *fmt, ...) {
    if (!dp_trace_on()) return;
    char line[2048];
    int n = snprintf(line, sizeof line, "{\"t\":%.3f,\"ev\":\"%s\"", dp_trace_ms(), event);
    if (n < 0 || n >= (int)sizeof line - 3) return;
    if (fmt) {
        line[n++] = ',';
        va_list a;
        va_start(a, fmt);
        int m = vsnprintf(line + n, sizeof line - (size_t)n - 2, fmt, a);
        va_end(a);
        if (m < 0 || m >= (int)sizeof line - n - 2) return;   // never a truncated line
        n += m;
    }
    line[n++] = '}';
    line[n++] = '\n';
    if (write(fd, line, (size_t)n) != n) return;
}
void dp_trace_span(const char *op, double start, double floor_ms) {
    if (!dp_trace_on()) return;
    const double ms = dp_trace_ms() - start;
    if (ms >= floor_ms) dp_trace("span", "\"op\":\"%s\",\"ms\":%.3f", op, ms);
}
const char *dp_trace_str(const char *s, char *out, size_t cap) {
    size_t n = 0;
    if (cap < 3) return "\"\"";
    out[n++] = '"';
    for (; *s && n + 8 < cap; s++) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = (char)c; }
        else if (c < 0x20) n += (size_t)snprintf(out + n, cap - n, "\\u%04x", c);
        else out[n++] = (char)c;
    }
    out[n++] = '"';
    out[n] = 0;
    return out;
}
