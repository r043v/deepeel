// test_platforms.c: the one platform registry holds every fact the generic tools read by name.
// The native chain in particular is data here (native_system), not a list of names in deepeel_cli.c:
// every campaign platform but DOS declares the m0boy system it builds as.
#include "test_util.h"
#include <string.h>
#include "../src/core/platforms.h"

int main(void) {
    int campaign = 0, buildable = 0, dos = 0;
    for (size_t i = 0; i < dp_platform_count(); i++) {
        const DpPlatInfo *p = dp_platform_at(i);
        CHECK(p && p->id);
        CHECK_MSG(dp_platform_find(p->id) == p, "id lookup");
        CHECK_MSG(p->cli[0] != NULL, "every platform names its exploration command");
        if (!p->exts) continue;
        campaign++;
        if (!strcmp(p->id, "dos")) {
            dos++;
            CHECK_MSG(p->native_system == NULL, "DOS has no x86 recompiler");
        } else {
            buildable++;
            CHECK_MSG(p->native_system && *p->native_system, "campaign platform has a native system");
        }
    }
    CHECK_MSG(campaign >= 15, "the whole campaign set is registered");
    CHECK_MSG(buildable == campaign - 1 && dos == 1, "only DOS lacks a native build");
    // Game Boy Color shares the Game Boy machine and its build system; it is an extension alias, not a campaign.
    CHECK(dp_platform_find("gbc") && !strcmp(dp_platform_find("gbc")->native_system, "gameboy"));
    // extension routing used by `desync run --rom` and the campaign
    CHECK(dp_platform_by_ext("game.sfc") == dp_platform_find("snes"));
    CHECK(dp_platform_by_ext("game.ngp") == dp_platform_find("ngp"));
    CHECK(dp_platform_by_ext("game.wsc") == dp_platform_find("ws"));
    CHECK(dp_platform_by_ext("game.gba") == dp_platform_find("gba"));
    CHECK(dp_platform_by_ext("game.gxb") == dp_platform_find("gp32"));
    CHECK(dp_platform_by_ext("game.bin") == NULL);   // ambiguous, never a guess
    TEST_DONE("test_platforms");
}
