// The counters and faults of the test layer (probe.c); the test reaches the loaded layer with dlopen(RTLD_NOLOAD).
#ifndef DP_VK_PROBE_H
#define DP_VK_PROBE_H
#include <stdint.h>
enum {
    DP_PROBE_MEMORY, DP_PROBE_BUFFER, DP_PROBE_IMAGE, DP_PROBE_VIEW, DP_PROBE_OTHER, DP_PROBE_SWAPCHAIN,   // creations
    DP_PROBE_PRESENT, DP_PROBE_STALE, DP_PROBE_LOST, DP_PROBE_DEVICE,   // presents, stale results, refused calls, devices made
    DP_PROBE_ALLOC_NS,   // time spent allocating memory and creating buffers
    DP_PROBE_COUNTS
};
typedef uint64_t (*DpProbeCount)(int which);
typedef void (*DpProbeStale)(int acquires);   // the next `acquires` image acquisitions report an out-of-date swapchain
typedef void (*DpProbeLose)(void);            // submit, present and acquire report a lost device until a new one is made
#endif
