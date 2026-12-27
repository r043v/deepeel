#include "arm920t.h"
#include <assert.h>
#include <stdio.h>

static unsigned unstable(const S3c2400Bus *bus, uint32_t address, uint32_t *value)
{
    (void)bus; (void)address; (void)value;
    return 0;
}

int main(void)
{
    uint8_t ram[1024] = {0};
    FILE *image = fopen("image.bin", "rb");
    assert(image && fread(ram, 1, 320, image) == 320 && !fclose(image));
    const unsigned base = S3C2400_SDRAM_BASE;
    S3c2400Bus bus = {.ram = ram, .ram_size = sizeof ram};

    /* An invariant poll returns a hardware wait span without debiting the
       cycle budget or moving past the loop head. */
    static Arm920t probe;
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    unsigned budget = 119;
    uint64_t misses = 0;
    Arm920tAot run = {.left = 200, .budget = &budget, .cost = 1,
                      .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base;
    probe.r[1] = base + 512;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(run.wait_span == UINT32_MAX && budget == 119 && run.left == 198);
    assert(probe.r[15] == base && !misses);

    /* A register-only countdown loop runs to completion without charging
       cycles in the port clock. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 119;
    misses = 0;
    run = (Arm920tAot){.left = 1000, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x80;
    probe.r[3] = 100;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(budget == 119 && probe.r[3] == 0 && run.left < 900);

    /* A loop with no hardware event reaches the safety valve and asks the
       scheduler for the next event instead of spinning forever. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 77;
    misses = 0;
    run = (Arm920tAot){.left = 100000, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0xc0;
    probe.r[4] = 0;
    probe.cpsr |= 32;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(run.wait_span == 78 && budget == 77 && probe.r[15] == base + 0xc0);
    assert(probe.r[4] >= 4096 && !misses);
    return 0;
}
