// Super Nintendo: everything deepeel declares about it: the tooling row (platforms.h), where its
// exploration departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_snes = {
    .id = "snes",
    .movie_platforms = " SNES ",
    .cli = { "snes", "explore" },
    .systems = "SNES",
    .exts = " .sfc .smc .swc ",
    .infer_exts = " .sfc .smc .swc ",
    .native_system = "snes", .scout = DP_SCOUT_EARLY,
    .bundled_reference = 1,
    .timing = 1,
    .batch = 1,
    .resume = 1,
    .boot = 1,
    .compat = 1,
    .apu = 1,
    .own_domains = 1,
    .explore = X_LONG_WAIT,
};
