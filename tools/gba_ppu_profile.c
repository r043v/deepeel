/* Link the headless GBA runner with -Wl,--wrap=gba_draw_line.
   Match the CPU time reported by gba_boot, excluding descheduling. */
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "gba_bus.h"

static uint64_t elapsed, lines;

static uint64_t cpu_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return UINT64_C(1000000000) * t.tv_sec + t.tv_nsec;
}

void __real_gba_draw_line(GbaBus *g);

void __wrap_gba_draw_line(GbaBus *g)
{
    uint64_t start = cpu_ns();
    __real_gba_draw_line(g);
    elapsed += cpu_ns() - start;
    ++lines;
}

__attribute__((destructor)) static void report(void)
{
    if (lines)
        fprintf(stderr, "lines=%" PRIu64 " ppu_s=%.6f ms_per_160_lines=%.4f\n",
                lines, elapsed / 1e9, elapsed * 160.0 / lines / 1e6);
}
