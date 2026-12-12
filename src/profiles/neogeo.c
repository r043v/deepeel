// Neo Geo: everything deepeel declares about it: the tooling row (platforms.h), where its
// exploration departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_neogeo = {
    .id = "neogeo",
    .movie_platforms = " Arcade NeoGeo NEO ",
    .cli = { "neogeo", "explore" },
    .systems = "Arcade",
    .exts = " .zip ",
    .native_system = "neogeo",
    .wram_base = 0x100000,
    .has_wram = 1,
    .own_domains = 1,
};
