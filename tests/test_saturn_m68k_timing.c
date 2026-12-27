// The sound 68000 keeps the MC68000 manual's instruction table (md_m68k_time.h): the Saturn
// 68K is a stock MC68EC000, so the base cost of an opcode and its effective-address time come
// from the manual.  This pins the values quoted in docs/platform/saturn/cpu/SATURN-CHIPS.md.
// The Saturnus oracle does not charge a base cost at all (its m68k.cpp says "currently execute
// too fast"), so it is not used as the reference here.
#include "md_m68k_time.h"
#include "saturn.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <string.h>

static int fail;

static void expect(uint16_t op, unsigned want, const char *what)
{
    const unsigned got = md_m68k_cycles(op);
    if (got != want) {
        printf("FAIL: %s: %u cycles, expected %u\n", what, got, want);
        fail = 1;
    }
}

static void put32(uint8_t *ram, unsigned addr, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        ram[addr + i] = (uint8_t)(value >> (24 - 8 * i));
}

static void exception(uint16_t op, unsigned vector)
{
    static Saturn s;
    memset(&s, 0, sizeof s);
    uint8_t *ram = s.state.sound;
    put32(ram, 0, 0x7fff0);
    put32(ram, 4, 0x1234);
    for (unsigned v = 4; v <= 11; ++v) {
        if (v > 4 && v < 10) continue;
        put32(ram, 4 * v, 0x2000 + 8 * v);
        put32(ram, 0x2000 + 8 * v, 0x4e722700); // STOP #$2700
    }
    put32(ram, 0x1234, (uint32_t)op << 16);
    saturn_snd_command(&s, 1);

    // With one-cycle slices, three master cycles start exactly one instruction.
    saturn_snd_tick(&s, 3);
    // Base exception time plus two wait cycles per word (opcode and vector).
    const unsigned exception_cycles = 34 + 3 * 2;
    const uint8_t frame[] = {0x27, 0, 0, 0, 0x12, 0x34};
    if (s.state.snd.pc != 0x2000 + 8 * vector || s.state.snd.a[7] != 0x7ffea ||
        memcmp(ram + 0x7ffea, frame, sizeof frame) || s.state.snd.sample_acc != exception_cycles ||
        s.state.scsp[0x419] != 0) {
        printf("FAIL: %04x vector %u PC=%x SP=%x cycles=%u\n", op, vector,
               s.state.snd.pc, s.state.snd.a[7], s.state.snd.sample_acc);
        fail = 1;
        return;
    }
    // 610 master cycles total give 256 sound cycles, including the exception.
    saturn_snd_tick(&s, 607);
    if (!s.state.snd.stopped || s.state.snd.sample_acc != 0 || s.state.scsp[0x419] != 1) {
        printf("FAIL: %04x stopped=%u remainder=%u timer A=%u\n", op,
               s.state.snd.stopped, s.state.snd.sample_acc, s.state.scsp[0x419]);
        fail = 1;
    }
}

int main(void)
{
    exception(0x103d, 4); // MOVE.B with reserved source mode 7.5
    exception(0xa123, 10);
    exception(0xf456, 11);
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
