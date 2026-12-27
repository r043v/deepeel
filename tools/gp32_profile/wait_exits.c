#include "arm920t.h"
#include <assert.h>
#include <stdio.h>

static unsigned unstable(const S3c2400Bus *bus, uint32_t address, uint32_t *value) {
    (void)bus; (void)address; (void)value;
    return 0;
}

static uint32_t timed_value;
static unsigned timed_span;
static unsigned timed(const S3c2400Bus *bus, uint32_t address, uint32_t *value) {
    (void)bus; (void)address;
    *value = timed_value;
    return timed_span;
}
static bool timed_mmio(void *context, uint32_t address, uint8_t width,
                       bool side_effects, uint32_t *value) {
    (void)context; (void)address; (void)width; (void)side_effects;
    *value = timed_value;
    return true;
}

int main(void) {
    uint8_t ram[1024] = {0};
    FILE *image = fopen("image.bin", "rb");
    assert(image && fread(ram, 1, 256, image) == 256 && !fclose(image));
    const unsigned base = S3C2400_SDRAM_BASE;
    S3c2400Bus bus = {.ram = ram, .ram_size = sizeof ram,
                      .mmio = {.read = timed_mmio}};
    /* Compare early exits, non-unit costs and partial laps at both limits. */
    for (unsigned loop = 0; loop < 2; ++loop) {
        for (unsigned count = 1; count <= 8; ++count)
            for (unsigned limit = 1; limit <= 32; ++limit)
                for (unsigned cost = 1; cost <= 4; ++cost) {
                    static Arm920t probe;
                    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
                    unsigned budget = 47;
                    uint64_t misses = 0;
                    Arm920tAot run = {.left = limit, .budget = &budget, .cost = cost,
                                      .interpreted = &misses, .stable_read = unstable};
                    probe.r[15] = base + (loop ? 0xe0 : 0xa0);
                    probe.r[1] = base + 512;
                    probe.r[3] = count;
                    int status = arm920t_aot_run(&probe, &run);
                    printf("%d %u %llu %u %u %u %u\n", status, budget,
                           (unsigned long long)run.left, probe.r[15], probe.cpsr, probe.r[3], probe.r[4]);
                }
    }
    unsigned offsets[] = {0, 0x38, 0x60, 0x80, 0xa0, 0xc0};
    for (unsigned i = 0; i < 6; ++i) {
        static Arm920t cpu;
        arm920t_reset(&cpu, (Arm920tConfig){.bus = &bus}, false);
        unsigned pc = base + offsets[i], budget = 119;
        uint64_t misses = 0;
        Arm920tAot run = {.left = 200, .budget = &budget, .cost = 1,
                          .interpreted = &misses, .stable_read = unstable};
        cpu.r[15] = pc;
        cpu.r[1] = base + 512;
        cpu.r[2] = base + 516;
        cpu.r[3] = 100;
        cpu.r[4] = 0;
        if (i == 2 || i == 5) cpu.cpsr |= 32;
        assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
#ifdef M0_GP32_NATIVE_WAIT
        if (!i) {
            assert(!misses && cpu.r[15] == pc && run.pc == pc + 8);
            assert(run.wait_span == 120 && budget == 119 && run.left == 198);
            run.wait_span = 0;
        } else
#endif
        {
            /* The caller accounts for the last cycle, after the 119-cycle budget. */
            assert(!misses && cpu.r[15] == pc && !budget);
#ifdef M0_ARM_EVENT_WAIT
            if (i < 2) assert(run.left > 180);
            else assert(run.left == 81);
#else
            assert(run.left == 81);
#endif
        }
        if (i == 3) assert(cpu.r[3] == 40);
        if (i == 4) assert(cpu.r[3] == 60 && cpu.r[4] == 3220);
        if (i == 5) assert(cpu.r[4] == 60);
        cpu.cpsr &= ~128u;
        cpu.irq = true;
        run.left = budget = 1;
        assert(arm920t_aot_run(&cpu, &run) == ARM920T_EXCEPTION);
        assert(cpu.r[15] == 0x18 && cpu.r[14] == pc + 4);
#ifdef M0_GP32_NATIVE_WAIT
        if (!i) {
            /* The read changes at the wakeup. Exit without requesting another wait. */
            arm920t_reset(&cpu, (Arm920tConfig){.bus = &bus}, false);
            cpu.r[15] = pc;
            cpu.r[1] = base + 512;
            ram[512] = 1;
            run.left = 3;
            budget = 119;
            assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
            assert(!run.wait_span && cpu.r[15] == pc + 12 && cpu.r[0] == 1 && run.left == 1);
            ram[512] = 0;
            /* A finite stable read skips whole laps (span 5, 3-cycle lap -> 6),
               and never crosses a device event: with budget 1 the loop stops
               in the ordinary path at the exact instruction after the event. */
            const uint32_t port = 0x14000000u;
            arm920t_reset(&cpu, (Arm920tConfig){.bus = &bus}, false);
            cpu.r[15] = pc;
            cpu.r[1] = port;
            cpu.read_pages[1][((port >> 10) ^ (port >> 20)) & 63] = (Arm920tReadPage){
                port & ~0x3ffu, 0x14000000u, cpu.control, cpu.domains,
                cpu.tlb_generation, false, true};
            timed_value = 0;
            timed_span = 5;
            run = (Arm920tAot){.left = 200, .budget = &budget, .cost = 1,
                               .interpreted = &misses, .stable_read = timed};
            cpu.cpsr &= ~128u;
            budget = 119;
            assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
            assert(run.wait_span == 6 && cpu.r[15] == pc && budget == 119 && run.left == 198);
            run.wait_span = 0;
            run.left = 200;
            budget = 2;
            assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
            assert(run.wait_span == 3 && cpu.r[15] == pc && budget == 2 && run.left == 198);
            run.wait_span = 0;
            run.left = 200;
            budget = 1;
            assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
            assert(!run.wait_span && cpu.r[15] == pc + 8 && budget == 0 && run.left == 199);
            timed_value = 1;
            cpu.r[15] = pc;
            cpu.r[1] = port;
            arm920t_reset(&cpu, (Arm920tConfig){.bus = &bus}, false);
            cpu.r[15] = pc;
            cpu.r[1] = port;
            cpu.read_pages[1][((port >> 10) ^ (port >> 20)) & 63] = (Arm920tReadPage){
                port & ~0x3ffu, 0x14000000u, cpu.control, cpu.domains,
                cpu.tlb_generation, false, true};
            run = (Arm920tAot){.left = 3, .budget = &budget, .cost = 1,
                               .interpreted = &misses, .stable_read = timed};
            budget = 119;
            assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
            assert(!run.wait_span && cpu.r[15] == pc + 12 && cpu.r[0] == 1 && run.left == 1);
        }
#endif
        if (i > 2) continue;
        /* Replace the first load with MOV r0,#7 at the event boundary. */
        arm920t_reset(&cpu, (Arm920tConfig){.bus = &bus}, false);
        cpu.r[15] = pc;
        if (i == 2) cpu.cpsr |= 32;
        uint8_t *op = ram + offsets[i];
        op[0] = 7;
        op[1] = i == 2 ? 0x20 : 0;
        if (i != 2) { op[2] = 0xa0; op[3] = 0xe3; }
        run.left = budget = 1;
        assert(arm920t_aot_run(&cpu, &run) == ARM920T_INSTRUCTION);
        assert(misses == 1 && cpu.r[0] == 7 && cpu.r[15] == pc + (i == 2 ? 2 : 4));
    }
}
