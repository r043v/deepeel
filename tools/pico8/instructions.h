/* Host-only, per-thread retired user instructions. Never accept multiplexed counts. */
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>

static int counter;
static uint64_t ticks(void) {
    uint64_t sample[3];
    if (read(counter, sample, sizeof sample) != sizeof sample ||
        !sample[2] || sample[1] != sample[2])
        fail("instruction counter unavailable or multiplexed");
    return sample[0];
}

static void start_counter(void) {
    struct perf_event_attr attr = {
        .size = sizeof attr, .type = PERF_TYPE_HARDWARE,
        .config = PERF_COUNT_HW_INSTRUCTIONS, .exclude_kernel = 1,
        .exclude_hv = 1, .pinned = 1,
        .read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING
    };
    counter = syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0);
    if (counter < 0) fail(strerror(errno));
    ticks();
}

#define MEASURE(name, call) do { uint64_t begin = ticks(); call; name = ticks() - begin; } while (0)
#define REPORT() printf("%u %llu %llu %llu\n", frame, game_cost, audio_cost, gc_cost)
