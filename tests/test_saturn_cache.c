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
    // A27 and A28 participate in SH-2 cache tags but do not reach the
    // external bus. Exercise the indexed word load used after DIVU overflow.
    static const uint8_t aliases[] = {
        0x02, 0x1d,   // mov.w @(r0,r1),r2
        0x23, 0x41,   // mov.w r4,@r3 (cache-through)
        0x65, 0x61,   // mov.w @r6,r5 (different tag)
        0x02, 0x1d,   // original tag still cached
    };
    saturn_reset(&s, 0x06004000u, 0x06008000u);
    if (!saturn_load(&s, 0x06004000u, aliases, sizeof aliases)) return 1;
    saturn_poke(&s, 0xfffffe92u, 1);
    saturn_poke(&s, 0x06007002u, 0x3f);
    saturn_poke(&s, 0x06007003u, 0xff);
    uint32_t *r = DP_SAT_CPU_M(&s.state).r;
    r[0] = 0x0ffffffeu;
    r[1] = 0x06007004u;
    r[3] = 0x3e007002u;
    r[4] = 0x1234;
    r[6] = 0x0e007002u;
    if (!saturn_step(&s) || r[2] != 0x3fff) return 1;
    for (unsigned i = 0; i < 3; i++) if (!saturn_step(&s)) return 1;
    if (r[5] != 0x1234 || r[2] != 0x3fff || saturn_peek(&s, 0x06007002u) != 0x12) {
        printf("FAIL external aliases: new=%08x cached=%08x\n", r[5], r[2]);
        fail = 1;
    }
    // CCR takes the low byte of a word write (Saturnus, Ymir): $0011 purges and enables, as software does it.
    // A byte mirror ($FE93) reaches the same register.
    static const uint8_t ccr_code[] = {
        0x60, 0x30,   // mov.b @r3,r0   (fills the line)
        0x21, 0x21,   // mov.w r2,@r1
        0x60, 0x30,   // mov.b @r3,r0   (purged: the new byte)
        0x60, 0x30,   // mov.b @r3,r0   (cache still on: the line)
    };
    for (unsigned mirror = 0; mirror < 2; ++mirror) {
        saturn_reset(&s, 0x06004000u, 0x06008000u);
        if (!saturn_load(&s, 0x06004000u, ccr_code, sizeof ccr_code)) return 1;
        saturn_poke(&s, 0xfffffe92u, 0x01);
        saturn_poke(&s, 0x06007000u, 0x11);
        uint32_t *g = DP_SAT_CPU_M(&s.state).r;
        g[1] = mirror ? 0xfffffe94u : 0xfffffe92u;
        g[2] = 0x0011;
        g[3] = 0x06007000u;
        if (!saturn_step(&s)) return 1;
        saturn_poke(&s, 0x06007000u, 0x22);
        if (!saturn_step(&s) || !saturn_step(&s)) return 1;
        const uint32_t purged = g[0] & 0xffu;
        saturn_poke(&s, 0x06007000u, 0x33);
        if (!saturn_step(&s)) return 1;
        const uint32_t kept = g[0] & 0xffu;
        if (purged != 0x22u || kept != 0x22u || saturn_peek(&s, 0xfffffe92u) != 0x01u) {
            printf("FAIL CCR word write at %08x: read %02x then %02x, ccr %02x (want 22 22 01)\n",
                   mirror ? 0xfffffe94u : 0xfffffe92u, purged, kept, saturn_peek(&s, 0xfffffe92u));
            fail = 1;
        }
    }
#ifdef SATURN_HAS_DIVU_TIMING
    // A cached VDP1 read fills four longwords once. The cache-through
    // alias always pays two 16-bit beats even for a byte.
    saturn_reset(&s, 0x06004000u, 0x06008000u);
    saturn_poke(&s, 0xfffffe92u, 1);
    static const uint8_t reads[] = { 0x60, 0x10, 0x60, 0x10, 0x60, 0x10 };  // mov.b @r1,r0
    if (!saturn_load(&s, 0x06004000u, reads, sizeof reads)) return 1;
    DP_SAT_CPU_M(&s.state).r[1] = 0x05c00000u;
    if (!saturn_step(&s)) return 1;
    const uint64_t filled = s.state.bus_until;
    DP_SAT_CPU_M(&s.state).r[1]++;
    if (!saturn_step(&s)) return 1;
    if (filled != 1 + 4 * 28 || s.state.bus_until != filled) return 1;
    DP_SAT_CPU_M(&s.state).r[1] = 0x25c00001u;
    if (!saturn_step(&s)) return 1;
    if (s.state.bus_until != filled + 2 + 28) {
        printf("FAIL VDP1 cache-through %llu after %llu\n", (unsigned long long)s.state.bus_until, (unsigned long long)filled);
        return 1;
    }

    // A DIVU result can be read through the shadow register or its mirror.
    // The issuing store must not block unrelated instructions.
    for (unsigned wide = 0; wide < 2; ++wide) {
        for (unsigned overflow = 0; overflow < 2; ++overflow) {
            static const uint8_t divide[] = {
                0x21, 0x22,   // mov.l r2,@r1
                0x61, 0x32,   // mov.l @r3,r1
                0x00, 0x09,   // nop (fetch waits for the read)
            };
            saturn_reset(&s, 0x06004000u, 0x06008000u);
            if (!saturn_load(&s, 0x06004000u, divide, sizeof divide)) return 1;
            saturn_poke(&s, 0xfffffe92u, 1);
            saturn_poke(&s, 0xffffff03u, overflow ? 0 : 3);
            DP_SAT_CPU_M(&s.state).r[1] = wide ? 0xffffff14u : 0xffffff04u;
            DP_SAT_CPU_M(&s.state).r[2] = 21;
            DP_SAT_CPU_M(&s.state).r[3] = wide ? 0xffffff3cu : 0xffffff1cu;
            if (!saturn_step(&s)) return 1;
            const uint64_t deadline = s.state.divide_until[0];
            const uint64_t expected = wide ? (overflow ? 7u : 40u)
                                           : DP_SAT_MA_UNTIL_M(&s.state) + (overflow ? 8u : 40u);
            if (deadline != expected || s.state.divide_until[1]) return 1;
            if (!saturn_step(&s)) return 1;
            if (DP_SAT_MA_UNTIL_M(&s.state) != deadline ||
                DP_SAT_CPU_M(&s.state).r[1] != (overflow ? 0x7fffffffu : 7u)) {
                printf("FAIL DIVU wide=%u overflow=%u read=%x deadline=%llu ma=%llu\n",
                       wide, overflow, DP_SAT_CPU_M(&s.state).r[1],
                       (unsigned long long)deadline, (unsigned long long)DP_SAT_MA_UNTIL_M(&s.state));
                fail = 1;
            }
            if (!saturn_step(&s) || s.state.cycles + s.owed < deadline) return 1;
        }
    }
#endif
    return fail;
}
