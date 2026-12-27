// The WonderSwan bridge: a fork's program counter, registers, inverted conditions
// and the movie pad.
#include <stdlib.h>
#include <string.h>
#include "../src/core/dpmachine.h"
#include "../src/mach/wsmach.h"
#include "../src/cpu/v30mz/v30mz.h"
#include "../src/core/dpmovie.h"
#include "test_util.h"

// Jcc opcodes 70+n on CF=1 PF=4 ZF=64 SF=128 OF=2048
static int taken(int c, uint16_t f) {
    const int cf = !!(f & 1), pf = !!(f & 4), zf = !!(f & 64), sf = !!(f & 128), of = !!(f & 2048);
    const int base[8] = { of, cf, zf, cf | zf, sf, pf, sf ^ of, zf | (sf ^ of) };
    return base[c >> 1] ^ (c & 1);
}

int main(void) {
    for (int c = 0; c < 16; c++)
        for (int bits = 0; bits < 32; bits++) {
            const uint16_t f = (uint16_t)((bits & 1) | (bits & 2) << 1 | (bits & 4) << 4 | (bits & 8) << 4 | (bits & 16) << 7);
            uint16_t g = f;
            CHECK_MSG(dp_ws_flip_flags(&g, c), "flag condition");
            CHECK_MSG(taken(c, f) != taken(c, g), "condition not inverted");
        }
    static uint8_t rom[0x10000];
    DpWs *d = dp_ws_open(rom, sizeof rom);
    CHECK_MSG(d, "boots");
    const uint32_t targets[] = { 0x00400, 0x12345, 0xF0000, 0xFFFF0 };
    for (int i = 0; i < 4; i++) {
        dp_ws_set_pc(d, targets[i]);
        CHECK_MSG(dp_ws_pc(d) == targets[i], "pc reads back");
    }
    // PUSH 0x0801 (OF, CF); POPF, run from RAM
    static const uint8_t code[] = { 0x68, 0x01, 0x08, 0x9D };
    for (unsigned i = 0; i < sizeof code; i++) dp_ws_poke(d, 0x400 + i, code[i]);
    dp_ws_set_pc(d, 0x400);
    CHECK_MSG(dp_ws_step(d) && dp_ws_step(d), "two steps");
    DpRegState r;
    dp_ws_get_regs(d, &r);
    CHECK_MSG((r.v[DP_V30R_FL] & 0x801) == 0x801, "FL keeps OF");
    dp_ws_close(d);
    // BizHawk's Cygne columns: the other four directions reach the pad too
    const char *path = "test_ws_movie.txt";
    FILE *f = fopen(path, "w");
    CHECK_MSG(f, "movie file");
    if (f) {
        fprintf(f, "[Input]\nLogKey:#P1 X1|P1 X2|P1 X3|P1 X4|P1 Y1|P1 Y2|P1 Y3|P1 Y4|P1 Start|P1 B|P1 A|\n|.2.4.6.8...|\n[/Input]\n");
        fclose(f);
        DpMovie m;
        char err[256] = "";
        const int ok = dp_movie_load("ws", path, &m, err, sizeof err);
        CHECK_MSG(ok, err);
        if (ok) {
            CHECK_MSG(m.frames == 1 && m.masks[0] == (DP_IN_SELECT | DP_IN_Y | DP_IN_X | DP_IN_Z), "X2 X4 Y2 Y4");
            dp_movie_free(&m);
        }
        remove(path);
    }
    TEST_DONE("test_ws_bridge");
}
