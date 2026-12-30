#include "arm920t.h"
#include <inttypes.h>
#include <stdio.h>

/* Observe the caller boundary only. Several conditions may coincide, so
   report the visible flags together, without guessing which fired first. */
enum { SINGLE = 1, LIMIT = 2, SPAN = 4, FALLBACK = 8, EXCEPTION = 16, WAITING = 32 };
static struct { uint64_t calls, steps, to_irq; } counts[32][64];

Arm920tStep __real_arm920t_aot_run(Arm920t *, Arm920tAot *);

Arm920tStep __wrap_arm920t_aot_run(Arm920t *cpu, Arm920tAot *run)
{
    unsigned mode = cpu->cpsr & 31;
    uint64_t grant = run->left, misses = *run->interpreted;
    Arm920tStep result = __real_arm920t_aot_run(cpu, run);
    unsigned flags = (grant == 1 ? SINGLE : 0) | (run->left <= 1 ? LIMIT : 0)
                   | (run->wait_span ? SPAN : 0) | (*run->interpreted != misses ? FALLBACK : 0)
                   | (result == ARM920T_EXCEPTION ? EXCEPTION : 0)
                   | (result == ARM920T_WAITING ? WAITING : 0);
    counts[mode][flags].calls++;
    if (mode != 0x12 && (cpu->cpsr & 31) == 0x12) counts[mode][flags].to_irq++;
    counts[mode][flags].steps += grant - run->left + 1;
    return result;
}

void gp32_report_returns(void)
{
    puts("mode single limit span fallback exception waiting calls steps to_irq");
    for (unsigned m = 0; m < 32; ++m)
        for (unsigned f = 0; f < 64; ++f)
            if (counts[m][f].calls)
                printf("0x%02x %d %d %d %d %d %d %" PRIu64 " %" PRIu64 " %" PRIu64 "\n", m,
                       !!(f & SINGLE), !!(f & LIMIT), !!(f & SPAN), !!(f & FALLBACK),
                       !!(f & EXCEPTION), !!(f & WAITING), counts[m][f].calls,
                       counts[m][f].steps, counts[m][f].to_irq);
}
