#include <stdio.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(int argc, char **argv)
{
    SaturnImage image;
    char error[256];
    CHECK(argc == 2);
    CHECK(saturn_image_open(&image, argv[1], 0x06004000, 0x06004000, error, sizeof error));
    DpMachine *m = dp_machine_saturn(&image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 1000;
    cfg.no_sessions = 1;
    cfg.attract_frames = 0;
    DpCoreResult r;
    CHECK(dp_core_explore(m, image.size, &cfg, &r));
    CHECK(r.forks == 1);
    // Check both bytes of each instruction. Closure can also mark either
    // arm static, but must never substitute for execution on that arm.
    CHECK(image.size == 20);
    const unsigned natural = DP_CORE_NATURAL, forced = DP_CORE_FORCED;
    const unsigned expected[] = {
        natural, natural | forced, natural | forced, // CLRT, BF/S, slot
        forced, forced, 0, 0, 0,                    // fallthrough, then gap
        natural, natural                            // taken
    };
    for (unsigned i = 0; i < image.size; ++i) {
        const unsigned status = expected[i / 2];
        const unsigned sources = ((status & natural) ? DP_SRC_FORK_NATURAL : 0) |
                                 ((status & forced) ? DP_SRC_FORK_FORCED : 0);
        // Higher bits hold internal state, outside the source catalogue.
        if ((r.flags[i] & (natural | forced)) != status ||
            (r.src_flags[i] & ((1u << DP_SRC_COUNT) - 1)) != sources) {
            fprintf(stderr, "offset %02x: flags=%x sources=%x, expected execution=%x sources=%x\n",
                    i, r.flags[i], r.src_flags[i], status, sources);
            return 1;
        }
    }
    dp_core_result_free(&r);
    m->close(m);
    saturn_image_close(&image);
    return 0;
}
