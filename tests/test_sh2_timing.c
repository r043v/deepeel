// SH-2 per-instruction timing: the profile's per-operation costs and branch
// states, checked against docs/platform/saturn/cpu/SH2.md.  The default build is the hardware
// profile (SAT_COMPAT_PROFILE=0); the same table drives the three compatibility
// profiles selected at build time.
#include "saturn.h"
#include <stdlib.h>
#include <stdio.h>

static int fail;

static void expect_extra(uint16_t op, unsigned want, const char *what)
{
    const unsigned got = saturn_sh2_extra_cycles(op);
    if (got != want) {
        printf("FAIL: %s: extra %u, expected %u\n", what, got, want);
        fail = 1;
    }
}

static void expect_branch(uint16_t op, int taken, unsigned want, const char *what)
{
    const unsigned got = saturn_sh2_branch_states(op, taken);
    if (got != want) {
        printf("FAIL: %s: %u states, expected %u\n", what, got, want);
        fail = 1;
    }
}

int main(void)
{
    const unsigned profile = saturn_sh2_profile();
    if (profile > 3) { printf("FAIL: unknown profile %u\n", profile); return 1; }
    // Expected values per profile: hardware/0 and Ymir/2 agree on these operations,
    // Saturnus/1 charges one state plus bus, Yabause/3 its explicit per-opcode totals.
    static const unsigned mul_extra[4]  = { 0, 0, 2, 1 };   // hardware/0: charged by the multiplier pipeline, see the step below
    static const unsigned mul_step[4]   = { 2, 0, 2, 1 };
    static const unsigned mac_extra[4]  = { 1, 1, 0, 0 };
    static const unsigned dmul_extra[4] = { 0, 0, 1, 1 };
    static const unsigned tas_extra[4]  = { 3, 0, 3, 3 };
    static const unsigned trapa_extra[4]= { 4, 0, 4, 7 };
    static const unsigned rte_extra[4]  = { 0, 0, 0, 1 };
    static const unsigned bt_taken[4]   = { 3, 1, 3, 4 };
    static const unsigned bt_not[4]     = { 1, 1, 1, 1 };
    static const unsigned bts_taken[4]  = { 3, 2, 3, 4 };
    static const unsigned bts_not[4]    = { 2, 1, 2, 2 };
    static const unsigned bra_states[4] = { 3, 2, 3, 3 };

    printf("SH-2 timing profile %u\n", profile);
    // Arithmetic/logic and moves: the base state only, in every profile.
    expect_extra(0x0009, 0, "NOP");
    expect_extra(0x300C, 0, "ADD Rm,Rn");
    expect_extra(0x6003, 0, "MOV Rm,Rn");
    expect_extra(0x0007, mul_extra[profile], "MUL.L");
    expect_extra(0x300D, dmul_extra[profile], "DMULS.L");
    expect_extra(0x3005, dmul_extra[profile], "DMULU.L");
    expect_extra(0x401B, tas_extra[profile], "TAS.B");
    expect_extra(0xC300, trapa_extra[profile], "TRAPA");
    expect_extra(0x002B, rte_extra[profile], "RTE");
    // The two MAC forms: one state plus their two reads, and one more state in the hardware and Saturnus profiles.
    expect_extra(0x000F, mac_extra[profile], "MAC.L");
    expect_extra(0x400F, mac_extra[profile], "MAC.W");

    expect_branch(0x8900, 1, bt_taken[profile], "BT taken");
    expect_branch(0x8900, 0, bt_not[profile], "BT not taken");
    expect_branch(0x8B00, 1, bt_taken[profile], "BF taken");
    expect_branch(0x8B00, 0, bt_not[profile], "BF not taken");
    expect_branch(0x8D00, 1, bts_taken[profile], "BT/S taken");
    expect_branch(0x8D00, 0, bts_not[profile], "BT/S not taken");
    expect_branch(0x8F00, 1, bts_taken[profile], "BF/S taken");
    expect_branch(0x8F00, 0, bts_not[profile], "BF/S not taken");
    expect_branch(0xA000, 1, bra_states[profile], "BRA");
    expect_branch(0xB000, 1, bra_states[profile], "BSR");
    expect_branch(0x400B, 1, bra_states[profile], "JSR @Rn");
    expect_branch(0x000B, 1, bra_states[profile], "RTS");
    expect_branch(0x002B, 1, bra_states[profile], "RTE");

    // Sanity check through the real step: MUL.L owes its profile extra over NOP,
    // whatever the fetch model charges.
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    uint64_t d[2];
    for (unsigned i = 0; i < 2; i++) {
        saturn_reset(s, 0x06004000, 0x06008000);
        const uint16_t op = i ? 0x0007 : 0x0009;
        saturn_poke(s, 0x06004000, (uint8_t)(op >> 8));
        saturn_poke(s, 0x06004001, (uint8_t)op);
        const uint64_t before = s->state.cycles + s->owed;
        if (!saturn_step(s)) { puts("FAIL: step did not run"); fail = 1; break; }
        d[i] = s->state.cycles + s->owed - before;
    }
    if (d[1] - d[0] != mul_step[profile]) {
        printf("FAIL: MUL.L step costs %llu more than NOP, expected %u\n",
               (unsigned long long)(d[1] - d[0]), mul_step[profile]);
        fail = 1;
    }
    free(s);
    puts(fail ? "sh2 timing: FAIL" : "sh2 timing: ok");
    return fail;
}
