// test_emuprofile.c: the data-driven compatibility profiles.  The Gambatte GB/GBC block selects the
// current libgambatte LCD-off frame clock (3), instead of the 2.3.2 core's 4.
#include "test_util.h"
#include <stdlib.h>
#include <string.h>
#include "../src/core/emuprofile.h"

int main(void) {
    setenv("DEEPEEL_COMPAT_DIR", DP_SOURCE_DIR "/profiles/compat", 1);
    unsetenv("DEEPEEL_TAS_OFFCLOCK");
    CHECK_MSG(dp_emu_profile_apply("gb", "Gambatte", 0) > 0, "Gambatte GB profile found");
    CHECK_MSG(getenv("DEEPEEL_TAS_OFFCLOCK") && !strcmp(getenv("DEEPEEL_TAS_OFFCLOCK"), "3"),
              "Gambatte GB frame clock is 3");
    unsetenv("DEEPEEL_TAS_OFFCLOCK");
    CHECK_MSG(dp_emu_profile_apply("gbc", "Gambatte", 0) > 0, "Gambatte GBC profile found");
    CHECK_MSG(getenv("DEEPEEL_TAS_OFFCLOCK") && !strcmp(getenv("DEEPEEL_TAS_OFFCLOCK"), "3"),
              "Gambatte GBC frame clock is 3");
    unsetenv("DEEPEEL_TAS_OFFCLOCK");
    CHECK_MSG(dp_emu_profile_apply("nes", "FCEUX 2.2", 0) > 0, "NES FCEUX profile still found");
    unsetenv("DP_TAS_PAD_SHIFT");
    CHECK_MSG(dp_emu_profile_apply("saturn", "BizHawk 2.2.1", 0) > 0, "Saturn BizHawk 2.2.1 profile found");
    CHECK_MSG(getenv("DP_TAS_PAD_SHIFT") && !strcmp(getenv("DP_TAS_PAD_SHIFT"), "1"),
              "Saturnus 2.2.1 movie input is delayed one frame");
    CHECK_MSG(getenv("DP_TAS_PAD_SHIFT_FROM") && !strcmp(getenv("DP_TAS_PAD_SHIFT_FROM"), "auto"),
              "Saturnus 2.2.1 delay starts automatically at the BIOS hand-off");
    unsetenv("DP_TAS_PAD_SHIFT"); unsetenv("DP_TAS_PAD_SHIFT_FROM");
    CHECK_MSG(dp_emu_profile_find("saturn", "BizHawk 2.4.2") == NULL, "no Saturn profile for another BizHawk");
    unsetenv("DP_MD_GPGX_BUS");
    unsetenv("DP_MD_CLOWN_CLOCK");
    CHECK_MSG(dp_emu_profile_apply("md", "BizHawk 2.9.1", 1) == 0, "aligned capture skips GPGX");
    CHECK_MSG(!getenv("DP_MD_GPGX_BUS"), "no bus override for aligned capture");
    CHECK_MSG(dp_emu_profile_apply("md", "BizHawk 2.9.1", 0) > 0, "MD BizHawk profile found");
    CHECK_MSG(getenv("DP_MD_GPGX_BUS") && !strcmp(getenv("DP_MD_GPGX_BUS"), "1"), "GPGX bus enabled");
    CHECK_MSG(!getenv("DP_MD_CLOWN_CLOCK"), "no global clock override");
    const char *const old_cygne[] = { "BizHawk 1.11.6", "BizHawk 2.1.1", "BizHawk 2.4" };
    const char *const new_cygne[] = { "BizHawk 2.8", "BizHawk 2.10", "BizHawk 2.11" };
    for (int i = 0; i < 3; i++) {
        unsetenv("DP_WS_LEGACY_CYGNE"); unsetenv("DP_WS_EDGE_LINES");
        CHECK_MSG(dp_emu_profile_apply("ws", old_cygne[i], 0) > 0 && getenv("DP_WS_LEGACY_CYGNE"), "Cygne before 2.5");
        unsetenv("DP_WS_LEGACY_CYGNE"); unsetenv("DP_WS_EDGE_LINES");
        CHECK_MSG(dp_emu_profile_apply("ws", new_cygne[i], 0) > 0 && !getenv("DP_WS_LEGACY_CYGNE"), "current Cygne");
    }
    TEST_DONE("test_emuprofile");
}
