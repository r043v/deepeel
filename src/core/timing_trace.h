#ifndef DP_TIMING_TRACE_H
#define DP_TIMING_TRACE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// A single replay owns the stream. Frame numbers are the DSY2 boundary
// reached during this video frame. Clocks are signed offsets from scanline start.
typedef struct {
    FILE *file;
    uint32_t first, last;
    int initialized;
} DpTimingTrace;

static inline void dp_timing_init(DpTimingTrace *trace) {
    if (trace->initialized) return;
    trace->initialized = 1;
    const char *path = getenv("DEEPEEL_DSY_TIMING_TRACE");
    if (!path) return;
    const char *first = getenv("DEEPEEL_DSY_FROM");
    const char *last = getenv("DEEPEEL_DSY_FRAMES");
    trace->first = first ? (uint32_t)strtoul(first, NULL, 10) : 1;
    trace->last = last ? (uint32_t)strtoul(last, NULL, 10) : UINT32_MAX;
    trace->file = fopen(path, "w");
    if (!trace->file) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fprintf(trace->file, "frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
}

static inline void dp_timing_write(DpTimingTrace *trace, uint32_t frame, unsigned line,
                                   const char *unit, int32_t clock, int32_t aux,
                                   uint32_t pc, int op, unsigned a, unsigned x,
                                   unsigned y, unsigned sp, const uint8_t *ports,
                                   const char *state) {
    if (!trace->file || frame < trace->first || frame > trace->last) return;
    if (fprintf(trace->file, "%u\t%u\t%s\t%d\t%d\t%06x\t%d\t%x\t%x\t%x\t%x\t%02x\t%02x\t%02x\t%02x\t%s\n",
                frame, line, unit, clock, aux, pc, op, a, x, y, sp,
                ports[0], ports[1], ports[2], ports[3], state) < 0) {
        perror("timing trace");
        exit(EXIT_FAILURE);
    }
}

#endif
