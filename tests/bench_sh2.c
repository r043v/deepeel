// SH-2 interpreter benchmark and differential guard (no disc needed).
//   bench_sh2            : loop benchmark (ns per instruction) and the fuzz hash
//   bench_sh2 --hash H   : exit 1 if the fuzz hash differs from H (refactor guard: the hash must not change)
// The fuzz runs a fixed set of pseudo-random programs from WRAM-H and folds the CPU state of every program into one FNV hash;
// any behavioural change of the interpreter (registers, SR, stop reason, cycles, pending address errors) changes it.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static uint64_t fuzz(Saturn *s, unsigned programs)
{
    uint64_t h = 0xcbf29ce484222325ull, x = 0x9e3779b97f4a7c15ull;
    for (unsigned p = 0; p < programs; p++) {
        uint8_t prog[512];
        for (unsigned i = 0; i < sizeof prog; i += 2) {
            x ^= x << 13; x ^= x >> 7; x ^= x << 17;
            uint16_t op = (uint16_t)(x >> 24);
            // bias toward the common, side-effect-light classes so programs run for a while
            if ((x >> 8 & 7) < 5) op = (uint16_t)((op & 0x0fff) | ((x >> 40 & 3) == 0 ? 0x7000 : (x >> 40 & 3) == 1 ? 0x6000 : (x >> 40 & 3) == 2 ? 0x3000 : 0xe000));
            prog[i] = (uint8_t)(op >> 8); prog[i + 1] = (uint8_t)op;
        }
        saturn_reset(s, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
        if (!saturn_load(s, SATURN_WRAM_H, prog, sizeof prog)) return 0;
        for (unsigned r = 0; r < 16; r++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; DP_SAT_CPU_M(&s->state).r[r] = (r == 15) ? SATURN_WRAM_H + 0xfffc : SATURN_WRAM_H + 0x400 + ((uint32_t)x & 0xfffc); }
        unsigned steps = 0;
        while (steps < 4000 && saturn_step(s)) steps++;
        h = fnv(h, &DP_SAT_CPU_M(&s->state), sizeof DP_SAT_CPU_M(&s->state));
        h = fnv(h, &s->state.cycles, sizeof s->state.cycles);
        h = fnv(h, &steps, sizeof steps);
    }
    return h;
}

int main(int argc, char **argv)
{
    static Saturn s;
    const unsigned long iterations = 2000000ul;   // four instructions per iteration
    static const uint8_t loop[] = {
        0x61, 0x52,   // mov.l @r5,r1
        0x32, 0x1c,   // add r1,r2
        0x43, 0x10,   // dt r3
        0x8b, 0xfb,   // bf loop
        0x00, 0x09,   // nop (reached when the loop ends)
    };
    saturn_reset(&s, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
    if (!saturn_load(&s, SATURN_WRAM_H, loop, sizeof loop)) return 2;
    DP_SAT_CPU_M(&s.state).r[3] = (uint32_t)iterations;
    DP_SAT_CPU_M(&s.state).r[5] = SATURN_WRAM_H + 0x1000;
    unsigned long steps = 0;
    const double t0 = now();
    while (DP_SAT_CPU_M(&s.state).pc != SATURN_WRAM_H + 8 && saturn_step(&s)) steps++;
    const double t1 = now();
    printf("loop: %lu instructions, %.2f ns/instruction, %.1f MIPS\n", steps, (t1 - t0) * 1e9 / (double)steps, (double)steps / (t1 - t0) / 1e6);
    const uint64_t h = fuzz(&s, 3000);
    printf("fuzz hash %016llx\n", (unsigned long long)h);
    if (argc == 3 && !strcmp(argv[1], "--hash")) {
        if (strtoull(argv[2], NULL, 16) != h) { fputs("fuzz hash differs: the interpreter behaviour changed\n", stderr); return 1; }
    }
    return 0;
}
