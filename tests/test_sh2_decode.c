// SH-2 decoder completeness: the valid opcode set must be exactly the SH7604 instruction set
// (53 752 of the 65 536 encodings, computed from the manual's bit patterns), and every branch
// with a delay slot must report it.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    int valid = 0, fail = 0;
    for (int op = 0; op < 65536; op++)
        if (saturn_decode((uint16_t)op).kind != SATURN_INVALID) valid++;
    if (valid != 53752) { printf("FAIL: %d valid opcodes, expected 53752\n", valid); fail = 1; }
    static const struct { uint16_t op; int delay; } d[] = {
        { 0xA000, 1 }, { 0xB000, 1 }, { 0x8B00, 0 }, { 0x8F00, 1 }, { 0x400B, 1 }, { 0x402B, 1 },
        { 0x000B, 1 }, { 0x002B, 1 }, { 0x0003, 1 }, { 0x0023, 1 }, { 0x8900, 0 },
    };
    for (unsigned i = 0; i < sizeof d / sizeof *d; i++)
        if (saturn_decode(d[i].op).delay != d[i].delay) {
            printf("FAIL: opcode %04x delay %d expected %d\n", d[i].op, saturn_decode(d[i].op).delay, d[i].delay);
            fail = 1;
        }
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    const uint32_t pc = 0x06004000;
    for (unsigned bt = 0; bt < 2; bt++) {
        for (unsigned alternate = 0; alternate < 2; alternate++) {
            saturn_reset(s, pc, 0x06008000);
            saturn_poke(s, pc, bt ? 0x89 : 0x8b);
            saturn_poke(s, pc + 1, 0x02);
            DP_SAT_CPU_M(&s->state).sr &= ~1u;
            const int taken = bt == alternate;
            if (!saturn_step_branch(s, alternate) || s->state.cycles != (taken ? 3u : 1u) ||
                DP_SAT_CPU_M(&s->state).pc != pc + (taken ? 8u : 2u)) {
                printf("FAIL: branch path or timing for BT=%u alternate=%u\n", bt, alternate);
                fail = 1;
            }
        }
    }
    free(s);
    puts(fail ? "sh2 decode: FAIL" : "sh2 decode: ok (53752 opcodes)");
    return fail;
}
