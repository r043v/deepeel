// Shared SH-2 bus and cache timing: a work RAM read costs one 16-byte line fill (7 cycles) on a cache miss,
// a hit costs the instruction only, two writes serialize through the four-clock write bus, and a DMA-style
// invalidation forces a refill.  Data-read bus time is paid by the next instruction fetch (Saturnus MA_until).
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

static int fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)

static unsigned block_cycles(Saturn *s, uint32_t pc, uint32_t r1, unsigned steps)
{
    saturn_flush(s);
    const uint64_t before = s->state.cycles;
    DP_SAT_CPU_M(&s->state).pc = pc;
    DP_SAT_CPU_M(&s->state).r[1] = r1;
    DP_SAT_CPU_M(&s->state).r[0] = 0x12345678u;
    for (unsigned i = 0; i < steps; i++) CHECK(saturn_step(s), "step %u at %08x", i, pc);
    saturn_flush(s);
    return (unsigned)(s->state.cycles - before);
}

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "1", 1);
    static Saturn s;
    static const uint8_t code[] = {
        0x60, 0x11,   // $06004000: mov.w @r1,r0
        0x00, 0x09,   // $06004002: nop
        0x21, 0x01,   // $06004004: mov.w r0,@r1
        0x21, 0x01,   // $06004006: mov.w r0,@r1
        0x21, 0x01,   // $06004008: mov.w r0,@r1
    };
    saturn_reset(&s, 0x06004000u, 0x06008000u);
    CHECK(saturn_load(&s, 0x06004000u, code, sizeof code), "code load");
    saturn_poke(&s, 0xfffffe92u, 0x01);   // CCR.CE: enable the on-chip cache

    // First read: instruction line fill (7), MOV (1), then the NOP fetch pays the data line fill (7+1).
    const unsigned first = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(first == 16, "first read block %u (want 16)", first);
    // Same data line: MOV hits the cache, the NOP pays MA_until (two states).
    const unsigned hit = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(hit == 2, "cached read block %u (want 2)", hit);
    // Another 16-byte line: one refill, paid by the following NOP.
    const unsigned miss = block_cycles(&s, 0x06004000u, 0x06007010u, 2);
    CHECK(miss == 9, "line miss block %u (want 9)", miss);
    // Two write-through stores: the second waits for the first store's four bus clocks.
    const unsigned writes = block_cycles(&s, 0x06004004u, 0x06007000u, 3);
    CHECK(writes == 6, "three writes block %u (want 6)", writes);
    // A B-bus store pays the bus time of its target: SCSP 19 (a 32-bit store is 19 + 13),
    // VDP1 11, VDP2 5, plus the instruction state.
    const unsigned scsp = block_cycles(&s, 0x06004004u, 0x25a0e666u, 1);
    CHECK(scsp == 20, "SCSP byte write %u (want 20)", scsp);
    const unsigned vdp1 = block_cycles(&s, 0x06004004u, 0x25c00000u, 1);
    CHECK(vdp1 == 12, "VDP1 word write %u (want 12)", vdp1);
    const unsigned vdp2 = block_cycles(&s, 0x06004004u, 0x25e00000u, 1);
    CHECK(vdp2 == 6, "VDP2 word write %u (want 6)", vdp2);
    // An invalidation from a DMA write makes the next read miss again.
    saturn_cache_invalidate(&s, 0x06007000u, 2);
    saturn_flush(&s);   // no posted write left over: isolate the invalidation
    s.state.bus_until = 0; DP_SAT_MA_UNTIL_M(&s.state) = 0;
    const unsigned refill = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(refill == 9, "refill after DMA %u (want 9)", refill);
    // Cache disabled: the instruction line and the data line both reach the bus.
    saturn_poke(&s, 0xfffffe92u, 0x00);
    const unsigned uncached = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(uncached == 23, "cache-off read block %u (want 23)", uncached);

    puts(fail ? "FAIL" : "ok");
    return fail;
}
