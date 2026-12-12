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
    TEST_DONE("test_emuprofile");
}
