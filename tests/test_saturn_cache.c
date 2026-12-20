// SH-2 cache coherence: a write through a cacheable address updates the writer's cached line whatever
// its target. Software that decompresses straight into VDP1 VRAM reads its own output back through the
// cached window; a stale line corrupts the back-references (NiGHTS grass texture).
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "1", 1);
    static Saturn s;
    static const uint8_t code[] = {
        0x60, 0x10,   // mov.b @r1,r0   (fills the line)
        0x21, 0x20,   // mov.b r2,@r1
        0x60, 0x10,   // mov.b @r1,r0   (must see the new byte)
    };
    static const uint32_t targets[] = { 0x06007001u, 0x05c00001u, 0x05e00001u, 0x00200001u };
    int fail = 0;
    for (unsigned t = 0; t < sizeof targets / sizeof *targets; t++) {
        saturn_reset(&s, 0x06004000u, 0x06008000u);
        if (!saturn_load(&s, 0x06004000u, code, sizeof code)) return 1;
        saturn_poke(&s, 0xfffffe92u, 0x01);   // CCR.CE
        saturn_poke(&s, targets[t], 0x11);
        DP_SAT_CPU_M(&s.state).r[1] = targets[t];
        DP_SAT_CPU_M(&s.state).r[2] = 0x5a;
        for (unsigned i = 0; i < 3; i++) if (!saturn_step(&s)) return 1;
        if ((DP_SAT_CPU_M(&s.state).r[0] & 0xffu) != 0x5au) {
            printf("FAIL %08x: read back %02x (want 5a)\n", targets[t], (unsigned)(DP_SAT_CPU_M(&s.state).r[0] & 0xffu));
            fail = 1;
        }
    }
    return fail;
}
