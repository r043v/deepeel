// camp_trace.h: optional JSONL trace of the campaign supervisor and its window, enabled by DEEPEEL_CAMPAIGN_TRACE=FILE.
// One object per line, "t" in milliseconds of the monotonic clock (comparable across processes of the machine).
// Every call is a no-op when the trace is off.
#ifndef DP_CAMP_TRACE_H
#define DP_CAMP_TRACE_H
#include <stddef.h>

int dp_trace_on(void);
double dp_trace_ms(void);   // monotonic milliseconds, also usable with the trace off
// `fmt` gives further members without braces, e.g. "\"uid\":%u"; NULL for none.
__attribute__((format(printf, 2, 3))) void dp_trace(const char *event, const char *fmt, ...);
// {"ev":"span","op":op,"ms":now - start}; spans under `floor_ms` are not written
void dp_trace_span(const char *op, double start, double floor_ms);
// `s` as a JSON string literal (quotes included), truncated to fit
const char *dp_trace_str(const char *s, char *out, size_t cap);
#endif
