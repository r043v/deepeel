// VDP2 line timing: HBlank-in (SCU source 2) once per visible line, VCNT follows the line counter.
#include "saturn.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    int fail = 0;
    Saturn *s = calloc(1, sizeof *s);
    static uint8_t nops[8192];
    for (unsigned i = 0; i < sizeof nops; i += 2) { nops[i] = 0; nops[i + 1] = 9; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, nops, sizeof nops);
    unsigned hblank = 0;
    for (int line = 0; line < 263; line++) {          // one scanline (1716 cycles) per tick
        saturn_devices_tick(s, 1716);
        if (s->state.irq_pending & (1u << 2)) { hblank++; s->state.irq_pending &= ~(1u << 2); }
    }
    if (hblank != 224) { printf("FAIL hblank count %u (want 224)\n", hblank); fail = 1; }
    if (s->state.frame != 1) { printf("FAIL frame %u (want 1)\n", (unsigned)s->state.frame); fail = 1; }
    saturn_devices_tick(s, 3 * 1716);
    const unsigned vcnt = (saturn_peek(s, SATURN_VDP2_REGS + 0x0a) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 0x0b);
    if (vcnt != 3) { printf("FAIL vcnt %u (want 3)\n", vcnt); fail = 1; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, 100);                          // early in line 0: visible dots, HBLANK clear
    const unsigned hc0 = (saturn_peek(s, SATURN_VDP2_REGS + 8) << 8) | saturn_peek(s, SATURN_VDP2_REGS + 9);
    if (hc0 != 24 || (saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) { printf("FAIL hcnt %u / hblank early\n", hc0); fail = 1; }
    saturn_devices_tick(s, 1500);                         // late in the line: HBLANK set
    if (!(saturn_peek(s, SATURN_VDP2_REGS + 5) & 4)) { printf("FAIL hblank late\n"); fail = 1; }
    // VRES controls both blanking edges. Double density still counts fields.
    for (unsigned mode = 0; mode < 3; ++mode) {
        const unsigned lines = mode ? 240 : 224;
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_poke(s, SATURN_VDP2_REGS + 1, mode == 2 ? 0xd0 : mode << 4);
        for (unsigned line = 1; line <= 263; ++line) {
            s->state.irq_pending = 0;
            saturn_devices_tick(s, 1716);
            const unsigned flags = s->state.irq_pending & 5u;
            const unsigned blank = !!(saturn_peek(s, SATURN_VDP2_REGS + 5) & 8);
            if (flags != ((line <= lines ? 4u : 0u) | (line == lines)) ||
                blank != (line >= lines && line < 263)) {
                printf("FAIL mode %u line %u IRQ %u blank %u\n", mode, line, flags, blank);
                fail = 1;
                break;
            }
        }
    }
    // SCU timers: T0C = 5 -> source 3 once per frame on line 5; T1MD = 1 -> source 4 every line
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, SATURN_SCU + 0x93, 5);                 // T0C = 5 (big-endian word at +$90)
    saturn_poke(s, SATURN_SCU + 0x9b, 1);                 // T1MD bit 0
    unsigned t0n = 0, t1n = 0;
    for (int line = 0; line < 263; line++) {
        saturn_devices_tick(s, 1716);
        if (s->state.irq_pending & (1u << 3)) { t0n++; s->state.irq_pending &= ~(1u << 3); }
        if (s->state.irq_pending & (1u << 4)) { t1n++; s->state.irq_pending &= ~(1u << 4); }
    }
    if (t0n != 1 || t1n != 263) { printf("FAIL timers t0=%u t1=%u (want 1, 263)\n", t0n, t1n); fail = 1; }
    // MOV.W @R1,R0 followed by BRA and its NOP slot.
    static const uint8_t poll[] = {0x60, 0x11, 0xaf, 0xfd, 0x00, 0x09};
    for (unsigned through = 0; through < 2; ++through) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_load(s, 0x06004000u, poll, sizeof poll);
        s->state.cpu.r[1] = (through << 29) | (SATURN_VDP2_REGS + 4);
        const unsigned read_cycles = through ? 20 : 1;
        if (!saturn_step(s) || s->state.cycles + s->owed != read_cycles ||
            !saturn_step(s) || s->state.cycles + s->owed != read_cycles + 3 ||
            s->state.cpu.pc != 0x06004000u) {
            printf("FAIL VDP2 polling cycles (through=%u)\n", through);
            fail = 1;
        }
    }
    free(s);
    puts(fail ? "saturn hblank: FAIL" : "saturn hblank: ok");
    return fail;
}
