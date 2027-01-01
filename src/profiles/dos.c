// DOS: everything deepeel declares about it: the tooling row (platforms.h), where its
// exploration departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_dos = {
    .id = "dos",
    .cli = { "dos", "explore" },
    .exts = " .exe .com ",
    .infer_exts = " .exe .com ",
    // m0boy has a DOS runtime but no x86 recompiler: no native system
    .native_system = NULL,
    .boot = 1,
    // static closure walks the relocated program through the machine view (the live loader knows the MZ/COM
    // addresses); speculative disassembly and guessing stay off
    .explore = { .flags = DP_X_NO_SPEC | DP_X_NO_INFER },
};
