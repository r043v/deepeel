#include <stdio.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

static int exercise(SaturnImage *image, unsigned enabled)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 500;
    cfg.probe_ctx_cap = 1;  // One arm, independent of context rearming.
    cfg.max_path_steps = 24;
    cfg.no_sessions = 1;
    cfg.no_event_probes = !enabled;
    cfg.attract_frames = 0;
    cfg.hooks = dp_saturn_hooks();
    DpCoreResult r;
    CHECK(dp_core_explore(m, image->size, &cfg, &r));
    CHECK(r.event_probe_sites == enabled);
    CHECK(r.event_probes == 6 * enabled);
    CHECK(!r.forks);
    for (unsigned value = 0; value < 16; ++value) {
        const int probed = enabled && (value == 0 || value == 8 || value == 4 ||
                                        value == 12 || value == 1 || value == 2);
        unsigned sources = (value == 2 ? DP_SRC_FORK_NATURAL : 0) | (probed ? DP_SRC_PROBE : 0);
        // Check the branch and its delay slot, including unused destinations.
        for (unsigned i = 0x40 + 4 * value; i < 0x44 + 4 * value; ++i) {
            if ((r.flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)) != (sources ? DP_CORE_NATURAL : 0) ||
                (r.src_flags[i] & ((1u << DP_SRC_COUNT) - 1)) != sources) {
                fprintf(stderr, "probe %u offset %02x flags %x sources %x expected %x\n",
                        enabled, i, r.flags[i], r.src_flags[i], sources);
                return 1;
            }
        }
    }
    dp_core_result_free(&r);
    m->close(m);
    return 0;
}

int main(int argc, char **argv)
{
    SaturnImage image;
    char error[256];
    CHECK(argc == 2 && saturn_image_open(&image, argv[1], 0x06004000, 0x06004000, error, sizeof error));
    CHECK(image.size == 0x80);
    CHECK(!exercise(&image, 0));
    CHECK(!exercise(&image, 1));
    saturn_image_close(&image);
    return 0;
}
