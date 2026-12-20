#ifndef DP_TAS_PAD_H
#define DP_TAS_PAD_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int shift;
    int automatic;
    int64_t first;
} DpTasPadTiming;

static inline DpTasPadTiming dp_tas_pad_timing(void)
{
    const char *shift = getenv("DP_TAS_PAD_SHIFT");
    const char *from = getenv("DP_TAS_PAD_SHIFT_FROM");
    const int automatic = from && !strcmp(from, "auto");
    return (DpTasPadTiming){ shift ? atoi(shift) : 0, automatic,
                             from && !automatic ? atoll(from) : 0 };
}

// Input is selected before running the next frame. The BIOS handoff can
// only affect the first sample after the CPU has actually reached the IP.
static inline int64_t dp_tas_pad_index(DpTasPadTiming timing, uint64_t completed, uint64_t entry)
{
    const int64_t next = (int64_t)completed + 1;
    const int active = timing.automatic ? entry && completed >= entry : next >= timing.first;
    return (int64_t)completed - (active ? timing.shift : 0);
}
#endif
