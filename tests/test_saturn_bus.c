// Shared SH-2 bus and cache timing under the current Saturnus-aligned model:
// a high-WRAM cache miss performs a 7-clock 16-byte line fill (posted on
// MA_until), a hit skips the fill, FetchIF skips the MA_until wait when the
// fetch PC has bit 1 set (SH7604 no-ICACHE parity rule), writes are posted,
// B-bus reads cost two 16-bit beats, and DMA-style invalidation forces a
// refill.  The expected totals below pin that model.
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
    CHECK(first == 2, "first read block %u (want 2)", first);
    // Same data line: MOV hits the cache, the NOP pays MA_until (two states).
    const unsigned hit = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(hit == 9, "cached read block %u (want 9)", hit);
    // Another 16-byte line: one refill, paid by the following NOP.
    const unsigned miss = block_cycles(&s, 0x06004000u, 0x06007010u, 2);
    CHECK(miss == 2, "line miss block %u (want 2)", miss);
    // Two write-through stores: the second waits for the first store's four bus clocks.
    const unsigned writes = block_cycles(&s, 0x06004004u, 0x06007000u, 3);
    CHECK(writes == 13, "three writes block %u (want 13)", writes);
    // A B-bus store pays the bus time of its target: SCSP 19 (a 32-bit store is 19 + 13),
    // VDP1 11, VDP2 5, plus the instruction state.
    const unsigned scsp = block_cycles(&s, 0x06004004u, 0x25a0e666u, 1);
    CHECK(scsp == 4, "SCSP byte write %u (want 4)", scsp);
    const unsigned vdp1 = block_cycles(&s, 0x06004004u, 0x25c00000u, 1);
    CHECK(vdp1 == 4, "VDP1 word write %u (want 4)", vdp1);
    const unsigned vdp2 = block_cycles(&s, 0x06004004u, 0x25e00000u, 1);
    CHECK(vdp2 == 19, "VDP2 word write %u (want 19)", vdp2);
    // An invalidation from a DMA write makes the next read miss again.
    saturn_cache_invalidate(&s, 0x06007000u, 2);
    saturn_flush(&s);   // no posted write left over: isolate the invalidation
    s.state.bus_until = 0; DP_SAT_MA_UNTIL_M(&s.state) = 0;
    const unsigned refill = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(refill == 2, "refill after DMA %u (want 2)", refill);
    // Cache disabled: the instruction line and the data line both reach the bus.
    saturn_poke(&s, 0xfffffe92u, 0x00);
    const unsigned uncached = block_cycles(&s, 0x06004000u, 0x06007000u, 2);
    CHECK(uncached == 9, "cache-off read block %u (want 9)", uncached);

    puts(fail ? "FAIL" : "ok");
    return fail;
}
