// DOS: everything deepeel declares about it: the tooling row (platforms.h), where its
// exploration departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_dos = {
    .id = "dos",
    .cli = { "dos", "explore" },
    .exts = " .exe .com ",
    .infer_exts = " .exe .com ",
    .boot = 1,
    // the program is relocated in RAM: reading the file statically proves nothing
    .explore = { .flags = DP_X_NO_CLOSURE | DP_X_NO_SPEC | DP_X_NO_INFER },
};
