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
    .native_system = "snes",
    .wram_base = 0x7E0000,
    .wram_mirror_size = 0x2000,
    .has_wram = 1,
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
