// The sound 68000 keeps the MC68000 manual's instruction table (md_m68k_time.h): the Saturn
// 68K is a stock MC68EC000, so the base cost of an opcode and its effective-address time come
// from the manual.  This pins the values quoted in docs/platform/saturn/cpu/SATURN-CHIPS.md.
// The Saturnus oracle does not charge a base cost at all (its m68k.cpp says "currently execute
// too fast"), so it is not used as the reference here.
#include "md_m68k_time.h"
#include <stdio.h>

static int fail;

static void expect(uint16_t op, unsigned want, const char *what)
{
    const unsigned got = md_m68k_cycles(op);
    if (got != want) {
        printf("FAIL: %s: %u cycles, expected %u\n", what, got, want);
        fail = 1;
    }
}

int main(void)
{
    expect(0x4E71, 4, "NOP");
    expect(0x7000, 4, "MOVEQ #0,D0");
    expect(0x3001, 4, "MOVE.W D1,D0");
    expect(0xD041, 4, "ADD.W D1,D0");
    expect(0x0640, 8, "ADDI.W #imm,D0");
    expect(0x6000, 10, "BRA");
    expect(0x6100, 18, "BSR (word displacement)");
    expect(0x4E75, 16, "RTS");
    expect(0x4E90, 16, "JSR (A0)");
    expect(0x4E40, 34, "TRAP #0");
    expect(0x4E50, 16, "LINK A0,#0");
    expect(0xC0C1, 38, "MULU D1,D0 base");
    expect(0x3038, 12, "MOVE.W $1234.w,D0 (absolute short EA)");
    expect(0x4EB9, 20, "JSR $12345678.l");
    puts(fail ? "m68k timing: FAIL" : "m68k timing: ok");
    return fail;
}
