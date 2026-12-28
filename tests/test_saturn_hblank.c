// VDP2 line timing: HBlank-in (SCU source 2) once per visible line, VCNT follows the line counter.
// The line length follows TVMD.HRESO: 427 dots (1708 cycles) in 320/352 mode, 455 dots (1820) in 640/704.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    int fail = 0;
    Saturn *s = calloc(1, sizeof *s);
    static uint8_t nops[8192];
    for (unsigned i = 0; i < sizeof nops; i += 2) { nops[i] = 0; nops[i + 1] = 9; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, nops, sizeof nops);
    unsigned hblank = 0;
    const unsigned line_cycles = saturn_line_cycles(s);
    for (int line = 0; line < 263; line++) {          // one scanline per tick
        saturn_devices_tick(s, line_cycles);
        if (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 2)) { hblank++; DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 2); }
    }
    if (hblank != 224) { printf("FAIL hblank count %u (want 224)\n", hblank); fail = 1; }
    if (s->state.frame != 1) { printf("FAIL frame %u (want 1)\n", (unsigned)s->state.frame); fail = 1; }
    saturn_devices_tick(s, 3 * line_cycles);
    const unsigned vcnt = (saturn_peek(s, SATURN_VDP2_REGS + 0x0a) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 0x0b);
    if (vcnt != 3) { printf("FAIL vcnt %u (want 3)\n", vcnt); fail = 1; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, 102);                          // dot 25 of line 0: visible dots, HBLANK clear
    // ST-058 table 2.3: in the 320/352 modes HCT9-HCT1 hold the dot and HCT0 is invalid.
    const unsigned hc0 = (saturn_peek(s, SATURN_VDP2_REGS + 8) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 9);
    if (hc0 != 50 || (saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) { printf("FAIL hcnt %u / hblank early\n", hc0); fail = 1; }
    saturn_devices_tick(s, 1500);                         // late in the line: HBLANK set
    if (!(saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) { printf("FAIL hblank late\n"); fail = 1; }
    // In the 640/704 modes HCT9-HCT0 hold the high-resolution dot, two per 320-mode dot.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, SATURN_VDP2_REGS + 1, 2);
    saturn_devices_tick(s, 102);
    const unsigned hchi = (saturn_peek(s, SATURN_VDP2_REGS + 8) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 9);
    if (hchi != 51) { printf("FAIL hi-res hcnt %u (want 51)\n", hchi); fail = 1; }
    // VRES controls both blanking edges. Double density still counts fields.
    for (unsigned mode = 0; mode < 3; ++mode) {
        const unsigned lines = mode ? 240 : 224;
        const unsigned vblank = mode ? 241 : 233;   // VBlank-IN at the end of the bottom border + 1 line
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_poke(s, SATURN_VDP2_REGS + 1, mode == 2 ? 0xd0 : mode << 4);
        for (unsigned line = 1; line <= 263; ++line) {
            DP_SAT_IRQ_PENDING_M(&s->state) = 0;
            saturn_devices_tick(s, saturn_line_cycles(s));
            const unsigned flags = DP_SAT_IRQ_PENDING_M(&s->state) & 5u;
            const unsigned blank = !!(saturn_peek(s, SATURN_VDP2_REGS + 5) & 8);
            if (flags != ((line <= lines ? 4u : 0u) | (line == vblank)) ||
                blank != (line >= vblank && line < 263)) {
                printf("FAIL mode %u line %u IRQ %u blank %u\n", mode, line, flags, blank);
                fail = 1;
                break;
            }
        }
    }
    // HRESO widens the line to 455 dots (1820 cycles) and the visible area to 352 dots: HBLANK starts
    // later than in 320-dot mode, and HCNT counts the wider line (330 dots read as 660).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, SATURN_VDP2_REGS + 1, 1);
    if (saturn_line_cycles(s) != 1820 || saturn_frame_cycles(s) != 478660) {
        printf("FAIL hres line %u frame %u\n", saturn_line_cycles(s), saturn_frame_cycles(s)); fail = 1;
    }
    saturn_devices_tick(s, 330 * 4);
    const unsigned hc352 = (saturn_peek(s, SATURN_VDP2_REGS + 8) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 9);
    if (hc352 != 660 || (saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) {
        printf("FAIL hres hcnt %u / hblank at 330 dots\n", hc352); fail = 1;
    }
    saturn_devices_tick(s, 30 * 4);                       // dot 360: past the 352 visible dots
    if (!(saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) { printf("FAIL hres hblank late\n"); fail = 1; }
    // SCU timers: T0C = 5 -> source 3 once per frame (after VBlank OUT has established the frame
    // count); T1MD = 1 with T1S = 1 -> source 4 every line (ST-097 2.2, ST-210 No. 31: T1S is loaded
    // at H-Blank when the stopped timer starts, 1 count at about 7 MHz).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, saturn_frame_cycles(s));       // settle the Timer 0 count past VBlank OUT
    DP_SAT_IRQ_PENDING_M(&s->state) = 0;
    saturn_poke(s, SATURN_SCU + 0x93, 5);                 // T0C = 5 (big-endian word at +$90)
    saturn_poke(s, SATURN_SCU + 0x97, 1);                 // T1S = 1
    saturn_poke(s, SATURN_SCU + 0x9b, 1);                 // T1MD bit 0
    unsigned t0n = 0, t1n = 0;
    for (int line = 0; line < 263; line++) {
        saturn_devices_tick(s, saturn_line_cycles(s));
        if (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 3)) { t0n++; DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 3); }
        if (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4)) { t1n++; DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 4); }
    }
    saturn_devices_tick(s, 4);                            // the last line's T1S = 1 expires four cycles after HBlank
    if (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4)) t1n++;
    if (t0n != 1 || t1n != 263) { printf("FAIL timers t0=%u t1=%u (want 1, 263)\n", t0n, t1n); fail = 1; }
    // MOV.W @R1,R0 followed by BRA and its NOP slot.
    static const uint8_t poll[] = {0x60, 0x11, 0xaf, 0xfd, 0x00, 0x09};
    for (unsigned through = 0; through < 2; ++through) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_load(s, 0x06004000u, poll, sizeof poll);
        DP_SAT_CPU_M(&s->state).r[1] = (through << 29) | (SATURN_VDP2_REGS + 4);
        // A VDP2 data read performs two 20-cycle B-bus transfers (40) plus
        // the one-state opcode, through either P0/P1 alias; the following
        // BRA and its NOP slot cost two states in Saturnus, three elsewhere
        // (see the independent opcode checks in test_sh2_timing).
        const unsigned read_cycles = 41;
        const unsigned branch_cycles = saturn_sh2_profile() == 1 ? 2 : 3;
        if (!saturn_step(s) || s->state.cycles + s->owed != read_cycles ||
            !saturn_step(s) || s->state.cycles + s->owed != read_cycles + branch_cycles ||
            DP_SAT_CPU_M(&s->state).pc != 0x06004000u) {
            printf("FAIL VDP2 polling cycles (through=%u)\n", through);
            fail = 1;
        }
    }
    free(s);
    puts(fail ? "saturn hblank: FAIL" : "saturn hblank: ok");
    return fail;
}
