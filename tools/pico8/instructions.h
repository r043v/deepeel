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
#ifdef P8_COUNT_PHASES
static int active;
static uint64_t since;
static unsigned long long costs[3];
void phase_begin(int id) {
    if (active) fail("nested callback");
    active = id;
    since = ticks();
}
void phase_end(void) {
    if (active) costs[active] += ticks() - since;
    active = 0;
}
#define REPORT() do { \
    if (active) fail("unfinished callback"); \
    printf("%u %llu %llu %llu %llu %llu\n", frame, game_cost, audio_cost, gc_cost, costs[1], costs[2]); \
    costs[1] = costs[2] = 0; \
} while (0)
#else
#define REPORT() printf("%u %llu %llu %llu\n", frame, game_cost, audio_cost, gc_cost)
#endif
